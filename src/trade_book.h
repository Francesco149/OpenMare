/*
 * trade_book.h — the town-side trade bookkeeping: the two accumulators every
 * buy/sell runs AFTER the goods + gold have moved. Ports FUN_004f8690 (sale)
 * and FUN_004f8840 (purchase) from Patrician3.exe — the last bodies the trade
 * transaction (trade_op.c) left as seams (record_sale / record_purchase).
 *
 * Both are __thiscall on `this` = merchant[owner] (the 0x650 record) with
 * stack args (int town, int good, int money, int amount, int flag). Every one
 * of the six trade Operations calls them — ship / convoy / office, sell / buy
 * (all pass flag = 0). They do TWO things:
 *
 *   1. Accumulate `money` (the gold received / cost paid) into a saturating
 *      lifetime turnover total on the merchant (a running "how much has this
 *      merchant traded" figure; sale and purchase have their own pair, the
 *      `flag` picks which of the pair — 0 for every trade-window op).
 *   2. Nudge a per-(merchant, town) FAVOUR float: a SALE raises it, a PURCHASE
 *      lowers it, by an amount proportional to how much of the town's headroom
 *      the trade consumed, weighted by three town "demand" fields and a
 *      per-good weight triplet. This is the town-standing / reputation signal
 *      the AI + price model read elsewhere.
 *
 * Full RE + the exact float chain: docs/findings/trade-window.md §"The
 * town-side bookkeeping". Quirk #88.
 *
 * Faithful boundary — what is HERE vs deliberately NOT:
 *   HERE: the saturating turnover add, the headroom-fraction float chain (÷T1
 *     / ÷divisor / ×scale, the ×2 low-good gate, the ×1.5 flag gate), the
 *     per-good weight table, and the sale-adds / purchase-subtracts favour
 *     store — transcribed verbatim from the two functions.
 *   NOT here: the SEMANTICS of the opaque town fields (+0x2c8 flags, +0x2d4
 *     divisor, +0x2d8/+0x2dc/+0x2e0 demand) and the merchant fields (+0x464
 *     scale, +0x49c.. turnovers, +0x124 favour) — they live in the still-
 *     unmodeled 0x9f8 town / 0x650 merchant records; a future world-load
 *     deserializer maps the real records onto these VIEWS. The arithmetic is
 *     exact; only the field meanings are inferred.
 *
 * Precision note (same stance as economy.h): retail computes in x87 with a
 * float32 spill after each frac step; this port keeps the chain in double and
 * stores the favour back as float32 (matching the retail store). The per-step
 * spill divergence is sub-integer and, like the price model, untestable live
 * (determinism.md issue #4). Byte-exact x87 replication is deferred.
 */
#ifndef OPENMARE_TRADE_BOOK_H
#define OPENMARE_TRADE_BOOK_H

#include <stdint.h>

#include "economy.h"   /* econ_town_t: stock[] + thr[][1] shared with the price model */

/*
 * Per-good "favour weight" triplets — retail float32 table 0x672e10, 20 goods
 * × 3 weights (mostly small multiples of 1/3). weight[good][k] scales town
 * demand field k (demand[k] = town+0x2d8 / +0x2dc / +0x2e0) in the favour
 * delta. Dumped verbatim from the exe; exposed for the tests. The values are
 * exact float32 (thirds are written as fractions so the constant folds to the
 * identical IEEE-754 value the exe holds).
 */
extern const float trade_book_weight[ECON_NGOODS][3];

/* town+0x2c8 flag bits the bookkeeping tests. */
#define TRADE_BOOK_FLAG_DOUBLE 0x1000u   /* set → ×2 the favour for the low goods */
#define TRADE_BOOK_FLAG_HALF   0x8a18u   /* any of these bits set → ×1.5 the favour */

/*
 * The town fields the bookkeeping reads that econ_town_t does NOT carry — a
 * second minimal VIEW onto the retail 0x9f8 town record (a future deserializer
 * maps the real record onto both this and econ_town_t; stock + thresholds come
 * from the shared econ_town_t). Semantics inferred, arithmetic verbatim:
 *   flags     town+0x2c8   status flags (bit 0x1000 low-good ×2; mask 0x8a18 ×1.5)
 *   divisor   town+0x2d4   (int) frac divisor — the town's market-size scale
 *   demand[]  town+0x2d8 / +0x2dc / +0x2e0   (int×3) weighted into the favour
 */
typedef struct {
    uint32_t flags;      /* town+0x2c8 */
    int32_t  divisor;    /* town+0x2d4 */
    int32_t  demand[3];  /* town+0x2d8, +0x2dc, +0x2e0 */
} trade_book_town_t;

/*
 * The merchant bookkeeping VIEW — the fields the two functions mutate on
 * `this` = merchant[owner] (retail 0x650 record):
 *   turnover_sale[flag]  merchant+0x49c (flag 0) / +0x4b0 (flag != 0)
 *   turnover_buy[flag]   merchant+0x4a0 (flag 0) / +0x4b4 (flag != 0)
 *       lifetime money moved — saturating at INT32_MAX, (re)initialised when <= 0.
 *   scale                merchant+0x464   (float) scales the favour delta
 *   favour[town]         merchant + town*12 + 0x124  dword[0] (float)
 *       per-town standing: a SALE adds, a PURCHASE subtracts. (Retail packs a
 *       3-dword-per-town record there; only dword[0], the favour, is touched
 *       by these two functions, so the port models it as a contiguous float
 *       array the caller owns.)
 */
typedef struct {
    int32_t  turnover_sale[2];
    int32_t  turnover_buy[2];
    float    scale;
    float   *favour;    /* [ntowns] — caller-owned storage */
    int      ntowns;
} trade_book_merchant_t;

/*
 * FUN_004f8690 — post-SALE bookkeeping. `money` = gold the sale produced,
 * `amount` = units sold, `flag` picks the turnover bucket (0 for every
 * trade-window op). Reads econ->stock[good] (retail calls this BEFORE the
 * town-stock rises, so it sees pre-sale stock) and econ->thr[good][1] (the
 * T1 breakpoint). Adds the favour delta.
 */
void trade_book_sale(trade_book_merchant_t *m, uint16_t town_id,
                     const econ_town_t *econ, const trade_book_town_t *tb,
                     int good, int money, int amount, int flag);

/*
 * FUN_004f8840 — post-PURCHASE bookkeeping. Mirror of the sale with three
 * differences: the threshold is HALVED (T1>>1), the ×2 low-good gate covers
 * goods 0..2 (not just good 0), and the favour delta is SUBTRACTED. `money` =
 * the cost paid (post affordability solve). Reads econ->stock[good] (retail
 * calls this AFTER the town-stock drops, so it sees post-buy stock).
 */
void trade_book_purchase(trade_book_merchant_t *m, uint16_t town_id,
                         const econ_town_t *econ, const trade_book_town_t *tb,
                         int good, int money, int amount, int flag);

/*
 * A ready adapter snapping trade_book onto trade_op.c's (owner-carrying)
 * record_sale / record_purchase callbacks: set trade_world_t.book_ctx to a
 * trade_book_ctx_t and record_sale/record_purchase to the two functions below.
 * `towns` should be the SAME econ_town_t array the transaction mutates (so the
 * bookkeeping reads the stock retail's ordering leaves it at); `town_book` and
 * `merchants` are the parallel bookkeeping arrays. All trade ops book flag 0.
 */
typedef struct {
    trade_book_merchant_t   *merchants;      /* [merchant_count] */
    uint8_t                  merchant_count;
    const econ_town_t       *towns;          /* [town_count] — share trade_world_t.towns */
    const trade_book_town_t *town_book;      /* [town_count] */
    uint16_t                 town_count;
} trade_book_ctx_t;

void trade_book_on_sale(void *ctx, uint16_t owner, uint16_t town, uint16_t good,
                        int gold, int amount);
void trade_book_on_purchase(void *ctx, uint16_t owner, uint16_t town, uint16_t good,
                            int cost, int amount);

#endif /* OPENMARE_TRADE_BOOK_H */
