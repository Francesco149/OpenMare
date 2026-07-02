/*
 * outfitting.h — the ship OUTFITTING transfer: opcode 0x09, the THIRD member
 * of the trade window's "warehouse" op family (quirk #84/#85) and the one that
 * is NOT a goods move. It installs / removes ship FITTINGS (cannons and
 * upgrades — the 24 equipment slots ship+0x13c) and AUXILIARY units
 * (ship+0x154) against the OFFICE's own fitting inventory (office+0x124 per
 * type, aux pool office+0x2bc), with no gold and no price curve — a free
 * "fit out my ship from my Kontor's armoury" action.
 *
 * Ports FUN_00538210. Kept SEPARATE from warehouse.c (the goods transfer,
 * opcodes 8 + 0x1b) on quirk #85's explicit warning ("do not fold opcode 9
 * into warehouse.c"): it uses a FOURTH interpretation of the op record and the
 * office fitting-inventory model that the goods transfer never touches.
 *
 * Record layout (the fourth reading of the 5 dwords; op_make_outfit /
 * op_outfit_* in op_queue.h pack & read it):
 *   w[1] @+0x04  amount   fitting TYPE 0..5, or >= 6 to select AUXILIARY mode
 *   w[2] @+0x08  town|dir town in the low byte; bit 31 = direction
 *                         (set = REMOVE ship->office, clear = INSTALL office->ship)
 *   w[3] @+0x0c  ship     entity index
 *   w[4] @+0x10  count    number of fittings / aux units to move
 *
 * Fitting model (see ships.h ship_fitting_weight + ship_reweigh):
 *   - a slot holds a fitting TYPE 0..5, or a sentinel >= 6 meaning "no fitting":
 *       6  = the paired-occupied half of a HEAVY mount (weight >= 2000, which
 *            claims an even+odd slot PAIR — the type in the even half, 6 in the
 *            odd half);
 *       7  = a light-mount marker (an empty odd half that flags its even
 *            neighbour as a preferred LIGHT-fitting mount point);
 *       0xff= a generic empty slot.
 *   - LIGHT fittings (weight < 2000) fill single slots: first any even slot
 *     whose odd partner is 7, then any remaining empty slot.
 *   - the office's per-type inventory is WEIGHT-denominated: installing one
 *     fitting subtracts weight[type] from office->fitting_stock[type], removing
 *     one adds it back, and the available count is fitting_stock[type] /
 *     weight[type]. The aux pool office->aux_pool is a plain count (each aux
 *     unit consumes 10 of the ship's hold, so an install is also capped at
 *     free_hold / 10).
 *
 * Faithful boundary — what is HERE vs deliberately NOT:
 *   HERE: the in-port + town-match gates, the office resolve (the same
 *     w->resolve_office seam the warehouse/office ops use), the install/remove
 *     direction, the fitting-vs-aux split, the light/heavy slot placement + the
 *     6/7 sentinels, the office-inventory & free-hold clamps (with retail's
 *     UNSIGNED compare of a signed division — a negative free hold reads as
 *     "unlimited"; quirk #86), the convoy-leader remove gate, and the
 *     mark-dirty(0x10) + reweigh tail.
 *   NOT here: the trade-window builder that ORIGINATES the op (blocks A/B of
 *     FUN_004a8cf0 — a seam, as for the goods transfer); the office record
 *     itself (a trade_office_t VIEW — office->fitting_stock / aux_pool are the
 *     two fields this reads); retail's provably-redundant second light-remove
 *     pass (omitted — see outfitting.c).
 */
#ifndef OPENMARE_OUTFITTING_H
#define OPENMARE_OUTFITTING_H

#include <stdint.h>

#include "trade_op.h"   /* trade_world_t, trade_office_t, ships.h */

/* Fitting types 0..5; an `amount` >= this selects auxiliary mode. */
#define OUTFIT_NFITTINGS 6

/*
 * op 0x09 (FUN_00538210): install (`strip == 0`, office -> ship) or remove
 * (`strip != 0`, ship -> office) fittings or auxiliary units on ship
 * `ship_id`, against the office the ship's owner holds at the ship's current
 * town (resolved via w->resolve_office). The ship must be in port (status < 4)
 * and its town must equal `town`. `amount` is the fitting TYPE (0..5) or, when
 * >= OUTFIT_NFITTINGS, selects AUXILIARY mode. `count` is how many to move.
 *
 * Remove is additionally blocked (no-op) when the ship is the LEADER of a
 * valid convoy that is not flagged all-same-owner (convoy.flags & 2).
 *
 * Returns the number of fittings / aux units actually moved (0 on a bad id,
 * not-in-port, town mismatch, an unresolved/unwired office, the convoy-leader
 * block, or an empty source / no free slot). A DEVIATION returns the count;
 * retail is void.
 */
int outfit_transfer(const trade_world_t *w, uint16_t ship_id, uint16_t town,
                    int amount, int strip, int count);

#endif /* OPENMARE_OUTFITTING_H */
