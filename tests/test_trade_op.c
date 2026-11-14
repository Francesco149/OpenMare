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
    uint16_t         last_book_owner, last_book_town, last_book_good;
    int              last_book_money, last_book_amount;
} world_t;

static world_t G;

static void cb_sale(void *ctx, uint16_t owner, uint16_t town, uint16_t good,
                    int gold, int amount)
{
    world_t *g = (world_t *)ctx;
    g->sale_calls++;
    g->last_book_owner = owner; g->last_book_town = town; g->last_book_good = good;
    g->last_book_money = gold; g->last_book_amount = amount;
}
static void cb_purchase(void *ctx, uint16_t owner, uint16_t town, uint16_t good,
                        int cost, int amount)
{
    world_t *g = (world_t *)ctx;
    g->purchase_calls++;
    g->last_book_owner = owner; g->last_book_town = town; g->last_book_good = good;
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

/* a fresh empty convoy moored at `town`, owner `owner` (no convoy allocator is
 * exposed, so grow the array here; ships_destroy frees it) */
static uint16_t mk_convoy(uint8_t owner, uint8_t town)
{
    uint16_t id = G.ships.convoys_size;
    convoy_t *c;
    G.ships.convoys = realloc(G.ships.convoys, (id + 1) * sizeof(convoy_t));
    G.ships.convoys_size = id + 1;
    c = &G.ships.convoys[id];
    memset(c, 0, sizeof(*c));
    c->owner = owner;
    c->town = town;
    c->members = SHIPS_NONE;
    c->next = SHIPS_NONE;
    c->leader = SHIPS_NONE;
    return id;
}

/* push `ship` onto `cv`'s member list (threaded through ship->next) */
static void convoy_add(uint16_t cv, uint16_t ship)
{
    G.ships.ships[ship].convoy = cv;
    G.ships.ships[ship].next = G.ships.convoys[cv].members;
    G.ships.convoys[cv].members = ship;
}

/* an office (Kontor) owned by `owner` sitting in `town` */
static trade_office_t mk_office(uint16_t owner, uint8_t town)
{
    trade_office_t o;
    memset(&o, 0, sizeof(o));
    o.owner = owner;
    o.town = town;
    return o;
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

    /* the op record's amount slot, like retail's op+4: the solve stores 0; a gate leaves it alone */
    {
        int32_t a = 200;
        EXPECT(trade_op_buy_op(&G.w, v, 6, &a, 0) == 0 && a == 0, "unaffordable buy: op amount := 0");
        G.ships.ships[v].town = 1;
        a = 200;
        EXPECT(trade_op_buy_op(&G.w, v, 6, &a, 0) == 0 && a == 200, "not docked: op amount untouched");
        G.ships.ships[v].town = 0;
        a = 400;
        EXPECT(trade_op_sell_op(&G.w, v, 6, &a, 0) == 0 && a == 0, "empty-hold sell: op amount := 0");
    }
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

/* ── convoy trade (FUN_00539300) ── */

static void test_convoy_sell(void)
{
    uint16_t cv, a, b;
    econ_town_t snap;
    int expected, ret;
    world_init();
    cv = mk_convoy(0, 0);
    a = mk_trader(0, 0, 100000);  G.ships.ships[a].wares[6] = 300;
    b = mk_trader(0, 0, 100000);  G.ships.ships[b].wares[6] = 300;
    convoy_add(cv, a);
    convoy_add(cv, b);            /* 600 spices spread over two members */
    G.merchants[0].gold = 0;

    snap = G.towns[0];                       /* PRE-sale stock (0) */
    expected = econ_price_sell(6, &snap, 400, G.w.sell_scarcity);

    ret = trade_op_convoy(&G.w, cv, 0, 6, 400, 0, 1);
    EXPECT(ret == 400, "convoy sold 400 across members, got %d", ret);
    EXPECT(G.merchants[0].gold == expected,
           "convoy sell credits econ_price_sell of the TOTAL (%d vs %d)",
           G.merchants[0].gold, expected);
    EXPECT(G.towns[0].stock[6] == 400, "town stock raised by 400, got %d",
           G.towns[0].stock[6]);
    EXPECT(G.ships.ships[a].wares[6] + G.ships.ships[b].wares[6] == 200,
           "members drained by 400 total, got %d",
           G.ships.ships[a].wares[6] + G.ships.ships[b].wares[6]);
    EXPECT((G.ships.convoys[cv].flags32 & 4u) != 0, "convoy view dirtied");
    EXPECT(G.sale_calls == 1 && G.last_book_amount == 400,
           "one sale booked for the whole quantity");
    ships_destroy(&G.ships);
}

static void test_convoy_sell_owner_filter(void)
{
    uint16_t cv, a, b;
    int ret;
    world_init();
    cv = mk_convoy(0, 0);
    a = mk_trader(0, 0, 100000); G.ships.ships[a].wares[6] = 500;  /* owner 0 */
    b = mk_trader(1, 0, 100000); G.ships.ships[b].wares[6] = 500;  /* owner 1 */
    convoy_add(cv, a);
    convoy_add(cv, b);

    ret = trade_op_convoy(&G.w, cv, 0, 6, 1000, 0, 1);
    EXPECT(ret == 500, "only owner-0 cargo eligible, sold 500, got %d", ret);
    EXPECT(G.ships.ships[b].wares[6] == 500, "other owner's cargo untouched");
    EXPECT(G.towns[0].stock[6] == 500, "town got exactly the eligible 500");
    ships_destroy(&G.ships);
}

static void test_convoy_buy_distributes(void)
{
    uint16_t cv, a, b;
    econ_town_t snap;
    int c1, c2, ret;
    world_init();
    cv = mk_convoy(0, 0);
    a = mk_trader(0, 0, 400);    /* small holds force the buy to span members */
    b = mk_trader(0, 0, 400);
    convoy_add(cv, a);
    convoy_add(cv, b);
    G.towns[0].stock[6] = 4000;
    G.merchants[0].gold = 1000000;

    /* the two 400-chunks price at successively lower stock (buy moves the
     * curve down); their costs sum to the whole-800 integral bar rounding */
    snap = G.towns[0];
    c1 = econ_price_buy(6, &snap, 400); snap.stock[6] -= 400;
    c2 = econ_price_buy(6, &snap, 400); snap.stock[6] -= 400;

    ret = trade_op_convoy(&G.w, cv, 0, 6, 800, 0, 0);
    EXPECT(ret == 800, "convoy bought 800 total, got %d", ret);
    EXPECT(G.ships.ships[a].wares[6] == 400 && G.ships.ships[b].wares[6] == 400,
           "each member loaded 400 (a=%d b=%d)",
           G.ships.ships[a].wares[6], G.ships.ships[b].wares[6]);
    EXPECT(G.merchants[0].gold == 1000000 - (c1 + c2),
           "gold debited the per-member cost sum (%d vs %d)",
           G.merchants[0].gold, 1000000 - (c1 + c2));
    EXPECT(G.towns[0].stock[6] == 3200, "town stock dropped by 800, got %d",
           G.towns[0].stock[6]);
    ships_destroy(&G.ships);
}

static void test_convoy_buy_affordability(void)
{
    /* limited gold drives the inline 32-bit shrink (quirk #83). Check the
     * shrink lands a self-consistent affordable whole-unit amount, rather
     * than pinning its exact iteration count. */
    uint16_t cv, a;
    econ_town_t snap;
    int ret, spent, whole;
    world_init();
    cv = mk_convoy(0, 0);
    a = mk_trader(0, 0, 100000);
    convoy_add(cv, a);
    G.towns[0].stock[6] = 5000;
    G.merchants[0].gold = 500;

    snap = G.towns[0];
    ret = trade_op_convoy(&G.w, cv, 0, 6, 1000, 0, 0);
    spent = 500 - G.merchants[0].gold;
    whole = ((ret / 200) * 200 == ret);      /* keep '%' out of the EXPECT cond */
    EXPECT(ret > 0 && whole, "shrunk to whole barrels, got %d", ret);
    EXPECT(spent <= 500 && G.merchants[0].gold >= 0, "stayed within budget");
    EXPECT(spent == econ_price_buy(6, &snap, ret),
           "gold spent == econ_price_buy(bought) on pre-trade stock (%d vs %d)",
           spent, econ_price_buy(6, &snap, ret));
    EXPECT(G.ships.ships[a].wares[6] == ret, "loaded exactly what was paid for");
    EXPECT(G.towns[0].stock[6] == 5000 - ret, "town stock dropped by bought");
    ships_destroy(&G.ships);
}

static void test_convoy_not_moored(void)
{
    uint16_t cv, a;
    world_init();
    cv = mk_convoy(0, 1);                     /* convoy is at town 1 */
    a = mk_trader(0, 1, 100000); G.ships.ships[a].wares[6] = 500;
    convoy_add(cv, a);

    EXPECT(trade_op_convoy(&G.w, cv, 0, 6, 100, 0, 1) == 0,
           "convoy not moored at the target town: no-op");
    EXPECT(G.ships.ships[a].wares[6] == 500, "no cargo moved");
    EXPECT(G.towns[0].stock[6] == 0, "target town untouched");
    ships_destroy(&G.ships);
}

/* ── office trade (FUN_0053d2b0 / FUN_0053d3c0) ── */

static void test_office_sell(void)
{
    trade_office_t o;
    econ_town_t snap;
    int expected, ret;
    world_init();
    o = mk_office(0, 0);
    o.stock[6] = 1000;
    G.merchants[0].gold = 0;

    snap = G.towns[0];
    expected = econ_price_sell(6, &snap, 400, G.w.sell_scarcity);

    ret = trade_op_office_sell(&G.w, &o, 6, 400);
    EXPECT(ret == 400, "office sold 400, got %d", ret);
    EXPECT(G.merchants[0].gold == expected, "office owner credited price (%d vs %d)",
           G.merchants[0].gold, expected);
    EXPECT(o.stock[6] == 600, "office warehouse drained by 400, got %d", o.stock[6]);
    EXPECT(G.towns[0].stock[6] == 400, "town market got the 400, got %d",
           G.towns[0].stock[6]);
    ships_destroy(&G.ships);
}

static void test_office_sell_clamp_and_fleet(void)
{
    trade_office_t o;
    int ret;
    world_init();

    /* clamp to holdings */
    o = mk_office(0, 0);
    o.stock[6] = 200;
    ret = trade_op_office_sell(&G.w, &o, 6, 500);
    EXPECT(ret == 200, "office sell clamps to holdings, got %d", ret);
    EXPECT(o.stock[6] == 0 && G.towns[0].stock[6] == 200, "moved exactly 200");

    /* fleet-owned office (owner >= merchant_count): stock still moves, no pay */
    world_init();
    o = mk_office(NMERCH, 0);                 /* owner out of the merchant range */
    o.stock[6] = 500;
    ret = trade_op_office_sell(&G.w, &o, 6, 100);
    EXPECT(ret == 100, "fleet office still moves stock, got %d", ret);
    EXPECT(o.stock[6] == 400 && G.towns[0].stock[6] == 100, "stock moved");
    EXPECT(G.sale_calls == 0, "fleet office isn't paid (no sale booked)");
    ships_destroy(&G.ships);
}

static void test_office_buy(void)
{
    trade_office_t o;
    econ_town_t snap;
    int expected, ret;
    world_init();
    o = mk_office(0, 0);                       /* empty warehouse */
    G.towns[0].stock[6] = 2000;
    G.merchants[0].gold = 100000;

    snap = G.towns[0];
    expected = econ_price_buy(6, &snap, 400);

    ret = trade_op_office_buy(&G.w, &o, 6, 400);
    EXPECT(ret == 400, "office bought 400, got %d", ret);
    EXPECT(G.merchants[0].gold == 100000 - expected, "gold debited price (%d vs %d)",
           G.merchants[0].gold, 100000 - expected);
    EXPECT(o.stock[6] == 400, "warehouse loaded 400, got %d", o.stock[6]);
    EXPECT(G.towns[0].stock[6] == 1600, "town market dropped by 400, got %d",
           G.towns[0].stock[6]);
    /* office_add_cargo folds the cost into the running average (empty -> cost/qty) */
    EXPECT(o.avg_price[6] > 0.0f, "average purchase price recorded");
    ships_destroy(&G.ships);
}

static void test_office_buy_clamp_and_afford(void)
{
    trade_office_t o;
    int ret;

    /* stock clamp (whole units) */
    world_init();
    o = mk_office(0, 0);
    G.towns[0].stock[6] = 600;
    G.merchants[0].gold = 1000000;
    ret = trade_op_office_buy(&G.w, &o, 6, 2000);
    EXPECT(ret == 600, "office buy stock-clamped to 600, got %d", ret);
    EXPECT(G.towns[0].stock[6] == 0 && o.stock[6] == 600, "town drained into office");

    /* affordability solver (same economy as the ship buy: 1000 -> 400 @ 336) */
    world_init();
    o = mk_office(0, 0);
    G.towns[0].stock[6] = 2000;
    G.merchants[0].gold = 500;
    ret = trade_op_office_buy(&G.w, &o, 6, 1000);
    EXPECT(ret == 400, "office buy affordability -> 400, got %d", ret);
    EXPECT(G.merchants[0].gold == 500 - 336, "spent solved cost 336, left %d",
           G.merchants[0].gold);
    EXPECT(o.stock[6] == 400, "warehouse got the affordable amount");

    /* the op record's amount slot (retail op+4): the solve stores its result, 0 when nothing fits */
    {
        int32_t a = 1000;
        world_init();
        o = mk_office(0, 0);
        G.towns[0].stock[6] = 2000;
        G.merchants[0].gold = 500;
        EXPECT(trade_op_office_buy_op(&G.w, &o, 6, &a, 0) == 400 && a == 400, "office buy: op amount := 400");
        G.merchants[0].gold = 0;
        a = 200;
        EXPECT(trade_op_office_buy_op(&G.w, &o, 6, &a, 0) == 0 && a == 0, "unaffordable office buy: op amount := 0");
        a = 5000;
        EXPECT(trade_op_office_sell_op(&G.w, &o, 6, &a, 0) == 400 && a == 400, "office sell clamp: op amount := 400");
        /* the op's town prices the sale; the office's own town takes the stock */
        {
            int t0 = G.towns[0].stock[6], t1 = G.towns[1].stock[6];
            o.stock[6] = 200;
            a = 200;
            trade_op_office_sell_op(&G.w, &o, 6, &a, 1);
            EXPECT(G.towns[0].stock[6] == t0 + 200 && G.towns[1].stock[6] == t1,
                   "office sell: stock lands in the office's town, not the op's");
        }
    }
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
    test_convoy_sell();
    test_convoy_sell_owner_filter();
    test_convoy_buy_distributes();
    test_convoy_buy_affordability();
    test_convoy_not_moored();
    test_office_sell();
    test_office_sell_clamp_and_fleet();
    test_office_buy();
    test_office_buy_clamp_and_afford();

    if (failures) {
        fprintf(stderr, "test_trade_op: %d/%d checks FAILED\n", failures, total);
        return 1;
    }
    printf("test_trade_op: all %d checks passed\n", total);
    return 0;
}
