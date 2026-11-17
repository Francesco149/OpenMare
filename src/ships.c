/*
 * ships.c — the SHIPS class at-sea core. See ships.h for the faithful
 * boundary and docs/findings/ships-convoys.md for the full RE.
 *
 * Translation notes (function-by-function provenance in each block):
 *   - All list "end" checks are `>= count` like retail (retail writes
 *     0xffff but only ever compares against the live count).
 *   - Deliberate deviations are marked DEVIATION and are all defensive
 *     (NULL/zero guards where retail would fault or div0).
 */
#include "ships.h"
#include "x87.h"
#include "economy.h"           /* econ_barrel_flag / ECON_NGOODS: the shared
                                * retail 0x672c14 ware-unit table (DRY) */

#include <math.h>
#include <stdlib.h>
#include <string.h>

/*
 * Static per-type tables, dumped from retail .data (r2 `px` this session):
 *   0x0067366c: 7b02 b502 0802 4202  -> {635, 693, 520, 578}
 *               (p3-lib base_speed_ptr; Snaikka/Craier/Cog/Hulk)
 *   0x00673664: 0a 10 1e 18          -> {10, 16, 30, 24}
 *               (per-type crew table, retail 0x5182b0's undercrew check)
 */
const uint16_t ship_base_speed[4] = { 0x27b, 0x2b5, 0x208, 0x242 };
const uint8_t  ship_base_crew[4]  = { 0x0a, 0x10, 0x1e, 0x18 };
const uint8_t  ship_min_crew[4]   = { 0x05, 0x08, 0x0a, 0x0c }; /* 0x673660 */

static ship_t *ship_at(ships_t *s, uint16_t id)
{
    return (id < s->ships_size) ? &s->ships[id] : NULL;
}

void ships_init(ships_t *s)
{
    unsigned i;
    memset(s, 0, sizeof(*s));
    s->free_side = s->free_ships = s->free_convoys = s->free_ships_alt =
        s->port_head = s->sea_head = s->convoy_head = SHIPS_NONE;
    for (i = 0; i < SHIPS_STORM_SLOTS; i++)
        s->storms[i].entity = SHIPS_NONE;
}

void ships_destroy(ships_t *s)
{
    uint16_t i;
    for (i = 0; i < s->ships_size; i++) {
        ship_t *e = &s->ships[i];
        if (e->route) {
            if (e->route_needs_free) {
                free(e->route->points);
                free(e->route);
            }
            e->route = NULL;
        }
    }
    free(s->ships);
    free(s->convoys);
    memset(s, 0, sizeof(*s));
}

/* reset a record to the "fresh" state ships_alloc promises */
static void ship_reset(ship_t *e)
{
    memset(e, 0, sizeof(*e));
    /* empty fitting slots are a sentinel >= 6 (the reweigh gate is `< 6`);
     * retail fills +0x13c with 7 (0x517e00) or 0xff (0x515750) — either
     * reads as "no fitting". Without this a fresh (memset-0) ship would
     * count fitting type 0 in all 24 slots. */
    memset(e->equipment, 0xff, sizeof(e->equipment));
    e->next_of_merchant = SHIPS_NONE;
    e->next = SHIPS_NONE;
    e->convoy = SHIPS_NONE;
    e->order_prev = SHIPS_NONE;
    e->order_next = SHIPS_NONE;
    e->follow = SHIPS_NONE;
    e->side_record = SHIPS_NONE;
    e->trade_route = SHIPS_NONE;
    e->owner = 0xff;
    e->town = 0xff;
    e->dest_town = 0xff;
    e->prev_town = 0xff;
}

/*
 * FUN_00507d60 (semantics; the allocator was surface-read): when the free
 * list is empty, grow the array by SHIPS_GROW records (retail
 * malloc/memcpy/free; realloc here) and free-list-link the new tail, then
 * pop. The segregated free_ships_alt list is deliberately NOT drawn from
 * (retail's policy for it is unobserved — records land there only when
 * freed with flags137 set).
 */
uint16_t ships_alloc(ships_t *s, uint8_t klass)
{
    uint16_t id;
    ship_t *e;

    if (s->free_ships >= s->ships_size) {
        uint32_t old = s->ships_size;
        uint32_t grown = old + SHIPS_GROW;
        ship_t *arr;
        if (grown > 0xfffe)             /* DEVIATION: index space guard */
            return SHIPS_NONE;
        arr = (ship_t *)realloc(s->ships, grown * sizeof(ship_t));
        if (!arr)                       /* DEVIATION: OOM guard */
            return SHIPS_NONE;
        s->ships = arr;
        s->ships_size = (uint16_t)grown;
        /* link the new tail onto the free list, ascending */
        for (id = (uint16_t)(grown - 1); ; id--) {
            ship_reset(&s->ships[id]);
            s->ships[id].status = SHIP_ST_FREE;
            s->ships[id].next = s->free_ships;
            s->free_ships = id;
            if (id == old)
                break;
        }
    }

    id = s->free_ships;
    e = &s->ships[id];
    s->free_ships = e->next;
    ship_reset(e);
    e->klass = klass;
    return id;
}

/* ---- x-sorted order list (quirk #77's scan structure) ---------------- */

/* FUN_0050d040 — unlink; neighbors only patched when they point back. */
void ships_order_unlink(ships_t *s, uint16_t id)
{
    ship_t *e = ship_at(s, id);
    if (!e)                              /* DEVIATION: retail trusts id */
        return;
    if (e->order_prev < s->ships_size &&
        s->ships[e->order_prev].order_next == id)
        s->ships[e->order_prev].order_next = e->order_next;
    if (e->order_next < s->ships_size &&
        s->ships[e->order_next].order_prev == id)
        s->ships[e->order_next].order_prev = e->order_prev;
    e->order_prev = SHIPS_NONE;
    e->order_next = SHIPS_NONE;
}

static int16_t ship_ix(const ship_t *e) { return (int16_t)(e->x >> 16); }
static int16_t ship_iy(const ship_t *e) { return (int16_t)(e->y >> 16); }

/*
 * FUN_0050d0c0 — bubble the entity toward its sorted position (ascending
 * integer x). Faithful details: the left pass and right pass are
 * exclusive (a left move suppresses the right pass); a neighbor whose
 * back-pointer doesn't point at us orphans OUR link (retail's defensive
 * `= 0xffff`), it does not repair the list.
 */
void ships_order_resort(ships_t *s, uint16_t id)
{
    ship_t *e = ship_at(s, id);
    int16_t x;
    int moved_left = 0;
    uint16_t n;

    if (!e)
        return;
    x = ship_ix(e);

    n = e->order_prev;
    while (n < s->ships_size) {
        ship_t *p = &s->ships[n];
        if (p->order_next == id) {
            if (ship_ix(p) < x)
                break;
            moved_left = 1;
            /* swap e in front of p */
            p->order_next = e->order_next;
            if (e->order_next < s->ships_size)
                s->ships[e->order_next].order_prev = e->order_prev;
            e->order_next = e->order_prev;          /* = n */
            e->order_prev = p->order_prev;
            p->order_prev = id;
            if (e->order_prev < s->ships_size)
                s->ships[e->order_prev].order_next = id;
        } else {
            e->order_prev = SHIPS_NONE;
        }
        n = e->order_prev;
    }
    if (moved_left)
        return;

    n = e->order_next;
    if (n >= s->ships_size)
        return;
    for (;;) {
        ship_t *p = &s->ships[n];
        if (p->order_prev != id) {
            e->order_next = SHIPS_NONE;
            return;
        }
        if (x <= ship_ix(p))
            return;
        /* swap e behind p */
        p->order_prev = e->order_prev;
        if (e->order_prev < s->ships_size)
            s->ships[e->order_prev].order_next = e->order_next; /* = n */
        e->order_prev = e->order_next;              /* = n */
        e->order_next = p->order_next;
        if (e->order_next < s->ships_size)
            s->ships[e->order_next].order_prev = id;
        p->order_next = id;
        n = e->order_next;
        if (n >= s->ships_size)
            return;
    }
}

/*
 * FUN_0050ce50 — splice `id` in after `after` (out-of-range `after`
 * clamps to the sea anchor; empty anchor = no-op), then re-sort.
 * An already-consistently-linked entity skips the splice and only
 * re-sorts. An inconsistently-linked one gets retail's defensive
 * HALF-unlink (neighbor back-pointers cleared only if they point at us;
 * prev and next are NOT joined to each other).
 */
void ships_order_splice(ships_t *s, uint16_t id, uint16_t after)
{
    ship_t *e = ship_at(s, id);
    ship_t *a;

    if (!e)
        return;
    if (after >= s->ships_size) {
        if (s->sea_head >= s->ships_size)
            return;
        after = s->sea_head;
    }

    if (e->order_prev < s->ships_size) {
        int next_ok = (e->order_next >= s->ships_size) ||
                      (s->ships[e->order_next].order_prev == id);
        int prev_ok = (s->ships[e->order_prev].order_next == id);
        if (next_ok && prev_ok)
            goto resort;                 /* already linked consistently */
        /* defensive half-unlink, verbatim */
        if (e->order_prev < s->ships_size) {
            if (s->ships[e->order_prev].order_next == id)
                s->ships[e->order_prev].order_next = SHIPS_NONE;
            e->order_prev = SHIPS_NONE;
        }
        if (e->order_next < s->ships_size) {
            if (s->ships[e->order_next].order_prev == id)
                s->ships[e->order_next].order_prev = SHIPS_NONE;
            e->order_next = SHIPS_NONE;
        }
    }

    a = &s->ships[after];
    e->order_prev = after;
    e->order_next = a->order_next;
    a->order_next = id;
    if (e->order_next < s->ships_size)
        s->ships[e->order_next].order_prev = id;

resort:
    ships_order_resort(s, id);
}

/* ---- route + speed ---------------------------------------------------- */

/* FUN_00516840 — release the route, notify the player's view. */
/* a solved route's two blocks back to their heap (env->route_free, else libc) */
static void route_mem_free(const ships_env_t *env, ship_route_t *r)
{
    if (env && env->route_free) {
        env->route_free(env->ctx, r->points);
        env->route_free(env->ctx, r);
    } else {
        free(r->points);
        free(r);
    }
}

void ship_free_route(ships_t *s, const ships_env_t *env, uint16_t id)
{
    ship_t *e = ship_at(s, id);
    if (!e)
        return;
    if (e->route) {
        if (e->route_needs_free) {
            route_mem_free(env, e->route);
            e->route_needs_free = 0;
        }
        e->route = NULL;
        if (env && e->owner == env->player && env->view_drop_route)
            env->view_drop_route(env->ctx, id);
    }
    e->waypoint = 0;
    e->avoid_latch = 0;
}

/* FUN_005170f0 — see ships.h for the formula derivation. */
uint32_t ship_speed(const ship_t *ship)
{
    uint32_t load_f, health_f, speed;

    if (ship->capacity == 0 || ship->max_health == 0)
        return 0;                        /* DEVIATION: retail div0 */
    load_f = 0x1000u - (uint32_t)(((int32_t)ship->load * 0x266) /
                                  (int32_t)ship->capacity);
    speed = (load_f * ship_base_speed[ship->type & 3]) >> 12;
    health_f = (uint32_t)(ship->health * 0x82) / ship->max_health + 0xa5;
    if (health_f < 0xcc)
        return speed * 0xcc >> 10;       /* retail floors the factor */
    if (health_f > 0x100)
        health_f = 0x100;
    return health_f * speed >> 10;
}

/* ---- cargo & load ------------------------------------------------------
 *
 * The three retail "reweigh" primitives the trade Operations (op-1 sell /
 * op-2 buy, src/trade_op.c) compose. Provenance FUN_00517770 /
 * FUN_00517fe0 / FUN_005182b0. The ware-unit rule and its barrel-flag
 * table are shared with the economy model (retail 0x672c14) — reused from
 * economy.h rather than re-dumped. The two fitting tables are dumped here:
 *   fitting weight  0x00672cb4 (u16[6]): hold each fitting consumes
 *   fitting crew    0x00672cc8 (u8[6]):  crew each fitting needs
 * (r2 `pv2`/`pxb` this session; slots +0x13c index them, 0..5 valid).
 */
const uint16_t ship_fitting_weight[6] =        /* NB: exposed (ships.h) — the
                                                * outfitting transfer reads it */
    { 1000, 1000, 2000, 2000, 2000, 1000 };
const uint8_t  ship_fitting_crew[6] =          /* NB: exposed (ships.h) — the
                                                * save-load reweigh reads it */
    { 9, 10, 22, 24, 30, 18 };

/* Internal-unit granularity of a ware slot: retail rounds each ware down to
 * a whole barrel (200) / load (2000) for tradeable goods 0..19 via the
 * 0x672c14 flag, and to x10 for the supply slots 20..23. */
static int32_t ship_ware_unit(uint16_t good)
{
    if (good >= ECON_NGOODS)              /* supply slots 20..23 */
        return 10;
    return econ_barrel_flag[good] ? 200 : 2000;
}

/* FUN_00517770 — mark the ship's view stale, propagating to its convoy. */
void ship_mark_dirty(ships_t *s, uint16_t id, uint16_t flag)
{
    ship_t *e = ship_at(s, id);
    if (!e)                               /* DEVIATION: retail trusts id */
        return;
    e->dirty |= flag;
    if (e->convoy < s->convoys_size)
        s->convoys[e->convoy].flags32 |= flag;
}

/* FUN_00517fe0 — add cargo, folding cost into the running average price. */
void ship_add_cargo(ships_t *s, uint16_t id, uint16_t good, int amount,
                    int cost)
{
    ship_t *e = ship_at(s, id);
    int32_t old_amt, new_amt, unit;

    if (!e || good >= 24 || amount <= 0)  /* retail gates amount>0 only */
        return;
    ship_mark_dirty(s, id, 4);            /* FUN_00517770(4) */
    old_amt = e->wares[good];
    new_amt = old_amt + amount;
    e->wares[good] = new_amt;
    unit = ship_ware_unit(good);
    new_amt = (new_amt / unit) * unit;    /* round down to whole units */
    e->wares[good] = new_amt;
    if (new_amt != 0) {                   /* DEVIATION: retail div0 guard */
        /* retail (x87.h): fild old; fstp m64; fld m32 avg; fmul m64; fstp m64; fild cost; fstp m64;
         * fld; fadd m64; fstp m64; fild new; fstp m64; fld; fdiv m64; fstp m32 — double intermediates,
         * one float32 rounding (oracle-verified, rhost.py oracle ship_add_cargo) */
        long double t = spill64((long double)e->avg_price[good] * old_amt);
        t = spill64((long double)cost + t);
        e->avg_price[good] = spill32(t / new_amt);
    }
}

/* FUN_005180c0 — stow `amount` units of `good` at a known per-unit average
 * price. The SIBLING of ship_add_cargo (FUN_00517fe0), differing in three
 * ways that matter (the warehouse transfer uses THIS, the market buy uses the
 * other): (1) the price arg is a per-UNIT price, not a total cost; (2) the
 * running average divides by the UN-rounded new total (old+amount), and is
 * computed BEFORE the whole-unit re-round of the hold (add_cargo rounds
 * first, then divides by the rounded total); (3) an explicit empty-hold
 * branch sets the average to the price outright. Marks the view dirty first,
 * like retail. */
void ship_stow_cargo(ships_t *s, uint16_t id, uint16_t good, int amount,
                     float unit_price)
{
    ship_t *e = ship_at(s, id);
    int32_t old_amt, unit;

    if (!e || good >= 24 || amount <= 0)  /* retail gates amount>0 only */
        return;
    ship_mark_dirty(s, id, 4);            /* FUN_00517770(4) — at the top */
    old_amt = e->wares[good];
    if (old_amt < 1) {
        e->wares[good]     = amount;
        e->avg_price[good] = unit_price;
    } else {
        int32_t total = old_amt + amount;
        e->wares[good]     = total;
        /* retail (x87.h): fild old; fstp m32; fld; fmul m32 avg; fild amount; fstp m32; fld; fmul m32 unit;
         * faddp; fstp m32 avg — the weighted SUM lands in the record, rounded to float32 — then fild total;
         * fstp m32; fld avg; fdiv m32; fstp m32 (unrounded denominator; oracle-verified, rhost.py oracle
         * ship_stow_cargo — the one-expression form missed the intermediate float32 store) */
        e->avg_price[good] = spill32((long double)spill32(old_amt) * e->avg_price[good] +
                                     (long double)spill32(amount) * unit_price);
        e->avg_price[good] = spill32((long double)e->avg_price[good] / spill32(total));
    }
    unit = ship_ware_unit(good);
    e->wares[good] = (e->wares[good] / unit) * unit;   /* round down AFTER avg */
}

/* FUN_005182b0 — recompute cargo_value/load/hold_penalty; return free hold.
 * See ships.h for the stored-load-vs-return distinction. */
int ship_reweigh(ships_t *s, uint16_t id)
{
    ship_t *e = ship_at(s, id);
    int32_t load_bodies, penalty;
    int k;

    if (!e)                               /* DEVIATION: retail trusts id */
        return 0;

    e->cargo_value = 0;
    e->load = 0;
    for (k = 0; k < 24; k++) {
        int32_t unit = ship_ware_unit((uint16_t)k);
        int32_t amt  = e->wares[k] - e->wares[k] % unit;   /* trunc toward 0 */
        e->wares[k]     = amt;
        e->load        += (uint32_t)amt;
        /* retail 0x518317: fild amt; fstp m32; fld; fmul m32 avg; __ftol (truncates; 0x80000000 out of range) */
        e->cargo_value = (int32_t)((uint32_t)e->cargo_value +
                                   (uint32_t)x87_ftol((long double)spill32((long double)amt) * e->avg_price[k]));
    }

    e->crew_need = 0;
    load_bodies  = (int32_t)e->load + (int32_t)e->pax * 2000;
    e->load      = (uint32_t)load_bodies;

    /* over-crew consumes hold: 400 per body above the type's base crew */
    if (ship_base_crew[e->type & 3] < e->crew)
        penalty = (int32_t)(e->crew - ship_base_crew[e->type & 3]) * 400;
    else
        penalty = 0;

    /* fittings: hold weight + crew requirement */
    for (k = 0; k < 24; k++) {
        uint8_t slot = e->equipment[k];
        if (slot < 6) {
            penalty       += ship_fitting_weight[slot];
            e->crew_need  += ship_fitting_crew[slot];
        }
    }
    penalty  += (int32_t)e->aux_hold * 10;
    e->hold_penalty = penalty;

    e->load = (uint32_t)(((load_bodies + 199) / 200) * 200);  /* round up 200 */

    return (int32_t)e->capacity - penalty - load_bodies;      /* un-rounded */
}

/* ---- destructor -------------------------------------------------------- */

/*
 * FUN_00507fb0 — the destructor: unlink the entity from everything, then
 * push it on a free list. Retail order, each step as retail runs it:
 *  1. the two open-window purges (event 0x17; env->view_ship_purge owns
 *     the window-singleton gates);
 *  2. the route (FUN_00516840);
 *  3. the side record back to the side pool (SHIPS+0, 16-byte records, +0
 *     = next; free head SHIPS+0xe0) unless the free list already holds it;
 *     the ship's +0x42 := 0xffff either way;
 *  4. the x-order list (unlink when linked, else both links := 0xffff);
 *  5. the trade-route ring back to the pool (FUN_004d4dd0(pool, idx, 0));
 *  6. a double free returns here: retail scans the MAIN free list (+0xe2)
 *     only, so an entity on the alt list (+0xe6) is freed again;
 *  7. status := 0xff; the owner chain: fleet-slot owners (>= the merchant
 *     count) leave all five slot chains (FUN_00515f00), merchants their
 *     +0xe chain (through ship +4) and get FUN_004f5900; owner := 0xff,
 *     +4 := 0xffff;
 *  8. the active lists: port, else sea, else the per-town ship lists
 *     (town +0x81c, then +0x81e, town by town until a town held it). The
 *     town scan of a FLEET-owned ship starts at town 5 (retail reuses the
 *     slot loop's counter) — quirk #107;
 *  9. the convoy member list (+ convoy_resync when unlinked). Retail
 *     compares the convoy index with the SHIP count (the port also
 *     requires a valid convoy) and leaves ship +8 as it was;
 * 10. the free list: +0x137 != 0 → the alt list (+0xe6), else +0xe2.
 */
void ships_free(ships_t *s, const ships_env_t *env, uint16_t id)
{
    ship_t *e;
    uint16_t *cur, v;
    unsigned t, t0 = 0;

    if (id >= s->ships_size)
        return;
    e = &s->ships[id];
    if (env && env->view_ship_purge)
        env->view_ship_purge(env->ctx, id, 0x17);
    ship_free_route(s, env, id);

    if (e->side_record < s->side_count) {
        uint16_t r = e->side_record;
        for (v = s->free_side; v < s->side_count && v != r;
             v = s->side_pool ? *(uint16_t *)(s->side_pool + 16u * v) : SHIPS_NONE)
            ;
        if (v >= s->side_count && s->side_pool) {   /* not on the free list */
            *(uint16_t *)(s->side_pool + 16u * r) = s->free_side;
            s->free_side = r;
        }
    }
    e->side_record = SHIPS_NONE;

    if (e->order_prev < s->ships_size || e->order_next < s->ships_size) {
        ships_order_unlink(s, id);
    } else {
        e->order_prev = SHIPS_NONE;
        e->order_next = SHIPS_NONE;
    }
    if (env && e->trade_route < env->trade_route_count) {
        if (env->route_ring_free)
            env->route_ring_free(env->ctx, e->trade_route);
        e->trade_route = SHIPS_NONE;
    }

    for (v = s->free_ships; v < s->ships_size; v = s->ships[v].next)
        if (v == id)
            return;                      /* already free (main list only) */

    e->status = SHIP_ST_FREE;
    if (!env || e->owner >= env->merchant_count) {
        if (env && env->fleet_forget)
            env->fleet_forget(env->ctx, id);   /* the 5 slot chains */
        t0 = 5;                          /* quirk #107 */
        e->owner = 0xff;
    } else {
        uint8_t m = e->owner;
        cur = env->merchant_fleet_head ? env->merchant_fleet_head(env->ctx, m) : NULL;
        if (cur) {
            while (*cur < s->ships_size) {
                if (*cur == id)
                    *cur = e->next_of_merchant;
                else
                    cur = &s->ships[*cur].next_of_merchant;
            }
        }
        e->owner = 0xff;
        if (env->merchant_fleet_changed)
            env->merchant_fleet_changed(env->ctx, m);
    }
    e->next_of_merchant = SHIPS_NONE;

    for (cur = &s->port_head; *cur < s->ships_size && *cur != id;
         cur = &s->ships[*cur].next)
        ;
    if (*cur >= s->ships_size)
        for (cur = &s->sea_head; *cur < s->ships_size && *cur != id;
             cur = &s->ships[*cur].next)
            ;
    if (*cur < s->ships_size) {
        *cur = e->next;
    } else if (env && env->town_ship_list) {
        for (t = t0; t < env->town_count; t++) {
            int found = 0, w;
            for (w = 0; w < 2; w++) {
                cur = env->town_ship_list(env->ctx, (uint16_t)t, w);
                if (!cur)
                    continue;
                for (; *cur < s->ships_size && *cur != id;
                     cur = &s->ships[*cur].next)
                    ;
                if (*cur < s->ships_size) {
                    *cur = e->next;
                    found = 1;
                }
            }
            if (found)
                break;
        }
    }

    if (e->convoy < s->ships_size && e->convoy < s->convoys_size) {
        for (cur = &s->convoys[e->convoy].members;
             *cur < s->ships_size && *cur != id; cur = &s->ships[*cur].next)
            ;
        if (*cur < s->ships_size) {
            *cur = e->next;
            convoy_resync(s, e->convoy);
        }
    }

    if (e->flags137 != 0) {
        e->next = s->free_ships_alt;
        s->free_ships_alt = id;
    } else {
        e->next = s->free_ships;
        s->free_ships = id;
    }
}

/* ---- storms (quirk #77) ------------------------------------------------ */

/* FUN_005051e0 — the Operation-0x78 handler. */
int ships_storm_spawn(ships_t *s, const ships_env_t *env,
                      uint16_t type, uint16_t duration, int16_t x, int16_t y)
{
    unsigned slot;
    uint16_t id;
    ship_t *e;

    for (slot = 0; slot < SHIPS_STORM_SLOTS; slot++) {
        if (s->storms[slot].entity >= s->ships_size)
            break;
    }
    if (slot == SHIPS_STORM_SLOTS)
        return -1;                       /* silently dropped: the registry
                                          * is the real storm cap */

    id = ships_alloc(s, SHIP_CLASS_STORM);
    if (id == SHIPS_NONE)
        return -1;
    e = &s->ships[id];

    s->storms[slot].entity = id;
    s->storms[slot].type = type;
    s->storms[slot].duration = duration;
    s->storms[slot].fade = 0;
    s->storms[slot].x = x;
    s->storms[slot].y = y;
    e->x = (uint32_t)(uint16_t)x << 16;
    e->y = (uint32_t)(uint16_t)y << 16;

    ships_order_splice(s, id, SHIPS_NONE);   /* clamps to the sea anchor */
    if (env && env->view_dirty)
        env->view_dirty(env->ctx);           /* retail [0x6cbdd8]+0x2b22=1 */
    return (int)slot;
}

/*
 * FUN_00505290 — storm avoidance for a ship with a side-record. NB:
 * unlike the movement step's latch-CLEAR, the latch check here does NOT
 * special-case latch==0 (retail asymmetry, kept).
 */
static void storm_avoid(ships_t *s, const ships_env_t *env, uint16_t id,
                        int16_t sx, int16_t sy)
{
    ship_t *e = &s->ships[id];
    ship_route_t *r = e->route;
    int32_t len, i;

    if (!r || r->len <= 0)
        return;
    len = r->len;
    if ((int32_t)e->waypoint >= len)
        return;
    /* first upcoming waypoint outside the storm's influence (>36 units) */
    for (i = e->waypoint; i < len; i++) {
        int32_t dx = sx - r->points[i][0];
        int32_t dy = sy - r->points[i][1];
        if (dx * dx + dy * dy > 0x510)
            break;
    }
    if (i >= len)
        return;
    /* already detoured here / heading into the box anyway? */
    if ((int32_t)e->avoid_latch < len) {
        int32_t dx = r->points[e->avoid_latch][0] - sx;
        int32_t dy = r->points[e->avoid_latch][1] - sy;
        if (dx < 0x25 && dx > -0x25 && dy < 0x25 && dy > -0x25)
            return;
    }

    if (!env || !env->nav_detour)
        return;                          /* no nav: whole avoid skipped */
    e->route_needs_free =
        env->nav_detour(env->ctx, e, sx, sy, (uint16_t)i);
    if (e->owner == env->player && env->view_drop_route)
        env->view_drop_route(env->ctx, id);
    e->vx = 0;
    e->vy = 0;
    e->avoid_latch = e->waypoint;
}

/*
 * Storm core damage: convoy members are clamped to 1 HP; a SOLO ship is
 * NOT clamped (retail asymmetry — storms can sink loners outright but
 * only soften convoys; quirk #77).
 */
static void storm_damage(ships_t *s, uint16_t victim, int shift)
{
    ship_t *v = &s->ships[victim];
    if (v->convoy < s->convoys_size) {
        convoy_t *c = &s->convoys[v->convoy];
        uint16_t m = c->members;
        c->flags32 |= 0x100u;
        while (m < s->ships_size) {
            ship_t *e = &s->ships[m];
            e->dirty |= SHIP_DIRTY_DAMAGE;
            e->health -= (int32_t)(e->max_health >> shift);
            if (e->health < 1)
                e->health = 1;
            m = e->next;
        }
    } else {
        v->dirty |= SHIP_DIRTY_DAMAGE;
        v->health -= (int32_t)(v->max_health >> shift);
    }
}

/* The fractional-rewind stall + convoy position sync (types 0/1). */
static void storm_stall(ships_t *s, uint16_t victim)
{
    ship_t *v = &s->ships[victim];
    if (v->vx != 0 || v->vy != 0) {
        uint32_t x = v->x, y = v->y;
        for (;;) {
            x -= (uint32_t)v->vx;
            y -= (uint32_t)v->vy;
            if (((v->x ^ x) & 0xffff0000u) || ((v->y ^ y) & 0xffff0000u))
                break;                   /* never cross a cell boundary */
            v->x = x;
            v->y = y;
        }
    }
    if (v->convoy < s->convoys_size) {
        uint16_t m = s->convoys[v->convoy].members;
        while (m < s->ships_size) {
            s->ships[m].x = v->x;
            s->ships[m].y = v->y;
            m = s->ships[m].next;
        }
    }
}

/* FUN_005053c0 — the storm tick (caller gates on `tick & 7 == 0`). */
void ships_storm_tick(ships_t *s, const ships_env_t *env)
{
    unsigned slot;

    for (slot = 0; slot < SHIPS_STORM_SLOTS; slot++) {
        storm_slot_t *st = &s->storms[slot];
        ship_t *e;
        int16_t sx, sy, ylo, yhi;
        uint16_t n;
        int pass;

        if (st->entity >= s->ships_size)
            continue;
        e = &s->ships[st->entity];
        e->status = SHIP_ST_STORM;
        sx = ship_ix(e);
        sy = ship_iy(e);
        ylo = (int16_t)(sy - 0x24);
        yhi = (int16_t)(sy + 0x24);

        /* the two order-list sweeps (prev = -x, next = +x) */
        for (pass = 0; pass < 2; pass++) {
            n = pass ? e->order_next : e->order_prev;
            while (n < s->ships_size) {
                ship_t *v = &s->ships[n];
                uint16_t victim = n;
                int16_t vx = ship_ix(v), vy = ship_iy(v);
                n = pass ? v->order_next : v->order_prev;

                if (!pass && vx < (int16_t)(sx - 0x24))
                    break;
                if (pass && (int16_t)(sx + 0x24) < vx)
                    break;
                if (vy < ylo || vy > yhi)
                    continue;

                if (v->side_record < s->side_count)
                    storm_avoid(s, env, victim, sx, sy);

                {
                    int32_t dx = sx - ship_ix(v);
                    int32_t dy = sy - ship_iy(v);
                    if (dx * dx + dy * dy >= 0x310)
                        continue;
                }
                if (st->type == 0) {
                    storm_damage(s, victim, 6);
                    storm_stall(s, victim);
                } else if (st->type == 1) {
                    storm_stall(s, victim);
                } else if (st->type == 2) {
                    storm_damage(s, victim, 5);
                }
            }
        }

        /* fade decay */
        if (st->fade != 0) {
            if (st->fade < 5) {
                st->fade = 0;
                if (env && env->view_dirty)
                    env->view_dirty(env->ctx);
            } else {
                st->fade -= 4;
            }
        }

        /* expiry */
        if (st->duration < 8) {
            uint16_t fade_was = st->fade;
            ships_order_unlink(s, st->entity);
            e->status = SHIP_ST_FREE;
            e->next = s->free_ships;
            s->free_ships = st->entity;
            st->entity = SHIPS_NONE;
            if (fade_was != 0 && env && env->view_dirty)
                env->view_dirty(env->ctx);
        } else {
            st->duration -= 8;
        }
    }
}

/* ---- movement (quirk #78) ---------------------------------------------- */

int ship_move_step(ships_t *s, const ships_env_t *env, uint16_t id,
                   uint32_t tick)
{
    ship_t *e = ship_at(s, id);
    ship_route_t *r;
    int16_t old_x, old_y;

    if (!e || !env)
        return 1;

    /* at-sea wear (quirk #78): real merchants only, every 4th tick */
    if (e->owner < env->merchant_count && (tick & 3) == 0)
        e->health -= 1;
    if (e->health < 1)
        return 0;                        /* the caller wrecks it */

    r = e->route;
    if (!r) {
        /* derelict recovery: AI merchants enqueue a synced sail-home op,
         * staggered by ship id (quirk #78) */
        if (e->owner < env->merchant_count &&
            env->merchant_is_ai && env->merchant_is_ai(env->ctx, e->owner)) {
            e->autoroute = 0;
            if (((id ^ tick) & 0x3f) == 0 && env->sim_live) {
                uint8_t town = e->dest_town;
                int16_t tx = 0, ty = 0;
                if (town >= env->town_count && env->merchant_home_town)
                    town = env->merchant_home_town(env->ctx, e->owner);
                if (env->town_approach &&
                    env->town_approach(env->ctx, town, &tx, &ty) &&
                    env->enqueue_op) {
                    uint16_t rec[5];
                    rec[0] = 0;          /* opcode 0: send ship to town */
                    rec[1] = id;
                    rec[2] = town;
                    rec[3] = (uint16_t)tx;
                    rec[4] = (uint16_t)ty;
                    env->enqueue_op(env->ctx, rec);
                }
                return 1;
            }
        }
        return 1;
    }

    old_x = ship_ix(e);
    old_y = ship_iy(e);
    e->x += (uint32_t)e->vx;
    e->y += (uint32_t)e->vy;
    if (old_x != ship_ix(e) || old_y != ship_iy(e))
        e->dirty |= SHIP_DIRTY_MOVED;

    if ((int32_t)e->waypoint >= r->len)
        return 1;                        /* past the end: inert (retail) */

    /* storm-avoid latch clears once >72 units from its waypoint */
    if (e->avoid_latch != 0 && (int32_t)e->avoid_latch < r->len) {
        int32_t dx = r->points[e->avoid_latch][0] - ship_ix(e);
        int32_t dy = r->points[e->avoid_latch][1] - ship_iy(e);
        if (dx > 0x48 || dx < -0x48 || dy > 0x48 || dy < -0x48)
            e->avoid_latch = 0;
    }

    /* exact integer hit on the current waypoint advances it */
    if (r->points[e->waypoint][0] != ship_ix(e) ||
        r->points[e->waypoint][1] != ship_iy(e))
        return 1;

    e->waypoint++;
    if ((int32_t)e->waypoint < r->len) {
        uint32_t speed;
        /* re-center the fraction just below the cell midpoint */
        e->x = (e->x & 0xffff0000u) | 0x7fffu;
        e->y = (e->y & 0xffff0000u) | 0x7fffu;
        speed = ship_speed(e);
        if (env->nav_aim)
            env->nav_aim(env->ctx, e, speed,
                         r->points[e->waypoint][0],
                         r->points[e->waypoint][1]);
        if ((e->anim_rate ^ speed) & ~0xfu)   /* retail compares raw speed
                                               * against the OLD anim rate */
            e->dirty |= SHIP_DIRTY_SPEED;
        e->anim_rate = (speed << 6) / 0x73 + 4;
        return 1;
    }

    /* route exhausted: resolve arrival */
    e->dirty |= SHIP_DIRTY_SPEED;
    e->vx = 0;
    e->vy = 0;
    e->anim_rate = 0;
    {
        int town = env->nav_pos_to_town
                       ? env->nav_pos_to_town(env->ctx, ship_ix(e), ship_iy(e))
                       : -1;
        if (town >= 0 && town < 0x28) {
            e->dirty |= SHIP_DIRTY_STATUS | SHIP_DIRTY_TOWN;
            if (e->autoroute == 0) {
                int16_t ax, ay;
                if (env->town_approach &&
                    env->town_approach(env->ctx, (uint8_t)town, &ax, &ay)) {
                    e->x = (uint32_t)(uint16_t)ax << 16;
                    e->y = (uint32_t)(uint16_t)ay << 16;
                }
                e->town = (uint8_t)town;
                return 0;                /* dock */
            }
            if (r->len > 1) {
                e->status = SHIP_ST_AUTOROUTE_ARRIVED;
                e->town = (uint8_t)town;
                return 0;
            }
            e->town = 0xff;
            e->dest_town = 0xff;
            return 1;
        }
    }
    /* open-sea endpoint: drop the route, notify a human owner */
    if (e->route_needs_free) {
        route_mem_free(env, r);
        e->route_needs_free = 0;
    }
    e->route = NULL;
    e->eta_tick = 0;
    if (e->owner == env->player && env->view_drop_route)
        env->view_drop_route(env->ctx, id);
    e->dirty |= SHIP_DIRTY_TOWN;
    if (e->owner < env->merchant_count && env->merchant_is_ai &&
        !env->merchant_is_ai(env->ctx, e->owner) && env->post_event)
        env->post_event(env->ctx, e->owner, 8, ship_ix(e), ship_iy(e), id);
    return 1;
}

/* ---- convoys — composable primitives (quirk-free leaf layer) ----------
 *
 * The convoy at-sea step (FUN_00502110) composes the functions below plus
 * the ship primitives above. Provenance FUN_00519c40 / FUN_00501be0 /
 * FUN_0050a240 / FUN_00505c30 / FUN_00501e10; full RE in
 * docs/findings/ships-convoys.md "Convoy movement".
 */

static convoy_t *convoy_at(ships_t *s, uint16_t cid)
{
    return (cid < s->convoys_size) ? &s->convoys[cid] : NULL;
}

/* FUN_00519c40 — leader-readiness gate. Pure; see ships.h for the predicate. */
int ship_is_ready(const ships_t *s, uint16_t id)
{
    const ship_t *e;
    if (id >= s->ships_size)             /* DEVIATION: retail trusts id */
        return 0;
    e = &s->ships[id];
    if (e->crew < 0x14)
        return 0;
    /* not in a convoy AND under half health -> unfit */
    if (e->convoy >= s->convoys_size &&
        e->health < (int32_t)(e->max_health >> 1))
        return 0;
    if (e->crew_need < 0x43)
        return 0;
    if (e->side_record >= s->side_count) /* must own a side-record */
        return 0;
    return e->autoroute == 0;
}

/*
 * FUN_00501be0 — re-derive convoy aggregate state from its members. `this`
 * (ecx) = the convoy. Two passes: (1) walk members accumulating type mask +
 * min speed and, at the leader, adopt its status/town/counter (with the
 * per-status remaps); (2) if a leader was found, propagate status/towns/
 * counter back to every member and sum same-owner capacity. The cursor is a
 * pointer to the current list link (starts at &members), so a `case 0x15`
 * (storm member) or `default` write to it edits the list in place.
 */
void convoy_resync(ships_t *s, uint16_t cid)
{
    convoy_t *c = convoy_at(s, cid);
    uint16_t *cursor;
    uint16_t m;
    int found = 0;

    if (!c)
        return;
    c->type_mask = 0;
    c->capacity  = 0;
    c->speed     = 0xffffffffu;

    cursor = &c->members;
    m = *cursor;
    if (m < s->ships_size) {
        do {
            ship_t *e = &s->ships[m];
            uint32_t sp = ship_speed(e);
            c->type_mask |= e->type;
            if (sp < c->speed)
                c->speed = sp;
            if (*cursor != c->leader)    /* not the leader: just advance */
                goto advance;

            c->flags32 |= 0x20u;         /* leader-found */
            switch (e->status) {
            case 0: case 1: case 2: case 3: case 4: case 5: case 6:
            case 0x0f: case 0x12: case 0x13: case 0x14:
                c->status = e->status;
                break;
            case 7: case 8: case 0x0c: case 0x0d: case 0x0e:
                c->status = 0;
                c->leader = SHIPS_NONE;
                goto reread;             /* dissolve */
            case 9:
                c->status = 9;
                break;
            case 0x0a:
                c->status = 0x0a;
                break;
            default:
                *cursor = SHIPS_NONE;    /* truncate the list here */
                goto reread;
            case 0x10:
                c->status = 0x0f;
                e->dirty |= SHIP_DIRTY_STATUS;
                e->status = 0x0f;
                break;
            case 0x11:
                c->status = 0x0f;
                c->leader = SHIPS_NONE;
                goto reread;
            case 0x15:                   /* storm member: unlink it */
                *cursor = e->next;
                goto reread;
            case 0x16:
                c->status = 0x16;
                break;
            }
            found = 1;
            c->owner     = e->owner;
            c->town      = e->town;      /* zero-extends the byte, like retail */
            c->prev_town = e->prev_town;
            c->dest_town = e->dest_town;
            c->counter   = e->counter;
        advance:
            cursor = &e->next;
        reread:
            m = *cursor;
        } while (m < s->ships_size);

        if (found) {
            m = c->members;
            while (m < s->ships_size) {
                ship_t *e = &s->ships[m];
                if (c->owner == e->owner)
                    c->capacity += e->capacity;
                else
                    c->flags &= 0xfffdu; /* mixed owner: clear all-same-owner */
                if ((uint16_t)e->town != c->town) {
                    e->dirty |= SHIP_DIRTY_TOWN;
                    e->town = (uint8_t)c->town;
                }
                if (c->status == 1) {
                    if (c->counter < e->counter)
                        c->counter = e->counter;
                } else {
                    e->counter = c->counter;
                }
                e->prev_town = c->prev_town;
                e->dest_town = c->dest_town;
                e->status    = c->status;
                m = e->next;
            }
            return;
        }
    }
    c->leader = SHIPS_NONE;              /* no leader among the members */
}

/* FUN_0050a240 — set every member's anim_rate/eta/anim_kind. */
void convoy_set_anim(ships_t *s, uint16_t cid, uint32_t eta,
                     uint32_t anim_rate, uint8_t anim_kind)
{
    convoy_t *c = convoy_at(s, cid);
    uint16_t m;

    if (!c)
        return;
    m = c->members;
    while (m < s->ships_size) {
        ship_t *e = &s->ships[m];
        m = e->next;                     /* retail reads next before writing */
        e->anim_rate = anim_rate;
        e->eta_tick  = eta;
        e->anim_kind = anim_kind;
    }
}

/* FUN_00505c30 — culled member -> lone wreck on the sea list. */
void convoy_wreck_to_sea(ships_t *s, uint16_t id)
{
    ship_t *e = ship_at(s, id);
    if (!e)
        return;
    ships_order_splice(s, id, s->sea_head);   /* splice at the sea anchor */
    ship_reweigh(s, id);
    e->next    = s->sea_head;                  /* push onto the sea list... */
    e->town    = 0xff;
    s->sea_head = id;                          /* ...as the new head */
}

/* FUN_00501e10 — dock-prep merchant-record touch (see ships.h). */
void convoy_dock_prep(ships_t *s, const ships_env_t *env, uint16_t cid,
                      uint16_t leader_id)
{
    convoy_t *c = convoy_at(s, cid);
    ship_t *leader = ship_at(s, leader_id);
    uint8_t lowner;
    uint16_t m;

    if (!c || !leader)
        return;
    if ((c->flags & 7) != 1)             /* retail gate: low 3 bits == 1 */
        return;
    lowner = leader->owner;
    if (lowner >= env->merchant_count)
        return;
    if (env->merchant_touch)
        env->merchant_touch(env->ctx, lowner);
    m = c->members;
    while (m < s->ships_size) {
        ship_t *e = &s->ships[m];
        if (e->owner != lowner && e->owner < env->merchant_count &&
            env->merchant_touch)
            env->merchant_touch(env->ctx, e->owner);
        m = e->next;
    }
}

/*
 * FUN_005017f0 — leader handover. `this` = the convoy. See ships.h for the
 * cascade. `in_order` (retail bVar3) tracks whether the lost leader was on
 * the x-order list, so a re-elected leader inherits its spot.
 */
int convoy_reelect_leader(ships_t *s, const ships_env_t *env, uint16_t cid)
{
    convoy_t *c = convoy_at(s, cid);
    uint16_t members, m;
    int in_order = 0;

    if (!c)
        return 0;
    members = c->members;
    if (members >= s->ships_size) {      /* no members left */
        c->leader = SHIPS_NONE;
        return 0;
    }

    if (c->leader < s->ships_size) {
        ship_t *old = &s->ships[c->leader];
        /* still alive + crewed AND still a member -> keep it */
        if (old->health > 0 && old->crew != 0) {
            m = members;
            while (m < s->ships_size) {
                if (m == c->leader)
                    return 1;
                m = s->ships[m].next;
            }
        }
        if (old->status == 0x0f || old->status == 0x10 ||
            old->status == 0x12) {
            in_order = (old->order_prev < s->ships_size ||
                        old->order_next < s->ships_size);
            ships_order_unlink(s, c->leader);
        }
    }

    if (c->owner < env->merchant_count) {
        /* PASS 1: a READY same-owner member inherits the leadership */
        m = members;
        while (m < s->ships_size) {
            ship_t *cand = &s->ships[m];
            if (m != c->leader && cand->owner == c->owner &&
                ship_is_ready(s, m)) {
                if (c->leader < s->ships_size) {   /* hand over the route slot */
                    ship_t *old = &s->ships[c->leader];
                    if (cand->trade_route < env->trade_route_count &&
                        env->trade_route_release)
                        env->trade_route_release(env->ctx, cand->trade_route);
                    cand->trade_route = old->trade_route;
                    old->trade_route = SHIPS_NONE;
                    cand->status |= (uint16_t)(old->status & 1);
                }
                c->leader = m;
                if (in_order)
                    ships_order_splice(s, m, SHIPS_NONE);
                return 1;
            }
            m = cand->next;
        }

        /* PASS 2: request regroup, then any same-owner member WITH a side-record */
        c->flags |= 0x10u;
        m = members;
        while (m < s->ships_size) {
            ship_t *cand = &s->ships[m];
            if (cand->owner == c->owner && cand->side_record < s->side_count) {
                c->leader = m;
                if (in_order)
                    ships_order_splice(s, m, SHIPS_NONE);
                return 1;
            }
            m = cand->next;
        }

        /* PASS 3: any same-owner member (no side-record) */
        m = members;
        while (m < s->ships_size) {
            ship_t *cand = &s->ships[m];
            if (cand->owner == c->owner) {
                c->leader = m;
                if (in_order)
                    ships_order_splice(s, m, SHIPS_NONE);
                return 0;
            }
            m = cand->next;
        }

        /* none: adopt the first member + its owner, request regroup */
        c->leader = members;
        c->owner  = s->ships[members].owner;
        c->flags32 |= 0x400u;
        return 0;
    }

    /* fleet-owned convoy: convoy.leader IS the cursor here (retail), so a
     * total failure advances it PAST the end -> leader >= ships_size, which
     * the caller reads as "no leader". PASS A: first healthy member with a
     * side-record. */
    c->leader = members;
    while (c->leader < s->ships_size) {
        ship_t *cand = &s->ships[c->leader];
        if (cand->health > 0 && cand->side_record < s->side_count) {
            c->flags &= 0xffefu;
            if (in_order)
                ships_order_splice(s, c->leader, SHIPS_NONE);
            return 1;
        }
        c->leader = cand->next;
    }
    /* PASS B: first healthy member, allocating it a side-record */
    c->leader = members;
    while (c->leader < s->ships_size) {
        ship_t *cand = &s->ships[c->leader];
        if (cand->health > 0) {
            if (env->side_record_alloc)
                cand->side_record = env->side_record_alloc(env->ctx);
            c->flags &= 0xffefu;
            if (in_order)
                ships_order_splice(s, c->leader, SHIPS_NONE);
            return 1;
        }
        c->leader = cand->next;
    }
    return 0;
}

/* set the integer half of a 16.16 position, preserving the fraction (retail
 * writes only the +0x1e/+0x22 u16 halves). */
static void ship_set_ix(ship_t *e, int16_t x)
{ e->x = (e->x & 0xffffu) | ((uint32_t)(uint16_t)x << 16); }
static void ship_set_iy(ship_t *e, int16_t y)
{ e->y = (e->y & 0xffffu) | ((uint32_t)(uint16_t)y << 16); }

/* stop every member: mark speed-dirty, zero velocity + anim (the driver's
 * no-route + open-sea-strand member sweep). */
static void convoy_stop_members(ships_t *s, convoy_t *c)
{
    uint16_t m = c->members;
    while (m < s->ships_size) {
        ship_t *e = &s->ships[m];
        m = e->next;                     /* retail reads next before writing */
        e->dirty |= SHIP_DIRTY_SPEED;
        e->vx = 0;
        e->vy = 0;
        e->anim_rate = 0;
    }
}

/* FUN_005029f0 — a convoy leaves on its Mediterranean expedition; see ships.h. */
void convoy_expedition_depart(ships_t *s, const ships_env_t *env, uint16_t cid,
                              uint32_t tick)
{
    convoy_t *c = convoy_at(s, cid);
    uint16_t m;

    if (!c)
        return;
    if (env->expedition_sched_alloc)                /* the type-18 scheduler record (the return) */
        env->expedition_sched_alloc(env->ctx, cid, tick);
    c->status = 0x13;
    ships_order_unlink(s, c->leader);
    if (env->view_expedition_event)
        env->view_expedition_event(env->ctx);
    /* an AI owner's travel gold (the player's comes from op 0x1e) */
    if (c->owner < env->merchant_count && env->merchant_is_ai &&
        env->merchant_is_ai(env->ctx, c->owner)) {
        int32_t gold = env->merchant_gold
                           ? env->merchant_gold(env->ctx, c->owner) : 0;
        if (gold < 0x9c41) {             /* < 40001 -> flat 10000 */
            c->payout = 0x2710;
        } else {
            int32_t bounty = gold >> 2;  /* else gold/4, clamped */
            if (bounty > 100000)
                bounty = 100000;
            c->payout = bounty;
            if (env->merchant_set_gold)
                env->merchant_set_gold(env->ctx, c->owner, gold - bounty);
        }
    }
    /* park every member off-map */
    m = c->members;
    while (m < s->ships_size) {
        ship_t *e = &s->ships[m];
        m = e->next;
        ship_set_ix(e, 30000);
        ship_set_iy(e, 30000);
        e->status = 0x13;
    }
}

/*
 * FUN_00502110 — the convoy at-sea step. `leader` (retail pbVar18) is the
 * ENTRY leader captured before any handover/cull; `c->leader` (retail
 * in_ECX+0x10) is the live field. Retail reuses param_1 (every32) as the
 * result byte, so `result` starts as every32 and the autoroute-blockaded
 * path returns it unchanged.
 */
int convoy_move_step(ships_t *s, const ships_env_t *env, uint16_t cid,
                     uint32_t tick, int every32)
{
    convoy_t *c = convoy_at(s, cid);
    uint16_t leader_id, *cursor, m;
    ship_t *leader;
    uint16_t moved = 0;                  /* retail local_24: 0x2000 if leader crossed a cell */
    uint32_t wear_phase, phase7f;
    int32_t ai_wear, lvx, lx, lvy, ly;
    int16_t old_ix, old_iy;
    ship_route_t *route;
    int result, town;

    if (!c || c->leader >= s->ships_size) /* DEVIATION: retail derefs unconditionally */
        return 0;
    leader_id = c->leader;
    leader = &s->ships[leader_id];
    result = every32;

    wear_phase = tick & 3;
    phase7f = tick & 0x7f;
    ai_wear = (phase7f == 0x28 || phase7f == 0x50 || phase7f == 0x78) ? 1 : 0;

    old_ix = ship_ix(leader);
    old_iy = ship_iy(leader);

    if (leader->health < 1)              /* leader lost this tick -> re-elect */
        convoy_reelect_leader(s, env, cid);

    /* leader move (drives the whole convoy's position) */
    lvx = leader->vx; lx = leader->x; lvy = leader->vy; ly = leader->y;
    leader->x = (uint32_t)(lx + lvx);
    leader->y = (uint32_t)(ly + lvy);
    if (old_ix != ship_ix(leader) || old_iy != ship_iy(leader))
        moved = SHIP_DIRTY_MOVED;

    /* member walk: propagate position, apply wear (quirk #78), cull the dead */
    cursor = &c->members;
    m = *cursor;
    while (m < s->ships_size) {
        ship_t *e = &s->ships[m];
        e->dirty |= moved;
        e->x = (uint32_t)(lx + lvx);
        e->y = (uint32_t)(ly + lvy);
        if (e->owner < env->merchant_count) {
            if (env->merchant_is_ai && env->merchant_is_ai(env->ctx, e->owner))
                e->health -= ai_wear;
            else
                e->health -= (wear_phase == 0) ? 1 : 0;
        } else {
            e->health -= ai_wear;
        }
        if (e->health < 1) {             /* CULL -> lone wreck on the sea list */
            uint16_t dead = *cursor;     /* = m */
            *cursor = e->next;           /* unlink from the member list */
            if (env->member_view_detach)
                env->member_view_detach(env->ctx, cid, dead);
            if (dead == c->leader) {
                ships_order_unlink(s, c->leader);
                c->leader = SHIPS_NONE;
            }
            e->health = 0;
            if (e->status != 0x12)
                e->status = 0x0f;
            e->dirty |= 0x160u;
            e->convoy = SHIPS_NONE;
            convoy_wreck_to_sea(s, dead);
        } else {                         /* alive: idle-age recovery at sea */
            if (every32) {
                e->idle_age -= 1;
                if ((uint8_t)(e->idle_age & 0xff) == 0xff) {
                    e->dirty |= SHIP_DIRTY_AGED;
                    if ((int8_t)((e->idle_age >> 8) & 0xff) < -1)
                        e->idle_age = (int16_t)((e->idle_age & 0x00ff) | 0xff00);
                }
            }
            cursor = &e->next;
        }
        m = *cursor;
    }

    /* arrival resolution — requires a surviving leader */
    if (c->leader >= s->ships_size)
        return 0;
    route = leader->route;
    if (!route) {                        /* no route: drift in place */
        if (leader->owner < env->merchant_count && env->merchant_is_ai &&
            env->merchant_is_ai(env->ctx, leader->owner) && env->drift_nudge) {
            uint16_t arg = env->town_count
                ? (uint16_t)(leader->prev_town % env->town_count) : 0;
            env->drift_nudge(env->ctx, leader_id, c->leader, arg);
        }
        c->flags32 |= 0x80u;
        convoy_stop_members(s, c);
        return 1;
    }
    if ((int32_t)leader->waypoint >= route->len) /* DEVIATION: retail indexes raw */
        return 1;
    if (route->points[leader->waypoint][0] != ship_ix(leader) ||
        route->points[leader->waypoint][1] != ship_iy(leader))
        return 1;                        /* current waypoint not yet reached */

    /* waypoint reached: stop, re-center the fraction, advance */
    leader->waypoint++;
    leader->vx = 0;
    leader->vy = 0;
    leader->x = (leader->x & 0xffff0000u) | 0x7fffu;
    leader->y = (leader->y & 0xffff0000u) | 0x7fffu;

    if ((int32_t)leader->waypoint < route->len) {   /* more waypoints */
        convoy_resync(s, cid);
        if (env->nav_aim)
            env->nav_aim(env->ctx, leader, c->speed,
                         route->points[leader->waypoint][0],
                         route->points[leader->waypoint][1]);
        convoy_set_anim(s, leader->convoy, leader->eta_tick,
                        (c->speed * 0x40) / 0x73 + 4, leader->anim_kind);
        return 1;
    }

    /* last waypoint -> resolve the endpoint to a town (clamp >= 0x28 -> -1) */
    town = env->nav_pos_to_town
               ? env->nav_pos_to_town(env->ctx, ship_ix(leader), ship_iy(leader))
               : -1;
    if (town > 0x27)
        town = -1;

    if (c->owner >= env->merchant_count) {           /* FLEET/neutral owner */
        ship_free_route(s, env, c->leader);
        leader->status = 0x12;
        c->status = 0x12;
        if (town >= 0 && town < (int)env->town_count &&
            c->prev_town != (uint8_t)town) {
            c->town = (uint16_t)town;
            return 0;
        }
        c->town = 0xff;
        return 1;
    }

    if (town < 0 || town >= (int)env->town_count) {  /* open sea (merchant owner) */
        if ((int32_t)leader->waypoint == route->len) {
            if (leader->route_needs_free) {
                route_mem_free(env, route);
                leader->route_needs_free = 0;
            }
            leader->route = NULL;
            leader->waypoint = 0;
            /* the expedition exit (an expedition destination set + the south-west x<0x82, 0x578<y<0x708 box) */
            if (c->exp_dest0_x < 0x7fff && ship_ix(leader) < 0x82 &&
                ship_iy(leader) > 0x578 && ship_iy(leader) < 0x708) {
                convoy_expedition_depart(s, env, cid, tick);
                if (c->owner == env->player && env->view_drop_route)
                    env->view_drop_route(env->ctx, c->leader);
                return 0;
            }
            convoy_stop_members(s, c);
            if (c->owner < env->merchant_count && env->merchant_is_ai &&
                !env->merchant_is_ai(env->ctx, c->owner) && env->post_event)
                env->post_event(env->ctx, c->owner, 3,
                                ship_ix(leader), ship_iy(leader), c->leader);
        }
        result = 1;
        goto tail;
    }

    /* arrived at a valid town (merchant owner) */
    ship_free_route(s, env, c->leader);
    convoy_set_anim(s, leader->convoy, 0, 0, leader->anim_kind);   /* stop members */

    if (leader->autoroute != 0) {                    /* AUTOROUTE arrival */
        uint32_t tf = env->town_flags
                          ? env->town_flags(env->ctx, (uint8_t)town) : 0;
        if ((tf & 0x4000000u) != 0x4000000u) {       /* not fully blockaded */
            c->prev_town = (uint8_t)town;
            c->status = 0x14;
            c->dest_town = 0xff;
            c->town = (tf & 0x200u) ? (uint16_t)(town & 0xff) : 0x00ff;
            m = c->members;
            while (m < s->ships_size) {
                ship_t *e = &s->ships[m];
                e->dirty |= 0x28u;
                e->town = (uint8_t)c->town;
                e->dest_town = 0xff;
                e->counter = 0;
                e->status = 0x14;
                m = e->next;
            }
            return 0;
        }
        /* fully blockaded autoroute: notify a human owner, else silent */
        if (env->merchant_is_ai && !env->merchant_is_ai(env->ctx, c->owner) &&
            env->post_event)
            env->post_event(env->ctx, c->owner, 3,
                            ship_ix(leader), ship_iy(leader), c->leader);
        goto tail;                       /* result stays every32 (retail quirk) */
    }

    /* normal (non-autoroute) arrival */
    {
        uint32_t tf = env->town_flags
                          ? env->town_flags(env->ctx, (uint8_t)town) : 0;
        int dock_ok = ((tf & 0x4000200u) == 0) &&
                      (((tf & 0x400u) == 0) ||
                       (leader->owner >= env->merchant_count) ||  /* retail: LEADER owner */
                       ((leader->flags136 & 1) != 1));
        if (dock_ok) {                   /* DOCK */
            c->town = (uint16_t)town;
            c->status = 3;
            c->counter = 0;
            c->dest_town = (uint8_t)town;
            m = c->members;
            while (m < s->ships_size) {
                ship_t *e = &s->ships[m];
                e->dirty |= 0x28u;
                e->town = (uint8_t)town;
                e->dest_town = (uint8_t)town;
                e->counter = 0;
                e->status = 3;
                m = e->next;
            }
            convoy_dock_prep(s, env, cid, leader_id);
            result = 0;
            c->flags32 |= 8u;
            goto tail;
        }
        /* BLOCKADED: notify (human autotrade / human at dest / else drift) */
        if (c->owner < env->merchant_count) {
            int is_human = env->merchant_is_ai &&
                           !env->merchant_is_ai(env->ctx, c->owner);
            if (is_human && (c->flags & 2)) {
                if ((leader->flags136 & 1) == 1 && env->human_notify)
                    env->human_notify(env->ctx, leader_id, c->leader);
                if (leader->dest_town == (uint8_t)town) {
                    if (env->post_event)
                        env->post_event(env->ctx, c->owner, 3,
                                        ship_ix(leader), ship_iy(leader),
                                        c->leader);
                    leader->flags136 &= 0xfcu;
                }
            } else if (env->drift_nudge) {
                env->drift_nudge(env->ctx, leader_id, c->leader, (uint16_t)town);
            }
        }
        /* (retail's fleet-owner else FUN_005172a0 is unreachable here) */
        c->prev_town = (uint8_t)town;
        m = c->members;
        while (m < s->ships_size) {
            ship_t *e = &s->ships[m];
            e->prev_town = c->prev_town;
            m = e->next;
        }
        c->town = 0xff;
    }
    result = 1;

tail:
    if (c->owner == env->player && env->view_drop_route)
        env->view_drop_route(env->ctx, c->leader);
    return result;
}

/* ═══════════════════ the convoy pump (FUN_00506720's convoy walk) ═══════
 *
 * Full RE (pm121): findings/ships-convoys.md "Convoy pump". Provenance
 * FUN_00519ba0 / FUN_00519c90 / FUN_00509f80 / FUN_0050a3d0 / FUN_0050a580 /
 * FUN_00501eb0 / FUN_00503cf0 / FUN_00503930 / FUN_00503b50 (conditions) /
 * FUN_00506720 (the walk). The piracy band (0x50d9e0/0x515360/0x505c90/
 * 0x50bc40), the trade-route exec band (0x503230, 0x6130b0...) and the AI
 * brain (0x518b80/0x519b50) stay behind seams.
 */

static int merchant_is_ai(const ships_env_t *env, uint8_t m)
{
    return env->merchant_is_ai && env->merchant_is_ai(env->ctx, m);
}

/* FUN_00519ba0 — fit to put to sea (the ship_is_ready sibling). */
int ship_can_sail(const ships_t *s, const ships_env_t *env, uint16_t id)
{
    const ship_t *e;
    if (id >= s->ships_size)
        return 0;                        /* DEVIATION: retail trusts the id */
    e = &s->ships[id];
    if (e->crew < ship_min_crew[e->type & 3])
        return 0;
    if ((int8_t)(e->idle_age >> 8) <= 0) /* retail reads +0x3f as a char */
        return 0;
    if ((int32_t)e->load > (int32_t)e->capacity)
        return 0;
    if (e->side_record < s->side_count && e->health * 5 < (int32_t)e->max_health)
        return 0;
    if (e->status == 7 || e->status == 9 ||
        (e->status >= 0xc && e->status <= 0xe) || e->status >= 0x11)
        return 0;
    if (e->town < env->town_count && env->town_flags &&
        (env->town_flags(env->ctx, e->town) & 0x4000200u))
        return 0;
    return 1;
}

/* FUN_00509030 — every ship on route stop `from` moves to `to`. */
void ships_route_rename(ships_t *s, uint16_t from, uint16_t to)
{
    uint16_t i;
    for (i = 0; i < s->ships_size; i++)
        if (s->ships[i].trade_route == from)
            s->ships[i].trade_route = to;
}

static route_stop_t *route_stop(const ships_env_t *env, uint16_t idx)
{
    return env->route_stop ? env->route_stop(env->ctx, idx) : NULL;
}

/* the route switches itself off: autotrade bits cleared, the view flag, the
 * notice (518860's three tails) */
static void autotrade_off(ship_t *e, const ships_env_t *env, uint16_t id,
                          uint16_t code)
{
    e->flags136 &= 0xfc;
    e->dirty |= SHIP_DIRTY_STORMOFF;     /* byte +0x3d |= 8 */
    if (env->route_notice)
        env->route_notice(env->ctx, e->owner, e->town, code, id);
}

/*
 * FUN_00518860 — the autotrade executor (thiscall ship, arg = the ship id,
 * which retail passes on to the notice and the departure).
 *  1. FUN_00535400: clear the owner's presence mark in the town.
 *  2. Dead stops (town >= town count) are unlinked: the ship moves to the
 *     stop's next (0xffff for a one-stop ring), every ship on the stop
 *     follows (FUN_00509030), the record is freed (FUN_004d4e80). No live
 *     stop left -> the route switches off, notice 0.
 *  3. A stop in another town: sail there (status 2, dest = the stop's town).
 *  4. Here: a stop flagged "repair" goes to the yard when the town's yard
 *     repairs (+0x76c & 0x40) and the ship is under 90 % (9·hpmax > 10·hp,
 *     signed); the repair order returns early. A town without the yard
 *     consumes the flag (byte -1).
 *  5. Trade (FUN_005308a0 + FUN_004d5200), status 1, the in-port wait:
 *     counter = 0x40 once the idle age's high byte is >= 2, else counter +=
 *     0x500 - idle_age; that byte is raised to at least 1.
 *  6. Unfit to sail -> off with 0x23 (hp < hpmax/10, signed), 0x28 (crew
 *     under the type's minimum) or 0. Else walk the ring from the stop for
 *     the next stop worth it (FUN_004d5ab0) and sail (FUN_005172a0); a full
 *     lap without one -> off, 0x24 ("no destination specified").
 */
void ship_autotrade_step(ships_t *s, const ships_env_t *env, uint16_t id)
{
    ship_t *e = ship_at(s, id);
    route_stop_t *r;
    uint16_t cur, start;
    int8_t age;

    if (!e)
        return;                          /* DEVIATION: retail trusts the id */
    if (env->presence_clear)
        env->presence_clear(env->ctx, e->town, e->owner);

    for (;;) {
        cur = e->trade_route;
        if (cur >= env->trade_route_count || !(r = route_stop(env, cur))) {
            autotrade_off(e, env, id, 0);
            return;
        }
        if (r->town < env->town_count)
            break;
        e->trade_route = (r->next == cur) ? 0xffff : r->next;
        ships_route_rename(s, cur, e->trade_route);
        if (env->route_stop_free)
            env->route_stop_free(env->ctx, cur);
    }

    if (r->town != e->town) {
        e->dest_town = r->town;
        e->status = 2;
        e->prev_town = e->town;
        return;
    }

    if (r->flags & 1) {
        uint32_t tf = env->town_flags76c
                          ? env->town_flags76c(env->ctx, e->town) : 0;
        if (tf & 0x40) {
            if ((int32_t)(9u * e->max_health) > (int32_t)(10u * (uint32_t)e->health) &&
                env->yard_repair && env->yard_repair(env->ctx, e->town, id))
                return;
        } else {
            r->flags = (uint8_t)(r->flags - 1);
        }
    }

    e->prev_town = e->town;
    if (env->route_trade)
        env->route_trade(env->ctx, id);
    age = (int8_t)((uint16_t)e->idle_age >> 8);   /* read after the trade */
    e->status = 1;
    if (age >= 2)
        e->counter = 0x40;
    else
        e->counter = (uint16_t)(e->counter + 0x500 - (uint16_t)e->idle_age);
    if (age < 1)
        e->idle_age = (int16_t)(((uint16_t)e->idle_age & 0xff) | 0x100);

    if (!ship_can_sail(s, env, id)) {
        uint16_t code;
        if (e->health < (int32_t)e->max_health / 10)
            code = 0x23;
        else if (e->crew < ship_min_crew[e->type & 3])
            code = 0x28;
        else
            code = 0;
        autotrade_off(e, env, id, code);
        return;
    }

    start = e->trade_route;
    for (;;) {
        r = route_stop(env, e->trade_route);
        if (!r) {                        /* DEVIATION: retail trusts the ring */
            autotrade_off(e, env, id, 0x24);
            return;
        }
        e->trade_route = r->next;
        if (e->trade_route == start) {
            autotrade_off(e, env, id, 0x24);
            return;
        }
        if (env->route_stop_ok && env->route_stop_ok(env->ctx, id)) {
            r = route_stop(env, e->trade_route);
            if (!r) {
                autotrade_off(e, env, id, 0x24);
                return;
            }
            e->dest_town = r->town;
            if (env->sail_to)
                env->sail_to(env->ctx, id, r->town);
            return;
        }
    }
}

/*
 * FUN_00503230 — a convoy on a trade route (thiscall convoy; the ship walk's
 * route_continue). The route lives on the LEADER (trade_route = the ring stop,
 * flags136 bit0), the convoy trades as one (rd-route-convoy, 2026-11-14).
 *  At the stop's town (convoy town == stop town):
 *   1. a "repair" stop (+3 bit0) in a yard town (+0x76c & 0x40): a member
 *      under 90 % (9·hpmax > 10·hp, signed) puts the convoy in status 4; a
 *      yard-less town consumes the flag (byte − 1). Status 4: the leader's
 *      repair order (FUN_0052acd0) → flags136 := 2 and out; refused → 0.
 *   2. a scratch copy of the stop (a fresh ring record, a one-record ring,
 *      flags 0) carries the stop's per-good amounts (+0x7c) across the
 *      members: each same-owner member (member-list order) trades on it
 *      (FUN_004d5200 with the owner's office in the stop's town), its route
 *      swapped to the copy and back (the leader to the real stop; a member
 *      borrows the leader's side record for the trade when it has none). The
 *      cargo deltas feed the copy's amounts (+= delta where the limit +0x1c
 *      is > 0 — a buy —, else −= delta). A report stop (+3 bit2) collects
 *      the members' route_income. The in-port wait = max(64, 1280 − idle_age)
 *      over members whose idle-age byte is < 2. The copy is freed.
 *   3. → the departure (below), after the report record if flagged.
 *  Elsewhere: an unfit leader stops the route (0x22). Otherwise the first
 *   same-owner member for which the leader's current stop is worth it
 *   (FUN_004d5ab0, run with the member on the leader's stop) sets the leader
 *   status 1 / counter 1 / dest = the stop's town; none → the departure.
 *  Departure: an unfit leader stops the route (0x22); else walk the ring from
 *   the leader's stop: the first next stop worth it for some member → convoy
 *   + leader status 1, counter = the wait, dest, sail (FUN_005172a0); a full
 *   lap → off, notice 0x25. A member owned by another merchant ends a member
 *   walk as if the stop were worth it (retail's `break`).
 */
static uint8_t *rstop_raw(const ships_env_t *env, uint16_t idx)
{
    return (uint8_t *)route_stop(env, idx);
}
static void convoy_route_off(ship_t *lead, const ships_env_t *env,
                             uint16_t code, uint16_t leader_id)
{
    lead->dirty |= SHIP_DIRTY_STORMOFF;  /* byte +0x3d |= 8 */
    lead->flags136 &= 0xfc;
    if (env->route_notice)
        env->route_notice(env->ctx, lead->owner, lead->town, code, leader_id);
}
/* one member walk: is the leader's current stop worth it for some member?
 * 1 = yes (or a member of another owner ended the walk), 0 = no member. */
static int convoy_route_any_ok(ships_t *s, const ships_env_t *env,
                               const convoy_t *c, const ship_t *lead)
{
    uint16_t m = c->members;
    while (m < s->ships_size) {
        ship_t *e = ship_at(s, m);
        int ok;
        if (!e || e->owner != c->owner)
            return 1;
        if (m != c->leader) {
            if (env->route_ring_free)
                env->route_ring_free(env->ctx, e->trade_route);
            e->trade_route = 0xffff;
        }
        e->trade_route = lead->trade_route;
        ok = env->route_stop_ok ? env->route_stop_ok(env->ctx, m) : 0;
        if (m != c->leader)
            e->trade_route = 0xffff;
        if (ok)
            return 1;
        m = e->next;
    }
    return 0;
}
void convoy_route_continue(ships_t *s, const ships_env_t *env, uint16_t cid)
{
    convoy_t *c;
    ship_t *lead;
    uint8_t *stop, *copy;
    uint16_t stop_idx, copy_idx, wait = 64, start;
    int report, office;
    int32_t income = 0;

    if (cid >= s->convoys_size)
        return;                          /* DEVIATION: retail trusts the id */
    c = &s->convoys[cid];
    lead = ship_at(s, c->leader);
    if (!lead)
        return;                          /* DEVIATION */
    stop_idx = lead->trade_route;
    stop = rstop_raw(env, stop_idx);
    if (!stop)
        return;                          /* DEVIATION: retail trusts the ring */
    report = (stop[3] & 4) == 4;

    if (c->town == stop[2]) {
        if (stop[3] & 1) {
            uint32_t tf = env->town_flags76c
                              ? env->town_flags76c(env->ctx, (uint8_t)c->town) : 0;
            if (tf & 0x40) {
                for (uint16_t m = c->members; m < s->ships_size; ) {
                    ship_t *e = ship_at(s, m);
                    if (!e)
                        break;
                    if ((int32_t)(9u * e->max_health) > (int32_t)(10u * (uint32_t)e->health))
                        c->status = 4;
                    m = e->next;
                }
            } else {
                stop[3] = (uint8_t)(stop[3] - 1);
            }
        }
        if (c->status == 4) {
            if (env->yard_repair && env->yard_repair(env->ctx, (uint8_t)c->town, c->leader)) {
                lead->flags136 = 2;
                return;
            }
            c->status = 0;
        }
        copy_idx = env->route_stop_alloc ? env->route_stop_alloc(env->ctx) : 0xffff;
        copy = rstop_raw(env, copy_idx);
        if (!copy)
            return;                      /* DEVIATION: retail writes through the -1 */
        memmove(copy, stop, ROUTE_STOP_SIZE);
        copy[3] = 0;
        copy[0] = (uint8_t)copy_idx;
        copy[1] = (uint8_t)(copy_idx >> 8);
        office = env->route_office ? env->route_office(env->ctx, c->owner, copy[2]) : 0;
        for (uint16_t m = c->members; m < s->ships_size; ) {
            ship_t *e = ship_at(s, m);
            if (!e)
                break;
            if (e->owner == c->owner) {
                int32_t before[24];
                uint16_t saved = e->trade_route;
                memcpy(before, e->wares, sizeof before);
                e->trade_route = copy_idx;
                if (e->side_record >= s->side_count)
                    e->side_record = lead->side_record;
                if (env->route_trade_office)
                    env->route_trade_office(env->ctx, m, office);
                if (m == c->leader) {
                    e->trade_route = stop_idx;
                } else {
                    e->trade_route = saved;
                    if (e->side_record == lead->side_record)
                        e->side_record = 0xffff;
                }
                for (int g = 0; g < 24; g++) {
                    int32_t lim, acc;
                    if (before[g] == e->wares[g])
                        continue;
                    memcpy(&lim, copy + 0x1c + 4 * g, 4);
                    memcpy(&acc, copy + 0x7c + 4 * g, 4);
                    if (lim > 0)
                        acc = (int32_t)((uint32_t)acc + (uint32_t)e->wares[g] - (uint32_t)before[g]);
                    else
                        acc = (int32_t)((uint32_t)acc + (uint32_t)before[g] - (uint32_t)e->wares[g]);
                    memcpy(copy + 0x7c + 4 * g, &acc, 4);
                }
                if (report) {
                    income = (int32_t)((uint32_t)income + (uint32_t)e->route_income);
                    e->route_income = 0;
                }
                if ((int8_t)((uint16_t)e->idle_age >> 8) < 2 &&
                    wait < (uint16_t)(1280 - (uint16_t)e->idle_age))
                    wait = (uint16_t)(1280 - (uint16_t)e->idle_age);
            }
            m = e->next;
        }
        if (env->route_ring_free)
            env->route_ring_free(env->ctx, copy_idx);
    } else {
        report = 0;
        if (!ship_can_sail(s, env, c->leader)) {
            convoy_route_off(lead, env, 0x22, c->leader);
            return;
        }
        if (c->members < s->ships_size) {
            if (convoy_route_any_ok(s, env, c, lead)) {
                uint8_t *r;
                lead->status = 1;
                lead->counter = 1;
                r = rstop_raw(env, lead->trade_route);
                if (r) {
                    lead->dest_town = r[2];
                    lead->brain_dest = r[2];
                }
                return;
            }
        }
    }

    /* the departure (retail LABEL_35) */
    if (report && env->route_report) {
        const uint8_t *sr = env->side_rec ? env->side_rec(env->ctx, lead->side_record) : NULL;
        uint16_t w10 = sr ? (uint16_t)(sr[3] + (sr[2] << 8)) : 0;
        env->route_report(env->ctx, c->owner, lead->town,
                          (uint16_t)(lead->loss_arg | 0x8000), w10, income);
    }
    if (!ship_can_sail(s, env, c->leader)) {
        convoy_route_off(lead, env, 0x22, c->leader);
        return;
    }
    start = lead->trade_route;
    for (;;) {
        uint8_t *r = rstop_raw(env, lead->trade_route);
        if (!r) {                        /* DEVIATION: retail trusts the ring */
            convoy_route_off(lead, env, 0x25, c->leader);
            return;
        }
        lead->trade_route = (uint16_t)(r[0] | (r[1] << 8));
        if (lead->trade_route == start) {
            convoy_route_off(lead, env, 0x25, c->leader);
            return;
        }
        if (c->members < s->ships_size && convoy_route_any_ok(s, env, c, lead))
            break;
    }
    c->status = 1;
    lead->status = 1;
    lead->counter = wait;
    {
        uint8_t *r = rstop_raw(env, lead->trade_route);
        uint8_t t = r ? r[2] : 0xff;
        lead->dest_town = t;
        lead->brain_dest = t;
        if (env->sail_to)
            env->sail_to(env->ctx, c->leader, t);
    }
}

/* FUN_00519c90 — finish docking (per ship; convoy case 3 runs it per member). */
void ship_finish_dock(ships_t *s, const ships_env_t *env, uint16_t id,
                      uint32_t tick)
{
    ship_t *e = ship_at(s, id);
    if (!e)
        return;                          /* DEVIATION: retail trusts the id */
    e->dirty |= SHIP_DIRTY_STATUS;
    e->status = SHIP_ST_IDLE;
    e->anim_rate = 0;
    e->depart_tick = tick;
    /* retail: arrivals at the town; both ledgers at the DEST town lose the
     * cargo (+0x670 clamped at 0, +0x370 not) — no bound checks */
    if (env->town_arrivals)
        ++*env->town_arrivals(env->ctx, e->town);
    if (env->town_ledger) {
        int32_t *exp = env->town_ledger(env->ctx, e->dest_town, 1);
        int32_t *out = env->town_ledger(env->ctx, e->dest_town, 0);
        for (int g = 0; g < 24; g++) {
            exp[g] -= e->wares[g];
            out[g] -= e->wares[g];
            if (exp[g] < 0)
                exp[g] = 0;
        }
    }
    if (e->owner < env->merchant_count && !merchant_is_ai(env, e->owner) &&
        (e->flags136 & 1) == 0 && e->convoy >= s->convoys_size &&
        env->post_event)
        env->post_event(env->ctx, e->owner, 5, 0, (int16_t)e->town, id);
    e->counter = 0;
}

/* FUN_00509f80 — pop `id` out of its convoy, re-place it by convoy status. */
void convoy_release_member(ships_t *s, const ships_env_t *env, uint16_t id)
{
    ship_t *e = ship_at(s, id);
    convoy_t *c;
    uint16_t cid, *pc, m;
    int release_rest = 0;

    if (!e || e->convoy >= s->convoys_size)
        return;
    cid = e->convoy;
    c = &s->convoys[cid];
    switch (c->status) {                 /* retail's outer gate */
    case 0x00: case 0x01: case 0x02: case 0x03:
    case 0x04: case 0x05: case 0x0f: case 0x12:
        break;
    default:
        return;
    }

    pc = &c->members;                    /* unlink from the member chain */
    m = *pc;
    while (m < s->ships_size) {
        if (m == id) { *pc = e->next; break; }
        pc = &s->ships[m].next;
        m = *pc;
    }
    e->dirty |= 0x1068u;
    e->convoy = SHIPS_NONE;
    if (e->side_record >= s->side_count)
        e->autoroute = 0;

    switch (c->status) {
    case 0x00: case 0x01: case 0x04:     /* in-port: same status, convoy town */
        e->status = c->status;
        e->counter = 0;
        e->dest_town = e->prev_town = e->town = (uint8_t)c->town;
        e->next = s->port_head;
        s->port_head = id;
        return;                          /* retail skips the 0x4000 mark */
    case 0x02: case 0x03:                /* countdown remap onto the port list */
        if (id == c->leader) {
            e->status = c->status;
            e->prev_town = e->town = (uint8_t)c->town;
            e->dest_town = c->dest_town;
            release_rest = 1;
        } else {
            e->status = SHIP_ST_DOCK;
            if (c->status == 0x03)
                e->counter = c->counter;
            else
                e->counter = (c->counter < 0x40)
                             ? (uint16_t)(0x40 - c->counter) : 0;
            e->prev_town = e->town = (uint8_t)c->town;
            e->dest_town = (uint8_t)c->town;
        }
        e->next = s->port_head;
        s->port_head = id;
        break;
    case 0x05:
        e->status = SHIP_ST_IDLE;
        e->counter = 0;
        e->dest_town = e->prev_town = e->town = (uint8_t)c->town;
        e->next = s->port_head;
        s->port_head = id;
        return;                          /* retail skips the 0x4000 mark */
    case 0x0f:                           /* at sea: splice after the leader */
        if (id != c->leader) {
            ships_order_splice(s, id, c->leader);
            e->anim_rate = 0;
            e->vx = 0;
            e->vy = 0;
        }
        release_rest = (id == c->leader);
        e->next = s->sea_head;
        s->sea_head = id;
        e->status = SHIP_ST_SAILING;
        e->town = 0xff;
        break;
    case 0x12:
        convoy_reelect_leader(s, env, cid);
        break;
    }
    c->flags32 |= 0x4000u;
    if (release_rest) {
        while (c->members < s->ships_size) {
            uint16_t head = c->members;
            convoy_release_member(s, env, head);
            if (c->members == head)      /* DEVIATION: retail would spin */
                break;
        }
    }
}

/* FUN_0050a3d0 — free the convoy record (remaining members are DESTROYED). */
void convoy_free(ships_t *s, const ships_env_t *env, uint16_t cid)
{
    convoy_t *c = convoy_at(s, cid);
    uint16_t m, *pc, f;

    if (!c)
        return;                          /* DEVIATION: retail trusts the id */
    if (env->view_convoy_close)
        env->view_convoy_close(env->ctx, cid);
    m = c->members;
    c->members = SHIPS_NONE;
    while (m < s->ships_size) {
        uint16_t nx = s->ships[m].next;
        ships_free(s, env, m);
        m = nx;
    }
    pc = &s->convoy_head;                /* unlink from the active list */
    while (*pc < s->convoys_size) {
        if (*pc == cid) { *pc = c->next; break; }
        pc = &s->convoys[*pc].next;
    }
    for (f = s->free_convoys; f < s->convoys_size; f = s->convoys[f].next)
        if (f == cid) {                  /* already free: just re-mark */
            c->status = 0xff;
            return;
        }
    c->next = s->free_convoys;
    s->free_convoys = cid;
    c->status = 0xff;
}


/* FUN_0050a580 — disband + the convoy-captain freight settlement. */
void convoy_disband(ships_t *s, const ships_env_t *env, uint16_t cid)
{
    convoy_t *c = convoy_at(s, cid);
    uint16_t m;
    uint8_t rec[16];                     /* retail's stack record (0x51a850 ctor) */
    unsigned n33 = 0;                    /* retail local_48 */

    if (!c)
        return;
    memset(rec, 0, sizeof rec);
    rec[1] = 0x80; rec[2] = 0xff; rec[3] = 0xff; rec[4] = 0xff; rec[5] = 0xff;
    if (env->view_convoy_close)
        env->view_convoy_close(env->ctx, cid);

    if (c->status == 6) {                /* moored: back onto the active list */
        uint16_t *p = env->town_convoy_list
                      ? env->town_convoy_list(env->ctx, c->town) : NULL;
        if (p) {
            while (*p != cid) {
                if (*p >= s->convoys_size)
                    return;              /* retail bails when not on the list */
                p = &s->convoys[*p].next;
            }
            *p = c->next;
        }
        c->next = s->convoy_head;
        s->convoy_head = cid;
        c->status = 0;
        c->counter = 0;
        for (m = c->members; m < s->ships_size; m = s->ships[m].next) {
            ship_t *e = &s->ships[m];
            e->dirty |= SHIP_DIRTY_STATUS;
            e->status = SHIP_ST_IDLE;
            e->counter = 0;
        }
    }

    if (c->owner >= env->merchant_count || (c->flags & 2)) {
        while (c->members < s->ships_size) {
            uint16_t head = c->members;
            convoy_release_member(s, env, head);
            if (c->members == head)
                break;                   /* DEVIATION: retail would spin */
        }
    } else if (c->town < env->town_count && c->town == c->dest_town &&
               c->prev_town != c->dest_town) {
        /* back at the destination of a real leg: the captain service is
         * settled (prev == dest joins the plain release below, asm 0x50a712) */
        uint32_t total = 0;
        {
            int x;
            uint16_t w35, w36, w37;
            uint32_t sum = 0;
            if (c->prev_town >= env->town_count)
                c->prev_town = 0;
            x = (int)(int64_t)sqrt((double)(20 * (env->town_distance
                    ? (env->town_distance(env->ctx, c->prev_town, (uint8_t)c->town) & 0xff)
                    : 0xff)));
            w35 = (c->leader < s->ships_size) ? s->ships[c->leader].loss_arg
                                              : (uint16_t)0xffff;
            if (c->owner >= env->merchant_count) {   /* (unreachable here) */
                w36 = 1; w37 = 0;
            } else {
                const uint8_t *mr = env->merchant_raw
                                    ? env->merchant_raw(env->ctx, c->owner) : NULL;
                w36 = mr ? (uint16_t)(mr[0x1a] + (mr[0x39c + mr[0x19]] << 8)) : 0;
                w37 = mr ? (uint16_t)(mr[0x1d] + (mr[0x1c] << 8)) : 0;
            }
            m = c->members;
            while (m < s->ships_size) {
                uint8_t ow = s->ships[m].owner;
                if (ow == c->owner || ow >= env->merchant_count) {
                    convoy_release_member(s, env, m);
                    if (c->members == m)
                        break;           /* DEVIATION: retail would spin */
                } else {
                    uint32_t v19 = 0;
                    n33 = 0;
                    while (m < s->ships_size) {
                        ship_t *e = &s->ships[m];
                        if (e->owner == ow) {
                            int32_t cv = e->cargo_value;
                            v19 += (uint32_t)(cv >= 100 ? cv : 100);
                            n33++;
                            convoy_release_member(s, env, m);
                            if (c->members == m)
                                break;   /* DEVIATION guard */
                            m = c->members;   /* retail restarts at the head */
                        } else {
                            m = e->next;
                        }
                    }
                    if (v19 != 0)        /* unsigned, as retail */
                        v19 = 10u * (((uint32_t)x * (uint32_t)(int64_t)sqrt((double)v19) + 99u) / 100u);
                    if (env->merchant_ledger)
                        env->merchant_ledger(env->ctx, ow, 0, (int32_t)v19);
                    if (env->merchant_gold && env->merchant_set_gold)
                        env->merchant_set_gold(env->ctx, ow,
                            env->merchant_gold(env->ctx, ow) - (int32_t)v19);
                    sum += v19;
                    if (!merchant_is_ai(env, ow) && env->chronicle) {
                        rec[4] = 0x32;
                        rec[5] = c->dest_town;
                        memcpy(rec + 8, &(uint16_t){ (uint16_t)v19 }, 2);
                        memcpy(rec + 10, &w35, 2);
                        memcpy(rec + 12, &w36, 2);
                        memcpy(rec + 14, &w37, 2);
                        env->chronicle(env->ctx, ow, rec);
                    }
                }
                m = c->members;
            }
            total = sum;
        }
        if (env->captain_repute)
            env->captain_repute(env->ctx, c->owner, (int)n33, 1);
        if (env->merchant_gold && env->merchant_set_gold)
            env->merchant_set_gold(env->ctx, c->owner,
                env->merchant_gold(env->ctx, c->owner) + (int32_t)total);
        if (env->merchant_ledger)
            env->merchant_ledger(env->ctx, c->owner, 1, (int32_t)total);
        if (!merchant_is_ai(env, c->owner) && env->chronicle) {
            uint16_t w35 = (c->leader < s->ships_size) ? s->ships[c->leader].loss_arg
                                                       : (uint16_t)0xffff;
            /* retail writes +4/+5/+8/+0xe only: +0xa/+0xc keep the last
             * charged group's words (or the ctor's 0); +0xe = the leader word */
            rec[4] = 0x31;
            rec[5] = c->dest_town;
            memcpy(rec + 8, &(uint16_t){ (uint16_t)total }, 2);
            memcpy(rec + 14, &w35, 2);
            env->chronicle(env->ctx, c->owner, rec);
        }
    } else {
        for (m = c->members; m < s->ships_size; m = c->members) {
            if (s->ships[m].owner != c->owner)
                n33++;
            convoy_release_member(s, env, m);
            if (c->members == m)
                break;                   /* DEVIATION: retail would spin */
        }
        if (c->owner < env->merchant_count && env->captain_repute)
            env->captain_repute(env->ctx, c->owner, (int)n33, 0);
    }
    convoy_free(s, env, cid);
}

/* the in-port idle-aging ritual shared by the pump's walks */
static void ship_age_in_port(ship_t *e)
{
    e->idle_age += 1;
    if (e->idle_age < 0x700) {
        if ((e->idle_age & 0xff) == 0)
            e->dirty |= SHIP_DIRTY_AGED;
    } else {
        e->idle_age = 0x700;             /* retail: +0x3e = 0, +0x3f = 7 */
    }
}

/* FUN_00501eb0 — the departure gate (case 2 at counter 0). */
int convoy_depart_gate(ships_t *s, const ships_env_t *env, uint16_t cid,
                       uint32_t tick)
{
    convoy_t *c = convoy_at(s, cid);
    ship_t *leader;
    uint16_t m;

    if (!c)
        return 0;
    if (c->leader >= s->ships_size) {
        c->status = 0;
        return 0;
    }
    leader = &s->ships[c->leader];
    if (!ship_is_ready(s, c->leader) || !ship_can_sail(s, env, c->leader)) {
        c->status = 0;
        c->flags32 |= 0x20u;
        leader->dest_town = leader->town;
        leader->status = SHIP_ST_IDLE;
        leader->dirty = 0xa0;            /* ASSIGNMENT (retail 0x502102) */
        return 0;
    }
    if (c->town < env->town_count && env->town_flags &&
        (env->town_flags(env->ctx, (uint8_t)c->town) & 0x4000200u)) {
        /* the port is frozen/blocked: bounce to the one-day retry loop */
        c->flags32 |= 0x20u;
        c->status = SHIP_ST_WAIT;
        c->counter = 0x100;
        leader->dest_town = (uint8_t)c->town;
        leader->status = SHIP_ST_WAIT;
        leader->dirty = 0xa0;            /* ASSIGNMENT (retail 0x501f56) */
        leader->counter = 0x100;
        ship_free_route(s, env, c->leader);
        return 0;
    }

    /* DEPART */
    ship_depart_prep(s, env, c->leader, tick);       /* FUN_00516bc0 */
    if (c->owner == env->player && env->view_drop_route)
        env->view_drop_route(env->ctx, c->leader);
    c->flags &= (uint16_t)~0x10u;

    m = c->members;
    while (m < s->ships_size) {
        ship_t *e = &s->ships[m];
        uint16_t nx = e->next;           /* retail saves the link pre-release */
        if (!ship_can_sail(s, env, m)) {
            e->dirty |= 0x40u;
            e->dest_town = e->town;
            c->flags32 |= 0x4020u;
            convoy_release_member(s, env, m);
            e->status = SHIP_ST_IDLE;    /* forced AFTER the release (retail) */
        } else {
            if (env->town_ledger) {      /* every ware, signed (retail) */
                int g;
                if (c->dest_town < env->town_count) {
                    int32_t *exp = env->town_ledger(env->ctx, c->dest_town, 1);
                    for (g = 0; g < 24; g++)
                        exp[g] += e->wares[g];
                }
                int32_t *out = env->town_ledger(env->ctx, c->town, 0);
                for (g = 0; g < 24; g++)
                    out[g] += e->wares[g];
            }
            if (e->owner != c->owner)
                c->flags &= (uint16_t)~2u;
            e->status = SHIP_ST_UNDOCK;
            e->prev_town = (uint8_t)c->town;
            e->dirty |= SHIP_DIRTY_STATUS;
            e->dest_town = c->dest_town;
            e->eta_tick = leader->eta_tick;
        }
        m = nx;
    }
    c->prev_town = (uint8_t)c->town;
    convoy_resync(s, cid);
    c->status = SHIP_ST_UNDOCK;
    c->counter = 1;
    return 1;
}

/* FUN_00503cf0 — every member's anim_rate = convoy.speed >> 1. */
void convoy_member_speeds(ships_t *s, uint16_t cid)
{
    convoy_t *c = convoy_at(s, cid);
    uint16_t m;
    if (!c)
        return;
    for (m = c->members; m < s->ships_size; m = s->ships[m].next)
        s->ships[m].anim_rate = c->speed >> 1;
}

/* FUN_00503930 — the battle-wait (status 9) member sync. */
void convoy_battle_walk(ships_t *s, const ships_env_t *env, uint16_t cid)
{
    convoy_t *c = convoy_at(s, cid);
    uint16_t m;
    if (!c)
        return;
    for (m = c->members; m < s->ships_size; m = s->ships[m].next) {
        ship_t *e = &s->ships[m];
        if (e->status != SHIP_ST_BATTLE_B) {
            e->dirty |= SHIP_DIRTY_STATUS;
            e->status = SHIP_ST_BATTLE_B;
            e->counter = 0;
        }
        if (e->counter < 0x20) {
            e->counter++;
            if (e->counter == 0) {       /* retail dead branch, kept verbatim */
                e->dirty |= SHIP_DIRTY_SPEED;
                e->anim_rate = ship_speed(e) >> 1;
                if (env->view_depart)
                    env->view_depart(env->ctx, m);
            } else if (e->counter == 0x20) {
                e->dirty |= SHIP_DIRTY_SPEED;
                e->anim_rate = 0;
            }
        }
    }
}

/*
 * FUN_00503b50's pure preconditions (a freshly-dispersed PURE AI convoy
 * turns into a patrol mission when every member is healthy and light);
 * the enqueue tail (op-record reset + rand + ops 0x1e/0x1f) is the
 * env->ai_patrol_op seam. NB the bit1 clear is a retail comma-expression
 * side effect that fires for EVERY AI owner, even when the checks fail.
 */
static void convoy_ai_patrol(ships_t *s, const ships_env_t *env, uint16_t cid)
{
    convoy_t *c = &s->convoys[cid];
    uint16_t m;

    if (c->owner >= env->merchant_count || !merchant_is_ai(env, c->owner))
        return;
    c->flags &= (uint16_t)~2u;
    if (env->battle_pending || !env->sim_live || c->leader >= s->ships_size)
        return;
    for (m = c->members; m < s->ships_size; m = s->ships[m].next) {
        const ship_t *e = &s->ships[m];
        if (e->health < (int32_t)e->max_health - (int32_t)(e->max_health >> 4))
            return;
        if ((int32_t)e->load > 5000)
            return;
    }
    if (env->ai_patrol_op)
        env->ai_patrol_op(env->ctx, cid);
}

/* FUN_00506720's convoy walk (the third list loop; the counter zeroing
 * lives in the callers — ships_tick once for all three walks). */
static void convoy_walk(ships_t *s, const ships_env_t *env, uint32_t tick)
{
    int every32 = (tick & 0x1f) == 0;
    uint16_t *cur;

    cur = &s->convoy_head;
    while (*cur < s->convoys_size) {
        uint16_t cid = *cur;
        convoy_t *c = &s->convoys[cid];
        ship_t *leader;
        uint16_t m;

        if (c->members >= s->ships_size) {       /* guard 1: empty */
            *cur = c->next;
            c->next = SHIPS_NONE;
            convoy_free(s, env, cid);
            continue;
        }
        if (c->leader >= s->ships_size) {        /* guard 2: no leader */
            convoy_disband(s, env, cid);         /* unlinks via *cur */
            continue;
        }
        leader = &s->ships[c->leader];

        switch (c->status) {
        case 0x00: {
            if (leader->owner == env->player)
                s->player_conv_port++;
            if (c->flags & 0x10) {               /* disband requested */
                convoy_disband(s, env, cid);
                goto next_no_advance;
            }
            if (!merchant_is_ai(env, leader->owner)) {
                if (leader->flags136 & 1) {      /* human autotrade leader */
                    if (leader->trade_route < env->trade_route_count &&
                        ship_is_ready(s, c->leader) &&
                        ship_can_sail(s, env, c->leader)) {
                        if (env->route_continue)
                            env->route_continue(env->ctx, cid);
                    } else {
                        leader->dirty |= 0x800u;
                        leader->flags136 &= 0xfc;
                        if (env->post_event)
                            env->post_event(env->ctx, leader->owner, 0x22, 0,
                                            (int16_t)leader->town, c->leader);
                    }
                }
            } else {
                if (env->ai_think)
                    env->ai_think(env->ctx, c->leader);
                if (leader->counter < 0x200)
                    leader->counter = 0x200;
            }
            if (leader->town == leader->dest_town) {
                /* staying: idle-aging pass (gated on a day since arrival) */
                for (m = c->members; m < s->ships_size; m = s->ships[m].next) {
                    ship_t *e = &s->ships[m];
                    if (e->depart_tick + 0x100 < tick)
                        ship_age_in_port(e);
                }
            } else {
                /* leaving: leader to WAIT, AI members retargeted or dropped */
                leader->prev_town = leader->town;
                leader->status = SHIP_ST_WAIT;
                m = c->members;
                while (m < s->ships_size) {
                    ship_t *e = &s->ships[m];
                    if (e->owner == env->player)
                        s->player_port++;        /* retail bumps +0x100 here */
                    if (!merchant_is_ai(env, e->owner)) {
                        if (env->presence_clear)
                            env->presence_clear(env->ctx, e->town, e->owner);
                        m = e->next;
                    } else {
                        e->dest_town = c->dest_town;
                        if (e->dest_town != e->town) {
                            if (env->ai_retarget)
                                env->ai_retarget(env->ctx, m);
                            m = e->next;
                        } else {
                            uint16_t head = m;
                            convoy_release_member(s, env, m);
                            m = c->members;      /* retail re-reads the head */
                            if (m == head)       /* DEVIATION: no-spin guard */
                                break;
                        }
                    }
                }
                convoy_resync(s, cid);
            }
            cur = &c->next;
            break;
        }
        case 0x01: {                             /* waiting to depart */
            if (leader->owner == env->player)
                s->player_conv_port++;
            c->counter = 0;
            for (m = c->members; m < s->ships_size; m = s->ships[m].next) {
                ship_t *e = &s->ships[m];
                e->dirty |= SHIP_DIRTY_STATUS;
                e->status = SHIP_ST_WAIT;
                if (e->counter)
                    e->counter--;
                if (c->counter < e->counter)
                    c->counter = e->counter;
                ship_age_in_port(e);             /* ungated here (retail) */
            }
            if (c->counter == 0) {
                c->prev_town = (uint8_t)c->town;
                c->status = ((uint16_t)c->dest_town != c->town) ? 2 : 0;
                for (m = c->members; m < s->ships_size; m = s->ships[m].next)
                    s->ships[m].status = c->status;
            }
            cur = &c->next;
            break;
        }
        case 0x02: {                             /* undocking */
            if (c->owner == env->player)
                s->player_conv_port++;
            if (c->counter == 0) {
                if (convoy_depart_gate(s, env, cid, tick) && env->view_depart)
                    env->view_depart(env->ctx, c->leader);
                convoy_member_speeds(s, cid);
                c->flags32 = 0x20u;              /* ASSIGNMENT (retail) */
            } else {
                uint16_t old = c->counter;
                c->counter = old + 1;
                if (old < 0x40) {
                    s->ships[c->leader].counter = c->counter;
                } else {                         /* disperse to sea */
                    c->status = SHIP_ST_SAILING;
                    c->counter = 0;
                    c->town = 0xff;
                    c->flags32 = 0xffffffffu;    /* retail 0x507573 */
                    ships_order_splice(s, c->leader, s->sea_head);
                    c->flags |= 2u;
                    m = c->members;
                    while (m < s->ships_size) {
                        ship_t *e = &s->ships[m];
                        ship_reweigh(s, m);
                        e->dirty |= 0x28u;
                        e->status = SHIP_ST_SAILING;
                        e->town = 0xff;
                        if (e->owner != c->owner)
                            c->flags &= (uint16_t)~2u;
                        m = e->next;
                    }
                    if ((c->flags & 2) == 2)
                        convoy_ai_patrol(s, env, cid);
                }
            }
            cur = &c->next;
            break;
        }
        case 0x03: {                             /* docking */
            if (c->owner == env->player)
                s->player_conv_port++;
            if (c->counter < 0x40) {
                uint16_t old = c->counter;
                c->counter = old + 1;
                if (old == 0) {
                    if (env->view_dock)
                        env->view_dock(env->ctx, c->leader);
                    for (m = c->members; m < s->ships_size;
                         m = s->ships[m].next) {
                        s->ships[m].dirty |= SHIP_DIRTY_DOCKING;
                        s->ships[m].autoroute = 0;
                    }
                }
                s->ships[c->leader].counter = c->counter;
                cur = &c->next;
            } else {                             /* docked */
                c->status = 0;
                for (m = c->members; m < s->ships_size; m = s->ships[m].next)
                    ship_finish_dock(s, env, m, tick);
                if (c->owner < env->merchant_count) {
                    if (c->payout > 0 && env->merchant_gold &&
                        env->merchant_set_gold)
                        env->merchant_set_gold(env->ctx, c->owner,
                            env->merchant_gold(env->ctx, c->owner) + c->payout);
                    if (!merchant_is_ai(env, c->owner) &&
                        (s->ships[c->leader].flags136 & 1) == 0 &&
                        env->post_event)
                        env->post_event(env->ctx, c->owner, 3, 0,
                                        (int16_t)c->town, c->leader);
                }
                c->payout = 0;
                s->ships[c->leader].counter = 0;
                c->counter = 0;
                if (!convoy_reelect_leader(s, env, cid) ||
                    (c->flags & 2) == 0 || (c->flags & 0x10)) {
                    convoy_disband(s, env, cid);
                    goto next_no_advance;
                }
                cur = &c->next;
            }
            break;
        }
        case 0x04: {                             /* moor into the town */
            if (c->town >= env->town_count) {
                c->status = SHIP_ST_SAILING;
                cur = &c->next;
                break;
            }
            c->status = SHIP_ST_MOORED;
            for (m = c->members; m < s->ships_size; m = s->ships[m].next) {
                s->ships[m].dirty |= SHIP_DIRTY_STATUS;
                s->ships[m].status = SHIP_ST_MOORED;
            }
            *cur = c->next;                      /* off the active list */
            {   /* pushed at the head of town +0x820 */
                uint16_t *p = env->town_convoy_list
                              ? env->town_convoy_list(env->ctx, c->town) : NULL;
                c->next = p ? *p : SHIPS_NONE;
                if (p)
                    *p = cid;
            }
            break;
        }
        case 0x09:
            convoy_battle_walk(s, env, cid);
            cur = &c->next;
            break;
        case 0x0a:
            if (c->counter)
                c->counter--;
            cur = &c->next;
            break;
        case 0x0b: case 0x13:
            cur = &c->next;
            break;
        case 0x0f: case 0x16: {                  /* at sea */
            int ret;
            if (c->owner == env->player)
                s->player_conv_sea++;
            ret = convoy_move_step(s, env, cid, tick, every32);
            if (ret == 0) {
                if (c->leader >= s->ships_size)
                    goto next_no_advance;        /* guard 2 reaps next pass */
                if (c->status == SHIP_ST_AUTOROUTE_ARRIVED) {
                    *cur = c->next;
                    c->next = SHIPS_NONE;
                    ships_order_unlink(s, c->leader);
                    if (env->ambush_check &&
                        env->ambush_check(env->ctx, c->leader))
                        goto next_no_advance;    /* battle consumed it */
                    if (env->presence_clear)
                        env->presence_clear(env->ctx, (uint8_t)c->town,
                                            c->owner);
                    if (env->autoroute_arrive)
                        env->autoroute_arrive(env->ctx, cid, c->leader, c->prev_town);
                    goto next_no_advance;        /* the seam owns it now */
                }
                ships_order_unlink(s, c->leader);
                for (m = c->members; m < s->ships_size; m = s->ships[m].next)
                    if (s->ships[m].order_prev < s->ships_size ||
                        s->ships[m].order_next < s->ships_size)
                        ships_order_unlink(s, m);
                cur = &c->next;
            } else {
                if (c->leader >= s->ships_size)
                    goto next_no_advance;
                leader = &s->ships[c->leader];
                if (leader->convoy != cid) {     /* stale leader: fix + redo */
                    convoy_reelect_leader(s, env, cid);
                    goto next_no_advance;        /* retail reprocesses */
                }
                if (leader->follow != SHIPS_NONE) {
                    if (env->follow_step &&
                        env->follow_step(env->ctx, c->leader))
                        goto next_no_advance;    /* retail reprocesses */
                    if (leader->route == NULL ||
                        leader->follow >= s->ships_size) {
                        leader->vx = 0;
                        leader->vy = 0;
                    }
                }
                ships_order_resort(s, c->leader);
                cur = &c->next;
            }
            break;
        }
        case 0x12: {                             /* pirate/escort cruise */
            int engage = 0, ret;
            if (leader->order_prev == SHIPS_NONE &&
                leader->order_next == SHIPS_NONE)
                ships_order_splice(s, c->leader, SHIPS_NONE);
            if (c->counter) {
                c->counter--;
                leader->counter = c->counter;
            }
            if ((c->flags & 0x40) == 0) {
                if ((tick & 3) == 0 &&
                    env->pirate_scan &&
                    env->pirate_scan(env->ctx, c->leader) &&
                    env->pirate_decide &&
                    env->pirate_decide(env->ctx, c->leader))
                    engage = 1;
            } else {
                c->flags &= (uint16_t)~0x40u;
                if (leader->target < s->ships_size &&
                    s->ships[leader->target].owner < env->merchant_count &&
                    (s->ships[leader->target].status == 0x0f ||
                     s->ships[leader->target].status == 0x10))
                    engage = 1;
            }
            if (engage && leader->target < s->ships_size &&
                s->ships[leader->target].status == 0x0f) {
                *cur = c->next;
                c->next = SHIPS_NONE;
                if (env->pirate_engage)
                    env->pirate_engage(env->ctx, cid);
                goto next_no_advance;            /* the battle owns it */
            }
            if (leader->route == NULL && env->pirate_cruise &&
                env->pirate_cruise(env->ctx, cid))
                goto next_no_advance;            /* absorbed home (seam
                                                  * unlinked it via the list) */
            ret = convoy_move_step(s, env, cid, tick, 1);
            if (ret == 0) {
                *cur = c->next;
                c->next = SHIPS_NONE;
                if (c->leader < s->ships_size) {
                    ships_order_unlink(s, c->leader);
                    c->prev_town = (uint8_t)c->town;
                    if (env->pirate_reroute)
                        env->pirate_reroute(env->ctx, cid, c->leader);
                } else {
                    convoy_free(s, env, cid);
                }
                goto next_no_advance;
            }
            ships_order_resort(s, c->leader);
            cur = &c->next;
            break;
        }
        default: {                               /* out-of-band: dissolve */
            while (c->members < s->ships_size) {
                uint16_t head = c->members;
                convoy_release_member(s, env, head);
                if (c->members == head)          /* DEVIATION: no-spin guard */
                    break;
            }
            convoy_free(s, env, cid);
            goto next_no_advance;
        }
        }
next_no_advance:;
    }
}

/* public wrapper: the convoy walk alone, with its own counter zeroing
 * (the pre-ships_tick contract the pump tests exercise) */
void ships_convoy_pump(ships_t *s, const ships_env_t *env, uint32_t tick)
{
    s->player_port = 0;
    s->player_sea = 0;
    s->player_conv_port = 0;
    s->player_conv_sea = 0;
    convoy_walk(s, env, tick);
}

/* ═══════════════ the ship walks + the composed step (pm122) ═════════════
 *
 * Provenance FUN_00509ae0 (convoy-array grow) / FUN_00501680 (convoy ctor) /
 * FUN_005062f0 (lone-ship wrap) / FUN_00509b90 (form a waiting convoy) /
 * FUN_00516bc0 (depart prep) / FUN_005090e0 (launch) / FUN_00517170 (wreck
 * snap) / FUN_00519eb0 (AI depart veto) / FUN_00506720 (the port + sea list
 * walks and the composed per-tick step). The autotrade executor
 * (FUN_00518860), the fleet daily (FUN_00514000) and the loss message
 * (FUN_00519d90) stay behind seams.
 */

/*
 * FUN_00509ae0 — grow the convoy array by 0x20 records, threading the new
 * tail onto the free list. Retail reallocs uninitialized and relies on the
 * free head equaling the old size at the only reachable call state;
 * DEVIATIONS: the new tail is zeroed, and an out-of-range free head (the
 * fresh-container 0xffff) is reset to the old size before threading.
 */
static void convoys_grow(ships_t *s)
{
    if (s->grow_convoys) {
        s->grow_convoys(s);
        return;
    }
    uint16_t old = s->convoys_size;
    uint16_t nsz = (uint16_t)(old + 0x20);
    uint16_t i;
    convoy_t *n = (convoy_t *)realloc(s->convoys, (size_t)nsz * sizeof(convoy_t));
    if (!n)
        return;
    memset(n + old, 0, 0x20 * sizeof(convoy_t));
    s->convoys = n;
    s->convoys_size = nsz;
    if (s->free_convoys >= nsz)
        s->free_convoys = old;
    for (i = s->free_convoys; i < nsz; i++) {
        n[i].next = (uint16_t)(i + 1);
        n[i].status = 0xffff;            /* retail's free marker (0xff after
                                          * a convoy_free) */
        n[i].members = SHIPS_NONE;
        n[i].leader = SHIPS_NONE;
    }
}

/* pop a free convoy record, growing when the free list is dry */
static uint16_t convoy_pop_free(ships_t *s)
{
    uint16_t cid;
    if (s->free_convoys >= s->convoys_size)
        convoys_grow(s);
    cid = s->free_convoys;
    if (cid >= s->convoys_size)
        return SHIPS_NONE;               /* alloc failure (port-only path) */
    s->free_convoys = s->convoys[cid].next;
    return cid;
}

/* FUN_00501680 — the convoy ctor. */
void convoy_init(ships_t *s, uint16_t cid, uint16_t id, uint16_t flags)
{
    convoy_t *c = convoy_at(s, cid);
    if (!c)
        return;
    c->members = id;
    c->leader = id;
    c->flags = flags;
    convoy_resync(s, cid);               /* derives status/towns/speed */
    c->payout = 0;
    memset(c->ff26, 0xff, sizeof c->ff26);
    c->exp_dest0_x = 0xffff;                  /* the 0xff region = no expedition
                                          * destinations (+0x24..+0x33 = 4 x|y<<16,
                                          * +0x34..+0x37 buy flags, +0x38 the
                                          * order: otherwise unmodeled) */
    c->side_handle = 0xffff;
    c->flags32 |= 0x4401u;
}

/* FUN_005062f0 — wrap a lone ship into a fresh convoy linked at *anchor. */
uint16_t convoy_wrap(ships_t *s, uint16_t *anchor, uint16_t id)
{
    uint16_t cid = convoy_pop_free(s);
    convoy_t *c;
    ship_t *e;

    if (cid >= s->convoys_size || id >= s->ships_size)
        return SHIPS_NONE;               /* DEVIATION: retail trusts both */
    c = &s->convoys[cid];
    e = &s->ships[id];
    c->next = *anchor;
    *anchor = cid;
    c->members = id;
    c->owner = e->owner;
    c->type_mask = e->type;
    c->town = e->town;
    c->prev_town = e->prev_town;
    c->dest_town = e->dest_town;
    c->capacity = e->capacity;
    c->flags32 |= 0x400u;
    e->convoy = cid;
    convoy_init(s, cid, id, 2);
    c->counter = 0x100;
    c->status = e->status;
    return cid;
}

/* FUN_00509b90 — form a WAITING convoy around docked ship `id`. */
void convoy_form(ships_t *s, uint16_t id, int mode, int16_t wait_days,
                 uint8_t dest)
{
    ship_t *e = ship_at(s, id);
    uint16_t *pc, m, cid;

    if (!e)
        return;
    if (!ship_is_ready(s, id) || e->status >= 2 ||
        e->town >= 0x28 /* DAT_006de4b0 upper bound; the caller's town count
                         * is not to hand here — retail reads the global.
                         * DEVIATION: clamps at the engine's 0x28 max. */ ||
        e->convoy < s->convoys_size)
        return;
    /* make sure a record is poppable BEFORE unlinking (retail order) */
    if (s->free_convoys >= s->convoys_size)
        convoys_grow(s);
    /* unlink from the port list (search; not found -> bail, retail returns
     * from inside the search loop) */
    pc = &s->port_head;
    m = *pc;
    while (m != id) {
        if (m >= s->ships_size)
            return;
        pc = &s->ships[m].next;
        m = *pc;
    }
    *pc = e->next;
    e->next = SHIPS_NONE;
    if (mode == 0) {
        e->dest_town = dest;
        e->counter = (uint16_t)(wait_days << 8);
    } else {
        e->counter = 0;
        e->dest_town = e->town;
    }
    e->dirty |= SHIP_DIRTY_STATUS;
    e->prev_town = e->town;
    e->status = SHIP_ST_WAIT;
    cid = convoy_pop_free(s);
    if (cid >= s->convoys_size)
        return;
    e->convoy = cid;
    s->convoys[cid].next = s->convoy_head;
    s->convoy_head = cid;
    if (mode == 0 && dest != e->town)
        convoy_init(s, cid, id, 0);      /* OPEN: others may join */
    else
        convoy_init(s, cid, id, 3);
}

/* FUN_00516bc0 — departure prep. */
void ship_depart_prep(ships_t *s, const ships_env_t *env, uint16_t id,
                      uint32_t tick)
{
    ship_t *e = ship_at(s, id);
    int16_t hx = 0, hy = 0;

    if (!e)
        return;
    e->vx = 0;
    e->vy = 0;
    e->prev_town = e->town;
    if (env->town_approach)
        env->town_approach(env->ctx, e->town, &hx, &hy);
    e->x = (uint32_t)(uint16_t)hx << 16; /* fraction 0 on the harbor point */
    e->y = (uint32_t)(uint16_t)hy << 16;
    if (e->route == NULL) {
        if (env->nav_plot) {
            int16_t dx = 0, dy = 0;
            uint32_t eta = tick;
            if (env->town_approach)
                env->town_approach(env->ctx, e->dest_town, &dx, &dy);
            e->route_needs_free =
                env->nav_plot(env->ctx, e, hx, hy, dx, dy, &eta);
            e->eta_tick = eta;
        }
    }
    e->waypoint = 0;
    e->avoid_latch = 0;
    if (e->anim_kind > 7)
        e->anim_kind = 2;
    else
        e->anim_kind = (uint8_t)((e->anim_kind - 4) & 7);
}

/* FUN_005090e0 — LAUNCH: port-walk case 2 hits counter 0x40. */
void ship_launch(ships_t *s, const ships_env_t *env, uint16_t id,
                 uint32_t tick)
{
    ship_t *e = ship_at(s, id);
    int32_t total = 0;

    if (!e)
        return;
    e->depart_tick = tick;
    ship_reweigh(s, id);
    ship_depart_prep(s, env, id, tick);
    e->dirty |= 0x28u;
    e->status = SHIP_ST_SAILING;
    e->counter = 0;
    e->town = 0xff;
    if (e->dest_town < env->town_count) {
        int g;
        /* the lone-ship variant: positive wares only, BOTH ledgers at the
         * dest town */
        int32_t *exp = env->town_ledger ? env->town_ledger(env->ctx, e->dest_town, 1) : NULL;
        int32_t *out = env->town_ledger ? env->town_ledger(env->ctx, e->dest_town, 0) : NULL;
        for (g = 0; g < 24; g++)
            if (e->wares[g] > 0) {
                if (exp) {
                    exp[g] += e->wares[g];
                    out[g] += e->wares[g];
                }
                total += e->wares[g];
            }
    }
    ships_order_splice(s, id, s->sea_head);
    if (e->owner < env->merchant_count) {
        if (env->merchant_voyage)
            env->merchant_voyage(env->ctx, e->owner, total, e->capacity);
        e->voyages++;
        /* retail (x87.h): fild total; fstp m32; fild cap; fstp m32; fld; fdiv
         * m32; fstp m32 q; then q + the m32 accumulator, fstp m32 (a zero
         * capacity divides to inf, as retail) */
        {
            float q = spill32((long double)spill32((long double)total) /
                              (long double)spill32((long double)(int32_t)e->capacity));
            e->load_factor_acc = spill32((long double)q + (long double)e->load_factor_acc);
        }
        if (e->owner == env->player && env->view_drop_route)
            env->view_drop_route(env->ctx, id);
    } else {
        e->status = SHIP_ST_LONER;       /* fleet launches sail as loners */
    }
}

/* FUN_00517170 — snap a wreck onto its town's harbor point. */
void ship_wreck_snap(ships_t *s, const ships_env_t *env, uint16_t id)
{
    ship_t *e = ship_at(s, id);
    uint8_t town;
    int16_t hx = 0, hy = 0;

    if (!e)
        return;
    town = e->town;
    if (town >= env->town_count) {
        town = e->prev_town;
        if (town >= env->town_count)
            town = (e->dest_town < env->town_count) ? e->dest_town : 0;
    }
    if (env->town_approach)
        env->town_approach(env->ctx, town, &hx, &hy);
    e->x = (uint32_t)(uint16_t)hx << 16;
    e->y = (uint32_t)(uint16_t)hy << 16;
    e->dirty |= SHIP_DIRTY_MOVED;
}

/* FUN_00519eb0 — the AI depart veto: join or form a convoy. */
int ship_depart_veto(ships_t *s, const ships_env_t *env, uint16_t *cursor,
                     uint16_t id)
{
    ship_t *e = ship_at(s, id);
    uint16_t v;
    int open_waiting = 0;

    (void)env;
    if (!e)
        return 0;
    for (v = s->convoy_head; v < s->convoys_size; v = s->convoys[v].next) {
        convoy_t *c = &s->convoys[v];
        if ((c->flags & 2) != 0 || c->status != SHIP_ST_WAIT)
            continue;
        if (c->town == e->town && c->dest_town == e->dest_town) {
            /* JOIN: pop off the port list, push onto the member list */
            *cursor = e->next;
            e->next = c->members;
            c->members = id;
            e->dirty |= 0x60u;
            e->convoy = v;
            e->status = SHIP_ST_WAIT;
            c->flags32 |= 0x4002u;
            ship_free_route(s, env, id);
            return 1;
        }
        open_waiting++;
    }
    if (open_waiting <= 10) {
        e->status = SHIP_ST_IDLE;
        convoy_form(s, id, 0, 5, e->dest_town);
        if (*cursor != id)
            return 1;                    /* the form popped it off the list */
    }
    e->status = SHIP_ST_UNDOCK;
    return 0;
}

/* the at-sea idle-age recovery step (every 32 ticks; the same ritual
 * convoy_move_step applies to members) */
static void ship_age_at_sea(ship_t *e)
{
    e->idle_age -= 1;
    if ((uint8_t)(e->idle_age & 0xff) == 0xff) {
        e->dirty |= SHIP_DIRTY_AGED;
        if ((int8_t)((e->idle_age >> 8) & 0xff) < -1)
            e->idle_age = (int16_t)((e->idle_age & 0x00ff) | 0xff00);
    }
}

/* FUN_00506720's port-list walk (the first list loop). */
static void port_walk(ships_t *s, const ships_env_t *env, uint32_t tick)
{
    uint16_t *cur = &s->port_head;

    while (*cur < s->ships_size) {
        uint16_t id = *cur;
        ship_t *e = &s->ships[id];
        int advance = 1;

        switch (e->status) {
        case 0x0a:
            e->status = SHIP_ST_IDLE;
            /* fall through */
        case 0x00: {
            if (e->owner == env->player)
                s->player_port++;
            if (e->depart_tick + 0x100 < tick)
                ship_age_in_port(e);
            if (!merchant_is_ai(env, e->owner)) {
                if ((e->flags136 & 1) == 0) {
                    if (e->prev_town == e->town) {
                        if ((uint8_t)tick == 0 && env->presence_clear)
                            env->presence_clear(env->ctx, e->town, e->owner);
                    } else {
                        if (env->presence_clear)
                            env->presence_clear(env->ctx, e->town, e->owner);
                        e->prev_town = e->town;
                    }
                } else if (env->ai_autotrade) {
                    env->ai_autotrade(env->ctx, id);
                }
            } else {
                if (env->ai_think)
                    env->ai_think(env->ctx, id);
                if (e->status == SHIP_ST_UNDOCK &&
                    ship_depart_veto(s, env, cur, id))
                    advance = 0;         /* joined/formed a convoy: the veto
                                          * popped it, *cur is the successor */
            }
            break;
        }
        case 0x01: {
            if (e->owner == env->player)
                s->player_port++;
            if (e->depart_tick + 0x100 < tick)
                ship_age_in_port(e);
            if (e->counter == 0) {
                e->dirty |= SHIP_DIRTY_STATUS;
                e->status = SHIP_ST_IDLE;
            } else {
                e->counter--;
            }
            break;
        }
        case 0x02: {                     /* undocking countdown */
            uint16_t old = e->counter;
            if (e->owner == env->player)
                s->player_port++;
            if (old < 0x40) {
                e->counter = old + 1;
                if (old == 0) {
                    if (e->town < env->town_count && env->town_flags &&
                        (env->town_flags(env->ctx, e->town) & 0x4000200u)) {
                        /* port frozen: bounce to a one-day wait */
                        e->dirty |= SHIP_DIRTY_STATUS;
                        e->status = SHIP_ST_WAIT;
                        e->counter = 0x100;
                        ship_free_route(s, env, id);
                    } else {
                        if (env->view_depart)
                            env->view_depart(env->ctx, id);
                        e->dirty |= SHIP_DIRTY_SPEED;
                        e->anim_rate = ship_speed(e) >> 1;
                    }
                }
            } else {                     /* cast off: launch to the sea list */
                ship_launch(s, env, id, tick);
                *cur = e->next;
                e->next = s->sea_head;
                s->sea_head = id;
                advance = 0;
            }
            break;
        }
        case 0x03: {                     /* docking countdown */
            uint16_t old = e->counter;
            if (e->owner == env->player)
                s->player_port++;
            if (old < 0x40) {
                e->counter = old + 1;
                if (old == 0) {
                    e->anim_rate = ship_speed(e) >> 1;
                    e->dirty |= SHIP_DIRTY_DOCKING;
                    e->autoroute = 0;
                    if (env->view_dock)
                        env->view_dock(env->ctx, id);
                }
            } else {
                ship_finish_dock(s, env, id, tick);
            }
            break;
        }
        case 0x04: {                     /* transfer onto the town list */
            if (e->owner == env->player)
                s->player_port++;
            e->counter = 0;
            *cur = e->next;
            e->status = SHIP_ST_MOORED;
            if (e->flags136 == 1)
                e->flags136 = 2;         /* autotrade suspended while moored */
            e->dirty |= SHIP_DIRTY_STATUS;
            e->next = SHIPS_NONE;
            {   /* FUN_0052ac80: APPEND at the tail of town +0x81e (no-op when
                 * the ship is already listed) */
                uint16_t *p = env->town_ship_list
                              ? env->town_ship_list(env->ctx, e->town, 1) : NULL;
                if (p) {
                    while (*p < s->ships_size && *p != id)
                        p = &s->ships[*p].next;
                    if (*p >= s->ships_size)
                        *p = id;
                }
            }
            advance = 0;
            break;
        }
        case 0x05: {
            if (env->view_release)
                env->view_release(env->ctx, id);
            e->dirty |= SHIP_DIRTY_STATUS;
            e->counter = 0;
            e->status = SHIP_ST_IDLE;
            break;
        }
        case 0x08: case 0x09: {          /* battle band deceleration */
            uint16_t old = e->counter;
            if (old < 0x20) {
                e->counter = old + 1;
                if (old == 0) {
                    if (env->view_depart)
                        env->view_depart(env->ctx, id);
                    e->dirty |= SHIP_DIRTY_SPEED;
                    e->anim_rate = ship_speed(e) >> 1;
                } else if (e->counter > 0x1f) {
                    e->dirty |= SHIP_DIRTY_SPEED;
                    e->anim_rate = 0;
                }
            }
            break;
        }
        case 0x0c:
            break;
        case 0x11: {                     /* wreck in port */
            *cur = e->next;
            e->next = SHIPS_NONE;
            e->convoy = SHIPS_NONE;
            advance = 0;
            if (e->owner >= env->merchant_count ||
                merchant_is_ai(env, e->owner)) {
                ships_free(s, env, id);  /* AI/fleet wrecks vanish */
            } else {                     /* player wrecks persist, snapped */
                if (env->view_drop_route)
                    env->view_drop_route(env->ctx, id);
                ship_wreck_snap(s, env, id);
                e->target = SHIPS_NONE;
                e->target2 = SHIPS_NONE;
                e->health = 0;
                e->crew = 0;
            }
            break;
        }
        default:
            ships_free(s, env, id);      /* safety net; frees unlink via *cur */
            advance = 0;
            break;
        }
        if (advance)
            cur = &e->next;
    }
}

/* FUN_00506720's sea-list walk (the second list loop). */
static void sea_walk(ships_t *s, const ships_env_t *env, uint32_t tick)
{
    int every32 = (tick & 0x1f) == 0;
    uint16_t *cur = &s->sea_head;

    while (*cur < s->ships_size) {
        uint16_t id = *cur;
        ship_t *e = &s->ships[id];
        int advance = 1;

        switch (e->status) {
        case 0x0a: case 0x0b: case 0x16: /* begin sinking */
            e->dirty |= SHIP_DIRTY_DAMAGE;
            e->status = SHIP_ST_WRECK;
            e->health = 0;
            advance = 0;                 /* retail: the cursor stays, the same
                                          * entity runs again as a wreck (0x11)
                                          * this tick; the counter is kept */
            break;
        case 0x0f: {
            int ret;
            if (e->owner == env->player)
                s->player_sea++;
            if (every32)
                ship_age_at_sea(e);
            ret = ship_move_step(s, env, id, tick);
            if (ret) {
                if (e->follow == SHIPS_NONE ||
                    !(env->follow_step && env->follow_step(env->ctx, id)))
                    ships_order_resort(s, id);
                else
                    advance = 0;         /* the chase step intervened: retail
                                          * keeps the cursor (runs it again) */
                break;
            }
            if (e->health < 1) {         /* lost at sea */
                ship_free_route(s, env, id);
                ships_order_unlink(s, id);
                *cur = e->next;
                e->next = SHIPS_NONE;
                advance = 0;
                if (env->view_invalidate)
                    env->view_invalidate(env->ctx);  /* FUN_00453df0 */
                e->dirty |= SHIP_DIRTY_STATUS;
                e->status = SHIP_ST_WRECK;
                e->health = 0;           /* retail leaves +0x138 as it was */
                if (e->owner < env->merchant_count) {
                    e->target = SHIPS_NONE;
                    e->target2 = SHIPS_NONE;
                    if (env->loss_notice)
                        env->loss_notice(env->ctx, id);
                    if (merchant_is_ai(env, e->owner)) {
                        ships_free(s, env, id);
                    } else if (env->post_event) {
                        env->post_event(env->ctx, e->owner, 0x16,
                                        ship_ix(e), ship_iy(e), e->loss_arg);
                    }
                }
                break;
            }
            /* arrived: dock, bounce, or hand to the autoroute band */
            {
                uint32_t tf = (e->town < env->town_count && env->town_flags)
                              ? env->town_flags(env->ctx, e->town) : 0;
                int autoroute = (e->autoroute != 0 && e->status == 0x14);
                if ((tf & 0x4000200u) == 0 &&
                    ((tf & 0x400u) == 0 ||
                     e->owner >= env->merchant_count ||
                     (e->flags136 & 1) != 1)) {
                    ship_free_route(s, env, id);
                    ships_order_unlink(s, id);
                    *cur = e->next;
                    e->next = SHIPS_NONE;
                    advance = 0;
                    if (!autoroute) {    /* plain dock */
                        e->dirty |= SHIP_DIRTY_STATUS;
                        e->status = SHIP_ST_DOCK;
                        e->counter = 0;
                        e->next = s->port_head;
                        s->port_head = id;
                    } else {             /* wrap + the trade-route band */
                        uint16_t anchor = SHIPS_NONE;
                        uint16_t cid = convoy_wrap(s, &anchor, id);
                        if (env->presence_clear)
                            env->presence_clear(env->ctx, e->town, e->owner);
                        ships_order_unlink(s, id);
                        if (cid < s->convoys_size)
                            s->convoys[cid].flags = 0x12;
                        if (env->autoroute_arrive)
                            env->autoroute_arrive(env->ctx, cid, id, e->town);
                    }
                } else if (e->autoroute == 0 || (tf & 0x4000000u)) {
                    /* frozen or blockaded: stay at sea (retail tests +0x15c
                     * alone here, not the status) */
                    ship_free_route(s, env, id);
                    e->prev_town = e->town;
                    e->town = 0xff;
                    e->status = SHIP_ST_SAILING;
                    advance = 0;         /* quirk #108: retail keeps the cursor,
                                          * so the held ship steps AGAIN this
                                          * tick (now townless) */
                    if (e->owner < env->merchant_count) {
                        if (!merchant_is_ai(env, e->owner)) {
                            if (e->flags136 != 0 && env->human_notify)
                                env->human_notify(env->ctx, id, id);
                        } else if (env->drift_nudge) {
                            env->drift_nudge(env->ctx, id, id, e->town);
                        }
                    }
                } else {
                    /* restricted dock, autoroute: ambush check, then bounce
                     * back onto the sea list */
                    ship_free_route(s, env, id);
                    ships_order_unlink(s, id);
                    *cur = e->next;
                    e->next = SHIPS_NONE;
                    advance = 0;
                    if (!(env->ambush_check &&
                          env->ambush_check(env->ctx, id))) {
                        ships_order_splice(s, id, s->sea_head);
                        e->next = s->sea_head;
                        s->sea_head = id;
                        e->town = 0xff;
                    }
                }
            }
            break;
        }
        case 0x11: {                     /* wreck at sea */
            *cur = e->next;
            e->next = SHIPS_NONE;
            advance = 0;
            ships_order_unlink(s, id);
            e->target = SHIPS_NONE;
            e->target2 = SHIPS_NONE;
            if (e->owner >= env->merchant_count ||
                merchant_is_ai(env, e->owner)) {
                if (env->view_ship_purge)
                    env->view_ship_purge(env->ctx, id, 0x17);
                ships_free(s, env, id);
            }                            /* player wrecks persist */
            break;
        }
        case 0x12: {                     /* loner: wrap into a convoy */
            *cur = e->next;
            e->next = SHIPS_NONE;
            advance = 0;
            if (e->health < 1) {
                ships_order_unlink(s, id);
                ships_free(s, env, id);
            } else {
                convoy_wrap(s, &s->convoy_head, id);
            }
            break;
        }
        default:
            ships_free(s, env, id);
            advance = 0;
            break;
        }
        if (advance)
            cur = &e->next;
    }
}

/* FUN_00506720 — the complete SHIPS per-tick step. */
void ships_tick(ships_t *s, const ships_env_t *env, uint32_t tick)
{
    s->player_port = 0;
    s->player_sea = 0;
    s->player_conv_port = 0;
    s->player_conv_sea = 0;
    if ((uint8_t)tick == 0x6f && env->fleet_daily)
        env->fleet_daily(env->ctx);      /* FUN_00514000 over the 5 slots */
    port_walk(s, env, tick);
    sea_walk(s, env, tick);
    convoy_walk(s, env, tick);
    if ((tick & 7) == 0)
        ships_storm_tick(s, env);
}
