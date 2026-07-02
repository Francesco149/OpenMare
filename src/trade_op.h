/*
 * trade_op.h — the buy/sell trade transaction: the two synced Operations
 * the trade window (CTradeParchment) submits. Composes the pieces ported
 * as their own slices:
 *   - the economy price oracle (economy.h): econ_price_sell / econ_price_buy
 *     + econ_solve_affordable;
 *   - the ship cargo/load primitives (ships.h): ship_reweigh /
 *     ship_add_cargo / ship_mark_dirty;
 *   - a minimal merchant VIEW (gold + per-town embargo) and the town-economy
 *     record (economy.h econ_town_t, whose stock this MUTATES);
 *   - optional bookkeeping seams for the town-side reputation/turnover
 *     accumulators (retail 0x4f8690 sell / 0x4f8840 buy) — deferred: they
 *     touch a still-unmodeled slab of the 0x9f8 town + merchant-stats
 *     records (per-good production factors, per-(merchant,town) reputation).
 *
 * Ports FUN_00537340 (op 1, ship sells to town) and FUN_00537450 (op 2,
 * ship buys from town). Full RE: docs/findings/trade-window.md
 * §"The transaction path". The convoy (0x19/0x1a -> FUN_00539300) and office
 * (0x58/0x59 -> FUN_0053d2b0/3c0) variants route the same pieces (no ship,
 * gold/capacity from the office) and are a later slice.
 *
 * Faithful boundary — what is HERE vs deliberately NOT:
 *   HERE: the embargo gate, the cargo/hold/affordability clamps, the whole-
 *     unit rounding, the gold + ship-cargo + town-stock moves, both reweighs,
 *     and the exact operation ORDER (pricing + bookkeeping read PRE-trade
 *     stock; the town-stock move happens last).
 *   NOT here: the op-queue transport (retail packs a 16-byte record and
 *     dispatches via FUN_00535760; this is called post-dispatch with the
 *     fields unpacked); the reputation/turnover bookkeeping bodies (seams);
 *     the full 0x9f8 town / 0x650 merchant records (minimal views only).
 */
#ifndef OPENMARE_TRADE_OP_H
#define OPENMARE_TRADE_OP_H

#include <stdint.h>

#include "ships.h"
#include "economy.h"

/*
 * Minimal merchant VIEW — only the two fields the trade transaction reads
 * out of the retail 0x650 record (accessor FUN_005303c0: GAME_WORLD+0x78 +
 * id*0x650, quirk #61):
 *   gold     merchant+0x000    credited on sell, debited on buy
 *   embargo  merchant+0x608    per-town bitmask; bit (town & 0x1f) set =
 *                              this merchant may not trade at that town
 * A future merchant.{c,h} + world-load deserializer will supersede this.
 */
typedef struct {
    int32_t  gold;
    uint32_t embargo;
} trade_merchant_t;

/*
 * The world slice the transaction reaches. `const` on the pointer means the
 * config isn't reassigned; the pointed-to arrays (ships, towns, merchants)
 * ARE mutated in place — that's the transaction's whole job.
 */
typedef struct {
    ships_t          *ships;          /* the op's ship lives here */
    econ_town_t      *towns;          /* array [town_count]; stock is MUTATED */
    uint16_t          town_count;     /* GAME_WORLD+0x10 (DAT_006de4b0) */
    trade_merchant_t *merchants;      /* array [merchant_count] */
    uint8_t           merchant_count; /* GAME_WORLD+0xa (DAT_006de4aa);
                                       * owner >= this = fleet/neutral */
    float             sell_scarcity;  /* E64 for econ_price_sell (difficulty) */

    void  *book_ctx;
    /* retail FUN_004f8690 — town-side sale stats/reputation (NULL = skip) */
    void (*record_sale)(void *book_ctx, uint16_t town, uint16_t good,
                        int gold, int amount);
    /* retail FUN_004f8840 — town-side purchase stats/reputation (NULL = skip) */
    void (*record_purchase)(void *book_ctx, uint16_t town, uint16_t good,
                            int cost, int amount);
} trade_world_t;

/*
 * op 1 (FUN_00537340): ship `ship_id` sells `amount` internal units of
 * `good` to town `town_id`. Clamps to the ship's cargo, prices via
 * econ_price_sell on PRE-sale stock, credits the owner's gold, then raises
 * town stock. Returns the units actually sold (0 = a no-op: bad id, embargo,
 * or empty hold).
 */
int trade_op_sell(const trade_world_t *w, uint16_t ship_id, uint16_t good,
                  int amount, uint16_t town_id);

/*
 * op 2 (FUN_00537450): ship `ship_id` buys `amount` internal units of `good`
 * from town `town_id` (the ship must be docked there). Clamps to free hold
 * and town stock (whole units), prices via econ_price_buy, applies the
 * affordability solver when short of gold, then debits gold, loads cargo,
 * and drops town stock. Returns the units actually bought (0 = a no-op).
 */
int trade_op_buy(const trade_world_t *w, uint16_t ship_id, uint16_t good,
                 int amount, uint16_t town_id);

#endif /* OPENMARE_TRADE_OP_H */
