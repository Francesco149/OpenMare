/*
 * test_worldstate.c — the save-state → runtime-model adapter
 * (src/worldstate.c). Loads the real shipped `missav\1.pat` through the
 * FULL worldsave chain, maps it onto the runtime views, and then — the
 * point of the whole exercise — runs the PORTED trade loop against the
 * loaded state: the first live, deterministic economy the trade ops
 * play against.
 *
 * Checks:
 *   - the mapped gameworld_t (tick -> the mission-start date 13 May 1300
 *     under the quirk-#60/#62 epoch, counts, packed array strides);
 *   - econ_town_t / trade_merchant_t spot fields vs the values the
 *     worldsave tests pinned from the raw stream;
 *   - the mapped ships_t (container heads, ship 0 "Lupus" fields incl.
 *     the reweighed load, at-sea/route invariants across all 192);
 *   - LIVE TRADE: ship 0 (owner 0, docked in town 0) buys grain out of
 *     town 0's loaded stock and sells it back — gold moves by exactly
 *     the econ_price_* oracle amounts, town stock and ship cargo
 *     round-trip, merchant 0's loaded gold is the base;
 *   - the retail autosave (optional fixture), content-agnostic: the
 *     adapter accepts a mid-game v0x85 world.
 *
 * The real-fixture blocks skip when the gitignored fixtures are absent
 * (`make -C tests fixtures`).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "savegame.h"
#include "worldstate.h"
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

static unsigned char *slurp(const char *path, size_t *len_out)
{
    FILE *f = fopen(path, "rb");
    long n;
    unsigned char *buf;
    size_t got;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) { fclose(f); return NULL; }
    buf = malloc((size_t)n ? (size_t)n : 1);
    got = fread(buf, 1, (size_t)n, f);
    fclose(f);
    if (got != (size_t)n) { free(buf); return NULL; }
    *len_out = (size_t)n;
    return buf;
}

static uint8_t *load_member(const char *rel, size_t *len)
{
    char path[512];
    const char *root = getenv("OPENMARE_ROOT");
    size_t rawlen;
    unsigned char *raw, *out;
    size_t outlen;

    snprintf(path, sizeof(path), "%s/tests/%s", root ? root : "..", rel);
    raw = slurp(path, &rawlen);
    if (!raw) return NULL;
    if (!savegame_decompress(raw, rawlen, &out, &outlen)) {
        free(raw);
        return NULL;
    }
    free(raw);
    *len = outlen;
    return out;
}

static void test_mission1(void)
{
    size_t len;
    uint8_t *buf = load_member("fixtures/savegame/1.pat", &len);
    worldstate_t ws;
    unsigned k;

    if (!buf) {
        printf("  (fixtures/savegame/1.pat missing — worldstate block "
               "skipped; run `make fixtures`)\n");
        return;
    }
    EXPECT(worldstate_from_pat(&ws, buf, len) == 1, "worldstate_from_pat");
    free(buf);
    if (!ws.econ) return;

    /* gameworld */
    EXPECT(ws.ver == 0x82, "ver: %#x", ws.ver);
    EXPECT(ws.gw.tick == 121506024u, "tick: %u", ws.gw.tick);
    {
        gameworld_date_t d = gameworld_date_from_tick(ws.gw.tick);
        EXPECT(d.year == 1300 && d.month == 4 && d.day == 13,
               "date: %u-%u-%u (mission 1 starts 13 May 1300)",
               d.year, d.month, d.day);
    }
    EXPECT(ws.gw.town_count == 24, "towns: %u", ws.gw.town_count);
    EXPECT(ws.gw.merchant_count == 37, "merchants: %u", ws.gw.merchant_count);
    EXPECT(ws.gw.offices_count == 64, "offices: %u", ws.gw.offices_count);
    EXPECT(ws.gw.towns == ws.towns_raw && ws.gw.merchants == ws.merchants_raw,
           "packed arrays wired");
    /* the packed town raw keeps the slot byte the loader re-derived */
    EXPECT(ws.towns_raw[3 * GAMEWORLD_TOWN_STRIDE + 0x2c0] == 3,
           "town 3 slot byte in packed raw");

    /* economy views (values pinned by test_worldsave from the stream) */
    EXPECT(ws.econ[0].stock[0] == 36982, "town 0 grain stock: %d",
           ws.econ[0].stock[0]);
    EXPECT(ws.econ[0].thr[0][0] == 14084 && ws.econ[0].thr[0][3] == 84504,
           "town 0 grain thresholds");
    EXPECT(ws.econ[0].specialty == 0xff, "town 0 specialty");
    EXPECT(ws.tmerch[0].gold == 760737, "merchant 0 gold: %d",
           ws.tmerch[0].gold);
    EXPECT(ws.tmerch[1].gold == 801039, "merchant 1 gold: %d",
           ws.tmerch[1].gold);

    /* ships */
    EXPECT(ws.ships.ships_size == 192, "ships: %u", ws.ships.ships_size);
    EXPECT(ws.ships.convoys_size == 32, "convoys: %u", ws.ships.convoys_size);
    {
        const ship_t *lupus = &ws.ships.ships[0];
        EXPECT(lupus->owner == 0 && lupus->town == 0 &&
               lupus->status == SHIP_ST_WAIT,
               "ship 0 owner/town/status %u/%u/%u",
               lupus->owner, lupus->town, lupus->status);
        EXPECT(lupus->load == 21600, "ship 0 load: %u", lupus->load);
        EXPECT(lupus->capacity > 0, "ship 0 capacity");
    }
    for (k = 0; k < ws.ships.ships_size; k++) {
        const ship_t *sp = &ws.ships.ships[k];
        if (sp->status == SHIP_ST_SAILING) {
            EXPECT(sp->town == 0xff, "ship %u at sea town byte", k);
            EXPECT(sp->route == NULL || sp->route->len > 0,
                   "ship %u route shape", k);
        }
    }

    /* ── LIVE TRADE against the loaded economy: 10 barrels of grain in
     * mission-start Edinburgh (2000 internal units; 200/barrel) ── */
    {
        trade_world_t w = worldstate_trade_world(&ws,
                                                 ECON_SELL_SCARCITY_DEFAULT);
        econ_town_t pre = ws.econ[0];    /* copy: pre-trade curve */
        int32_t gold0 = ws.tmerch[0].gold;
        uint32_t load0 = ws.ships.ships[0].load;
        int cost_expect = econ_price_buy(0, &pre, 2000);
        int got;

        EXPECT(ws.ships.ships[0].wares[0] == 0, "ship 0 starts grainless");
        EXPECT(cost_expect == 143, "grain cost (pinned): %d", cost_expect);
        got = trade_op_buy(&w, /*ship*/ 0, /*good*/ 0, /*amount*/ 2000,
                           /*town*/ 0);
        EXPECT(got == 2000, "bought units: %d", got);
        EXPECT(ws.tmerch[0].gold == gold0 - cost_expect,
               "gold after buy: %d (expected %d)",
               ws.tmerch[0].gold, gold0 - cost_expect);
        EXPECT(ws.econ[0].stock[0] == 36982 - 2000, "stock after buy: %d",
               ws.econ[0].stock[0]);
        EXPECT(ws.ships.ships[0].wares[0] == 2000,
               "cargo after buy: %d", ws.ships.ships[0].wares[0]);
        EXPECT(ws.ships.ships[0].load == load0 + 2000,
               "reweighed load: %u", ws.ships.ships[0].load);

        /* sell the 10 barrels back: gold moves by the sell oracle on the
         * POST-buy stock; stock and cargo round-trip exactly */
        {
            econ_town_t mid = ws.econ[0];
            int32_t gold1 = ws.tmerch[0].gold;
            int gain_expect = econ_price_sell(0, &mid, 2000,
                                              ECON_SELL_SCARCITY_DEFAULT);
            EXPECT(gain_expect == 136, "grain sell gain (pinned): %d",
                   gain_expect);
            got = trade_op_sell(&w, 0, 0, 2000, 0);
            EXPECT(got == 2000, "sold units: %d", got);
            EXPECT(ws.tmerch[0].gold == gold1 + gain_expect,
                   "gold after sell: %d (expected %d)",
                   ws.tmerch[0].gold, gold1 + gain_expect);
            EXPECT(ws.econ[0].stock[0] == 36982, "stock round-trip: %d",
                   ws.econ[0].stock[0]);
            EXPECT(ws.ships.ships[0].wares[0] == 0,
                   "cargo round-trip: %d", ws.ships.ships[0].wares[0]);
            EXPECT(ws.ships.ships[0].load == load0,
                   "load round-trip: %u", ws.ships.ships[0].load);
            /* buying then selling at the same market must not profit */
            EXPECT(gain_expect < cost_expect,
                   "no free money: buy %d sell %d",
                   cost_expect, gain_expect);
        }
    }

    /* ── the SAME trade through the OP-QUEUE path (op_make_trade -> op_dispatch)
     *    over the loaded world — the drop-in's actual runtime route
     *    (op_dispatch is the ported slice of FUN_00535760). Proves the transport
     *    composes with the loaded records exactly like the direct handler,
     *    complementing the live 6-opcode cross-check (pm117/pm118). ── */
    {
        trade_world_t w = worldstate_trade_world(&ws, ECON_SELL_SCARCITY_DEFAULT);
        econ_town_t pre = ws.econ[0];       /* copy: pre-buy curve */
        int32_t gold0 = ws.tmerch[0].gold;
        int cost_expect = econ_price_buy(0, &pre, 2000);
        op_t op;
        int got;

        EXPECT(op_is_ported(OP_SHIP_BUY), "ship buy routes to a ported handler");
        EXPECT(ws.ships.ships[0].wares[0] == 0, "ship 0 grainless pre-dispatch");

        op  = op_make_trade(OP_SHIP_BUY, 2000, /*good*/ 0, /*partner=ship*/ 0,
                            /*owner*/ 0, /*town*/ 0);
        got = op_dispatch(&op, &w);
        EXPECT(got == 2000, "op_dispatch bought 2000: %d", got);
        EXPECT(ws.tmerch[0].gold == gold0 - cost_expect,
               "op_dispatch gold: %d (expected %d)",
               ws.tmerch[0].gold, gold0 - cost_expect);
        EXPECT(ws.econ[0].stock[0] == 36982 - 2000,
               "op_dispatch stock: %d", ws.econ[0].stock[0]);
        EXPECT(ws.ships.ships[0].wares[0] == 2000,
               "op_dispatch cargo: %d", ws.ships.ships[0].wares[0]);

        /* round-trip the fixture state back via an op_dispatch sell */
        op  = op_make_trade(OP_SHIP_SELL, 2000, 0, 0, 0, 0);
        got = op_dispatch(&op, &w);
        EXPECT(got == 2000, "op_dispatch sold 2000: %d", got);
        EXPECT(ws.econ[0].stock[0] == 36982,
               "op_dispatch stock round-trip: %d", ws.econ[0].stock[0]);
        EXPECT(ws.ships.ships[0].wares[0] == 0,
               "op_dispatch cargo round-trip: %d", ws.ships.ships[0].wares[0]);
    }

    worldstate_free(&ws);
}

static void test_autosave(void)
{
    size_t len;
    uint8_t *buf = load_member("fixtures/savegame/AUTO.pat", &len);
    worldstate_t ws;

    if (!buf) {
        printf("  (fixtures/savegame/AUTO.pat missing — autosave "
               "worldstate skipped)\n");
        return;
    }
    EXPECT(worldstate_from_pat(&ws, buf, len) == 1,
           "worldstate_from_pat (autosave)");
    free(buf);
    if (!ws.econ) return;
    EXPECT(ws.ver >= 0x82, "autosave ver: %#x", ws.ver);
    EXPECT(ws.gw.town_count > 0 && ws.gw.merchant_count > 0,
           "autosave counts %u/%u", ws.gw.town_count, ws.gw.merchant_count);
    {
        gameworld_date_t d = gameworld_date_from_tick(ws.gw.tick);
        EXPECT(d.year >= 1300 && d.year <= 1500, "autosave year: %u", d.year);
    }
    worldstate_free(&ws);
}

int main(void)
{
    test_mission1();
    test_autosave();
    printf("test_worldstate: %d/%d checks passed\n", total - failures, total);
    return failures ? 1 : 0;
}
