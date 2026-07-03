/*
 * worldstate.c — the save-state → runtime-model adapter (see .h).
 *
 * Field sources are the retail offsets annotated on the runtime structs
 * (ships.h's ship_t/convoy_t/storm_slot_t map, worldtick.h's
 * gameworld_t provenance, economy.h's econ_town_t, trade_op.h's
 * trade_merchant_t) applied to worldsave's byte images. No parsing
 * happens here — worldsave already validated the stream.
 */
#include <stdlib.h>
#include <string.h>

#include "worldstate.h"

static uint16_t g16(const uint8_t *p, size_t off) { uint16_t v; memcpy(&v, p + off, 2); return v; }
static uint32_t g32(const uint8_t *p, size_t off) { uint32_t v; memcpy(&v, p + off, 4); return v; }
static int32_t  gi32(const uint8_t *p, size_t off) { int32_t v; memcpy(&v, p + off, 4); return v; }
static float    gf32(const uint8_t *p, size_t off) { float v; memcpy(&v, p + off, 4); return v; }

void worldstate_free(worldstate_t *ws)
{
    uint16_t i;
    free(ws->towns_raw);
    free(ws->merchants_raw);
    free(ws->offices_raw);
    free(ws->econ);
    free(ws->tmerch);
    free(ws->ships.ships);
    free(ws->ships.convoys);
    if (ws->routes) {
        for (i = 0; i < ws->ships.ships_size; i++)
            free(ws->routes[i].points);
        free(ws->routes);
    }
    mtrack_free(&ws->mtrack);
    memset(ws, 0, sizeof(*ws));
}

/* one retail 0x180 ship image -> ship_t (offsets = ships.h's map) */
static void map_ship(ship_t *d, const ws_ship_t *s, ship_route_t *rt)
{
    const uint8_t *r = s->raw;
    int g;

    d->owner            = r[0x000];
    d->avoid_latch      = g16(r, 0x002);
    d->next_of_merchant = g16(r, 0x004);
    d->next             = g16(r, 0x006);
    d->convoy           = g16(r, 0x008);
    d->order_prev       = g16(r, 0x00a);
    d->order_next       = g16(r, 0x00c);
    d->type             = r[0x00e];
    d->capacity         = g32(r, 0x010);
    d->max_health       = g32(r, 0x014);
    d->health           = gi32(r, 0x018);
    d->x                = g32(r, 0x01c);
    d->y                = g32(r, 0x020);
    d->vx               = gi32(r, 0x028);
    d->vy               = gi32(r, 0x02c);
    d->anim_rate        = g32(r, 0x030);
    d->waypoint         = g16(r, 0x034);
    d->route_needs_free = r[0x036];
    d->prev_town        = r[0x037];
    d->dest_town        = r[0x038];
    d->town             = r[0x039];
    d->follow           = g16(r, 0x03a);
    d->dirty            = g16(r, 0x03c);
    d->idle_age         = (int16_t)g16(r, 0x03e);
    d->crew             = g16(r, 0x040);
    d->side_record      = g16(r, 0x042);
    d->depart_tick      = g32(r, 0x044);
    d->eta_tick         = g32(r, 0x048);
    for (g = 0; g < 24; g++) {
        d->wares[g]     = gi32(r, 0x054 + (size_t)g * 4);
        d->avg_price[g] = gf32(r, 0x0b4 + (size_t)g * 4);
        d->equipment[g] = r[0x13c + g];
    }
    d->cargo_value      = gi32(r, 0x114);
    d->load             = g32(r, 0x118);
    d->hold_penalty     = gi32(r, 0x11c);
    d->crew_need        = gi32(r, 0x120);
    d->load_factor_acc  = gf32(r, 0x12c);
    d->voyages          = g16(r, 0x130);
    d->trade_route      = g16(r, 0x132);
    d->status           = g16(r, 0x134);
    d->flags136         = r[0x136];
    d->flags137         = r[0x137];
    d->counter          = g16(r, 0x138);
    d->aux_hold         = g16(r, 0x154);
    d->pax              = r[0x156];
    d->autoroute        = r[0x15c];
    d->loss_arg         = g16(r, 0x15e);
    d->klass            = 0;   /* retail offset unconfirmed (ships.h) */

    /* the owned route (u16 x,y waypoint pairs in the save) -> the
     * p3-lib-shaped {i16 pairs, len}. Shared routes: route stays NULL
     * (worldsave's re-solve seam). */
    d->route = NULL;
    if (s->route_len && s->route) {
        rt->points = malloc((size_t)s->route_len * 4);
        if (rt->points) {
            memcpy(rt->points, s->route, (size_t)s->route_len * 4);
            rt->len = s->route_len;
            d->route = rt;
        }
    }
}

static void map_convoy(convoy_t *d, const uint8_t *r)
{
    d->owner     = r[0x00];
    d->type_mask = r[0x01];
    d->capacity  = g32(r, 0x04);
    d->next      = g16(r, 0x08);
    d->members   = g16(r, 0x0a);
    d->speed     = g32(r, 0x0c);
    d->leader    = g16(r, 0x10);
    d->status    = g16(r, 0x12);
    d->flags     = g16(r, 0x14);
    d->counter   = g16(r, 0x16);
    d->flags32   = g32(r, 0x18);
    d->town      = g16(r, 0x1c);
    d->prev_town = r[0x1e];
    d->dest_town = r[0x1f];
    d->payout    = gi32(r, 0x20);
}

int worldstate_from_pat(worldstate_t *ws, const uint8_t *dec, size_t len)
{
    worldsave_t   wsv;
    ws_ships_t    shv;
    ws_pendops_t  po;
    ws_blk4_t     b4;
    ws_timerops_t to;
    ws_aiplayers_t aip;
    ws_names_t    nm;
    const uint8_t *c1 = NULL, *c2 = NULL, *c3 = NULL, *c4 = NULL,
                  *c5 = NULL, *c6 = NULL, *c7 = NULL;
    unsigned ver;
    size_t off;
    uint32_t towns;
    uint16_t merchants, offices, i;
    int ok = 0;

    memset(ws, 0, sizeof(*ws));
    if (len < 0x70) return 0;
    ver = (unsigned)(dec[2] | (dec[3] << 8));
    off = 4 + (ver < 0x76 ? 0x28u : ver < 0x7a ? 0x3cu : 0x4cu) + 8
        + (ver < 0x5f ? 0 : 4) + 4;
    ws->ver = ver;

    /* the full block chain — every reader must land on its marker */
    if (!worldsave_gw_read(&wsv, dec + off, dec + len, ver, &c1))
        return 0;
    if (!worldsave_ships_read(&shv, &wsv, c1 + 4, dec + len, &c2)) {
        worldsave_free(&wsv);
        return 0;
    }
    if (!worldsave_pendops_read(&po, c2 + 4, dec + len, &c3) ||
        !worldsave_blk4_read(&b4, c3 + 4, dec + len, &c4) ||
        !worldsave_timerops_read(&to, c4 + 4, dec + len, &c5) ||
        !worldsave_aiplayers_read(&aip, &shv, c5 + 4, dec + len, ver, &c6) ||
        !worldsave_names_read(&nm, c6 + 4, dec + len, &c7)) {
        if (c3) worldsave_pendops_free(&po);
        if (c4) worldsave_blk4_free(&b4);
        if (c5) worldsave_timerops_free(&to);
        if (c6) worldsave_aiplayers_free(&aip);
        worldsave_ships_free(&shv);
        worldsave_free(&wsv);
        return 0;
    }

    towns     = ws_town_count(&wsv);
    merchants = ws_merchant_count(&wsv);
    offices   = ws_office_capacity(&wsv);

    /* ── gameworld_t + the packed raw arrays ── */
    gameworld_init(&ws->gw);
    ws->gw.tick           = ws_tick(&wsv);
    ws->gw.clockword      = g32(wsv.gw, 0x4);
    ws->gw.merchant_count = merchants;
    ws->gw.offices_count  = offices;
    ws->gw.town_count     = towns;
    ws->gw.cooldown       = wsv.gw[0x8b];

    ws->towns_raw     = malloc((size_t)towns * GAMEWORLD_TOWN_STRIDE);
    ws->merchants_raw = malloc((size_t)merchants * WS_MERCHANT_STRIDE);
    ws->offices_raw   = malloc((size_t)offices * GAMEWORLD_OFFICE_STRIDE);
    ws->econ          = calloc(towns, sizeof(econ_town_t));
    ws->tmerch        = calloc(merchants, sizeof(trade_merchant_t));
    if (!ws->towns_raw || !ws->merchants_raw || !ws->offices_raw ||
        !ws->econ || !ws->tmerch)
        goto out;

    for (i = 0; i < towns; i++)
        memcpy(ws->towns_raw + (size_t)i * GAMEWORLD_TOWN_STRIDE,
               wsv.towns[i].raw, GAMEWORLD_TOWN_STRIDE);
    for (i = 0; i < merchants; i++)
        memcpy(ws->merchants_raw + (size_t)i * WS_MERCHANT_STRIDE,
               wsv.merchants[i].raw, WS_MERCHANT_STRIDE);
    memcpy(ws->offices_raw, wsv.offices,
           (size_t)offices * GAMEWORLD_OFFICE_STRIDE);
    ws->gw.towns     = ws->towns_raw;
    ws->gw.merchants = ws->merchants_raw;
    ws->gw.offices   = ws->offices_raw;

    /* ── the economy views ── */
    for (i = 0; i < towns; i++) {
        const uint8_t *r = wsv.towns[i].raw;
        econ_town_t *e = &ws->econ[i];
        int g, k;
        for (g = 0; g < ECON_NGOODS; g++) {
            e->stock[g] = gi32(r, 0x004 + (size_t)g * 4);
            for (k = 0; k < ECON_NBANDS; k++)
                e->thr[g][k] = gi32(r, 0x4f0 + (size_t)g * 16
                                       + (size_t)k * 4);
        }
        e->specialty = r[0x6f0];
        e->flags     = g32(r, 0x76c);
    }
    for (i = 0; i < merchants; i++) {
        const uint8_t *r = wsv.merchants[i].raw;
        ws->tmerch[i].gold    = gi32(r, 0x000);
        ws->tmerch[i].embargo = g32(r, 0x608);
    }

    /* ── the SHIPS container ── */
    {
        uint16_t nships  = g16(shv.img, 0xf4);
        uint16_t nconv   = g16(shv.img, 0xf6);
        ships_t *s = &ws->ships;
        int k;

        ships_init(s);
        s->ships_size   = nships;
        s->convoys_size = nconv;
        s->side_count   = g16(shv.img, 0xf2);
        s->free_side    = g16(shv.img, 0xe0);
        s->free_ships   = g16(shv.img, 0xe2);
        s->free_convoys = g16(shv.img, 0xe4);
        s->free_ships_alt = g16(shv.img, 0xe6);
        s->port_head    = g16(shv.img, 0xe8);
        s->sea_head     = g16(shv.img, 0xea);
        s->convoy_head  = g16(shv.img, 0xec);
        if (nships) {
            s->ships   = calloc(nships, sizeof(ship_t));
            ws->routes = calloc(nships, sizeof(ship_route_t));
            if (!s->ships || !ws->routes) goto out;
            for (i = 0; i < nships; i++)
                map_ship(&s->ships[i], &shv.ships[i], &ws->routes[i]);
        }
        if (nconv) {
            s->convoys = calloc(nconv, sizeof(convoy_t));
            if (!s->convoys) goto out;
            for (i = 0; i < nconv; i++)
                map_convoy(&s->convoys[i], shv.convoys[i]);
        }
        for (k = 0; k < (int)SHIPS_STORM_SLOTS; k++) {
            const uint8_t *r = shv.img + 0x20 + (size_t)k * 0xc;
            s->storms[k].entity   = g16(r, 0x0);
            s->storms[k].duration = g16(r, 0x2);
            s->storms[k].x        = (int16_t)g16(r, 0x4);
            s->storms[k].y        = (int16_t)g16(r, 0x6);
            s->storms[k].type     = g16(r, 0x8);
            s->storms[k].fade     = g16(r, 0xa);
        }
    }

    /* ── the merchant office-presence tracker state (mtrack.c / FUN_00535450) ──
     * The SUBOBJ (GAME_WORLD+0xe8): the 40-town x 16-day history + the 8 slot
     * indices are contiguous in the image (wsv.gw[0xe8..0xaf0]); the 8 per-slot
     * 0x28 aging buffers live in wsv.blk28[] (retail heap, gate = index != 0xff,
     * exactly worldsave's own load gate); the +0x6c town-distance matrix in
     * wsv.town_dist. ws->mtrack starts zeroed (the top-of-function memset), so
     * 0xff slots keep zero buffers. */
    memcpy(ws->mtrack.history,    wsv.gw + 0xe8,  MTRACK_HISTORY);
    memcpy(ws->mtrack.slot_index, wsv.gw + 0xae8, MTRACK_SLOTS);
    for (i = 0; i < MTRACK_SLOTS; i++)
        if (ws->mtrack.slot_index[i] != 0xff)
            memcpy(ws->mtrack.slot_buf[i], wsv.blk28[i], MTRACK_SLOT_BUF);
    if (towns) {
        ws->mtrack.town_dist = malloc((size_t)towns * towns);
        if (!ws->mtrack.town_dist)
            goto out;
        memcpy(ws->mtrack.town_dist, wsv.town_dist, (size_t)towns * towns);
    }

    ok = 1;
out:
    worldsave_names_free(&nm);
    worldsave_aiplayers_free(&aip);
    worldsave_timerops_free(&to);
    worldsave_blk4_free(&b4);
    worldsave_pendops_free(&po);
    worldsave_ships_free(&shv);
    worldsave_free(&wsv);
    if (!ok)
        worldstate_free(ws);
    return ok;
}

trade_world_t worldstate_trade_world(worldstate_t *ws, float sell_scarcity)
{
    trade_world_t w;
    memset(&w, 0, sizeof(w));
    w.ships          = &ws->ships;
    w.towns          = ws->econ;
    w.town_count     = (uint16_t)ws->gw.town_count;
    w.merchants      = ws->tmerch;
    w.merchant_count = (uint8_t)ws->gw.merchant_count;
    w.sell_scarcity  = sell_scarcity;
    return w;
}
