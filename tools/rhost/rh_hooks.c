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
#include "x87.h"
#include "rh_views.h"
#include "economy.h"
#include "econ_tick.h"
#include "ships.h"
#include "trade_op.h"
#include "warehouse.h"
#include "office.h"
#include "mtrack.h"
#include "stats.h"
#include "worldsave.h"
#include "worldcam.h"
#include "career.h"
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
#define AT_CALL(...) do { rv_world_store(g_atw); __VA_ARGS__; at_reload(); } while (0)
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
 * routes; the member-death detour (0x4d8db0 / 0x4f3980 / 0x4f3ad0) as retail guards it; the expedition departure's task,
 * view event and travel gold (cm_expedition_sched ...). */
typedef struct { uint8_t *convoy; int cid, every32, ret; uint16_t leader0; char why[64]; } cm_ctx_t;
static int cm_is_ai(void *c, uint8_t m)
{ (void)c; return m < G16(0x6de4a0u + 0x0a) && G16(G32(0x6de4a0u + 0x78) + m * 0x650u + 8) != 0; }
static void cm_post(void *c, uint8_t m, uint16_t code, int16_t x, int16_t y, uint16_t arg)
{ (void)c; AT_CALL(((void (__attribute__((thiscall)) *)(void *, int, int, int, int, int, int))(uintptr_t)0x548ca0u)((void *)0x6df2f0u, m, 0, x, y, code, arg)); }
static void cm_drift(void *c, uint16_t rec, uint16_t leader, uint16_t arg)
{ (void)c; AT_CALL(((void (__attribute__((thiscall)) *)(void *, int, int))(uintptr_t)0x51a2c0u)(at_rec(rec), leader, arg & 0xff)); }
static void cm_human(void *c, uint16_t rec, uint16_t leader)
{ (void)c; AT_CALL(((void (__attribute__((thiscall)) *)(void *, void *, int))(uintptr_t)0x4d5900u)((void *)AT_RING, at_rec(rec), leader)); }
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
/* the expedition departure's externals (0x5029f0): a type-18 scheduler task (0x4d8cf0(pool, due) — its edi argument is
 * overwritten unread) carrying the leader's convoy field, the map view event 0x4885a0 when [0x6ce6d0]+148 == 3, and
 * the AI owner's gold (merchant +0, mapped in the views: read / write the view) */
static void cm_expedition_sched(void *c, uint16_t cid, uint32_t tick)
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
static void cm_view_expedition(void *c)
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
    g_atwhy = t->why;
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
    env.expedition_sched_alloc = cm_expedition_sched;
    env.view_expedition_event = cm_view_expedition;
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

/* ---- FUN_00506720 the SHIPS per-tick step (src/ships.c ships_tick), from the world tick 0x530e80 ----
 * __thiscall on SHIPS, stack (tick = GAME_WORLD+0x14). The port walks the port / sea / convoy lists itself (the
 * move steps, the convoy route step, launch / dock / disband / free are its own code); every retail callee it
 * reaches through ships_env_t is glued here, at its retail call shape: the views are stored, retail runs on the
 * real records, the views are reloaded (AT_CALL). List heads / ledgers the port walks itself are raw retail
 * pointers (town +0x81c / +0x81e / +0x820 / +0x370 / +0x670 / +0x996, merchant +0xe). */
#define ST_VIEW   ((void *)0x6e6220u)        /* the ship-view class (FUN_006135c0 / 6132c0 / 613920) */
#define ST_BATTLE ((void *)0x6e55d0u)        /* the attack-session slots (FUN_006130b0 / 611d80) */
typedef void (__attribute__((thiscall)) *th0_t)(void *);
typedef void (__attribute__((thiscall)) *th1_t)(void *, int);
typedef void (__attribute__((thiscall)) *th2_t)(void *, int, int);
typedef char (__attribute__((thiscall)) *thc1_t)(void *, int);
static void st_fleet_daily(void *c)
{
    (void)c;
    AT_CALL(for (int k = 0; k < 5; k++) { uint32_t p = G32(AT_SHIPS + 0xc + 4 * k);
                                          if (p) ((th1_t)(uintptr_t)0x514000u)((void *)(uintptr_t)p, k); });
}
static void st_view_depart(void *c, uint16_t id) { (void)c; AT_CALL(((th2_t)(uintptr_t)0x6135c0u)(ST_VIEW, id, 0)); }
static void st_view_dock(void *c, uint16_t id) { (void)c; AT_CALL(((th1_t)(uintptr_t)0x6132c0u)(ST_VIEW, id)); }
static void st_view_release(void *c, uint16_t id) { (void)c; AT_CALL(((th1_t)(uintptr_t)0x613920u)(ST_VIEW, id)); }
static void st_view_convoy_close(void *c, uint16_t cid)
{ (void)c; uint32_t v = G32(0x6ce6d0u); if (v) AT_CALL(((th1_t)(uintptr_t)0x494a80u)((void *)(uintptr_t)v, cid)); }
static void st_view_ship_purge(void *c, uint16_t id, uint16_t code)
{
    (void)c;
    AT_CALL(uint32_t v = G32(0x6ce6d0u); if (v) ((th2_t)(uintptr_t)0x494990u)((void *)(uintptr_t)v, id, code);
            v = G32(0x6cc950u); if (v) ((th2_t)(uintptr_t)0x4778a0u)((void *)(uintptr_t)v, id, code));
}
static void st_view_invalidate(void *c) { (void)c; AT_CALL(((th0_t)(uintptr_t)0x453df0u)((void *)(uintptr_t)G32(0x6cbdd8u))); }
static void st_view_dirty(void *c) { (void)c; *(uint8_t *)(uintptr_t)(G32(0x6cbdd8u) + 0x2b22) = 1; }
static void st_ai_think(void *c, uint16_t id) { (void)c; AT_CALL(((th1_t)(uintptr_t)0x518b80u)(at_rec(id), id)); }
static void st_ai_retarget(void *c, uint16_t id) { (void)c; AT_CALL(((th0_t)(uintptr_t)0x519b50u)(at_rec(id))); }
static void st_ai_autotrade(void *c, uint16_t id) { (void)c; AT_CALL(((th1_t)(uintptr_t)0x518860u)(at_rec(id), id)); }
static uint8_t *st_convoy(uint16_t cid) { return (uint8_t *)(uintptr_t)(G32(AT_SHIPS + 0x08) + cid * 0x3cu); }
static void st_ai_patrol(void *c, uint16_t cid) { (void)c; AT_CALL(((th0_t)(uintptr_t)0x503b50u)(st_convoy(cid))); }
static void st_route_continue(void *c, uint16_t cid) { (void)c; AT_CALL(((th0_t)(uintptr_t)0x503230u)(st_convoy(cid))); }
/* the attack-session tail (FUN_006130b0 → 0x60234c, else 0x611d80 + 0x5fbfe0): the lone ship's variant reads the
 * ship's town / owner and passes its town; the convoy's reads a STALE esi in retail (the port gives the leader's)
 * and passes convoy +0x1e. `town` = the passed town. */
static void st_attack_tail(uint16_t lead, uint8_t town)
{
    uint8_t *e = at_rec(lead);
    uint8_t k = ((uint8_t (__attribute__((thiscall)) *)(void *, int, int))(uintptr_t)0x6130b0u)(ST_BATTLE, e[0x39], e[0]);
    if (k != 0xff) {
        ((int (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x60234cu)((void *)(uintptr_t)G32(0x6e55d0u + 4u * k), lead);
    } else {
        k = ((uint8_t (__attribute__((thiscall)) *)(void *))(uintptr_t)0x611d80u)(ST_BATTLE);
        ((char (__attribute__((thiscall)) *)(void *, int, int))(uintptr_t)0x5fbfe0u)((void *)(uintptr_t)G32(0x6e55d0u + 4u * k), lead, town);
    }
}
static void st_autoroute_arrive(void *c, uint16_t cid, uint16_t lead, uint8_t town)
{ (void)c; (void)cid; AT_CALL(st_attack_tail(lead, town)); }
static void st_pirate_reroute(void *c, uint16_t cid, uint16_t lead)
{
    (void)c;
    AT_CALL(uint8_t k = ((uint8_t (__attribute__((thiscall)) *)(void *))(uintptr_t)0x611d80u)(ST_BATTLE);
            ((char (__attribute__((thiscall)) *)(void *, int, int))(uintptr_t)0x5fbfe0u)((void *)(uintptr_t)G32(0x6e55d0u + 4u * k), lead, st_convoy(cid)[0x1c]));
}
static int st_ambush(void *c, uint16_t id) { (void)c; int r; AT_CALL(r = (uint8_t)((thc1_t)(uintptr_t)0x50ba80u)((void *)AT_SHIPS, id)); return r; }
static int st_follow(void *c, uint16_t id) { (void)c; int r; AT_CALL(r = (uint8_t)((thc1_t)(uintptr_t)0x50b030u)((void *)AT_SHIPS, id)); return r; }
static int st_pirate_scan(void *c, uint16_t id) { (void)c; int r; AT_CALL(r = (uint8_t)((thc1_t)(uintptr_t)0x50d9e0u)((void *)AT_SHIPS, id)); return r; }
static int st_pirate_decide(void *c, uint16_t id) { (void)c; int r; AT_CALL(r = (uint8_t)((char (__cdecl *)(int))(uintptr_t)0x515360u)(id)); return r; }
static void st_pirate_engage(void *c, uint16_t cid) { (void)c; AT_CALL(((thc1_t)(uintptr_t)0x50bc40u)((void *)AT_SHIPS, cid)); }
/* FUN_00505c90(SHIPS, &cursor): retail hands it the ADDRESS of its walk-cursor variable (a pointer to the u16
 * list slot holding the convoy); it unlinks through **cursor */
static int st_pirate_cruise(void *c, uint16_t cid)
{
    (void)c; int r;
    AT_CALL(uint16_t *slot = (uint16_t *)(uintptr_t)(AT_SHIPS + 0xec);
            while (*slot != cid && *slot < G16(AT_SHIPS + 0xf6)) slot = (uint16_t *)(st_convoy(*slot) + 8);
            r = (uint8_t)((char (__attribute__((thiscall)) *)(void *, void *))(uintptr_t)0x505c90u)((void *)AT_SHIPS, &slot));
    return r;
}
/* the departure route plot (FUN_00516bc0's tail): FUN_00445010(nav, {&pts, 2}, &ship->route) → +0x36, then the
 * travel-time estimate FUN_005169c0(ship, route) */
static uint8_t st_nav_plot(void *c, ship_t *ship, int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint32_t *eta)
{
    (void)c; uint16_t id = (uint16_t)(ship - g_atw->ships.ships); uint8_t r;
    AT_CALL(uint8_t *e = at_rec(id);
            int16_t pts[4] = { x0, y0, x1, y1 };
            uint32_t arg[2] = { (uint32_t)(uintptr_t)pts, 2 };
            r = (uint8_t)((char (__attribute__((thiscall)) *)(void *, void *, void *))(uintptr_t)0x445010u)((void *)(uintptr_t)G32(0x6cbdc8u), arg, e + 0x24);
            e[0x36] = r;
            *eta += ((uint32_t (__attribute__((thiscall)) *)(void *, uint32_t))(uintptr_t)0x5169c0u)(e, G32((uint32_t)(uintptr_t)e + 0x24)));
    return r;
}
/* the storm detour (FUN_00505290 → FUN_00447580): (nav, &route, storm point, ship point, safe wp, wp, needs-free) */
static uint8_t st_nav_detour(void *c, ship_t *ship, int16_t sx, int16_t sy, uint16_t safe)
{
    (void)c; uint16_t id = (uint16_t)(ship - g_atw->ships.ships); uint8_t r;
    AT_CALL(uint8_t *e = at_rec(id); uint32_t ea = (uint32_t)(uintptr_t)e;
            uint32_t sp = (uint16_t)sx | ((uint32_t)(uint16_t)sy << 16), pp = G16(ea + 0x1e) | ((uint32_t)G16(ea + 0x22) << 16);
            r = (uint8_t)((char (__attribute__((thiscall)) *)(void *, void *, int, int, int, int, int))(uintptr_t)0x447580u)(
                    (void *)(uintptr_t)G32(0x6cbdc8u), e + 0x24, (int)sp, (int)pp, safe, G16(ea + 0x34), e[0x36] != 0));
    return r;
}
static int32_t *st_town_ledger(void *c, uint16_t t, int which) { (void)c; return (int32_t *)(uintptr_t)(G32(0x6de4a0u + 0x68) + t * 0x9f8u + (which ? 0x670u : 0x370u)); }
static uint16_t *st_town_arrivals(void *c, uint16_t t) { (void)c; return (uint16_t *)(uintptr_t)(G32(0x6de4a0u + 0x68) + t * 0x9f8u + 0x996u); }
static uint16_t *st_town_convoy_list(void *c, uint16_t t) { (void)c; return (uint16_t *)(uintptr_t)(G32(0x6de4a0u + 0x68) + t * 0x9f8u + 0x820u); }
static uint16_t *st_town_ship_list(void *c, uint16_t t, int w) { (void)c; return (uint16_t *)(uintptr_t)(G32(0x6de4a0u + 0x68) + t * 0x9f8u + (w ? 0x81eu : 0x81cu)); }
static int st_town_distance(void *c, uint8_t a, uint8_t b)
{ (void)c; return (uint8_t)((char (__attribute__((thiscall)) *)(void *, unsigned, unsigned))(uintptr_t)0x531b70u)((void *)0x6de4a0u, a, b); }
static uint32_t st_merch(uint8_t m) { return G32(0x6de4a0u + 0x78) + m * 0x650u; }
static void st_captain_repute(void *c, uint8_t m, int n, int done)
{ (void)c; AT_CALL(((int (__attribute__((thiscall)) *)(void *, unsigned, int))(uintptr_t)0x4f9050u)((void *)(uintptr_t)st_merch(m), (unsigned)n, done)); }
static void st_merchant_ledger(void *c, uint8_t m, int income, int32_t amount)
{ (void)c; *(int32_t *)(uintptr_t)(st_merch(m) + (income ? 0x4c8u : 0x4bcu)) += amount; }
static const uint8_t *st_merchant_raw(void *c, uint8_t m) { (void)c; return (const uint8_t *)(uintptr_t)st_merch(m); }
static uint16_t *st_merchant_fleet_head(void *c, uint8_t m) { (void)c; return (uint16_t *)(uintptr_t)(st_merch(m) + 0xe); }
static void st_merchant_fleet_changed(void *c, uint8_t m) { (void)c; AT_CALL(((th0_t)(uintptr_t)0x4f5900u)((void *)(uintptr_t)st_merch(m))); }
static void st_fleet_forget(void *c, uint16_t id)
{
    (void)c;
    AT_CALL(for (int k = 0; k < 5; k++) { uint32_t p = G32(AT_SHIPS + 0xc + 4 * k);
                                          if (p) ((th1_t)(uintptr_t)0x515f00u)((void *)(uintptr_t)p, id); });
}
static void st_chronicle(void *c, uint8_t to, const uint8_t img[16])
{
    (void)c;
    uint8_t rec[16];
    ((th0_t)(uintptr_t)0x51a850u)(rec);
    memcpy(rec + 4, img + 4, 12);
    AT_CALL(((char (__attribute__((thiscall)) *)(void *, int, void *))(uintptr_t)0x4d6530u)((void *)0x6dd730u, to, rec));
    ((th0_t)(uintptr_t)0x51a880u)(rec);
}
static void st_loss_notice(void *c, uint16_t id) { (void)c; AT_CALL(((th0_t)(uintptr_t)0x519d90u)(at_rec(id))); }
/* FUN_005090e0's merchant tail: fild cargo, fstp m32; fild cap, fstp m32; fdiv m32; fstp m32 q; q + [m+0x540]
 * m32 → [m+0x540]; ++[m+0x544] u16 */
static void st_merchant_voyage(void *c, uint8_t m, int32_t cargo, uint32_t cap)
{
    (void)c; uint32_t r = st_merch(m);
    float q = spill32((long double)spill32((long double)cargo) / (long double)spill32((long double)(int32_t)cap));
    float *acc = (float *)(uintptr_t)(r + 0x540);
    *acc = spill32((long double)q + (long double)*acc);
    ++*(uint16_t *)(uintptr_t)(r + 0x544);
}
static void st_grow_convoys(ships_t *s)
{
    (void)s;
    AT_CALL(((th0_t)(uintptr_t)0x509ae0u)((void *)AT_SHIPS));
}
typedef struct { uint32_t tick; char why[64]; } st_ctx_t;
static int st_port_run(st_ctx_t *t)
{
    rv_ships_only = 0; rv_one_ship = -1;
    g_atwhy = t->why;
    rv_grow_convoys = st_grow_convoys;
    if (!(g_atw = rv_world_load(t->why, sizeof t->why))) { rv_grow_convoys = NULL; return -1; }
    ships_env_t env = { 0 };
    env.player = G8(0x6dfc14u);
    env.merchant_count = G8(0x6de4a0u + 0x0a);
    env.town_count = G8(0x6de4a0u + 0x10);
    env.trade_route_count = G16(AT_RING + 2);
    env.sim_live = G32(0x6df31cu) == 0;
    env.battle_pending = G8(0x6de52au) || G8(0x6de52bu);
    env.merchant_is_ai = cm_is_ai;
    env.merchant_home_town = sm_home;
    env.town_approach = sm_approach;
    env.enqueue_op = sm_enqueue;
    env.nav_aim = cm_aim;
    env.nav_pos_to_town = cm_town_at;
    env.nav_plot = st_nav_plot;
    env.nav_detour = st_nav_detour;
    env.view_dirty = st_view_dirty;
    env.view_invalidate = st_view_invalidate;
    env.view_drop_route = cm_drop_route;
    env.route_free = cm_route_free;
    env.post_event = cm_post;
    env.trade_route_release = cm_ring_release;
    env.side_record_alloc = cm_side_alloc;
    env.member_view_detach = cm_detach;
    env.town_flags = at_town_flags;
    env.drift_nudge = cm_drift;
    env.human_notify = cm_human;
    env.expedition_sched_alloc = cm_expedition_sched;
    env.view_expedition_event = cm_view_expedition;
    env.merchant_gold = cm_gold;
    env.merchant_set_gold = cm_set_gold;
    env.view_depart = st_view_depart;
    env.view_dock = st_view_dock;
    env.view_convoy_close = st_view_convoy_close;
    env.ai_think = st_ai_think;
    env.ai_retarget = st_ai_retarget;
    env.ai_patrol_op = st_ai_patrol;
    env.presence_clear = at_presence_clear;
    env.route_continue = st_route_continue;
    env.autoroute_arrive = st_autoroute_arrive;
    env.pirate_reroute = st_pirate_reroute;
    env.ambush_check = st_ambush;
    env.follow_step = st_follow;
    env.town_ledger = st_town_ledger;
    env.town_arrivals = st_town_arrivals;
    env.town_convoy_list = st_town_convoy_list;
    env.town_distance = st_town_distance;
    env.captain_repute = st_captain_repute;
    env.merchant_ledger = st_merchant_ledger;
    env.merchant_raw = st_merchant_raw;
    env.chronicle = st_chronicle;
    env.view_release = st_view_release;
    env.ai_autotrade = st_ai_autotrade;
    env.route_stop = at_route_stop;
    env.route_stop_free = at_route_stop_free;
    env.town_flags76c = at_town_flags76c;
    env.yard_repair = at_yard_repair;
    env.route_trade = at_route_trade;
    env.route_stop_ok = at_route_stop_ok;
    env.sail_to = at_sail_to;
    env.route_notice = at_route_notice;
    env.route_stop_alloc = cr_stop_alloc;
    env.route_ring_free = cr_ring_free;
    env.route_office = cr_office;
    env.route_trade_office = cr_trade_office;
    env.side_rec = cr_side_rec;
    env.route_report = cr_report;
    env.fleet_daily = st_fleet_daily;
    env.merchant_voyage = st_merchant_voyage;
    env.loss_notice = st_loss_notice;
    env.view_ship_purge = st_view_ship_purge;
    env.pirate_scan = st_pirate_scan;
    env.pirate_decide = st_pirate_decide;
    env.pirate_engage = st_pirate_engage;
    env.pirate_cruise = st_pirate_cruise;
    env.fleet_forget = st_fleet_forget;
    env.merchant_fleet_head = st_merchant_fleet_head;
    env.merchant_fleet_changed = st_merchant_fleet_changed;
    env.town_ship_list = st_town_ship_list;
    ships_tick(&g_atw->ships, &env, t->tick);
    rv_world_store(g_atw);
    rv_grow_convoys = NULL;
    return 0;
}
static void st_retail(void *c) { ((th1_t)(uintptr_t)0x506720u)((void *)AT_SHIPS, (int)((st_ctx_t *)c)->tick); }
static void st_port(void *c) { if (st_port_run(c) < 0) rh_shadow_abort("rh_views caps"); }
/* once per game tick; a full-state shadow every tick is affordable, but the convoy / ship steps inside already
 * sample — keep the walk at 1 in ST_SAMPLE as well so a verify run stays near the others' pace */
#define ST_SAMPLE 8
static void __attribute__((thiscall)) w_ships_tick(void *ships, int tick)
{
    hook_t *h = rh_hook_find("ships_tick");
    static uint32_t seen;
    st_ctx_t c = { .tick = (uint32_t)tick };
    if (ships != (void *)AT_SHIPS) { rh_hook_diverged(h, "this %p is not SHIPS", ships); st_retail(&c); return; }
    if (h->mode != 2 && !rh_in_shadow() && (seen++ % ST_SAMPLE) != 0) { st_retail(&c); return; }
    h->calls++;
    if (h->mode == 2) { if (st_port_run(&c) < 0) rh_fatal("%s replace: %s", h->name, c.why); return; }
    if (rh_in_shadow()) { st_retail(&c); return; }
    char why[512];
    int d = rh_shadow_ex(h->name, st_retail, st_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "tick %u — %s", c.tick, why);
    else if (d < 0) h->skipped++;
}

/* ---- FUN_0052a020 the monthly per-town tick (src/econ_tick.c econ_tick_town_monthly), from the day driver 0x5315c0 ----
 * __thiscall on the town record, no stack args. The port works on the retail byte images themselves (gameworld_t
 * points at GAME_WORLD's arrays): the special merchant's favour decay (FUN_004f9220, the port's own) + the 11-dword
 * ledger roll. Full-state shadow. */
typedef void (__attribute__((thiscall)) *town_fn_t)(void *);
static void mt_retail(void *c) { ((town_fn_t)(uintptr_t)0x52a020u)(c); }
static gameworld_t gw_view(void)
{
    gameworld_t gw = { 0 };
    gw.merchant_count = G16(0x6de4a0u + 0x0a);
    gw.offices_count = G16(0x6de4a0u + 0x08);
    gw.town_count = G16(0x6de4a0u + 0x10);
    gw.tick = G32(0x6de4a0u + 0x14);
    gw.merchants = (uint8_t *)(uintptr_t)G32(0x6de4a0u + 0x78);
    gw.towns = (uint8_t *)(uintptr_t)G32(0x6de4a0u + 0x68);
    gw.offices = (uint8_t *)(uintptr_t)G32(0x6de4a0u + 0x74);
    return gw;
}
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

/* ---- FUN_005315c0 the daily economy pass (src/econ_tick.c econ_tick_case0), from the world tick ----
 * __thiscall on GAME_WORLD, stack (char is_new_week). The port works on the retail records themselves: the monthly
 * town pass on day 1 (it derives the day from the tick; retail reads GAME_WORLD+0, which 0x5310d0 just wrote from
 * the same tick), every office's daily / weekly pass, the weekly per-town stat. Full-state shadow (once a day). */
typedef struct { int week; } ec_ctx_t;
static void ec_retail(void *c)
{ ((void (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x5315c0u)((void *)0x6de4a0u, ((ec_ctx_t *)c)->week); }
static void ec_port(void *c) { gameworld_t gw = gw_view(); econ_tick_case0(&gw, ((ec_ctx_t *)c)->week); }
static int __attribute__((thiscall)) w_econ_case0(void *gwp, int week)
{
    hook_t *h = rh_hook_find("econ_tick_case0");
    ec_ctx_t c = { (uint8_t)week };
    h->calls++;
    if (gwp != (void *)0x6de4a0u) { rh_hook_diverged(h, "this %p is not GAME_WORLD", gwp); ec_retail(&c); return 0; }
    if (h->mode == 2) { ec_port(&c); return 0; }
    if (rh_in_shadow()) { ec_retail(&c); return 0; }
    char why[512];
    int d = rh_shadow_ex(h->name, ec_retail, ec_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "tick %u week %d — %s", G32(0x6de4a0u + 0x14), c.week, why);
    else if (d < 0) h->skipped++;
    return 0;
}

/* ---- FUN_00535450 the daily merchant office-presence tracker (src/mtrack.c mtrack_daily), from the world tick ----
 * __thiscall on SUBOBJ = GAME_WORLD+0xe8, stack (tick). The SUBOBJ image (16-day history ring +0, slot ids +0xa00)
 * and the 8 slot buffers (heap pointers at +0xa08) are copied into the port's mtrack_t and back; a new slot's
 * buffer is retail's operator new(0x28) (0x64f7b9) at the port's slot_alloc, in retail's order. */
#define MT_SUB 0x6de588u
static uint32_t g_mt_new[MTRACK_SLOTS];
static int mt_alloc(void *c, unsigned i)
{ (void)c; g_mt_new[i] = (uint32_t)(uintptr_t)((void *(__cdecl *)(unsigned))(uintptr_t)0x64f7b9u)(MTRACK_SLOT_BUF); return g_mt_new[i] != 0; }
typedef struct { uint32_t tick; } mk_ctx_t;
static void mk_retail(void *c) { ((void (__attribute__((thiscall)) *)(void *, uint32_t))(uintptr_t)0x535450u)((void *)MT_SUB, ((mk_ctx_t *)c)->tick); }
static void mk_port(void *c)
{
    static mtrack_t mt;
    memset(&mt, 0, sizeof mt);
    memcpy(mt.history, (const void *)(uintptr_t)MT_SUB, MTRACK_HISTORY);
    memcpy(mt.slot_index, (const void *)(uintptr_t)(MT_SUB + 0xa00), MTRACK_SLOTS);
    for (int i = 0; i < MTRACK_SLOTS; i++) {
        uint32_t b = G32(MT_SUB + 0xa08 + 4 * i);
        if (b) memcpy(mt.slot_buf[i], (const void *)(uintptr_t)b, MTRACK_SLOT_BUF);
        g_mt_new[i] = 0;
    }
    mt.town_dist = (uint8_t *)(uintptr_t)G32(0x6de4a0u + 0x6c);
    mt.slot_alloc = mt_alloc;
    gameworld_t gw = gw_view();
    mtrack_daily(&gw, &mt, ((mk_ctx_t *)c)->tick);
    memcpy((void *)(uintptr_t)MT_SUB, mt.history, MTRACK_HISTORY);
    memcpy((void *)(uintptr_t)(MT_SUB + 0xa00), mt.slot_index, MTRACK_SLOTS);
    for (int i = 0; i < MTRACK_SLOTS; i++) {
        if (g_mt_new[i]) *(uint32_t *)(uintptr_t)(MT_SUB + 0xa08 + 4 * i) = g_mt_new[i];
        uint32_t b = G32(MT_SUB + 0xa08 + 4 * i);
        if (b) memcpy((void *)(uintptr_t)b, mt.slot_buf[i], MTRACK_SLOT_BUF);
    }
}
static void __attribute__((thiscall)) w_mtrack(void *sub, uint32_t tick)
{
    hook_t *h = rh_hook_find("mtrack_daily");
    mk_ctx_t c = { tick };
    h->calls++;
    if (sub != (void *)MT_SUB) { rh_hook_diverged(h, "this %p is not SUBOBJ", sub); mk_retail(&c); return; }
    if (h->mode == 2) { mk_port(&c); return; }
    if (rh_in_shadow()) { mk_retail(&c); return; }
    char why[512];
    int d = rh_shadow_ex(h->name, mk_retail, mk_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "tick %u — %s", tick, why);
    else if (d < 0) h->skipped++;
}

/* ---- FUN_0054de90 the daily statistics roll (src/stats.c stats_daily), from the world tick ----
 * __thiscall on the STATISTICS object 0x6dfc90, no args, returns the year flag. The records ARE retail heap memory:
 * addresses map to themselves, allocation / free are retail's operator new / delete in the port's (= retail's)
 * order, the two merchant helpers are retail's (0x4f9580 / 0x4f73d0). */
#define SR_OBJ 0x6dfc90u
static uint8_t *sr_mem(void *c, uint32_t a) { (void)c; return (uint8_t *)(uintptr_t)a; }
static uint32_t sr_alloc(void *c, uint32_t n) { (void)c; return (uint32_t)(uintptr_t)((void *(__cdecl *)(unsigned))(uintptr_t)0x64f7b9u)(n); }
static void sr_free(void *c, uint32_t a) { (void)c; ((void (__cdecl *)(void *))(uintptr_t)0x64f7e2u)((void *)(uintptr_t)a); }
static int16_t sr_4f9580(void *c, uint8_t m, uint8_t home)
{ (void)c; return ((int16_t (__attribute__((thiscall)) *)(void *, unsigned))(uintptr_t)0x4f9580u)((void *)(uintptr_t)(G32(0x6de4a0u + 0x78) + m * 0x650u), home); }
static int16_t sr_4f73d0(void *c, uint8_t m)
{ (void)c; return (int16_t)((int64_t (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4f73d0u)((void *)(uintptr_t)(G32(0x6de4a0u + 0x78) + m * 0x650u)); }
typedef struct { int ret; } sr_ctx_t;
static void sr_retail(void *c) { ((sr_ctx_t *)c)->ret = (uint8_t)((char (__attribute__((thiscall)) *)(void *))(uintptr_t)0x54de90u)((void *)SR_OBJ); }
static int g_sr_port_ret;
static void sr_port(void *c)
{
    (void)c;
    stats_env_t env = { 0 };
    env.mem = sr_mem; env.alloc = sr_alloc; env.free = sr_free;
    env.merchant_4f9580 = sr_4f9580; env.merchant_4f73d0 = sr_4f73d0;
    env.pool20 = (const uint8_t *)(uintptr_t)G32(0x6de4a0u + 0x70);
    env.pool20_count = G16(0x6de4a0u + 0x06);
    env.side_count = G16(0x6dd7a0u + 0xf2);
    gameworld_t gw = gw_view();
    gw.clockword = G32(0x6de4a0u + 0x04);
    g_sr_port_ret = stats_daily((uint8_t *)(uintptr_t)SR_OBJ, &gw, &env);
}
static char __attribute__((thiscall)) w_stats_daily(void *obj)
{
    hook_t *h = rh_hook_find("stats_daily");
    sr_ctx_t c = { 0 };
    h->calls++;
    if (obj != (void *)SR_OBJ) { rh_hook_diverged(h, "this %p is not the statistics object", obj); sr_retail(&c); return (char)c.ret; }
    if (h->mode == 2) { sr_port(&c); return (char)g_sr_port_ret; }
    if (rh_in_shadow()) { sr_retail(&c); return (char)c.ret; }
    char why[512];
    int d = rh_shadow_ex(h->name, sr_retail, sr_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "tick %u — %s", G32(0x6de4a0u + 0x14), why);
    else if (d == 0 && c.ret != g_sr_port_ret) rh_hook_diverged(h, "returns retail %d port %d", c.ret, g_sr_port_ret);
    else if (d < 0) h->skipped++;
    return (char)c.ret;
}

/* ---- FUN_004f73d0 the Hanse standing score (src/career.c) ----
 * __thiscall on the merchant record, no args, returns __ftol's edx:eax. Pure: reads the merchant's per-town floats,
 * GAME_WORLD+0x10 (town count) and the towns' +0x2c8 — a return-value shadow. Callers: the daily statistics roll,
 * the rank review / letter gate, the Diet + its picker, the broker, the Alderman-mission handler. */
typedef int64_t (__attribute__((thiscall)) *score_fn_t)(void *);
static int64_t __attribute__((thiscall)) w_hanse_score(void *merchant)
{
    hook_t *h = rh_hook_find("career_hanse_score");
    h->calls++;
    gameworld_t gw = { 0 };
    gw.town_count = G32(0x6de4a0u + 0x10);
    gw.towns = (uint8_t *)(uintptr_t)G32(0x6de4a0u + 0x68);
    int32_t p = career_hanse_score((const uint8_t *)merchant, &gw);
    if (h->mode == 2) return (int64_t)p;
    int64_t r = ((score_fn_t)(uintptr_t)0x4f73d0u)(merchant);
    if ((int32_t)r != p)
        rh_hook_diverged(h, "merchant %u: retail %d port %d", (unsigned)(((uintptr_t)merchant - G32(0x6de4a0u + 0x78)) / 0x650u), (int32_t)r, p);
    return r;
}

/* ---- FUN_004ec694 the held Alderman mission (src/career.c) ----
 * __thiscall on the scheduler 0x6dd73c, stack (merchant), retn 4, returns ax. Pure read — a return-value shadow.
 * Callers: the Alderman's office 0x5e6730, the Accept op 0x53b440, 0x526b40, 0x5ac240, 0x5f0df0, 0x5f2a20. */
typedef uint32_t (__attribute__((thiscall)) *held_fn_t)(void *, uint32_t);
static uint32_t __attribute__((thiscall)) w_held_mission(void *sched, uint32_t merchant)
{
    hook_t *h = rh_hook_find("career_held_mission");
    h->calls++;
    gameworld_t gw = { 0 };
    gw.merchant_count = (uint16_t)(G32(0x6de4a0u + 0x8) >> 16);
    gw.merchants = (uint8_t *)(uintptr_t)G32(0x6de4a0u + 0x78);
    const uint8_t *b = sched;
    sched_view_t v = { (uint8_t *)(uintptr_t)*(const uint32_t *)b, *(const uint16_t *)(b + 8), *(const uint16_t *)(b + 0xa),
                       *(const uint16_t *)(b + 0xc) };
    uint16_t p = career_held_mission(&v, &gw, merchant);
    if (h->mode == 2) return p;   /* retail: eax = 0xffff or the zero-extended index */
    uint32_t r = ((held_fn_t)(uintptr_t)0x4ec694u)(sched, merchant);
    if ((uint16_t)r != p) rh_hook_diverged(h, "merchant %u: retail %u port %u", merchant, (unsigned)(uint16_t)r, (unsigned)p);
    return r;
}

/* ---- FUN_004ec864 a pirate ship beaten → the pirate-hunt record (src/career.c) ----
 * __thiscall on the scheduler, stack (ship, victor), retn 8; writes one byte of one type-50 record (+12 or +22);
 * eax is a leftover both callers overwrite. Shadow: the port on a copy of the pool, compared with retail's after. */
typedef void (__attribute__((thiscall)) *pdef_fn_t)(void *, uint32_t, uint32_t);
static uint8_t g_pdef_copy[0x10000];   /* static: no host allocation inside retail's process state */
static void __attribute__((thiscall)) w_pirate_defeated(void *sched, uint32_t ship, uint32_t victor)
{
    hook_t *h = rh_hook_find("career_pirate_defeated");
    h->calls++;
    gameworld_t gw = { 0 };
    gw.merchant_count = (uint16_t)(G32(0x6de4a0u + 0x8) >> 16);
    const uint8_t *b = sched;
    sched_view_t v = { (uint8_t *)(uintptr_t)*(const uint32_t *)b, *(const uint16_t *)(b + 8), *(const uint16_t *)(b + 0xa),
                       *(const uint16_t *)(b + 0xc) };
    const uint8_t *ships = (const uint8_t *)(uintptr_t)G32(0x6dd7a4u), *side = (const uint8_t *)(uintptr_t)G32(0x6dd7a0u);
    uint16_t side_count = *(const uint16_t *)(uintptr_t)0x6dd892u;
    if (h->mode == 2) { career_pirate_defeated(&v, &gw, ships, side, side_count, ship, victor); return; }
    size_t n = (size_t)v.size * SCHED_REC;
    if (n > sizeof g_pdef_copy) { h->skipped++; ((pdef_fn_t)(uintptr_t)0x4ec864u)(sched, ship, victor); return; }
    memcpy(g_pdef_copy, v.pool, n);
    sched_view_t pv = v; pv.pool = g_pdef_copy;
    career_pirate_defeated(&pv, &gw, ships, side, side_count, ship, victor);
    ((pdef_fn_t)(uintptr_t)0x4ec864u)(sched, ship, victor);
    for (size_t i = 0; i < n; i++)
        if (g_pdef_copy[i] != v.pool[i]) {
            rh_hook_diverged(h, "ship %u victor %u: record %u +%u retail %02x port %02x", ship, victor, (unsigned)(i / SCHED_REC),
                             (unsigned)(i % SCHED_REC), v.pool[i], g_pdef_copy[i]);
            break;
        }
}

/* ---- FUN_004f9430 the merchant's title byte (src/career.c) ----
 * __thiscall on the merchant, no args, returns al. Pure — a return-value shadow. */
typedef uint32_t (__attribute__((thiscall)) *title_fn_t)(void *);
static uint32_t __attribute__((thiscall)) w_title(void *merchant)
{
    hook_t *h = rh_hook_find("career_merchant_title");
    h->calls++;
    uint8_t p = career_merchant_title((const uint8_t *)merchant);
    if (h->mode == 2) return p;
    uint32_t r = ((title_fn_t)(uintptr_t)0x4f9430u)(merchant);
    if ((uint8_t)r != p)
        rh_hook_diverged(h, "+15 %u +1b %u value %d: retail %u port %u", ((uint8_t *)merchant)[0x15], ((uint8_t *)merchant)[0x1b],
                         *(int32_t *)((uint8_t *)merchant + 0x46c), (unsigned)(uint8_t)r, (unsigned)p);
    return r;
}

/* ---- FUN_00529700 the Diet's candidates (src/career.c) ----
 * cdecl (out): writes out[0..23], returns al. Reads the towns, the merchants, GAME_WORLD+0x8d / +0x8e. Shadow: the
 * port into a local buffer, retail into out, the 24 bytes + al compared. Callers: the Diet 0x4dbbd0, Hanseatic info
 * 0x5e39f0, 0x5e4160. */
typedef uint32_t (__attribute__((cdecl)) *cand_fn_t)(uint8_t *);
static uint32_t __attribute__((cdecl)) w_diet_candidates(uint8_t *out)
{
    hook_t *h = rh_hook_find("career_diet_candidates");
    h->calls++;
    gameworld_t gw = { 0 };
    gw.town_count = G32(0x6de4a0u + 0x10);
    gw.towns = (uint8_t *)(uintptr_t)G32(0x6de4a0u + 0x68);
    gw.merchant_count = (uint16_t)(G32(0x6de4a0u + 0x8) >> 16);
    gw.merchants = (uint8_t *)(uintptr_t)G32(0x6de4a0u + 0x78);
    uint8_t ald = *(volatile uint8_t *)(uintptr_t)0x6de52du, ald_town = *(volatile uint8_t *)(uintptr_t)0x6de52eu;
    if (h->mode == 2) return career_diet_candidates(&gw, ald, ald_town, out);
    uint8_t pb[24];
    uint8_t p = career_diet_candidates(&gw, ald, ald_town, pb);
    uint32_t r = ((cand_fn_t)(uintptr_t)0x529700u)(out);
    if (memcmp(pb, out, 24) || (uint8_t)r != p) {
        char a[80], b[80];
        for (int i = 0; i < 24; i++) { sprintf(a + 3 * i, "%02x ", out[i]); sprintf(b + 3 * i, "%02x ", pb[i]); }
        rh_hook_diverged(h, "alderman %u town %u al %u/%u: retail %s port %s", ald, ald_town, (unsigned)(uint8_t)r, p, a, b);
    }
    return r;
}

/* ---- FUN_00529f20 a town's placeholder ranks after a Diet (src/career.c) ----
 * __thiscall on the town, writes +0x6e4..+0x6e7 only; al unused. Shadow: the port on a copy of those 4 bytes. */
typedef void (__attribute__((thiscall)) *pranks_fn_t)(void *);
static void __attribute__((thiscall)) w_placeholder_ranks(void *town)
{
    hook_t *h = rh_hook_find("career_town_placeholder_ranks");
    h->calls++;
    uint16_t nm = (uint16_t)(G32(0x6de4a0u + 0x8) >> 16);
    uint8_t ald = *(volatile uint8_t *)(uintptr_t)0x6de52du, ald_town = *(volatile uint8_t *)(uintptr_t)0x6de52eu;
    uint8_t *t = town;
    if (h->mode == 2) { career_town_placeholder_ranks(t, nm, ald, ald_town); return; }
    static uint8_t cp[GAMEWORLD_TOWN_STRIDE];
    memcpy(cp, t, GAMEWORLD_TOWN_STRIDE);
    career_town_placeholder_ranks(cp, nm, ald, ald_town);
    ((pranks_fn_t)(uintptr_t)0x529f20u)(town);
    if (memcmp(cp, t, GAMEWORLD_TOWN_STRIDE))
        rh_hook_diverged(h, "town %u mayor %02x alderman %02x/%u: retail %02x %02x %02x %02x port %02x %02x %02x %02x", t[0x2c0],
                         t[0x6f1], ald, ald_town, t[0x6e4], t[0x6e5], t[0x6e6], t[0x6e7], cp[0x6e4], cp[0x6e5], cp[0x6e6], cp[0x6e7]);
}

/* ---- FUN_004dc1f0 the Hanse Day (src/career.c) ----
 * __thiscall on the scheduler 0x6dd73c, stack (idx), retn 4, returns eax 0 / 1; from the dispatcher 0x4d85c0 (case
 * 0x21). Writes the record (and the slot at idx), the towns' ledgers; the notices, the letter and the chronicle are
 * retail's own calls. Shadow: rh_shadow_ex (retail, then the port from the same state) + the return. */
typedef int (__attribute__((thiscall)) *hday_fn_t)(void *, int);
typedef struct { void *sched; int idx, ret; } hd_ctx_t;
static void hd_notice(void *c, uint8_t m, uint16_t town)
{ (void)c; ((void (__attribute__((thiscall)) *)(void *, int, int, int, int, int, int))(uintptr_t)0x548ca0u)((void *)0x6df2f0u, m, 0, 0, town, 0x0d, town); }
/* a letter: 0x469380(letters, 0), then 0x469af0(letters, code, a, b, CString(sb), CString(sa)) — the by-value CStrings
 * built here as retail builds them (sa first), destroyed by the callee */
static void rh_letter(uint16_t code, uint16_t a, uint16_t b, uint32_t sa, uint32_t sb)
{
    ((int (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x469380u)((void *)(uintptr_t)G32(0x6cc7e8u), 0);
    char *x, *y;
    ((char **(__attribute__((thiscall)) *)(char **, const char *))(uintptr_t)0x64f2c1u)(&x, (const char *)(uintptr_t)sa);
    ((char **(__attribute__((thiscall)) *)(char **, const char *))(uintptr_t)0x64f2c1u)(&y, (const char *)(uintptr_t)sb);
    ((void (__attribute__((thiscall)) *)(void *, int, int, int, char *, char *))(uintptr_t)0x469af0u)((void *)(uintptr_t)G32(0x6cc7e8u),
                                                                                                    code, a, b, y, x);
}
static void hd_letter(void *c, uint16_t town) { (void)c; rh_letter(0x1e, town, 0, 0x6dd754u, 0x6dd755u); }
static void hd_chronicle(void *c, uint8_t kind, uint8_t town, const uint16_t w[4])
{
    (void)c;
    uint8_t rec[16];
    ((void (__attribute__((thiscall)) *)(void *))(uintptr_t)0x51a850u)(rec);
    rec[4] = kind; rec[5] = town;
    memcpy(rec + 8, w, 8);
    ((char (__attribute__((thiscall)) *)(void *, int, void *))(uintptr_t)0x4d6530u)((void *)0x6dd730u, -1, rec);
    ((void (__attribute__((thiscall)) *)(void *))(uintptr_t)0x51a880u)(rec);
}
static void hd_ledger(void *c, uint8_t *town, uint32_t amount, uint32_t cat)
{ (void)c; econ_tick_town_stat(town, (int32_t)amount, cat, G32(0x6de4a0u + 0x14)); }
static int hd_port_run(hd_ctx_t *t)
{
    const uint8_t *b = t->sched;
    uint8_t *pool = (uint8_t *)(uintptr_t)*(const uint32_t *)b;
    uint16_t head = *(const uint16_t *)(b + 8);
    gameworld_t gw = gw_view();
    gw.town_count = G32(0x6de4a0u + 0x10);
    hanse_day_env_t env = { 0, hd_notice, hd_letter, hd_chronicle, hd_ledger };
    return career_hanse_day(pool + head * SCHED_REC, pool + (uint32_t)t->idx * SCHED_REC, &gw, G8(0x6de52eu), &env);
}
static int g_hd_port_ret;
static void hd_retail(void *c) { hd_ctx_t *t = c; t->ret = ((hday_fn_t)(uintptr_t)0x4dc1f0u)(t->sched, t->idx); }
static void hd_port(void *c) { g_hd_port_ret = hd_port_run(c); }
static int __attribute__((thiscall)) w_hanse_day(void *sched, int idx)
{
    hook_t *h = rh_hook_find("career_hanse_day");
    h->calls++;
    hd_ctx_t c = { sched, idx, 0 };
    if (h->mode == 2) return hd_port_run(&c);
    if (rh_in_shadow()) { hd_retail(&c); return c.ret; }
    const uint8_t *b = sched;
    const uint8_t *r = (const uint8_t *)(uintptr_t)*(const uint32_t *)b + *(const uint16_t *)(b + 8) * SCHED_REC;
    uint32_t phase = r[0];
    char why[512];
    int d = rh_shadow_ex(h->name, hd_retail, hd_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "idx %d phase %u — %s", idx, phase, why);
    else if (d == 0 && c.ret != g_hd_port_ret) rh_hook_diverged(h, "idx %d phase %u: returns retail %d port %d", idx, phase, c.ret, g_hd_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u phase %u): %s\n", h->name, g_frame, phase, why); }
    return c.ret;
}

/* ---- FUN_004dbbd0 the Diet (src/career.c) ----
 * __thiscall on the scheduler 0x6dd73c, no args, plain retn; eax a leftover (the dispatcher's case 0x20 ignores it and
 * re-sorts). Writes the head record, the towns' seats + placeholder ranks, GAME_WORLD+0x8d / +0x8e; the notices,
 * letters, rank reviews (0x4f75f0) and the result text (0x5299f0) are retail's own calls. Shadow: rh_shadow_ex. */
typedef struct { void *sched; } dt_ctx_t;
static void dt_notice(void *c, uint8_t m, uint16_t town, uint16_t code, uint16_t arg)
{ (void)c; ((void (__attribute__((thiscall)) *)(void *, int, int, int, int, int, int))(uintptr_t)0x548ca0u)((void *)0x6df2f0u, m, 0, 0, town, code, arg); }
static void dt_letter(void *c, uint16_t code, uint16_t m, uint16_t town)
{ (void)c; if (code == 37) rh_letter(code, m, town, 0x6dd750u, 0x6dd751u); else rh_letter(code, m, town, 0x6dd752u, 0x6dd753u); }
static void dt_player_elected(void *c) { (void)c; ((void (__attribute__((thiscall)) *)(void *))(uintptr_t)0x5499f0u)((void *)0x6df2f0u); }
static void __attribute__((thiscall)) w_rank_review(void *m, int town);
static void dt_rank_review(void *c, uint8_t m, uint8_t town)
{
    (void)c;
    void *mp = (void *)(uintptr_t)(G32(0x6de4a0u + 0x78) + m * 0x650u);
    if (rh_hook_find("career_rank_review")->mode == 2) { w_rank_review(mp, town); return; }
    ((void (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x4f75f0u)(mp, town);
}
static void dt_result_text(void *c, uint8_t *slots, uint8_t *cast, uint8_t old_town, uint8_t town)
{ (void)c; ((void (__attribute__((cdecl)) *)(void *, void *, int, int))(uintptr_t)0x5299f0u)(slots, cast, old_town, town); }
static void dt_port(void *c)
{
    const uint8_t *b = ((dt_ctx_t *)c)->sched;
    uint8_t *pool = (uint8_t *)(uintptr_t)*(const uint32_t *)b;
    gameworld_t gw = gw_view();
    gw.town_count = G32(0x6de4a0u + 0x10);
    diet_env_t env = { 0, dt_notice, dt_letter, dt_player_elected, dt_rank_review, dt_result_text };
    career_diet(pool + *(const uint16_t *)(b + 8) * SCHED_REC, &gw, (uint8_t *)0x6de52du, (uint8_t *)0x6de52eu, G32(0x6dfc14u), &env);
}
static void dt_retail(void *c) { ((void (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4dbbd0u)(((dt_ctx_t *)c)->sched); }
static void __attribute__((thiscall)) w_diet(void *sched)
{
    hook_t *h = rh_hook_find("career_diet");
    h->calls++;
    dt_ctx_t c = { sched };
    if (h->mode == 2) { dt_port(&c); return; }
    if (rh_in_shadow()) { dt_retail(&c); return; }
    const uint8_t *b = sched;
    uint32_t phase = ((const uint8_t *)(uintptr_t)*(const uint32_t *)b)[*(const uint16_t *)(b + 8) * SCHED_REC];
    char why[512];
    int d = rh_shadow_ex(h->name, dt_retail, dt_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "phase %u — %s", phase, why);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u phase %u): %s\n", h->name, g_frame, phase, why); }
}

/* ---- FUN_004eafe4 the Alderman mission (src/career.c) ----
 * __thiscall on the scheduler 0x6dd73c, no args, plain retn; eax 0 / 1 (the dispatcher 0x4d85c0, case 0x32). Writes
 * the head record, the taker's +0x37 / +0xe1 / stable floats, ship / convoy flags; the accept set-up, the
 * allocation, the chronicle / notices / letters, the barns, the fleets and battles are retail's own calls. */
typedef struct { void *sched; int ret; uint32_t bx, by; } am_ctx_t;
/* The barns (case 1, last round): retail passes 0x4f9c80 two dwords of its own frame ([E-0x34] x, [E-0x38] y, E = the
 * return-address slot) that nothing in 0x4eafe4 initializes; 0x4f9c80 clamps them and spirals out from that point,
 * then 0x521900 takes the dwords whole. The entry thunk records what the caller left there; the retail trampoline
 * plants the same dwords under its own call, the port's seam starts from them (quirk #114). */
uint32_t g_am_bx, g_am_by;
int __attribute__((thiscall)) w_alderman_mission(void *sched);
__asm__(".text\n.globl _w_alderman_mission_entry\n_w_alderman_mission_entry:\n"
        "  movl -52(%esp), %eax\n  movl %eax, _g_am_bx\n  movl -56(%esp), %eax\n  movl %eax, _g_am_by\n"
        "  jmp _w_alderman_mission\n"
        ".globl _am_call_retail\n_am_call_retail:\n"
        "  movl 4(%esp), %ecx\n  movl _g_am_bx, %eax\n  movl %eax, -56(%esp)\n  movl _g_am_by, %eax\n  movl %eax, -60(%esp)\n"
        "  movl $0x4eafe4, %eax\n  call *%eax\n  ret\n");
void w_alderman_mission_entry(void);
int am_call_retail(void *sched);
#define TC(ret, ...) ((ret (__attribute__((thiscall)) *)(__VA_ARGS__))
/* the two seams go through their own hooks (ported: the port's in replace, retail's under a shadow) */
static uint32_t __attribute__((thiscall)) w_offer_valid(void *gwp, uint32_t idx);
static void __attribute__((thiscall)) w_accept_setup(void *sched, int idx);
static int am_offer_valid(void *c, uint16_t idx)
{
    (void)c;
    if (rh_hook_find("career_offer_valid")->mode == 2) return (uint8_t)w_offer_valid((void *)0x6de4a0u, idx) != 0;
    return (uint8_t)TC(int, void *, int)(uintptr_t)0x532c50u)((void *)0x6de4a0u, idx) != 0;
}
static void am_accept_setup(void *c, uint16_t idx)
{
    if (rh_hook_find("career_accept_setup")->mode == 2) { w_accept_setup(((am_ctx_t *)c)->sched, idx); return; }
    TC(void, void *, int)(uintptr_t)0x4ebf54u)(((am_ctx_t *)c)->sched, idx);
}
static uint8_t *am_sched_alloc(void *c, uint32_t due) { return TC(uint8_t *, void *, int)(uintptr_t)0x4d8cf0u)(((am_ctx_t *)c)->sched, (int)due); }
static void am_chronicle(void *c, int32_t to, const uint8_t in[16])
{
    (void)c;
    uint8_t rec[16];
    TC(void, void *)(uintptr_t)0x51a850u)(rec);
    rec[4] = in[4]; rec[5] = in[5];
    memcpy(rec + 8, in + 8, 8);
    TC(char, void *, int, void *)(uintptr_t)0x4d6530u)((void *)0x6dd730u, to, rec);
    TC(void, void *)(uintptr_t)0x51a880u)(rec);
}
static void am_notice(void *c, uint8_t m, uint16_t town, uint16_t code)
{ (void)c; TC(void, void *, int, int, int, int, int, int)(uintptr_t)0x548ca0u)((void *)0x6df2f0u, m, 0, 0, town, code, m); }
static void am_letter(void *c, uint16_t code, uint16_t a, uint16_t b, int n)
{ (void)c; rh_letter(code, a, b, 0x6dd77eu + 2u * (uint32_t)n, 0x6dd77fu + 2u * (uint32_t)n); }
static void am_office_refresh(void *c) { (void)c; void *w = (void *)(uintptr_t)G32(0x6e558cu); if (w) TC(int, void *)(uintptr_t)0x5e94b0u)(w); }
static void am_office_redraw(void *c)
{
    (void)c;
    uint8_t **w = (uint8_t **)(uintptr_t)G32(0x6e558cu);
    if (!w) return;
    uint8_t *vt = *w;
#define VT(off) (*(int (__attribute__((thiscall)) **)(void *))(vt + (off)))
    if (!(uint8_t)VT(0xc8)(w)) return;
    int32_t rect[4];
    rect[1] = VT(0x6c)(w);
    rect[0] = VT(0x70)(w);
    rect[3] = rect[1] + VT(0x48)(w);
    rect[2] = rect[0] + VT(0x44)(w);
#undef VT
    ((int (__attribute__((stdcall)) *)(int32_t *))(uintptr_t)0x4b9650u)(rect);
}
static void am_place_barn(void *c, uint8_t *town)
{
    am_ctx_t *t = c;
    TC(char, void *, void *, void *, int, int, int)(uintptr_t)0x4f9c80u)(town + 0x7a4, &t->bx, &t->by, 0x27, 0, 1);
    TC(int, void *, int, int, int, int, int)(uintptr_t)0x521900u)(town, 0xff, (int)t->bx, (int)t->by, 0x27, 0);
}
static void am_fleet_top_up(void *c, uint8_t *f, uint16_t site) { (void)c; TC(short, void *, int)(uintptr_t)0x5144a0u)(f, site); }
static int am_convoy_ready(void *c, uint16_t cv) { (void)c; return (uint8_t)TC(char, void *, int)(uintptr_t)0x50a4e0u)((void *)0x6dd7a0u, cv) != 0; }
static int am_ship_ready(void *c, uint16_t sh) { (void)c; return (uint8_t)TC(char, void *, int)(uintptr_t)0x505b60u)((void *)0x6dd7a0u, sh) != 0; }
static void am_order_unlink(void *c, uint16_t sh) { (void)c; TC(int, void *, int)(uintptr_t)0x50d040u)((void *)0x6dd7a0u, sh); }
static uint16_t am_convoy_wrap(void *c, uint16_t sh)
{ (void)c; uint32_t cv = 0; TC(int, void *, void *, int)(uintptr_t)0x5062f0u)((void *)0x6dd7a0u, &cv, sh); return (uint16_t)cv; }
static void am_convoy_target(void *c, uint16_t cv, uint8_t site) { (void)c; TC(short, void *, int, int)(uintptr_t)0x50e280u)((void *)0x6dd7a0u, cv, site); }
static int am_fleet_ready(void *c, uint8_t *f) { (void)c; return (uint8_t)TC(int, void *)(uintptr_t)0x515d00u)(f) != 0; }
static uint8_t am_battle_find(void *c, uint8_t side, uint8_t owner)
{ (void)c; return (uint8_t)TC(char, void *, int, int)(uintptr_t)0x6130b0u)((void *)0x6e55d0u, side, owner); }
static void am_battle_join(void *c, uint8_t b, uint16_t lead)
{ (void)c; TC(int, void *, int)(uintptr_t)0x60234cu)((void *)(uintptr_t)G32(0x6e55d0u + 4u * b), lead); }
static void am_fleet_deploy(void *c, uint8_t *f) { (void)c; TC(short, void *)(uintptr_t)0x514530u)(f); }
static uint8_t am_battle_new(void *c) { (void)c; return (uint8_t)TC(char, void *)(uintptr_t)0x611d80u)((void *)0x6e55d0u); }
static void am_battle_start(void *c, uint8_t b, uint16_t lead, uint8_t side)
{ (void)c; TC(char, void *, int, int)(uintptr_t)0x5fbfe0u)((void *)(uintptr_t)G32(0x6e55d0u + 4u * b), lead, side); }
#undef TC
static int am_port_run(am_ctx_t *t)
{
    uint8_t *b = t->sched;
    gameworld_t gw = gw_view();
    gw.town_count = G32(0x6de4a0u + 0x10);
    gw.clockword = G32(0x6de4a0u + 0x04);
    sched_ref_t s = { (uint8_t *const *)b, (int32_t *)(b + 4), (const uint16_t *)(b + 8) };
    ships_ref_t sh = { (uint8_t *const *)0x6dd7a0u, (uint8_t *const *)0x6dd7a4u, (uint8_t *const *)0x6dd7a8u,
                       (uint8_t *const *)0x6dd7acu, (const uint16_t *)0x6dd892u, (const uint16_t *)0x6dd894u,
                       (const uint16_t *)0x6dd896u, (const uint8_t *)0x6ddbb0u };
    mission_env_t env = { t, am_offer_valid, am_accept_setup, am_sched_alloc, am_chronicle, am_notice, am_letter,
                          am_office_refresh, am_office_redraw, am_place_barn, am_fleet_top_up, am_convoy_ready,
                          am_ship_ready, am_order_unlink, am_convoy_wrap, am_convoy_target, am_fleet_ready,
                          am_battle_find, am_battle_join, am_fleet_deploy, am_battle_new, am_battle_start };
    return career_alderman_mission(&s, &gw, &sh, G8(0x6de52du), G8(0x6de52eu), G32(0x6dfc14u), &env);
}
static int g_am_port_ret;
static void am_retail(void *c) { am_ctx_t *t = c; t->ret = (uint8_t)am_call_retail(t->sched); }
static void am_port(void *c) { am_ctx_t *t = c; t->bx = g_am_bx; t->by = g_am_by; g_am_port_ret = am_port_run(c); }
int __attribute__((thiscall)) w_alderman_mission(void *sched)
{
    hook_t *h = rh_hook_find("career_alderman_mission");
    h->calls++;
    am_ctx_t c = { sched, 0, g_am_bx, g_am_by };
    if (h->mode == 2) return am_port_run(&c);
    if (rh_in_shadow()) { am_retail(&c); return c.ret; }
    const uint8_t *b = sched;
    const uint8_t *r = (const uint8_t *)(uintptr_t)*(const uint32_t *)b + *(const uint16_t *)(b + 8) * SCHED_REC;
    uint32_t kind = r[12], taker = r[13], st = r[18];
    char why[512];
    int d = rh_shadow_ex(h->name, am_retail, am_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "kind %u taker %u +18 %u — %s", kind, taker, st, why);
    else if (d == 0 && c.ret != g_am_port_ret) rh_hook_diverged(h, "kind %u taker %u: returns retail %d port %d", kind, taker, c.ret, g_am_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u kind %u): %s\n", h->name, g_frame, kind, why); }
    return c.ret;
}

/* ---- FUN_004ebf54 the Accept set-up (src/career.c) ----
 * __thiscall on the scheduler 0x6dd73c, (u16 idx), retn 4. Callers: the mission handler 0x4eafe4 and the Accept op
 * 0x53b440. Writes the record, the towns' +0x76c / +0x6f1 / founded town; the founding 0x531d50, the allocation and
 * the chronicle are retail's own calls. */
typedef struct { void *sched; uint32_t idx; } ac_ctx_t;
#define TC(ret, ...) ((ret (__attribute__((thiscall)) *)(__VA_ARGS__))
static void ac_found_town(void *c, uint8_t arg[16]) { (void)c; TC(int, void *, void *)(uintptr_t)0x531d50u)((void *)0x6de4a0u, arg); }
static uint8_t *ac_sched_alloc(void *c, uint32_t due) { return TC(uint8_t *, void *, int)(uintptr_t)0x4d8cf0u)(((ac_ctx_t *)c)->sched, (int)due); }
static void ac_retail(void *c) { ac_ctx_t *t = c; TC(void, void *, int)(uintptr_t)0x4ebf54u)(t->sched, (int)t->idx); }
#undef TC
static void ac_port(void *c)
{
    ac_ctx_t *t = c;
    uint8_t *b = t->sched;
    gameworld_t gw = gw_view();
    gw.town_count = G32(0x6de4a0u + 0x10);
    sched_ref_t s = { (uint8_t *const *)b, (int32_t *)(b + 4), (const uint16_t *)(b + 8) };
    accept_env_t env = { t, ac_found_town, ac_sched_alloc, am_chronicle };
    career_accept_setup(&s, (uint16_t)t->idx, &gw, (uint8_t *const *)(0x6de4a0u + 0x68), (const uint8_t *)(0x6de4a0u + 0x18),
                        (const uint8_t *)0x6ddbb0u, G8(0x6de52du), G8(0x6de52eu), &env);
}
static void __attribute__((thiscall)) w_accept_setup(void *sched, int idx)
{
    hook_t *h = rh_hook_find("career_accept_setup");
    h->calls++;
    ac_ctx_t c = { sched, (uint16_t)idx };
    if (h->mode == 2) { ac_port(&c); return; }
    if (rh_in_shadow()) { ac_retail(&c); return; }
    const uint8_t *r = (const uint8_t *)(uintptr_t)*(const uint32_t *)sched + c.idx * SCHED_REC;
    uint32_t kind = r[12], taker = r[13], set = r[15];
    char why[512];
    int d = rh_shadow_ex(h->name, ac_retail, ac_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "kind %u taker %u set %u — %s", kind, taker, set, why);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u kind %u): %s\n", h->name, g_frame, kind, why); }
}

/* ---- FUN_00532c50 the open offer's validity (src/career.c) ----
 * __thiscall on GAME_WORLD, (idx), retn 4; callers test al. Pure read — a return-value shadow. */
typedef uint32_t (__attribute__((thiscall)) *offer_fn_t)(void *, uint32_t);
static uint32_t __attribute__((thiscall)) w_offer_valid(void *gwp, uint32_t idx)
{
    hook_t *h = rh_hook_find("career_offer_valid");
    h->calls++;
    gameworld_t gw = gw_view();
    gw.town_count = G32(0x6de4a0u + 0x10);
    ships_ref_t sh = { (uint8_t *const *)0x6dd7a0u, (uint8_t *const *)0x6dd7a4u, (uint8_t *const *)0x6dd7a8u,
                       (uint8_t *const *)0x6dd7acu, (const uint16_t *)0x6dd892u, (const uint16_t *)0x6dd894u,
                       (const uint16_t *)0x6dd896u, (const uint8_t *)0x6ddbb0u };
    int p = career_offer_valid((uint8_t *const *)0x6dd73cu, G16(0x6dd748u), idx, &gw, (const uint8_t *)(0x6de4a0u + 0x18), &sh);
    if (h->mode == 2) return (uint32_t)p;
    uint32_t r = ((offer_fn_t)(uintptr_t)0x532c50u)(gwp, idx);
    if ((uint8_t)r != (uint8_t)p) {
        const uint8_t *rec = (const uint8_t *)(uintptr_t)G32(0x6dd73cu) + idx * SCHED_REC;
        rh_hook_diverged(h, "idx %u kind %u: retail %u port %d", idx, idx < G16(0x6dd748u) ? rec[12] : 0xffu, (uint8_t)r, p);
    }
    return r;
}

/* ---- FUN_004f75f0 the rank review (src/career.c) ----
 * __thiscall on a merchant, (town), retn 4; no return value. Writes the merchant's rank bytes, +0x37, +0x24; the
 * chronicle (0x51a850 + 0x4d6530) and the offers 0x5326e0 are retail's own calls. Shadow: rh_shadow_ex. */
typedef struct { void *m; int town; } rr_ctx_t;
#define RR_PER_FRAME 64u
static void rr_offers(void *c) { (void)c; ((char (__attribute__((thiscall)) *)(void *))(uintptr_t)0x5326e0u)((void *)0x6de4a0u); }
static void rr_retail(void *c) { rr_ctx_t *t = c; ((void (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x4f75f0u)(t->m, t->town); }
static void rr_port(void *c)
{
    rr_ctx_t *t = c;
    gameworld_t gw = gw_view();
    gw.town_count = G32(0x6de4a0u + 0x10);
    rank_env_t env = { t, am_chronicle, rr_offers };
    career_rank_review(t->m, (uint32_t)t->town, &gw, G8(0x6de52du), G8(0x6de52eu), (const uint8_t *)(uintptr_t)G32(0x6dd730u),
                       G16(0x6dd736u), G32(0x6df31cu), &env);
}
static void __attribute__((thiscall)) w_rank_review(void *m, int town)
{
    hook_t *h = rh_hook_find("career_rank_review");
    h->calls++;
    rr_ctx_t c = { m, town };
    if (h->mode == 2) { rr_port(&c); return; }
    if (rh_in_shadow()) { rr_retail(&c); return; }
    /* the new-game set-up reviews every merchant × town ~5k times in one frame: a shadow each would starve the
     * 60 s present watchdog. Shadow the first RR_PER_FRAME calls of a frame, run the rest as retail (counted). */
    static uint32_t rr_frame = 0xffffffffu, rr_n;
    if (rr_frame != g_frame) {
        if (rr_n > RR_PER_FRAME) rh_log("%s: f%u ran %u calls past the per-frame shadow cap as retail\n", h->name, rr_frame, rr_n - RR_PER_FRAME);
        rr_frame = g_frame; rr_n = 0;
    }
    if (++rr_n > RR_PER_FRAME) { rr_retail(&c); return; }
    uint32_t rank = ((const uint8_t *)m)[0x39c + (uint32_t)town];
    char why[512];
    int d = rh_shadow_ex(h->name, rr_retail, rr_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "town %d rank %u — %s", town, rank, why);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u town %d): %s\n", h->name, g_frame, town, why); }
}

/* ---- FUN_004e09d4 the follow-ups of a passed Hanse Day: boycott / blockade / pirate fleet (src/career.c) ----
 * __thiscall on the scheduler 0x6dd73c, no args, plain retn; eax 0 / 1 (the dispatcher 0x4d85c0, cases 0x23 / 0x24 /
 * 0x34). Writes the head record, the town's +0x2c8 / +0x6f0, merchants' standing (0x4f8ca0, ported inline), the convoy
 * and its ships, the port list SHIPS+0xe8; the chronicles, notice, letter, the convoy build 0x50ac40, the ops, the
 * sailing orders 0x5172a0, the splice 0x50ce50 and the report object (0x4f3980 / 0x4f3ad0 / 0x4f3af0 / 0x4f39a0) are
 * retail's own calls. Shadow: rh_shadow_ex + the return. */
#define TC(ret, ...) ((ret (__attribute__((thiscall)) *)(__VA_ARGS__))
typedef struct { void *sched; int ret; } hf_ctx_t;
static void hf_notice(void *c, uint16_t m, int32_t flag, uint8_t town)
{ (void)c; TC(void, void *, int, int, int, int, int, int)(uintptr_t)0x548ca0u)((void *)0x6df2f0u, m, flag, 0, town, 0x2a, town); }
static void hf_letter(void *c, uint8_t town) { (void)c; rh_letter(0x17, town, 0, 0x6dd756u, 0x6dd757u); }
static uint16_t hf_convoy_build(void *c, uint8_t town, uint16_t idx, int nb, int pf)
{ (void)c; return (uint16_t)TC(int, void *, int, int, int, int)(uintptr_t)0x50ac40u)((void *)0x6dd7a0u, town, idx, nb != 0, pf != 0); }
static int hf_ship_fit(void *c, uint16_t sh)
{ (void)c; return (uint8_t)TC(int, void *)(uintptr_t)0x519c40u)((void *)(uintptr_t)(G32(0x6dd7a4u) + sh * 0x180u)) != 0; }
static void hf_op_submit(void *c, const uint32_t op[5])
{ (void)c; uint32_t r[5]; memcpy(r, op, sizeof r); TC(void *, void *, void *)(uintptr_t)0x54aa70u)((void *)0x6df2f0u, r); }
static void hf_ship_sail(void *c, uint16_t sh, uint32_t dest, int16_t x, int16_t y, uint16_t lead)
{ (void)c; TC(void, void *, int, int, int, int)(uintptr_t)0x5172a0u)((void *)(uintptr_t)(G32(0x6dd7a4u) + sh * 0x180u), (int)dest, x, y, lead); }
static void hf_order_splice(void *c, uint16_t sh, uint16_t after)
{ (void)c; TC(int, void *, int, int)(uintptr_t)0x50ce50u)((void *)0x6dd7a0u, sh, after); }
static uint32_t hf_report_new(void *c)
{
    (void)c;
    void *o = ((void *(__attribute__((cdecl)) *)(uint32_t))(uintptr_t)0x64f7b9u)(8);
    if (o) o = TC(void *, void *)(uintptr_t)0x4f3980u)(o);
    TC(char, void *, int, int, int, int)(uintptr_t)0x4f3ad0u)(o, 0xff, 0xff, 0, 0);   /* retail: even when new failed */
    return (uint32_t)(uintptr_t)o;
}
static void hf_report_send(void *c, uint32_t o, uint8_t m, uint8_t a, uint8_t b, uint8_t d)
{ (void)c; TC(void, void *, int, int, int, int)(uintptr_t)0x4f3af0u)((void *)(uintptr_t)o, m, a, b, d); }
static void hf_report_free(void *c, uint32_t o)
{
    (void)c;
    TC(void, void *)(uintptr_t)0x4f39a0u)((void *)(uintptr_t)o);
    ((void (__attribute__((cdecl)) *)(void *))(uintptr_t)0x64f7e2u)((void *)(uintptr_t)o);
}
#undef TC
static int hf_port_run(hf_ctx_t *t)
{
    const uint8_t *b = t->sched;
    uint16_t head = *(const uint16_t *)(b + 8);
    uint8_t *r = (uint8_t *)(uintptr_t)*(const uint32_t *)b + head * SCHED_REC;
    gameworld_t gw = gw_view();
    gw.town_count = G32(0x6de4a0u + 0x10);
    ships_ref_t sh = { (uint8_t *const *)0x6dd7a0u, (uint8_t *const *)0x6dd7a4u, (uint8_t *const *)0x6dd7a8u,
                       (uint8_t *const *)0x6dd7acu, (const uint16_t *)0x6dd892u, (const uint16_t *)0x6dd894u,
                       (const uint16_t *)0x6dd896u, (const uint8_t *)0x6ddbb0u };
    followup_env_t env = { t, am_chronicle, hf_notice, hf_letter, hf_convoy_build, hf_ship_fit, hf_op_submit,
                           hf_ship_sail, hf_order_splice, hf_report_new, hf_report_send, hf_report_free };
    return career_hanse_followup(r, head, &gw, &sh, (uint16_t *)0x6dd888u, (const uint8_t *)0x6de4b8u, G8(0x6de52eu),
                                 G32(0x6dfc14u), G32(0x6dfc18u), G32(0x6df31cu), &env);
}
static int g_hf_port_ret;
static void hf_retail(void *c) { hf_ctx_t *t = c; t->ret = ((int (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4e09d4u)(t->sched); }
static void hf_port(void *c) { g_hf_port_ret = hf_port_run(c); }
static int __attribute__((thiscall)) w_hanse_followup(void *sched)
{
    hook_t *h = rh_hook_find("career_hanse_followup");
    h->calls++;
    hf_ctx_t c = { sched, 0 };
    if (h->mode == 2) return hf_port_run(&c);
    if (rh_in_shadow()) { hf_retail(&c); return c.ret; }
    const uint8_t *b = sched;
    const uint8_t *r = (const uint8_t *)(uintptr_t)*(const uint32_t *)b + *(const uint16_t *)(b + 8) * SCHED_REC;
    uint32_t type = *(const uint16_t *)(r + 6), phase = r[21];
    char why[512];
    int d = rh_shadow_ex(h->name, hf_retail, hf_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "type %u phase %u — %s", type, phase, why);
    else if (d == 0 && c.ret != g_hf_port_ret) rh_hook_diverged(h, "type %u phase %u: returns retail %d port %d", type, phase, c.ret, g_hf_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u type %u phase %u): %s\n", h->name, g_frame, type, phase, why); }
    return c.ret;
}

/* ---- FUN_004ea594 the town event (scheduler type 48, src/career.c) ----
 * __thiscall on the scheduler 0x6dd73c, no args, plain retn; eax 0 / 1 (the dispatcher 0x4d85c0 case 0x30). Writes the
 * head record, a new type-33 record (an AI Alderman calling the Hanse Day) and the Alderman's standing (0x4f91c0,
 * ported inline); the chronicles, the notice 0x548ca0, the fleet position 0x515ae0 and the allocation are retail's own
 * calls. Shadow: rh_shadow_ex + the return. */
#define TC(ret, ...) ((ret (__attribute__((thiscall)) *)(__VA_ARGS__))
typedef struct { void *sched; int ret; } te_ctx_t;
static void te_notice(void *c, uint8_t m, uint16_t town, uint16_t code, uint16_t arg)
{ (void)c; TC(void, void *, int, int, int, int, int, int)(uintptr_t)0x548ca0u)((void *)0x6df2f0u, m, 0, 0, town, code, arg); }
static void te_fleet_where(void *c, uint8_t *fleet, uint8_t *a, uint8_t *b)
{ (void)c; TC(char, void *, void *, void *)(uintptr_t)0x515ae0u)(fleet, a, b); }
static uint8_t *te_sched_alloc(void *c, uint32_t due) { return TC(uint8_t *, void *, int)(uintptr_t)0x4d8cf0u)(((te_ctx_t *)c)->sched, (int)due); }
#undef TC
static int te_port_run(te_ctx_t *t)
{
    uint8_t *b = t->sched;
    gameworld_t gw = gw_view();
    gw.town_count = G32(0x6de4a0u + 0x10);
    sched_ref_t s = { (uint8_t *const *)b, (int32_t *)(b + 4), (const uint16_t *)(b + 8) };
    town_event_env_t env = { t, am_chronicle, te_notice, te_fleet_where, te_sched_alloc };
    return career_town_event(&s, *(const uint16_t *)(b + 0xc), &gw, G8(0x6de52du), G8(0x6de52eu), (uint8_t *const *)0x6dd7acu, &env);
}
static int g_te_port_ret;
static void te_retail(void *c) { te_ctx_t *t = c; t->ret = ((int (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4ea594u)(t->sched); }
static void te_port(void *c) { g_te_port_ret = te_port_run(c); }
static int __attribute__((thiscall)) w_town_event(void *sched)
{
    hook_t *h = rh_hook_find("career_town_event");
    h->calls++;
    te_ctx_t c = { sched, 0 };
    if (h->mode == 2) return te_port_run(&c);
    if (rh_in_shadow()) { te_retail(&c); return c.ret; }
    const uint8_t *b = sched;
    const uint8_t *r = (const uint8_t *)(uintptr_t)*(const uint32_t *)b + *(const uint16_t *)(b + 8) * SCHED_REC;
    uint32_t kind = r[19], advice = r[12], alder = G8(0x6de52du);
    char why[512];
    int d = rh_shadow_ex(h->name, te_retail, te_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "kind %u advice %u alderman %u — %s", kind, advice, alder, why);
    else if (d == 0 && c.ret != g_te_port_ret) rh_hook_diverged(h, "kind %u advice %u: returns retail %d port %d", kind, advice, c.ret, g_te_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u kind %u): %s\n", h->name, g_frame, kind, why); }
    return c.ret;
}

/* ---- FUN_004eab94 the extra tax on rich merchants (scheduler type 49, src/career.c) ----
 * __thiscall on the scheduler 0x6dd73c, no args, plain retn, no return value (the dispatcher's case 0x31 frees the
 * record after). Writes merchants' money / +0x4bc, forced-loan records (type 1) and a type-48 town event; the ledger
 * is the port's econ_tick_town_stat (as the Hanse Day's), the chronicle and the allocation retail's own calls. */
typedef struct { void *sched; } xt_ctx_t;
static uint8_t *xt_sched_alloc(void *c, uint32_t due)
{ return ((uint8_t *(__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x4d8cf0u)(((xt_ctx_t *)c)->sched, (int)due); }
static void xt_port(void *c)
{
    xt_ctx_t *t = c;
    uint8_t *b = t->sched;
    gameworld_t gw = gw_view();
    gw.town_count = G32(0x6de4a0u + 0x10);
    sched_ref_t s = { (uint8_t *const *)b, (int32_t *)(b + 4), (const uint16_t *)(b + 8) };
    extra_tax_env_t env = { t, am_chronicle, hd_ledger, xt_sched_alloc };
    career_extra_tax(&s, &gw, &env);
}
static void xt_retail(void *c) { ((void (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4eab94u)(((xt_ctx_t *)c)->sched); }
static void __attribute__((thiscall)) w_extra_tax(void *sched)
{
    hook_t *h = rh_hook_find("career_extra_tax");
    h->calls++;
    xt_ctx_t c = { sched };
    if (h->mode == 2) { xt_port(&c); return; }
    if (rh_in_shadow()) { xt_retail(&c); return; }
    const uint8_t *b = sched;
    const uint8_t *r = (const uint8_t *)(uintptr_t)*(const uint32_t *)b + *(const uint16_t *)(b + 8) * SCHED_REC;
    uint32_t town = r[12], tax = *(const uint32_t *)(r + 8);
    char why[512];
    int d = rh_shadow_ex(h->name, xt_retail, xt_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "town %u tax %u — %s", town, tax, why);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u town %u): %s\n", h->name, g_frame, town, why); }
}

/* ---- FUN_004e5b84 a trial (scheduler type 5, src/career.c) ----
 * __thiscall on the scheduler 0x6dd73c, (rec = the head record), retn 4; eax 0 / 1 (the dispatcher's case 5). Writes
 * the record, the towns' seats, the accused's standing (0x4f8f10, ported inline), +0x608 and an office's stock; the
 * chronicles, the notices, the op, rand and the office lookup 0x5308a0 are retail's own calls. */
#define TC(ret, ...) ((ret (__attribute__((thiscall)) *)(__VA_ARGS__))
typedef struct { void *sched; uint8_t *rec; int ret; } tr_ctx_t;
static void tr_notice(void *c, uint8_t m, int32_t flag, uint16_t town, uint16_t code, uint16_t arg)
{ (void)c; TC(void, void *, int, int, int, int, int, int)(uintptr_t)0x548ca0u)((void *)0x6df2f0u, m, flag, 0, town, code, arg); }
static int32_t tr_rand(void *c) { (void)c; return ((int (__attribute__((cdecl)) *)(void))(uintptr_t)0x639c03u)(); }
static uint8_t *tr_office(void *c, uint16_t m, uint16_t town)
{ (void)c; return (uint8_t *)(uintptr_t)TC(int, void *, int, int, int)(uintptr_t)0x5308a0u)((void *)0x6de4a0u, m, town, 0); }
#undef TC
static int tr_port_run(tr_ctx_t *t)
{
    const uint8_t *b = t->sched;
    gameworld_t gw = gw_view();
    gw.town_count = G32(0x6de4a0u + 0x10);
    trial_env_t env = { t, am_chronicle, tr_notice, hf_op_submit, tr_rand, tr_office };
    return career_trial(t->rec, *(const uint16_t *)(b + 8), &gw, G32(0x6df2f0u), G32(0x6df31cu), &env);
}
static int g_tr_port_ret;
static void tr_retail(void *c) { tr_ctx_t *t = c; t->ret = ((int (__attribute__((thiscall)) *)(void *, void *))(uintptr_t)0x4e5b84u)(t->sched, t->rec); }
static void tr_port(void *c) { g_tr_port_ret = tr_port_run(c); }
static int __attribute__((thiscall)) w_trial(void *sched, uint8_t *rec)
{
    hook_t *h = rh_hook_find("career_trial");
    h->calls++;
    tr_ctx_t c = { sched, rec, 0 };
    if (h->mode == 2) return tr_port_run(&c);
    if (rh_in_shadow()) { tr_retail(&c); return c.ret; }
    uint32_t crime = rec[16], stage = rec[17];
    char why[512];
    int d = rh_shadow_ex(h->name, tr_retail, tr_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "crime %u stage %u — %s", crime, stage, why);
    else if (d == 0 && c.ret != g_tr_port_ret) rh_hook_diverged(h, "crime %u stage %u: returns retail %d port %d", crime, stage, c.ret, g_tr_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u crime %u): %s\n", h->name, g_frame, crime, why); }
    return c.ret;
}

/* ---- FUN_004db4e0 a loan / debt (scheduler type 1, src/career.c; + FUN_004f6570 the collection, inline) ----
 * __thiscall on the scheduler 0x6dd73c, (rec = the head record), retn 4; eax 0 / 1 (the dispatcher's case 1). Writes the
 * record, merchants' money, office / town / ship stocks; the chronicles, the notice, the office lookup 0x5308a0, the sell
 * price 0x52e1d0 and the ship's redraw (0x517770 + 0x5182b0) are retail's own calls. */
#define TC(ret, ...) ((ret (__attribute__((thiscall)) *)(__VA_ARGS__))
typedef struct { void *sched; uint8_t *rec; int ret; } db_ctx_t;
static int32_t db_price_sell(void *c, uint32_t good, uint32_t town, int32_t amount)
{ (void)c; return TC(int, void *, int, int, int)(uintptr_t)0x52e1d0u)((void *)0x6de3d8u, (int)good, (int)town, amount); }
static void db_ship_seized(void *c, uint8_t *ship)
{ (void)c; TC(void, void *, int)(uintptr_t)0x517770u)(ship, 4); TC(int, void *)(uintptr_t)0x5182b0u)(ship); }
#undef TC
static int db_port_run(db_ctx_t *t)
{
    const uint8_t *b = t->sched;
    gameworld_t gw = gw_view();
    gw.town_count = G32(0x6de4a0u + 0x10);
    debt_env_t env = { t, am_chronicle, tr_notice, tr_office, db_price_sell, db_ship_seized };
    return career_debt(t->rec, *(const uint16_t *)(b + 8), &gw, (uint8_t *)(uintptr_t)G32(0x6dd7a4u), G16(0x6dd894u), &env);
}
static int g_db_port_ret;
static void db_retail(void *c) { db_ctx_t *t = c; t->ret = ((int (__attribute__((thiscall)) *)(void *, void *))(uintptr_t)0x4db4e0u)(t->sched, t->rec); }
static void db_port(void *c) { g_db_port_ret = db_port_run(c); }
static int __attribute__((thiscall)) w_debt(void *sched, uint8_t *rec)
{
    hook_t *h = rh_hook_find("career_debt");
    h->calls++;
    db_ctx_t c = { sched, rec, 0 };
    if (h->mode == 2) return db_port_run(&c);
    if (rh_in_shadow()) { db_retail(&c); return c.ret; }
    uint32_t lender = rec[16], borrower = rec[17], remind = rec[18], amount = *(const uint32_t *)(rec + 8);
    char why[512];
    int d = rh_shadow_ex(h->name, db_retail, db_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "lender %u borrower %u +18 %u amount %u — %s", lender, borrower, remind, amount, why);
    else if (d == 0 && c.ret != g_db_port_ret) rh_hook_diverged(h, "lender %u borrower %u: returns retail %d port %d", lender, borrower, c.ret, g_db_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u lender %u borrower %u): %s\n", h->name, g_frame, lender, borrower, why); }
    return c.ret;
}

/* ---- FUN_004db330 immigrants (scheduler type 0, src/career.c) ----
 * __stdcall (rec = the head record), retn 4; eax 0 / 1 (the dispatcher's case 0). Writes the record and the town; rand
 * and the op are retail's own calls. */
typedef struct { uint8_t *rec; int ret; } im_ctx_t;
static int im_port_run(im_ctx_t *t)
{
    gameworld_t gw = gw_view();
    gw.town_count = G32(0x6de4a0u + 0x10);
    immigrants_env_t env = { t, tr_rand, hf_op_submit };
    return career_immigrants(t->rec, &gw, (const uint8_t *)0x6de4b8u, (const uint8_t *)0x6ddbb0u, G32(0x6df2f0u), G32(0x6df31cu), &env);
}
static int g_im_port_ret;
static void im_retail(void *c) { im_ctx_t *t = c; t->ret = ((int (__attribute__((stdcall)) *)(void *))(uintptr_t)0x4db330u)(t->rec); }
static void im_port(void *c) { g_im_port_ret = im_port_run(c); }
static int __attribute__((stdcall)) w_immigrants(uint8_t *rec)
{
    hook_t *h = rh_hook_find("career_immigrants");
    h->calls++;
    im_ctx_t c = { rec, 0 };
    if (h->mode == 2) return im_port_run(&c);
    if (rh_in_shadow()) { im_retail(&c); return c.ret; }
    uint32_t town = rec[16], n = *(const uint32_t *)(rec + 12);
    char why[512];
    int d = rh_shadow_ex(h->name, im_retail, im_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "town %u people %u — %s", town, n, why);
    else if (d == 0 && c.ret != g_im_port_ret) rh_hook_diverged(h, "town %u: returns retail %d port %d", town, c.ret, g_im_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u town %u): %s\n", h->name, g_frame, town, why); }
    return c.ret;
}

/* ---- the small scheduler cases (src/career.c): FUN_004dbb00 (type 2, the election date), FUN_004dfc94 (4, an AI
 * merchant's turn), FUN_004e37f4 (11, an AI offer), FUN_004e7bb4 (20, a reminder). Retail's own calls: the election
 * 0x528e60, the AI's 0x4f42b0 / 0x4f4940, 0x52a360, the notice, rand. Shadow: rh_shadow_ex + the return. ---- */
#define TC(ret, ...) ((ret (__attribute__((thiscall)) *)(__VA_ARGS__))
typedef struct { void *sched; uint8_t *rec; uint32_t idx; int ret; } sq_ctx_t;
static void sq_election(void *c, uint8_t *town) { (void)c; TC(void, void *)(uintptr_t)0x528e60u)(town); }
static void sq_prepare(void *c, uint8_t *m) { (void)c; TC(void, void *)(uintptr_t)0x4f42b0u)(m); }
static int32_t sq_think(void *c, uint8_t *m, uint16_t day, uint16_t idx) { (void)c; return TC(int, void *, int, int)(uintptr_t)0x4f4940u)(m, day, idx); }
static int sq_try_town(void *c, uint8_t *t, uint8_t m, uint8_t arg) { (void)c; return (uint8_t)TC(int, void *, int, int, int)(uintptr_t)0x52a360u)(t, m, arg, 0) != 0; }
#undef TC
static int g_sq_port_ret;
/* 2 */
static void elect_port(void *c)
{
    sq_ctx_t *t = c; uint8_t *b = t->sched;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    sched_ref_t s = { (uint8_t *const *)b, (int32_t *)(b + 4), (const uint16_t *)(b + 8) };
    election_env_t env = { t, sq_election };
    career_election_sched(&s, G16(0x6de4a4u), G16(0x6de4a2u), &gw, &env);
    const uint8_t *r = (const uint8_t *)(uintptr_t)*(const uint32_t *)b + *(const uint16_t *)(b + 8) * SCHED_REC;
    g_sq_port_ret = (int)*(const uint32_t *)r;
}
static void elect_retail(void *c) { sq_ctx_t *t = c; t->ret = ((int (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4dbb00u)(t->sched); }
/* 4 */
static void aiturn_port(void *c)
{
    sq_ctx_t *t = c; uint8_t *b = t->sched;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    ai_turn_env_t env = { t, sq_prepare, sq_think };
    g_sq_port_ret = career_ai_turn((uint8_t *const *)b, (uint16_t)t->idx, G16(0x6de4a4u), &gw, &env);
}
static void aiturn_retail(void *c) { sq_ctx_t *t = c; t->ret = ((int (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x4dfc94u)(t->sched, (int)t->idx); }
/* 11 */
static void aioffer_port(void *c)
{
    sq_ctx_t *t = c;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    ai_offer_env_t env = { t, sq_try_town };
    g_sq_port_ret = career_ai_offer(t->rec, &gw, &env);
}
static void aioffer_retail(void *c) { sq_ctx_t *t = c; t->ret = ((int (__attribute__((stdcall)) *)(void *))(uintptr_t)0x4e37f4u)(t->rec); }
/* 20 */
static void remind_port(void *c)
{
    sq_ctx_t *t = c;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    reminder_env_t env = { t, tr_notice, tr_rand };
    g_sq_port_ret = career_reminder(t->rec, &gw, &env);
}
static void remind_retail(void *c) { sq_ctx_t *t = c; t->ret = ((int (__attribute__((stdcall)) *)(void *))(uintptr_t)0x4e7bb4u)(t->rec); }
static int sq_run(const char *name, void (*retail)(void *), void (*port)(void *), sq_ctx_t *c, uint32_t key)
{
    hook_t *h = rh_hook_find(name);
    h->calls++;
    if (h->mode == 2) { port(c); return g_sq_port_ret; }
    if (rh_in_shadow()) { retail(c); return c->ret; }
    char why[512];
    int d = rh_shadow_ex(h->name, retail, port, c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "key %u — %s", key, why);
    else if (d == 0 && c->ret != g_sq_port_ret) rh_hook_diverged(h, "key %u: returns retail %d port %d", key, c->ret, g_sq_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u key %u): %s\n", h->name, g_frame, key, why); }
    return c->ret;
}
static int __attribute__((thiscall)) w_election_sched(void *sched)
{
    const uint8_t *b = sched;
    const uint8_t *r = (const uint8_t *)(uintptr_t)*(const uint32_t *)b + *(const uint16_t *)(b + 8) * SCHED_REC;
    sq_ctx_t c = { sched, 0, 0, 0 };
    return sq_run("career_election_sched", elect_retail, elect_port, &c, r[14]);
}
static int __attribute__((thiscall)) w_ai_turn(void *sched, int idx)
{
    sq_ctx_t c = { sched, 0, (uint16_t)idx, 0 };
    const uint8_t *r = (const uint8_t *)(uintptr_t)*(const uint32_t *)sched + c.idx * SCHED_REC;
    /* the AI's think runs twice per shadow (~5-15x slower runs): shadow the first 8 turns of a frame, the rest as
     * retail (counted) */
    static uint32_t at_frame = 0xffffffffu, at_n;
    hook_t *h = rh_hook_find("career_ai_turn");
    if (h->mode != 2 && !rh_in_shadow()) {
        if (at_frame != g_frame) { at_frame = g_frame; at_n = 0; }
        if (++at_n > 8) { h->calls++; aiturn_retail(&c); return c.ret; }
    }
    return sq_run("career_ai_turn", aiturn_retail, aiturn_port, &c, *(const uint16_t *)(r + 8));
}
static int __attribute__((stdcall)) w_ai_offer(uint8_t *rec) { sq_ctx_t c = { 0, rec, 0, 0 }; return sq_run("career_ai_offer", aioffer_retail, aioffer_port, &c, *(const uint16_t *)(rec + 8)); }
static int __attribute__((stdcall)) w_reminder(uint8_t *rec) { sq_ctx_t c = { 0, rec, 0, 0 }; return sq_run("career_reminder", remind_retail, remind_port, &c, *(const uint16_t *)(rec + 12)); }

/* ---- FUN_004dda40 the 10-day world tick (scheduler type 3, src/career.c) ----
 * __thiscall on the scheduler, plain retn (eax a leftover the dispatcher ignores). The port is the sequence; every step
 * is retail's own function (by VA). Shadow: rh_shadow_ex. */
#define TC(ret, ...) ((ret (__attribute__((thiscall)) *)(__VA_ARGS__))
typedef struct { void *sched; } w10_ctx_t;
static void w10_call(void *c, uint32_t va, uint32_t arg)
{
    void *sched = ((w10_ctx_t *)c)->sched;
    switch (va) {
    case 0x4d6780u: TC(int, void *, int)(uintptr_t)va)((void *)0x6dd730u, (int)arg); break;
    case 0x504970u: TC(int, void *)(uintptr_t)va)((void *)0x6dd7a0u); break;
    case 0x5316e0u: TC(int, void *)(uintptr_t)va)((void *)0x6de4a0u); break;
    default: TC(int, void *)(uintptr_t)va)(sched); break;
    }
}
static int w10_child(void *c, uint8_t *m, uint8_t i) { (void)c; return (uint8_t)TC(int, void *, int)(uintptr_t)0x4f69b0u)(m, i) != 0; }
#undef TC
static void w10_port(void *c)
{
    w10_ctx_t *t = c; uint8_t *b = t->sched;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    world10_env_t env = { t, w10_call, w10_child, tr_rand, hf_op_submit };
    career_world_tick10((uint8_t *const *)b, *(const uint16_t *)(b + 8), G16(0x6de4a4u), G8(0x6de52au), &gw, G32(0x6df2f0u),
                        G32(0x6df31cu), &env);
}
static void w10_retail(void *c) { ((int (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4dda40u)(((w10_ctx_t *)c)->sched); }
static int __attribute__((thiscall)) w_world10(void *sched)
{
    hook_t *h = rh_hook_find("career_world_tick10");
    h->calls++;
    w10_ctx_t c = { sched };
    if (h->mode == 2) { w10_port(&c); return 0; }
    if (rh_in_shadow()) { w10_retail(&c); return 0; }
    char why[512];
    int d = rh_shadow_ex(h->name, w10_retail, w10_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u — %s", g_frame, why);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return 0;
}

/* ---- FUN_004e23a4 a feast (scheduler type 7, src/career.c) ----
 * __stdcall (rec), retn 4, no return value (the dispatcher frees the record). Retail's own calls: the office lookup,
 * the reputation 0x4f9580 / 0x4f8eb0, the goods eaten 0x5004c0, the chronicle, the notice, the letter. */
#define TC(ret, ...) ((ret (__attribute__((thiscall)) *)(__VA_ARGS__))
typedef struct { uint8_t *rec; } fe_ctx_t;
static int16_t fe_rep(void *c, uint8_t *m, uint32_t town) { (void)c; return (int16_t)TC(int, void *, int)(uintptr_t)0x4f9580u)(m, (int)town); }
static void fe_eat(void *c, uint8_t *o, uint16_t a) { (void)c; TC(void, void *, int)(uintptr_t)0x5004c0u)(o, a); }
static void fe_rep_gain(void *c, uint8_t *m, uint32_t town, uint32_t n) { (void)c; TC(void, void *, int, int)(uintptr_t)0x4f8eb0u)(m, (int)town, (int)n); }
static void fe_letter(void *c, uint16_t town, uint16_t m) { (void)c; rh_letter(9, town, m, 0x6dd758u, 0x6dd759u); }
#undef TC
static void fe_port(void *c)
{
    fe_ctx_t *t = c;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    feast_env_t env = { t, tr_office, fe_rep, fe_eat, fe_rep_gain, am_chronicle, tr_notice, fe_letter };
    career_feast(t->rec, &gw, G32(0x6dfc14u), G32(0x6dfc18u), &env);
}
static void fe_retail(void *c) { ((void (__attribute__((stdcall)) *)(void *))(uintptr_t)0x4e23a4u)(((fe_ctx_t *)c)->rec); }
static void __attribute__((stdcall)) w_feast(uint8_t *rec)
{
    hook_t *h = rh_hook_find("career_feast");
    h->calls++;
    fe_ctx_t c = { rec };
    if (h->mode == 2) { fe_port(&c); return; }
    if (rh_in_shadow()) { fe_retail(&c); return; }
    char why[512];
    int d = rh_shadow_ex(h->name, fe_retail, fe_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "merchant %u town %u — %s", *(const uint32_t *)(rec + 8), *(const uint32_t *)(rec + 12), why);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
}

/* ---- FUN_004e7a14 a pending agreement (scheduler type 19, src/career.c) ----
 * __stdcall (rec), retn 4; eax 0 / 1. Retail's own calls: the chronicle removal 0x4d6a50, the agreement list
 * 0x534090 / 0x5340d0 (cdecl). */
typedef struct { uint8_t *rec; int ret; } ag_ctx_t;
static void ag_entry_remove(void *c, uint32_t m, uint32_t e) { (void)c; ((int (__attribute__((thiscall)) *)(void *, int, int))(uintptr_t)0x4d6a50u)((void *)0x6dd730u, (int)m, (int)e); }
static int ag_deal_find(void *c, uint32_t k, uint32_t a, uint32_t b) { (void)c; return (uint8_t)((int (__attribute__((cdecl)) *)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)0x534090u)(G32(0x6de584u), k, a, b) != 0; }
static void ag_deal_remove(void *c, uint32_t k, uint32_t a, uint32_t b) { (void)c; ((int (__attribute__((cdecl)) *)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)0x5340d0u)(0x6de584u, k, a, b); }
static int g_ag_port_ret;
static int ag_port_run(ag_ctx_t *t)
{
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    agreement_env_t env = { t, ag_entry_remove, ag_deal_find, ag_deal_remove };
    return career_agreement(t->rec, &gw, (const uint8_t *)(uintptr_t)G32(0x6dd730u), G16(0x6dd736u), G32(0x6de584u), &env);
}
static void ag_port(void *c) { g_ag_port_ret = ag_port_run(c); }
static void ag_retail(void *c) { ag_ctx_t *t = c; t->ret = ((int (__attribute__((stdcall)) *)(void *))(uintptr_t)0x4e7a14u)(t->rec); }
static int __attribute__((stdcall)) w_agreement(uint8_t *rec)
{
    hook_t *h = rh_hook_find("career_agreement");
    h->calls++;
    ag_ctx_t c = { rec, 0 };
    if (h->mode == 2) return ag_port_run(&c);
    if (rh_in_shadow()) { ag_retail(&c); return c.ret; }
    char why[512];
    int d = rh_shadow_ex(h->name, ag_retail, ag_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "a %u b %u — %s", *(const uint32_t *)(rec + 16), *(const uint32_t *)(rec + 20), why);
    else if (d == 0 && c.ret != g_ag_port_ret) rh_hook_diverged(h, "returns retail %d port %d", c.ret, g_ag_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return c.ret;
}

/* ---- FUN_004e2bc4 an AI bidder (scheduler type 45, src/career.c) ----
 * __thiscall on the scheduler, no args, plain retn; eax 0 / 1. Pure record logic. */
typedef struct { void *sched; int ret; } ab_ctx_t;
static int g_ab_port_ret;
static void ab_port(void *c)
{
    ab_ctx_t *t = c; const uint8_t *b = t->sched;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    g_ab_port_ret = career_ai_bid((uint8_t *)(uintptr_t)*(const uint32_t *)b, *(const uint16_t *)(b + 8), *(const uint16_t *)(b + 0xc), &gw);
}
static void ab_retail(void *c) { ab_ctx_t *t = c; t->ret = ((int (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4e2bc4u)(t->sched); }
static int __attribute__((thiscall)) w_ai_bid(void *sched)
{
    hook_t *h = rh_hook_find("career_ai_bid");
    h->calls++;
    ab_ctx_t c = { sched, 0 };
    if (h->mode == 2) { ab_port(&c); return g_ab_port_ret; }
    if (rh_in_shadow()) { ab_retail(&c); return c.ret; }
    char why[512];
    int d = rh_shadow_ex(h->name, ab_retail, ab_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u — %s", g_frame, why);
    else if (d == 0 && c.ret != g_ab_port_ret) rh_hook_diverged(h, "returns retail %d port %d", c.ret, g_ab_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return c.ret;
}

/* ---- FUN_004e4984 the daily weather / season step (type 13) and FUN_004e2144 the yards' monthly experience (type 6),
 * src/career.c. 13: __thiscall (sched, rec), retn 4, every step retail's own (thiscall the scheduler). 6: no args, plain
 * retn, the chronicle retail's own. ---- */
typedef struct { void *sched; uint8_t *rec; } d13_ctx_t;
static void d13_call(void *c, uint32_t va) { ((int (__attribute__((thiscall)) *)(void *))(uintptr_t)va)(((d13_ctx_t *)c)->sched); }
static void d13_port(void *c) { d13_ctx_t *t = c; daily13_env_t env = { t, d13_call }; career_daily13(t->rec, G16(0x6de4a4u), G32(0x6df31cu), &env); }
static void d13_retail(void *c) { d13_ctx_t *t = c; ((int (__attribute__((thiscall)) *)(void *, void *))(uintptr_t)0x4e4984u)(t->sched, t->rec); }
static void *__attribute__((thiscall)) w_daily13(void *sched, uint8_t *rec)
{
    hook_t *h = rh_hook_find("career_daily13");
    h->calls++;
    d13_ctx_t c = { sched, rec };
    if (h->mode == 2) { d13_port(&c); return rec; }
    if (rh_in_shadow()) { d13_retail(&c); return rec; }
    char why[512];
    int d = rh_shadow_ex(h->name, d13_retail, d13_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "day %u — %s", G16(0x6de4a4u), why);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return rec;
}
static void yd_port(void *c)
{
    (void)c;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    yards_env_t env = { 0, am_chronicle };
    career_yards_monthly(&gw, (const uint8_t *)(uintptr_t)G32(0x6dd7a4u), G16(0x6dd894u), &env);
}
static void yd_retail(void *c) { (void)c; ((int (*)(void))(uintptr_t)0x4e2144u)(); }
static int w_yards(void)
{
    hook_t *h = rh_hook_find("career_yards_monthly");
    h->calls++;
    if (h->mode == 2) { yd_port(0); return 0; }
    if (rh_in_shadow()) { yd_retail(0); return 0; }
    char why[512];
    int d = rh_shadow_ex(h->name, yd_retail, yd_port, 0, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u — %s", g_frame, why);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return 0;
}

/* ---- FUN_004e2634 the pirate spawner (scheduler type 8, src/career.c; FUN_00509930 inline) ----
 * __stdcall (rec), retn 4 (eax the due, ignored). Retail's own calls: 0x5269a0, 0x5261d0, 0x526a50 (thiscall town). */
#define TC(ret, ...) ((ret (__attribute__((thiscall)) *)(__VA_ARGS__))
typedef struct { uint8_t *rec; } ps_ctx_t;
static uint16_t ps_capa(void *c, uint8_t *t, int16_t n) { (void)c; return (uint16_t)TC(int, void *, int)(uintptr_t)0x5269a0u)(t, n); }
static uint16_t ps_capb(void *c, uint8_t *t) { (void)c; return (uint16_t)TC(int, void *)(uintptr_t)0x5261d0u)(t); }
static void ps_spawn(void *c, uint8_t *t, int k) { (void)c; TC(int, void *, int)(uintptr_t)0x526a50u)(t, k); }
#undef TC
static void ps_port(void *c)
{
    ps_ctx_t *t = c;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    ships_ref_t sh = { (uint8_t *const *)0x6dd7a0u, (uint8_t *const *)0x6dd7a4u, (uint8_t *const *)0x6dd7a8u,
                       (uint8_t *const *)0x6dd7acu, (const uint16_t *)0x6dd892u, (const uint16_t *)0x6dd894u,
                       (const uint16_t *)0x6dd896u, (const uint8_t *)0x6ddbb0u };
    pirates_env_t env = { t, ps_capa, ps_capb, ps_spawn };
    career_pirate_spawn(t->rec, &gw, &sh, &env);
}
static void ps_retail(void *c) { ((int (__attribute__((stdcall)) *)(void *))(uintptr_t)0x4e2634u)(((ps_ctx_t *)c)->rec); }
static uint32_t __attribute__((stdcall)) w_pirate_spawn(uint8_t *rec)
{
    hook_t *h = rh_hook_find("career_pirate_spawn");
    h->calls++;
    ps_ctx_t c = { rec };
    if (h->mode == 2) { ps_port(&c); return *(uint32_t *)rec; }
    if (rh_in_shadow()) { ps_retail(&c); return *(uint32_t *)rec; }
    char why[512];
    int d = rh_shadow_ex(h->name, ps_retail, ps_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u — %s", g_frame, why);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return *(uint32_t *)rec;
}

/* ---- FUN_004dea20 the pacing record's rescale (scheduler type 44, src/career.c) ----
 * __thiscall on the scheduler, plain retn (eax junk). Pure: reads merchants / offices / items / towns, writes the head
 * record's +8 / +12. */
typedef struct { void *sched; } ts_ctx_t;
static void ts_port(void *c)
{
    const uint8_t *b = ((ts_ctx_t *)c)->sched;
    uint8_t *r = (uint8_t *)(uintptr_t)*(const uint32_t *)b + *(const uint16_t *)(b + 8) * SCHED_REC;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    career_time_scale(r, &gw, (const uint8_t *)(uintptr_t)G32(0x6de4a0u + 0x70), G16(0x6de4a6u), G8(0x6de52cu));
}
static void ts_retail(void *c) { ((int (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4dea20u)(((ts_ctx_t *)c)->sched); }
static int __attribute__((thiscall)) w_time_scale(void *sched)
{
    hook_t *h = rh_hook_find("career_time_scale");
    h->calls++;
    ts_ctx_t c = { sched };
    if (h->mode == 2) { ts_port(&c); return 0; }
    if (rh_in_shadow()) { ts_retail(&c); return 0; }
    char why[512];
    int d = rh_shadow_ex(h->name, ts_retail, ts_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u — %s", g_frame, why);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return 0;
}

/* ---- FUN_004de790 an AI merchant short of ships orders one (scheduler type 43, src/career.c) ----
 * __thiscall on the scheduler. Writes the head record's due; the yard pick 0x52b2c0 and the op submit stay retail. */
typedef struct { void *sched; } af_ctx_t;
#define TC(ret, ...) ((ret (__attribute__((thiscall)) *)(__VA_ARGS__))
static int af_pick(void *c, uint8_t *town, uint8_t kind, uint32_t m)
{ (void)c; uint8_t buf[96]; return (uint8_t)TC(int, void *, void *, int, int)(uintptr_t)0x52b2c0u)(town, buf, kind, (int)m) != 0; }
static void af_port(void *c)
{
    const uint8_t *b = ((af_ctx_t *)c)->sched;
    uint8_t *r = (uint8_t *)(uintptr_t)*(const uint32_t *)b + *(const uint16_t *)(b + 8) * SCHED_REC;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    ai_fleet_env_t env = { c, af_pick, hf_op_submit };
    career_ai_fleet(r, &gw, (const uint8_t *)(uintptr_t)G32(0x6dd7a4u), G16(0x6dd894u), G32(0x6df31cu), &env);
}
#undef TC
static void af_retail(void *c) { ((int (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4de790u)(((af_ctx_t *)c)->sched); }
static int __attribute__((thiscall)) w_ai_fleet(void *sched)
{
    hook_t *h = rh_hook_find("career_ai_fleet");
    h->calls++;
    af_ctx_t c = { sched };
    if (h->mode == 2) { af_port(&c); return 0; }
    if (rh_in_shadow()) { af_retail(&c); return 0; }
    char why[512];
    int d = rh_shadow_ex(h->name, af_retail, af_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u — %s", g_frame, why);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return 0;
}

/* ---- FUN_004de4f0 an AI merchant founds an office (scheduler type 42, src/career.c) ----
 * __thiscall on the scheduler. The office creation 0x5308a0(GAME_WORLD, m, town, 1) stays retail (IDA's edi arg is
 * not read: the prologue overwrites it). */
typedef struct { void *sched; } ao_ctx_t;
static void ao_found(void *c, uint16_t m, uint16_t town)
{ (void)c; ((int (__attribute__((thiscall)) *)(void *, int, int, int))(uintptr_t)0x5308a0u)((void *)0x6de4a0u, m, town, 1); }
static void ao_port(void *c)
{
    const uint8_t *b = ((ao_ctx_t *)c)->sched;
    uint8_t *r = (uint8_t *)(uintptr_t)*(const uint32_t *)b + *(const uint16_t *)(b + 8) * SCHED_REC;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    ai_office_env_t env = { c, ao_found };
    career_ai_office(r, &gw, (const uint8_t *)(uintptr_t)G32(0x6de4a0u + 0x70), G16(0x6de4a6u), &env);
}
static void ao_retail(void *c) { ((int (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4de4f0u)(((ao_ctx_t *)c)->sched); }
static int __attribute__((thiscall)) w_ai_office(void *sched)
{
    hook_t *h = rh_hook_find("career_ai_office");
    h->calls++;
    ao_ctx_t c = { sched };
    if (h->mode == 2) { ao_port(&c); return 0; }
    if (rh_in_shadow()) { ao_retail(&c); return 0; }
    char why[512];
    int d = rh_shadow_ex(h->name, ao_retail, ao_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u — %s", g_frame, why);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return 0;
}

/* ---- FUN_004e8e24 the loan desks' offers (scheduler type 25, src/career.c) ----
 * stdcall(rec), retn 4. CRT rand and the op submit stay retail. */
typedef struct { uint8_t *rec; } lo_ctx_t;
static int32_t lo_rand(void *c) { (void)c; return ((int (__attribute__((cdecl)) *)(void))(uintptr_t)0x639c03u)(); }
static void lo_submit(void *c, const uint32_t op[5])
{ (void)c; uint32_t r[5]; memcpy(r, op, sizeof r); ((void (__attribute__((thiscall)) *)(void *, void *))(uintptr_t)0x54aa70u)((void *)0x6df2f0u, r); }
static void lo_port(void *c)
{
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    loan_offers_env_t env = { c, lo_rand, lo_submit };
    career_loan_offers(((lo_ctx_t *)c)->rec, &gw, G16(0x6df346u), G32(0x6df31cu), G8(0x6de52au), G16(0x6ddb70u),
                       G16(0x6ddb76u), &env);
}
static void lo_retail(void *c) { ((int (__attribute__((stdcall)) *)(void *))(uintptr_t)0x4e8e24u)(((lo_ctx_t *)c)->rec); }
static uint32_t __attribute__((stdcall)) w_loan_offers(uint8_t *rec)
{
    hook_t *h = rh_hook_find("career_loan_offers");
    h->calls++;
    lo_ctx_t c = { rec };
    if (h->mode == 2) { lo_port(&c); return 0; }
    if (rh_in_shadow()) { lo_retail(&c); return 0; }
    char why[512];
    int d = rh_shadow_ex(h->name, lo_retail, lo_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u — %s", g_frame, why);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return 0;
}

/* ---- FUN_004e63e4 a ship's delivery job (scheduler type 16, src/career.c) ----
 * __thiscall(sched, rec) → 1 keep / 0 free. The chronicle stays retail (am_chronicle). */
typedef struct { void *sched; uint8_t *rec; int ret; } dv_ctx_t;
static int g_dv_port_ret;
static int dv_port_run(dv_ctx_t *t)
{
    const uint8_t *b = t->sched;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    ships_ref_t sh = { (uint8_t *const *)0x6dd7a0u, (uint8_t *const *)0x6dd7a4u, (uint8_t *const *)0x6dd7a8u,
                       (uint8_t *const *)0x6dd7acu, (const uint16_t *)0x6dd892u, (const uint16_t *)0x6dd894u,
                       (const uint16_t *)0x6dd896u, (const uint8_t *)0x6ddbb0u };
    delivery_env_t env = { t, am_chronicle };
    return career_delivery((const uint8_t *)(uintptr_t)*(const uint32_t *)b, *(const uint16_t *)(b + 8),
                           *(const uint16_t *)(b + 0xc), t->rec, &gw, &sh, &env);
}
static void dv_retail(void *c) { dv_ctx_t *t = c; t->ret = ((int (__attribute__((thiscall)) *)(void *, void *))(uintptr_t)0x4e63e4u)(t->sched, t->rec); }
static void dv_port(void *c) { g_dv_port_ret = dv_port_run(c); }
static int __attribute__((thiscall)) w_delivery(void *sched, uint8_t *rec)
{
    hook_t *h = rh_hook_find("career_delivery");
    h->calls++;
    dv_ctx_t c = { sched, rec, 0 };
    if (h->mode == 2) return dv_port_run(&c);
    if (rh_in_shadow()) { dv_retail(&c); return c.ret; }
    char why[512];
    int d = rh_shadow_ex(h->name, dv_retail, dv_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u — %s", g_frame, why);
    else if (d == 0 && c.ret != g_dv_port_ret) rh_hook_diverged(h, "f%u: returns retail %d port %d", g_frame, c.ret, g_dv_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return c.ret;
}

/* ---- FUN_004db7c0 the towns' shortages (scheduler type 34, src/career.c) ----
 * __thiscall on the scheduler. Pure: writes GAME_WORLD+0x90..+0xe3, the towns' +0x2c4 and the head record. */
typedef struct { void *sched; } sg_ctx_t;
static void sg_port(void *c)
{
    const uint8_t *b = ((sg_ctx_t *)c)->sched;
    uint8_t *r = (uint8_t *)(uintptr_t)*(const uint32_t *)b + *(const uint16_t *)(b + 8) * SCHED_REC;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    career_shortages(r, &gw, G32(0x6de4a4u), (uint8_t *)0x6de530u);
}
static void sg_retail(void *c) { ((int (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4db7c0u)(((sg_ctx_t *)c)->sched); }
static int __attribute__((thiscall)) w_shortages(void *sched)
{
    hook_t *h = rh_hook_find("career_shortages");
    h->calls++;
    sg_ctx_t c = { sched };
    if (h->mode == 2) { sg_port(&c); return 0; }
    if (rh_in_shadow()) { sg_retail(&c); return 0; }
    char why[512];
    int d = rh_shadow_ex(h->name, sg_retail, sg_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u — %s", g_frame, why);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return 0;
}

/* ---- FUN_004e8234 the marriage broker (scheduler type 22, src/career.c) ----
 * stdcall(rec), retn 4. The chronicle stays retail; the Hanse score is the port's (career_hanse_score, verified). */
typedef struct { uint8_t *rec; } mb_ctx_t;
static void mb_port(void *c)
{
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10); gw.clockword = G32(0x6de4a4u);
    broker_env_t env = { c, am_chronicle };
    career_marriage_broker(((mb_ctx_t *)c)->rec, &gw, (const uint8_t *)(uintptr_t)G32(0x6dd730u), G16(0x6dd736u),
                           G16(0x6ddb70u), G16(0x6ddb74u), G16(0x6de4a2u), &env);
}
static void mb_retail(void *c) { ((int (__attribute__((stdcall)) *)(void *))(uintptr_t)0x4e8234u)(((mb_ctx_t *)c)->rec); }
static uint32_t __attribute__((stdcall)) w_marriage_broker(uint8_t *rec)
{
    hook_t *h = rh_hook_find("career_marriage_broker");
    h->calls++;
    mb_ctx_t c = { rec };
    if (h->mode == 2) { mb_port(&c); return 0; }
    if (rh_in_shadow()) { mb_retail(&c); return 0; }
    char why[512];
    int d = rh_shadow_ex(h->name, mb_retail, mb_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u — %s", g_frame, why);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return 0;
}

/* ---- FUN_004dfd44 a town's siege (scheduler type 30, src/career.c) ----
 * stdcall(rec), retn 4 → bool (al). The chronicle and 0x5063c0 stay retail. */
typedef struct { uint8_t *rec; int ret; } sz_ctx_t;
static int g_sz_port_ret;
static void sz_join(void *c, uint16_t ship, int flag)
{ (void)c; ((int (__attribute__((thiscall)) *)(void *, int, int))(uintptr_t)0x5063c0u)((void *)0x6dd7a0u, ship, flag); }
static int sz_port_run(sz_ctx_t *t)
{
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    ships_ref_t sh = { (uint8_t *const *)0x6dd7a0u, (uint8_t *const *)0x6dd7a4u, (uint8_t *const *)0x6dd7a8u,
                       (uint8_t *const *)0x6dd7acu, (const uint16_t *)0x6dd892u, (const uint16_t *)0x6dd894u,
                       (const uint16_t *)0x6dd896u, (const uint8_t *)0x6ddbb0u };
    siege_env_t env = { t, am_chronicle, sz_join };
    return career_siege(t->rec, &gw, &sh, (const uint8_t *)0x6de4b8u, G16(0x6dd89cu), &env);
}
static void sz_retail(void *c) { sz_ctx_t *t = c; t->ret = (uint8_t)((int (__attribute__((stdcall)) *)(void *))(uintptr_t)0x4dfd44u)(t->rec); }
static void sz_port(void *c) { g_sz_port_ret = sz_port_run(c); }
static uint32_t __attribute__((stdcall)) w_siege(uint8_t *rec)
{
    hook_t *h = rh_hook_find("career_siege");
    h->calls++;
    sz_ctx_t c = { rec, 0 };
    if (h->mode == 2) return (uint32_t)sz_port_run(&c);
    if (rh_in_shadow()) { sz_retail(&c); return (uint32_t)c.ret; }
    uint32_t stage = rec[16];
    char why[512];
    int d = rh_shadow_ex(h->name, sz_retail, sz_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u stage %u — %s", g_frame, stage, why);
    else if (d == 0 && c.ret != g_sz_port_ret) rh_hook_diverged(h, "f%u stage %u: returns retail %d port %d", g_frame, stage, c.ret, g_sz_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return (uint32_t)c.ret;
}

/* ---- FUN_004e0334 a siege's start (scheduler type 31, src/career.c) ----
 * __thiscall(sched, idx), retn 4 → 0 / 1. CRT rand, the op submit, the scheduler alloc stay retail. */
typedef struct { void *sched; uint32_t idx; int ret; } ss_ctx_t;
static int g_ss_port_ret;
static int32_t ss_rand(void *c) { (void)c; return ((int (__attribute__((cdecl)) *)(void))(uintptr_t)0x639c03u)(); }
static void ss_submit(void *c, const uint32_t op[5])
{ (void)c; uint32_t r[5]; memcpy(r, op, sizeof r); ((void (__attribute__((thiscall)) *)(void *, void *))(uintptr_t)0x54aa70u)((void *)0x6df2f0u, r); }
static uint8_t *ss_alloc(void *c, uint32_t due)
{ return ((uint8_t *(__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x4d8cf0u)(((ss_ctx_t *)c)->sched, (int)due); }
static int ss_port_run(ss_ctx_t *t)
{
    uint8_t *b = t->sched;
    sched_ref_t sr = { (uint8_t *const *)b, (int32_t *)(b + 4), (const uint16_t *)(b + 8) };
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10); gw.clockword = G32(0x6de4a4u);
    siege_start_env_t env = { t, ss_rand, ss_submit, ss_alloc };
    return career_siege_start(&sr, (uint16_t)t->idx, &gw, (uint8_t *const *)0x6dd7acu,
                              (const uint8_t *)(uintptr_t)G32(0x6de4a0u + 0x70), G16(0x6de4a6u), G32(0x6df31cu), &env);
}
static void ss_retail(void *c) { ss_ctx_t *t = c; t->ret = ((int (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x4e0334u)(t->sched, (int)t->idx); }
static void ss_port(void *c) { g_ss_port_ret = ss_port_run(c); }
static int __attribute__((thiscall)) w_siege_start(void *sched, uint32_t idx)
{
    hook_t *h = rh_hook_find("career_siege_start");
    h->calls++;
    ss_ctx_t c = { sched, idx, 0 };
    if (h->mode == 2) return ss_port_run(&c);
    if (rh_in_shadow()) { ss_retail(&c); return c.ret; }
    char why[512];
    int d = rh_shadow_ex(h->name, ss_retail, ss_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u — %s", g_frame, why);
    else if (d == 0 && c.ret != g_ss_port_ret) rh_hook_diverged(h, "f%u: returns retail %d port %d", g_frame, c.ret, g_ss_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return c.ret;
}

/* ---- FUN_004e9a94 a town council's vote (scheduler type 46, src/career.c) ----
 * __thiscall on the scheduler → 0 / 1. The notice's 5th arg is retail's eax: the merchant pointer's high word with
 * the town in the low word (`xor ax, ax; mov al, cl`), rebuilt here. */
typedef struct { void *sched; int ret; } cv_ctx_t;
static int g_cv_port_ret;
static void cv_notice(void *c, uint8_t m, uint8_t town)
{
    (void)c;
    uint32_t mp = G32(0x6de4a0u + 0x78) + m * GAMEWORLD_MERCHANT_STRIDE;
    int a5 = (int)((mp & 0xffff0000u) | town);
    ((void (__attribute__((thiscall)) *)(void *, int, int, int, int, int, int))(uintptr_t)0x548ca0u)((void *)0x6df2f0u, m, 0, 0, a5, 0x20, a5);
}
static uint32_t cv_wall_pct(void *c, uint8_t *town)
{ (void)c; return ((uint32_t (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4fac70u)(town + 0x7a4); }
static void cv_wall_build(void *c, uint8_t *town, uint32_t k)
{ (void)c; ((void (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x522b20u)(town, (int)k); }
static void cv_measure3(void *c, uint8_t *town, uint8_t lv)
{ (void)c; ((void (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x52a150u)(town, lv); }
static uint8_t *cv_alloc(void *c, uint32_t due)
{ (void)c; return ((uint8_t *(__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x4d8cf0u)((void *)0x6dd73cu, (int)due); }
static int cv_port_run(cv_ctx_t *t)
{
    uint8_t *b = t->sched;
    sched_ref_t sr = { (uint8_t *const *)b, (int32_t *)(b + 4), (const uint16_t *)(b + 8) };
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    vote_env_t env = { t, cv_notice, cv_wall_pct, cv_wall_build, cv_measure3, am_chronicle, cv_alloc };
    return career_council_vote(&sr, &gw, &env);
}
static void cv_retail(void *c) { cv_ctx_t *t = c; t->ret = ((int (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4e9a94u)(t->sched); }
static void cv_port(void *c) { g_cv_port_ret = cv_port_run(c); }
static int __attribute__((thiscall)) w_council_vote(void *sched)
{
    hook_t *h = rh_hook_find("career_council_vote");
    h->calls++;
    cv_ctx_t c = { sched, 0 };
    if (h->mode == 2) return cv_port_run(&c);
    if (rh_in_shadow()) { cv_retail(&c); return c.ret; }
    const uint8_t *r = (const uint8_t *)(uintptr_t)*(const uint32_t *)sched + *(const uint16_t *)((uint8_t *)sched + 8) * SCHED_REC;
    uint32_t measure = r[13];
    char why[512];
    int d = rh_shadow_ex(h->name, cv_retail, cv_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u measure %u — %s", g_frame, measure, why);
    else if (d == 0 && c.ret != g_cv_port_ret) rh_hook_diverged(h, "f%u: returns retail %d port %d", g_frame, c.ret, g_cv_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return c.ret;
}

/* ---- FUN_004e5664 a hired raid on a rival's office (scheduler type 15, src/career.c) ----
 * __thiscall on the scheduler, plain retn (IDA's second arg is spurious: the dispatcher pushes nothing). The office lookup, the chronicle and the alloc
 * stay retail. */
typedef struct { void *sched; } rd_ctx_t;
static uint8_t *rd_office(void *c, uint16_t m, uint16_t town)
{ (void)c; return (uint8_t *)(uintptr_t)((int (__attribute__((thiscall)) *)(void *, int, int, int))(uintptr_t)0x5308a0u)((void *)0x6de4a0u, m, town, 0); }
static uint8_t *rd_alloc(void *c, uint32_t due)
{ return ((uint8_t *(__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x4d8cf0u)(((rd_ctx_t *)c)->sched, (int)due); }
static void rd_port(void *c)
{
    uint8_t *b = ((rd_ctx_t *)c)->sched;
    sched_ref_t sr = { (uint8_t *const *)b, (int32_t *)(b + 4), (const uint16_t *)(b + 8) };
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    raid_env_t env = { c, rd_office, am_chronicle, rd_alloc };
    career_office_raid(&sr, &gw, &env);
}
static void rd_retail(void *c) { ((void (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4e5664u)(((rd_ctx_t *)c)->sched); }
static void __attribute__((thiscall)) w_office_raid(void *sched)
{
    hook_t *h = rh_hook_find("career_office_raid");
    h->calls++;
    rd_ctx_t c = { sched };
    if (h->mode == 2) { rd_port(&c); return; }
    if (rh_in_shadow()) { rd_retail(&c); return; }
    char why[512];
    int d = rh_shadow_ex(h->name, rd_retail, rd_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u — %s", g_frame, why);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
}

/* ---- FUN_004e9094 a plague in a town (scheduler type 28, src/career.c) ----
 * __thiscall on the scheduler → 0 / 1. 0x5098b0, the chronicle, the notice (5th arg = the local player's merchant
 * pointer high word | the town, as retail's eax) and the local player's popup (0x469380, two CStrings 0x64f2c1 passed
 * by value to 0x469af0) stay retail. */
typedef struct { void *sched; int ret; } pl_ctx_t;
static int g_pl_port_ret;
static void pl_fleet_free(void *c, uint8_t *slot)
{ (void)c; ((void (__attribute__((thiscall)) *)(void *, void *))(uintptr_t)0x5098b0u)((void *)0x6dd7a0u, slot); }
static void pl_notice(void *c, uint8_t m, uint8_t town)
{
    (void)c;
    uint32_t lp = G32(0x6de4a0u + 0x78) + G32(0x6dfc14u) * GAMEWORLD_MERCHANT_STRIDE;
    int a5 = (int)((lp & 0xffff0000u) | town);
    ((void (__attribute__((thiscall)) *)(void *, int, int, int, int, int, int))(uintptr_t)0x548ca0u)((void *)0x6df2f0u, m, 1, 0, a5, 0x13, a5);
}
static void pl_popup(void *c, uint8_t town)
{
    (void)c;
    ((void (__attribute__((thiscall)) *)(void *, int))(uintptr_t)0x469380u)((void *)(uintptr_t)G32(0x6cc7e8u), 0);
    void *s6 = 0, *s5 = 0;
    ((void *(__attribute__((thiscall)) *)(void *, const char *))(uintptr_t)0x64f2c1u)(&s6, (const char *)0x6dd77au);
    ((void *(__attribute__((thiscall)) *)(void *, const char *))(uintptr_t)0x64f2c1u)(&s5, (const char *)0x6dd77bu);
    ((void (__attribute__((thiscall)) *)(void *, int, int, int, void *, void *))(uintptr_t)0x469af0u)(
        (void *)(uintptr_t)G32(0x6cc7e8u), 18, town, 0, s5, s6);
}
static int pl_port_run(pl_ctx_t *t)
{
    const uint8_t *b = t->sched;
    uint8_t *r = (uint8_t *)(uintptr_t)*(const uint32_t *)b + *(const uint16_t *)(b + 8) * SCHED_REC;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    plague_env_t env = { t, pl_fleet_free, am_chronicle, pl_notice, pl_popup };
    return career_plague(r, &gw, (uint8_t *)(uintptr_t)G32(0x6de4a0u + 0x70), G16(0x6de4a6u), G16(0x6dd892u), G32(0x6dfc14u), &env);
}
static void pl_retail(void *c) { pl_ctx_t *t = c; t->ret = ((int (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4e9094u)(t->sched); }
static void pl_port(void *c) { g_pl_port_ret = pl_port_run(c); }
static int __attribute__((thiscall)) w_plague(void *sched)
{
    hook_t *h = rh_hook_find("career_plague");
    h->calls++;
    pl_ctx_t c = { sched, 0 };
    if (h->mode == 2) return pl_port_run(&c);
    if (rh_in_shadow()) { pl_retail(&c); return c.ret; }
    char why[512];
    int d = rh_shadow_ex(h->name, pl_retail, pl_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u — %s", g_frame, why);
    else if (d == 0 && c.ret != g_pl_port_ret) rh_hook_diverged(h, "f%u: returns retail %d port %d", g_frame, c.ret, g_pl_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return c.ret;
}

/* ---- FUN_004e1b84 a building being torn down (scheduler type 37, src/career.c) ----
 * __thiscall on the scheduler → 0 / 1. The fleet test, the town view's calls and 0x521240 stay retail. The two
 * by-register byte args of 0x590680 are passed zero-extended (retail leaves junk in their upper bytes). */
typedef struct { void *sched; int ret; } dm_ctx_t;
static int g_dm_port_ret;
#define TCX(ret, ...) ((ret (__attribute__((thiscall)) *)(__VA_ARGS__))
static int dm_fleet_tile(void *c, uint8_t *f, uint8_t t, uint16_t x, uint16_t y)
{ (void)c; return (uint8_t)TCX(int, void *, int, int, int)(uintptr_t)0x515c00u)(f, t, x, y) != 0; }
static int dm_view(void *c, uint32_t *town)
{ (void)c; uint32_t v = G32(0x6e51acu); if (!v) return 0; *town = *(const uint32_t *)(uintptr_t)(v + 0xc324u); return 1; }
static void dm_view_progress(void *c, uint16_t x, uint16_t y, int16_t v)
{ (void)c; TCX(void, void *, int, int, int, int, int)(uintptr_t)0x5891c0u)((void *)(uintptr_t)G32(0x6e51acu), x, y, v, 50, 1); }
static void dm_view_clear(void *c, uint16_t x, uint16_t y)
{ (void)c; TCX(void, void *, int, int)(uintptr_t)0x599040u)((void *)(uintptr_t)G32(0x6e51acu), x, y); }
static void dm_view_place(void *c, uint8_t x, uint8_t y, uint8_t b7, uint8_t b2)
{ (void)c; TCX(void, void *, int, int, int, int, int)(uintptr_t)0x590680u)((void *)(uintptr_t)G32(0x6e51acu), x, y, 46, b7, b2); }
static void dm_bld_free(void *c, uint8_t *town, int16_t i)
{ (void)c; TCX(void, void *, int)(uintptr_t)0x521240u)(town, i); }
#undef TCX
static int dm_port_run(dm_ctx_t *t)
{
    const uint8_t *b = t->sched;
    uint8_t *r = (uint8_t *)(uintptr_t)*(const uint32_t *)b + *(const uint16_t *)(b + 8) * SCHED_REC;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    demolish_env_t env = { t, dm_fleet_tile, dm_view, dm_view_progress, dm_view_clear, dm_view_place, dm_bld_free };
    return career_demolish(r, &gw, (uint8_t *const *)0x6dd7acu, (const uint8_t *)0x672bb4u, &env);
}
static void dm_retail(void *c) { dm_ctx_t *t = c; t->ret = ((int (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4e1b84u)(t->sched); }
static void dm_port(void *c) { g_dm_port_ret = dm_port_run(c); }
static int __attribute__((thiscall)) w_demolish(void *sched)
{
    hook_t *h = rh_hook_find("career_demolish");
    h->calls++;
    dm_ctx_t c = { sched, 0 };
    if (h->mode == 2) return dm_port_run(&c);
    if (rh_in_shadow()) { dm_retail(&c); return c.ret; }
    char why[512];
    int d = rh_shadow_ex(h->name, dm_retail, dm_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u — %s", g_frame, why);
    else if (d == 0 && c.ret != g_dm_port_ret) rh_hook_diverged(h, "f%u: returns retail %d port %d", g_frame, c.ret, g_dm_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return c.ret;
}

/* ---- FUN_004e1e54 a building torn down by its owner (scheduler type 38, src/career.c) ----
 * __thiscall on the scheduler → 0 / 1. 0x4db100, 0x5308a0, the town view's calls and 0x521240 stay retail. */
typedef struct { void *sched; int ret; } td_ctx_t;
static int g_td_port_ret;
static void td_records_drop(void *c, uint8_t town, uint16_t b)
{ ((void (__attribute__((thiscall)) *)(void *, int, int))(uintptr_t)0x4db100u)(((td_ctx_t *)c)->sched, town, b); }
static int td_port_run(td_ctx_t *t)
{
    const uint8_t *b = t->sched;
    uint8_t *r = (uint8_t *)(uintptr_t)*(const uint32_t *)b + *(const uint16_t *)(b + 8) * SCHED_REC;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    teardown_env_t env = { t, td_records_drop, rd_office, dm_view, dm_view_progress, dm_view_clear, dm_bld_free };
    return career_teardown(r, &gw, (const uint8_t *)0x672bb4u, &env);
}
static void td_retail(void *c) { td_ctx_t *t = c; t->ret = ((int (__attribute__((thiscall)) *)(void *))(uintptr_t)0x4e1e54u)(t->sched); }
static void td_port(void *c) { g_td_port_ret = td_port_run(c); }
static int __attribute__((thiscall)) w_teardown(void *sched)
{
    hook_t *h = rh_hook_find("career_teardown");
    h->calls++;
    td_ctx_t c = { sched, 0 };
    if (h->mode == 2) return td_port_run(&c);
    if (rh_in_shadow()) { td_retail(&c); return c.ret; }
    char why[512];
    int d = rh_shadow_ex(h->name, td_retail, td_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u — %s", g_frame, why);
    else if (d == 0 && c.ret != g_td_port_ret) rh_hook_diverged(h, "f%u: returns retail %d port %d", g_frame, c.ret, g_td_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u): %s\n", h->name, g_frame, why); }
    return c.ret;
}

/* ---- FUN_004e2cd4 an auction (scheduler types 10 / 54, src/career.c) ----
 * __thiscall(sched, rec), retn 4 → 0 / 1. Every callee stays retail. The invite notice's 5th arg = the merchant
 * pointer's high word | the town (retail's eax); the non-network invite formats "An auction begins in %s tomorrow."
 * (0x64df80 with lParam 0x6dda00[town]), copies it (0x64efc8) by value into 0x42b4c0(0x6cbb40) and frees the source. */
typedef struct { void *sched; uint8_t *rec; int ret; } au_ctx_t;
static int g_au_port_ret;
#define TCA(ret, ...) ((ret (__attribute__((thiscall)) *)(__VA_ARGS__))
static uint8_t *au_ship_new(void *c, uint8_t *slot, uint8_t town)
{ (void)c; return (uint8_t *)(uintptr_t)TCA(int, void *, void *, int, int)(uintptr_t)0x507d60u)((void *)0x6dd7a0u, slot, town, 2); }
static void au_ship_setup(void *c, uint8_t *town, uint8_t *ship, uint32_t k)
{ (void)c; TCA(void, void *, void *, int)(uintptr_t)0x52a8d0u)(town, ship, (int)k); }
static void au_ship_prepare(void *c, uint8_t *ship)
{ (void)c; TCA(void, void *)(uintptr_t)0x5181d0u)(ship); TCA(void, void *)(uintptr_t)0x5182b0u)(ship); }
static void au_ship_register(void *c, uint8_t *ship)
{ (void)c; TCA(void, void *, void *)(uintptr_t)0x509a50u)((void *)0x6dd7a0u, ship); }
static void au_invite(void *c, uint8_t m, uint8_t town)
{
    (void)c;
    if (G32(0x6dfc1cu) == 1) {
        uint32_t mp = G32(0x6de4a0u + 0x78) + m * GAMEWORLD_MERCHANT_STRIDE;
        int a = (int)((mp & 0xffff0000u) | town);
        TCA(void, void *, int, int, int, int, int, int)(uintptr_t)0x548ca0u)((void *)0x6df2f0u, m, 0, 0, a, 1, a);
        return;
    }
    void *src = (void *)(uintptr_t)G32(0x6c7cccu), *arg = 0;
    ((void (__attribute__((cdecl)) *)(void *, const char *, ...))(uintptr_t)0x64df80u)(
        &src, (const char *)(uintptr_t)G32(0x6c34ccu), (const char *)(uintptr_t)G32(0x6dda00u + 4u * town));
    TCA(void *, void *, void *)(uintptr_t)0x64efc8u)(&arg, &src);
    TCA(void, void *, void *)(uintptr_t)0x42b4c0u)((void *)(uintptr_t)G32(0x6cbb40u), arg);
    TCA(void, void *)(uintptr_t)0x64f253u)(&src);
}
static void au_window(void *c, int what)
{
    (void)c;
    void *w = (void *)(uintptr_t)G32(0x6e5558u);
    if (what == 0) { if (G32(0x6e51acu) && w) TCA(void, void *)(uintptr_t)0x5c6c80u)(w); }
    else if (what == 1) TCA(void, void *)(uintptr_t)0x5c6ba0u)(w);
    else TCA(void, void *)(uintptr_t)0x5c6bf0u)(w);
}
static void au_window_log(void *c, uint8_t buyer, uint16_t lot, uint16_t price, uint8_t town, int kind)
{ (void)c; TCA(void, void *, int, int, int, int, int)(uintptr_t)0x5c6740u)((void *)(uintptr_t)G32(0x6e5558u), buyer, lot, price, town, kind); }
static uint16_t au_price_ship(void *c, uint16_t ship)
{ return (uint16_t)TCA(int, void *, int)(uintptr_t)0x4da860u)(((au_ctx_t *)c)->sched, ship); }
static uint16_t au_price_bld(void *c, uint8_t town, uint16_t b, int high)
{ return (uint16_t)TCA(int, void *, int, int, int)(uintptr_t)0x4daf10u)(((au_ctx_t *)c)->sched, town, b, high); }
static int32_t au_bid_ship(void *c, uint16_t m, uint16_t ship, uint8_t town)
{ (void)c; return TCA(int, void *, int, int)(uintptr_t)0x4f4400u)((void *)(uintptr_t)(G32(0x6de4a0u + 0x78) + m * GAMEWORLD_MERCHANT_STRIDE), ship, town); }
static int32_t au_bid_bld(void *c, uint16_t m, uint16_t b, uint8_t town)
{ (void)c; return TCA(int, void *, int, int, int)(uintptr_t)0x4f4550u)((void *)(uintptr_t)(G32(0x6de4a0u + 0x78) + m * GAMEWORLD_MERCHANT_STRIDE), b, town, m); }
static void au_ship_sell(void *c, uint16_t ship, uint8_t buyer, int32_t net, uint16_t price, uint8_t town)
{ (void)c; TCA(void, void *, int, int, int, int, int)(uintptr_t)0x509250u)((void *)0x6dd7a0u, ship, buyer, net, price, town); }
static void au_bld_sell(void *c, uint8_t *town, uint16_t lot, uint32_t buyer, uint16_t price, int32_t net)
{ (void)c; TCA(void, void *, int, int, int, int)(uintptr_t)0x5256f0u)(town, lot, (int)buyer, price, net); }
#undef TCA
static int au_port_run(au_ctx_t *t)
{
    const uint8_t *b = t->sched;
    gameworld_t gw = gw_view(); gw.town_count = G32(0x6de4a0u + 0x10);
    ships_ref_t sh = { (uint8_t *const *)0x6dd7a0u, (uint8_t *const *)0x6dd7a4u, (uint8_t *const *)0x6dd7a8u,
                       (uint8_t *const *)0x6dd7acu, (const uint16_t *)0x6dd892u, (const uint16_t *)0x6dd894u,
                       (const uint16_t *)0x6dd896u, (const uint8_t *)0x6ddbb0u };
    auction_env_t env = { t, au_ship_new, au_ship_setup, au_ship_prepare, au_ship_register, au_invite, au_window,
                          au_window_log, au_price_ship, au_price_bld, au_bid_ship, au_bid_bld, au_ship_sell, au_bld_sell,
                          am_chronicle };
    return career_auction(*(const uint16_t *)(b + 8), *(const uint16_t *)(b + 0xc), t->rec, &gw, &sh, &env);
}
static void au_retail(void *c) { au_ctx_t *t = c; t->ret = ((int (__attribute__((thiscall)) *)(void *, void *))(uintptr_t)0x4e2cd4u)(t->sched, t->rec); }
static void au_port(void *c) { g_au_port_ret = au_port_run(c); }
static int __attribute__((thiscall)) w_auction(void *sched, uint8_t *rec)
{
    hook_t *h = rh_hook_find("career_auction");
    h->calls++;
    au_ctx_t c = { sched, rec, 0 };
    if (h->mode == 2) return au_port_run(&c);
    if (rh_in_shadow()) { au_retail(&c); return c.ret; }
    uint32_t phase = rec[20];
    char why[512];
    int d = rh_shadow_ex(h->name, au_retail, au_port, &c, why, sizeof why);
    if (d > 0) rh_hook_diverged(h, "f%u phase %u — %s", g_frame, phase, why);
    else if (d == 0 && c.ret != g_au_port_ret) rh_hook_diverged(h, "f%u phase %u: returns retail %d port %d", g_frame, phase, c.ret, g_au_port_ret);
    else if (d < 0) { h->skipped++; rh_log("%s skipped (f%u phase %u): %s\n", h->name, g_frame, phase, why); }
    return c.ret;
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
    { "ships_tick", 0x506720u, (void *)w_ships_tick, (void *)w_ships_tick, 0, 0, 0, 0, "" },
    { "econ_tick_case0", 0x5315c0u, (void *)w_econ_case0, (void *)w_econ_case0, 0, 0, 0, 0, "" },
    { "mtrack_daily", 0x535450u, (void *)w_mtrack, (void *)w_mtrack, 0, 0, 0, 0, "" },
    { "stats_daily", 0x54de90u, (void *)w_stats_daily, (void *)w_stats_daily, 0, 0, 0, 0, "" },
    { "career_hanse_score", 0x4f73d0u, (void *)w_hanse_score, (void *)w_hanse_score, 0, 0, 0, 0, "" },
    { "career_held_mission", 0x4ec694u, (void *)w_held_mission, (void *)w_held_mission, 0, 0, 0, 0, "" },
    { "career_pirate_defeated", 0x4ec864u, (void *)w_pirate_defeated, (void *)w_pirate_defeated, 0, 0, 0, 0, "" },
    { "career_merchant_title", 0x4f9430u, (void *)w_title, (void *)w_title, 0, 0, 0, 0, "" },
    { "career_diet_candidates", 0x529700u, (void *)w_diet_candidates, (void *)w_diet_candidates, 0, 0, 0, 0, "" },
    { "career_town_placeholder_ranks", 0x529f20u, (void *)w_placeholder_ranks, (void *)w_placeholder_ranks, 0, 0, 0, 0, "" },
    { "career_hanse_day", 0x4dc1f0u, (void *)w_hanse_day, (void *)w_hanse_day, 0, 0, 0, 0, "" },
    { "career_diet", 0x4dbbd0u, (void *)w_diet, (void *)w_diet, 0, 0, 0, 0, "" },
    { "career_alderman_mission", 0x4eafe4u, (void *)w_alderman_mission_entry, (void *)w_alderman_mission_entry, 0, 0, 0, 0, "" },
    { "career_offer_valid", 0x532c50u, (void *)w_offer_valid, (void *)w_offer_valid, 0, 0, 0, 0, "" },
    { "career_accept_setup", 0x4ebf54u, (void *)w_accept_setup, (void *)w_accept_setup, 0, 0, 0, 0, "" },
    { "career_rank_review", 0x4f75f0u, (void *)w_rank_review, (void *)w_rank_review, 0, 0, 0, 0, "" },
    { "career_hanse_followup", 0x4e09d4u, (void *)w_hanse_followup, (void *)w_hanse_followup, 0, 0, 0, 0, "" },
    { "career_town_event", 0x4ea594u, (void *)w_town_event, (void *)w_town_event, 0, 0, 0, 0, "" },
    { "career_extra_tax", 0x4eab94u, (void *)w_extra_tax, (void *)w_extra_tax, 0, 0, 0, 0, "" },
    { "career_trial", 0x4e5b84u, (void *)w_trial, (void *)w_trial, 0, 0, 0, 0, "" },
    { "career_debt", 0x4db4e0u, (void *)w_debt, (void *)w_debt, 0, 0, 0, 0, "" },
    { "career_immigrants", 0x4db330u, (void *)w_immigrants, (void *)w_immigrants, 0, 0, 0, 0, "" },
    { "career_election_sched", 0x4dbb00u, (void *)w_election_sched, (void *)w_election_sched, 0, 0, 0, 0, "" },
    { "career_ai_turn", 0x4dfc94u, (void *)w_ai_turn, (void *)w_ai_turn, 0, 0, 0, 0, "" },
    { "career_ai_offer", 0x4e37f4u, (void *)w_ai_offer, (void *)w_ai_offer, 0, 0, 0, 0, "" },
    { "career_reminder", 0x4e7bb4u, (void *)w_reminder, (void *)w_reminder, 0, 0, 0, 0, "" },
    { "career_world_tick10", 0x4dda40u, (void *)w_world10, (void *)w_world10, 0, 0, 0, 0, "" },
    { "career_feast", 0x4e23a4u, (void *)w_feast, (void *)w_feast, 0, 0, 0, 0, "" },
    { "career_agreement", 0x4e7a14u, (void *)w_agreement, (void *)w_agreement, 0, 0, 0, 0, "" },
    { "career_ai_bid", 0x4e2bc4u, (void *)w_ai_bid, (void *)w_ai_bid, 0, 0, 0, 0, "" },
    { "career_daily13", 0x4e4984u, (void *)w_daily13, (void *)w_daily13, 0, 0, 0, 0, "" },
    { "career_yards_monthly", 0x4e2144u, (void *)w_yards, (void *)w_yards, 0, 0, 0, 0, "" },
    { "career_pirate_spawn", 0x4e2634u, (void *)w_pirate_spawn, (void *)w_pirate_spawn, 0, 0, 0, 0, "" },
    { "career_time_scale", 0x4dea20u, (void *)w_time_scale, (void *)w_time_scale, 0, 0, 0, 0, "" },
    { "career_ai_fleet", 0x4de790u, (void *)w_ai_fleet, (void *)w_ai_fleet, 0, 0, 0, 0, "" },
    { "career_ai_office", 0x4de4f0u, (void *)w_ai_office, (void *)w_ai_office, 0, 0, 0, 0, "" },
    { "career_loan_offers", 0x4e8e24u, (void *)w_loan_offers, (void *)w_loan_offers, 0, 0, 0, 0, "" },
    { "career_delivery", 0x4e63e4u, (void *)w_delivery, (void *)w_delivery, 0, 0, 0, 0, "" },
    { "career_shortages", 0x4db7c0u, (void *)w_shortages, (void *)w_shortages, 0, 0, 0, 0, "" },
    { "career_marriage_broker", 0x4e8234u, (void *)w_marriage_broker, (void *)w_marriage_broker, 0, 0, 0, 0, "" },
    { "career_siege", 0x4dfd44u, (void *)w_siege, (void *)w_siege, 0, 0, 0, 0, "" },
    { "career_siege_start", 0x4e0334u, (void *)w_siege_start, (void *)w_siege_start, 0, 0, 0, 0, "" },
    { "career_council_vote", 0x4e9a94u, (void *)w_council_vote, (void *)w_council_vote, 0, 0, 0, 0, "" },
    { "career_office_raid", 0x4e5664u, (void *)w_office_raid, (void *)w_office_raid, 0, 0, 0, 0, "" },
    { "career_plague", 0x4e9094u, (void *)w_plague, (void *)w_plague, 0, 0, 0, 0, "" },
    { "career_demolish", 0x4e1b84u, (void *)w_demolish, (void *)w_demolish, 0, 0, 0, 0, "" },
    { "career_teardown", 0x4e1e54u, (void *)w_teardown, (void *)w_teardown, 0, 0, 0, 0, "" },
    { "career_auction", 0x4e2cd4u, (void *)w_auction, (void *)w_auction, 0, 0, 0, 0, "" },
    /* the save writer (rh_wwcheck.c): shadow = compare-after thunk, replace = the port */
    { "ww_pat", 0x549cc0u, (void *)rh_ww_pat, (void *)rh_wwr_pat, 0, 0, 0, 0, "", 0 },
    { "ww_pat_size", 0x549c60u, (void *)rh_ww_pat_size, (void *)rh_wwr_patsz, 0, 0, 0, 0, "", 0 },
    { "ww_gw", 0x52f870u, (void *)rh_ww_gw, (void *)rh_wwr_gw, 0, 0, 0, 0, "", 0 },
    { "ww_gw_size", 0x52f760u, (void *)rh_ww_gw_size, (void *)rh_wwr_gwsz, 0, 0, 0, 0, "", 0 },
    { "ww_ships", 0x504010u, (void *)rh_ww_ships, (void *)rh_wwr_ships, 0, 0, 0, 0, "", 0 },
    { "ww_ships_size", 0x503f70u, (void *)rh_ww_ships_size, (void *)rh_wwr_shipssz, 0, 0, 0, 0, "", 0 },
    { "ww_pendops", 0x4d62b0u, (void *)rh_ww_pendops, (void *)rh_wwr_pend, 0, 0, 0, 0, "", 0 },
    { "ww_pendops_size", 0x4d6270u, (void *)rh_ww_pendops_size, (void *)rh_wwr_pendsz, 0, 0, 0, 0, "", 0 },
    { "ww_ring", 0x4d4b60u, (void *)rh_ww_ring, (void *)rh_wwr_ring, 0, 0, 0, 0, "", 0 },
    { "ww_ring_size", 0x4d4b40u, (void *)rh_ww_ring_size, (void *)rh_wwr_ringsz, 0, 0, 0, 0, "", 0 },
    { "ww_sched", 0x4d80f0u, (void *)rh_ww_sched, (void *)rh_wwr_sched, 0, 0, 0, 0, "", 0 },
    { "ww_sched_size", 0x4d8080u, (void *)rh_ww_sched_size, (void *)rh_wwr_schedsz, 0, 0, 0, 0, "", 0 },
    { "ww_aimgr", 0x611950u, (void *)rh_ww_aimgr, (void *)rh_wwr_aim, 0, 0, 0, 0, "", 0 },
    { "ww_aimgr_size", 0x6118f0u, (void *)rh_ww_aimgr_size, (void *)rh_wwr_aimsz, 0, 0, 0, 0, "", 0 },
    { "ww_names", 0x511c60u, (void *)rh_ww_names, (void *)rh_wwr_names, 0, 0, 0, 0, "", 0 },
    { "ww_names_size", 0x511b90u, (void *)rh_ww_names_size, (void *)rh_wwr_namessz, 0, 0, 0, 0, "", 0 },
    { "ww_pst", 0x54d870u, (void *)rh_ww_pst, (void *)rh_wwr_pst, 0, 0, 0, 0, "", 0 },
    { "ww_pst_size", 0x54d7f0u, (void *)rh_ww_pst_size, (void *)rh_wwr_pstsz, 0, 0, 0, 0, "", 0 },
    { "ww_town", 0x51b330u, (void *)rh_ww_town, (void *)rh_wwr_town, 0, 0, 0, 0, "", 0 },
    { "ww_townext", 0x6335a0u, (void *)rh_ww_townext, (void *)rh_wwr_townext, 0, 0, 0, 0, "", 0 },
    { "ww_office", 0x4fed50u, (void *)rh_ww_office, (void *)rh_wwr_office, 0, 0, 0, 0, "", 0 },
    { "ww_merchant", 0x4f4010u, (void *)rh_ww_merchant, (void *)rh_wwr_merchant, 0, 0, 0, 0, "", 0 },
    { "ww_ship", 0x5177d0u, (void *)rh_ww_ship, (void *)rh_wwr_ship, 0, 0, 0, 0, "", 0 },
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
        int dflt = c > t && c[-1] == '?';          /* "replace?:NAME": rhost.py's default list — a --port row at the VA wins */
        if (dflt) c[-1] = 0;
        hook_t *h = rh_hook_find(c + 1);
        if (!h) rh_fatal("--hook: unknown hook %s", c + 1);
        h->mode = !strcmp(t, "shadow") ? 1 : !strcmp(t, "replace") ? 2 : 0;
        void *w = h->mode == 1 ? h->shadow : h->mode == 2 ? h->replace : NULL;
        if (!w) rh_fatal("--hook %s:%s: no such wrapper", t, h->name);
        h->dflt = dflt;
        if (dflt && rh_port_active()) continue;    /* installed below, once --port has had its pick */
        int n = redirect_calls(h->va, w);
        rh_log("hook %s:%s at %08x (%d call sites)\n", t, h->name, h->va, n);
    }
}

/* --port asks for a VA a --hook row claims too: the hook keeps it when it was named explicitly */
const char *rh_hook_claims(uint32_t va, const char *mode)
{
    for (hook_t *h = HOOKS; h->name; h++)
        if (h->va == va && h->mode) {
            if (!h->dflt) return "an explicit --hook row has it";
            rh_log("port: %s:%08x wins over the default hook %s\n", mode, va, h->name);
            h->mode = 0;
        }
    return NULL;
}
/* after rh_port_install: the default hooks --port left alone */
void rh_hooks_install_defaults(void)
{
    if (!rh_port_active()) return;
    for (hook_t *h = HOOKS; h->name; h++)
        if (h->mode && h->dflt)
            rh_log("hook %s:%s at %08x (%d call sites)\n", h->mode == 1 ? "shadow" : "replace", h->name, h->va,
                   redirect_calls(h->va, h->mode == 1 ? h->shadow : h->replace));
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

/* worldcam (src/worldcam.c): the visible-tile span + the scroll clamp. Retail FUN_00593b70 (the Y rows alone,
 * thiscall, pure) and FUN_00590ae0 (the scroll setter: span, clamp, even-row snap, then +0xc640/+0xc644 written)
 * on a host buffer laid out as the scrollmap object. 0x590ae0 ends in FUN_004b9650 on the global 0x6da5f0 with the
 * rect (x, y, x+[+0x2c], y+[+0x30]); it returns early when the width or height is 0, so every sample zeroes vp_w or
 * vp_h (the span reads only the sums vp+half, which stay fully random). */
typedef int (__attribute__((thiscall)) *wc_rows_fn_t)(void *);
typedef char (__attribute__((thiscall)) *wc_scroll_fn_t)(void *, int, int);
static uint8_t g_wc_obj[0xc700];
static int32_t wc_geom(long i)    /* pixel-sized mostly; every 8th a wide value (the int sums wrap like retail's) */
{
    switch (i % 8) {
    case 7: return (int32_t)orng();
    case 6: return (int32_t)(orng() % 2000001u) - 1000000;
    default: return (int32_t)(orng() % 4097u);
    }
}
static void wc_input(long i, worldcam_viewport_t *vp)
{
    vp->vp_w = wc_geom(i); vp->vp_h = wc_geom(i + 1);
    vp->half_w = wc_geom(i + 2); vp->half_h = wc_geom(i + 3);
    do vp->tile_w = (i % 3) ? (int32_t)(orng() % 129u) : wc_geom(i + 5); while (vp->tile_w == 0);
    do vp->tile_h = (i % 3) ? (int32_t)(orng() % 129u) - 1 : wc_geom(i + 6); while (vp->tile_h + 1 == 0);
    if (i & 1) vp->vp_w = 0; else vp->vp_h = 0;   /* FUN_004b9650's early return (see above) */
}
static void wc_store(uint8_t *o, const worldcam_viewport_t *vp)
{
    memcpy(o + 0x2c, &vp->vp_w, 4);   memcpy(o + 0x30, &vp->vp_h, 4);
    memcpy(o + 0x4d0, &vp->half_w, 4); memcpy(o + 0x4d4, &vp->half_h, 4);
    memcpy(o + 0x510, &vp->tile_w, 4); memcpy(o + 0x514, &vp->tile_h, 4);
}
static long oracle_worldcam_rows(long n, char *first, size_t fn)
{
    long bad = 0;
    for (long i = 0; i < n; i++) {
        worldcam_viewport_t vp; int vx, vy;
        wc_input(i, &vp);
        wc_store(g_wc_obj, &vp);
        int r = ((wc_rows_fn_t)(uintptr_t)0x593b70u)(g_wc_obj);
        worldcam_visible_tiles(&vp, &vx, &vy);
        if (r != vy && !bad++)
            snprintf(first, fn, "vp_h %d half_h %d tile_h %d: retail %d port %d", vp.vp_h, vp.half_h, vp.tile_h, r, vy);
    }
    return bad;
}
static long oracle_worldcam_scroll(long n, char *first, size_t fn)
{
    long bad = 0;
    for (long i = 0; i < n; i++) {
        worldcam_viewport_t vp; int sx, sy, rx, ry;
        wc_input(i, &vp);
        memset(g_wc_obj, 0, sizeof g_wc_obj);
        wc_store(g_wc_obj, &vp);
        int32_t gw = (i % 4) ? (int32_t)(orng() % 513u) : wc_geom(i + 7);
        int32_t gh = (i % 4) ? (int32_t)(orng() % 513u) : wc_geom(i + 8);
        int32_t qx = (i % 5) ? (int32_t)(orng() % 700u) - 100 : wc_geom(i + 9);
        int32_t qy = (i % 5) ? (int32_t)(orng() % 700u) - 100 : wc_geom(i + 10);
        int32_t sent = 0x7eadbeef;
        memcpy(g_wc_obj + 0xc314, &gw, 4); memcpy(g_wc_obj + 0xc318, &gh, 4);
        memcpy(g_wc_obj + 0xc640, &sent, 4); memcpy(g_wc_obj + 0xc644, &sent, 4);
        ((wc_scroll_fn_t)(uintptr_t)0x590ae0u)(g_wc_obj, qx, qy);
        memcpy(&ry, g_wc_obj + 0xc640, 4); memcpy(&rx, g_wc_obj + 0xc644, 4);
        worldcam_clamp_scroll(&vp, gw, gh, qx, qy, &sx, &sy);
        if ((rx != sx || ry != sy) && !bad++)
            snprintf(first, fn, "vp %d+%d/%d %d+%d/%d grid %dx%d req (%d,%d): retail (%d,%d) port (%d,%d)",
                     vp.vp_w, vp.half_w, vp.tile_w, vp.vp_h, vp.half_h, vp.tile_h, gw, gh, qx, qy, rx, ry, sx, sy);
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
    { "worldcam_rows", oracle_worldcam_rows },
    { "worldcam_scroll", oracle_worldcam_scroll },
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
