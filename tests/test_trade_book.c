/*
 * test_trade_book.c — the town-side trade bookkeeping (src/trade_book.c):
 * FUN_004f8690 (sale) + FUN_004f8840 (purchase), the accumulators every trade
 * Operation runs after the goods + gold move.
 *
 * Two layers of checks:
 *   1. The bodies in isolation — the saturating turnover add, the headroom-
 *      fraction favour delta (÷T1 / ÷divisor / ×scale, the ×2 low-good gate,
 *      the ×1.5 flag gate), sale-adds vs purchase-subtracts, and the edge
 *      no-ops (no headroom, good out of range, town out of range, NULL favour).
 *      The favour reference is transcribed independently from the retail
 *      disassembly (ref_favour: every float32 spill retail makes, as
 *      volatile floats) and the port must reproduce it EXACTLY.
 *   2. A round-trip through trade_op.c: the owner-carrying record_sale /
 *      record_purchase callbacks wired to trade_book's adapters, so a real
 *      ship sell/buy drives the turnover + favour end to end.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "trade_book.h"
#include "trade_op.h"
#include "ships.h"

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

/* Independent transcription of the favour delta — the port must match it
 * bit-for-bit (both compute the identical double expression and round the
 * float32 store the same way). thr/low_hi/sign are the per-side parameters. */
/* 0x4f8759.. (sale) / 0x4f8902.. (buy): each step lands in an m32 local; the
 * three demand terms add in ST0 (w2 + w1, then + w0) before one spill; the
 * last op is fadd (sale) / fsubr (buy) on the record's favour. Returns the
 * new favour for a record holding `fav0`. */
static float ref_favour(const trade_book_merchant_t *m, const econ_town_t *econ,
                        const trade_book_town_t *tb, int good, int amount,
                        int thr, int low_hi, int sign, float fav0)
{
    int stock = econ->stock[good];
    int diff  = thr - stock;
    volatile float q, t, d;
    long double sum;

    if (diff <= 0)
        return fav0;
    q = (float)(long double)(amount < diff ? amount : diff);
    t = (float)(long double)thr;
    q = (float)((long double)q / t);
    t = (float)(long double)tb->divisor;
    q = (float)((long double)q / t);
    q = (float)((long double)q * m->scale);
    if ((tb->flags & TRADE_BOOK_FLAG_DOUBLE) && good <= low_hi)
        q = (float)((long double)q + q);
    if (tb->flags & TRADE_BOOK_FLAG_HALF) {
        static const float k15 = 1.5f;
        q = (float)((long double)q * k15);
    }
    d = (float)(long double)tb->demand[2];
    sum = (long double)d * trade_book_weight[good][2];
    d = (float)(long double)tb->demand[1];
    sum += (long double)d * trade_book_weight[good][1];
    d = (float)(long double)tb->demand[0];
    sum += (long double)d * trade_book_weight[good][0];
    t = (float)sum;
    d = sign > 0 ? (float)((long double)t * q + fav0) : (float)((long double)fav0 - (long double)t * q);
    return d;
}

static float sale_expected(const trade_book_merchant_t *m, const econ_town_t *e,
                           const trade_book_town_t *tb, int good, int amount)
{
    return ref_favour(m, e, tb, good, amount, e->thr[good][1], 0, +1, m->favour[0]);
}
static float buy_expected(const trade_book_merchant_t *m, const econ_town_t *e,
                          const trade_book_town_t *tb, int good, int amount)
{
    return ref_favour(m, e, tb, good, amount, e->thr[good][1] >> 1, 2, -1, m->favour[0]);
}

/* ── the weight table matches the dumped 0x672e10 values ── */

static void test_weight_table(void)
{
    /* spot-check the distinctive rows (r2 dump of 0x672e10). */
    EXPECT(trade_book_weight[0][0] == 1.33333337f &&
           trade_book_weight[0][1] == 2.66666675f &&
           trade_book_weight[0][2] == 5.33333349f, "grain triplet");
    EXPECT(trade_book_weight[7][2] == 0.0f, "wine w2 = 0");
    EXPECT(trade_book_weight[9][2] == 0.0f, "skins w2 = 0");
    EXPECT(trade_book_weight[15][0] == 0.666666687f &&
           trade_book_weight[15][1] == 0.333333343f &&
           trade_book_weight[15][2] == 0.333333343f, "pitch triplet");
    EXPECT(trade_book_weight[1][0] == 4.0f, "meat w0 = 4");
}

/* ── the saturating lifetime turnover ── */

static void test_turnover(void)
{
    float fav[2] = { 0, 0 };
    trade_book_merchant_t m;
    econ_town_t econ;
    trade_book_town_t tb;

    memset(&m, 0, sizeof m);   m.favour = fav; m.ntowns = 2; m.scale = 1.0f;
    memset(&econ, 0, sizeof econ);    /* stock 0, thr 0 → diff 0 → favour is a no-op */
    memset(&tb, 0, sizeof tb);  tb.divisor = 1;

    trade_book_sale(&m, 0, &econ, &tb, 0, 100, 10, 0);
    EXPECT(m.turnover_sale[0] == 100, "sale turnover initialised (%d)", m.turnover_sale[0]);
    trade_book_sale(&m, 0, &econ, &tb, 0, 50, 10, 0);
    EXPECT(m.turnover_sale[0] == 150, "sale turnover accumulates (%d)", m.turnover_sale[0]);

    m.turnover_sale[0] = 0x7ffffff0;
    trade_book_sale(&m, 0, &econ, &tb, 0, 0x100, 10, 0);
    EXPECT(m.turnover_sale[0] == 0x7fffffff, "sale turnover saturates at INT_MAX (%d)",
           m.turnover_sale[0]);

    /* flag != 0 routes to the SECOND bucket, leaving the first alone */
    m.turnover_sale[0] = 0; m.turnover_sale[1] = 0;
    trade_book_sale(&m, 0, &econ, &tb, 0, 77, 10, 1);
    EXPECT(m.turnover_sale[1] == 77 && m.turnover_sale[0] == 0,
           "flag picks turnover bucket 1 (%d / %d)", m.turnover_sale[1], m.turnover_sale[0]);

    trade_book_purchase(&m, 0, &econ, &tb, 0, 33, 10, 0);
    EXPECT(m.turnover_buy[0] == 33 && m.turnover_sale[0] == 0,
           "purchase turnover is a distinct bucket (%d)", m.turnover_buy[0]);

    /* a re-init when the accumulator is <= 0 (retail's `jg` branch) */
    m.turnover_buy[0] = -5;
    trade_book_purchase(&m, 0, &econ, &tb, 0, 20, 10, 0);
    EXPECT(m.turnover_buy[0] == 20, "non-positive turnover re-inits from money (%d)",
           m.turnover_buy[0]);
}

/* ── the favour delta: sale adds, purchase subtracts ── */

static void test_favour_sale_and_buy(void)
{
    float fav[2] = { 0, 0 };
    trade_book_merchant_t m;
    econ_town_t econ;
    trade_book_town_t tb;
    float exp;

    memset(&m, 0, sizeof m);   m.favour = fav; m.ntowns = 2; m.scale = 2.0f;
    memset(&econ, 0, sizeof econ);
    econ.thr[0][1] = 1000; econ.stock[0] = 200;       /* headroom 800 (sale) */
    memset(&tb, 0, sizeof tb);
    tb.divisor = 5; tb.demand[0] = 3; tb.demand[1] = 1; tb.demand[2] = 2;

    exp = sale_expected(&m, &econ, &tb, 0, 400);
    trade_book_sale(&m, 0, &econ, &tb, 0, 9999, 400, 0);
    EXPECT(fav[0] == exp, "sale favour matches the reference exactly (%.9g vs %.9g)",
           (double)fav[0], (double)exp);
    EXPECT(fav[0] > 0.0f, "a sale RAISES favour (%.9g)", (double)fav[0]);

    /* now a purchase from the same state: threshold halves (T1>>1 = 500),
     * so headroom = 500 - 200 = 300; favour is SUBTRACTED. */
    exp = buy_expected(&m, &econ, &tb, 0, 400);      /* min(400, 300) inside */
    {
        float before = fav[0];
        trade_book_purchase(&m, 0, &econ, &tb, 0, 9999, 400, 0);
        EXPECT(fav[0] == exp, "purchase favour matches the reference exactly (%.9g vs %.9g)",
               (double)fav[0], (double)exp);
        EXPECT(fav[0] < before, "a purchase LOWERS favour (%.9g < %.9g)",
               (double)fav[0], (double)before);
    }
}

/* ── the min(amount, headroom) clamp ── */

static void test_headroom_clamp(void)
{
    float fav[1] = { 0 };
    trade_book_merchant_t m;
    econ_town_t econ;
    trade_book_town_t tb;
    float small_amt, clamped_amt;

    memset(&m, 0, sizeof m);   m.favour = fav; m.ntowns = 1; m.scale = 1.0f;
    memset(&econ, 0, sizeof econ);
    econ.thr[4][1] = 100; econ.stock[4] = 40;         /* headroom 60 */
    memset(&tb, 0, sizeof tb);
    tb.divisor = 1; tb.demand[0] = 10; tb.demand[1] = 10; tb.demand[2] = 10;

    fav[0] = 0;
    trade_book_sale(&m, 0, &econ, &tb, 4, 0, 30, 0);   /* 30 < 60 → uses 30 */
    small_amt = fav[0];
    fav[0] = 0;
    trade_book_sale(&m, 0, &econ, &tb, 4, 0, 500, 0);  /* 500 > 60 → clamps to 60 */
    clamped_amt = fav[0];

    EXPECT(clamped_amt > small_amt, "over-headroom amount clamps to the headroom (%.6g > %.6g)",
           (double)clamped_amt, (double)small_amt);
    EXPECT(small_amt == ref_favour(&m, &econ, &tb, 4, 30, econ.thr[4][1], 0, +1, 0.0f),
           "sub-headroom favour equals the reference");
    EXPECT(clamped_amt == ref_favour(&m, &econ, &tb, 4, 500, econ.thr[4][1], 0, +1, 0.0f),
           "clamped favour equals the reference (headroom 60, not 500)");
}

/* ── the two flag gates (×2 low-good, ×1.5 mask) ── */

static void test_flag_gates(void)
{
    float fav[1] = { 0 };
    trade_book_merchant_t m;
    econ_town_t econ;
    trade_book_town_t tb;
    float base, doubled, halved, both;

    memset(&m, 0, sizeof m);   m.favour = fav; m.ntowns = 1; m.scale = 1.0f;
    memset(&econ, 0, sizeof econ);
    memset(&tb, 0, sizeof tb);
    tb.divisor = 1; tb.demand[0] = 5; tb.demand[1] = 5; tb.demand[2] = 5;

    /* good 0, headroom present for both sides */
    econ.thr[0][1] = 2000; econ.stock[0] = 0;

    fav[0] = 0; tb.flags = 0;
    trade_book_sale(&m, 0, &econ, &tb, 0, 0, 100, 0);
    base = fav[0];

    /* ×2 is an exact float op (exponent bump), so exact equality holds; ×1.5
     * and ×3 are not, so those check the reference exactly + the ratio within
     * a float epsilon (the flag multiplier is applied to the spilled frac, before the
     * demand term and the favour store round again). */
    fav[0] = 0; tb.flags = TRADE_BOOK_FLAG_DOUBLE;      /* 0x1000, good 0 → ×2 (sale gate) */
    trade_book_sale(&m, 0, &econ, &tb, 0, 0, 100, 0);
    doubled = fav[0];
    EXPECT(doubled == base * 2.0f, "0x1000 doubles favour for good 0 sale (%.6g vs %.6g)",
           (double)doubled, (double)(base * 2.0f));

    fav[0] = 0; tb.flags = 0x8000;                      /* a bit of the 0x8a18 mask → ×1.5 */
    trade_book_sale(&m, 0, &econ, &tb, 0, 0, 100, 0);
    halved = fav[0];
    EXPECT(halved == ref_favour(&m, &econ, &tb, 0, 100, 2000, 0, +1, 0.0f),
           "0x8a18 mask favour matches the reference");
    EXPECT(fabs((double)halved - (double)base * 1.5) < (double)base * 1e-3,
           "0x8a18 mask is ≈ ×1.5 (%.6g vs %.6g)", (double)halved, (double)base * 1.5);

    fav[0] = 0; tb.flags = TRADE_BOOK_FLAG_DOUBLE | 0x0008;  /* both gates → ×3 */
    trade_book_sale(&m, 0, &econ, &tb, 0, 0, 100, 0);
    both = fav[0];
    EXPECT(both == ref_favour(&m, &econ, &tb, 0, 100, 2000, 0, +1, 0.0f),
           "both gates favour matches the reference");
    EXPECT(fabs((double)both - (double)base * 3.0) < (double)base * 1e-3,
           "both gates compound to ≈ ×3 (%.6g vs %.6g)", (double)both, (double)base * 3.0);

    /* the ×2 gate's GOOD range differs sale (good 0) vs buy (goods 0..2) */
    econ.thr[2][1] = 2000; econ.stock[2] = 0;
    fav[0] = 0; tb.flags = TRADE_BOOK_FLAG_DOUBLE;
    trade_book_sale(&m, 0, &econ, &tb, 2, 0, 100, 0);   /* sale gate is good 0 only */
    EXPECT(fav[0] == ref_favour(&m, &econ, &tb, 2, 100, 2000, 0, +1, 0.0f),
           "sale ×2 does NOT apply to good 2");
    fav[0] = 0;
    trade_book_purchase(&m, 0, &econ, &tb, 2, 0, 100, 0);  /* buy gate covers good 2 */
    EXPECT(fav[0] == ref_favour(&m, &econ, &tb, 2, 100, 1000, 2, -1, 0.0f),
           "buy ×2 DOES apply to good 2");
    EXPECT(ref_favour(&m, &econ, &tb, 2, 100, 1000, 2, -1, 0.0f) != 0.0f,
           "…and that buy delta is non-trivial");
}

/* ── the edge no-ops ── */

static void test_edges(void)
{
    float fav[2] = { 1.0f, 2.0f };
    trade_book_merchant_t m;
    econ_town_t econ;
    trade_book_town_t tb;

    memset(&m, 0, sizeof m);   m.favour = fav; m.ntowns = 2; m.scale = 1.0f;
    memset(&econ, 0, sizeof econ);
    memset(&tb, 0, sizeof tb);  tb.divisor = 1;
    tb.demand[0] = tb.demand[1] = tb.demand[2] = 9;

    /* no headroom (stock >= thr): favour untouched, turnover still books */
    econ.thr[3][1] = 100; econ.stock[3] = 100;         /* diff = 0 */
    trade_book_sale(&m, 0, &econ, &tb, 3, 500, 40, 0);
    EXPECT(fav[0] == 1.0f, "no headroom → favour untouched (%.6g)", (double)fav[0]);
    EXPECT(m.turnover_sale[0] == 500, "…but turnover still books (%d)", m.turnover_sale[0]);

    /* good out of range: no favour, but turnover books (retail order) */
    m.turnover_sale[0] = 0;
    trade_book_sale(&m, 0, &econ, &tb, ECON_NGOODS, 700, 40, 0);
    EXPECT(m.turnover_sale[0] == 700 && fav[0] == 1.0f,
           "good >= NGOODS books turnover, skips favour");

    /* town out of range: no favour write, no crash */
    econ.thr[3][1] = 1000; econ.stock[3] = 0;
    trade_book_sale(&m, 5, &econ, &tb, 3, 10, 40, 0);   /* town 5 >= ntowns 2 */
    EXPECT(fav[0] == 1.0f && fav[1] == 2.0f, "town >= ntowns → no favour write");

    /* NULL favour storage: no crash */
    m.favour = NULL;
    trade_book_sale(&m, 0, &econ, &tb, 3, 10, 40, 0);
    EXPECT(1, "NULL favour array is tolerated");
}

/* ── round-trip: a real trade_op sale/buy through the wired adapters ── */

#define RT_NTOWNS 3
#define RT_NMERCH 2

typedef struct {
    ships_t                ships;
    econ_town_t            towns[RT_NTOWNS];
    trade_merchant_t       merchants[RT_NMERCH];
    trade_book_merchant_t  book_merchants[RT_NMERCH];
    trade_book_town_t      town_book[RT_NTOWNS];
    float                  favour[RT_NMERCH][RT_NTOWNS];
    trade_book_ctx_t       bctx;
    trade_world_t          w;
} rt_world_t;

static rt_world_t R;

static void rt_init(void)
{
    int t, g, i;
    memset(&R, 0, sizeof R);
    ships_init(&R.ships);
    for (t = 0; t < RT_NTOWNS; t++) {
        R.towns[t].flags = ECON_TOWN_TRADES;
        R.towns[t].specialty = 0xff;
        for (g = 0; g < ECON_NGOODS; g++) {
            R.towns[t].thr[g][0] = 500;
            R.towns[t].thr[g][1] = 4000;
            R.towns[t].thr[g][2] = 6000;
            R.towns[t].thr[g][3] = 8000;
        }
        R.town_book[t].divisor  = 4;
        R.town_book[t].flags    = 0;
        R.town_book[t].demand[0] = 6;
        R.town_book[t].demand[1] = 3;
        R.town_book[t].demand[2] = 2;
    }
    for (i = 0; i < RT_NMERCH; i++) {
        R.book_merchants[i].scale  = 1.5f;
        R.book_merchants[i].favour = R.favour[i];
        R.book_merchants[i].ntowns = RT_NTOWNS;
    }
    R.bctx.merchants      = R.book_merchants;
    R.bctx.merchant_count = RT_NMERCH;
    R.bctx.towns          = R.towns;
    R.bctx.town_book      = R.town_book;
    R.bctx.town_count     = RT_NTOWNS;

    R.w.ships          = &R.ships;
    R.w.towns          = R.towns;
    R.w.town_count     = RT_NTOWNS;
    R.w.merchants      = R.merchants;
    R.w.merchant_count = RT_NMERCH;
    R.w.sell_scarcity  = ECON_SELL_SCARCITY_DEFAULT;
    R.w.book_ctx        = &R.bctx;
    R.w.record_sale     = trade_book_on_sale;
    R.w.record_purchase = trade_book_on_purchase;
}

static uint16_t rt_trader(uint8_t owner, uint8_t town, uint32_t cap)
{
    uint16_t id = ships_alloc(&R.ships, 0);
    ship_t *e = &R.ships.ships[id];
    e->owner = owner; e->town = town; e->type = 0;
    e->capacity = cap; e->max_health = 6400; e->health = 6400;
    return id;
}

static void test_roundtrip(void)
{
    uint16_t v;
    trade_book_merchant_t *bm;
    econ_town_t snap;
    float exp_after_sale, exp_after_buy;
    int gold, cost;

    rt_init();
    bm = &R.book_merchants[1];
    v  = rt_trader(1, 2, 100000);            /* owner 1, docked at town 2 */
    R.ships.ships[v].wares[6] = 5000;        /* spices aboard */
    R.merchants[1].gold = 1000000;

    /* SELL 800 spices: record_sale fires BEFORE town stock rises, so the
     * adapter reads the pre-sale stock (0). Compute the reference on it. */
    snap = R.towns[2];
    gold = econ_price_sell(6, &snap, 800, R.w.sell_scarcity);
    exp_after_sale = ref_favour(bm, &snap, &R.town_book[2], 6, 800,
                                snap.thr[6][1], 0, +1, bm->favour[2]);

    EXPECT(trade_op_sell(&R.w, v, 6, 800, 2) == 800, "round-trip sell moved 800");
    EXPECT(bm->turnover_sale[0] == gold,
           "sell turnover == credited gold (%d vs %d)", bm->turnover_sale[0], gold);
    EXPECT(R.favour[1][2] == exp_after_sale,
           "sell favour matches reference (%.9g vs %.9g)",
           (double)R.favour[1][2], (double)exp_after_sale);
    EXPECT(R.favour[1][2] > 0.0f, "sell raised favour");
    /* the OTHER merchant's favour for this town is untouched */
    EXPECT(R.favour[0][2] == 0.0f, "only the acting merchant's favour moved");

    /* BUY 600 spices: record_purchase fires AFTER town stock drops, so the
     * adapter reads the post-buy stock. The town now holds 800 (from the
     * sale); buying 600 leaves 200. Reference on that post-buy snapshot. */
    cost = econ_price_buy(6, &R.towns[2], 600);   /* pre-buy stock 800 */
    snap = R.towns[2];
    snap.stock[6] -= 600;                         /* the stock the adapter will see */
    exp_after_buy = ref_favour(bm, &snap, &R.town_book[2], 6, 600,
                               snap.thr[6][1] >> 1, 2, -1, bm->favour[2]);

    EXPECT(trade_op_buy(&R.w, v, 6, 600, 2) == 600, "round-trip buy moved 600");
    EXPECT(bm->turnover_buy[0] == cost,
           "buy turnover == paid cost (%d vs %d)", bm->turnover_buy[0], cost);
    EXPECT(R.favour[1][2] == exp_after_buy,
           "buy favour matches reference (%.9g vs %.9g)",
           (double)R.favour[1][2], (double)exp_after_buy);
    EXPECT(R.favour[1][2] < exp_after_sale, "buy lowered favour from its post-sale value");

    ships_destroy(&R.ships);
}

int main(void)
{
    test_weight_table();
    test_turnover();
    test_favour_sale_and_buy();
    test_headroom_clamp();
    test_flag_gates();
    test_edges();
    test_roundtrip();

    printf("test_trade_book: %d checks, %d failures\n", total, failures);
    return failures ? 1 : 0;
}
