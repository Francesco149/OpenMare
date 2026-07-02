/*
 * test_trade_op.c — the buy/sell trade transaction (src/trade_op.c):
 * FUN_00537340 (op 1 sell) and FUN_00537450 (op 2 buy), composed over the
 * economy price oracle + the ship cargo/load primitives + minimal merchant
 * and town views.
 *
 * The economy/ship pieces are already tested in isolation, so these checks
 * target the COMPOSITION: that the transaction moves exactly what
 * econ_price_* / econ_solve_affordable say, in the right order (pricing
 * reads PRE-trade stock), through the right clamps (cargo / free-hold /
 * town-stock / affordability), behind the right gates (embargo, docked,
 * bounds). Prices themselves aren't re-anchored here — the transaction is
 * checked against a fresh econ_price_* call on a pre-trade snapshot.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "trade_op.h"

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

#define NTOWNS 4
#define NMERCH 3

/* ── a world fixture ── */

typedef struct {
    ships_t          ships;
    econ_town_t      towns[NTOWNS];
    trade_merchant_t merchants[NMERCH];
    trade_world_t    w;
    int              sale_calls, purchase_calls;
    uint16_t         last_book_town, last_book_good;
    int              last_book_money, last_book_amount;
} world_t;

static world_t G;

static void cb_sale(void *ctx, uint16_t town, uint16_t good, int gold, int amount)
{
    world_t *g = (world_t *)ctx;
    g->sale_calls++;
    g->last_book_town = town; g->last_book_good = good;
    g->last_book_money = gold; g->last_book_amount = amount;
}
static void cb_purchase(void *ctx, uint16_t town, uint16_t good, int cost, int amount)
{
    world_t *g = (world_t *)ctx;
    g->purchase_calls++;
    g->last_book_town = town; g->last_book_good = good;
    g->last_book_money = cost; g->last_book_amount = amount;
}

static void world_init(void)
{
    int t, g;
    memset(&G, 0, sizeof(G));
    ships_init(&G.ships);
    for (t = 0; t < NTOWNS; t++) {
        G.towns[t].flags = ECON_TOWN_TRADES;
        G.towns[t].specialty = 0xff;
        for (g = 0; g < ECON_NGOODS; g++) {
            G.towns[t].thr[g][0] = 100;
            G.towns[t].thr[g][1] = 200;
            G.towns[t].thr[g][2] = 300;
            G.towns[t].thr[g][3] = 400;
        }
    }
    G.w.ships = &G.ships;
    G.w.towns = G.towns;
    G.w.town_count = NTOWNS;
    G.w.merchants = G.merchants;
    G.w.merchant_count = NMERCH;
    G.w.sell_scarcity = ECON_SELL_SCARCITY_DEFAULT;
    G.w.book_ctx = &G;
    G.w.record_sale = cb_sale;
    G.w.record_purchase = cb_purchase;
}

/* a docked, empty merchant ship at town `town`, owner `owner`, capacity cap */
static uint16_t mk_trader(uint8_t owner, uint8_t town, uint32_t cap)
{
    uint16_t id = ships_alloc(&G.ships, 0);
    ship_t *e = &G.ships.ships[id];
    e->owner = owner;
    e->town = town;
    e->type = 0;
    e->capacity = cap;
    e->max_health = 6400;
    e->health = 6400;
    return id;
}

/* ── tests ── */

static void test_sell_basic(void)
{
    uint16_t v;
    econ_town_t snap;
    int expected, ret;

    world_init();
    v = mk_trader(0, 0, 100000);
    G.ships.ships[v].wares[6] = 1000;     /* 5 barrels of spices */
    G.merchants[0].gold = 0;

    snap = G.towns[0];                    /* PRE-sale stock (0) */
    expected = econ_price_sell(6, &snap, 400, G.w.sell_scarcity);

    ret = trade_op_sell(&G.w, v, 6, 400, 0);
    EXPECT(ret == 400, "sold 400, got %d", ret);
    EXPECT(G.merchants[0].gold == expected,
           "gold credited exactly econ_price_sell (%d vs %d)",
           G.merchants[0].gold, expected);
    EXPECT(G.towns[0].stock[6] == 400, "town stock raised by amount, got %d",
           G.towns[0].stock[6]);
    EXPECT(G.ships.ships[v].wares[6] == 600, "ship cargo reduced, got %d",
           G.ships.ships[v].wares[6]);
    EXPECT(G.sale_calls == 1 && G.last_book_money == expected &&
           G.last_book_amount == 400 && G.last_book_town == 0,
           "sale bookkeeping seam fired with the right args");
    ships_destroy(&G.ships);
}

static void test_sell_cargo_clamp(void)
{
    uint16_t v;
    int ret;
    world_init();
    v = mk_trader(0, 0, 100000);
    G.ships.ships[v].wares[6] = 300;      /* less than requested */
    G.merchants[0].gold = 0;

    ret = trade_op_sell(&G.w, v, 6, 500, 0);   /* ask 500, only 300 aboard */
    EXPECT(ret == 300, "sell clamps to cargo, got %d", ret);
    EXPECT(G.ships.ships[v].wares[6] == 0, "hold emptied, got %d",
           G.ships.ships[v].wares[6]);
    EXPECT(G.towns[0].stock[6] == 300, "town got the 300, got %d",
           G.towns[0].stock[6]);
    ships_destroy(&G.ships);
}

static void test_sell_gates(void)
{
    uint16_t v;
    world_init();
    v = mk_trader(0, 0, 100000);
    G.ships.ships[v].wares[6] = 1000;

    /* embargo */
    G.merchants[0].embargo = 1u << 0;     /* embargo town 0 */
    EXPECT(trade_op_sell(&G.w, v, 6, 100, 0) == 0, "embargoed sell blocked");
    EXPECT(G.ships.ships[v].wares[6] == 1000, "embargo: no cargo moved");
    G.merchants[0].embargo = 0;

    /* other-town embargo does not block */
    G.merchants[0].embargo = 1u << 1;
    EXPECT(trade_op_sell(&G.w, v, 6, 100, 0) == 100, "embargo of town 1 ≠ town 0");
    G.merchants[0].embargo = 0;

    /* bounds */
    EXPECT(trade_op_sell(&G.w, v, 6, 100, NTOWNS) == 0, "town out of range");
    EXPECT(trade_op_sell(&G.w, v, 20, 100, 0) == 0, "good out of range");
    EXPECT(trade_op_sell(&G.w, 9999, 6, 100, 0) == 0, "ship out of range");

    /* trade-partner flag off: econ_price_sell returns 0, so the sale pays
     * ZERO gold — but the handler STILL moves cargo/stock (retail gates the
     * trade WINDOW on this flag, not the op handler; a non-partner op never
     * reaches here in practice). Faithful, not a guard we add. */
    G.towns[0].flags = 0;
    {
        int gold_before = G.merchants[0].gold;
        int r = trade_op_sell(&G.w, v, 6, 100, 0);
        EXPECT(r == 100, "non-partner sell still moves cargo (retail)");
        EXPECT(G.merchants[0].gold == gold_before,
               "non-partner sell pays 0 gold, was %d now %d",
               gold_before, G.merchants[0].gold);
    }
    ships_destroy(&G.ships);
}

static void test_buy_basic(void)
{
    uint16_t v;
    econ_town_t snap;
    int expected, ret;
    world_init();
    v = mk_trader(0, 0, 10000);
    G.towns[0].stock[6] = 2000;           /* well above the 200 reserve */
    G.merchants[0].gold = 100000;

    snap = G.towns[0];
    expected = econ_price_buy(6, &snap, 400);

    ret = trade_op_buy(&G.w, v, 6, 400, 0);
    EXPECT(ret == 400, "bought 400, got %d", ret);
    EXPECT(G.merchants[0].gold == 100000 - expected,
           "gold debited exactly econ_price_buy (%d, expected -%d)",
           G.merchants[0].gold, expected);
    EXPECT(G.ships.ships[v].wares[6] == 400, "cargo loaded, got %d",
           G.ships.ships[v].wares[6]);
    EXPECT(G.towns[0].stock[6] == 1600, "town stock dropped by amount, got %d",
           G.towns[0].stock[6]);
    EXPECT(G.purchase_calls == 1 && G.last_book_money == expected &&
           G.last_book_amount == 400, "purchase bookkeeping seam fired");
    ships_destroy(&G.ships);
}

static void test_buy_hold_clamp(void)
{
    uint16_t v;
    int ret;
    world_init();
    v = mk_trader(0, 0, 500);              /* tiny hold */
    G.towns[0].stock[6] = 5000;
    G.merchants[0].gold = 1000000;

    ret = trade_op_buy(&G.w, v, 6, 2000, 0);   /* wants 2000, hold fits ~500 */
    EXPECT(ret == 400, "hold-clamped to 400 (500 rounded to a barrel), got %d",
           ret);
    EXPECT(G.ships.ships[v].wares[6] == 400, "loaded the clamped amount");
    ships_destroy(&G.ships);
}

static void test_buy_stock_clamp(void)
{
    uint16_t v;
    int ret;
    world_init();
    v = mk_trader(0, 0, 100000);
    G.towns[0].stock[6] = 600;             /* only 3 barrels available */
    G.merchants[0].gold = 1000000;

    ret = trade_op_buy(&G.w, v, 6, 2000, 0);   /* wants more than exists */
    EXPECT(ret == 600, "stock-clamped to 600, got %d", ret);
    EXPECT(G.towns[0].stock[6] == 0, "town drained to 0, got %d",
           G.towns[0].stock[6]);
    ships_destroy(&G.ships);
}

static void test_buy_affordability(void)
{
    uint16_t v;
    int ret;
    world_init();
    v = mk_trader(0, 0, 100000);
    G.towns[0].stock[6] = 2000;
    G.merchants[0].gold = 500;             /* cost(1000)=840 > 500 -> solver */

    ret = trade_op_buy(&G.w, v, 6, 1000, 0);
    EXPECT(ret == 400, "affordability solver -> 400 barrels, got %d", ret);
    EXPECT(G.merchants[0].gold == 500 - 336,
           "gold spent = solved cost 336, left %d", G.merchants[0].gold);
    EXPECT(G.ships.ships[v].wares[6] == 400, "loaded the affordable amount");
    EXPECT(G.towns[0].stock[6] == 1600, "town stock dropped by 400");
    ships_destroy(&G.ships);
}

static void test_buy_gates(void)
{
    uint16_t v;
    world_init();
    v = mk_trader(0, 0, 100000);
    G.towns[0].stock[6] = 2000;
    G.merchants[0].gold = 100000;

    /* not docked at the target town */
    G.ships.ships[v].town = 1;
    EXPECT(trade_op_buy(&G.w, v, 6, 100, 0) == 0, "must be docked at the town");
    EXPECT(G.towns[0].stock[6] == 2000, "not-docked: no stock moved");
    G.ships.ships[v].town = 0;

    /* embargo */
    G.merchants[0].embargo = 1u << 0;
    EXPECT(trade_op_buy(&G.w, v, 6, 100, 0) == 0, "embargoed buy blocked");
    G.merchants[0].embargo = 0;

    /* zero gold -> solver returns 0/0 -> nothing bought */
    G.merchants[0].gold = 0;
    EXPECT(trade_op_buy(&G.w, v, 6, 100, 0) == 0, "no gold -> no buy");
    EXPECT(G.towns[0].stock[6] == 2000, "broke buyer moved no stock");
    ships_destroy(&G.ships);
}

static void test_roundtrip_spread(void)
{
    /* buy then sell the same barrels at the same town: the merchant loses
     * gold to the arbitrage spread (buy price > sell price). */
    uint16_t v;
    int bought, sold;
    world_init();
    v = mk_trader(0, 0, 100000);
    G.towns[0].stock[6] = 2000;
    G.merchants[0].gold = 100000;

    bought = trade_op_buy(&G.w, v, 6, 400, 0);
    int after_buy = G.merchants[0].gold;
    sold = trade_op_sell(&G.w, v, 6, 400, 0);
    int after_sell = G.merchants[0].gold;

    EXPECT(bought == 400 && sold == 400, "round-tripped 400 barrels");
    EXPECT(after_sell < 100000, "net loss on the spread, ended %d", after_sell);
    EXPECT(after_sell > after_buy, "selling recovered some gold");
    EXPECT(G.towns[0].stock[6] == 2000, "town stock net unchanged, got %d",
           G.towns[0].stock[6]);
    EXPECT(G.ships.ships[v].wares[6] == 0, "ship hold empty again");
    ships_destroy(&G.ships);
}

int main(void)
{
    test_sell_basic();
    test_sell_cargo_clamp();
    test_sell_gates();
    test_buy_basic();
    test_buy_hold_clamp();
    test_buy_stock_clamp();
    test_buy_affordability();
    test_buy_gates();
    test_roundtrip_spread();

    if (failures) {
        fprintf(stderr, "test_trade_op: %d/%d checks FAILED\n", failures, total);
        return 1;
    }
    printf("test_trade_op: all %d checks passed\n", total);
    return 0;
}
