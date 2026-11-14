/* rh_hooks.c — port functions vs retail on identical state (`--hook shadow:NAME,replace:NAME` or
 * `--hook @file`).
 *
 * A row = a retail VA + a wrapper. The wrapper is installed by redirecting every direct `call` to
 * the VA in the exe's .text (redirect_calls). SHADOW runs retail, keeps its result, then runs the
 * port on the identical pre-state (rh_state.c rh_shadow_ex: retail module .data + heap arena +
 * allocator metadata + the virtual clock) and compares every state dword; retail stays
 * authoritative. REPLACE runs the port instead of retail (the hybrid). A port function never calls
 * its own retail VA. Add one = a wrapper + a table row, then add the name to VERIFY_HOOKS in
 * rhost.py (CHECK_HOOKS for a shadow-only row: rh_wscheck.c's compare-after loader checks). (openrecet
 * origin, via OpenSummoners.) */
#include "rhost.h"
#include "rh_hooks.h"
#include "rh_views.h"
#include "economy.h"
#include "econ_tick.h"
#include "ships.h"
#include "trade_op.h"
#include "warehouse.h"
#include "office.h"
#include "worldsave.h"
#include <math.h>

static hook_t HOOKS[];
void rh_hook_diverged(hook_t *h, const char *fmt, ...)
{
    h->diverged++;
    if (h->first[0]) return;
    va_list ap; va_start(ap, fmt);
    int n = snprintf(h->first, sizeof h->first, "f%u ", g_frame);
    vsnprintf(h->first + n, sizeof h->first - n, fmt, ap);
    va_end(ap);
}

/* ---- the trade-price model (src/economy.c): FUN_0052e1d0 sell / FUN_0052e430 buy ----
 * __thiscall on the economy singleton 0x6de3d8 (E64 = the sell scarcity at +0x64), stack (good, town, amount);
 * pure: they only read the town record *(0x6de508) + town*0x9f8 — a return-value shadow suffices. */
typedef int (__attribute__((thiscall)) *econ_fn_t)(void *, int, int, int);
#define town_view rv_town
static int __attribute__((thiscall)) w_econ_sell(void *econ, int good, int town, int amount)
{
    hook_t *h = &HOOKS[0];
    h->calls++;
    econ_town_t t = town_view(town);
    int p = econ_price_sell(good, &t, amount, *(float *)((uint8_t *)econ + 0x64));
    if (h->mode == 2) return p;
    int r = ((econ_fn_t)(uintptr_t)0x52e1d0u)(econ, good, town, amount);
    if (r != p) rh_hook_diverged(h, "good %d town %d amount %d stock %d: retail %d port %d", good, town, amount, t.stock[good & 31], r, p);
    return r;
}
static int __attribute__((thiscall)) w_econ_buy(void *econ, int good, int town, int amount)
{
    hook_t *h = &HOOKS[1];
    h->calls++;
    econ_town_t t = town_view(town);
    int p = econ_price_buy(good, &t, amount);
    if (h->mode == 2) return p;
    int r = ((econ_fn_t)(uintptr_t)0x52e430u)(econ, good, town, amount);
    if (r != p) rh_hook_diverged(h, "good %d town %d amount %d stock %d T %d,%d,%d,%d spec %d: retail %d port %d", good, town, amount,
                         t.stock[good & 31], t.thr[good & 31][0], t.thr[good & 31][1], t.thr[good & 31][2], t.thr[good & 31][3],
                         t.specialty, r, p);
    return r;
}

/* ---- FUN_004f9220 per-(merchant,town) favour decay (src/econ_tick.c), from the monthly town tick ----
 * __thiscall on the merchant record, stack (slot, amount), retn 8; it reads and writes exactly the float at
 * merchant + 0x120 + slot*12 (fld / fstp [eax]) — the port runs on a private copy of that dword. */
typedef void (__attribute__((thiscall)) *favour_fn_t)(void *, int, unsigned);
#define FAVOUR_OFF(slot) (0x120u + (unsigned)(slot) * 0xcu)
static uint8_t g_favour_buf[0x120 + 256 * 0xc];
static void __attribute__((thiscall)) w_favour_decay(void *merchant, int slot, unsigned amount)
{
    hook_t *h = &HOOKS[2];
    h->calls++;
    if ((unsigned)slot > 255) {   /* the port takes a uint8_t slot */
        h->skipped++;
        ((favour_fn_t)(uintptr_t)0x4f9220u)(merchant, slot, amount);
        return;
    }
    if (h->mode == 2) { econ_merchant_favour_decay((uint8_t *)merchant, (uint8_t)slot, amount); return; }
    unsigned off = FAVOUR_OFF(slot);
    float f0, r, p;
    memcpy(&f0, (uint8_t *)merchant + off, 4);
    memcpy(g_favour_buf + off, &f0, 4);
    econ_merchant_favour_decay(g_favour_buf, (uint8_t)slot, amount);
    ((favour_fn_t)(uintptr_t)0x4f9220u)(merchant, slot, amount);
    memcpy(&r, (uint8_t *)merchant + off, 4); memcpy(&p, g_favour_buf + off, 4);
    if (memcmp(&r, &p, 4)) rh_hook_diverged(h, "slot %d amount %u favour %.9g: retail %.9g port %.9g", slot, amount, f0, r, p);
}

/* ---- the ship trade ops (src/trade_op.c): FUN_00537340 sell / FUN_00537450 buy, from the op dispatcher 0x535760 ----
 * __thiscall on the 16-byte op record (+4 amount i32, +8 good u16, +10 ship u16, +14 town u16). They move the ship's
 * cargo (+ reweigh, dirty bits, the buy's running average), the owner's gold + bookkeeping (FUN_004f8690 /
 * FUN_004f8840), the town stock, and store the realized amount back into op+4. Full-state shadow: retail on the real
 * records, the port on views built from them (rh_views.c) and written back field by field, so a retail write the port
 * does not model is a divergence. The record is often on the dispatcher caller's stack (outside the snapshot): its
 * 16 bytes are saved / restored here, and compared. The return value (retail: a leftover AX) is unused by every
 * caller of the dispatcher, which returns it unexamined. */
typedef int (__attribute__((thiscall)) *op_fn_t)(void *);
typedef int (__attribute__((thiscall)) *cv_op_fn_t)(void *, int);
typedef struct { uint8_t *op; int sell, office, convoy; uint8_t pre[16], ret[16]; int r; char why[64]; } trade_ctx_t;
static void trade_retail(void *c)
{
    trade_ctx_t *t = c;
    if (t->convoy) { t->r = ((cv_op_fn_t)(uintptr_t)0x539300u)(t->op, t->sell); memcpy(t->ret, t->op, 16); return; }
    uint32_t va = t->office ? (t->sell ? 0x53d2b0u : 0x53d3c0u) : (t->sell ? 0x537340u : 0x537450u);
    t->r = ((op_fn_t)(uintptr_t)va)(t->op);
    memcpy(t->ret, t->op, 16);
}

/* The office trade ops (FUN_0053d2b0 sell / FUN_0053d3c0 buy, opcodes 0x58 / 0x59): the same 16-byte op record,
 * +10 = the merchant, +14 = the town. Retail resolves the office with FUN_005308a0(merchant, town, 0) — the port's
 * office_find over the retail chain (offices GAME_WORLD+0x74 stride 0x44c, sentinel GAME_WORLD+0x8, town head
 * town+0x784, owner +0x2c4, next +0x2ca) — then works on the trade_office_t view (stock +0x4, avg +0x3b8, owner
 * +0x2c4, town +0x2c6), written back after. */
#define OFFICE_STRIDE 0x44cu
#define RV_MAX_OFFICES 4096
static uint32_t office_resolve(uint16_t merchant, uint16_t town)
{
    static office_link_t links[RV_MAX_OFFICES];
    static uint16_t heads[RV_MAX_TOWNS];
    uint16_t sent = G16(0x6de4a0u + 0x08), nt = G16(0x6de4a0u + 0x10), nm = G16(0x6de4a0u + 0x0a);
    uint32_t offices = G32(0x6de4a0u + 0x74), towns = G32(0x6de4a0u + 0x68);
    if (sent > RV_MAX_OFFICES || nt > RV_MAX_TOWNS) return 0;
    for (unsigned i = 0; i < sent; i++) {
        links[i].owner = G16(offices + i * OFFICE_STRIDE + 0x2c4);
        links[i].next = G16(offices + i * OFFICE_STRIDE + 0x2ca);
    }
    for (unsigned t = 0; t < nt; t++) heads[t] = G16(towns + t * 0x9f8u + 0x784);
    uint16_t i = office_find(links, sent, heads, nt, nm, town, merchant);
    return i == OFFICE_NONE ? 0 : offices + i * OFFICE_STRIDE;
}
static int office_port_run(trade_ctx_t *t, rv_world_t *w, int32_t *amount, uint16_t good, uint16_t merchant, uint16_t town)
{
    if (good >= 0x18 || *amount <= 0) return 0;     /* retail gates before the lookup */
    uint32_t r = office_resolve(merchant, town);
    if (!r) return 0;
    static trade_office_t o;
    memset(&o, 0, sizeof o);
    memcpy(o.stock, (const void *)(uintptr_t)(r + 0x4), sizeof o.stock);
    memcpy(o.avg_price, (const void *)(uintptr_t)(r + 0x3b8), sizeof o.avg_price);
    o.owner = G16(r + 0x2c4); o.town = G8(r + 0x2c6);
    int got = t->sell ? trade_op_office_sell_op(&w->tw, &o, good, amount, town)
                      : trade_op_office_buy_op(&w->tw, &o, good, amount, town);
    memcpy((void *)(uintptr_t)(r + 0x4), o.stock, sizeof o.stock);
    memcpy((void *)(uintptr_t)(r + 0x3b8), o.avg_price, sizeof o.avg_price);
    return got;
}
static int trade_port_run(trade_ctx_t *t)
{
    rv_ships_only = 0; rv_one_ship = -1;
    rv_world_t *w = rv_world_load(t->why, sizeof t->why);
    if (!w) return -1;
    int32_t amount; uint16_t good, ship, town;
    memcpy(&amount, t->op + 4, 4); memcpy(&good, t->op + 8, 2); memcpy(&ship, t->op + 10, 2); memcpy(&town, t->op + 14, 2);
    if (t->convoy) {                     /* +10 = the convoy, +12 = the owner; retail never writes op+4 */
        uint16_t owner; memcpy(&owner, t->op + 12, 2);
        int got = owner > 0xff ? 0      /* the port's owner is a u8; retail rejects >= the merchant count */
                : trade_op_convoy(&w->tw, ship, (uint8_t)owner, good, amount, town, t->sell);
        rv_world_store(w);
        return got;
    }
    int got = t->office ? office_port_run(t, w, &amount, good, ship, town)
            : t->sell ? trade_op_sell_op(&w->tw, ship, good, &amount, town) : trade_op_buy_op(&w->tw, ship, good, &amount, town);
    memcpy(t->op + 4, &amount, 4);       /* op+4 rewritten where retail stores it (trade_op_*_op) */
    rv_world_store(w);
    return got;
}
static void trade_port(void *c)
{
    trade_ctx_t *t = c;
    memcpy(t->op, t->pre, 16);
    if (trade_port_run(t) < 0) rh_shadow_abort("rh_views caps");
}
static int w_trade_ex(hook_t *h, void *op, int sell, int office, int convoy)
{
    h->calls++;
    trade_ctx_t c = { .op = op, .sell = sell, .office = office, .convoy = convoy };
    memcpy(c.pre, op, 16);
    if (h->mode == 2) {
        int r = trade_port_run(&c);
        if (r < 0) rh_fatal("%s replace: %s", h->name, c.why);
        return r;
    }
    if (rh_in_shadow()) { trade_retail(&c); return c.r; }
    char why[512];
    int d = rh_shadow_ex(h->name, trade_retail, trade_port, &c, why, sizeof why);
    if (memcmp(c.op, c.ret, 16)) {     /* the op record: retail's bytes stay */
        uint32_t ra, pa; memcpy(&ra, c.ret + 4, 4); memcpy(&pa, c.op + 4, 4);
        if (d <= 0) snprintf(why, sizeof why, "%s: op record differs (amount retail %d port %d)", h->name, (int)ra, (int)pa);
        d = 1;
        memcpy(c.op, c.ret, 16);
    }
    if (d > 0) {
        int32_t a; uint16_t g, sh, tw; memcpy(&a, c.pre + 4, 4); memcpy(&g, c.pre + 8, 2); memcpy(&sh, c.pre + 10, 2); memcpy(&tw, c.pre + 14, 2);
        rh_hook_diverged(h, "%s %s %u good %u amount %d town %u — %s", sell ? "sell" : "buy", convoy ? "convoy" : office ? "merchant" : "ship",
                         sh, g, (int)a, tw, why);
    } else if (d < 0) h->skipped++;
    return c.r;
}
static int w_trade(hook_t *h, void *op, int sell, int office) { return w_trade_ex(h, op, sell, office, 0); }
/* The convoy trade op (FUN_00539300, opcodes 0x19 sell / 0x1a buy): __thiscall (op, sell) on the same 16-byte op
 * record, +10 = the convoy, +12 = the owner (merchant), +14 = the town (must be the convoy's +0x1c). Sell drains the
 * owner's members in list order and prices the sum once; buy splits the budget member by member (quirk #83). */
static int __attribute__((thiscall)) w_convoy_trade(void *op, int sell) { return w_trade_ex(rh_hook_find("trade_op_convoy"), op, sell, 0, 1); }
static int __attribute__((thiscall)) w_trade_sell(void *op) { return w_trade(&HOOKS[3], op, 1, 0); }
static int __attribute__((thiscall)) w_trade_buy(void *op) { return w_trade(&HOOKS[4], op, 0, 0); }
static int __attribute__((thiscall)) w_office_sell(void *op) { return w_trade(&HOOKS[6], op, 1, 1); }
static int __attribute__((thiscall)) w_office_buy(void *op) { return w_trade(&HOOKS[7], op, 0, 1); }

/* ---- FUN_0052f3e0 the buy-price inverse solver (src/economy.c econ_solve_affordable), from the buy ops ----
 * __stdcall (good, town, budget, int *cost, int *amount), retn 14h; pure: it reads the town through
 * econ_price_buy and writes only *cost / *amount (both on the caller's stack) — an in/out-value shadow. */
typedef int (__attribute__((stdcall)) *solve_fn_t)(int, int, int, int *, int *);
static int __attribute__((stdcall)) w_solve(int good, int town, int budget, int *cost, int *amount)
{
    hook_t *h = &HOOKS[5];
    h->calls++;
    econ_town_t t = town_view(town);
    int pc = *cost, pa = *amount, c0 = pc, a0 = pa;
    econ_solve_affordable(good, &t, budget, &pc, &pa);
    if (h->mode == 2) { *cost = pc; *amount = pa; return pa; }
    int r = ((solve_fn_t)(uintptr_t)0x52f3e0u)(good, town, budget, cost, amount);
    if (*cost != pc || *amount != pa)
        rh_hook_diverged(h, "good %d town %d budget %d in cost %d amount %d: retail %d/%d port %d/%d",
                         good, town, budget, c0, a0, *cost, *amount, pc, pa);
    return r;
}

/* ---- FUN_00518860 the autotrade executor (src/ships.c ship_autotrade_step), from the ship walk 0x506720 ----
 * __thiscall on the ship record, stack (u16 ship id), retn 4. Glue over retail callees: the port runs on the views
 * (rh_views.c) and every callee seam stores the views, calls retail on the real records, reloads (the views are a
 * static world, so the port's ship pointer stays valid). The route-stop ring records are retail memory itself. */
#define AT_SHIPS 0x6dd7a0u
#define AT_RING  0x6dd728u
typedef void (__attribute__((thiscall)) *at_fn_t)(void *, int);
typedef struct { uint8_t *ship; int id; char why[64]; } at_ctx_t;
static rv_world_t *g_atw;
static char *g_atwhy;
static void at_reload(void)
{
    if (!(g_atw = rv_world_load(g_atwhy, 64))) rh_shadow_abort("rh_views caps");
    g_atw->ships.side_count = G16(AT_SHIPS + 0xf2);
}
static uint8_t *at_rec(uint16_t id) { return (uint8_t *)(uintptr_t)(G32(AT_SHIPS + 0x04) + id * 0x180u); }
static uint32_t at_town(uint8_t t) { return G32(0x6de4a0u + 0x68) + t * 0x9f8u; }
#define AT_CALL(expr) do { rv_world_store(g_atw); expr; at_reload(); } while (0)
static void at_presence_clear(void *c, uint8_t town, uint8_t m)
{ (void)c; AT_CALL(((void (__attribute__((thiscall)) *)(void *, int, int))(uintptr_t)0x535400u)((void *)0x6de588u, town, m)); }
static route_stop_t *at_route_stop(void *c, uint16_t idx)
{ (void)c; return idx < G16(AT_RING + 2) ? (route_stop_t *)(uintptr_t)(G32(AT_RING + 4) + idx * 0xdcu) : NULL; }
static void at_route_stop_free(void *c, uint16_t idx)
{ (void)c; AT_CALL(((void (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x4d4e80u)((void *)AT_RING, idx)); }
static uint32_t at_town_flags(void *c, uint8_t t) { (void)c; return G32(at_town(t) + 0x2c8); }
static uint32_t at_town_flags76c(void *c, uint8_t t) { (void)c; return G32(at_town(t) + 0x76c); }
static int at_yard_repair(void *c, uint8_t t, uint16_t id)
{
    (void)c; int r;
    AT_CALL(r = (uint8_t)((char (__attribute__((thiscall)) *)(void *, void *))(uintptr_t)0x52acd0u)((void *)(uintptr_t)at_town(t), at_rec(id)));
    return r;
}
static void at_route_trade(void *c, uint16_t id)
{
    (void)c; uint8_t *e = at_rec(id);
    AT_CALL(int office = ((int (__attribute__((thiscall)) *)(void *, int, int, int))(uintptr_t)0x5308a0u)((void *)0x6de4a0u, e[0], e[0x39], 0);
            ((void (__attribute__((thiscall)) *)(void *, void *, int))(uintptr_t)0x4d5200u)((void *)AT_RING, e, office));
}
static int at_route_stop_ok(void *c, uint16_t id)
{
    (void)c; int r;
    AT_CALL(r = (uint8_t)((char (__attribute__((thiscall)) *)(void *, void *))(uintptr_t)0x4d5ab0u)((void *)AT_RING, at_rec(id)));
    return r;
}
static void at_sail_to(void *c, uint16_t id, uint8_t dest)
{ (void)c; AT_CALL(((void (__attribute__((thiscall)) *)(void *, int, int, int, int))(uintptr_t)0x5172a0u)(at_rec(id), dest, 0, 0, id)); }
static void at_route_notice(void *c, uint8_t owner, uint8_t town, uint16_t code, uint16_t id)
{
    (void)c;
    AT_CALL(((void (__attribute__((thiscall)) *)(void *, int, int, int, int, int, int))(uintptr_t)0x548ca0u)((void *)0x6df2f0u, owner, 0, 0, town, code, id));
}
static int at_port_run(at_ctx_t *t)
{
    rv_ships_only = 0; rv_one_ship = -1;   /* (a ship_move_step shadow abort may have left them set) */
    g_atwhy = t->why;
    if (!(g_atw = rv_world_load(t->why, sizeof t->why))) return -1;
    g_atw->ships.side_count = G16(AT_SHIPS + 0xf2);
    ships_env_t env = { 0 };
    env.merchant_count = G8(0x6de4a0u + 0x0a);
    env.town_count = G8(0x6de4a0u + 0x10);
    env.trade_route_count = G16(AT_RING + 2);
    env.presence_clear = at_presence_clear;
    env.town_flags = at_town_flags;
    env.route_stop = at_route_stop;
    env.route_stop_free = at_route_stop_free;
    env.town_flags76c = at_town_flags76c;
    env.yard_repair = at_yard_repair;
    env.route_trade = at_route_trade;
    env.route_stop_ok = at_route_stop_ok;
    env.sail_to = at_sail_to;
    env.route_notice = at_route_notice;
    ship_autotrade_step(&g_atw->ships, &env, (uint16_t)t->id);
    rv_world_store(g_atw);
    return 0;
}
static void at_retail(void *c) { at_ctx_t *t = c; ((at_fn_t)(uintptr_t)0x518860u)(t->ship, t->id); }
static void at_port(void *c) { if (at_port_run(c) < 0) rh_shadow_abort("rh_views caps"); }
static void __attribute__((thiscall)) w_autotrade(void *ship, int id)
{
    hook_t *h = rh_hook_find("ship_autotrade_step");
    h->calls++;
    at_ctx_t c = { .ship = ship, .id = id & 0xffff };
    if (at_rec((uint16_t)c.id) != ship) {          /* the port indexes by the id: retail passes the walk's cursor */
        rh_hook_diverged(h, "ship %p is not record %d", ship, c.id);
        at_retail(&c);
        return;
    }
    if (h->mode == 2) { if (at_port_run(&c) < 0) rh_fatal("%s replace: %s", h->name, c.why); return; }
    if (rh_in_shadow()) { at_retail(&c); return; }
    char why[512];
    int d = rh_shadow_ex(h->name, at_retail, at_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "ship %d town %u route %u — %s", c.id, ((uint8_t *)ship)[0x39], G16((uint32_t)(uintptr_t)ship + 0x132), why);
    else if (d < 0) h->skipped++;
}

/* ---- FUN_00503230 a convoy on a trade route (src/ships.c convoy_route_continue), from the ship walk 0x506720 ----
 * __thiscall on the convoy record, no stack args. The same glue as the autotrade executor (views + retail callees,
 * the at_* seams); its own: the scratch stop (0x4d4c90 / 0x4d4dd0), the office lookup + trade split (0x5308a0 once,
 * 0x4d5200 per member), the side pool (SHIPS+0, 16-byte records), the kind-7 chronicle record (0x51a850 ctor,
 * 0x4d6530 to the owner, 0x51a880 dtor). */
static uint16_t cr_stop_alloc(void *c)
{ (void)c; uint16_t r; AT_CALL(r = (uint16_t)((short (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4d4c90u)((void *)AT_RING)); return r; }
static void cr_ring_free(void *c, uint16_t idx)
{ (void)c; AT_CALL(((void (__attribute__((thiscall)) *)(void *, int, int))(uintptr_t)0x4d4dd0u)((void *)AT_RING, idx, 0)); }
static int cr_office(void *c, uint8_t owner, uint8_t town)
{ (void)c; int r; AT_CALL(r = ((int (__attribute__((thiscall)) *)(void *, int, int, int))(uintptr_t)0x5308a0u)((void *)0x6de4a0u, owner, town, 0)); return r; }
static void cr_trade_office(void *c, uint16_t id, int office)
{ (void)c; AT_CALL(((void (__attribute__((thiscall)) *)(void *, void *, int))(uintptr_t)0x4d5200u)((void *)AT_RING, at_rec(id), office)); }
static const uint8_t *cr_side_rec(void *c, uint16_t idx)
{ (void)c; return idx < G16(AT_SHIPS + 0xf2) ? (const uint8_t *)(uintptr_t)(G32(AT_SHIPS) + idx * 16u) : NULL; }
static void cr_report(void *c, uint8_t owner, uint8_t town, uint16_t w8, uint16_t w10, int32_t amount)
{
    (void)c;
    uint8_t rec[16];
    ((void (__attribute__((thiscall)) *)(void *))(uintptr_t)0x51a850u)(rec);
    rec[4] = 7; rec[5] = town;
    memcpy(rec + 8, &w8, 2); memcpy(rec + 10, &w10, 2); memcpy(rec + 12, &amount, 4);
    AT_CALL(((char (__attribute__((thiscall)) *)(void *, int, void *))(uintptr_t)0x4d6530u)((void *)0x6dd730u, owner, rec));
    ((void (__attribute__((thiscall)) *)(void *))(uintptr_t)0x51a880u)(rec);
}
typedef struct { uint8_t *convoy; int cid; char why[64]; } cr_ctx_t;
static int cr_port_run(cr_ctx_t *t)
{
    rv_ships_only = 0; rv_one_ship = -1;   /* (a ship_move_step shadow abort may have left them set) */
    g_atwhy = t->why;
    if (!(g_atw = rv_world_load(t->why, sizeof t->why))) return -1;
    g_atw->ships.side_count = G16(AT_SHIPS + 0xf2);
    ships_env_t env = { 0 };
    env.merchant_count = G8(0x6de4a0u + 0x0a);
    env.town_count = G8(0x6de4a0u + 0x10);
    env.trade_route_count = G16(AT_RING + 2);
    env.town_flags = at_town_flags;
    env.route_stop = at_route_stop;
    env.town_flags76c = at_town_flags76c;
    env.yard_repair = at_yard_repair;
    env.route_stop_ok = at_route_stop_ok;
    env.sail_to = at_sail_to;
    env.route_notice = at_route_notice;
    env.route_stop_alloc = cr_stop_alloc;
    env.route_ring_free = cr_ring_free;
    env.route_office = cr_office;
    env.route_trade_office = cr_trade_office;
    env.side_rec = cr_side_rec;
    env.route_report = cr_report;
    convoy_route_continue(&g_atw->ships, &env, (uint16_t)t->cid);
    rv_world_store(g_atw);
    return 0;
}
static void cr_retail(void *c) { ((void (__attribute__((thiscall)) *)(void *))(uintptr_t)0x503230u)(((cr_ctx_t *)c)->convoy); }
static void cr_port(void *c) { if (cr_port_run(c) < 0) rh_shadow_abort("rh_views caps"); }
static void __attribute__((thiscall)) w_convoy_route(void *convoy)
{
    hook_t *h = rh_hook_find("convoy_route_continue");
    h->calls++;
    uint32_t base = G32(AT_SHIPS + 0x08), off = (uint32_t)(uintptr_t)convoy - base;
    cr_ctx_t c = { .convoy = convoy, .cid = (int)(off / 0x3cu) };
    if (off % 0x3cu || c.cid >= G16(AT_SHIPS + 0xf6)) {
        rh_hook_diverged(h, "convoy %p is not a record", convoy);
        cr_retail(&c);
        return;
    }
    if (h->mode == 2) { if (cr_port_run(&c) < 0) rh_fatal("%s replace: %s", h->name, c.why); return; }
    if (rh_in_shadow()) { cr_retail(&c); return; }
    char why[512];
    int d = rh_shadow_ex(h->name, cr_retail, cr_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "convoy %d town %u status %u — %s", c.cid, G16((uint32_t)(uintptr_t)convoy + 0x1c),
                                G16((uint32_t)(uintptr_t)convoy + 0x12), why);
    else if (d < 0) h->skipped++;
}

/* ---- FUN_00502110 the convoy at-sea step (src/ships.c convoy_move_step), from the ship walk 0x506720 ----
 * __thiscall on the convoy record, stack (int every32), returns the "still at sea" byte. The at_* glue (views +
 * retail callees); the seams are retail's own calls at their call sites: 0x5303c0 merchant +8 (AI), 0x548ca0 the
 * notice, 0x51a2c0 the drift nudge (on the ENTRY leader's record, as retail's v3), 0x4d5900, 0x44f940 on
 * [0x6cbdd8], 0x517410 aim, 0x517260 the town at a point, 0x4d4dd0(.., 1), 0x5097c0(SHIPS, 1), operator delete for
 * routes; the member-death detour (0x4d8db0 / 0x4f3980 / 0x4f3ad0) as retail guards it; the derelict spawn's task,
 * view event and salvage gold (cm_wreck_alloc ...). */
typedef struct { uint8_t *convoy; int cid, every32, ret; uint16_t leader0; char why[64]; } cm_ctx_t;
static cm_ctx_t *g_cm;
static int cm_is_ai(void *c, uint8_t m)
{ (void)c; return m < G16(0x6de4a0u + 0x0a) && G16(G32(0x6de4a0u + 0x78) + m * 0x650u + 8) != 0; }
static void cm_post(void *c, uint8_t m, uint16_t code, int16_t x, int16_t y, uint16_t arg)
{ (void)c; AT_CALL(((void (__attribute__((thiscall)) *)(void *, int, int, int, int, int, int))(uintptr_t)0x548ca0u)((void *)0x6df2f0u, m, 0, x, y, code, arg)); }
static void cm_drift(void *c, uint16_t leader, uint16_t arg)
{ (void)c; AT_CALL(((void (__attribute__((thiscall)) *)(void *, int, int))(uintptr_t)0x51a2c0u)(at_rec(g_cm->leader0), leader, arg & 0xff)); }
static void cm_human(void *c, uint16_t leader)
{ (void)c; AT_CALL(((void (__attribute__((thiscall)) *)(void *, void *, int))(uintptr_t)0x4d5900u)((void *)AT_RING, at_rec(g_cm->leader0), leader)); }
static void cm_drop_route(void *c, uint16_t id)
{ (void)c; AT_CALL(((void (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x44f940u)((void *)(uintptr_t)G32(0x6cbdd8u), id)); }
static void cm_aim(void *c, ship_t *ship, uint32_t speed, int16_t wx, int16_t wy)
{
    (void)c; uint16_t id = (uint16_t)(ship - g_atw->ships.ships);
    AT_CALL(((char (__attribute__((thiscall)) *)(void *, int, int, int))(uintptr_t)0x517410u)(at_rec(id), (int)speed, wx, wy));
}
static int cm_town_at(void *c, int16_t x, int16_t y)
{ (void)c; int r; AT_CALL(r = ((int (__cdecl *)(int, int))(uintptr_t)0x517260u)((uint16_t)x, y)); return r; }
static void cm_ring_release(void *c, uint16_t idx)
{ (void)c; AT_CALL(((void (__attribute__((thiscall)) *)(void *, int, int))(uintptr_t)0x4d4dd0u)((void *)AT_RING, idx, 1)); }
static uint16_t cm_side_alloc(void *c)
{ (void)c; uint16_t r; AT_CALL(r = ((uint16_t (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x5097c0u)((void *)AT_SHIPS, 1)); return r; }
static void cm_route_free(void *c, void *p) { (void)c; ((void (__cdecl *)(void *))(uintptr_t)0x64f7e2u)(p); }
static void cm_detach(void *c, uint16_t cid, uint16_t dead)
{
    (void)c;
    uint8_t *cv = (uint8_t *)(uintptr_t)(G32(AT_SHIPS + 0x08) + cid * 0x3cu), *e = at_rec(dead);
    uint16_t h = *(uint16_t *)(cv + 2);
    typedef int (__attribute__((thiscall)) *task_fn)(void *, unsigned);
    if (h >= G16(0x6dd748u)) return;
    rv_world_store(g_atw);
    uint8_t *t = (uint8_t *)(uintptr_t)((task_fn)(uintptr_t)0x4d8db0u)((void *)0x6dd73cu, h);
    if (*(uint16_t *)(t + 6) == 52 && t[21] >= 7 && *(uint16_t *)(t + 22) == cid) {
        void *n = ((void *(__cdecl *)(unsigned))(uintptr_t)0x64f7b9u)(8);
        void *r = n ? ((void *(__attribute__((thiscall)) *)(void *))(uintptr_t)0x4f3980u)(n) : NULL;
        uint8_t *t2 = (uint8_t *)(uintptr_t)((task_fn)(uintptr_t)0x4d8db0u)((void *)0x6dd73cu, h);
        ((char (__attribute__((thiscall)) *)(void *, int, int, int, int))(uintptr_t)0x4f3ad0u)(r, e[0], 2, *(uint16_t *)(e + 350), *(int *)(t2 + 8));
        *(void **)((uint8_t *)(uintptr_t)((task_fn)(uintptr_t)0x4d8db0u)((void *)0x6dd73cu, h) + 8) = r;
    }
    at_reload();
}
/* the derelict spawn's externals (0x5029f0): a type-18 scheduler task (0x4d8cf0(pool, due) — its edi argument is
 * overwritten unread) carrying the leader's convoy field, the map view event 0x4885a0 when [0x6ce6d0]+148 == 3, and
 * the AI owner's gold (merchant +0, mapped in the views: read / write the view) */
static void cm_wreck_alloc(void *c, uint16_t cid, uint32_t tick)
{
    (void)c;
    uint16_t lead = g_atw->ships.convoys[cid].leader;
    uint8_t *t;
    AT_CALL(t = (uint8_t *)(uintptr_t)((int (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x4d8cf0u)((void *)0x6dd73cu, (int)tick));
    *(uint16_t *)(t + 6) = 18;
    *(uint16_t *)(t + 10) = 0xffff;
    *(uint16_t *)(t + 8) = g_atw->ships.ships[lead].convoy;
    *(uint32_t *)(t + 12) = tick;
}
static void cm_view_wreck(void *c)
{
    (void)c;
    uint32_t v = G32(0x6ce6d0u);
    if (v && G32(v + 148) == 3) {
        int local = 0;
        AT_CALL(((int (__attribute__((thiscall)) *)(void *, int *, void *, int))(uintptr_t)0x4885a0u)((void *)(uintptr_t)v, &local, NULL, 0));
    }
}
static int32_t cm_gold(void *c, uint8_t m) { (void)c; return g_atw->merchant[m].gold; }
static void cm_set_gold(void *c, uint8_t m, int32_t g) { (void)c; g_atw->merchant[m].gold = g; }
static int cm_port_run(cm_ctx_t *t)
{
    rv_ships_only = 0; rv_one_ship = -1;   /* (a ship_move_step shadow abort may have left them set) */
    g_atwhy = t->why; g_cm = t;
    if (!(g_atw = rv_world_load(t->why, sizeof t->why))) return -1;
    g_atw->ships.side_count = G16(AT_SHIPS + 0xf2);
    ships_env_t env = { 0 };
    env.player = G8(0x6dfc14u);
    env.merchant_count = G8(0x6de4a0u + 0x0a);
    env.town_count = G8(0x6de4a0u + 0x10);
    env.trade_route_count = G16(AT_RING + 2);
    env.merchant_is_ai = cm_is_ai;
    env.post_event = cm_post;
    env.drift_nudge = cm_drift;
    env.human_notify = cm_human;
    env.view_drop_route = cm_drop_route;
    env.route_free = cm_route_free;
    env.town_flags = at_town_flags;
    env.nav_aim = cm_aim;
    env.nav_pos_to_town = cm_town_at;
    env.trade_route_release = cm_ring_release;
    env.side_record_alloc = cm_side_alloc;
    env.member_view_detach = cm_detach;
    env.wreck_alloc = cm_wreck_alloc;
    env.view_wreck_event = cm_view_wreck;
    env.merchant_gold = cm_gold;
    env.merchant_set_gold = cm_set_gold;
    t->ret = convoy_move_step(&g_atw->ships, &env, (uint16_t)t->cid, G32(0x6de4b4u), t->every32) & 0xff;
    rv_world_store(g_atw);
    return 0;
}
static int g_cm_retail_ret;
static void cm_retail(void *c)
{
    cm_ctx_t *t = c;
    g_cm_retail_ret = (uint8_t)((char (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x502110u)(t->convoy, t->every32);
}
static void cm_port(void *c) { if (cm_port_run(c) < 0) rh_shadow_abort("rh_views caps"); }
/* every convoy at sea, every tick: a full-state shadow of each call ran the corpus at ~13 fps (mission worlds have
 * dozens of AI convoys), so shadow mode compares 1 call in CM_SAMPLE and runs the rest as plain retail; `calls`
 * counts the compared ones. Replace mode runs the port on every call. */
#define CM_SAMPLE 16
static char __attribute__((thiscall)) w_convoy_move(void *convoy, int every32)
{
    hook_t *h = rh_hook_find("convoy_move_step");
    static uint32_t seen;
    if (h->mode != 2 && !rh_in_shadow() && (seen++ % CM_SAMPLE) != 0)
        return ((char (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x502110u)(convoy, every32);
    h->calls++;
    uint32_t off = (uint32_t)(uintptr_t)convoy - G32(AT_SHIPS + 0x08);
    cm_ctx_t c = { .convoy = convoy, .cid = (int)(off / 0x3cu), .every32 = every32,
                   .leader0 = *(uint16_t *)((uint8_t *)convoy + 0x10) };
    if (off % 0x3cu || c.cid >= G16(AT_SHIPS + 0xf6)) {
        rh_hook_diverged(h, "convoy %p is not a record", convoy);
        cm_retail(&c);
        return (char)g_cm_retail_ret;
    }
    if (h->mode == 2) { if (cm_port_run(&c) < 0) rh_fatal("%s replace: %s", h->name, c.why); return (char)c.ret; }
    if (rh_in_shadow()) { cm_retail(&c); return (char)g_cm_retail_ret; }
    char why[512];
    int d = rh_shadow_ex(h->name, cm_retail, cm_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "convoy %d status %u leader %u — %s", c.cid, G16((uint32_t)(uintptr_t)convoy + 0x12), c.leader0, why);
    else if (d == 0 && c.ret != g_cm_retail_ret) rh_hook_diverged(h, "convoy %d: returns retail %d port %d", c.cid, g_cm_retail_ret, c.ret);
    else if (d < 0) h->skipped++;
    return (char)g_cm_retail_ret;
}

/* ---- FUN_00516cc0 the lone ship's at-sea step (src/ships.c ship_move_step), from the ship walk 0x506720 ----
 * __thiscall on the ship record, stack (u16 id), returns the "still at sea" byte. The cm_* / at_* glue; its own: the
 * harbour approach point (dword_6DDBB0 / B4 [13 × byte_6DE4B8[town]]), the merchant home town (+0x19), sim_live
 * (DAT_006df31c == 0), and the sail-home op 0x54aa70 — retail's record is FIVE DWORDS {0, id, town, x, y}, the
 * port's seam five u16s (widened here). Shadow samples 1 call in 16 like the convoy step (every ship at sea, every
 * tick). */
typedef struct { uint8_t *ship; int id, ret; char why[64]; } sm_ctx_t;
static uint8_t sm_home(void *c, uint8_t m) { (void)c; return G8(G32(0x6de4a0u + 0x78) + m * 0x650u + 0x19); }
static int sm_approach(void *c, uint8_t town, int16_t *x, int16_t *y)
{
    (void)c; uint32_t k = 13u * G8(0x6de4b8u + town);
    *x = (int16_t)G32(0x6ddbb0u + 4 * k); *y = (int16_t)G32(0x6ddbb4u + 4 * k);
    return 1;
}
static void sm_enqueue(void *c, const uint16_t rec[5])
{
    (void)c;
    uint32_t r[5] = { rec[0], rec[1], rec[2], (uint32_t)(int32_t)(int16_t)rec[3], (uint32_t)(int32_t)(int16_t)rec[4] };
    AT_CALL(((void (__attribute__((thiscall)) *)(void *, void *))(uintptr_t)0x54aa70u)((void *)0x6df2f0u, r));
}
static int sm_port_run(sm_ctx_t *t)
{
    g_atwhy = t->why;
    /* ship_move_step touches its own record only, and a post-load catch-up runs ~300k calls in one frame (two
     * game weeks x ~86 ships at sea): the full views (~200 us a call) stalled it — load / store that one ship */
    rv_one_ship = t->id;
    if (!(g_atw = rv_world_load(t->why, sizeof t->why))) { rv_one_ship = -1; return -1; }
    g_atw->ships.side_count = G16(AT_SHIPS + 0xf2);
    ships_env_t env = { 0 };
    env.player = G8(0x6dfc14u);
    env.merchant_count = G8(0x6de4a0u + 0x0a);
    env.town_count = G8(0x6de4a0u + 0x10);
    env.sim_live = G32(0x6df31cu) == 0;
    env.merchant_is_ai = cm_is_ai;
    env.merchant_home_town = sm_home;
    env.town_approach = sm_approach;
    env.enqueue_op = sm_enqueue;
    env.nav_aim = cm_aim;
    env.nav_pos_to_town = cm_town_at;
    env.view_drop_route = cm_drop_route;
    env.post_event = cm_post;
    env.route_free = cm_route_free;
    t->ret = ship_move_step(&g_atw->ships, &env, (uint16_t)t->id, G32(0x6de4b4u)) & 0xff;
    rv_world_store(g_atw);
    rv_one_ship = -1;
    return 0;
}
static int g_sm_retail_ret;
static void sm_retail(void *c)
{
    sm_ctx_t *t = c;
    g_sm_retail_ret = (uint8_t)((char (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x516cc0u)(t->ship, t->id);
}
static void sm_port(void *c) { if (sm_port_run(c) < 0) rh_shadow_abort("rh_views caps"); }
#define SM_SAMPLE 256   /* ~2.5M calls per scenario: 1/16 was still hours of full-state shadows */
static char __attribute__((thiscall)) w_ship_move(void *ship, int id)
{
    hook_t *h = rh_hook_find("ship_move_step");
    static uint32_t seen;
    sm_ctx_t c = { .ship = ship, .id = id & 0xffff };
    if (h->mode != 2 && !rh_in_shadow() && (seen++ % SM_SAMPLE) != 0) { sm_retail(&c); return (char)g_sm_retail_ret; }
    h->calls++;
    if (at_rec((uint16_t)c.id) != ship) {
        rh_hook_diverged(h, "ship %p is not record %d", ship, c.id);
        sm_retail(&c);
        return (char)g_sm_retail_ret;
    }
    if (h->mode == 2) { if (sm_port_run(&c) < 0) rh_fatal("%s replace: %s", h->name, c.why); return (char)c.ret; }
    if (rh_in_shadow()) { sm_retail(&c); return (char)g_sm_retail_ret; }
    char why[512];
    int d = rh_shadow_ex(h->name, sm_retail, sm_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "ship %d status %u wp %u — %s", c.id, G16((uint32_t)(uintptr_t)ship + 0x134), G16((uint32_t)(uintptr_t)ship + 0x34), why);
    else if (d == 0 && c.ret != g_sm_retail_ret) rh_hook_diverged(h, "ship %d: returns retail %d port %d", c.id, g_sm_retail_ret, c.ret);
    else if (d < 0) h->skipped++;
    return (char)g_sm_retail_ret;
}

/* ---- FUN_0052a020 the monthly per-town tick (src/econ_tick.c econ_tick_town_monthly), from the day driver 0x5315c0 ----
 * __thiscall on the town record, no stack args. The port works on the retail byte images themselves (gameworld_t
 * points at GAME_WORLD's arrays): the special merchant's favour decay (FUN_004f9220, the port's own) + the 11-dword
 * ledger roll. Full-state shadow. */
typedef void (__attribute__((thiscall)) *town_fn_t)(void *);
static void mt_retail(void *c) { ((town_fn_t)(uintptr_t)0x52a020u)(c); }
static void mt_port(void *c)
{
    gameworld_t gw = { 0 };
    gw.merchant_count = G16(0x6de4a0u + 0x0a);
    gw.offices_count = G16(0x6de4a0u + 0x08);
    gw.town_count = G16(0x6de4a0u + 0x10);
    gw.tick = G32(0x6de4a0u + 0x14);
    gw.merchants = (uint8_t *)(uintptr_t)G32(0x6de4a0u + 0x78);
    gw.towns = (uint8_t *)(uintptr_t)G32(0x6de4a0u + 0x68);
    gw.offices = (uint8_t *)(uintptr_t)G32(0x6de4a0u + 0x74);
    econ_tick_town_monthly(&gw, c);
}
static void __attribute__((thiscall)) w_town_monthly(void *town)
{
    hook_t *h = rh_hook_find("econ_tick_town_monthly");
    h->calls++;
    if (h->mode == 2) { mt_port(town); return; }
    if (rh_in_shadow()) { mt_retail(town); return; }
    char why[512];
    int d = rh_shadow_ex(h->name, mt_retail, mt_port, town, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "town %u — %s", ((uint8_t *)town)[0x2c0], why);
    else if (d < 0) h->skipped++;
}

static hook_t HOOKS[] = {
    { "econ_price_sell", 0x52e1d0u, (void *)w_econ_sell, (void *)w_econ_sell, 0, 0, 0, 0, "" },
    { "econ_price_buy",  0x52e430u, (void *)w_econ_buy,  (void *)w_econ_buy,  0, 0, 0, 0, "" },
    { "econ_favour_decay", 0x4f9220u, (void *)w_favour_decay, (void *)w_favour_decay, 0, 0, 0, 0, "" },
    { "trade_op_sell",   0x537340u, (void *)w_trade_sell, (void *)w_trade_sell, 0, 0, 0, 0, "" },
    { "trade_op_buy",    0x537450u, (void *)w_trade_buy,  (void *)w_trade_buy,  0, 0, 0, 0, "" },
    { "econ_solve_affordable", 0x52f3e0u, (void *)w_solve, (void *)w_solve, 0, 0, 0, 0, "" },
    { "trade_op_office_sell", 0x53d2b0u, (void *)w_office_sell, (void *)w_office_sell, 0, 0, 0, 0, "" },
    { "trade_op_office_buy",  0x53d3c0u, (void *)w_office_buy,  (void *)w_office_buy,  0, 0, 0, 0, "" },
    { "ship_autotrade_step", 0x518860u, (void *)w_autotrade, (void *)w_autotrade, 0, 0, 0, 0, "" },
    { "econ_tick_town_monthly", 0x52a020u, (void *)w_town_monthly, (void *)w_town_monthly, 0, 0, 0, 0, "" },
    { "trade_op_convoy", 0x539300u, (void *)w_convoy_trade, (void *)w_convoy_trade, 0, 0, 0, 0, "" },
    { "convoy_route_continue", 0x503230u, (void *)w_convoy_route, (void *)w_convoy_route, 0, 0, 0, 0, "" },
    { "convoy_move_step", 0x502110u, (void *)w_convoy_move, (void *)w_convoy_move, 0, 0, 0, 0, "" },
    { "ship_move_step", 0x516cc0u, (void *)w_ship_move, (void *)w_ship_move, 0, 0, 0, 0, "" },
    /* the save loader, compare-after (rh_wscheck.c; shadow only) */
    { "ws_pat",       0x549f40u, (void *)rh_ws_pat,       NULL, 0, 0, 0, 0, "", 0 },
    { "ws_gw",        0x52fb60u, (void *)rh_ws_gw,        NULL, 0, 0, 0, 0, "", 0 },
    { "ws_ships",     0x504230u, (void *)rh_ws_ships,     NULL, 0, 0, 0, 0, "", 0 },
    { "ws_pendops",   0x4d6350u, (void *)rh_ws_pendops,   NULL, 0, 0, 0, 0, "", 0 },
    { "ws_blk4",      0x4d4bc0u, (void *)rh_ws_blk4,      NULL, 0, 0, 0, 0, "", 0 },
    { "ws_timerops",  0x4d81e0u, (void *)rh_ws_timerops,  NULL, 0, 0, 0, 0, "", 0 },
    { "ws_aiplayers", 0x611ae0u, (void *)rh_ws_aiplayers, NULL, 0, 0, 0, 0, "", 0 },
    { "ws_names",     0x511e30u, (void *)rh_ws_names,     NULL, 0, 0, 0, 0, "", 0 },
    { "ws_pst",       0x54da60u, (void *)rh_ws_pst,       NULL, 0, 0, 0, 0, "", 0 },
    { NULL, 0, NULL, NULL, 0, 0, 0, 0, "", 0 },
};

hook_t *rh_hook_find(const char *n)
{
    for (hook_t *h = HOOKS; h->name; h++) if (!strcmp(h->name, n)) return h;
    return NULL;
}

void rh_hooks_install(void)
{
    if (!O.hooks || !*O.hooks) return;
    static char spec[16384];
    if (O.hooks[0] == '@') {
        FILE *f = fopen(O.hooks + 1, "r");
        size_t n = f ? fread(spec, 1, sizeof spec - 1, f) : 0;
        if (f) fclose(f);
        spec[n] = 0;
    } else snprintf(spec, sizeof spec, "%s", O.hooks);
    for (char *t = strtok(spec, ", \r\n"); t; t = strtok(NULL, ", \r\n")) {
        char *c = strchr(t, ':');
        if (!c) rh_fatal("--hook %s: want shadow:NAME or replace:NAME", t);
        *c = 0;
        hook_t *h = rh_hook_find(c + 1);
        if (!h) rh_fatal("--hook: unknown hook %s", c + 1);
        h->mode = !strcmp(t, "shadow") ? 1 : !strcmp(t, "replace") ? 2 : 0;
        void *w = h->mode == 1 ? h->shadow : h->mode == 2 ? h->replace : NULL;
        if (!w) rh_fatal("--hook %s:%s: no such wrapper", t, h->name);
        int n = redirect_calls(h->va, w);
        rh_log("hook %s:%s at %08x (%d call sites)\n", t, h->name, h->va, n);
    }
}

void rh_hooks_report(void)
{
    for (hook_t *h = HOOKS; h->name; h++)
        if (h->mode)
            rh_log("hook-result %s mode=%s calls=%ld diverged=%ld skipped=%ld%s%s\n", h->name, h->mode == 1 ? "shadow" : "replace",
                   h->calls, h->diverged, h->skipped, h->first[0] ? " first: " : "", h->first);
}

/* ---- oracles (P1, openrecet tools/oracle): retail's function called DIRECTLY on crafted inputs vs the port ----
 * For functions that only touch what they are handed (no globals), so a host buffer stands in for retail's
 * record. Runs at frame 2 under retail's own CW (0x027F). Inputs: a fixed xorshift stream (reproducible). */
static uint32_t g_orng = 0x2545f491u;
static uint32_t orng(void) { g_orng ^= g_orng << 13; g_orng ^= g_orng >> 17; g_orng ^= g_orng << 5; return g_orng; }
static float ofloat(long i)   /* realistic magnitudes, every fraction bit pattern; every 4th a raw finite pattern */
{
    float f;
    if (i % 4 == 3) { uint32_t b; do b = orng(); while (((b >> 23) & 0xff) == 0xff); memcpy(&f, &b, 4); return f; }
    f = (float)((int32_t)(orng() % 40001u) - 20000) / 100.0f;
    uint32_t b; memcpy(&b, &f, 4); b ^= orng() & 0xfffu; memcpy(&f, &b, 4);
    return f;
}
static long oracle_favour_decay(long n, char *first, size_t fn)
{
    static uint8_t rb[sizeof g_favour_buf], pb[sizeof g_favour_buf];
    long bad = 0;
    for (long i = 0; i < n; i++) {
        int slot = (int)(orng() & 0xff);
        unsigned off = FAVOUR_OFF(slot);
        uint32_t amount = i % 5 == 0 ? orng() : i % 5 == 1 ? 999990u + orng() % 20u : i % 5 == 2 ? orng() % 20000u : orng() % 1000000u;
        float f = ofloat(i), r, p;
        memcpy(rb + off, &f, 4); memcpy(pb + off, &f, 4);
        ((favour_fn_t)(uintptr_t)0x4f9220u)(rb, slot, amount);
        econ_merchant_favour_decay(pb, (uint8_t)slot, amount);
        memcpy(&r, rb + off, 4); memcpy(&p, pb + off, 4);
        if (memcmp(&r, &p, 4) && !bad++)
            snprintf(first, fn, "favour %.9g amount %u: retail %.9g port %.9g", f, amount, r, p);
    }
    return bad;
}
/* the cargo family — running-average folds. Retail thiscall on the ship / office record: (good, amount, cost)
 * or (good, amount, float unit_price). A ship record is the port's ship_t (same layout); an office is
 * translated (retail: stock +4 + good*4, average +0x3b8 + good*4). */
typedef void (__attribute__((thiscall)) *cargo_i_fn_t)(void *, int, int, int);
typedef void (__attribute__((thiscall)) *cargo_f_fn_t)(void *, int, int, float);
static int oamount(long i)    /* hold-sized: whole units, odd lots, and past 2^24 */
{
    switch (i % 4) {
    case 0: return (int)(orng() % 5000u) + 1;
    case 1: return ((int)(orng() % 400u) + 1) * (orng() & 1 ? 2000 : 200);
    case 2: return (int)(orng() % 3000000u) + 1;
    default: return (int)(orng() % 40000000u) + 1;
    }
}
static float oprice(void) { float f = (float)(orng() % 500000u + 1) / 100.0f; uint32_t b; memcpy(&b, &f, 4); b ^= orng() & 0x3ffu; memcpy(&f, &b, 4); return f; }
static long oracle_ship_cargo(long n, char *first, size_t fn, int stow)
{
    /* retail's record: convoy +0x8, dirty +0x3c, wares +0x54, avg_price +0xb4 (the port's ship_t lacks the
     * +0x4c field, so its later members sit 4 bytes lower: translated here) */
    static uint8_t rs[0x200];
    static ship_t ps;
    ships_t s; memset(&s, 0, sizeof s);
    s.ships = &ps; s.ships_size = 1; s.convoys_size = 0;   /* convoy 0xffff: retail's mark-dirty skips the convoy table too */
    long bad = 0, skipped = 0;
    for (long i = 0; i < n; i++) {
        int good = (int)(orng() % 24u), amount = oamount(i), cost = (int)(orng() % 2000000000u);
        int old = i % 3 == 0 ? 0 : oamount(i + 1);
        float unit = oprice(), avg0 = oprice();
        uint16_t cv = 0xffff;
        memset(rs, 0, sizeof rs); memset(&ps, 0, sizeof ps);
        memcpy(rs + 8, &cv, 2); memcpy(rs + 0x54 + 4 * good, &old, 4); memcpy(rs + 0xb4 + 4 * good, &avg0, 4);
        ps.convoy = cv; ps.wares[good] = old; ps.avg_price[good] = avg0;
        if (stow) { ((cargo_f_fn_t)(uintptr_t)0x5180c0u)(rs, good, amount, unit); ship_stow_cargo(&s, 0, (uint16_t)good, amount, unit); }
        else      { ((cargo_i_fn_t)(uintptr_t)0x517fe0u)(rs, good, amount, cost); ship_add_cargo(&s, 0, (uint16_t)good, amount, cost); }
        int rw; float ra; uint16_t rd;
        memcpy(&rw, rs + 0x54 + 4 * good, 4); memcpy(&ra, rs + 0xb4 + 4 * good, 4); memcpy(&rd, rs + 0x3c, 2);
        if (!stow && rw == 0 && !isfinite(ra)) { skipped++; continue; }   /* DEVIATION: the port's div0 guard */
        if ((rw != ps.wares[good] || memcmp(&ra, &ps.avg_price[good], 4) || rd != ps.dirty) && !bad++)
            snprintf(first, fn, "good %d old %d avg %.9g amount %d %s %.9g: retail wares %d avg %.9g dirty %x port wares %d avg %.9g dirty %x",
                     good, old, avg0, amount, stow ? "unit" : "cost", stow ? unit : (float)cost, rw, ra, rd, ps.wares[good],
                     ps.avg_price[good], ps.dirty);
    }
    if (skipped) { size_t l = strlen(first); snprintf(first + l, fn - l, "%s(%ld skipped: retail div0, port guard)", l ? " " : "", skipped); }
    return bad;
}
static long oracle_ship_add_cargo(long n, char *f, size_t fn) { return oracle_ship_cargo(n, f, fn, 0); }
static long oracle_ship_stow_cargo(long n, char *f, size_t fn) { return oracle_ship_cargo(n, f, fn, 1); }
static long oracle_office_cargo(long n, char *first, size_t fn, int stow)
{
    static uint8_t ro[0x3b8 + 4 * TRADE_NWARES];
    static trade_office_t po;
    long bad = 0;
    for (long i = 0; i < n; i++) {
        int good = (int)(orng() % 24u), amount = oamount(i), cost = (int)(orng() % 2000000000u);
        int old = i % 3 == 0 ? 0 : oamount(i + 1);
        float unit = oprice(), avg0 = oprice();
        memset(ro, 0, sizeof ro); memset(&po, 0, sizeof po);
        memcpy(ro + 4 + 4 * good, &old, 4); memcpy(ro + 0x3b8 + 4 * good, &avg0, 4);
        po.stock[good] = old; po.avg_price[good] = avg0;
        if (stow) { ((cargo_f_fn_t)(uintptr_t)0x4ff6f0u)(ro, good, amount, unit); office_stow_cargo(&po, (uint16_t)good, amount, unit); }
        else      { ((cargo_i_fn_t)(uintptr_t)0x5007a0u)(ro, good, amount, cost); office_add_cargo(&po, (uint16_t)good, amount, cost); }
        int rst; float ravg;
        memcpy(&rst, ro + 4 + 4 * good, 4); memcpy(&ravg, ro + 0x3b8 + 4 * good, 4);
        if ((rst != po.stock[good] || memcmp(&ravg, &po.avg_price[good], 4)) && !bad++)
            snprintf(first, fn, "good %d old %d avg %.9g amount %d %s %.9g: retail stock %d avg %.9g port stock %d avg %.9g",
                     good, old, avg0, amount, stow ? "unit" : "cost", stow ? unit : (float)cost, rst, ravg, po.stock[good], po.avg_price[good]);
    }
    return bad;
}
static long oracle_office_add_cargo(long n, char *f, size_t fn) { return oracle_office_cargo(n, f, fn, 0); }
static long oracle_office_stow_cargo(long n, char *f, size_t fn) { return oracle_office_cargo(n, f, fn, 1); }

/* FUN_005182b0 ship_reweigh: __thiscall on the ship record → free hold. A random record (every byte), then the inputs
 * it folds made realistic: wares (hold-sized, past 2^24), avg prices, fittings 0..7 (>= 6 = empty). The port runs on
 * the ship_t view of the same bytes (rh_views.c); the whole 0x180-byte record is compared (the port's writes stored
 * over the pre-call bytes), so a retail write to a field ship_t does not model is a mismatch too. */
typedef int (__attribute__((thiscall)) *reweigh_fn_t)(void *);
static void reweigh_input(uint8_t *rs, long i)
{
    for (int b = 0; b < 0x180; b += 4) { uint32_t v = orng(); memcpy(rs + b, &v, 4); }
    for (int k = 0; k < 24; k++) {
        int amt = i % 5 == 4 ? (int)orng() : oamount(i + k);
        float avg = oprice();
        memcpy(rs + 0x54 + 4 * k, &amt, 4); memcpy(rs + 0xb4 + 4 * k, &avg, 4);
        rs[0x13c + k] = (uint8_t)(orng() % 8u);
    }
    if (i % 2) { uint16_t crew = (uint16_t)(orng() % 200u), aux = (uint16_t)(orng() % 100u);   /* a plausible ship */
                 uint32_t cap = orng() % 2000000u; rs[0x156] = (uint8_t)(orng() % 50u);
                 memcpy(rs + 0x40, &crew, 2); memcpy(rs + 0x154, &aux, 2); memcpy(rs + 0x10, &cap, 4); }
}
static void first_diff(char *first, size_t fn, long i, const uint8_t *r, const uint8_t *p, unsigned len, const char *extra)
{
    unsigned o = 0; while (o < len && !memcmp(r + (o & ~3u), p + (o & ~3u), 4)) o += 4;
    uint32_t rv = 0, pv = 0;
    if (o < len) { memcpy(&rv, r + o, 4); memcpy(&pv, p + o, 4); }
    snprintf(first, fn, "input %ld: %sfirst record diff +0x%x retail %08x port %08x", i, extra, o, rv, pv);
}
static long oracle_ship_reweigh(long n, char *first, size_t fn)
{
    static uint8_t rs[0x180], pre[0x180], pr[0x180];
    static ship_t ps;
    ships_t s; memset(&s, 0, sizeof s);
    s.ships = &ps; s.ships_size = 1;
    long bad = 0;
    for (long i = 0; i < n; i++) {
        reweigh_input(rs, i);
        memcpy(pre, rs, sizeof pre);
        memset(&ps, 0, sizeof ps);
        rv_ship_load(&ps, rs);
        int rr = ((reweigh_fn_t)(uintptr_t)0x5182b0u)(rs);
        int pp = ship_reweigh(&s, 0);
        memcpy(pr, pre, sizeof pr);
        rv_ship_store(&ps, pr);
        if (rr != pp || memcmp(rs, pr, sizeof pr)) {
            if (!bad++) {
                char x[64]; snprintf(x, sizeof x, "free hold retail %d port %d; ", rr, pp);
                first_diff(first, fn, i, rs, pr, sizeof pr, x);
            }
        }
    }
    return bad;
}
/* worldsave_ship_reweigh (src/worldsave.c): the same FUN_005182b0 on the raw 0x180 image the loader builds
 * (worldsave_ships_read runs it after every live ship) — the whole record compared */
static long oracle_ws_ship_reweigh(long n, char *first, size_t fn)
{
    static uint8_t rs[0x180], ps[0x180];
    long bad = 0;
    for (long i = 0; i < n; i++) {
        reweigh_input(rs, i);
        memcpy(ps, rs, sizeof ps);
        ((reweigh_fn_t)(uintptr_t)0x5182b0u)(rs);
        worldsave_ship_reweigh(ps);
        if (memcmp(rs, ps, sizeof rs) && !bad++) first_diff(first, fn, i, rs, ps, sizeof rs, "");
    }
    return bad;
}

static const struct { const char *name; long (*run)(long, char *, size_t); } ORACLES[] = {
    { "econ_favour_decay", oracle_favour_decay },
    { "ship_add_cargo", oracle_ship_add_cargo },
    { "ship_stow_cargo", oracle_ship_stow_cargo },
    { "office_add_cargo", oracle_office_add_cargo },
    { "office_stow_cargo", oracle_office_stow_cargo },
    { "ship_reweigh", oracle_ship_reweigh },
    { "ws_ship_reweigh", oracle_ws_ship_reweigh },
    { NULL, NULL },
};
void rh_oracle_run(const char *spec)
{
    char name[64]; long n = 1000000;
    snprintf(name, sizeof name, "%s", spec);
    char *c = strchr(name, ':');
    if (c) { *c = 0; n = strtol(c + 1, NULL, 10); }
    int found = 0;
    for (int i = 0; ORACLES[i].name; i++)
        if (!strcmp(name, "all") || !strcmp(ORACLES[i].name, name)) {
            char first[256] = "";
            uint16_t cw; __asm__ volatile("fnstcw %0" : "=m"(cw));
            long bad = ORACLES[i].run(n, first, sizeof first);
            rh_log("oracle-result %s n=%ld mismatches=%ld cw=%04x%s%s\n", ORACLES[i].name, n, bad, cw, first[0] ? " first: " : "", first);
            found = 1;
        }
    if (!found) rh_fatal("--oracle: unknown oracle %s", name);
}
