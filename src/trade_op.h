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
 *   - the town-side reputation/turnover accumulators (retail 0x4f8690 sell /
 *     0x4f8840 buy) — now PORTED in src/trade_book.c, reached through the
 *     record_sale / record_purchase callbacks below (each carries the acting
 *     merchant `owner`, retail's `this`). Their town/merchant fields live in a
 *     still-unmodeled slab of the 0x9f8 town + 0x650 merchant records, mapped
 *     onto trade_book.c's minimal VIEWS pending the world-load deserializer.
 *
 * Ports the whole trade-transaction family — the six synced Operations the
 * trade window submits (opcodes routed by the pm94b dispatcher FUN_00535760):
 *   op 1  / 2    ship   sell/buy   FUN_00537340 / FUN_00537450
 *   op 0x19/0x1a convoy sell/buy   FUN_00539300(sell)
 *   op 0x58/0x59 office sell/buy   FUN_0053d2b0 / FUN_0053d3c0
 * All route the same price oracle + cargo/load pieces. The convoy variant
 * distributes the trade across the convoy's member ships (owner-filtered);
 * the office (Kontor) variant has no ship — the office IS the cargo holder,
 * with its own hold + running-average price (office_add_cargo = FUN_005007a0).
 * Full RE: docs/findings/trade-window.md §"The transaction path".
 *
 * Faithful boundary — what is HERE vs deliberately NOT:
 *   HERE: the embargo gate, the cargo/hold/affordability clamps, the whole-
 *     unit rounding, the gold + ship-cargo + town-stock moves, both reweighs,
 *     and the exact operation ORDER (pricing + bookkeeping read PRE-trade
 *     stock; the town-stock move happens last).
 *   NOT here: the op-queue transport (retail packs a 16-byte record and
 *     dispatches via FUN_00535760; this is called post-dispatch with the
 *     fields unpacked); the full 0x9f8 town / 0x650 merchant records (minimal
 *     views only — the reputation/turnover bodies themselves are ported in
 *     trade_book.c and wired through the record_sale/record_purchase seams).
 */
#ifndef OPENMARE_TRADE_OP_H
#define OPENMARE_TRADE_OP_H

#include <stdint.h>

#include "ships.h"
#include "economy.h"

/* Ship / office hold arrays are 24 wide in retail (ship+0x54, office+0x4);
 * only goods 0..ECON_NGOODS-1 are tradeable through the price model. */
#define TRADE_NWARES 24

/* Forward decl: the office record is fully defined below, but trade_world_t
 * (the office trade ops' seam lives there) needs to name a pointer to it. */
typedef struct trade_office_s trade_office_t;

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
    /* retail FUN_004f8690 — town-side sale stats/reputation (NULL = skip).
     * `owner` is the acting merchant id — retail's `this` = merchant[owner]
     * (ship->owner / convoy owner / office->owner), which the bookkeeping
     * mutates; src/trade_book.c is the concrete implementation. */
    void (*record_sale)(void *book_ctx, uint16_t owner, uint16_t town,
                        uint16_t good, int gold, int amount);
    /* retail FUN_004f8840 — town-side purchase stats/reputation (NULL = skip) */
    void (*record_purchase)(void *book_ctx, uint16_t owner, uint16_t town,
                            uint16_t good, int cost, int amount);

    void  *office_ctx;
    /* retail FUN_005308a0(merchant, town, 0) — resolve the (merchant, town)
     * office (Kontor) record. Used ONLY by the office trade ops when they are
     * dispatched through op_queue.c (op_dispatch); the ship/convoy paths never
     * read it. NULL seam = office ops can't resolve and become no-ops. The
     * lookup itself is a 0x44c-stride hash-chained array under GAME_WORLD+0x74
     * (alloc-on-miss) that the port does not model yet. */
    trade_office_t *(*resolve_office)(void *office_ctx, uint16_t merchant,
                                      uint16_t town);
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

/* The same two ops on the op record's amount slot (op+4), in / out like retail: it is rewritten with the
 * realized amount exactly where retail stores it — the sell's cargo clamp, the buy's hold / stock clamp and the
 * affordability solve (0 when not one whole unit fits) — and left alone otherwise. Return as above. */
int trade_op_sell_op(const trade_world_t *w, uint16_t ship_id, uint16_t good,
                     int32_t *op_amount, uint16_t town_id);
int trade_op_buy_op(const trade_world_t *w, uint16_t ship_id, uint16_t good,
                    int32_t *op_amount, uint16_t town_id);

/*
 * op 0x19 / 0x1a (FUN_00539300, `sell` picks the direction): a convoy trades
 * with the town it is moored at, distributing the transaction across its
 * member ships owned by `owner` (walking the member list via ship->next).
 * `convoy_id` indexes w->ships->convoys; the convoy must be at `town_id`
 * (convoy->town) or this is a no-op. Returns the total internal units moved.
 *
 * SELL dumps `amount` across members (each member's whole hold of `good` in
 * turn until `amount` is met), then prices the TOTAL through the curve ONCE
 * and credits owner gold once. BUY caps to min(amount, total free hold, town
 * stock), then buys PER MEMBER — each member's chunk is a separate
 * econ_price_buy call (the curve moves per member) with an inline 32-bit
 * proportional affordability shrink (quirk #83 — distinct from
 * econ_solve_affordable's 64-bit grow-back path, and it can overflow).
 */
int trade_op_convoy(const trade_world_t *w, uint16_t convoy_id, uint8_t owner,
                    uint16_t good, int amount, uint16_t town_id, int sell);

/*
 * The office (Kontor) record VIEW — the fields the office trade Operations
 * and their add-cargo helper (FUN_005007a0) read out of the retail 0x44c
 * office record (resolved by FUN_005308a0(merchant, town, 0)):
 *   stock      office+0x004 + good*4    per-good warehouse hold (internal units)
 *   avg_price  office+0x3b8 + good*4    running average purchase price per unit
 *   owner      office+0x2c4  (u16)      the merchant that owns this office
 *   town       office+0x2c6  (u8)       the town this office sits in
 * (The capacity office+0x2ec is NOT read by these handlers — retail gates
 * warehouse capacity at the trade window, not in the op.)
 *
 * The last two fields are read ONLY by the ship OUTFITTING transfer (opcode
 * 0x09, src/outfitting.c), never by the goods trade ops:
 *   fitting_stock  office+0x124 + type*4   per fitting-type inventory, stored
 *                                          WEIGHT-denominated (available count =
 *                                          fitting_stock[type] / weight[type]);
 *                                          each unit moves weight[type] of it
 *   aux_pool       office+0x2bc            available auxiliary-unit count
 */
struct trade_office_s {
    int32_t  stock[TRADE_NWARES];
    float    avg_price[TRADE_NWARES];
    uint16_t owner;
    uint8_t  town;
    int32_t  fitting_stock[6];
    int32_t  aux_pool;
};

/*
 * op 0x58 (FUN_0053d2b0): the office sells its own warehouse stock of `good`
 * into its town's market (clamped to what it holds); the office owner's gold
 * is credited. Returns the units sold. Faithful edge: the stock move happens
 * whenever office->town is valid, but the gold credit + sale bookkeeping only
 * when office->owner is a real merchant (retail moves stock even for a
 * fleet-owned office, just skips the pay).
 */
/* FUN_005007a0 — fold `amount` units costing `cost` in total into the office's running
 * average (the office buy's building block; exported for the rhost oracle). */
void office_add_cargo(trade_office_t *o, uint16_t good, int amount, int cost);

int trade_op_office_sell(const trade_world_t *w, trade_office_t *office,
                         uint16_t good, int amount);
/* The retail form: `town_id` = the op's town (op+14: price + bookkeeping); `*op_amount` = the op
 * record's amount (op+4), rewritten by the holdings clamp exactly where retail stores it. */
int trade_op_office_sell_op(const trade_world_t *w, trade_office_t *office,
                            uint16_t good, int32_t *op_amount, uint16_t town_id);

/*
 * op 0x59 (FUN_0053d3c0): the office buys `good` from its town's market into
 * its own warehouse (clamped to town stock + affordability — NO hold clamp;
 * retail gates warehouse capacity at the window). Returns the units bought.
 */
int trade_op_office_buy(const trade_world_t *w, trade_office_t *office,
                        uint16_t good, int amount);
/* The retail form: `town_id` = the op's town (op+14: stock clamp, price, solve); the office's own
 * town loses the stock and books it. `*op_amount` (op+4) takes the clamp and the solve's result. */
int trade_op_office_buy_op(const trade_world_t *w, trade_office_t *office,
                           uint16_t good, int32_t *op_amount, uint16_t town_id);

#endif /* OPENMARE_TRADE_OP_H */
