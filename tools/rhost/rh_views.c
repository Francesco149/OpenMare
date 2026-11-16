/* rh_views.c — retail records ⇄ the port's structs, by the retail offsets the port's headers document.
 *
 * A hook whose port function works on the port's own structs (ship_t, econ_town_t, the trade views)
 * builds them from retail memory here, runs the port, and writes every modeled field back. Fields the
 * port does not model keep retail's pre-call value, so a retail write the port misses shows up in the
 * full-state shadow (rh_shadow_ex) as a divergence — the offsets below are as much under test as the
 * port. Retail layout: SHIPS 0x6dd7a0 (ships +0x04, convoys +0x08, sizes +0xf4/+0xf6; strides
 * 0x180 / 0x3c), GAME_WORLD 0x6de4a0 (merchant count +0x0a, town count +0x10, towns +0x68 stride
 * 0x9f8, merchants +0x78 stride 0x650 — FUN_005303c0), the economy singleton 0x6de3d8 (+0x64 sell
 * scarcity). */
#include "rhost.h"
#include "rh_views.h"
#include <stddef.h>

#define SHIPS      0x6dd7a0u
#define GAME_WORLD 0x6de4a0u
#define ECON       0x6de3d8u
#define SHIP_STRIDE   0x180u
#define CONVOY_STRIDE 0x3cu
#define TOWN_STRIDE   0x9f8u
#define MERCH_STRIDE  0x650u

typedef struct { uint16_t port, retail, size; } field_t;
#define F(T, f, off) { offsetof(T, f), off, sizeof(((T *)0)->f) }

/* ship_t (src/ships.h) — every field with a documented offset (klass: offset unconfirmed, not mapped) */
static const field_t SHIP_F[] = {
    F(ship_t, owner, 0x000), F(ship_t, anim_kind, 0x001), F(ship_t, avoid_latch, 0x002),
    F(ship_t, next_of_merchant, 0x004), F(ship_t, next, 0x006), F(ship_t, convoy, 0x008),
    F(ship_t, order_prev, 0x00a), F(ship_t, order_next, 0x00c), F(ship_t, type, 0x00e),
    F(ship_t, capacity, 0x010), F(ship_t, max_health, 0x014), F(ship_t, health, 0x018),
    F(ship_t, x, 0x01c), F(ship_t, y, 0x020), F(ship_t, route, 0x024), F(ship_t, vx, 0x028),
    F(ship_t, vy, 0x02c), F(ship_t, anim_rate, 0x030), F(ship_t, waypoint, 0x034),
    F(ship_t, route_needs_free, 0x036), F(ship_t, prev_town, 0x037), F(ship_t, dest_town, 0x038),
    F(ship_t, town, 0x039), F(ship_t, follow, 0x03a), F(ship_t, dirty, 0x03c), F(ship_t, idle_age, 0x03e),
    F(ship_t, crew, 0x040), F(ship_t, side_record, 0x042), F(ship_t, depart_tick, 0x044),
    F(ship_t, eta_tick, 0x048), F(ship_t, target, 0x050), F(ship_t, target2, 0x052),
    F(ship_t, wares, 0x054), F(ship_t, avg_price, 0x0b4), F(ship_t, cargo_value, 0x114),
    F(ship_t, load, 0x118), F(ship_t, hold_penalty, 0x11c), F(ship_t, crew_need, 0x120), F(ship_t, route_income, 0x124),
    F(ship_t, load_factor_acc, 0x12c), F(ship_t, voyages, 0x130), F(ship_t, trade_route, 0x132),
    F(ship_t, status, 0x134), F(ship_t, flags136, 0x136), F(ship_t, flags137, 0x137),
    F(ship_t, counter, 0x138), F(ship_t, brain_dest, 0x13b), F(ship_t, equipment, 0x13c), F(ship_t, aux_hold, 0x154),
    F(ship_t, pax, 0x156), F(ship_t, autoroute, 0x15c), F(ship_t, loss_arg, 0x15e),
};
static const field_t CONVOY_F[] = {
    F(convoy_t, owner, 0x00), F(convoy_t, type_mask, 0x01), F(convoy_t, side_handle, 0x02),
    F(convoy_t, capacity, 0x04), F(convoy_t, next, 0x08), F(convoy_t, members, 0x0a),
    F(convoy_t, speed, 0x0c), F(convoy_t, leader, 0x10), F(convoy_t, status, 0x12),
    F(convoy_t, flags, 0x14), F(convoy_t, counter, 0x16), F(convoy_t, flags32, 0x18),
    F(convoy_t, town, 0x1c), F(convoy_t, prev_town, 0x1e), F(convoy_t, dest_town, 0x1f),
    F(convoy_t, payout, 0x20), F(convoy_t, exp_dest0_x, 0x24), F(convoy_t, ff26, 0x26),
};
static const field_t TOWN_F[] = {
    F(econ_town_t, stock, 0x004), F(econ_town_t, thr, 0x4f0), F(econ_town_t, specialty, 0x6f0),
    F(econ_town_t, flags, 0x76c),
};
static const field_t TOWN_BOOK_F[] = {
    F(trade_book_town_t, flags, 0x2c8), F(trade_book_town_t, divisor, 0x2d4), F(trade_book_town_t, demand, 0x2d8),
};
static const field_t MERCH_F[] = {
    F(trade_merchant_t, gold, 0x000), F(trade_merchant_t, embargo, 0x608),
};
/* trade_book_merchant_t: the turnover pairs are split in retail (+0x49c/+0x4b0 sale, +0x4a0/+0x4b4 buy) */
static const field_t BOOK_F[] = {
    { offsetof(trade_book_merchant_t, turnover_sale), 0x49c, 4 },
    { offsetof(trade_book_merchant_t, turnover_sale) + 4, 0x4b0, 4 },
    { offsetof(trade_book_merchant_t, turnover_buy), 0x4a0, 4 },
    { offsetof(trade_book_merchant_t, turnover_buy) + 4, 0x4b4, 4 },
    F(trade_book_merchant_t, scale, 0x464),
};
/* the SHIPS container header (ships_t, src/ships.h): the storm registry, the side-pool / free-list / active-list
 * heads, the side-pool size, the per-tick player counters. The side records stay retail memory (side_pool). */
static const field_t HDR_F[] = {
    F(ships_t, storms, 0x20), F(ships_t, free_side, 0xe0), F(ships_t, free_ships, 0xe2),
    F(ships_t, free_convoys, 0xe4), F(ships_t, free_ships_alt, 0xe6), F(ships_t, port_head, 0xe8),
    F(ships_t, sea_head, 0xea), F(ships_t, convoy_head, 0xec), F(ships_t, side_count, 0xf2),
    F(ships_t, player_port, 0x100), F(ships_t, player_sea, 0x102), F(ships_t, player_conv_port, 0x104),
    F(ships_t, player_conv_sea, 0x106),
};
#define FAVOUR_OFF(town) (0x124u + (uint32_t)(town) * 12u)
#define N(a) (sizeof a / sizeof *a)

static void load_f(void *port, uint32_t rec, const field_t *f, size_t n)
{
    for (size_t i = 0; i < n; i++) memcpy((uint8_t *)port + f[i].port, (const void *)(uintptr_t)(rec + f[i].retail), f[i].size);
}
static void store_f(const void *port, uint32_t rec, const field_t *f, size_t n)
{
    for (size_t i = 0; i < n; i++) memcpy((void *)(uintptr_t)(rec + f[i].retail), (const uint8_t *)port + f[i].port, f[i].size);
}

void (*rv_grow_convoys)(ships_t *s);
static void hdr_load(rv_world_t *w)
{
    load_f(&w->ships, SHIPS, HDR_F, sizeof HDR_F / sizeof *HDR_F);
    w->ships.side_pool = (uint8_t *)(uintptr_t)G32(SHIPS);
    w->ships.grow_convoys = rv_grow_convoys;
}
static rv_world_t g_w;

int rv_ships_only;
int rv_one_ship = -1;
rv_world_t *rv_world_load(char *why, size_t whyn)
{
    rv_world_t *w = &g_w;
    unsigned ns = G16(SHIPS + 0xf4), nc = G16(SHIPS + 0xf6), nt = G16(GAME_WORLD + 0x10), nm = G16(GAME_WORLD + 0x0a);
    if (ns > RV_MAX_SHIPS || nc > RV_MAX_CONVOYS || nt > RV_MAX_TOWNS || nm > RV_MAX_MERCHANTS) {
        snprintf(why, whyn, "rh_views: ships %u convoys %u towns %u merchants %u over the caps", ns, nc, nt, nm);
        return NULL;
    }
    uint32_t ships = G32(SHIPS + 0x04), convoys = G32(SHIPS + 0x08);
    if (rv_one_ship >= 0 && (unsigned)rv_one_ship < ns) {   /* a hook whose port touches one ship record only */
        memset(&w->ships, 0, sizeof w->ships);
        memset(&w->ship[rv_one_ship], 0, sizeof w->ship[0]);
        load_f(&w->ship[rv_one_ship], ships + rv_one_ship * SHIP_STRIDE, SHIP_F, N(SHIP_F));
        w->ships.ships = w->ship; w->ships.ships_size = (uint16_t)ns;
        w->ships.convoys = w->convoy; w->ships.convoys_size = 0;
        w->tw = (trade_world_t){ 0 };
        w->tw.ships = &w->ships;
        return w;
    }
    if (rv_ships_only) {        /* a per-ship-per-tick hook: the ships and convoys only (the full world is ~1 MB) */
        memset(w->ship, 0, ns * sizeof w->ship[0]);
        memset(w->convoy, 0, nc * sizeof w->convoy[0]);
        for (unsigned i = 0; i < ns; i++) load_f(&w->ship[i], ships + i * SHIP_STRIDE, SHIP_F, N(SHIP_F));
        for (unsigned i = 0; i < nc; i++) load_f(&w->convoy[i], convoys + i * CONVOY_STRIDE, CONVOY_F, N(CONVOY_F));
        memset(&w->ships, 0, sizeof w->ships);
        hdr_load(w);
        w->ships.ships = w->ship; w->ships.ships_size = (uint16_t)ns;
        w->ships.convoys = w->convoy; w->ships.convoys_size = (uint16_t)nc;
        w->tw = (trade_world_t){ 0 };   /* town / merchant counts 0: rv_world_store leaves them alone */
        w->tw.ships = &w->ships;
        return w;
    }
    memset(w, 0, sizeof *w);
    uint32_t towns = G32(GAME_WORLD + 0x68), merchants = G32(GAME_WORLD + 0x78);
    for (unsigned i = 0; i < ns; i++) load_f(&w->ship[i], ships + i * SHIP_STRIDE, SHIP_F, N(SHIP_F));
    for (unsigned i = 0; i < nc; i++) load_f(&w->convoy[i], convoys + i * CONVOY_STRIDE, CONVOY_F, N(CONVOY_F));
    for (unsigned t = 0; t < nt; t++) {
        load_f(&w->town[t], towns + t * TOWN_STRIDE, TOWN_F, N(TOWN_F));
        load_f(&w->town_book[t], towns + t * TOWN_STRIDE, TOWN_BOOK_F, N(TOWN_BOOK_F));
    }
    for (unsigned m = 0; m < nm; m++) {
        uint32_t r = merchants + m * MERCH_STRIDE;
        load_f(&w->merchant[m], r, MERCH_F, N(MERCH_F));
        load_f(&w->book[m], r, BOOK_F, N(BOOK_F));
        for (unsigned t = 0; t < nt; t++) memcpy(&w->favour[m][t], (const void *)(uintptr_t)(r + FAVOUR_OFF(t)), 4);
        w->book[m].favour = w->favour[m];
        w->book[m].ntowns = (int)nt;
    }
    hdr_load(w);
    w->ships.ships = w->ship; w->ships.ships_size = (uint16_t)ns;
    w->ships.convoys = w->convoy; w->ships.convoys_size = (uint16_t)nc;
    w->book_ctx = (trade_book_ctx_t){ w->book, (uint8_t)nm, w->town, w->town_book, (uint16_t)nt };
    w->tw = (trade_world_t){ 0 };
    w->tw.ships = &w->ships;
    w->tw.towns = w->town;
    w->tw.town_count = (uint16_t)nt;
    w->tw.merchants = w->merchant;
    w->tw.merchant_count = (uint8_t)nm;
    memcpy(&w->tw.sell_scarcity, (const void *)(uintptr_t)(ECON + 0x64), 4);
    w->tw.book_ctx = &w->book_ctx;
    w->tw.record_sale = trade_book_on_sale;
    w->tw.record_purchase = trade_book_on_purchase;
    return w;
}

void rv_world_store(const rv_world_t *w)
{
    uint32_t ships = G32(SHIPS + 0x04), convoys = G32(SHIPS + 0x08);
    uint32_t towns = G32(GAME_WORLD + 0x68), merchants = G32(GAME_WORLD + 0x78);
    if (rv_one_ship >= 0 && (unsigned)rv_one_ship < w->ships.ships_size) {
        store_f(&w->ship[rv_one_ship], ships + rv_one_ship * SHIP_STRIDE, SHIP_F, N(SHIP_F));
        return;
    }
    store_f(&w->ships, SHIPS, HDR_F, N(HDR_F));
    for (unsigned i = 0; i < w->ships.ships_size; i++) store_f(&w->ship[i], ships + i * SHIP_STRIDE, SHIP_F, N(SHIP_F));
    for (unsigned i = 0; i < w->ships.convoys_size; i++) store_f(&w->convoy[i], convoys + i * CONVOY_STRIDE, CONVOY_F, N(CONVOY_F));
    for (unsigned t = 0; t < w->tw.town_count; t++) {
        store_f(&w->town[t], towns + t * TOWN_STRIDE, TOWN_F, N(TOWN_F));
        store_f(&w->town_book[t], towns + t * TOWN_STRIDE, TOWN_BOOK_F, N(TOWN_BOOK_F));
    }
    for (unsigned m = 0; m < w->tw.merchant_count; m++) {
        uint32_t r = merchants + m * MERCH_STRIDE;
        store_f(&w->merchant[m], r, MERCH_F, N(MERCH_F));
        store_f(&w->book[m], r, BOOK_F, N(BOOK_F));
        for (unsigned t = 0; t < w->tw.town_count; t++) memcpy((void *)(uintptr_t)(r + FAVOUR_OFF(t)), &w->favour[m][t], 4);
    }
}

void rv_ship_load(ship_t *s, const void *rec) { load_f(s, (uint32_t)(uintptr_t)rec, SHIP_F, N(SHIP_F)); }
void rv_ship_store(const ship_t *s, void *rec) { store_f(s, (uint32_t)(uintptr_t)rec, SHIP_F, N(SHIP_F)); }

econ_town_t rv_town(int town)
{
    econ_town_t t;
    load_f(&t, G32(GAME_WORLD + 0x68) + (uint32_t)town * TOWN_STRIDE, TOWN_F, N(TOWN_F));
    return t;
}
