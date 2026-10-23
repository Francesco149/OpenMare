/*
 * economy.h — the town trade-price model (the "economy Rosetta stone").
 *
 * Port of the two retail price functions that price every buy/sell in the
 * trade window (CTradeParchment) and in the synced trade Operations:
 *
 *   FUN_0052e1d0  sell price — gold RECEIVED selling `amount` to a town
 *   FUN_0052e430  buy  price — gold PAID   buying  `amount` from a town
 *
 * Both are __thiscall on the fixed economy singleton `0x6de3d8`; the stack
 * args are (int good, int town, int amount). Full RE + the x87 read:
 * docs/findings/trade-window.md §"Price functions — FULLY RESOLVED".
 * Engine quirks #79 (the piecewise-integral model + the sell scarcity
 * variable) and #80 (buy overshoot 4x / reserve floor / specialty 1.15x).
 *
 * The model (both functions):
 *
 *   gold = ftol( base_price[good] * INTEGRAL of M(s) ds )
 *
 * over the stock range the trade MOVES the town through — sell raises the
 * town's stock (stock -> stock+amount), buy lowers it (stock -> stock-
 * amount). M(s) is a continuous piecewise-linear price multiplier with
 * breakpoints at the good's 4 stock thresholds T[0..3]; the engine
 * integrates it trapezoidally (exact, since each segment is linear). The
 * level sets are asymmetric (the arbitrage spread):
 *
 *        s=0    s=T0   s=T1   s=T2   s=T3   s>T3
 *   SELL E64    1.4    1.0    0.7    0.5    0.5     (E64 = sell scarcity, a difficulty var)
 *   BUY  4.0    1.5    1.0    0.8    0.6    0.6
 *
 * Faithful boundary — what is HERE vs deliberately NOT:
 *   HERE (pure, host-tested): the 20-good base-price / barrel-flag / name
 *     tables dumped from the exe; the piecewise-area integrator; both
 *     price functions incl. the buy overshoot (flat 4x below stock 0), the
 *     reserve floor, and the specialty surcharge.
 *   NOT here: the retail 0x9f8-byte town-economy record (DAT_006de508 +
 *     town*0x9f8) is not modeled — econ_town_t is a minimal VIEW carrying
 *     only the fields the price fns read (retail offsets in comments); a
 *     future world-load deserializer maps the real record onto it. The
 *     op-queue handlers that CALL these (0x537340 &c: clamp amount to
 *     cargo/hold, move gold + town stock, embargo/bookkeeping) are their
 *     own slice.
 *
 * Precision: both functions mirror retail's x87 sequence exactly — float32 at every stack spill (slope,
 * intercept, the segment-midpoint multiplier, the running area), 53-bit arithmetic between spills (retail's
 * CW 0x27F), retail's band walk, ftol of the unrounded area*base product. Verified against retail on
 * identical state (rhost shadow, tools/rhost/rh_hooks.c). econ_area_curve below stays the IDEALIZED
 * model (double, exact trapezoids) for analysis; the price functions no longer call it.
 */
#ifndef OPENMARE_ECONOMY_H
#define OPENMARE_ECONOMY_H

#include <stdint.h>

#define ECON_NGOODS 20          /* goodsmgr->[0x14]; base table 0x673a18 has 20 entries */
#define ECON_NBANDS 4           /* T[0..3] per-good stock thresholds */

/* ── the good tables (dumped from Patrician3.exe) ────────────────────── */

/* Per-good base price factor, float32 @ 0x673a18. The economy's value
 * backbone (grain 0.055 .. skins 3.3825). Kept as float so the exact
 * IEEE-754 value participates in the multiply (see the precision note). */
extern const float econ_base_price[ECON_NGOODS];

/* Per-good ware unit @ 0x672c14: 1 = barrel-good (reserve 200), 0 = load-
 * good (reserve 2000). 1 load = 10 barrels = 2000 internal units. */
extern const uint8_t econ_barrel_flag[ECON_NGOODS];

/* Per-good display name, from 0x6c0bb0[good] -> string. Display order
 * (0x698538) is identity 0..19. */
extern const char *const econ_good_name[ECON_NGOODS];

/* ── model constants (all from the exe) ──────────────────────────────── */

/* Sell zero-stock (scarcity) multiplier E64 = *(float*)(this+0x64) =
 * 0x6de43c, a DIFFICULTY VARIABLE set by the init at 0x52e0ce, not a
 * constant (quirk #79). Callers pass the active value; DEFAULT is retail's
 * standard game. */
#define ECON_SELL_SCARCITY_DEFAULT 2.0f  /* 0x673a00 */
#define ECON_SELL_SCARCITY_EASY    2.2f  /* 0x6739fc (difficulty level 0) */
#define ECON_SELL_SCARCITY_HARD    1.8f  /* 0x673a04 (difficulty level >= 2) */

/* Buy-side edge constants (quirk #80). */
#define ECON_BUY_OVERSHOOT_MULT 4.0f     /* 0x6739e8: units beyond stock charged flat 4x */
#define ECON_SPECIALTY_SURCHARGE 1.15f   /* 0x673a7c: buying the town's specialty good */
#define ECON_RESERVE_BARREL 200          /* barrel-goods: town won't sell below 1 barrel */
#define ECON_RESERVE_LOAD   2000         /* load-goods:   town won't sell below 1 load  */

/* town+0x76c bit 0x100 (== byte 0x76d bit 0): "this town is an active
 * trade partner" — the SINGLE flag gating both buy and sell. */
#define ECON_TOWN_TRADES 0x100u

/* ── the town-economy-record VIEW ────────────────────────────────────── */

/* Only the fields the two price functions read out of the retail
 * DAT_006de508 + town*0x9f8 record. A deserializer will populate this. */
typedef struct {
    int32_t  stock[ECON_NGOODS];             /* town+0x04 + good*4    (internal units)     */
    int32_t  thr[ECON_NGOODS][ECON_NBANDS];  /* town+0x4f0+ good*0x10 (4 ascending stock breakpoints) */
    uint8_t  specialty;                      /* town+0x6f0 (byte)     (buy surcharge when == good)     */
    uint32_t flags;                          /* town+0x76c            (test ECON_TOWN_TRADES)          */
} econ_town_t;

/* ── the model ───────────────────────────────────────────────────────── */

/* Exact area under the continuous piecewise-linear multiplier curve
 * defined by thresholds T[0..3] and 5 levels L[0..4] at s = 0,T0,T1,T2,T3
 * (flat L[4] for s >= T3; flat L[0] for s <= 0, which is how the buy side
 * prices "overshoot" below stock 0). Integrated over [lo, hi] (lo may be
 * negative; hi >= lo). Returns 0 if hi <= lo. */
double econ_area_curve(const int32_t T[ECON_NBANDS], const float L[5],
                       double lo, double hi);

/* Gold RECEIVED selling `amount` internal units of `good` to town `t`.
 * `sell_scarcity` is E64 (pass ECON_SELL_SCARCITY_DEFAULT for retail's
 * standard difficulty). Returns 0 when the town isn't a trade partner or
 * amount < 1. FUN_0052e1d0. */
int econ_price_sell(int good, const econ_town_t *t, int amount, float sell_scarcity);

/* Gold PAID buying `amount` internal units of `good` from town `t`.
 * Returns 0 when the town isn't a trade partner, amount < 1, or the town's
 * stock is below its reserve floor (the manual's silent no-op). Applies
 * the flat-4x overshoot for units beyond stock and the 1.15x specialty
 * surcharge. Retail has no amount guard here (an amount <= 0 integrates an empty / reversed range):
 * neither does this. FUN_0052e430. */
int econ_price_buy(int good, const econ_town_t *t, int amount);

/* The buy-price curve INVERSE — retail FUN_0052f3e0, the trade Operation's
 * "buy as much as my money allows" path. Precondition (the caller's, always
 * true where retail invokes it): the desired amount is UNaffordable, i.e.
 * on entry *inout_amount holds the desired amount and *inout_cost its
 * econ_price_buy cost, with budget < *inout_cost. On return *inout_amount /
 * *inout_cost hold the largest whole-unit amount (<= the desired) whose cost
 * fits `budget`, and that exact cost — or 0/0 if not even one whole unit
 * fits. Method (verbatim): a 64-bit proportional shrink to an affordable
 * amount, then a unit-by-unit grow-back. Uses econ_price_buy internally, so
 * it inherits its overshoot / specialty / reserve behavior. */
void econ_solve_affordable(int good, const econ_town_t *t, int budget,
                           int *inout_cost, int *inout_amount);

#endif /* OPENMARE_ECONOMY_H */
