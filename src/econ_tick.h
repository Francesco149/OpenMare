/*
 * econ_tick.h — the daily/weekly/monthly TOWN + OFFICE economic tick
 * (the case-0 "once per day" callee FUN_005315c0 and its cluster).
 *
 * This is the economic heart of the world simulation: the per-day pass that
 * accumulates each office's income into its owning merchant + the town's
 * civic ledger, rolls the weekly/monthly windows, and decays the AI
 * per-(merchant,town) standing float. Ported verbatim from:
 *
 *   FUN_005315c0  driver (this=GAME_WORLD, param=is_new_week) — quirk #63
 *     ├─ FUN_0052a020  monthly per-town  (day-of-month==1)      -> econ_tick_town_monthly
 *     │     └─ FUN_004f9220  per-(merchant,town) favour decay    -> econ_merchant_favour_decay
 *     ├─ FUN_00500820  daily  per-office                         -> econ_tick_office_daily
 *     ├─ FUN_005006f0  weekly per-office (is_new_week)           -> econ_tick_office_weekly
 *     │     └─ FUN_00529f90  categorized town-ledger accumulator -> econ_tick_town_stat
 *     └─ FUN_00529f90  weekly per-town stat (is_new_week)        -> econ_tick_town_stat
 *
 * The functions operate DIRECTLY on the retail byte-image records that
 * worldsave/worldstate load (docs/findings/save-game-format.md): the 0x9f8
 * town record (GAME_WORLD+0x68), the 0x44c office record (GAME_WORLD+0x74),
 * and the 0x650 merchant record (GAME_WORLD+0x78). That keeps the byte
 * image the single ground truth — no re-modeling, no mapping bug. All field
 * offsets/widths/signedness are from a byte-level r2 read cross-checked
 * against Ghidra (docs/decompiled/by-address/{5315c0,52a020,500820,5006f0,
 * 529f90,4f9220}.c) and, where p3-lib names them, /opt/src/ref/p3-lib.
 *
 * Retail reaches GAME_WORLD via fixed-address globals (towns 0x6de508 =
 * +0x68, merchant array 0x6de4a0+0x78, merchant_count 0x6de4aa = +0xa,
 * sim tick 0x6de4b4 = +0x14). The port has no fixed GAME_WORLD, so every
 * entry point takes the gameworld_t whose .towns/.offices/.merchants raw
 * pointers + counts + tick stand in for those globals.
 *
 * See docs/findings/game-world-tick.md §"FUN_005315c0 — the daily economy
 * tick, PORTED" and quirk #96.
 */
#ifndef OPENMARE_ECON_TICK_H
#define OPENMARE_ECON_TICK_H

#include <stdint.h>
#include "worldtick.h"   /* gameworld_t, GAMEWORLD_*_STRIDE, gameworld_date_from_tick */

/*
 * The driver — FUN_005315c0. Runs one game-day's town/office economic pass
 * over gw's loaded records. `is_new_week` = (tick % 1792 == 0), supplied by
 * the tick dispatcher (worldtick_advance case 0). The monthly block gates on
 * day-of-month == 1, which retail reads from GAME_WORLD+0x0 (recomputed from
 * tick by FUN_005310d0 just before this callee); the port derives it from
 * gameworld_date_from_tick(gw->tick).day == 1 — byte-identical, since +0x0's
 * day byte IS that computation.
 *
 * A no-op when gw is NULL, gw->towns is NULL, or gw->town_count == 0 (the
 * new-game state before a world is loaded — same inert boundary the other
 * count-gated hooks keep).
 */
void econ_tick_case0(gameworld_t *gw, int is_new_week);

/* --- the individual sub-steps (exposed for host testing) --- */

/* FUN_00500820 — daily per-office. `office` -> a 0x44c record. Accumulates
 * (office.f0x2d2 + office.f0x2d4 + 1) * town.f0x2c6 into the owning
 * merchant's turnover pair (+0x4a4/+0x4a8) and the office's weekly window
 * (+0x438); office.f0x2d4 * town.f0x2c6 into merchant+0x4d4. `town.f0x2c6`
 * is read from the office's town (towns[office.f0x2c6]). */
void econ_tick_office_daily(gameworld_t *gw, uint8_t *office);

/* FUN_005006f0 — weekly per-office. Shifts each this-week accumulator slot
 * into its last-week slot (dst = src+4), halves office+0x438 (signed, toward
 * zero), feeds the half into the office's town ledger as category 0 (if >0),
 * then zeroes the this-week slots. */
void econ_tick_office_weekly(gameworld_t *gw, uint8_t *office);

/* FUN_0052a020 — monthly per-town. If the town's special merchant
 * (town+0x6f1) is valid and the town's balance
 * (town+0x754 - town+0x73c - town+0x710 + town+0x728) is positive, decays
 * that merchant's per-town favour by balance/2. Then rolls the 11-dword
 * this-month ledger block (town+0x704..) into the last-month block
 * (town+0x730..), zeroing the source. */
void econ_tick_town_monthly(gameworld_t *gw, uint8_t *town);

/* FUN_00529f90 — the categorized town-ledger accumulator (this=town).
 * `amount` into town+0x704+cat*4 (cat < 0xb); cat < 5 also adds to the
 * running total town+0x700, cat 5..10 subtract; cat==2 additionally
 * maintains the ~84-day (0x5400-tick) windowed sum town+0x6f4, its last-
 * update day-stamp packed into town+0x6f8's high 3 bytes (low byte = the
 * weekly-average weight, preserved). `tick` = gw->tick (the window clock). */
void econ_tick_town_stat(uint8_t *town, int32_t amount, uint32_t cat,
                         uint32_t tick);

/* FUN_004f9220 — decay the merchant's per-(merchant,town) standing float at
 * merchant + 0x120 + slot*0xc: minus 10.0 if amount >= 1000000, else minus
 * amount*0.0001. `slot` = the town's canonical index (town+0x2c0). */
void econ_merchant_favour_decay(uint8_t *merchant, uint8_t slot,
                                uint32_t amount);

/*
 * Hook wiring — the tick dispatcher's fn_005315c0 slot is a bare
 * void(*)(int is_new_week) (retail's this=GAME_WORLD is a fixed global, so
 * no gw is threaded through). econ_tick_bind() records the live gameworld_t
 * (the same one worldtick_step mutates); econ_tick_hook_005315c0() is the
 * function to install into worldtick_hooks_t.fn_005315c0. Unbound (NULL) =>
 * a safe no-op, so leaving the hook installed for a not-yet-loaded new game
 * costs nothing.
 */
void econ_tick_bind(gameworld_t *gw);
void econ_tick_hook_005315c0(int is_new_week);

#endif /* OPENMARE_ECON_TICK_H */
