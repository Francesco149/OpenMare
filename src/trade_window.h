/*
 * trade_window.h — the CTradeParchment op-origination slice: turning a
 * buy/sell click in the trade window into the exact synced Operation the
 * engine submits. This is the UPSTREAM half of the trade path, the inverse
 * of op_queue.c's op_dispatch:
 *
 *     click ──► trade_window_build_op ──► op_t ──► opq_submit
 *                                                    │  (per world step)
 *                                    op_dispatch ◄── opq_drain
 *                                        │
 *                                    trade_op.c  (mutates the world)
 *
 * Retail: the parchment's per-frame key/click handler FUN_004a8cf0 (2457 B,
 * called from the window's Tick). That function has THREE partner-routing
 * blocks that build TWO distinct op families off the partner-type field
 * (window+0xf0):
 *
 *   - BLOCK C (types 1 ship / 2 office / 4 convoy) — the PRIMARY manual
 *     buy/sell click. Builds opcodes {1,2 ship · 0x19,0x1a convoy ·
 *     0x58,0x59 office} — exactly the six op_dispatch/trade_op.c handles.
 *     THIS is what this file ports.
 *   - BLOCKS A/B (types 5 office / 0 ship / 3 convoy) — a SECOND op family
 *     (opcodes 8/9/0x1b → dispatcher handlers 0x538100/0x538210/0x5396b0,
 *     bodies not yet decoded). The partner-type pairs (ship 0 vs 1, convoy
 *     3 vs 4, office 2 vs 5) select which family a click builds. NOT ported
 *     here; see docs/findings/trade-window.md §"Two op families".
 *
 * What this file covers (block C only): the opcode selection from
 * (partner_type, column), the qty-button → internal-units amount
 * computation (the ×200 barrel / ×2000 load conversion, the buy-side
 * hold-capacity clamp, and the load-good whole-unit floor), and the field
 * packing (via op_queue.h's op_make_trade, at the retail offsets
 * good@8 / partner@0xa / owner@0xc / town@0xe). RE:
 * docs/findings/trade-window.md §"The op-builder".
 *
 * Faithful boundary — what is HERE vs deliberately NOT:
 *   HERE: the exact opcode/amount/field derivation block C performs once a
 *     click is resolved to (good, column) — verified against the dispatcher
 *     jump table (0x537030) and the push-adjusted record stores.
 *   NOT here: the widget layer that DETECTS the click (the repeat-click
 *     helper FUN_004c78b0 over the per-good buy/sell button arrays
 *     window+0xe8/+0xec, the qty-button selection via keys '1'..'4', the
 *     Tick's per-good Max / price refresh) — the caller supplies the
 *     resolved (good, column); the per-good Max / capacity / current-load
 *     values are read straight off a parchment view (they are computed by
 *     that Tick from the town + ship records, still unmodeled). The second
 *     op family (blocks A/B). The submit transport itself (op_queue.c).
 */
#ifndef OPENMARE_TRADE_WINDOW_H
#define OPENMARE_TRADE_WINDOW_H

#include <stdint.h>

#include "op_queue.h"   /* op_t, op_make_trade */
#include "economy.h"    /* ECON_NGOODS, econ_barrel_flag */

/*
 * The CTradeParchment selection VIEW — the fields block C reads out of the
 * live window (DAT_006d9584) when it turns a click into an op. Offsets are
 * the retail window offsets, for provenance:
 *
 *   partner_type     window+0x0f0   1 = ship, 2 = office, 4 = convoy
 *                                   (the block-C set; 0/3/5 route elsewhere)
 *   partner_idx      window+0x0f4   ship id / convoy id / office-owner
 *                                   merchant id — packed as the op's partner
 *   town_idx         window+0x0f8   the town traded with — the op's town
 *   player_merchant  DAT_006dfc14   the acting/owning merchant — the op's owner
 *   qty_button       window+0x520   selected qty-per-click button: 0->1,
 *                                   1->5, 2->50, 3->per-good Max
 *   buy_max[good]    window+0x524 + good*4   per-good Max buyable  (button 3, buy)
 *   sell_max[good]   window+0x588 + good*4   per-good Max sellable (button 3, sell)
 *   hold_capacity    window+0x738   buy-side hold capacity (internal units;
 *                                   /200 = barrels). Ignored for office trades.
 *   hold_current     window+0x5e8   current load already aboard (barrels).
 *
 * buy_max/sell_max and the two qty literals (1/5/50) are DISPLAY quantities
 * (barrels for barrel-goods, loads for load-goods) — the same unit the
 * player sees; the amount computation converts them to internal units.
 */
typedef struct {
    int32_t        partner_type;
    uint16_t       partner_idx;
    uint16_t       town_idx;
    uint16_t       player_merchant;
    int32_t        qty_button;
    const int32_t *buy_max;      /* [ECON_NGOODS] */
    const int32_t *sell_max;     /* [ECON_NGOODS] */
    int32_t        hold_capacity;
    int32_t        hold_current;
} trade_parchment_t;

/* Partner-type constants for the block-C set (window+0xf0). */
enum {
    TRADE_PARTNER_SHIP   = 1,
    TRADE_PARTNER_OFFICE = 2,
    TRADE_PARTNER_CONVOY = 4,
};

/*
 * Warehouse-mode partner types (window+0xf0) — the SECOND op family's modes,
 * the counterparts to the block-C market modes above. When you own an office
 * in a docked ship/convoy's town, the parchment opens in one of these and its
 * columns build the moneyless warehouse GOODS transfer (opcodes 8 / 0x1b)
 * instead of a market trade. (Office warehouse mode 5 — the goods+fittings
 * "manage my Kontor" view, block A of FUN_004a8cf0 — is NOT ported here; its
 * ×10-unit goods loop and its shared-index fittings loop (opcode 9) depend on
 * the parchment Tick's field layout, a separate slice. See trade_window.c.)
 */
enum {
    TRADE_PARTNER_SHIP_WH   = 0,   /* ship,   warehouse mode -> opcode 0x08 */
    TRADE_PARTNER_CONVOY_WH = 3,   /* convoy, warehouse mode -> opcode 0x1b */
};

/* 1 load = 10 barrels; 1 barrel = 200 internal stock units (so 1 load =
 * 2000). The window quotes barrel-goods in barrels and load-goods in loads. */
#define TRADE_BARRELS_PER_LOAD   10
#define TRADE_UNITS_PER_BARREL   200
#define TRADE_UNITS_PER_LOAD     2000

/*
 * Build the synced Operation a block-C buy/sell click submits (FUN_004a8cf0).
 * `good` is the good id (0..ECON_NGOODS-1; the display row IS the good — the
 * 0x698538 order is identity). `buy` selects the column: nonzero = the buy
 * column (window+0xe8), zero = the sell column (window+0xec).
 *
 * Fills *out and returns 1 when the click yields a submittable op; returns 0
 * (leaving *out untouched) when the resolved amount is zero — retail skips
 * the submit in that case (`test edi,edi; je`). The op is ready for
 * opq_submit / op_dispatch.
 *
 * The amount derivation (mirrors block C exactly):
 *   qty  = {0->1, 1->5, 2->50, 3->max}[qty_button], then min(qty, max)
 *          with max = (buy ? buy_max : sell_max)[good]
 *   BUY : if load-good  qty *= 10                 (loads -> barrels)
 *         if not office  qty  = min(qty,           (hold-capacity clamp)
 *                                   hold_capacity/200 - hold_current)
 *         amount = qty * 200                       (barrels -> internal units)
 *         if load-good  amount = amount/2000*2000  (floor to whole loads)
 *   SELL: amount = qty * (barrel-good ? 200 : 2000)
 */
int trade_window_build_op(const trade_parchment_t *w, uint16_t good, int buy,
                          op_t *out);

/*
 * Build the warehouse GOODS-transfer op a block-B click submits (block B of
 * FUN_004a8cf0, the ship/convoy warehouse mode — partner types 0 ship / 3
 * convoy). This is the op-BUILDER counterpart to warehouse.c's handlers: the
 * free "load / unload my own Kontor" move, no gold and no price curve.
 *
 * `good` is the good id (0..ECON_NGOODS-1; the display row IS the good). Two
 * columns / directions, matching the two warehouse buttons:
 *   to_ship != 0 : WITHDRAW office -> ship  (window+0xe8 column, dir byte 1).
 *                  qty capped by sell_max[good] AND the ship's free hold
 *                  (hold_capacity/200 - hold_current) — you can only pull in
 *                  what fits.
 *   to_ship == 0 : DEPOSIT  ship -> office  (window+0xec column, dir byte 0).
 *                  qty capped by buy_max[good] only (emptying the ship never
 *                  overflows the office — retail gates warehouse capacity at
 *                  the window, not here).
 *
 * NOTE the deliberate column/array cross-wiring (faithful to retail): the
 * WITHDRAW column reads sell_max and the DEPOSIT column reads buy_max. In this
 * mode the parchment Tick fills window+0x588 (the block-C "sell_max" slot) with
 * "max withdrawable from the office" and window+0x524 ("buy_max") with "max
 * depositable from the ship". So the fields keep their offsets but flip meaning.
 *
 * The opcode follows the partner type exactly as retail's `(type==0)?8:0x1b`
 * arithmetic: ship (0) -> OP_XFER_SHIP, anything else -> OP_XFER_CONVOY. The
 * amount reuses block C's unit math (load-goods pre-scaled ×10, then ×200
 * barrels, then floor-to-×2000 loads) — see trade_window_build_op.
 *
 * Packs partner (ship/convoy idx = window+0xf4) @+8, good @+0xa, owner (the
 * acting merchant DAT_006dfc14) @+0xc, dir @+0xe — the op_xfer_* / warehouse.c
 * layout. Fills *out and returns 1 on a submittable op; returns 0 (leaving
 * *out untouched) when the resolved amount is 0 or `good` is out of range.
 */
int trade_window_build_transfer_op(const trade_parchment_t *w, uint16_t good,
                                   int to_ship, op_t *out);

#endif /* OPENMARE_TRADE_WINDOW_H */
