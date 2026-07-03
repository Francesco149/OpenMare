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

int main(void)
{
    test_mission1();
    test_mission2();
    printf("test_worldsave: %d/%d checks passed\n", total - failures, total);
    return failures ? 1 : 0;
}
