/*
 * test_mtrack.c — the daily merchant office-presence tracker
 * (src/mtrack.c = FUN_00535450 + FUN_00535630).
 *
 * Two layers (as test_econ_tick.c):
 *   1. SYNTHETIC — tiny hand-built town/office/merchant records + a known
 *      distance matrix; every sub-behavior (history refresh + bit-sanitize,
 *      the matrix accessor, the saturation pass, slot aging + office-zeroing,
 *      inactive release, free-slot assignment) asserted against an
 *      independent recomputation.
 *   2. REAL FIXTURE — the shipped missav\1.pat loaded through the full
 *      worldstate chain; a few daily passes over the LOADED tracker state,
 *      cross-checked: Part 1's history matches town+0x2c8 for every town, and
 *      every tracked merchant's buffer reads 0 exactly at the towns where it
 *      has an office (walked independently) and > 0 elsewhere. Skips when the
 *      gitignored fixture is absent.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "mtrack.h"
#include "worldtick.h"
#include "savegame.h"
#include "worldstate.h"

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

static uint32_t gu32(const uint8_t *p, unsigned o){ uint32_t v; memcpy(&v,p+o,4); return v; }
static uint16_t gu16(const uint8_t *p, unsigned o){ uint16_t v; memcpy(&v,p+o,2); return v; }
static void     su32(uint8_t *p, unsigned o, uint32_t v){ memcpy(p+o,&v,4); }
static void     su16(uint8_t *p, unsigned o, uint16_t v){ memcpy(p+o,&v,2); }

/* build a minimal gw with nt towns / no offices / nm merchants (all calloc'd:
 * merchants active by default = u16@8 == 0, offices chained by the caller) */
static void mini_world(gameworld_t *gw, uint8_t **towns, uint8_t **offices,
                       uint8_t **merch, unsigned nt, unsigned no, unsigned nm)
{
    free(*towns); free(*offices); free(*merch);
    memset(gw, 0, sizeof *gw);
    *towns   = calloc(nt ? nt : 1, GAMEWORLD_TOWN_STRIDE);
    *offices = calloc(no ? no : 1, GAMEWORLD_OFFICE_STRIDE);
    *merch   = calloc(nm ? nm : 1, GAMEWORLD_MERCHANT_STRIDE);
    gw->towns = *towns; gw->offices = *offices; gw->merchants = *merch;
    gw->town_count = nt; gw->offices_count = (uint16_t)no;
    gw->merchant_count = (uint16_t)nm;
}

/* ====================== synthetic sub-behavior tests =================== */

static void test_dist(void)
{
    uint8_t m[9];
    for (int i = 0; i < 9; i++) m[i] = (uint8_t)(0x10 + i);   /* row-major 3x3 */

    EXPECT(mtrack_dist(m, 3, 0, 0) == 0x10, "dist[0][0]");
    EXPECT(mtrack_dist(m, 3, 1, 2) == 0x10 + (1*3+2), "dist[1][2] row-major");
    EXPECT(mtrack_dist(m, 3, 2, 2) == 0x10 + 8, "dist[2][2]");
    EXPECT(mtrack_dist(m, 3, 3, 0) == 0xff, "a out of range -> 0xff");
    EXPECT(mtrack_dist(m, 3, 0, 3) == 0xff, "b out of range -> 0xff");
    EXPECT(mtrack_dist(NULL, 3, 0, 0) == 0xff, "NULL matrix -> 0xff");
}

static void test_saturate(void)
{
    /* (a) clamp only: no zero cell => no propagation, both clamped to 15 */
    {
        uint8_t buf[2] = { 30, 30 };
        uint8_t m[4] = { 0,0,0,0 };
        mtrack_saturate(m, 2, buf);
        EXPECT(buf[0] == 15 && buf[1] == 15, "clamp: >15 -> 15 (got %u,%u)", buf[0], buf[1]);
    }
    /* (b) propagation from a presence cell (town 0). dist[0][*] = {0,0x1f,0x2f}
     *     -> decayed {1,2,3}; buf {0,100,100} -> {0,2,3}. */
    {
        uint8_t buf[3] = { 0, 100, 100 };
        uint8_t m[9]   = { 0, 0x1f, 0x2f,  0,0,0,  0,0,0 };
        mtrack_saturate(m, 3, buf);
        EXPECT(buf[0] == 0, "presence cell stays 0");
        EXPECT(buf[1] == 2, "buf[1] pulled to (0x1f>>4)+1 = 2 (got %u)", buf[1]);
        EXPECT(buf[2] == 3, "buf[2] pulled to (0x2f>>4)+1 = 3 (got %u)", buf[2]);
    }
    /* (c) NULL matrix: dist == 0xff -> decayed 16 never wins; the aged town is
     *     only clamped to 15. buf {0,100} -> {0,15}. */
    {
        uint8_t buf[2] = { 0, 100 };
        mtrack_saturate(NULL, 2, buf);
        EXPECT(buf[0] == 0 && buf[1] == 15,
               "NULL matrix: 16 loses, clamp to 15 (got %u,%u)", buf[0], buf[1]);
    }
}

static void test_history(void)
{
    gameworld_t gw; uint8_t *towns = NULL, *offices = NULL, *merch = NULL;
    mtrack_t *mt = calloc(1, sizeof *mt);
    mini_world(&gw, &towns, &offices, &merch, 2, 0, 0);

    /* town 0: 0x220000 — (v & 0x7c0000)=0x200000 < 0x600000, NOT sanitized.
     * town 1: 0x620000 — (v & 0x7c0000)=0x600000 >= 0x600000, bit 0x20000
     *         cleared -> 0x600000. */
    su32(towns + 0*GAMEWORLD_TOWN_STRIDE, 0x2c8, 0x220000);
    su32(towns + 1*GAMEWORLD_TOWN_STRIDE, 0x2c8, 0x620000);

    uint32_t tick = 0x500;                       /* day = (0x500>>8)&0xf = 5 */
    unsigned day = 5;
    mtrack_daily(&gw, mt, tick);

    EXPECT(gu32(mt->history, 0*MTRACK_HIST_ROW + day*4) == 0x220000,
           "town0 history unsanitized (got %#x)",
           gu32(mt->history, 0*MTRACK_HIST_ROW + day*4));
    EXPECT(gu32(mt->history, 1*MTRACK_HIST_ROW + day*4) == 0x600000,
           "town1 history sanitized (bit 0x20000 cleared) (got %#x)",
           gu32(mt->history, 1*MTRACK_HIST_ROW + day*4));
    /* a different day slot is untouched */
    EXPECT(gu32(mt->history, 1*MTRACK_HIST_ROW + 6*4) == 0, "other day slot untouched");

    mtrack_free(mt); free(mt);
    free(towns); free(offices); free(merch);
}

static void test_slot_aging(void)
{
    gameworld_t gw; uint8_t *towns = NULL, *offices = NULL, *merch = NULL;
    mtrack_t *mt = calloc(1, sizeof *mt);
    mini_world(&gw, &towns, &offices, &merch, 3, 1, 1);

    /* merchant 0 active (u16@8 == 0 by calloc), one office in town 1 */
    su16(merch, 0xc, 0);                          /* first office index = 0 */
    offices[0x2c6] = 1;                           /* office 0 is in town 1 */
    su16(offices, 0x2c8, 0xffff);                 /* end of merchant office chain */

    /* track merchant 0 in slot 0, pre-seed its buffer with 5s (NULL matrix) */
    mt->slot_index[0] = 0;
    for (int i = 1; i < 8; i++) mt->slot_index[i] = 0xff;
    memset(mt->slot_buf[0], 5, MTRACK_SLOT_BUF);

    mtrack_daily(&gw, mt, 0);

    /* aging: towns 0,2 5->6; town 1 (office present) zeroed. saturate (NULL
     * matrix) leaves the non-zero towns unchanged (16 never wins, none >15). */
    EXPECT(mt->slot_buf[0][0] == 6, "town0 aged 5->6 (got %u)", mt->slot_buf[0][0]);
    EXPECT(mt->slot_buf[0][1] == 0, "town1 zeroed (office present) (got %u)", mt->slot_buf[0][1]);
    EXPECT(mt->slot_buf[0][2] == 6, "town2 aged 5->6 (got %u)", mt->slot_buf[0][2]);
    EXPECT(mt->slot_index[0] == 0, "slot 0 still tracks merchant 0");

    mtrack_free(mt); free(mt);
    free(towns); free(offices); free(merch);
}

static void test_inactive_release(void)
{
    gameworld_t gw; uint8_t *towns = NULL, *offices = NULL, *merch = NULL;
    mtrack_t *mt = calloc(1, sizeof *mt);
    mini_world(&gw, &towns, &offices, &merch, 1, 0, 1);

    su16(merch, 8, 1);                            /* merchant 0 INACTIVE */
    mt->slot_index[0] = 0;                        /* but tracked in slot 0 */
    for (int i = 1; i < 8; i++) mt->slot_index[i] = 0xff;

    mtrack_daily(&gw, mt, 0);

    EXPECT(mt->slot_index[0] == 0xff, "inactive merchant released the slot");

    mtrack_free(mt); free(mt);
    free(towns); free(offices); free(merch);
}

static void test_final_pass(void)
{
    gameworld_t gw; uint8_t *towns = NULL, *offices = NULL, *merch = NULL;
    mtrack_t *mt = calloc(1, sizeof *mt);
    /* 3 merchants, all active; town_count 0 so only the assignment runs */
    mini_world(&gw, &towns, &offices, &merch, 0, 0, 3);

    /* merchant 1 already tracked in slot 0; slots 1..7 free */
    mt->slot_index[0] = 1;
    for (int i = 1; i < 8; i++) mt->slot_index[i] = 0xff;

    mtrack_daily(&gw, mt, 0);

    /* merchant 0 -> first free slot (slot 1, NOT slot 0); merchant 1 already
     * tracked (slot 0 kept); merchant 2 -> slot 2. New slots seeded to 0x0f. */
    EXPECT(mt->slot_index[0] == 1, "already-tracked merchant 1 kept in slot 0");
    EXPECT(mt->slot_index[1] == 0, "merchant 0 took the first FREE slot (1)");
    EXPECT(mt->slot_index[2] == 2, "merchant 2 took slot 2");
    EXPECT(mt->slot_index[3] == 0xff, "slot 3 still free");
    EXPECT(mt->slot_buf[1][0] == 0x0f && mt->slot_buf[1][MTRACK_SLOT_BUF-1] == 0x0f,
           "new slot 1 buffer seeded to 0x0f");
    EXPECT(mt->slot_buf[2][10] == 0x0f, "new slot 2 buffer seeded to 0x0f");

    mtrack_free(mt); free(mt);
    free(towns); free(offices); free(merch);
}

/* driver order + no-crash on empty/edge worlds */
static void test_edges(void)
{
    gameworld_t gw; uint8_t *towns = NULL, *offices = NULL, *merch = NULL;
    mtrack_t *mt = calloc(1, sizeof *mt);

    /* empty world: no towns, no merchants — must not touch anything / crash */
    memset(&gw, 0, sizeof gw);
    for (int i = 0; i < 8; i++) mt->slot_index[i] = 0xff;
    mtrack_daily(&gw, mt, 0x1234);
    int all_free = 1;
    for (int i = 0; i < 8; i++) if (mt->slot_index[i] != 0xff) all_free = 0;
    EXPECT(all_free, "empty world leaves all slots free");

    mtrack_free(mt); free(mt);
    free(towns); free(offices); free(merch);
}

/* ====================== real fixture (missav\1.pat) ==================== */

static unsigned char *slurp(const char *path, size_t *len_out)
{
    FILE *f = fopen(path, "rb"); long n; unsigned char *buf; size_t got;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n < 0) { fclose(f); return NULL; }
    buf = malloc((size_t)n ? (size_t)n : 1);
    got = fread(buf, 1, (size_t)n, f); fclose(f);
    if (got != (size_t)n) { free(buf); return NULL; }
    *len_out = (size_t)n; return buf;
}

static uint8_t *load_pat(const char *rel, size_t *len)
{
    char path[512]; const char *root = getenv("OPENMARE_ROOT");
    size_t rawlen; unsigned char *raw, *out; size_t outlen;
    snprintf(path, sizeof(path), "%s/tests/%s", root ? root : "..", rel);
    raw = slurp(path, &rawlen);
    if (!raw) return NULL;
    if (!savegame_decompress(raw, rawlen, &out, &outlen)) { free(raw); return NULL; }
    free(raw); *len = outlen; return out;
}

/* sanitize a raw town+0x2c8 the way Part 1 does */
static uint32_t sanitize(uint32_t v)
{
    if ((v & 0x7c0000u) >= 0x600000u) v &= 0xfffdffffu;
    return v;
}

static void test_mission1_live(void)
{
    size_t len;
    uint8_t *buf = load_pat("fixtures/savegame/1.pat", &len);
    worldstate_t ws;
    if (!buf) {
        printf("  (fixtures/savegame/1.pat missing — live block skipped; "
               "run `make -C tests fixtures`)\n");
        return;
    }
    if (worldstate_from_pat(&ws, buf, len) != 1) {
        free(buf);
        EXPECT(0, "worldstate_from_pat(missav 1)");
        return;
    }
    free(buf);

    unsigned nm = ws.gw.merchant_count, no = ws.gw.offices_count,
             nt = ws.gw.town_count;

    EXPECT(ws.mtrack.town_dist != NULL, "town-distance matrix loaded");

    /* run a few daily passes (advance a day each) so any merchant assigned on
     * the first pass has been aged at least once. */
    uint32_t tick = ws.gw.tick;
    for (int pass = 0; pass < 4; pass++) {
        tick = (tick / 256u + 1u) * 256u;
        ws.gw.tick = tick;
        mtrack_daily(&ws.gw, &ws.mtrack, tick);
    }
    unsigned day = (tick >> 8) & 0xf;

    /* Part 1 — every town's history slot for the last day == sanitize(town+0x2c8) */
    int hist_ok = 1;
    for (unsigned t = 0; t < nt && t < MTRACK_MAX_TOWNS; t++) {
        uint32_t exp = sanitize(gu32(ws.towns_raw + (size_t)t*GAMEWORLD_TOWN_STRIDE, 0x2c8));
        if (gu32(ws.mtrack.history, t*MTRACK_HIST_ROW + day*4) != exp) { hist_ok = 0; break; }
    }
    EXPECT(hist_ok, "Part 1 history matches town+0x2c8 (sanitized) for every town");

    /* count active merchants (u16@8 == 0) */
    unsigned active = 0;
    for (unsigned i = 0; i < nm; i++)
        if (gu16(ws.merchants_raw + (size_t)i*GAMEWORLD_MERCHANT_STRIDE, 8) == 0)
            active++;

    /* Part 2/final — every non-free slot indexes an ACTIVE merchant, and the
     * number tracked == min(8, active). */
    unsigned tracked = 0;
    int slots_active = 1;
    for (int i = 0; i < MTRACK_SLOTS; i++) {
        uint8_t idx = ws.mtrack.slot_index[i];
        if (idx == 0xff) continue;
        tracked++;
        if (idx >= nm ||
            gu16(ws.merchants_raw + (size_t)idx*GAMEWORLD_MERCHANT_STRIDE, 8) != 0)
            slots_active = 0;
    }
    EXPECT(slots_active, "every tracked slot indexes an active merchant");
    EXPECT(tracked == (active < 8 ? active : 8),
           "tracked count == min(8, active) (tracked %u, active %u)", tracked, active);

    /* behavioral — each tracked merchant's buffer reads 0 EXACTLY at the towns
     * where it has an office (walked independently), and > 0 elsewhere. */
    int presence_ok = 1;
    for (int i = 0; i < MTRACK_SLOTS && presence_ok; i++) {
        uint8_t idx = ws.mtrack.slot_index[i];
        if (idx == 0xff) continue;
        /* build this merchant's office-town set from the loaded records */
        uint8_t has_office[MTRACK_MAX_TOWNS] = {0};
        uint8_t *m = ws.merchants_raw + (size_t)idx*GAMEWORLD_MERCHANT_STRIDE;
        uint32_t oi = gu16(m, 0xc);
        while (oi < no) {
            uint8_t *of = ws.offices_raw + (size_t)oi*GAMEWORLD_OFFICE_STRIDE;
            uint8_t ot = of[0x2c6];
            if (ot < MTRACK_MAX_TOWNS) has_office[ot] = 1;
            oi = gu16(of, 0x2c8);
        }
        for (unsigned t = 0; t < nt && t < MTRACK_MAX_TOWNS; t++) {
            uint8_t v = ws.mtrack.slot_buf[i][t];
            if (has_office[t]) { if (v != 0) { presence_ok = 0; break; } }
            else               { if (v == 0) { presence_ok = 0; break; } }
        }
    }
    EXPECT(presence_ok,
           "each tracked merchant's buffer is 0 at its office-towns, >0 elsewhere");

    printf("  live: %u towns / %u offices / %u merchants; %u active, %u tracked "
           "in the office-presence slots\n", nt, no, nm, active, tracked);

    worldstate_free(&ws);
}

int main(void)
{
    printf("test_mtrack: daily merchant office-presence tracker "
           "(FUN_00535450 + FUN_00535630)\n");
    test_dist();
    test_saturate();
    test_history();
    test_slot_aging();
    test_inactive_release();
    test_final_pass();
    test_edges();
    test_mission1_live();

    printf("%s: %d checks, %d failures\n",
           failures ? "FAIL" : "PASS", total, failures);
    return failures ? 1 : 0;
}
