/*
 * test_outfitting.c — the ship OUTFITTING transfer (src/outfitting.c): opcode
 * 0x09, the THIRD op of the trade window's warehouse family (quirk #85), moving
 * FITTINGS (equipment[24]) and AUXILIARY units (aux_hold) to/from the office's
 * fitting inventory with no gold and no price curve.
 *
 * Covers: light install (pass-1 7-mount preference + pass-2 any-empty), heavy
 * install (paired even/odd + the 6 sentinel), the office-inventory and
 * free-hold clamps, the quirk-#86 negative-free-hold "unlimited" edge, aux
 * install/remove (partial + full, both clamps), light remove (+ the even-half-
 * of-heavy guard), heavy remove (clears the pair), the gates (at-sea, town
 * mismatch, office miss), the convoy-leader remove gate (all three arms), and
 * the op_queue wiring (op_make_outfit layout, op_dispatch routing, op_is_ported,
 * a submit/drain round-trip).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "outfitting.h"
#include "op_queue.h"

static int failures = 0;
static int total    = 0;

#define EXPECT(cond, fmt, ...) do {                              \
    total++;                                                     \
    if (!(cond)) {                                               \
        failures++;                                              \
        fprintf(stderr, "  FAIL " #cond " — " fmt "\n",          \
                ##__VA_ARGS__);                                  \
    }                                                            \
} while (0)

#define NTOWNS   4
#define NMERCH   3
#define NOFFICES 4

#define LIGHT 0        /* fitting type 0 — weight 1000 (< 2000) */
#define HEAVY 2        /* fitting type 2 — weight 2000 (>= 2000) */

typedef struct {
    ships_t          ships;
    econ_town_t      towns[NTOWNS];
    trade_merchant_t merchants[NMERCH];
    trade_office_t   offices[NOFFICES];
    int              noffices;
    trade_world_t    w;
} world_t;

static world_t G;

static trade_office_t *cb_resolve_office(void *ctx, uint16_t merchant, uint16_t town)
{
    world_t *g = (world_t *)ctx;
    int i;
    for (i = 0; i < g->noffices; i++)
        if (g->offices[i].owner == merchant && g->offices[i].town == town)
            return &g->offices[i];
    return NULL;
}

static void world_init(void)
{
    ships_destroy(&G.ships);
    memset(&G, 0, sizeof(G));
    ships_init(&G.ships);
    G.w.ships          = &G.ships;
    G.w.towns          = G.towns;
    G.w.town_count     = NTOWNS;
    G.w.merchants      = G.merchants;
    G.w.merchant_count = NMERCH;
    G.w.office_ctx     = &G;
    G.w.resolve_office = cb_resolve_office;
}

/* a docked ship, all 24 fitting slots empty (0xff). */
static uint16_t mk_ship(uint8_t owner, uint8_t town, uint32_t cap)
{
    uint16_t id = ships_alloc(&G.ships, 0);
    ship_t *e = &G.ships.ships[id];
    int k;
    e->owner = owner;
    e->town = town;
    e->type = 0;
    e->capacity = cap;
    e->max_health = 6400;
    e->health = 6400;
    e->status = SHIP_ST_IDLE;             /* in port */
    for (k = 0; k < 24; k++)
        e->equipment[k] = 0xff;
    return id;
}

static trade_office_t *mk_office(uint16_t owner, uint8_t town)
{
    trade_office_t *o = &G.offices[G.noffices++];
    memset(o, 0, sizeof(*o));
    o->owner = owner;
    o->town = town;
    return o;
}

static uint16_t mk_convoy(uint8_t owner, uint8_t town, uint16_t leader, uint16_t flags)
{
    uint16_t id = G.ships.convoys_size;
    convoy_t *c;
    G.ships.convoys = realloc(G.ships.convoys, (id + 1) * sizeof(convoy_t));
    G.ships.convoys_size = id + 1;
    c = &G.ships.convoys[id];
    memset(c, 0, sizeof(*c));
    c->owner  = owner;
    c->town   = town;
    c->leader = leader;
    c->flags  = flags;
    c->members = SHIPS_NONE;
    c->next   = SHIPS_NONE;
    return id;
}

/* ── fitting install ── */

/* with no 7-mount markers, pass 2 fills the lowest empty slots in order. */
static void test_light_install_any(void)
{
    uint16_t v;
    trade_office_t *o;
    int ret;

    world_init();
    v = mk_ship(0, 0, 100000);
    o = mk_office(0, 0);
    o->fitting_stock[LIGHT] = 5000;          /* 5 available (weight 1000) */

    ret = outfit_transfer(&G.w, v, 0, LIGHT, 0, 3);
    EXPECT(ret == 3, "installed 3 light fittings, got %d", ret);
    EXPECT(G.ships.ships[v].equipment[0] == LIGHT &&
           G.ships.ships[v].equipment[1] == LIGHT &&
           G.ships.ships[v].equipment[2] == LIGHT, "slots 0..2 hold the type");
    EXPECT(G.ships.ships[v].equipment[3] == 0xff, "slot 3 still empty");
    EXPECT(o->fitting_stock[LIGHT] == 2000, "office debited 3*1000, got %d",
           o->fitting_stock[LIGHT]);
    EXPECT(G.ships.ships[v].hold_penalty == 3000, "hold penalty 3*1000, got %d",
           G.ships.ships[v].hold_penalty);
    ships_destroy(&G.ships);
}

/* pass 1 fills an even slot whose odd partner is the 7 mount-marker BEFORE the
 * lower generic-empty slots, and leaves the 7 in place. */
static void test_light_install_mount_pref(void)
{
    uint16_t v;
    trade_office_t *o;
    int ret;

    world_init();
    v = mk_ship(0, 0, 100000);
    G.ships.ships[v].equipment[4] = 0xff;    /* even mount slot ... */
    G.ships.ships[v].equipment[5] = 7;       /* ... flagged by a 7 partner */
    o = mk_office(0, 0);
    o->fitting_stock[LIGHT] = 5000;

    ret = outfit_transfer(&G.w, v, 0, LIGHT, 0, 1);
    EXPECT(ret == 1, "installed 1, got %d", ret);
    EXPECT(G.ships.ships[v].equipment[4] == LIGHT, "mount slot 4 filled first");
    EXPECT(G.ships.ships[v].equipment[5] == 7, "the 7 marker is preserved");
    EXPECT(G.ships.ships[v].equipment[0] == 0xff, "slot 0 untouched (pass 1 won)");
    ships_destroy(&G.ships);
}

/* heavy fittings claim an even+odd PAIR, writing the 6 paired-occupied
 * sentinel into the odd half. */
static void test_heavy_install(void)
{
    uint16_t v;
    trade_office_t *o;
    int ret;

    world_init();
    v = mk_ship(0, 0, 100000);
    o = mk_office(0, 0);
    o->fitting_stock[HEAVY] = 4000;          /* 2 available (weight 2000) */

    ret = outfit_transfer(&G.w, v, 0, HEAVY, 0, 2);
    EXPECT(ret == 2, "installed 2 heavy fittings, got %d", ret);
    EXPECT(G.ships.ships[v].equipment[0] == HEAVY &&
           G.ships.ships[v].equipment[1] == 6, "pair (0,1): type + 6 sentinel");
    EXPECT(G.ships.ships[v].equipment[2] == HEAVY &&
           G.ships.ships[v].equipment[3] == 6, "pair (2,3): type + 6 sentinel");
    EXPECT(o->fitting_stock[HEAVY] == 0, "office debited 2*2000, got %d",
           o->fitting_stock[HEAVY]);
    EXPECT(G.ships.ships[v].hold_penalty == 4000, "hold penalty 2*2000, got %d",
           G.ships.ships[v].hold_penalty);
    ships_destroy(&G.ships);
}

/* count is clamped to what the office stocks (available = stock / weight). */
static void test_install_office_clamp(void)
{
    uint16_t v;
    trade_office_t *o;
    int ret;

    world_init();
    v = mk_ship(0, 0, 100000);
    o = mk_office(0, 0);
    o->fitting_stock[LIGHT] = 2000;          /* only 2 available */

    ret = outfit_transfer(&G.w, v, 0, LIGHT, 0, 5);
    EXPECT(ret == 2, "clamped to office's 2, got %d", ret);
    EXPECT(o->fitting_stock[LIGHT] == 0, "office emptied, got %d",
           o->fitting_stock[LIGHT]);
    ships_destroy(&G.ships);
}

/* count is clamped to what the hold can bear (free_hold / weight). */
static void test_install_hold_clamp(void)
{
    uint16_t v;
    trade_office_t *o;
    int ret;

    world_init();
    v = mk_ship(0, 0, 3000);                 /* free hold 3000 -> 3 * weight 1000 */
    o = mk_office(0, 0);
    o->fitting_stock[LIGHT] = 100000;        /* plenty */

    ret = outfit_transfer(&G.w, v, 0, LIGHT, 0, 5);
    EXPECT(ret == 3, "clamped to free_hold/weight = 3, got %d", ret);
    ships_destroy(&G.ships);
}

/* quirk #86: an over-full ship (free hold < 0) reads as "unlimited" — the
 * free-hold clamp does not restrict, so the install proceeds bounded only by
 * office stock + free slots. */
static void test_install_negative_hold(void)
{
    uint16_t v;
    trade_office_t *o;
    int ret;

    world_init();
    v = mk_ship(0, 0, 500);
    G.ships.ships[v].wares[6] = 2000;        /* 10 barrels vs cap 500 -> free < 0 */
    o = mk_office(0, 0);
    o->fitting_stock[LIGHT] = 3000;          /* 3 available */

    ret = outfit_transfer(&G.w, v, 0, LIGHT, 0, 2);
    EXPECT(ret == 2, "negative free hold does not clamp; installed 2, got %d", ret);
    EXPECT(G.ships.ships[v].equipment[0] == LIGHT &&
           G.ships.ships[v].equipment[1] == LIGHT, "both slots filled");
    EXPECT(o->fitting_stock[LIGHT] == 1000, "office debited 2*1000, got %d",
           o->fitting_stock[LIGHT]);
    ships_destroy(&G.ships);
}

/* ── fitting remove ── */

/* remove scans high slot -> low, so the highest-index matches go first. */
static void test_light_remove(void)
{
    uint16_t v;
    trade_office_t *o;
    int ret;

    world_init();
    v = mk_ship(0, 0, 100000);
    G.ships.ships[v].equipment[0] = LIGHT;
    G.ships.ships[v].equipment[1] = LIGHT;
    G.ships.ships[v].equipment[2] = LIGHT;
    o = mk_office(0, 0);

    ret = outfit_transfer(&G.w, v, 0, LIGHT, 1, 2);
    EXPECT(ret == 2, "removed 2, got %d", ret);
    EXPECT(G.ships.ships[v].equipment[2] == 0xff &&
           G.ships.ships[v].equipment[1] == 0xff, "slots 2,1 cleared (high->low)");
    EXPECT(G.ships.ships[v].equipment[0] == LIGHT, "slot 0 kept");
    EXPECT(o->fitting_stock[LIGHT] == 2000, "office credited 2*1000, got %d",
           o->fitting_stock[LIGHT]);
    ships_destroy(&G.ships);
}

/* the guard: a light-remove skips an even slot whose odd partner is the 6
 * heavy-pair sentinel (it belongs to a heavy mount), removing only the clean one. */
static void test_light_remove_guard(void)
{
    uint16_t v;
    trade_office_t *o;
    int ret;

    world_init();
    v = mk_ship(0, 0, 100000);
    G.ships.ships[v].equipment[0] = LIGHT;   /* even slot 0 ... */
    G.ships.ships[v].equipment[1] = 6;       /* ... guarded by a 6 partner */
    G.ships.ships[v].equipment[4] = LIGHT;   /* a clean light fitting */
    o = mk_office(0, 0);

    ret = outfit_transfer(&G.w, v, 0, LIGHT, 1, 2);
    EXPECT(ret == 1, "only the unguarded fitting removed, got %d", ret);
    EXPECT(G.ships.ships[v].equipment[4] == 0xff, "clean slot 4 removed");
    EXPECT(G.ships.ships[v].equipment[0] == LIGHT, "guarded slot 0 preserved");
    EXPECT(o->fitting_stock[LIGHT] == 1000, "office credited only 1*1000, got %d",
           o->fitting_stock[LIGHT]);
    ships_destroy(&G.ships);
}

/* heavy remove clears the even slot AND its paired odd (6) half. */
static void test_heavy_remove(void)
{
    uint16_t v;
    trade_office_t *o;
    int ret;

    world_init();
    v = mk_ship(0, 0, 100000);
    G.ships.ships[v].equipment[0] = HEAVY;
    G.ships.ships[v].equipment[1] = 6;
    o = mk_office(0, 0);

    ret = outfit_transfer(&G.w, v, 0, HEAVY, 1, 1);
    EXPECT(ret == 1, "removed 1 heavy, got %d", ret);
    EXPECT(G.ships.ships[v].equipment[0] == 0xff &&
           G.ships.ships[v].equipment[1] == 0xff, "both halves cleared");
    EXPECT(o->fitting_stock[HEAVY] == 2000, "office credited 2000, got %d",
           o->fitting_stock[HEAVY]);
    ships_destroy(&G.ships);
}

/* install then remove round-trips the office inventory exactly. */
static void test_install_remove_roundtrip(void)
{
    uint16_t v;
    trade_office_t *o;

    world_init();
    v = mk_ship(0, 0, 100000);
    o = mk_office(0, 0);
    o->fitting_stock[HEAVY] = 6000;          /* 3 available */

    outfit_transfer(&G.w, v, 0, HEAVY, 0, 3);
    EXPECT(o->fitting_stock[HEAVY] == 0, "office drained by install");
    outfit_transfer(&G.w, v, 0, HEAVY, 1, 3);
    EXPECT(o->fitting_stock[HEAVY] == 6000, "office restored by remove, got %d",
           o->fitting_stock[HEAVY]);
    EXPECT(G.ships.ships[v].hold_penalty == 0, "ship stripped bare, got %d",
           G.ships.ships[v].hold_penalty);
    ships_destroy(&G.ships);
}

/* ── auxiliary ── */

/* aux install: min(count, free_hold/10, office aux pool); each unit costs 10 hold. */
static void test_aux_install(void)
{
    uint16_t v;
    trade_office_t *o;
    int ret;

    world_init();
    v = mk_ship(0, 0, 100000);
    o = mk_office(0, 0);
    o->aux_pool = 50;

    ret = outfit_transfer(&G.w, v, 0, OUTFIT_NFITTINGS, 0, 10);   /* amount>=6 -> aux */
    EXPECT(ret == 10, "installed 10 aux, got %d", ret);
    EXPECT(G.ships.ships[v].aux_hold == 10, "aux_hold 10, got %d",
           G.ships.ships[v].aux_hold);
    EXPECT(o->aux_pool == 40, "office aux pool 50-10, got %d", o->aux_pool);
    EXPECT(G.ships.ships[v].hold_penalty == 100, "aux hold penalty 10*10, got %d",
           G.ships.ships[v].hold_penalty);
    ships_destroy(&G.ships);
}

/* aux install is clamped by free_hold/10 and by the office pool. */
static void test_aux_install_clamps(void)
{
    uint16_t v;
    trade_office_t *o;
    int ret;

    /* free-hold clamp: cap 55 -> 55/10 = 5 */
    world_init();
    v = mk_ship(0, 0, 55);
    o = mk_office(0, 0);
    o->aux_pool = 100;
    ret = outfit_transfer(&G.w, v, 0, OUTFIT_NFITTINGS, 0, 20);
    EXPECT(ret == 5, "aux clamped to free_hold/10 = 5, got %d", ret);
    ships_destroy(&G.ships);

    /* office-pool clamp: pool 3 */
    world_init();
    v = mk_ship(0, 0, 100000);
    o = mk_office(0, 0);
    o->aux_pool = 3;
    ret = outfit_transfer(&G.w, v, 0, OUTFIT_NFITTINGS, 0, 20);
    EXPECT(ret == 3, "aux clamped to office pool 3, got %d", ret);
    EXPECT(o->aux_pool == 0, "pool emptied, got %d", o->aux_pool);
    ships_destroy(&G.ships);
}

/* aux remove: partial keeps the rest, then a big count removes all remaining. */
static void test_aux_remove(void)
{
    uint16_t v;
    trade_office_t *o;
    int ret;

    world_init();
    v = mk_ship(0, 0, 100000);
    G.ships.ships[v].aux_hold = 10;
    o = mk_office(0, 0);
    o->aux_pool = 5;

    ret = outfit_transfer(&G.w, v, 0, OUTFIT_NFITTINGS, 1, 4);   /* partial */
    EXPECT(ret == 4, "removed 4 aux, got %d", ret);
    EXPECT(G.ships.ships[v].aux_hold == 6, "aux_hold 10-4, got %d",
           G.ships.ships[v].aux_hold);
    EXPECT(o->aux_pool == 9, "office pool 5+4, got %d", o->aux_pool);

    ret = outfit_transfer(&G.w, v, 0, OUTFIT_NFITTINGS, 1, 100);  /* remove all */
    EXPECT(ret == 6, "removed the remaining 6, got %d", ret);
    EXPECT(G.ships.ships[v].aux_hold == 0, "aux_hold emptied, got %d",
           G.ships.ships[v].aux_hold);
    EXPECT(o->aux_pool == 15, "office pool 9+6, got %d", o->aux_pool);
    ships_destroy(&G.ships);
}

/* ── gates ── */

static void test_gates(void)
{
    uint16_t v;
    trade_office_t *o;

    /* ship at sea (status >= 4): no-op */
    world_init();
    v = mk_ship(0, 0, 100000);
    G.ships.ships[v].status = SHIP_ST_SAILING;
    o = mk_office(0, 0);
    o->fitting_stock[LIGHT] = 5000;
    EXPECT(outfit_transfer(&G.w, v, 0, LIGHT, 0, 1) == 0, "at-sea ship refused");
    EXPECT(G.ships.ships[v].equipment[0] == 0xff, "no fitting installed at sea");

    /* op town != ship town: no-op */
    world_init();
    v = mk_ship(0, 0, 100000);
    o = mk_office(0, 0);
    o->fitting_stock[LIGHT] = 5000;
    EXPECT(outfit_transfer(&G.w, v, 1, LIGHT, 0, 1) == 0, "town mismatch refused");
    EXPECT(G.ships.ships[v].equipment[0] == 0xff, "no fitting on town mismatch");

    /* resolver NULL: no-op */
    world_init();
    v = mk_ship(0, 0, 100000);
    G.w.resolve_office = NULL;
    EXPECT(outfit_transfer(&G.w, v, 0, LIGHT, 0, 1) == 0, "no resolver -> no-op");

    /* office miss (no office at the ship's town): no-op */
    world_init();
    v = mk_ship(0, 2, 100000);               /* town 2 */
    o = mk_office(0, 0);                      /* office at town 0 */
    o->fitting_stock[LIGHT] = 5000;
    EXPECT(outfit_transfer(&G.w, v, 2, LIGHT, 0, 1) == 0, "office miss -> no-op");
    ships_destroy(&G.ships);
}

/* the convoy-leader remove gate: a valid convoy's leader can't be stripped
 * unless the convoy is flagged all-same-owner (flags & 2). */
static void test_convoy_leader_remove_gate(void)
{
    uint16_t v, cv;
    trade_office_t *o;

    /* leader of a mixed (flags & 2 == 0) convoy: remove BLOCKED */
    world_init();
    v = mk_ship(0, 0, 100000);
    G.ships.ships[v].equipment[0] = LIGHT;
    cv = mk_convoy(0, 0, v, 0);              /* leader = v, flags 0 */
    G.ships.ships[v].convoy = cv;
    o = mk_office(0, 0);
    EXPECT(outfit_transfer(&G.w, v, 0, LIGHT, 1, 1) == 0, "leader strip blocked");
    EXPECT(G.ships.ships[v].equipment[0] == LIGHT, "fitting kept (blocked)");

    /* same, but flag the convoy all-same-owner: remove PROCEEDS */
    G.ships.convoys[cv].flags = 2;
    EXPECT(outfit_transfer(&G.w, v, 0, LIGHT, 1, 1) == 1, "flag 2 lets leader strip");
    EXPECT(G.ships.ships[v].equipment[0] == 0xff, "fitting removed once flagged");

    /* a NON-leader member of a mixed convoy: remove PROCEEDS */
    world_init();
    v = mk_ship(0, 0, 100000);
    G.ships.ships[v].equipment[0] = LIGHT;
    cv = mk_convoy(0, 0, SHIPS_NONE, 0);     /* leader is some other ship */
    G.ships.ships[v].convoy = cv;
    o = mk_office(0, 0);
    EXPECT(outfit_transfer(&G.w, v, 0, LIGHT, 1, 1) == 1, "non-leader can strip");
    EXPECT(G.ships.ships[v].equipment[0] == 0xff, "non-leader fitting removed");
    ships_destroy(&G.ships);
}

/* ── op_queue wiring ── */

static void test_op_layout(void)
{
    op_t o = op_make_outfit(HEAVY, 7, 3, 1, 9);
    const uint8_t *b = (const uint8_t *)&o;
    uint32_t f4, f8, fc, f10;

    memcpy(&f4,  b + 0x4,  4);
    memcpy(&f8,  b + 0x8,  4);
    memcpy(&fc,  b + 0xc,  4);
    memcpy(&f10, b + 0x10, 4);
    EXPECT(f4 == (uint32_t)HEAVY, "amount @ +4, got %u", f4);
    EXPECT((f8 & 0xff) == 3, "town in low byte of +8, got %u", f8 & 0xff);
    EXPECT((f8 & 0x80000000u) != 0, "dir in bit 31 of +8");
    EXPECT(fc == 7, "ship @ +0xc, got %u", fc);
    EXPECT(f10 == 9, "count @ +0x10, got %u", f10);

    EXPECT(op_outfit_town(&o) == 3,   "op_outfit_town");
    EXPECT(op_outfit_remove(&o) == 1, "op_outfit_remove");
    EXPECT(op_outfit_ship(&o) == 7,   "op_outfit_ship");
    EXPECT(op_outfit_count(&o) == 9,  "op_outfit_count");
    EXPECT(op_amount(&o) == HEAVY,    "op_amount = the fitting type");

    /* install direction leaves bit 31 clear */
    o = op_make_outfit(LIGHT, 1, 2, 0, 4);
    memcpy(&f8, (const uint8_t *)&o + 0x8, 4);
    EXPECT((f8 & 0x80000000u) == 0, "install clears bit 31");
    EXPECT(op_outfit_remove(&o) == 0, "op_outfit_remove == 0 on install");

    EXPECT(op_is_ported(OP_XFER_FIT), "opcode 9 (outfitting) is now ported");
}

/* op_dispatch routes opcode 9 to outfit_transfer, and a submit/drain applies it. */
static void test_dispatch_and_queue(void)
{
    uint16_t v;
    trade_office_t *o;
    op_t op;
    opq_t q;

    /* install via op_dispatch */
    world_init();
    v = mk_ship(0, 0, 100000);
    o = mk_office(0, 0);
    o->fitting_stock[HEAVY] = 4000;
    op = op_make_outfit(HEAVY, v, 0, 0, 2);          /* install 2 heavy */
    EXPECT(op_dispatch(&op, &G.w) == 2, "dispatch installed 2");
    EXPECT(G.ships.ships[v].equipment[0] == HEAVY &&
           G.ships.ships[v].equipment[1] == 6, "pair installed via dispatch");
    EXPECT(o->fitting_stock[HEAVY] == 0, "office drained via dispatch");
    ships_destroy(&G.ships);

    /* remove through the full submit/drain path */
    world_init();
    v = mk_ship(0, 0, 100000);
    G.ships.ships[v].equipment[0] = LIGHT;
    G.ships.ships[v].equipment[1] = LIGHT;
    o = mk_office(0, 0);
    opq_init(&q);
    op = op_make_outfit(LIGHT, v, 0, 1, 2);          /* remove 2 light */
    opq_submit(&q, &op);
    EXPECT(opq_drain(&q, &G.w) == 1, "one op drained");
    EXPECT(G.ships.ships[v].equipment[0] == 0xff &&
           G.ships.ships[v].equipment[1] == 0xff, "both removed via queue");
    EXPECT(o->fitting_stock[LIGHT] == 2000, "office credited 2*1000 via queue, got %d",
           o->fitting_stock[LIGHT]);
    opq_free(&q);
    ships_destroy(&G.ships);
}

int main(void)
{
    test_light_install_any();
    test_light_install_mount_pref();
    test_heavy_install();
    test_install_office_clamp();
    test_install_hold_clamp();
    test_install_negative_hold();
    test_light_remove();
    test_light_remove_guard();
    test_heavy_remove();
    test_install_remove_roundtrip();
    test_aux_install();
    test_aux_install_clamps();
    test_aux_remove();
    test_gates();
    test_convoy_leader_remove_gate();
    test_op_layout();
    test_dispatch_and_queue();

    if (failures) {
        fprintf(stderr, "outfitting: %d/%d checks FAILED\n", failures, total);
        return 1;
    }
    printf("outfitting: all %d checks passed\n", total);
    return 0;
}
