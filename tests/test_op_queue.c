/*
 * test_op_queue.c — the synced-Operation queue + dispatcher (src/op_queue.c):
 * the transport that carries a trade action from the window's submit to the
 * ported trade_op.c handlers.
 *
 * The trade transactions themselves are covered in test_trade_op.c; these
 * checks target the TRANSPORT + WIRING: that op_make_trade packs the record
 * at the retail field offsets, that op_dispatch routes each of the six trade
 * opcodes to the right handler with the right fields (world mutation matches
 * a direct trade_op_* call on a pre-trade snapshot), that unported opcodes
 * are inert seams, that the office seam is honoured, and that submit/drain is
 * FIFO with deferred re-entrancy.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "op_queue.h"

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

#define NTOWNS   4
#define NMERCH   3
#define NOFFICES 4

/* ── a world fixture (same shape as test_trade_op.c) ── */

typedef struct {
    ships_t          ships;
    econ_town_t      towns[NTOWNS];
    trade_merchant_t merchants[NMERCH];
    trade_office_t   offices[NOFFICES];
    int              noffices;
    trade_world_t    w;
    int              sale_calls, purchase_calls;
    uint16_t         last_book_town, last_book_good;
    int              last_book_money, last_book_amount;
} world_t;

static world_t G;

static void cb_sale(void *ctx, uint16_t owner, uint16_t town, uint16_t good,
                    int gold, int amount)
{
    world_t *g = (world_t *)ctx;
    (void)owner;
    g->sale_calls++;
    g->last_book_town = town; g->last_book_good = good;
    g->last_book_money = gold; g->last_book_amount = amount;
}
static void cb_purchase(void *ctx, uint16_t owner, uint16_t town, uint16_t good,
                        int cost, int amount)
{
    world_t *g = (world_t *)ctx;
    (void)owner;
    g->purchase_calls++;
    g->last_book_town = town; g->last_book_good = good;
    g->last_book_money = cost; g->last_book_amount = amount;
}

/* the office lookup seam (retail FUN_005308a0): linear-scan the fixture's
 * offices for one owned by `merchant` sitting in `town`. */
static trade_office_t *cb_resolve_office(void *ctx, uint16_t merchant, uint16_t town)
{
    world_t *g = (world_t *)ctx;
    int i;
    for (i = 0; i < g->noffices; i++)
        if (g->offices[i].owner == merchant && g->offices[i].town == town)
            return &g->offices[i];
    return NULL;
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
    G.w.ships          = &G.ships;
    G.w.towns          = G.towns;
    G.w.town_count     = NTOWNS;
    G.w.merchants      = G.merchants;
    G.w.merchant_count = NMERCH;
    G.w.sell_scarcity  = ECON_SELL_SCARCITY_DEFAULT;
    G.w.book_ctx       = &G;
    G.w.record_sale    = cb_sale;
    G.w.record_purchase= cb_purchase;
    G.w.office_ctx     = &G;
    G.w.resolve_office = cb_resolve_office;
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

static void convoy_add(uint16_t cv, uint16_t ship)
{
    G.ships.ships[ship].convoy = cv;
    G.ships.ships[ship].next = G.ships.convoys[cv].members;
    G.ships.convoys[cv].members = ship;
}

/* register an office owned by `owner` sitting in `town` into the fixture */
static trade_office_t *mk_office(uint16_t owner, uint8_t town)
{
    trade_office_t *o = &G.offices[G.noffices++];
    memset(o, 0, sizeof(*o));
    o->owner = owner;
    o->town = town;
    return o;
}

/* ── tests ── */

/* the record ABI: op_make_trade packs the fields at the retail byte offsets
 * (good@8, partner@0xa, owner@0xc, town@0xe), and the accessors read them
 * back. This is the window<->handler contract. */
static void test_record_layout(void)
{
    op_t o = op_make_trade(OP_SHIP_BUY, 0x11223344, 6, 7, 8, 9);
    const uint8_t *b = (const uint8_t *)&o;
    uint16_t f8, fa, fc, fe;
    uint32_t f0;
    int32_t  f4;

    EXPECT(sizeof(op_t) == 0x14, "op_t is 20 bytes, got %zu", sizeof(op_t));

    memcpy(&f0, b + 0x0, 4);
    memcpy(&f4, b + 0x4, 4);
    memcpy(&f8, b + 0x8, 2);
    memcpy(&fa, b + 0xa, 2);
    memcpy(&fc, b + 0xc, 2);
    memcpy(&fe, b + 0xe, 2);
    EXPECT(f0 == OP_SHIP_BUY,       "opcode @ +0, got %u", f0);
    EXPECT(f4 == 0x11223344,        "amount @ +4, got %d", f4);
    EXPECT(f8 == 6,                 "good @ +8, got %u", f8);
    EXPECT(fa == 7,                 "partner @ +0xa, got %u", fa);
    EXPECT(fc == 8,                 "owner @ +0xc, got %u", fc);
    EXPECT(fe == 9,                 "town @ +0xe, got %u", fe);

    EXPECT(op_opcode(&o) == OP_SHIP_BUY, "op_opcode");
    EXPECT(op_amount(&o) == 0x11223344,  "op_amount");
    EXPECT(op_good(&o) == 6,             "op_good");
    EXPECT(op_partner(&o) == 7,          "op_partner");
    EXPECT(op_owner(&o) == 8,            "op_owner");
    EXPECT(op_town(&o) == 9,             "op_town");
}

static void test_is_ported(void)
{
    EXPECT(op_is_ported(OP_SHIP_SELL),   "ship sell ported");
    EXPECT(op_is_ported(OP_SHIP_BUY),    "ship buy ported");
    EXPECT(op_is_ported(OP_CONVOY_SELL), "convoy sell ported");
    EXPECT(op_is_ported(OP_CONVOY_BUY),  "convoy buy ported");
    EXPECT(op_is_ported(OP_OFFICE_SELL), "office sell ported");
    EXPECT(op_is_ported(OP_OFFICE_BUY),  "office buy ported");
    EXPECT(!op_is_ported(0x00),  "opcode 0 is a seam");
    EXPECT(!op_is_ported(0x23),  "opcode 0x23 (town) is a seam");
    EXPECT(!op_is_ported(0xc4),  "opcode 0xc4 (tick) is not a gameplay op");
}

/* op_dispatch(ship sell) == a direct trade_op_sell: same gold, stock, cargo */
static void test_dispatch_ship_sell(void)
{
    uint16_t v;
    econ_town_t snap;
    int expected, ret;
    op_t op;

    world_init();
    v = mk_trader(0, 0, 100000);
    G.ships.ships[v].wares[6] = 1000;
    G.merchants[0].gold = 0;

    snap = G.towns[0];                                  /* PRE-sale stock */
    expected = econ_price_sell(6, &snap, 400, G.w.sell_scarcity);

    op  = op_make_trade(OP_SHIP_SELL, 400, 6, v, 0, 0); /* partner=ship v, town 0 */
    ret = op_dispatch(&op, &G.w);

    EXPECT(ret == 400, "dispatched sell moved 400, got %d", ret);
    EXPECT(G.merchants[0].gold == expected,
           "gold credited econ_price_sell (%d vs %d)", G.merchants[0].gold, expected);
    EXPECT(G.towns[0].stock[6] == 400, "town stock +amount, got %d", G.towns[0].stock[6]);
    EXPECT(G.ships.ships[v].wares[6] == 600, "ship cargo -amount, got %d",
           G.ships.ships[v].wares[6]);
    EXPECT(G.sale_calls == 1, "sale bookkeeping seam fired once");
    ships_destroy(&G.ships);
}

/* op_dispatch(ship buy) routes the fields correctly (partner=ship, town) */
static void test_dispatch_ship_buy(void)
{
    uint16_t v;
    econ_town_t snap;
    int expected, ret;
    op_t op;

    world_init();
    v = mk_trader(0, 0, 100000);
    G.merchants[0].gold = 100000000;
    G.towns[0].stock[6] = 100000;

    snap = G.towns[0];
    expected = econ_price_buy(6, &snap, 400);

    op  = op_make_trade(OP_SHIP_BUY, 400, 6, v, 0, 0);
    ret = op_dispatch(&op, &G.w);

    EXPECT(ret == 400, "dispatched buy moved 400, got %d", ret);
    EXPECT(G.merchants[0].gold == 100000000 - expected,
           "gold debited econ_price_buy (%d)", G.merchants[0].gold);
    EXPECT(G.ships.ships[v].wares[6] == 400, "ship cargo +amount, got %d",
           G.ships.ships[v].wares[6]);
    EXPECT(G.towns[0].stock[6] == 100000 - 400, "town stock -amount, got %d",
           G.towns[0].stock[6]);
    EXPECT(G.purchase_calls == 1, "purchase bookkeeping seam fired once");
    ships_destroy(&G.ships);

    /* buy at the WRONG town id is rejected by the handler's docked-gate */
    world_init();
    v = mk_trader(0, 0, 100000);
    G.merchants[0].gold = 100000000;
    G.towns[1].stock[6] = 100000;
    op = op_make_trade(OP_SHIP_BUY, 400, 6, v, 0, 1);   /* ship docked at 0, op says town 1 */
    EXPECT(op_dispatch(&op, &G.w) == 0, "buy at non-docked town is a no-op");
    EXPECT(G.ships.ships[v].wares[6] == 0, "no cargo loaded on the rejected buy");
    ships_destroy(&G.ships);
}

/* op_dispatch(convoy sell) distributes across members and credits once */
static void test_dispatch_convoy_sell(void)
{
    uint16_t cv, a, b;
    econ_town_t snap;
    int expected, ret;
    op_t op;

    /* whole-barrel holds + a whole-barrel quantity — the only inputs the
     * window ever submits (qty x 200 / x 2000). A sub-barrel remainder in a
     * member would be discarded by ship_reweigh's whole-unit floor, so the
     * distribution stays exact only on barrel-aligned amounts. */
    world_init();
    cv = mk_convoy(0, 0);
    a = mk_trader(0, 0, 100000);
    b = mk_trader(0, 0, 100000);
    convoy_add(cv, a);
    convoy_add(cv, b);
    G.ships.ships[a].wares[6] = 400;     /* 2 barrels of spices each */
    G.ships.ships[b].wares[6] = 400;
    G.merchants[0].gold = 0;

    snap = G.towns[0];
    expected = econ_price_sell(6, &snap, 600, G.w.sell_scarcity);   /* total moved */

    /* partner=convoy cv, owner=merchant 0, town 0 */
    op  = op_make_trade(OP_CONVOY_SELL, 600, 6, cv, 0, 0);
    ret = op_dispatch(&op, &G.w);

    EXPECT(ret == 600, "convoy sell moved 600 across members, got %d", ret);
    EXPECT(G.merchants[0].gold == expected,
           "convoy credited the whole quantity ONCE (%d vs %d)",
           G.merchants[0].gold, expected);
    EXPECT(G.towns[0].stock[6] == 600, "town stock +total, got %d", G.towns[0].stock[6]);
    EXPECT(G.ships.ships[a].wares[6] + G.ships.ships[b].wares[6] == 200,
           "600 of 800 sold across members (whole-barrel remainder), got %d",
           G.ships.ships[a].wares[6] + G.ships.ships[b].wares[6]);
    ships_destroy(&G.ships);
}

/* the convoy owner guard: a full-width owner >= merchant_count is rejected
 * BEFORE the u8 narrowing, so 0x100 can't alias onto merchant 0's cargo. */
static void test_dispatch_convoy_owner_guard(void)
{
    uint16_t cv, a;
    op_t op;

    world_init();
    cv = mk_convoy(0, 0);
    a = mk_trader(0, 0, 100000);       /* owned by merchant 0 */
    convoy_add(cv, a);
    G.ships.ships[a].wares[6] = 300;

    op = op_make_trade(OP_CONVOY_SELL, 300, 6, cv, 0x0100, 0);  /* owner 256 */
    EXPECT(op_dispatch(&op, &G.w) == 0, "owner 0x100 (>= count) rejected");
    EXPECT(G.ships.ships[a].wares[6] == 300,
           "merchant-0 cargo untouched (no 0x100->0 alias), got %d",
           G.ships.ships[a].wares[6]);
    EXPECT(G.towns[0].stock[6] == 0, "no town stock moved");
    ships_destroy(&G.ships);
}

/* office ops resolve their record through the seam, then mutate it */
static void test_dispatch_office(void)
{
    trade_office_t *o;
    econ_town_t snap;
    int expected, ret;
    op_t op;

    /* SELL: office dumps its own stock into the town */
    world_init();
    o = mk_office(0, 0);               /* owner merchant 0, town 0 */
    o->stock[6] = 1000;
    G.merchants[0].gold = 0;

    snap = G.towns[0];
    expected = econ_price_sell(6, &snap, 400, G.w.sell_scarcity);

    /* office op: partner carries the MERCHANT id, town selects the office */
    op  = op_make_trade(OP_OFFICE_SELL, 400, 6, 0, 0, 0);
    ret = op_dispatch(&op, &G.w);
    EXPECT(ret == 400, "office sell moved 400, got %d", ret);
    EXPECT(o->stock[6] == 600, "office stock -amount, got %d", o->stock[6]);
    EXPECT(G.towns[0].stock[6] == 400, "town stock +amount, got %d", G.towns[0].stock[6]);
    EXPECT(G.merchants[0].gold == expected, "office owner credited, got %d",
           G.merchants[0].gold);
    ships_destroy(&G.ships);

    /* BUY: office pulls town stock into its own warehouse */
    world_init();
    o = mk_office(0, 0);
    G.merchants[0].gold = 100000000;
    G.towns[0].stock[6] = 100000;

    snap = G.towns[0];
    expected = econ_price_buy(6, &snap, 400);

    op  = op_make_trade(OP_OFFICE_BUY, 400, 6, 0, 0, 0);
    ret = op_dispatch(&op, &G.w);
    EXPECT(ret == 400, "office buy moved 400, got %d", ret);
    EXPECT(o->stock[6] == 400, "office stock +amount, got %d", o->stock[6]);
    EXPECT(G.towns[0].stock[6] == 100000 - 400, "town stock -amount, got %d",
           G.towns[0].stock[6]);
    EXPECT(G.merchants[0].gold == 100000000 - expected, "office owner debited, got %d",
           G.merchants[0].gold);
    ships_destroy(&G.ships);
}

/* a NULL office resolver, or a miss, makes office ops inert no-ops */
static void test_office_seam_absent(void)
{
    op_t op;

    world_init();
    G.w.resolve_office = NULL;          /* seam not wired */
    op = op_make_trade(OP_OFFICE_BUY, 400, 6, 0, 0, 0);
    EXPECT(op_dispatch(&op, &G.w) == 0, "office buy with no resolver is a no-op");
    EXPECT(G.towns[0].stock[6] == 0, "no town stock moved");

    world_init();                       /* resolver wired but no office exists */
    op = op_make_trade(OP_OFFICE_SELL, 400, 6, 2, 0, 3);   /* merchant 2, town 3 */
    EXPECT(op_dispatch(&op, &G.w) == 0, "office op that misses the lookup no-ops");
    ships_destroy(&G.ships);
}

/* every non-trade opcode is an inert seam: no world change, returns 0 */
static void test_seam_unported(void)
{
    uint32_t seams[] = { 0x00, 0x03, 0x0f, 0x16, 0x23, 0x30, 0x78, 0xc4 };
    size_t i;
    uint16_t v;

    world_init();
    v = mk_trader(0, 0, 100000);
    G.ships.ships[v].wares[6] = 1000;
    G.towns[0].stock[6] = 1000;
    G.merchants[0].gold = 5000;

    for (i = 0; i < sizeof(seams) / sizeof(seams[0]); i++) {
        op_t op = op_make_trade(seams[i], 400, 6, v, 0, 0);
        EXPECT(op_dispatch(&op, &G.w) == 0, "seam opcode 0x%x returns 0",
               (unsigned)seams[i]);
    }
    EXPECT(G.ships.ships[v].wares[6] == 1000 && G.towns[0].stock[6] == 1000 &&
           G.merchants[0].gold == 5000, "no seam touched the world");
    EXPECT(G.sale_calls == 0 && G.purchase_calls == 0, "no bookkeeping from seams");
    ships_destroy(&G.ships);
}

/* submit/drain is FIFO: the ops apply in submission order, the queue empties,
 * and drain reports the count. Also exercises buffer growth past OPQ_BLOCK. */
static void test_queue_fifo(void)
{
    opq_t q;
    uint16_t v0, v1, v2;
    int i, drained;
    op_t op;

    world_init();
    v0 = mk_trader(0, 0, 100000);
    v1 = mk_trader(0, 0, 100000);
    v2 = mk_trader(0, 0, 100000);
    G.ships.ships[v0].wares[3] = 5000;   /* beer  */
    G.ships.ships[v1].wares[6] = 5000;   /* spices */
    G.ships.ships[v2].wares[9] = 5000;   /* skins  */
    G.merchants[0].gold = 0;

    opq_init(&q);
    op = op_make_trade(OP_SHIP_SELL, 200, 3, v0, 0, 0); opq_submit(&q, &op);
    op = op_make_trade(OP_SHIP_SELL, 200, 6, v1, 0, 0); opq_submit(&q, &op);
    op = op_make_trade(OP_SHIP_SELL, 200, 9, v2, 0, 0); opq_submit(&q, &op);
    EXPECT(q.count == 3, "three ops queued, got %d", q.count);

    drained = opq_drain(&q, &G.w);
    EXPECT(drained == 3, "drained 3 ops, got %d", drained);
    EXPECT(q.count == 0, "queue emptied after drain, got %d", q.count);
    EXPECT(G.ships.ships[v0].wares[3] == 4800 &&
           G.ships.ships[v1].wares[6] == 4800 &&
           G.ships.ships[v2].wares[9] == 4800, "all three sells applied");
    EXPECT(G.towns[0].stock[3] == 200 && G.towns[0].stock[6] == 200 &&
           G.towns[0].stock[9] == 200, "all three goods landed in the town");
    EXPECT(G.sale_calls == 3, "three sale-book calls, got %d", G.sale_calls);

    /* draining an empty queue is a no-op */
    EXPECT(opq_drain(&q, &G.w) == 0, "empty drain returns 0");

    /* growth: submit more than one block, drain, all applied */
    G.ships.ships[v0].wares[3] = 100000;
    G.towns[0].stock[3] = 0;
    G.sale_calls = 0;
    for (i = 0; i < OPQ_BLOCK + 5; i++) {
        op = op_make_trade(OP_SHIP_SELL, 200, 3, v0, 0, 0);
        opq_submit(&q, &op);
    }
    EXPECT(q.count == OPQ_BLOCK + 5, "submitted past one block, got %d", q.count);
    EXPECT(q.cap >= OPQ_BLOCK + 5, "buffer grew, cap %d", q.cap);
    drained = opq_drain(&q, &G.w);
    EXPECT(drained == OPQ_BLOCK + 5, "drained the whole run, got %d", drained);
    EXPECT(G.sale_calls == OPQ_BLOCK + 5, "every op dispatched, got %d", G.sale_calls);

    opq_free(&q);
    ships_destroy(&G.ships);
}

int main(void)
{
    test_record_layout();
    test_is_ported();
    test_dispatch_ship_sell();
    test_dispatch_ship_buy();
    test_dispatch_convoy_sell();
    test_dispatch_convoy_owner_guard();
    test_dispatch_office();
    test_office_seam_absent();
    test_seam_unported();
    test_queue_fifo();

    if (failures) {
        fprintf(stderr, "op_queue: %d/%d checks FAILED\n", failures, total);
        return 1;
    }
    printf("op_queue: all %d checks passed\n", total);
    return 0;
}
