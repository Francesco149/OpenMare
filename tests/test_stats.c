/* test_stats.c — the daily statistics roll (src/stats.c, FUN_0054de90) on a synthetic world with a fake heap. */
#include "stats.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;
#define EXPECT(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL %s — ", #c); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* a bump heap with 32-bit addresses (0 = NULL), frees counted */
static uint8_t g_heap[1u << 22];
static uint32_t g_top = 16, g_frees, g_allocs;
static uint8_t *h_mem(void *c, uint32_t a) { (void)c; return a ? g_heap + a : NULL; }
static uint32_t h_alloc(void *c, uint32_t n) { (void)c; uint32_t a = g_top; g_top += (n + 15) & ~15u; g_allocs++; memset(g_heap + a, 0xcd, n); return a; }
static void h_free(void *c, uint32_t a) { (void)c; (void)a; g_frees++; }
static int16_t f4f9580(void *c, uint8_t m, uint8_t home) { (void)c; return (int16_t)(m * 10 + home); }
static int16_t f4f73d0(void *c, uint8_t m) { (void)c; return (int16_t)-m; }

static uint8_t towns[2 * GAMEWORLD_TOWN_STRIDE], offices[2 * GAMEWORLD_OFFICE_STRIDE], merchants[2 * GAMEWORLD_MERCHANT_STRIDE];
static void w32(uint8_t *p, unsigned o, uint32_t v) { memcpy(p + o, &v, 4); }
static void w16(uint8_t *p, unsigned o, uint16_t v) { memcpy(p + o, &v, 2); }
static uint32_t r32(const uint8_t *p, unsigned o) { uint32_t v; memcpy(&v, p + o, 4); return v; }
static uint16_t r16(const uint8_t *p, unsigned o) { uint16_t v; memcpy(&v, p + o, 2); return v; }
static float rf(const uint8_t *p, unsigned o) { float v; memcpy(&v, p + o, 4); return v; }

static unsigned list_len(uint32_t a) { unsigned n = 0; for (; a; a = r32(g_heap + a, 8)) n++; return n; }

int main(void)
{
    printf("test_stats: the daily statistics roll (FUN_0054de90)\n");
    gameworld_t gw = { 0 };
    gw.towns = towns; gw.offices = offices; gw.merchants = merchants;
    gw.town_count = 2; gw.offices_count = 2; gw.merchant_count = 2;
    /* town 0 holds office 0 (merchant 0's), town 1 office 1 (merchant 1's); merchant 1 inactive (flag 4) */
    w16(towns, 0x784, 0); w16(towns + GAMEWORLD_TOWN_STRIDE, 0x784, 1);
    w16(offices, 0x2ca, 0xffff); w16(offices + GAMEWORLD_OFFICE_STRIDE, 0x2ca, 0xffff);
    w16(offices, 0x2c8, 0xffff); w16(offices, 0x2cc, 0xffff); w16(offices, 0x2f2, 0xffff);
    w32(offices, 0xc4 + 4 * 9, 1000);                  /* production of good 9 */
    w32(towns, 0x4 + 4 * 3, 777);                      /* town 0 stock of good 3 */
    w16(towns, 0x996, 5);                              /* arrivals */
    w16(merchants, 0x0c, 0);                           /* merchant 0's office chain */
    w32(merchants, 0x46c, 125000);                     /* company value */
    w32(merchants, 0, 50000);                          /* cash */
    merchants[0x19] = 9;
    merchants[GAMEWORLD_MERCHANT_STRIDE + 8] = 4;

    uint8_t obj[0x24] = { 0 };
    stats_env_t env = { 0 };
    env.mem = h_mem; env.alloc = h_alloc; env.free = h_free;
    env.merchant_4f9580 = f4f9580; env.merchant_4f73d0 = f4f73d0;
    env.side_count = 0;

    /* 12 Jul 1345 (new game) = tick 0x7809000-ish: walk 40 days from a known day */
    uint32_t tick0 = 0x77e8a00;                         /* rd-business-auction's 10 Aug 1345 00:00 */
    for (int d = 0; d < 40; d++) {
        gw.tick = tick0 + (uint32_t)d * 256u;
        stats_daily(obj, &gw, &env);
        w32(merchants, 0x46c, 125000);                  /* hold the value steady */
    }
    EXPECT(r16(obj, 0) == 40, "day counter %u", r16(obj, 0));
    EXPECT(list_len(r32(obj, 0x0c)) == 32, "daily list cut to 32 (got %u)", list_len(r32(obj, 0x0c)));
    EXPECT(list_len(r32(obj, 0x10)) == r16(obj, 2), "weekly list %u vs count %u", list_len(r32(obj, 0x10)), r16(obj, 2));
    EXPECT(r16(obj, 2) == 5 || r16(obj, 2) == 6, "5-6 weeks in 40 days (%u)", r16(obj, 2));
    EXPECT(r16(obj, 4) == 1 || r16(obj, 4) == 2, "1-2 month starts in 40 days (%u)", r16(obj, 4));
    EXPECT(g_frees > 0, "the daily cut frees the oldest snapshots");

    /* the daily snapshot: town 0's stock + arrivals; arrivals zeroed after the first day */
    const uint8_t *snap = g_heap + r32(g_heap + r32(obj, 0x0c), 4);
    EXPECT(r32(snap, 4 * (48 + 3)) == 777, "stock copied (%u)", r32(snap, 4 * (48 + 3)));
    EXPECT(r16(towns, 0x996) == 0, "arrivals consumed");

    /* one merchant record (merchant 1 is flagged inactive), its rings averaging a steady value */
    uint32_t rec = r32(obj, 0x1c);
    EXPECT(rec && r32(g_heap + rec, 0x230c) == 0, "one merchant record");
    EXPECT(r16(g_heap + rec, 0) == 0, "for merchant 0");
    const uint8_t *today = g_heap + rec + 8 + (size_t)r16(g_heap + rec, 2) * STATS_ENTRY;
    EXPECT(rf(today, 0) == 125000.0f, "company value captured (%f)", (double)rf(today, 0));
    EXPECT(rf(today, 0x4c) == (float)(1000.0f * 3.3825f), "weighted production (%f)", (double)rf(today, 0x4c));
    EXPECT(rf(today, 0x64) == 9.0f && rf(today, 0x68) == 0.0f, "the two merchant helpers (%f %f)",
           (double)rf(today, 0x64), (double)rf(today, 0x68));
    const uint8_t *wk = g_heap + rec + 0xe08 + (size_t)(g_heap + rec)[4] * STATS_ENTRY;
    {   /* m32 throughout: 7 x 125000 summed, times m32(1/7) — not exactly 125000 (retail's rounding) */
        volatile float inv = 1.0f / 7.0f, sum = 875000.0f, want = sum * inv;
        EXPECT(rf(wk, 0) == want, "the weekly average of a steady value (%f, want %f)", (double)rf(wk, 0), (double)want);
    }

    /* the entry primitives: average rounding */
    uint8_t e[STATS_ENTRY] = { 0 };
    w32(e, 0x5c, 10);
    w16(e, 0x56, 7);
    stats_entry_average(e, 4);
    EXPECT(r32(e, 0x5c) == 3 && r16(e, 0x56) == 2, "rounded integer averages (%u %u)", r32(e, 0x5c), r16(e, 0x56));

    printf(fails ? "test_stats: %d/%d checks FAILED\n" : "test_stats: %d/%d checks passed\n", fails ? fails : checks, checks);
    return fails != 0;
}
