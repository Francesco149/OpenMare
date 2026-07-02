/*
 * trade_window.c — the CTradeParchment op-origination (block C of the
 * parchment key/click handler FUN_004a8cf0). See trade_window.h for the
 * faithful boundary and docs/findings/trade-window.md §"The op-builder"
 * for the RE (opcode jump-table cross-check + the push-adjusted record
 * stores).
 */
#include "trade_window.h"

/*
 * The qty-per-click for the selected button (window+0x520). Retail's switch
 * (0x4a94c2 buy / 0x4a95e7 sell): 0->1, 1->5, 2->50, and the default arm
 * (button 3 "Max", or any other value) uses the per-good Max. `max` is
 * (buy ? buy_max : sell_max)[good].
 */
static int qty_from_button(int button, int max)
{
    switch (button) {
    case 0:  return 1;
    case 1:  return 5;
    case 2:  return 50;
    default: return max;   /* button 3 = per-good Max */
    }
}

int trade_window_build_op(const trade_parchment_t *w, uint16_t good, int buy,
                          op_t *out)
{
    uint32_t opcode;
    int      max, qty, barrel, amount;

    if (good >= ECON_NGOODS)
        return 0;   /* retail only ever loops good in-range (FUN_0040a8f0) */

    /* ── opcode from (partner_type, column) ──────────────────────────────
     * office is special-cased to 0x58/0x59; the ship/convoy split is the
     * engine's `(type != 1) ? +0x18 : 0` branch off a base of 1 (sell) /
     * 2 (buy). So ship(1) -> 1/2, convoy(anything else) -> 0x19/0x1a. */
    if (buy) {
        opcode = (w->partner_type == TRADE_PARTNER_OFFICE) ? OP_OFFICE_BUY
               : (w->partner_type == TRADE_PARTNER_SHIP)   ? OP_SHIP_BUY
                                                           : OP_CONVOY_BUY;
        max = w->buy_max[good];
    } else {
        opcode = (w->partner_type == TRADE_PARTNER_OFFICE) ? OP_OFFICE_SELL
               : (w->partner_type == TRADE_PARTNER_SHIP)   ? OP_SHIP_SELL
                                                           : OP_CONVOY_SELL;
        max = w->sell_max[good];
    }

    /* ── amount: qty-button -> internal stock units ──────────────────────── */
    qty = qty_from_button(w->qty_button, max);
    if (qty > max)              /* clamp to the per-good Max (button 0..2) */
        qty = max;

    barrel = econ_barrel_flag[good];   /* 1 = barrel-good, 0 = load-good */

    if (buy) {
        if (!barrel)
            qty *= TRADE_BARRELS_PER_LOAD;      /* loads -> barrels */
        if (w->partner_type != TRADE_PARTNER_OFFICE) {
            /* hold-capacity clamp (skipped for office trades — retail gates
             * warehouse capacity at the window, not here). capacity is in
             * internal units; /200 gives barrels, matching hold_current. */
            int rem = w->hold_capacity / TRADE_UNITS_PER_BARREL - w->hold_current;
            if (qty > rem)
                qty = rem;
        }
        amount = qty * TRADE_UNITS_PER_BARREL;   /* barrels -> internal units */
        if (!barrel)
            amount = amount / TRADE_UNITS_PER_LOAD * TRADE_UNITS_PER_LOAD;
                                                 /* floor to whole loads */
    } else {
        amount = qty * (barrel ? TRADE_UNITS_PER_BARREL : TRADE_UNITS_PER_LOAD);
    }

    if (amount == 0)
        return 0;   /* retail: `test edi,edi; je` — no op submitted */

    /* ── pack (op_make_trade puts these at good@8 / partner@0xa / owner@0xc
     * / town@0xe): partner = window+0xf4, owner = the acting merchant
     * DAT_006dfc14, town = window+0xf8. ────────────────────────────────── */
    *out = op_make_trade(opcode, amount, good, w->partner_idx,
                         w->player_merchant, w->town_idx);
    return 1;
}

int trade_window_build_transfer_op(const trade_parchment_t *w, uint16_t good,
                                   int to_ship, op_t *out)
{
    uint32_t opcode;
    int      max, qty, barrel, amount;

    if (good >= ECON_NGOODS)
        return 0;

    /* WITHDRAW (office->ship) reads sell_max + clamps to free hold; DEPOSIT
     * (ship->office) reads buy_max, no hold clamp — see the header note on the
     * column/array cross-wiring (window+0x588 vs +0x524 keep their offsets but
     * flip meaning in warehouse mode). */
    max = to_ship ? w->sell_max[good] : w->buy_max[good];

    qty = qty_from_button(w->qty_button, max);
    if (qty > max)                     /* clamp to the per-good Max (button 0..2) */
        qty = max;

    barrel = econ_barrel_flag[good];   /* 1 = barrel-good, 0 = load-good */
    if (!barrel)
        qty *= TRADE_BARRELS_PER_LOAD;      /* loads -> barrels */

    if (to_ship) {
        /* free-hold clamp — the SAME formula as the block-C buy (capacity is in
         * internal units; /200 = barrels, matching hold_current). Faithful
         * edge: an over-capacity ship yields a NEGATIVE rem, so qty goes
         * negative and a negative amount is submitted; the handler's abs()
         * turns it back into a withdraw. Retail does the same — its
         * `test edi,edi; je` skips only an EXACTLY-zero amount, not a negative
         * one (block C's buy builder shares this edge). */
        int rem = w->hold_capacity / TRADE_UNITS_PER_BARREL - w->hold_current;
        if (qty > rem)
            qty = rem;
    }

    amount = qty * TRADE_UNITS_PER_BARREL;   /* barrels -> internal units */
    if (!barrel)
        amount = amount / TRADE_UNITS_PER_LOAD * TRADE_UNITS_PER_LOAD;
                                             /* floor to whole loads */
    if (amount == 0)
        return 0;   /* retail: `test edi,edi; je` — no op submitted */

    /* opcode = (type==0 ship) ? 0x08 : 0x1b — retail's neg/sbb/and-0x13/add-8
     * arithmetic (any non-ship warehouse type resolves to the convoy op). */
    opcode = (w->partner_type == TRADE_PARTNER_SHIP_WH) ? OP_XFER_SHIP
                                                        : OP_XFER_CONVOY;

    /* op_make_transfer packs partner@8 / good@0xa / owner@0xc / dir@0xe:
     * partner = window+0xf4 (ship or convoy idx), owner = the acting merchant
     * DAT_006dfc14, dir = 1 (to ship) / 0 (to office). */
    *out = op_make_transfer(opcode, amount, w->partner_idx, good,
                            w->player_merchant, (uint8_t)(to_ship ? 1 : 0));
    return 1;
}
