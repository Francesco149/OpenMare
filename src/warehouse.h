/*
 * warehouse.h — the ship/convoy <-> office (Kontor) cargo transfer: the
 * SECOND synced-Operation family the trade window (CTradeParchment) submits,
 * distinct from the market buy/sell in trade_op.c (quirk #84).
 *
 * When you own an office in the town a ship (or convoy) is docked at, the
 * parchment opens in a "warehouse" mode (partner types ship 0 / convoy 3 /
 * office 5, vs the market modes 1 / 4 / 2) whose buy/sell buttons build these
 * ops instead. A warehouse transfer moves goods between the ship's hold and
 * the office's warehouse WITH NO GOLD AND NO PRICE CURVE — the goods keep
 * their running-average valuation as they move (the receiver folds the
 * sender's per-unit average into its own). It is the free "load / unload my
 * own warehouse" action, the counterpart to buying/selling on the market.
 *
 * Ports (docs/findings/trade-window.md §"Two op families"):
 *   op 0x08  FUN_00538100  ship   <-> office   warehouse_transfer_ship
 *   op 0x1b  FUN_005396b0  convoy <-> office   warehouse_transfer_convoy
 * Both compose the ship cargo primitives (ships.h: ship_stow_cargo /
 * ship_reweigh / ship_mark_dirty) + a per-unit office add-cargo (FUN_004ff6f0,
 * a file-local static here) over the trade_office_t VIEW and the resolve_office
 * seam already defined for the market office ops (trade_op.h trade_world_t).
 *
 * NOT ported here — op 0x09 (FUN_00538210) is the THIRD member of the family
 * but is NOT a goods transfer: it is the ship OUTFITTING transfer (fittings /
 * cannons in the equipment slots ship+0x13c, plus the auxiliary count
 * ship+0x154, moved against the office's fitting inventory office+0x124 /
 * aux office+0x2bc, sized by the fitting weight table 0x672cb4). It re-purposes
 * the op record AGAIN and needs the office fitting-inventory model, so it is a
 * separate future slice — see quirk #85 (which corrects pm101's guess that
 * 9/0x1b were "the convoy/multi variants"; only 0x1b is).
 *
 * Faithful boundary — what is HERE vs deliberately NOT:
 *   HERE: the in-port gate, the office resolve, abs(amount), the hold/stock
 *     clamps (deposit clamps to what the ship holds; withdraw clamps to free
 *     hold then office stock), the whole-unit free-hold floor on the convoy
 *     withdraw, the per-member distribution (deposit dumps each member's whole
 *     hold until the amount is met; withdraw fills each member to a whole unit
 *     of its free hold), the running-average valuation transfer, and the
 *     per-touched-ship reweigh + view-dirty.
 *   NOT here: no towns / no merchant gold are touched at all (this family is
 *     moneyless); the office record is the trade_office_t VIEW (stock +
 *     avg_price + town), resolved through the same seam as the market office
 *     ops; op 0x09 (fittings, above).
 */
#ifndef OPENMARE_WAREHOUSE_H
#define OPENMARE_WAREHOUSE_H

#include <stdint.h>

#include "trade_op.h"   /* trade_world_t, trade_office_t, ships.h, economy.h */

/*
 * op 0x08 (FUN_00538100): move `amount` internal units of `good` between ship
 * `ship_id` and the office the ship's owner holds at the ship's current town
 * (resolved via w->resolve_office). The ship must be in port (status < 4).
 *   office_to_ship == 0 : ship -> office  (deposit; clamp to what the ship holds)
 *   office_to_ship != 0 : office -> ship  (withdraw; clamp to free hold, then
 *                                          to office stock)
 * `amount` is abs()'d (retail negates a negative). Returns the units moved
 * (0 on a bad id, not-in-port, an unresolved/unwired office, or an empty
 * source). A DEVIATION returns the count; retail is void.
 */
int warehouse_transfer_ship(const trade_world_t *w, uint16_t ship_id,
                            uint16_t good, int amount, int office_to_ship);

/* FUN_004ff6f0 — fold `amount` units at a per-unit price into the office's running
 * average (the transfer's building block; exported for the rhost oracle). */
void office_stow_cargo(trade_office_t *o, uint16_t good, int amount, float unit_price);

/*
 * op 0x1b (FUN_005396b0): the same transfer distributed across convoy
 * `convoy_id`'s member ships owned by `owner`, against the office `owner`
 * holds at the convoy's town. Members are walked via ship->next.
 *   deposit  (office_to_ship == 0): dump each owned member's WHOLE hold of
 *     `good` into the office in list order until `amount` is met; the last
 *     member contributes exactly the remainder.
 *   withdraw (office_to_ship != 0): clamp `amount` to office stock, then fill
 *     each owned member to a whole-unit multiple of its free hold (skipping a
 *     member that can't fit even one unit) until the amount or the members run
 *     out; the last member that can hold the remainder takes it whole.
 * Returns the total units moved.
 */
int warehouse_transfer_convoy(const trade_world_t *w, uint16_t convoy_id,
                              uint8_t owner, uint16_t good, int amount,
                              int office_to_ship);

#endif /* OPENMARE_WAREHOUSE_H */
