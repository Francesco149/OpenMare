/*
 * test_econ_tick.c — the daily/weekly/monthly economic tick
 * (src/econ_tick.c = FUN_005315c0 + cluster, quirk #96).
 *
 * Two layers:
 *   1. SYNTHETIC — tiny hand-built town/office/merchant byte records with
 *      known field values; every sub-step's arithmetic + field targets are
 *      asserted to the byte against an independent recomputation. This is
 *      where byte-exactness is proven (no live game / retail needed).
 *   2. REAL FIXTURE — the shipped missav\1.pat loaded through the full
 *      worldstate chain; one daily tick over the LOADED economy, cross-
 *      checked: every office's +0x438 rises by exactly its income, each
 *      merchant's turnover pair rises by the sum over its town-chain
 *      offices, and unrelated state (town stocks, merchant gold) is
 *      untouched. Skips when the gitignored fixture is absent.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "econ_tick.h"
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

/* record accessors (mirror econ_tick.c's little-endian helpers) */
static int32_t  gi32(const uint8_t *p, unsigned o){ int32_t v; memcpy(&v,p+o,4); return v; }
static uint32_t gu32(const uint8_t *p, unsigned o){ uint32_t v; memcpy(&v,p+o,4); return v; }
static uint16_t gu16(const uint8_t *p, unsigned o){ uint16_t v; memcpy(&v,p+o,2); return v; }
static float    gf32(const uint8_t *p, unsigned o){ float v; memcpy(&v,p+o,4); return v; }
static void     si32(uint8_t *p, unsigned o, int32_t v){ memcpy(p+o,&v,4); }
static void     su32(uint8_t *p, unsigned o, uint32_t v){ memcpy(p+o,&v,4); }
static void     su16(uint8_t *p, unsigned o, uint16_t v){ memcpy(p+o,&v,2); }
static void     sf32(uint8_t *p, unsigned o, float v){ memcpy(p+o,&v,4); }

/* ====================== synthetic sub-step tests ======================= */

static void test_town_stat(void)
{
    uint8_t *t = calloc(1, GAMEWORLD_TOWN_STRIDE);

    /* cat 1 (<5): adds to both +0x704+cat*4 and the running total +0x700 */
    si32(t, 0x704 + 1*4, 100);
    si32(t, 0x700, 1000);
    econ_tick_town_stat(t, 7, 1, 0);
    EXPECT(gi32(t, 0x704 + 1*4) == 107, "cat1 slot += amount");
    EXPECT(gi32(t, 0x700) == 1007, "cat1 total += amount");

    /* cat 7 (5..10): subtracts from the running total */
    memset(t, 0, GAMEWORLD_TOWN_STRIDE);
    si32(t, 0x704 + 7*4, 40);
    si32(t, 0x700, 500);
    econ_tick_town_stat(t, 30, 7, 0);
    EXPECT(gi32(t, 0x704 + 7*4) == 70, "cat7 slot += amount");
    EXPECT(gi32(t, 0x700) == 470, "cat7 total -= amount");

    /* cat >= 0xb: no-op */
    memset(t, 0, GAMEWORLD_TOWN_STRIDE);
    si32(t, 0x704 + 10*4, 5);       /* the last valid slot */
    econ_tick_town_stat(t, 99, 0xb, 0);
    EXPECT(gi32(t, 0x704 + 10*4) == 5 && gi32(t, 0x700) == 0, "cat>=0xb no-op");

    /* cat 2 window: at the boundary (tick == stamp+0x5400) -> accumulate
     * +0x6f4; preserve +0x6f8 low byte (the weight). NB the FULL dword stamp
     * — weight byte included — is what the window compare uses. */
    memset(t, 0, GAMEWORLD_TOWN_STRIDE);
    {
        uint32_t stamp = 0x00001000u | 0x7f;   /* day-part 0x1000, weight 0x7f */
        su32(t, 0x6f8, stamp);
        si32(t, 0x6f4, 200);
        econ_tick_town_stat(t, 25, 2, stamp + 0x5400u);   /* boundary -> accumulate */
        EXPECT(gi32(t, 0x6f4) == 225, "cat2 in-window accumulate");
        EXPECT((gu32(t, 0x6f8) & 0xff) == 0x7f, "cat2 preserves weight low byte");
        EXPECT((gu32(t, 0x6f8) & 0xffffff00u) == ((stamp + 0x5400u) & 0xffffff00u),
               "cat2 re-stamps day-part from tick");
    }

    /* cat 2 window expired: tick > stamp+0x5400 (weight byte included) ->
     * RESET +0x6f4 = amount */
    memset(t, 0, GAMEWORLD_TOWN_STRIDE);
    {
        uint32_t stamp = 0x00002000u | 0x40;
        su32(t, 0x6f8, stamp);
        si32(t, 0x6f4, 9999);
        econ_tick_town_stat(t, 12, 2, stamp + 0x5400u + 1u);
        EXPECT(gi32(t, 0x6f4) == 12, "cat2 expired resets to amount");
        EXPECT((gu32(t, 0x6f8) & 0xff) == 0x40, "cat2 weight preserved on reset");
    }

    free(t);
}

static void test_favour_decay(void)
{
    uint8_t *m = calloc(1, GAMEWORLD_MERCHANT_STRIDE);
    unsigned slot = 5, off = 0x120 + slot*0xc;

    /* small amount: f -= amount*0.0001 */
    sf32(m, off, 3.0f);
    econ_merchant_favour_decay(m, (uint8_t)slot, 10000);   /* 10000*0.0001 = 1.0 */
    EXPECT(gf32(m, off) > 1.999f && gf32(m, off) < 2.001f,
           "favour -= amount*0.0001 (got %f)", gf32(m, off));

    /* large amount (>= 1e6): flat -10.0 */
    sf32(m, off, 50.0f);
    econ_merchant_favour_decay(m, (uint8_t)slot, 1000000);
    EXPECT(gf32(m, off) > 39.999f && gf32(m, off) < 40.001f,
           "favour -= 10.0 for amount>=1e6 (got %f)", gf32(m, off));

    /* offset: slot 0 writes +0x120, slot 1 writes +0x12c (stride 0xc) */
    memset(m, 0, GAMEWORLD_MERCHANT_STRIDE);
    sf32(m, 0x120, 0.0f);
    sf32(m, 0x12c, 0.0f);
    econ_merchant_favour_decay(m, 1, 20000);               /* slot 1 -> +0x12c */
    EXPECT(gf32(m, 0x120) == 0.0f, "slot 1 leaves slot 0 float untouched");
    EXPECT(gf32(m, 0x12c) < -1.999f && gf32(m, 0x12c) > -2.001f,
           "slot 1 float at +0x12c (got %f)", gf32(m, 0x12c));

    free(m);
}

/* build a minimal gw with `nt` towns / `no` offices / `nm` merchants */
static void mini_world(gameworld_t *gw, uint8_t **towns, uint8_t **offices,
                       uint8_t **merch, unsigned nt, unsigned no, unsigned nm)
{
    free(*towns); free(*offices); free(*merch);   /* callers init to NULL */
    memset(gw, 0, sizeof *gw);
    *towns   = calloc(nt, GAMEWORLD_TOWN_STRIDE);
    *offices = calloc(no, GAMEWORLD_OFFICE_STRIDE);
    *merch   = calloc(nm, GAMEWORLD_MERCHANT_STRIDE);
    gw->towns = *towns; gw->offices = *offices; gw->merchants = *merch;
    gw->town_count = nt; gw->offices_count = (uint16_t)no;
    gw->merchant_count = (uint16_t)nm;
}

static void test_office_daily(void)
{
    gameworld_t gw; uint8_t *towns = NULL, *offices = NULL, *merch = NULL;
    mini_world(&gw, &towns, &offices, &merch, 2, 1, 2);

    uint8_t *office = offices;                 /* office 0 */
    su16(office, 0x2c4, 1);                     /* owner = merchant 1 */
    office[0x2c6] = 1;                          /* town = 1 */
    su16(office, 0x2d2, 3);                     /* A */
    su16(office, 0x2d4, 4);                     /* B */
    uint8_t *town1 = towns + 1*GAMEWORLD_TOWN_STRIDE;
    su16(town1, 0x2c6, 5);                      /* W */

    econ_tick_office_daily(&gw, office);

    uint32_t inc = (3u + 4u + 1u) * 5u;         /* (A+B+1)*W = 40 */
    uint8_t *m1 = merch + 1*GAMEWORLD_MERCHANT_STRIDE;
    EXPECT(gi32(m1, 0x4a4) == (int32_t)inc, "merch+0x4a4 += inc (%u)", inc);
    EXPECT(gi32(m1, 0x4a8) == (int32_t)inc, "merch+0x4a8 += inc");
    EXPECT(gi32(office, 0x438) == (int32_t)inc, "office+0x438 += inc");
    EXPECT(gi32(m1, 0x4d4) == (int32_t)(4u*5u), "merch+0x4d4 += B*W (20)");
    /* merchant 0 untouched */
    EXPECT(gi32(merch, 0x4a4) == 0, "other merchant untouched");

    free(towns); free(offices); free(merch);
}

static void test_office_weekly(void)
{
    gameworld_t gw; uint8_t *towns = NULL, *offices = NULL, *merch = NULL;
    mini_world(&gw, &towns, &offices, &merch, 1, 1, 1);
    gw.tick = 0;

    uint8_t *office = offices;
    office[0x2c6] = 0;                           /* town 0 */
    si32(office, 0x418, 11); si32(office, 0x420, 22); si32(office, 0x428, 33);
    si32(office, 0x430, 44); si32(office, 0x440, 55);
    su16(office, 0x000, 66);
    si32(office, 0x438, 80);                     /* -> half 40 fed to town cat 0 */
    uint8_t *town0 = towns;

    econ_tick_office_weekly(&gw, office);

    /* last-week copies (dst = src+4 / u16 +2) captured the pre-zero values */
    EXPECT(gi32(office, 0x41c) == 11, "0x41c <- 0x418");
    EXPECT(gi32(office, 0x424) == 22, "0x424 <- 0x420");
    EXPECT(gi32(office, 0x42c) == 33, "0x42c <- 0x428");
    EXPECT(gi32(office, 0x434) == 44, "0x434 <- 0x430");
    EXPECT(gi32(office, 0x43c) == 80, "0x43c <- 0x438 (pre-halve)");
    EXPECT(gi32(office, 0x444) == 55, "0x444 <- 0x440");
    EXPECT(gu16(office, 0x002) == 66, "0x2 <- 0x0");
    /* this-week slots zeroed */
    EXPECT(gi32(office, 0x418) == 0 && gi32(office, 0x420) == 0 &&
           gi32(office, 0x428) == 0 && gi32(office, 0x430) == 0 &&
           gi32(office, 0x438) == 0 && gi32(office, 0x440) == 0 &&
           gu16(office, 0x000) == 0, "this-week slots zeroed");
    /* town 0 got the half via cat 0 */
    EXPECT(gi32(town0, 0x704 + 0*4) == 40, "town cat0 += office+0x438/2 (40)");
    EXPECT(gi32(town0, 0x700) == 40, "town total += 40");

    /* half <= 0 => no town feed */
    memset(offices, 0, GAMEWORLD_OFFICE_STRIDE);
    memset(towns, 0, GAMEWORLD_TOWN_STRIDE);
    si32(office, 0x438, 1);                       /* half = 0 */
    econ_tick_office_weekly(&gw, office);
    EXPECT(gi32(town0, 0x700) == 0, "half==0 => no town feed");

    free(towns); free(offices); free(merch);
}

static void test_town_monthly(void)
{
    gameworld_t gw; uint8_t *towns = NULL, *offices = NULL, *merch = NULL;
    mini_world(&gw, &towns, &offices, &merch, 1, 1, 2);

    uint8_t *town = towns;
    town[0x6f1] = 1;                             /* special merchant = 1 (valid, <2) */
    town[0x2c0] = 0;                             /* town slot 0 -> favour float at merch+0x120 */
    /* balance = +0x754 - +0x73c - +0x710 + +0x728 = 1000-100-200+300 = 1000 (>0) */
    si32(town, 0x754, 1000); si32(town, 0x73c, 100);
    si32(town, 0x710, 200);  si32(town, 0x728, 300);
    /* ledger this-month block: set a couple slots, expect roll to +0x730 & zero */
    si32(town, 0x704 + 0*4, 7);
    si32(town, 0x704 + 10*4, 9);
    uint8_t *m1 = merch + 1*GAMEWORLD_MERCHANT_STRIDE;
    sf32(m1, 0x120, 100.0f);

    econ_tick_town_monthly(&gw, town);

    /* favour decayed by balance/2 = 500 -> 500*0.0001 = 0.05 */
    EXPECT(gf32(m1, 0x120) > 99.949f && gf32(m1, 0x120) < 99.951f,
           "favour -= (bal/2)*0.0001 (got %f)", gf32(m1, 0x120));
    /* ledger rolled: source zeroed, dest (+0x2c) holds the old values */
    EXPECT(gi32(town, 0x704 + 0*4) == 0 && gi32(town, 0x704 + 10*4) == 0,
           "this-month ledger zeroed");
    EXPECT(gi32(town, 0x704 + 0*4 + 0x2c) == 7 &&
           gi32(town, 0x704 + 10*4 + 0x2c) == 9, "ledger rolled to last-month");

    /* balance <= 0 => no favour decay */
    mini_world(&gw, &towns, &offices, &merch, 1, 1, 2);
    town = towns; m1 = merch + 1*GAMEWORLD_MERCHANT_STRIDE;
    town[0x6f1] = 1;
    si32(town, 0x754, 100); si32(town, 0x710, 500);   /* bal = 100-0-500+0 < 0 */
    sf32(m1, 0x120, 42.0f);
    econ_tick_town_monthly(&gw, town);
    EXPECT(gf32(m1, 0x120) == 42.0f, "bal<=0 => favour unchanged");

    /* special merchant invalid (>= merchant_count) => no favour decay */
    mini_world(&gw, &towns, &offices, &merch, 1, 1, 2);
    town = towns;
    town[0x6f1] = 5;                             /* >= 2 */
    si32(town, 0x754, 1000);
    econ_tick_town_monthly(&gw, town);           /* must not crash / touch merch */
    EXPECT(1, "invalid special merchant tolerated");

    free(towns); free(offices); free(merch);
}

/* driver: 2 towns, town 0 has an office chain [0,1], town 1 has office [2] */
static void test_driver(void)
{
    gameworld_t gw; uint8_t *towns = NULL, *offices = NULL, *merch = NULL;
    mini_world(&gw, &towns, &offices, &merch, 2, 3, 2);

    uint8_t *t0 = towns, *t1 = towns + GAMEWORLD_TOWN_STRIDE;
    uint8_t *o0 = offices, *o1 = offices + GAMEWORLD_OFFICE_STRIDE,
            *o2 = offices + 2*GAMEWORLD_OFFICE_STRIDE;
    su16(t0, 0x2c6, 2);  su16(t1, 0x2c6, 3);     /* W(town0)=2, W(town1)=3 */
    su16(t0, 0x784, 0);                           /* town0 first office = 0 */
    su16(o0, 0x2ca, 1);                           /* office0 -> office1 */
    su16(o1, 0x2ca, 0xffff);                      /* office1 -> end (>=offices_count) */
    su16(t1, 0x784, 2);                           /* town1 first office = 2 */
    su16(o2, 0x2ca, 0xffff);
    /* owners + A,B */
    su16(o0, 0x2c4, 0); o0[0x2c6] = 0; su16(o0, 0x2d2, 1); su16(o0, 0x2d4, 1);
    su16(o1, 0x2c4, 1); o1[0x2c6] = 0; su16(o1, 0x2d2, 2); su16(o1, 0x2d4, 0);
    su16(o2, 0x2c4, 0); o2[0x2c6] = 1; su16(o2, 0x2d2, 0); su16(o2, 0x2d4, 0);

    /* is_new_week=0, tick with day != 1 (no monthly) */
    gw.tick = 256u * 10u;                          /* day 11 */
    econ_tick_case0(&gw, 0);

    uint32_t inc0 = (1u+1u+1u)*2u;                 /* office0: 6 */
    uint32_t inc1 = (2u+0u+1u)*2u;                 /* office1: 6 */
    uint32_t inc2 = (0u+0u+1u)*3u;                 /* office2: 3 */
    EXPECT(gi32(o0, 0x438) == (int32_t)inc0, "driver office0 income");
    EXPECT(gi32(o1, 0x438) == (int32_t)inc1, "driver office1 income");
    EXPECT(gi32(o2, 0x438) == (int32_t)inc2, "driver office2 income");
    uint8_t *m0 = merch, *m1 = merch + GAMEWORLD_MERCHANT_STRIDE;
    EXPECT(gi32(m0, 0x4a4) == (int32_t)(inc0 + inc2), "merchant0 turnover = office0+office2");
    EXPECT(gi32(m1, 0x4a4) == (int32_t)inc1, "merchant1 turnover = office1");

    /* driver monthly: tick day==1 rolls each town's ledger */
    mini_world(&gw, &towns, &offices, &merch, 1, 0, 1);
    towns[0x6f1] = 5;                              /* no special merchant */
    si32(towns, 0x704, 123);
    su16(towns, 0x784, 0xffff);                    /* no offices */
    gw.tick = 0;                                    /* day 1 */
    econ_tick_case0(&gw, 0);
    EXPECT(gi32(towns, 0x704) == 0 && gi32(towns, 0x704 + 0x2c) == 123,
           "driver day-1 rolls the ledger");

    /* NULL / empty world => no-op, no crash */
    memset(&gw, 0, sizeof gw);
    econ_tick_case0(&gw, 1);
    econ_tick_case0(NULL, 1);
    EXPECT(1, "empty/NULL world tolerated");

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

    /* snapshot: merchant turnover, office income, town stocks, merchant gold */
    int32_t *m4a4 = calloc(nm, sizeof(int32_t));
    int32_t *m4a8 = calloc(nm, sizeof(int32_t));
    int32_t *m4d4 = calloc(nm, sizeof(int32_t));
    int32_t *mgold = calloc(nm, sizeof(int32_t));
    int32_t *o438  = calloc(no, sizeof(int32_t));
    for (unsigned i = 0; i < nm; i++) {
        uint8_t *m = ws.merchants_raw + (size_t)i*GAMEWORLD_MERCHANT_STRIDE;
        m4a4[i] = gi32(m, 0x4a4); m4a8[i] = gi32(m, 0x4a8);
        m4d4[i] = gi32(m, 0x4d4); mgold[i] = gi32(m, 0x0);
    }
    for (unsigned i = 0; i < no; i++)
        o438[i] = gi32(ws.offices_raw + (size_t)i*GAMEWORLD_OFFICE_STRIDE, 0x438);
    int32_t town0_grain = ws.econ[0].stock[0];

    /* independent expected merchant deltas by walking the town chains */
    uint32_t *exp4a4 = calloc(nm, sizeof(uint32_t));
    uint32_t *exp4d4 = calloc(nm, sizeof(uint32_t));
    uint32_t *expo438 = calloc(no, sizeof(uint32_t));
    uint32_t total_inc = 0;
    for (unsigned ti = 0; ti < nt; ti++) {
        uint8_t *town = ws.towns_raw + (size_t)ti*GAMEWORLD_TOWN_STRIDE;
        uint32_t oi = gu16(town, 0x784);
        while (oi < no) {
            uint8_t *of = ws.offices_raw + (size_t)oi*GAMEWORLD_OFFICE_STRIDE;
            unsigned owner = gu16(of, 0x2c4);
            unsigned otown = of[0x2c6];
            uint32_t W = gu16(ws.towns_raw + (size_t)otown*GAMEWORLD_TOWN_STRIDE, 0x2c6);
            uint32_t A = gu16(of, 0x2d2), B = gu16(of, 0x2d4);
            uint32_t inc = (A + B + 1u) * W;
            expo438[oi] += inc;
            total_inc += inc;
            if (owner < nm) { exp4a4[owner] += inc; exp4d4[owner] += B*W; }
            oi = gu16(of, 0x2ca);
        }
    }

    /* run ONE daily tick (is_new_week=0). mission 1 starts day 13 -> the
     * monthly block does NOT fire, so the only writes are the office-income
     * accumulations. */
    EXPECT(gameworld_date_from_tick(ws.gw.tick).day != 1,
           "mission 1 is not day-of-month 1 (monthly block dormant)");
    econ_tick_case0(&ws.gw, 0);

    EXPECT(total_inc > 0, "the loaded world produced income (%u)", total_inc);

    /* every office in a chain rose by exactly its income */
    int off_ok = 1, m_ok = 1;
    for (unsigned i = 0; i < no; i++) {
        int32_t got = gi32(ws.offices_raw + (size_t)i*GAMEWORLD_OFFICE_STRIDE, 0x438);
        if ((uint32_t)(got - o438[i]) != expo438[i]) { off_ok = 0; break; }
    }
    EXPECT(off_ok, "every office +0x438 rose by exactly its income");

    for (unsigned i = 0; i < nm; i++) {
        uint8_t *m = ws.merchants_raw + (size_t)i*GAMEWORLD_MERCHANT_STRIDE;
        if ((uint32_t)(gi32(m,0x4a4) - m4a4[i]) != exp4a4[i]) { m_ok = 0; break; }
        if ((uint32_t)(gi32(m,0x4a8) - m4a8[i]) != exp4a4[i]) { m_ok = 0; break; }
        if ((uint32_t)(gi32(m,0x4d4) - m4d4[i]) != exp4d4[i]) { m_ok = 0; break; }
    }
    EXPECT(m_ok, "every merchant turnover pair + 0x4d4 match the summed income");

    /* daily tick must NOT move stocks or gold */
    EXPECT(ws.econ[0].stock[0] == town0_grain, "daily tick leaves town stock");
    int gold_ok = 1;
    for (unsigned i = 0; i < nm; i++)
        if (gi32(ws.merchants_raw + (size_t)i*GAMEWORLD_MERCHANT_STRIDE, 0) != mgold[i])
            { gold_ok = 0; break; }
    EXPECT(gold_ok, "daily tick leaves merchant gold");

    /* monthly on the loaded town 0 directly (the driver won't at day 13):
     * the ledger rolls, and the run does not crash on real records. */
    {
        uint8_t *t0 = ws.towns_raw;
        si32(t0, 0x704, 0x11223344);
        econ_tick_town_monthly(&ws.gw, t0);
        EXPECT(gi32(t0, 0x704) == 0 && gi32(t0, 0x704 + 0x2c) == 0x11223344,
               "town 0 monthly ledger roll on real record");
    }

    printf("  live: %u towns / %u offices / %u merchants, one day of income "
           "= %u across the loaded mission-1 economy\n", nt, no, nm, total_inc);

    free(m4a4); free(m4a8); free(m4d4); free(mgold); free(o438);
    free(exp4a4); free(exp4d4); free(expo438);
    worldstate_free(&ws);
}

int main(void)
{
    printf("test_econ_tick: daily/weekly/monthly economic tick "
           "(FUN_005315c0 cluster)\n");
    test_town_stat();
    test_favour_decay();
    test_office_daily();
    test_office_weekly();
    test_town_monthly();
    test_driver();
    test_mission1_live();

    printf("%s: %d checks, %d failures\n",
           failures ? "FAIL" : "PASS", total, failures);
    return failures ? 1 : 0;
}
