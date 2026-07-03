/*
 * test_worldsave.c — the GAME_WORLD save-state deserializer (src/worldsave.c,
 * the FUN_0052fb60 towns/economy-block port). Drives worldsave_gw_read
 * against the real shipped mission saves (`missav\1.pat` + `missav\2.pat`,
 * decompressed in-process via savegame_decompress) and checks:
 *
 *   - the world header scalars (town/merchant counts, office capacity,
 *     the sim tick — which must decode to the mission start year 1300
 *     under the quirk-#60 epoch, tick/93440 = year);
 *   - the slot -> town-id table (gw+0x18) against each record's own id
 *     byte (+0x2c1) — FUN_00527ac0 re-derives the table per town, so a
 *     1:1 match cross-checks both reads; same for the class table (+0x40
 *     vs +0x2c2);
 *   - the per-town walk's stride integrity: 24 (resp. 21) variable-size
 *     records (buildings array + tile grid + node list) with the cursor
 *     landing at the byte-exact block-relative offset, every grid exactly
 *     128x226 (the .town terrain dims), every office chain head < the
 *     sentinel;
 *   - the FUN_00528070 threshold recompute: the structural invariant
 *     T0<T1<T2<T3 for every town x good, plus pinned town-0 grain values
 *     (regression pin of the recompute; not independently retail-verified);
 *   - spot fields byte-checked against the decompressed stream (stock,
 *     specialty, slot byte);
 *   - the defensive truncation paths (every prefix of the block must fail
 *     cleanly, never over-read — run under ASan).
 *
 * The real-fixture blocks skip when the gitignored fixtures are absent
 * (make -C tests fixtures regenerates). Full RE:
 * docs/findings/save-game-format.md.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "savegame.h"
#include "worldsave.h"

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
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) { fclose(f); return NULL; }
    unsigned char *buf = malloc((size_t)n ? (size_t)n : 1);
    size_t got = fread(buf, 1, (size_t)n, f);
    fclose(f);
    if (got != (size_t)n) { free(buf); return NULL; }
    *len_out = (size_t)n;
    return buf;
}

/* decompress a fixture and locate the FUN_0052fb60 block: version dword +
 * the FUN_00549f40 global-state header ladder + the 8 pacing bytes + the
 * (discarded) block-marker dword */
static uint8_t *load_block(const char *rel, size_t *len, unsigned *ver,
                           size_t *block_off)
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
    if (outlen < 0x70) { free(out); return NULL; }
    *ver = (unsigned)(out[2] | (out[3] << 8));
    *block_off = 4 + (*ver < 0x76 ? 0x28 : *ver < 0x7a ? 0x3c : 0x4c) + 8
               + (*ver < 0x5f ? 0 : 4) + 4;
    *len = outlen;
    return out;
}

/* the 24 mission-map towns, in slot order (p3-api TownId): Edinburgh,
 * Scarborough, London, Bruges, Groningen, Cologne, Bremen, Ripen, Hamburg,
 * Luebeck, Rostock, Bergen, Oslo, Aalborg, Malmoe, Stockholm, Visby,
 * Stettin, Gdansk, Torun, Riga, Reval, Ladoga, Novgorod */
static const uint8_t mission1_ids[24] = {
    0x00, 0x02, 0x04, 0x05, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0e, 0x0f, 0x10,
    0x13, 0x14, 0x17, 0x19, 0x1a, 0x1c, 0x1e, 0x1f, 0x23, 0x25, 0x26, 0x27,
};

static void test_mission1(void)
{
    size_t len, off;
    unsigned ver;
    uint8_t *buf = load_block("fixtures/savegame/1.pat", &len, &ver, &off);
    worldsave_t ws;
    const uint8_t *cur = NULL;
    uint32_t i;
    int g, k;

    if (!buf) {
        printf("  (fixtures/savegame/1.pat missing — real-fixture block "
               "skipped; run `make fixtures`)\n");
        return;
    }
    EXPECT(ver == 0x82, "1.pat version: got 0x%x", ver);
    EXPECT(off == 0x60, "block offset: got %#zx", off);

    EXPECT(worldsave_gw_read(&ws, buf + off, buf + len, ver, &cur) == 1,
           "gw_read failed");
    if (!cur) { free(buf); return; }

    /* world header */
    EXPECT(ws_town_count(&ws) == 24, "towns: %u", ws_town_count(&ws));
    EXPECT(ws_merchant_count(&ws) == 37, "merchants: %u", ws_merchant_count(&ws));
    EXPECT(ws_office_capacity(&ws) == 64, "office cap: %u", ws_office_capacity(&ws));
    EXPECT(ws_u16(ws.gw, 0x7e) == 37, "office freelist head: %u", ws_u16(ws.gw, 0x7e));
    EXPECT(ws_tick(&ws) == 121506024u, "tick: %u", ws_tick(&ws));
    EXPECT(ws_tick(&ws) / 93440u == 1300u, "tick year: %u", ws_tick(&ws) / 93440u);

    /* per-town: ids, tables, slots, grids, office heads, threshold shape */
    for (i = 0; i < 24; i++) {
        const ws_town_t *t = &ws.towns[i];
        EXPECT(ws_town_id(t) == mission1_ids[i],
               "town %u id: %02x", i, ws_town_id(t));
        EXPECT(ws.gw[0x18 + i] == ws_town_id(t),
               "town %u slot->id table", i);
        EXPECT(ws.gw[0x40 + i] == t->raw[0x2c2],
               "town %u slot->class table", i);
        EXPECT(t->raw[0x2c0] == i, "town %u slot byte", i);
        EXPECT(ws_i32(t->raw, 0x7a8) == 128 && ws_i32(t->raw, 0x7ac) == 226,
               "town %u grid dims %dx%d", i,
               ws_i32(t->raw, 0x7a8), ws_i32(t->raw, 0x7ac));
        EXPECT(t->grid != NULL, "town %u grid", i);
        EXPECT(ws_town_office_head(t) < 64,
               "town %u office head %#x", i, ws_town_office_head(t));
        /* FUN_00528070 output invariant: strictly ascending bands */
        for (g = 0; g < 20; g++)
            for (k = 0; k < 3; k++)
                EXPECT(ws_town_price_t(t, g, k) < ws_town_price_t(t, g, k + 1),
                       "town %u good %d band %d", i, g, k);
    }

    /* spot fields, byte-checked against the decompressed stream: town 0's
     * storage begins at block+0x10+0xb6 (world header) + 1 (tag byte);
     * stock[0] is the i32 at storage+4 */
    EXPECT(ws_town_stock(&ws.towns[0], 0) == 36982,
           "town 0 grain stock: %d", ws_town_stock(&ws.towns[0], 0));
    EXPECT((int32_t)ws_u32(buf, off + 0x10 + 0xb6 + 1 + 4)
               == ws_town_stock(&ws.towns[0], 0),
           "town 0 stock vs raw stream");
    EXPECT(ws.towns[0].raw[0x6f0] == 0xff, "town 0 specialty: %02x",
           ws.towns[0].raw[0x6f0]);
    EXPECT(ws_town_office_head(&ws.towns[0]) == 0 &&
           ws_town_office_head(&ws.towns[1]) == 1,
           "towns 0/1 office heads");
    EXPECT(ws.towns[0].node_count == 0 && ws.towns[2].node_count == 1 &&
           ws.towns[9].node_count == 2,
           "node counts %u/%u/%u", ws.towns[0].node_count,
           ws.towns[2].node_count, ws.towns[9].node_count);

    /* the FUN_00528070 recompute, pinned (regression pin of the ported
     * derivation, not independently retail-verified): town 0 grain bands */
    EXPECT(ws_town_price_t(&ws.towns[0], 0, 0) == 14084 &&
           ws_town_price_t(&ws.towns[0], 0, 1) == 70420 &&
           ws_town_price_t(&ws.towns[0], 0, 2) == 80420 &&
           ws_town_price_t(&ws.towns[0], 0, 3) == 84504,
           "town 0 grain thresholds %d/%d/%d/%d",
           ws_town_price_t(&ws.towns[0], 0, 0),
           ws_town_price_t(&ws.towns[0], 0, 1),
           ws_town_price_t(&ws.towns[0], 0, 2),
           ws_town_price_t(&ws.towns[0], 0, 3));

    /* === the post-towns blocks (townext / gw70 / offices / merchants /
     * gw blob / slot16 / enodes) === */

    /* offices: exactly as many allocated as the free-list head says, and
     * every town's chain is the identity mapping this mission ships with
     * (office i owned by merchant i in town i) — ties the office records
     * to the town records AND to office.c's directory model */
    {
        unsigned nalloc = 0;
        for (i = 0; i < 64; i++)
            if (ws_u16(ws.offices[i], 0x2c4) != 0xffff) nalloc++;
        EXPECT(nalloc == 37, "offices allocated: %u", nalloc);

        /* every allocated office is reachable through exactly one town's
         * chain, its town byte matches that chain's town, and its owner
         * is a live merchant — the directory invariants office.c's
         * office_find walk relies on */
        {
            uint8_t seen[64] = {0};
            unsigned reach = 0;
            for (i = 0; i < 24; i++) {
                uint16_t idx = ws_town_office_head(&ws.towns[i]);
                unsigned steps = 0;
                while (idx < 64 && steps++ < 64) {
                    EXPECT(!seen[idx], "office %u reached twice", idx);
                    seen[idx] = 1;
                    reach++;
                    EXPECT(ws.offices[idx][0x2c6] == i,
                           "office %u town byte (chain %u)", idx, i);
                    EXPECT(ws_u16(ws.offices[idx], 0x2c4) < 37,
                           "office %u owner", idx);
                    idx = ws_u16(ws.offices[idx], 0x2ca);
                }
            }
            EXPECT(reach == nalloc, "chain coverage: %u of %u", reach, nalloc);
        }
    }

    /* merchants: mission starting golds (byte-loaded from the stream),
     * home town (+0x19) = slot for the AI merchants */
    EXPECT(ws_i32(ws.merchants[0].raw, 0) == 760737,
           "merchant 0 gold: %d", ws_i32(ws.merchants[0].raw, 0));
    EXPECT(ws_i32(ws.merchants[1].raw, 0) == 801039,
           "merchant 1 gold: %d", ws_i32(ws.merchants[1].raw, 0));
    for (i = 0; i < 24; i++)
        EXPECT(ws.merchants[i].raw[0x19] == i, "merchant %u home", i);

    /* townext / slot16 / enodes: empty in mission 1 (the AI-trader
     * objects appear in missions 3/4/5/7 — covered by the full-corpus
     * walk in the RE session; the fixtures here keep the suite lean) */
    for (i = 0; i < 24; i++)
        EXPECT(ws.townext[i].ai_present == 0, "townext %u ai", i);
    EXPECT(ws.enode_count == 0, "enodes: %u", ws.enode_count);

    /* stride integrity: the cursor must land byte-exactly at the 0xAFFE
     * marker dword FUN_00549f40 reads before the next sub-block — the
     * whole-block oracle (every variable-size record upstream) */
    EXPECT((size_t)(cur - buf) == 0xd7674, "cursor: %#zx", (size_t)(cur - buf));
    EXPECT(ws_u32(cur, 0) == 0xaffe, "next-block marker: %#x", ws_u32(cur, 0));

    /* === the SHIPS block (FUN_00504230) chained after its marker === */
    {
        ws_ships_t sh;
        const uint8_t *cur2 = NULL;
        EXPECT(worldsave_ships_read(&sh, &ws, cur + 4, buf + len, &cur2) == 1,
               "ships_read failed");
        if (cur2) {
            unsigned live = 0, k;
            EXPECT(sh.ver == 0x82, "ships block ver: %#x", sh.ver);
            EXPECT(ws_u16(sh.img, 0xf4) == 192, "ship count: %u",
                   ws_u16(sh.img, 0xf4));
            EXPECT(ws_u16(sh.img, 0xf6) == 32, "convoy count: %u",
                   ws_u16(sh.img, 0xf6));
            EXPECT(ws_u16(sh.img, 0xf2) == 64, "siderec count: %u",
                   ws_u16(sh.img, 0xf2));
            /* ship 0 "Lupus": in port (state 1) in town 0, a hulk-class
             * type-2 with the reweighed load byte-checked */
            EXPECT(ws_u16(sh.ships[0].raw, 0x134) == 1, "ship 0 state");
            EXPECT(sh.ships[0].raw[0x00] == 0, "ship 0 owner");
            EXPECT(sh.ships[0].raw[0x39] == 0, "ship 0 town");
            EXPECT(memcmp(sh.ships[0].raw + 0x160, "Lupus", 6) == 0,
                   "ship 0 name");
            EXPECT(ws_i32(sh.ships[0].raw, 0x118) == 21600,
                   "ship 0 load: %d", ws_i32(sh.ships[0].raw, 0x118));
            /* at-sea ships have town 0xff; every live state <= 0x16 */
            for (k = 0; k < 192; k++) {
                uint16_t st = ws_u16(sh.ships[k].raw, 0x134);
                if (st <= 0x16) {
                    live++;
                    if (st == 0xf)
                        EXPECT(sh.ships[k].raw[0x39] == 0xff,
                               "ship %u at-sea town", k);
                }
            }
            EXPECT(live > 100, "live ships: %u", live);
            /* every merchant's recomputed ship count (merchant+0x47c —
             * the quirk-#92 derived field) is 4 at mission start */
            for (k = 0; k < 24; k++)
                EXPECT(ws_i32(ws.merchants[k].raw, 0x47c) == 4,
                       "merchant %u ship count: %d", k,
                       ws_i32(ws.merchants[k].raw, 0x47c));
            /* the whole-block oracle again */
            EXPECT((size_t)(cur2 - buf) == 0xe477e,
                   "ships cursor: %#zx", (size_t)(cur2 - buf));
            EXPECT(ws_u32(cur2, 0) == 0xaffe, "marker after ships: %#x",
                   ws_u32(cur2, 0));
            worldsave_ships_free(&sh);

            /* === the pending-operations block (FUN_004d6350) + block 4
             * (FUN_004d4bc0), chained after their markers === */
            if (cur2) {
                ws_pendops_t po;
                ws_blk4_t b4;
                const uint8_t *cur3 = NULL, *cur4 = NULL;
                EXPECT(worldsave_pendops_read(&po, cur2 + 4, buf + len,
                                              &cur3) == 1, "pendops_read");
                if (cur3) {
                    unsigned nb = 0;
                    EXPECT(po.ver == 5, "pendops ver: %u", po.ver);
                    EXPECT(ws_u16(po.img, 0x6) == 200, "pendops count: %u",
                           ws_u16(po.img, 0x6));
                    /* mission 1 carries live 0x71 ops with sized blobs */
                    for (k = 0; k < 200; k++)
                        if (po.ops[k].raw[4] == 0x71 && po.ops[k].blob_len)
                            nb++;
                    EXPECT(nb > 10, "0x71 op blobs: %u", nb);
                    EXPECT((size_t)(cur3 - buf) == 0xe718a,
                           "pendops cursor: %#zx", (size_t)(cur3 - buf));
                    EXPECT(ws_u32(cur3, 0) == 0xaffe, "marker after pendops");
                    EXPECT(worldsave_blk4_read(&b4, cur3 + 4, buf + len,
                                               &cur4) == 1, "blk4_read");
                    if (cur4) {
                        ws_timerops_t to;
                        const uint8_t *cur5 = NULL;
                        EXPECT(ws_u16(b4.img, 2) == 0, "blk4 count: %u",
                               ws_u16(b4.img, 2));
                        EXPECT(ws_u32(cur4, 0) == 0xaffe, "marker after blk4");

                        /* the timer-wheel block: 256 slots in mission 1,
                         * 73 opcode-0x1b entries carrying waypoint blobs */
                        EXPECT(worldsave_timerops_read(&to, cur4 + 4,
                                                       buf + len, &cur5) == 1,
                               "timerops_read");
                        if (cur5) {
                            unsigned o1b = 0;
                            EXPECT(ws_u16(to.img, 0xc) == 256,
                                   "timerops count: %u", ws_u16(to.img, 0xc));
                            for (k = 0; k < 256; k++)
                                if ((int16_t)ws_u16(to.recs[k].raw, 6) == 0x1b) {
                                    o1b++;
                                    EXPECT(to.recs[k].blob_len ==
                                           (uint32_t)ws_u16(to.recs[k].raw, 0x12) * 4,
                                           "op %u waypoint blob", k);
                                }
                            EXPECT(o1b == 73, "0x1b ops: %u", o1b);
                            EXPECT((size_t)(cur5 - buf) == 0xe92c0,
                                   "timerops cursor: %#zx", (size_t)(cur5 - buf));
                            EXPECT(ws_u32(cur5, 0) == 0xaffe,
                                   "marker after timerops");

                            /* the AI-player block: EMPTY in mission 1
                             * (count 0, no registrations) — 1 count byte
                             * + the u32 tail count. sh is freed by now;
                             * NULL only skips the derived classify. */
                            if (cur5) {
                                ws_aiplayers_t aip;
                                const uint8_t *cur6 = NULL;
                                EXPECT(worldsave_aiplayers_read(&aip, NULL,
                                           cur5 + 4, buf + len, ver,
                                           &cur6) == 1, "aiplayers_read");
                                if (cur6) {
                                    EXPECT(ws_aip_count(&aip) == 0,
                                           "ai players: %u", ws_aip_count(&aip));
                                    EXPECT(aip.reg_count == 0, "ai regs: %u",
                                           aip.reg_count);
                                    EXPECT((size_t)(cur6 - buf) == 0xe92c9,
                                           "aiplayers cursor: %#zx",
                                           (size_t)(cur6 - buf));
                                    EXPECT(ws_u32(cur6, 0) == 0xaffe,
                                           "marker after aiplayers");

                                    /* the NAMES block — the LAST one:
                                     * after it only the final discarded
                                     * 0xAFFE dword remains, closing the
                                     * whole .pat main state */
                                    {
                                        ws_names_t nm;
                                        const uint8_t *cur7 = NULL;
                                        EXPECT(worldsave_names_read(&nm,
                                                   cur6 + 4, buf + len,
                                                   &cur7) == 1, "names_read");
                                        if (cur7) {
                                            EXPECT(nm.list_count[0] == 20 &&
                                                   nm.list_count[1] == 20 &&
                                                   nm.list_count[2] == 20,
                                                   "name lists %u/%u/%u",
                                                   nm.list_count[0],
                                                   nm.list_count[1],
                                                   nm.list_count[2]);
                                            EXPECT(nm.extra_count == 0 &&
                                                   nm.pool_size == 0,
                                                   "extra names");
                                            EXPECT((size_t)(cur7 - buf)
                                                       == 0xe9458,
                                                   "names cursor: %#zx",
                                                   (size_t)(cur7 - buf));
                                            EXPECT(ws_u32(cur7, 0) == 0xaffe,
                                                   "final marker");
                                            EXPECT(cur7 + 4 == buf + len,
                                                   ".pat fully consumed");
                                            worldsave_names_free(&nm);
                                        }
                                    }
                                    worldsave_aiplayers_free(&aip);
                                }
                            }
                            worldsave_timerops_free(&to);
                        }
                        worldsave_blk4_free(&b4);
                    }
                    worldsave_pendops_free(&po);
                }
            }
        }
    }

    worldsave_free(&ws);

    /* defensive truncation: every failing prefix must return 0 cleanly
     * (sampled stride keeps the quadratic walk fast; ASan guards reads) */
    {
        size_t cut;
        int all_clean = 1;
        for (cut = 0; cut < 0xd000; cut += 61) {
            worldsave_t w2;
            const uint8_t *c2 = (const uint8_t *)0x1;
            if (worldsave_gw_read(&w2, buf + off, buf + off + cut, ver, &c2)) {
                all_clean = 0;      /* a truncated block must never parse */
                worldsave_free(&w2);
            } else if (c2 != NULL) {
                all_clean = 0;
            }
        }
        EXPECT(all_clean, "truncation paths");
    }

    free(buf);
}

static void test_mission2(void)
{
    size_t len, off;
    unsigned ver;
    uint8_t *buf = load_block("fixtures/savegame/2.pat", &len, &ver, &off);
    worldsave_t ws;
    const uint8_t *cur = NULL;
    uint32_t i;

    if (!buf) {
        printf("  (fixtures/savegame/2.pat missing — real-fixture block "
               "skipped; run `make fixtures`)\n");
        return;
    }
    EXPECT(ver == 0x82, "2.pat version: got 0x%x", ver);
    EXPECT(worldsave_gw_read(&ws, buf + off, buf + len, ver, &cur) == 1,
           "gw_read failed");
    if (!cur) { free(buf); return; }

    /* mission 2 is a 21-town map — different count exercises the stride */
    EXPECT(ws_town_count(&ws) == 21, "towns: %u", ws_town_count(&ws));
    EXPECT(ws_merchant_count(&ws) == 34, "merchants: %u", ws_merchant_count(&ws));
    for (i = 0; i < 21; i++) {
        const ws_town_t *t = &ws.towns[i];
        EXPECT(ws.gw[0x18 + i] == ws_town_id(t), "town %u slot->id", i);
        EXPECT(t->raw[0x2c0] == i, "town %u slot byte", i);
        EXPECT(t->grid != NULL, "town %u grid", i);
        if (i + 1 < 21)
            EXPECT(ws_town_id(t) < ws_town_id(&ws.towns[i + 1]),
                   "town ids ascending at %u", i);
    }
    EXPECT((size_t)(cur - buf) == 0xbd9f0, "cursor: %#zx", (size_t)(cur - buf));
    EXPECT(ws_u32(cur, 0) == 0xaffe, "next-block marker: %#x", ws_u32(cur, 0));

    /* offices: 21-town identity chains again, 34 allocated */
    {
        unsigned nalloc = 0;
        for (i = 0; i < ws_office_capacity(&ws); i++)
            if (ws_u16(ws.offices[i], 0x2c4) != 0xffff) nalloc++;
        EXPECT(nalloc == 34, "offices allocated: %u", nalloc);
    }
    EXPECT(ws_i32(ws.merchants[0].raw, 0) == 741475,
           "merchant 0 gold: %d", ws_i32(ws.merchants[0].raw, 0));

    worldsave_free(&ws);
    free(buf);
}

/*
 * Mission 7 is the only shipped fixture with BOTH a live AI player and a
 * populated manager registration table (mission 6 / tutorial 4 carry a
 * player but no registrations): one class-0 pirate controller with two
 * chain-1 units (the pirate ships 103 "Herr der Winde" / 144 "Santa
 * Maria", owner 0xff) and one chain-2 unit (the captured prize 137
 * "Grote Marie", owner = merchant 32), plus the symmetric pirate<->prey
 * ship links (96/98 <-> 136, flag 0xf5). The armament-classify path with
 * a non-zero result was cross-checked against mission 6 (units 0/1 -> 1)
 * in the RE session; mission 7's ships all weigh to 0.
 */
static void test_mission7(void)
{
    size_t len, off;
    unsigned ver;
    uint8_t *buf = load_block("fixtures/savegame/7.pat", &len, &ver, &off);
    worldsave_t ws;
    ws_ships_t sh;
    ws_pendops_t po;
    ws_blk4_t b4;
    ws_timerops_t to;
    ws_aiplayers_t aip;
    const uint8_t *c1 = NULL, *c2 = NULL, *c3 = NULL, *c4 = NULL,
                  *c5 = NULL, *c6 = NULL;

    if (!buf) {
        printf("  (fixtures/savegame/7.pat missing — real-fixture block "
               "skipped; run `make fixtures`)\n");
        return;
    }
    EXPECT(ver == 0x82, "7.pat version: got 0x%x", ver);
    if (!worldsave_gw_read(&ws, buf + off, buf + len, ver, &c1) ||
        !worldsave_ships_read(&sh, &ws, c1 + 4, buf + len, &c2) ||
        !worldsave_pendops_read(&po, c2 + 4, buf + len, &c3) ||
        !worldsave_blk4_read(&b4, c3 + 4, buf + len, &c4) ||
        !worldsave_timerops_read(&to, c4 + 4, buf + len, &c5)) {
        EXPECT(0, "mission 7 pre-chain failed");
        free(buf);
        return;
    }

    EXPECT(worldsave_aiplayers_read(&aip, &sh, c5 + 4, buf + len, ver,
                                    &c6) == 1, "aiplayers_read");
    if (c6) {
        EXPECT(ws_aip_count(&aip) == 1, "players: %u", ws_aip_count(&aip));
        {
            const ws_aiplayer_t *p = &aip.players[0];
            EXPECT(p->is_ai == 0, "player class");
            EXPECT(ws_u16(p->raw, 0x658) == 2 && ws_u16(p->raw, 0x65a) == 1,
                   "chain counts %u/%u",
                   ws_u16(p->raw, 0x658), ws_u16(p->raw, 0x65a));
            EXPECT(ws_aip_nall(p) == 3, "n_all: %u", ws_aip_nall(p));
            EXPECT(ws_u16(p->raw, 0x10) == 0 && ws_u16(p->raw, 0x65c) == 2,
                   "chain heads %#x/%#x",
                   ws_u16(p->raw, 0x10), ws_u16(p->raw, 0x65c));
            /* chain 1: units 0 -> 1 (pirate ships), chain 2: unit 2 (the
             * prize); next table threads 0->1->end */
            EXPECT(p->units[0].present && p->units[1].present &&
                   p->units[2].present, "units present");
            EXPECT(p->next[0] == 1 && p->next[1] == 0xffff &&
                   p->next[2] == 0xffff, "next table %#x/%#x/%#x",
                   p->next[0], p->next[1], p->next[2]);
            EXPECT(ws_aiunit_ship(&p->units[0]) == 103 &&
                   ws_aiunit_ship(&p->units[1]) == 144 &&
                   ws_aiunit_ship(&p->units[2]) == 137,
                   "unit ships %u/%u/%u",
                   ws_aiunit_ship(&p->units[0]),
                   ws_aiunit_ship(&p->units[1]),
                   ws_aiunit_ship(&p->units[2]));
            /* the controlled ships in the SHIPS block: pirates are
             * ownerless (0xff), the prize is merchant 32's */
            EXPECT(sh.ships[103].raw[0] == 0xff && sh.ships[144].raw[0] == 0xff,
                   "pirate ship owners");
            EXPECT(sh.ships[137].raw[0] == 32, "prize owner: %u",
                   sh.ships[137].raw[0]);
            EXPECT(memcmp(sh.ships[103].raw + 0x160, "Herr der Winde", 15) == 0,
                   "pirate flagship name");
            /* ctor/epilogue-derived unit fields */
            EXPECT(ws_u16(p->units[0].raw, 0x138) == 0 &&
                   ws_u16(p->units[2].raw, 0x138) == 2, "unit id bytes");
            EXPECT(p->units[0].raw[0x148] == p->units[0].raw[0x26],
                   "unit 0 +0x148 mirror");
        }
        /* the manager registration table: the four symmetric
         * pirate<->prey ship links, flag 0xf5, capacity 100-granular */
        EXPECT(aip.reg_count == 200, "reg capacity: %u", aip.reg_count);
        EXPECT(aip.regs[96].count == 1 && aip.regs[96].e[0].value == 136 &&
               aip.regs[96].e[0].flag == 0xf5, "reg 96");
        EXPECT(aip.regs[98].count == 1 && aip.regs[98].e[0].value == 136,
               "reg 98");
        EXPECT(aip.regs[136].count == 2 &&
               aip.regs[136].e[0].value == 98 &&
               aip.regs[136].e[1].value == 96, "reg 136");
        /* the whole-block oracle */
        EXPECT((size_t)(c6 - buf) == 0xf66dc, "aiplayers cursor: %#zx",
               (size_t)(c6 - buf));
        EXPECT(ws_u32(c6, 0) == 0xaffe, "marker after aiplayers: %#x",
               ws_u32(c6, 0));

        /* the NAMES block: mission 7 christens one extra ship
         * ("Seegurke") on top of the full 20/20/20 custom lists; the
         * block ends the .pat (final 0xAFFE = the buffer's last dword) */
        {
            ws_names_t nm;
            const uint8_t *c7 = NULL;
            EXPECT(worldsave_names_read(&nm, c6 + 4, buf + len, &c7) == 1,
                   "names_read");
            if (c7) {
                EXPECT(nm.list_count[0] == 20 && nm.list_count[1] == 20 &&
                       nm.list_count[2] == 20, "name lists %u/%u/%u",
                       nm.list_count[0], nm.list_count[1], nm.list_count[2]);
                EXPECT(nm.extra_count == 1 && nm.pool_size == 9,
                       "extras %u/%u", nm.extra_count, nm.pool_size);
                EXPECT(nm.pool && memcmp(nm.pool, "Seegurke", 9) == 0,
                       "christened name");
                EXPECT(nm.offsets[0] == 0 && nm.offsets[1] == 9,
                       "offsets rebuild");
                EXPECT((size_t)(c7 - buf) == 0xf6874,
                       "names cursor: %#zx", (size_t)(c7 - buf));
                EXPECT(ws_u32(c7, 0) == 0xaffe, "final marker");
                EXPECT(c7 + 4 == buf + len, ".pat fully consumed");

                /* defensive truncation across the names block */
                {
                    size_t blocklen = (size_t)(c7 - (c6 + 4)), cut;
                    int all_clean = 1;
                    for (cut = 0; cut < blocklen; cut += 3) {
                        ws_names_t n2;
                        const uint8_t *e2 = (const uint8_t *)0x1;
                        if (worldsave_names_read(&n2, c6 + 4, c6 + 4 + cut,
                                                 &e2)) {
                            all_clean = 0;
                            worldsave_names_free(&n2);
                        } else if (e2 != NULL) {
                            all_clean = 0;
                        }
                    }
                    EXPECT(all_clean, "names truncation paths");
                }
                worldsave_names_free(&nm);
            }
        }
        worldsave_aiplayers_free(&aip);
    }

    /* defensive truncation across the AI block (sampled; ASan guards) */
    {
        size_t blocklen = (size_t)(c6 - (c5 + 4)), cut;
        int all_clean = 1;
        for (cut = 0; cut < blocklen; cut += 7) {
            ws_aiplayers_t a2;
            const uint8_t *e2 = (const uint8_t *)0x1;
            if (worldsave_aiplayers_read(&a2, &sh, c5 + 4, c5 + 4 + cut,
                                         ver, &e2)) {
                all_clean = 0;
                worldsave_aiplayers_free(&a2);
            } else if (e2 != NULL) {
                all_clean = 0;
            }
        }
        EXPECT(all_clean, "aiplayers truncation paths");
    }

    worldsave_timerops_free(&to);
    worldsave_blk4_free(&b4);
    worldsave_pendops_free(&po);
    worldsave_ships_free(&sh);
    worldsave_free(&ws);
    free(buf);
}

/* decompress a raw .pst member (no .pat-style block offsets) */
static uint8_t *load_pst(const char *rel, size_t *len)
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

/*
 * The .pst second half. Two fixtures, two paths:
 *   - Tut0.pst (shipped, version 8): the legacy path — retail RESETS the
 *     singleton and ignores the payload;
 *   - AUTO.pst (the retail 1.51 autosave, version 0xb — optional, copied
 *     from the live GOG install by `make fixtures`): the full walk.
 *     Content-agnostic assertions only (an autosave changes whenever
 *     retail runs): parse + the 0xAFFEAFFE final-marker landing + small
 *     trailing slack + a sampled ASan truncation sweep.
 */
static void test_pst(void)
{
    size_t len;
    uint8_t *buf = load_pst("fixtures/savegame/Tut0.pst", &len);
    ws_pst_t ps;
    const uint8_t *cur = NULL;

    if (!buf) {
        printf("  (fixtures/savegame/Tut0.pst missing — pst legacy block "
               "skipped; run `make fixtures`)\n");
    } else {
        EXPECT(worldsave_pst_read(&ps, buf, buf + len, &cur) == 1,
               "pst_read (legacy)");
        if (cur) {
            EXPECT(ps.ver == 8, "Tut0.pst version: %#x", ps.ver);
            EXPECT(ws_pst_count(&ps) == 0 && ps.recs == NULL,
                   "legacy reset is empty");
            EXPECT(cur == buf + 4, "legacy cursor");
            worldsave_pst_free(&ps);
        }
        free(buf);
    }

    buf = load_pst("fixtures/savegame/AUTO.pst", &len);
    if (!buf) {
        printf("  (fixtures/savegame/AUTO.pst missing — v0xb pst block "
               "skipped; needs a retail autosave, see tests/Makefile)\n");
        return;
    }
    cur = NULL;
    EXPECT(worldsave_pst_read(&ps, buf, buf + len, &cur) == 1,
           "pst_read (v0xb)");
    if (cur) {
        EXPECT(ps.ver == 0xb, "AUTO.pst version: %#x", ps.ver);
        EXPECT(ws_u32(cur - 4, 0) == 0xaffeaffe, "final marker: %#x",
               ws_u32(cur - 4, 0));
        EXPECT((size_t)(buf + len - cur) < 8, "trailing slack: %zu",
               (size_t)(buf + len - cur));
        /* every segment entry blob loaded; per-record slot walk held
         * (ASan guards the strides) */
        {
            int l;
            unsigned s;
            for (l = 0; l < 4; l++)
                for (s = 0; s < ps.seg_count[l]; s++)
                    EXPECT(ps.lists[l][s].count == 0 ||
                           ps.lists[l][s].recs != NULL,
                           "list %d seg %u blob", l, s);
        }
        worldsave_pst_free(&ps);

        /* sampled truncation sweep */
        {
            size_t cut;
            int all_clean = 1;
            for (cut = 0; cut < len; cut += 4099) {
                ws_pst_t p2;
                const uint8_t *e2 = (const uint8_t *)0x1;
                if (worldsave_pst_read(&p2, buf, buf + cut, &e2)) {
                    /* a truncated buffer may still parse when the cut
                     * lands beyond the final marker — only flag parses
                     * that claim to consume more than we gave */
                    if (e2 == NULL || e2 > buf + cut) all_clean = 0;
                    worldsave_pst_free(&p2);
                } else if (e2 != NULL) {
                    all_clean = 0;
                }
            }
            EXPECT(all_clean, "pst truncation paths");
        }
    }
    free(buf);
}

/*
 * The retail 1.51 autosave .pat (optional fixture, like AUTO.pst): the
 * only version-0x85 source — retail WRITES 0x85, above every shipped
 * mission's 0x82, so this exercises the >0x82 side of every version
 * gate. Content-agnostic: chain all seven blocks and require the final
 * 0xAFFE to be the buffer's last dword (the zero-trailing-slack
 * invariant), letting record counts float.
 */
static void test_autosave_pat(void)
{
    size_t len, off;
    unsigned ver;
    uint8_t *buf = load_block("fixtures/savegame/AUTO.pat", &len, &ver, &off);
    worldsave_t ws;
    ws_ships_t sh;
    ws_pendops_t po;
    ws_blk4_t b4;
    ws_timerops_t to;
    ws_aiplayers_t aip;
    ws_names_t nm;
    const uint8_t *c1 = NULL, *c2 = NULL, *c3 = NULL, *c4 = NULL,
                  *c5 = NULL, *c6 = NULL, *c7 = NULL;

    if (!buf) {
        printf("  (fixtures/savegame/AUTO.pat missing — retail-autosave "
               "chain skipped; needs a retail autosave, see tests/Makefile)\n");
        return;
    }
    EXPECT(ver >= 0x82, "AUTO.pat version: %#x", ver);
    if (!worldsave_gw_read(&ws, buf + off, buf + len, ver, &c1)) {
        EXPECT(0, "autosave gw_read failed");
        free(buf);
        return;
    }
    EXPECT(ws_u32(c1, 0) == 0xaffe, "autosave marker after gw");
    if (worldsave_ships_read(&sh, &ws, c1 + 4, buf + len, &c2)) {
        EXPECT(ws_u32(c2, 0) == 0xaffe, "autosave marker after ships");
        if (worldsave_pendops_read(&po, c2 + 4, buf + len, &c3) &&
            worldsave_blk4_read(&b4, c3 + 4, buf + len, &c4) &&
            worldsave_timerops_read(&to, c4 + 4, buf + len, &c5)) {
            EXPECT(ws_u32(c5, 0) == 0xaffe, "autosave marker after timerops");
            if (worldsave_aiplayers_read(&aip, &sh, c5 + 4, buf + len, ver,
                                         &c6)) {
                EXPECT(ws_u32(c6, 0) == 0xaffe,
                       "autosave marker after aiplayers");
                if (worldsave_names_read(&nm, c6 + 4, buf + len, &c7)) {
                    EXPECT(ws_u32(c7, 0) == 0xaffe, "autosave final marker");
                    EXPECT(c7 + 4 == buf + len,
                           "autosave .pat fully consumed (%ld short)",
                           (long)(buf + len - (c7 + 4)));
                    worldsave_names_free(&nm);
                } else {
                    EXPECT(0, "autosave names_read failed");
                }
                worldsave_aiplayers_free(&aip);
            } else {
                EXPECT(0, "autosave aiplayers_read failed");
            }
            worldsave_timerops_free(&to);
            worldsave_blk4_free(&b4);
            worldsave_pendops_free(&po);
        } else {
            EXPECT(0, "autosave mid-chain failed");
        }
        worldsave_ships_free(&sh);
    } else {
        EXPECT(0, "autosave ships_read failed");
    }
    worldsave_free(&ws);
    free(buf);
}

int main(void)
{
    test_mission1();
    test_mission2();
    test_mission7();
    test_pst();
    test_autosave_pat();
    printf("test_worldsave: %d/%d checks passed\n", total - failures, total);
    return failures ? 1 : 0;
}
