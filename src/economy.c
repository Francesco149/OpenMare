/*
 * economy.c — the town trade-price model. See economy.h for the full
 * spec and docs/findings/trade-window.md for the RE (quirks #79/#80).
 *
 * Ports FUN_0052e1d0 (sell) and FUN_0052e430 (buy) from Patrician3.exe.
 * The good tables are dumped verbatim from the exe:
 *   base prices  0x673a18   ware-unit flags 0x672c14   names 0x6c0bb0[]
 * The referenced-but-unported helpers stay bare VAs so the port ledger
 * doesn't count them: the difficulty init 0x52e0ce (sets E64=this+0x64),
 * the ftol 0x639c28, the op-1 caller 0x537340.
 */
#include "economy.h"

/* base_price[good] @ 0x673a18 — float32 constants, exact IEEE-754 values
 * (grain 0.055 .. skins 3.3825). Order = good id = display order. */
const float econ_base_price[ECON_NGOODS] = {
    0.0550000034f,  /*  0 grain      */
    0.478550017f,   /*  1 meat       */
    0.220050007f,   /*  2 fish       */
    0.173999995f,   /*  3 beer       */
    0.142499998f,   /*  4 salt       */
    0.550000012f,   /*  5 honey      */
    1.39999998f,    /*  6 spices     */
    1.10000002f,    /*  7 wine       */
    1.03400004f,    /*  8 cloth      */
    3.38249993f,    /*  9 skins      */
    0.412499994f,   /* 10 whale oil  */
    0.0275000017f,  /* 11 timber     */
    1.278f,         /* 12 iron goods */
    1.12f,          /* 13 leather    */
    0.440000027f,   /* 14 wool       */
    0.277999997f,   /* 15 pitch      */
    0.440000027f,   /* 16 pig iron   */
    0.220000014f,   /* 17 hemp       */
    0.854999959f,   /* 18 pottery    */
    0.0399000049f,  /* 19 bricks     */
};

/* ware unit @ 0x672c14: 1 = barrel-good, 0 = load-good. */
const uint8_t econ_barrel_flag[ECON_NGOODS] = {
    0, 0, 0, 1, 1, 1, 1, 1, 1, 1,   /*  0..9  */
    1, 0, 1, 1, 0, 1, 0, 0, 1, 0,   /* 10..19 */
};

const char *const econ_good_name[ECON_NGOODS] = {
    "grain", "meat", "fish", "beer", "salt", "honey", "spices", "wine",
    "cloth", "skins", "whale oil", "timber", "iron goods", "leather",
    "wool", "pitch", "pig iron", "hemp", "pottery", "bricks",
};

/* ftol (0x639c28, a CRT helper): x87 fistp with round-toward-zero. C's (int) cast
 * truncates toward zero identically for in-range values. Clamp guards the
 * out-of-range UB (real prices fit int comfortably). */
static int econ_ftol(double v)
{
    if (v >= 2147483647.0) return 2147483647;
    if (v <= -2147483648.0) return (-2147483647 - 1);
    return (int)v;
}

double econ_area_curve(const int32_t T[ECON_NBANDS], const float L[5],
                       double lo, double hi)
{
    if (hi <= lo) return 0.0;

    /* Breakpoint stock levels: s = 0, T0, T1, T2, T3. */
    const double xs[5] = { 0.0, (double)T[0], (double)T[1],
                           (double)T[2], (double)T[3] };
    double area = 0.0;
    double a = lo;

    /* Flat L[0] region for s < 0 (the buy overshoot: units bought beyond
     * the town's stock are priced at the top-scarcity level). */
    if (a < xs[0]) {
        double b = (hi < xs[0]) ? hi : xs[0];
        area += (b - a) * (double)L[0];
        a = b;
    }

    /* Four linear segments [xs[k], xs[k+1]]: L[k] -> L[k+1]. */
    for (int k = 0; k < ECON_NBANDS && a < hi; k++) {
        double x0 = xs[k], x1 = xs[k + 1];
        if (x1 <= a) continue;                 /* wholly to the left */
        double b = (hi < x1) ? hi : x1;
        double span = x1 - x0;
        double m_a, m_b;
        if (span > 0.0) {                      /* linear across the band */
            double slope = ((double)L[k + 1] - (double)L[k]) / span;
            m_a = (double)L[k] + slope * (a - x0);
            m_b = (double)L[k] + slope * (b - x0);
        } else {                               /* degenerate: zero width */
            m_a = (double)L[k];
            m_b = (double)L[k + 1];
        }
        area += (b - a) * (m_a + m_b) * 0.5;   /* trapezoid */
        a = b;
    }

    /* Flat L[4] tail for s >= T3. */
    if (a < hi)
        area += (hi - a) * (double)L[4];

    return area;
}

int econ_price_sell(int good, const econ_town_t *t, int amount,
                    float sell_scarcity)
{
    if (!t || good < 0 || good >= ECON_NGOODS) return 0;
    if (!(t->flags & ECON_TOWN_TRADES))        return 0;   /* town+0x76c bit 0x100 */
    if (amount < 1)                            return 0;

    int stock = t->stock[good];
    if (stock < 0) stock = 0;                              /* edi clamp */

    /* Sell curve: E64, 1.4, 1.0, 0.7, 0.5 (flat 0.5 tail). Selling RAISES
     * town stock, so integrate from stock up to stock+amount. */
    const float L[5] = { sell_scarcity, 1.4f, 1.0f, 0.7f, 0.5f };
    double area = econ_area_curve(t->thr[good], L,
                                  (double)stock, (double)stock + (double)amount);

    return econ_ftol((double)econ_base_price[good] * area);
}

int econ_price_buy(int good, const econ_town_t *t, int amount)
{
    if (!t || good < 0 || good >= ECON_NGOODS) return 0;
    if (!(t->flags & ECON_TOWN_TRADES))        return 0;   /* same gate as sell */
    if (amount < 1)                            return 0;   /* defensive (engine trusts caller) */

    int stock = t->stock[good];
    int reserve = econ_barrel_flag[good] ? ECON_RESERVE_BARREL : ECON_RESERVE_LOAD;
    if (stock < reserve) return 0;                          /* the manual's silent no-op */

    /* Buy curve: 4.0, 1.5, 1.0, 0.8, 0.6 (flat 0.6 tail; flat 4.0 below
     * s=0 for overshoot). Buying LOWERS town stock, so integrate from the
     * post-buy stock up to the current stock. A negative lower bound is
     * the overshoot (bought more than the town holds) — econ_area_curve's
     * s<0 flat-L[0] region prices it at 4.0x. */
    double post = (double)stock - (double)amount;
    const float L[5] = { ECON_BUY_OVERSHOOT_MULT, 1.5f, 1.0f, 0.8f, 0.6f };
    double area = econ_area_curve(t->thr[good], L, post, (double)stock);

    double cost = (double)econ_base_price[good] * area;
    if ((int)t->specialty == good)                          /* town+0x6f0 */
        cost *= (double)ECON_SPECIALTY_SURCHARGE;

    return econ_ftol(cost);
}

/* FUN_0052f3e0 — the buy-price inverse-solver. See economy.h for the
 * contract. Retail's 64-bit __allmul/__alldiv shrink loop keeps the
 * ORIGINAL cost as a fixed divisor (a fixed proportional step budget/cost0
 * per iteration), then grows back one unit at a time capped at the desired
 * amount. */
void econ_solve_affordable(int good, const econ_town_t *t, int budget,
                           int *inout_cost, int *inout_amount)
{
    int amount, cost0, cost, unit;

    if (!t || good < 0 || good >= ECON_NGOODS) {   /* defensive */
        *inout_cost = 0; *inout_amount = 0; return;
    }
    if (budget < 1) {                              /* retail: param_3 < 1 */
        *inout_cost = 0; *inout_amount = 0; return;
    }
    cost0 = *inout_cost;                           /* cost of the desired amount */
    if (cost0 < 1) {                               /* DEVIATION: retail div0 guard
                                                    * (caller passes a >0 price) */
        *inout_cost = 0; *inout_amount = 0; return;
    }
    amount = *inout_amount;
    unit = econ_barrel_flag[good] ? 200 : 2000;    /* whole barrel / load */

    /* shrink: scale the amount by budget/cost0 (64-bit) until affordable */
    for (;;) {
        amount = (int)(((int64_t)amount * (int64_t)budget) / (int64_t)cost0);
        amount = (amount / unit) * unit;           /* down to whole units */
        if (amount == 0) {
            *inout_cost = 0; *inout_amount = 0; return;
        }
        cost = econ_price_buy(good, t, amount);
        if (budget >= cost)
            break;
    }

    /* grow: add whole units while still affordable and <= the desired */
    for (;;) {
        int next = amount + unit;
        *inout_cost = cost;                        /* cost of the current amount */
        if (*inout_amount < next)                  /* would exceed the desired */
            break;
        cost = econ_price_buy(good, t, next);
        if (cost >= budget)                        /* next unit unaffordable */
            break;
        amount = next;
    }
    *inout_amount = amount;
}
