/*
 * trade_book.c — town-side trade bookkeeping. See trade_book.h for the spec
 * and docs/findings/trade-window.md §"The town-side bookkeeping" for the RE
 * (quirk #88). Ports FUN_004f8690 (sale) and FUN_004f8840 (purchase).
 *
 * The two functions are near-identical mirrors; the purchase differs only in
 * the turnover bucket, the halved threshold, the wider ×2 good gate, and the
 * SUBTRACTED (vs added) favour store — see the shared static book_favour().
 */
#include "trade_book.h"
#include "x87.h"

/* trade_book_weight[good][k] @ 0x672e10 — float32, exact IEEE-754 values
 * (the exe's canonical round-trip decimals; thirds render as 0.333.. etc). */
const float trade_book_weight[ECON_NGOODS][3] = {
    { 1.33333337f, 2.66666675f, 5.33333349f },  /*  0 grain      */
    { 4.0f,        2.66666675f, 2.66666675f },  /*  1 meat       */
    { 1.33333337f, 4.0f,        4.0f        },  /*  2 fish       */
    { 1.33333337f, 4.0f,        4.0f        },  /*  3 beer       */
    { 1.33333337f, 1.33333337f, 1.33333337f },  /*  4 salt       */
    { 2.0f,        1.33333337f, 0.666666687f }, /*  5 honey      */
    { 2.0f,        1.33333337f, 0.666666687f }, /*  6 spices     */
    { 4.0f,        1.33333337f, 0.0f        },  /*  7 wine       */
    { 4.0f,        2.66666675f, 1.33333337f },  /*  8 cloth      */
    { 2.0f,        1.33333337f, 0.0f        },  /*  9 skins      */
    { 2.0f,        2.66666675f, 2.66666675f },  /* 10 whale oil  */
    { 2.66666675f, 2.66666675f, 4.0f        },  /* 11 timber     */
    { 1.33333337f, 1.33333337f, 1.33333337f },  /* 12 iron goods */
    { 1.33333337f, 1.33333337f, 2.66666675f },  /* 13 leather    */
    { 1.33333337f, 4.0f,        2.66666675f },  /* 14 wool       */
    { 0.666666687f,0.333333343f,0.333333343f }, /* 15 pitch      */
    { 1.33333337f, 1.33333337f, 1.33333337f },  /* 16 pig iron   */
    { 1.33333337f, 1.33333337f, 1.33333337f },  /* 17 hemp       */
    { 2.0f,        1.33333337f, 2.66666675f },  /* 18 pottery    */
    { 1.33333337f, 1.33333337f, 1.33333337f },  /* 19 bricks     */
};

/* Saturating lifetime-turnover add (retail idiom, verbatim, signed): (re)init
 * the accumulator from `money` when it is <= 0, else add unless the sum would
 * pass INT32_MAX (`0x7fffffff - acc < money`). Every trade path passes
 * money >= 0, so the add never underflows. */
static void book_accumulate(int32_t *acc, int money)
{
    if (*acc <= 0)
        *acc = money;
    else if ((int32_t)0x7fffffff - *acc < money)
        *acc = 0x7fffffff;
    else
        *acc += money;
}

/*
 * The shared favour delta (the second half of both functions). `thr` is the
 * threshold already adjusted per side (T1 for sale, T1>>1 for buy);
 * `low_good_hi` is the inclusive top of the ×2 good gate (0 for sale, 2 for
 * buy); `sign` is +1 to add the delta (sale) or -1 to subtract it (buy).
 *
 * favour[town] {+,-}= (demand[2]·w2 + demand[1]·w1 + demand[0]·w0) · frac
 *   frac = min(amount, thr-stock) / thr / divisor · scale
 *          · (flags&0x1000 && good<=low_good_hi ? 2 : 1)
 *          · (flags&0x8a18 ? 1.5 : 1)
 * A no-op when the headroom (thr - stock) is <= 0. Float order per the
 * retail disassembly (0x4f8759.. sale / 0x4f8902.. buy, identical up to the
 * last op): every frac step is spilled to an m32 local; each demand is
 * fild + m32 spill, the three weighted terms add in ST0 (w2 + w1 first, then
 * w0) and spill once; favour = s*frac + favour (sale: fadd) or
 * favour - s*frac (buy: fsubr), spilled into the record. rhost shadow
 * (trade_op_sell/buy) found the old double chain 1 ULP off on 33 of 280.
 */
static void book_favour(trade_book_merchant_t *m, uint16_t town_id,
                        const econ_town_t *econ, const trade_book_town_t *tb,
                        int good, int amount, int thr, int low_good_hi, int sign)
{
    static const float K_HALF = 1.5f;    /* flt_672F28 */
    int   stock, diff;
    float frac, term;

    if (good < 0 || good >= ECON_NGOODS)
        return;
    stock = econ->stock[good];
    diff  = thr - stock;
    if (diff <= 0)                       /* no headroom → no favour move */
        return;

    frac = spill32((long double)(amount < diff ? amount : diff));   /* min(amount, headroom) */
    frac = spill32((long double)frac / spill32((long double)thr));
    frac = spill32((long double)frac / spill32((long double)tb->divisor));
    frac = spill32((long double)frac * m->scale);
    if ((tb->flags & TRADE_BOOK_FLAG_DOUBLE) && good <= low_good_hi)
        frac = spill32((long double)frac + frac);
    if (tb->flags & TRADE_BOOK_FLAG_HALF)
        frac = spill32((long double)frac * K_HALF);

    term = spill32((long double)spill32((long double)tb->demand[2]) * trade_book_weight[good][2]
                 + (long double)spill32((long double)tb->demand[1]) * trade_book_weight[good][1]
                 + (long double)spill32((long double)tb->demand[0]) * trade_book_weight[good][0]);

    if (m->favour && town_id < (uint16_t)m->ntowns)
        m->favour[town_id] = sign > 0
            ? spill32((long double)term * frac + m->favour[town_id])
            : spill32((long double)m->favour[town_id] - (long double)term * frac);
}

void trade_book_sale(trade_book_merchant_t *m, uint16_t town_id,
                     const econ_town_t *econ, const trade_book_town_t *tb,
                     int good, int money, int amount, int flag)
{
    book_accumulate(&m->turnover_sale[flag ? 1 : 0], money);
    if (good < 0 || good >= ECON_NGOODS)
        return;
    /* sale reads the full T1 threshold; ×2 gate is good 0 only; favour adds */
    book_favour(m, town_id, econ, tb, good, amount, econ->thr[good][1], 0, +1);
}

void trade_book_purchase(trade_book_merchant_t *m, uint16_t town_id,
                         const econ_town_t *econ, const trade_book_town_t *tb,
                         int good, int money, int amount, int flag)
{
    book_accumulate(&m->turnover_buy[flag ? 1 : 0], money);
    if (good < 0 || good >= ECON_NGOODS)
        return;
    /* buy halves the threshold (sar 1), ×2 gate covers goods 0..2, favour subtracts */
    book_favour(m, town_id, econ, tb, good, amount, econ->thr[good][1] >> 1, 2, -1);
}

/* ── adapters onto trade_op.c's owner-carrying callbacks ─────────────────── */

void trade_book_on_sale(void *ctx, uint16_t owner, uint16_t town, uint16_t good,
                        int gold, int amount)
{
    trade_book_ctx_t *c = (trade_book_ctx_t *)ctx;
    if (owner >= c->merchant_count || town >= c->town_count)
        return;
    trade_book_sale(&c->merchants[owner], town, &c->towns[town],
                    &c->town_book[town], good, gold, amount, 0);
}

void trade_book_on_purchase(void *ctx, uint16_t owner, uint16_t town, uint16_t good,
                            int cost, int amount)
{
    trade_book_ctx_t *c = (trade_book_ctx_t *)ctx;
    if (owner >= c->merchant_count || town >= c->town_count)
        return;
    trade_book_purchase(&c->merchants[owner], town, &c->towns[town],
                        &c->town_book[town], good, cost, amount, 0);
}
