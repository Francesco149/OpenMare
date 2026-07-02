/*
 * test_economy.c — the town trade-price model (src/economy.c): the
 * piecewise-linear price-curve integrator and the sell/buy price
 * functions (FUN_0052e1d0 / FUN_0052e430; quirks #79/#80).
 *
 * Pure logic, no fixtures. Two kinds of check:
 *   1. econ_area_curve vs an INDEPENDENT dense-sampling integrator (a
 *      different method entirely — 200k-step composite trapezoid).
 *   2. The price functions against hand-computed integer anchors and the
 *      behavioral invariants from the findings (gate, reserve floor,
 *      overshoot premium, specialty surcharge, difficulty scalar, the
 *      buy>sell arbitrage spread).
 *
 * Anchor values are computed with the EXACT float32 base-price/level
 * constants and truncation, so e.g. selling 100 units of a 1.4f-base good
 * across the 2.0->1.4 band is (int)(1.4f * ~170) = 237, NOT 238 — the
 * faithful off-by-one the engine's ftol produces (see the precision note
 * in economy.h). Exact live cross-check against retail awaits a
 * deterministic capture (determinism.md issue #4).
 */
#include <stdio.h>
#include <string.h>

#include "economy.h"

static int failures = 0;
static int total    = 0;

#define EXPECT(cond, fmt, ...) do {                              \
    total++;                                                     \
    if (!(cond)) {                                               \
        failures++;                                              \
        fprintf(stderr, "  FAIL " #cond " — " fmt "\n",          \
                ##__VA_ARGS__);                                  \
    }                                                            \
} while (0)

/* ── independent reference integrator (dense sampling) ────────────────── */

static double M_at(const int32_t T[ECON_NBANDS], const float L[5], double s)
{
    if (s <= 0.0)            return (double)L[0];
    if (s >= (double)T[3])   return (double)L[4];
    double xs[5] = { 0.0, (double)T[0], (double)T[1], (double)T[2], (double)T[3] };
    for (int k = 0; k < ECON_NBANDS; k++) {
        if (s >= xs[k] && s <= xs[k + 1]) {
            double span = xs[k + 1] - xs[k];
            if (span <= 0.0) return (double)L[k + 1];
            return (double)L[k] + ((double)L[k + 1] - (double)L[k]) * (s - xs[k]) / span;
        }
    }
    return (double)L[4];
}

static double ref_area(const int32_t T[ECON_NBANDS], const float L[5],
                       double lo, double hi)
{
    if (hi <= lo) return 0.0;
    const int N = 200000;
    double h = (hi - lo) / N, sum = 0.0;
    for (int i = 0; i < N; i++) {
        double a = lo + i * h, b = a + h;
        sum += (M_at(T, L, a) + M_at(T, L, b)) * 0.5 * h;
    }
    return sum;
}

/* ── a synthetic town that trades everything, clean thresholds ────────── */

static void make_town(econ_town_t *t)
{
    memset(t, 0, sizeof(*t));
    t->flags = ECON_TOWN_TRADES;
    t->specialty = 0xff;                 /* none of goods 0..19 */
    for (int g = 0; g < ECON_NGOODS; g++) {
        t->thr[g][0] = 100;
        t->thr[g][1] = 200;
        t->thr[g][2] = 300;
        t->thr[g][3] = 400;
    }
}

int main(void)
{
    printf("test_economy: town trade-price model (economy.c)\n");

    /* ── 1. good tables sanity ──────────────────────────────────────── */
    EXPECT(econ_barrel_flag[0] == 0 && econ_barrel_flag[6] == 1,
           "grain load-good, spices barrel-good");
    EXPECT(strcmp(econ_good_name[9], "skins") == 0 && econ_base_price[9] > 3.38f
           && econ_base_price[9] < 3.39f, "good 9 = skins, base ~3.3825");
    EXPECT(econ_base_price[11] < econ_base_price[6],
           "timber cheaper than spices");

    /* ── 2. integrator vs independent dense-sample reference ────────── */
    {
        int32_t T[4] = { 100, 200, 300, 400 };
        const float SELL[5] = { 2.0f, 1.4f, 1.0f, 0.7f, 0.5f };
        const float BUY [5] = { 4.0f, 1.5f, 1.0f, 0.8f, 0.6f };
        struct { double lo, hi; } cases[] = {
            {0,100},{0,200},{0,400},{50,350},{350,450},{500,600},
            {-50,250},{-200,50},{0,1000},{120,180},{0,50},{250,260},
        };
        for (unsigned i = 0; i < sizeof(cases)/sizeof(cases[0]); i++) {
            double lo = cases[i].lo, hi = cases[i].hi;
            double a1 = econ_area_curve(T, SELL, lo, hi);
            double r1 = ref_area(T, SELL, lo, hi);
            double a2 = econ_area_curve(T, BUY, lo, hi);
            double r2 = ref_area(T, BUY, lo, hi);
            double tol = 0.05 + (hi - lo) * 1e-4;
            EXPECT(a1 - r1 < tol && r1 - a1 < tol,
                   "SELL area[%g,%g]: got %g ref %g", lo, hi, a1, r1);
            EXPECT(a2 - r2 < tol && r2 - a2 < tol,
                   "BUY area[%g,%g]: got %g ref %g", lo, hi, a2, r2);
        }
        EXPECT(econ_area_curve(T, SELL, 100, 100) == 0.0, "empty range = 0");
        EXPECT(econ_area_curve(T, SELL, 300, 100) == 0.0, "hi<lo = 0");
    }

    /* ── 3. sell anchors (good 6 spices, base 1.4f, T=100/200/300/400) ─ */
    econ_town_t town;
    make_town(&town);
    const float DEF = ECON_SELL_SCARCITY_DEFAULT;

    /* stock 0, amount 100 → band0 2.0->1.4, area ~170, (int)(1.4f*170)=237 */
    EXPECT(econ_price_sell(6, &town, 100, DEF) == 237,
           "sell spices 0/100 = 237 (got %d)", econ_price_sell(6, &town, 100, DEF));
    /* stock 0, amount 200 → +band1 1.4->1.0, area ~290, (int)(1.4f*290)=405 */
    EXPECT(econ_price_sell(6, &town, 200, DEF) == 405,
           "sell spices 0/200 = 405 (got %d)", econ_price_sell(6, &town, 200, DEF));

    /* flat 0.5 tail: stock 500 (>=T3), amount 100 → area 50, (int)(1.4f*50)=69 */
    town.stock[6] = 500;
    EXPECT(econ_price_sell(6, &town, 100, DEF) == 69,
           "sell spices 500/100 (flat tail) = 69 (got %d)",
           econ_price_sell(6, &town, 100, DEF));
    town.stock[6] = 0;

    /* difficulty scalar E64 shifts band0 only: hard<default<easy */
    int s_hard = econ_price_sell(6, &town, 100, ECON_SELL_SCARCITY_HARD);
    int s_easy = econ_price_sell(6, &town, 100, ECON_SELL_SCARCITY_EASY);
    EXPECT(s_hard == 223, "sell hard E64=1.8 = 223 (got %d)", s_hard);
    EXPECT(s_easy == 251, "sell easy E64=2.2 = 251 (got %d)", s_easy);
    EXPECT(s_hard < 237 && 237 < s_easy, "difficulty ordering hard<default<easy");

    /* per-unit price sinks as amount grows (integrates lower bands) */
    {
        double ppu1 = econ_price_sell(6, &town, 100, DEF) / 100.0;
        double ppu4 = econ_price_sell(6, &town, 400, DEF) / 400.0;
        EXPECT(ppu4 < ppu1, "sell avg price/unit falls with quantity (%.3f < %.3f)",
               ppu4, ppu1);
    }

    /* ── 4. buy anchors + edge cases ───────────────────────────────── */
    make_town(&town);
    town.stock[6] = 200;                 /* spices, barrel-good (reserve 200) */
    /* buy 100: post=100, band1 1.5->1.0, area 125, (int)(1.4f*125)=174 */
    EXPECT(econ_price_buy(6, &town, 100) == 174,
           "buy spices 200/100 = 174 (got %d)", econ_price_buy(6, &town, 100));
    int buy_nospec = econ_price_buy(6, &town, 100);

    /* specialty surcharge 1.15x */
    town.specialty = 6;
    EXPECT(econ_price_buy(6, &town, 100) == 201,
           "buy spices w/specialty = 201 (got %d)", econ_price_buy(6, &town, 100));
    EXPECT(econ_price_buy(6, &town, 100) > buy_nospec, "specialty costs more");
    town.specialty = 0xff;

    /* overshoot: stock 250, amount 300 → post -50, flat 4.0 below 0 */
    town.stock[6] = 250;
    EXPECT(econ_price_buy(6, &town, 300) == 906,
           "buy spices 250/300 overshoot = 906 (got %d)", econ_price_buy(6, &town, 300));
    /* overshoot premium: buying 300 (past stock) costs more per unit than
     * buying the 50 that are in easy reach */
    {
        double ppu_over = econ_price_buy(6, &town, 300) / 300.0;
        double ppu_in   = econ_price_buy(6, &town, 50)  / 50.0;
        EXPECT(ppu_over > ppu_in, "overshoot dearer per unit (%.3f > %.3f)",
               ppu_over, ppu_in);
    }

    /* reserve floor: barrel-good below 200 → 0; at 200 → >0 */
    town.stock[6] = 199;
    EXPECT(econ_price_buy(6, &town, 10) == 0, "barrel reserve: 199<200 → no-op");
    town.stock[6] = 200;
    EXPECT(econ_price_buy(6, &town, 10) > 0, "barrel reserve: 200 → trades");

    /* load-good reserve is 2000 (good 0 grain). Use a realistic amount:
     * grain's base is tiny (0.055), so a 10-unit buy in the flat tail
     * legitimately truncates to 0 gold — the reserve GATE is what we're
     * probing, so distinguish it with an amount whose price is clearly >0. */
    town.stock[0] = 1999;
    EXPECT(econ_price_buy(0, &town, 1000) == 0, "load reserve: 1999<2000 → gated no-op");
    town.stock[0] = 2000;
    EXPECT(econ_price_buy(0, &town, 1000) > 0, "load reserve: 2000 → trades");

    /* ── 5. gates & guards ─────────────────────────────────────────── */
    make_town(&town);
    town.stock[6] = 300;
    town.flags = 0;                      /* not a trade partner */
    EXPECT(econ_price_sell(6, &town, 100, DEF) == 0, "sell gated off → 0");
    EXPECT(econ_price_buy(6, &town, 100) == 0, "buy gated off → 0");
    town.flags = ECON_TOWN_TRADES;
    EXPECT(econ_price_sell(6, &town, 0, DEF) == 0, "sell amount<1 → 0");
    EXPECT(econ_price_buy(6, &town, 0) == 0, "buy amount<1 → 0");
    EXPECT(econ_price_sell(99, &town, 10, DEF) == 0, "sell bad good → 0");
    EXPECT(econ_price_sell(6, NULL, 10, DEF) == 0, "sell NULL town → 0");

    /* ── 6. the arbitrage spread: buy dearer than sell at same stock ── */
    {
        make_town(&town);
        town.stock[6] = 250;             /* mid stock, comfortably above reserve */
        int sell = econ_price_sell(6, &town, 50, DEF);
        int buy  = econ_price_buy(6, &town, 50);
        EXPECT(buy > sell, "buy(%d) > sell(%d) at same stock — the trade spread",
               buy, sell);
    }

    /* ── 7. affordability inverse-solver (FUN_0052f3e0) ─────────────── */
    {
        make_town(&town);
        town.stock[6] = 2000;            /* spices barrel-good, well-stocked */
        int desired = 1000;
        int cost0 = econ_price_buy(6, &town, desired);
        EXPECT(cost0 == 840, "solver setup: cost(1000)=840 (got %d)", cost0);

        /* budget 500 (< 840): the largest whole barrel-count that fits is
         * 400 units @ 336; the next barrel-step (600) costs 504 > 500.
         * (Prices carry the float32-truncation off-by-ones of the base
         * economy — cost(400)=336 not 335 because (double)0.6f > 0.6.) */
        {
            int amt = desired, cost = cost0;
            econ_solve_affordable(6, &town, 500, &cost, &amt);
            EXPECT(amt == 400 && cost == 336,
                   "solve budget 500 -> 400 @ 336 (got %d @ %d)", amt, cost);
            EXPECT(cost == econ_price_buy(6, &town, amt),
                   "solver cost == price of its amount");
            EXPECT(amt % 200 == 0, "solver amount is whole barrels");
            EXPECT(cost <= 500, "solver amount is affordable");
            EXPECT(econ_price_buy(6, &town, amt + 200) >= 500,
                   "solver amount is maximal (next barrel unaffordable)");
        }

        /* budget 0 -> nothing */
        {
            int amt = desired, cost = cost0;
            econ_solve_affordable(6, &town, 0, &cost, &amt);
            EXPECT(amt == 0 && cost == 0, "budget 0 -> 0/0 (got %d/%d)", amt, cost);
        }
        /* budget too small for even one barrel -> nothing (the proportional
         * shrink rounds below a unit; faithful to retail's early 0/0) */
        {
            int amt = desired, cost = cost0;
            econ_solve_affordable(6, &town, 1, &cost, &amt);
            EXPECT(amt == 0 && cost == 0, "budget 1 -> 0/0 (got %d/%d)", amt, cost);
        }

        /* invariant sweep: whenever it returns >0, the amount is unit-aligned,
         * <= desired, affordable, cost-consistent, and maximal */
        for (int b = 50; b < cost0; b += 37) {
            int amt = desired, cost = cost0;
            econ_solve_affordable(6, &town, b, &cost, &amt);
            EXPECT(amt % 200 == 0 && amt <= desired,
                   "sweep b=%d: unit-aligned & <= desired (got %d)", b, amt);
            if (amt > 0) {
                EXPECT(econ_price_buy(6, &town, amt) <= b &&
                       cost == econ_price_buy(6, &town, amt),
                       "sweep b=%d: affordable & cost-consistent (%d @ %d)",
                       b, amt, cost);
                if (amt + 200 <= desired)
                    EXPECT(econ_price_buy(6, &town, amt + 200) >= b,
                           "sweep b=%d: maximal", b);
            }
        }
    }

    printf("  %d checks, %d failures\n", total, failures);
    if (failures) { printf("FAIL\n"); return 1; }
    printf("OK\n");
    return 0;
}
