/*
 * test_warehouse.c — the ship/convoy <-> office (Kontor) cargo transfer
 * (src/warehouse.c): the SECOND op family the trade window submits (quirk
 * #84), moving goods between a hold and a warehouse with no gold and no price
 * curve, carrying the running-average valuation across.
 *
 * Covers both handlers (op 0x08 ship, op 0x1b convoy) in both directions, the
 * hold/stock/abs clamps, the whole-unit floor on the convoy withdraw, the
 * per-member distribution + owner filter, the running-average transfer, the
 * not-in-port + office-seam no-ops, the faithful sub-unit discard, and the
 * op_queue wiring (op_make_transfer field layout, op_dispatch routing with the
 * re-purposed fields, the convoy owner guard, a full submit/drain round-trip).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "warehouse.h"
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

static int feq(float a, float b) { float d = a - b; return d < 1e-4f && d > -1e-4f; }

#define NTOWNS   4
#define NMERCH   3
#define NOFFICES 4
#define SPICE    6      /* barrel good, unit 200 */

/* ── a world fixture (same shape as test_op_queue.c) ── */

typedef struct {
    ships_t          ships;
    econ_town_t      towns[NTOWNS];
    trade_merchant_t merchants[NMERCH];
    trade_office_t   offices[NOFFICES];
    int              noffices;
    trade_world_t    w;
} world_t;

static world_t G;

/* the office lookup seam (retail FUN_005308a0): a linear scan for the office
 * owned by `merchant` sitting in `town`. */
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
    ships_destroy(&G.ships);   /* free any prior world (idempotent on a zeroed one) */
    memset(&G, 0, sizeof(G));
    ships_init(&G.ships);
    G.w.ships          = &G.ships;
    G.w.towns          = G.towns;
    G.w.town_count     = NTOWNS;
    G.w.merchants      = G.merchants;
    G.w.merchant_count = NMERCH;
    G.w.office_ctx     = &G;
    G.w.resolve_office = cb_resolve_office;
}

/* a docked, empty ship at town `town`, owner `owner`, capacity `cap`. The
 * equipment slots are set EMPTY (0xff) so ship_reweigh charges no fitting
 * penalty — free hold is then exactly cap - load, which the clamp tests need. */
static uint16_t mk_trader(uint8_t owner, uint8_t town, uint32_t cap)
{
    uint16_t id = ships_alloc(&G.ships, 0);
    ship_t *e = &G.ships.ships[id];
    int k;
    e->owner = owner;
    e->town = town;
    e->type = 0;
    e->capacity = cap;
    e->max_health = 6400;
    e->health = 6400;
    e->status = SHIP_ST_IDLE;             /* in port (status < 4) */
    for (k = 0; k < 24; k++)
        e->equipment[k] = 0xff;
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

/* convoy_add PREPENDS (retail head-insert), so the LAST ship added is the
 * first walked. Tests add members in reverse of the intended iteration order. */
static void convoy_add(uint16_t cv, uint16_t ship)
{
    G.ships.ships[ship].convoy = cv;
    G.ships.ships[ship].next = G.ships.convoys[cv].members;
    G.ships.convoys[cv].members = ship;
}

static trade_office_t *mk_office(uint16_t owner, uint8_t town)
{
    trade_office_t *o = &G.offices[G.noffices++];
    memset(o, 0, sizeof(*o));
    o->owner = owner;
    o->town = town;
    return o;
}

/* ── ship transfer (op 0x08) ── */

/* deposit ship -> office: clamp to what the ship holds; office inherits the
 * ship's per-unit average when it was empty; abs() on the amount. */
static void test_ship_deposit(void)
{
    uint16_t v;
    trade_office_t *o;
    int ret;

    world_init();
    v = mk_trader(0, 0, 100000);
    G.ships.ships[v].wares[SPICE]     = 600;   /* 3 barrels */
    G.ships.ships[v].avg_price[SPICE] = 3.0f;
    o = mk_office(0, 0);

    ret = warehouse_transfer_ship(&G.w, v, SPICE, 400, 0);   /* deposit 400 */
    EXPECT(ret == 400, "deposit moved 400, got %d", ret);
    EXPECT(G.ships.ships[v].wares[SPICE] == 200, "ship hold 600-400, got %d",
           G.ships.ships[v].wares[SPICE]);
    EXPECT(o->stock[SPICE] == 400, "office stock +400, got %d", o->stock[SPICE]);
    EXPECT(feq(o->avg_price[SPICE], 3.0f), "office inherits ship avg 3.0, got %f",
           o->avg_price[SPICE]);

    /* deposit MORE than held -> clamp to the remaining 200 */
    ret = warehouse_transfer_ship(&G.w, v, SPICE, 10000, 0);
    EXPECT(ret == 200, "over-deposit clamps to 200 held, got %d", ret);
    EXPECT(G.ships.ships[v].wares[SPICE] == 0, "ship emptied, got %d",
           G.ships.ships[v].wares[SPICE]);
    EXPECT(o->stock[SPICE] == 600, "office stock now 600, got %d", o->stock[SPICE]);

    /* a negative amount is abs()'d */
    world_init();
    v = mk_trader(0, 0, 100000);
    G.ships.ships[v].wares[SPICE]     = 600;
    G.ships.ships[v].avg_price[SPICE] = 3.0f;
    o = mk_office(0, 0);
    ret = warehouse_transfer_ship(&G.w, v, SPICE, -400, 0);
    EXPECT(ret == 400, "negative amount abs()'d to 400, got %d", ret);
    EXPECT(o->stock[SPICE] == 400, "office stock 400 after abs deposit, got %d",
           o->stock[SPICE]);
    ships_destroy(&G.ships);
}

/* deposit into a NON-empty office folds the ship's units into the office's
 * running average: (400*4.0 + 1.0*200) / 600 = 3.0. */
static void test_ship_deposit_running_avg(void)
{
    uint16_t v;
    trade_office_t *o;

    world_init();
    v = mk_trader(0, 0, 100000);
    G.ships.ships[v].wares[SPICE]     = 400;
    G.ships.ships[v].avg_price[SPICE] = 4.0f;
    o = mk_office(0, 0);
    o->stock[SPICE]     = 200;
    o->avg_price[SPICE] = 1.0f;

    warehouse_transfer_ship(&G.w, v, SPICE, 400, 0);
    EXPECT(o->stock[SPICE] == 600, "office 200+400, got %d", o->stock[SPICE]);
    EXPECT(feq(o->avg_price[SPICE], 3.0f),
           "office running avg (1600+200)/600 = 3.0, got %f", o->avg_price[SPICE]);
    ships_destroy(&G.ships);
}

/* withdraw office -> ship: ship inherits the office average (empty hold), and
 * the amount is clamped to office stock. */
static void test_ship_withdraw(void)
{
    uint16_t v;
    trade_office_t *o;
    int ret;

    world_init();
    v = mk_trader(0, 0, 100000);
    o = mk_office(0, 0);
    o->stock[SPICE]     = 600;
    o->avg_price[SPICE] = 2.0f;

    ret = warehouse_transfer_ship(&G.w, v, SPICE, 400, 1);   /* withdraw 400 */
    EXPECT(ret == 400, "withdraw moved 400, got %d", ret);
    EXPECT(G.ships.ships[v].wares[SPICE] == 400, "ship hold +400, got %d",
           G.ships.ships[v].wares[SPICE]);
    EXPECT(feq(G.ships.ships[v].avg_price[SPICE], 2.0f),
           "ship inherits office avg 2.0, got %f", G.ships.ships[v].avg_price[SPICE]);
    EXPECT(o->stock[SPICE] == 200, "office stock 600-400, got %d", o->stock[SPICE]);

    /* over-withdraw clamps to the office's remaining 200 */
    ret = warehouse_transfer_ship(&G.w, v, SPICE, 10000, 1);
    EXPECT(ret == 200, "over-withdraw clamps to office stock 200, got %d", ret);
    EXPECT(o->stock[SPICE] == 0, "office emptied, got %d", o->stock[SPICE]);
    EXPECT(G.ships.ships[v].wares[SPICE] == 600, "ship now holds 600, got %d",
           G.ships.ships[v].wares[SPICE]);
    ships_destroy(&G.ships);
}

/* withdraw clamps to FREE HOLD: a small ship (cap 400, no fittings) can only
 * take 400 even though the office holds far more. */
static void test_ship_withdraw_hold_clamp(void)
{
    uint16_t v;
    trade_office_t *o;
    int ret;

    world_init();
    v = mk_trader(0, 0, 400);              /* free hold == 400 (empty, no fittings) */
    o = mk_office(0, 0);
    o->stock[SPICE]     = 100000;
    o->avg_price[SPICE] = 2.0f;

    ret = warehouse_transfer_ship(&G.w, v, SPICE, 10000, 1);
    EXPECT(ret == 400, "withdraw clamped to free hold 400, got %d", ret);
    EXPECT(G.ships.ships[v].wares[SPICE] == 400, "ship full at 400, got %d",
           G.ships.ships[v].wares[SPICE]);
    EXPECT(o->stock[SPICE] == 100000 - 400, "office stock -400, got %d",
           o->stock[SPICE]);
    ships_destroy(&G.ships);
}

/* withdraw into a NON-empty hold folds into the ship's running average:
 * (400*2.0 + 400*4.0)/800 = 3.0. */
static void test_ship_withdraw_running_avg(void)
{
    uint16_t v;
    trade_office_t *o;

    world_init();
    v = mk_trader(0, 0, 100000);
    G.ships.ships[v].wares[SPICE]     = 400;
    G.ships.ships[v].avg_price[SPICE] = 4.0f;
    o = mk_office(0, 0);
    o->stock[SPICE]     = 400;
    o->avg_price[SPICE] = 2.0f;

    warehouse_transfer_ship(&G.w, v, SPICE, 400, 1);
    EXPECT(G.ships.ships[v].wares[SPICE] == 800, "ship 400+400, got %d",
           G.ships.ships[v].wares[SPICE]);
    EXPECT(feq(G.ships.ships[v].avg_price[SPICE], 3.0f),
           "ship running avg (800+1600)/800 = 3.0, got %f",
           G.ships.ships[v].avg_price[SPICE]);
    EXPECT(o->stock[SPICE] == 0, "office emptied, got %d", o->stock[SPICE]);
    ships_destroy(&G.ships);
}

/* not-in-port (status >= 4) and unresolved/absent office are inert no-ops */
static void test_ship_gates(void)
{
    uint16_t v;
    trade_office_t *o;

    /* ship at sea: refused */
    world_init();
    v = mk_trader(0, 0, 100000);
    G.ships.ships[v].status        = SHIP_ST_SAILING;   /* 0xf >= 4 */
    G.ships.ships[v].wares[SPICE]  = 400;
    o = mk_office(0, 0);
    EXPECT(warehouse_transfer_ship(&G.w, v, SPICE, 400, 0) == 0,
           "at-sea ship can't warehouse-transfer");
    EXPECT(o->stock[SPICE] == 0, "no stock moved for at-sea ship");

    /* office resolver NULL: no-op */
    world_init();
    v = mk_trader(0, 0, 100000);
    G.ships.ships[v].wares[SPICE] = 400;
    G.w.resolve_office = NULL;
    EXPECT(warehouse_transfer_ship(&G.w, v, SPICE, 400, 0) == 0,
           "no resolver -> no-op");
    EXPECT(G.ships.ships[v].wares[SPICE] == 400, "ship hold untouched");

    /* resolver wired but no office at the ship's town: no-op */
    world_init();
    v = mk_trader(0, 2, 100000);          /* town 2, but the office is at town 0 */
    G.ships.ships[v].wares[SPICE] = 400;
    (void)mk_office(0, 0);
    EXPECT(warehouse_transfer_ship(&G.w, v, SPICE, 400, 0) == 0,
           "office miss -> no-op");
    EXPECT(G.ships.ships[v].wares[SPICE] == 400, "ship hold untouched on miss");
    ships_destroy(&G.ships);
}

/* the faithful sub-unit discard: a free hold that isn't a whole-unit multiple
 * strands the remainder — the ship rounds its total DOWN, but the office is
 * debited the un-rounded amount (matches the convoy sub-barrel discard). */
static void test_ship_withdraw_discard(void)
{
    uint16_t v;
    trade_office_t *o;
    int ret;

    world_init();
    v = mk_trader(0, 0, 300);              /* free hold 300 — 1.5 barrels */
    o = mk_office(0, 0);
    o->stock[SPICE]     = 100000;
    o->avg_price[SPICE] = 2.0f;

    ret = warehouse_transfer_ship(&G.w, v, SPICE, 10000, 1);
    EXPECT(ret == 300, "amount clamped to free hold 300 (pre-floor), got %d", ret);
    EXPECT(G.ships.ships[v].wares[SPICE] == 200,
           "ship hold floored to 1 whole barrel, got %d",
           G.ships.ships[v].wares[SPICE]);
    EXPECT(o->stock[SPICE] == 100000 - 300,
           "office debited the un-rounded 300 (100 discarded), got %d",
           o->stock[SPICE]);
    ships_destroy(&G.ships);
}

/* ── convoy transfer (op 0x1b) ── */

/* deposit dumps each owned member's whole hold into the office in list order
 * until the amount is met; the last member gives exactly the remainder. */
static void test_convoy_deposit(void)
{
    uint16_t cv, a, b;
    trade_office_t *o;
    int ret;

    world_init();
    cv = mk_convoy(0, 0);
    a = mk_trader(0, 0, 100000);
    b = mk_trader(0, 0, 100000);
    G.ships.ships[a].wares[SPICE] = 400;   G.ships.ships[a].avg_price[SPICE] = 4.0f;
    G.ships.ships[b].wares[SPICE] = 400;   G.ships.ships[b].avg_price[SPICE] = 4.0f;
    convoy_add(cv, b);                     /* walked SECOND */
    convoy_add(cv, a);                     /* walked FIRST  */
    o = mk_office(0, 0);

    ret = warehouse_transfer_convoy(&G.w, cv, 0, SPICE, 600, 0);
    EXPECT(ret == 600, "convoy deposit moved 600, got %d", ret);
    EXPECT(G.ships.ships[a].wares[SPICE] == 0, "first member drained, got %d",
           G.ships.ships[a].wares[SPICE]);
    EXPECT(G.ships.ships[b].wares[SPICE] == 200, "second member gives remainder, got %d",
           G.ships.ships[b].wares[SPICE]);
    EXPECT(o->stock[SPICE] == 600, "office got the 600, got %d", o->stock[SPICE]);
    EXPECT(feq(o->avg_price[SPICE], 4.0f), "office avg 4.0, got %f", o->avg_price[SPICE]);
    ships_destroy(&G.ships);
}

/* withdraw fills each owned member to a whole-unit multiple of its free hold;
 * the small member (cap 400) takes 400, the big one takes the remaining 200. */
static void test_convoy_withdraw(void)
{
    uint16_t cv, small, big;
    trade_office_t *o;
    int ret;

    world_init();
    cv = mk_convoy(0, 0);
    big   = mk_trader(0, 0, 100000);
    small = mk_trader(0, 0, 400);
    convoy_add(cv, big);                   /* walked SECOND */
    convoy_add(cv, small);                 /* walked FIRST  */
    o = mk_office(0, 0);
    o->stock[SPICE]     = 600;
    o->avg_price[SPICE] = 2.0f;

    ret = warehouse_transfer_convoy(&G.w, cv, 0, SPICE, 600, 1);
    EXPECT(ret == 600, "convoy withdraw moved 600, got %d", ret);
    EXPECT(G.ships.ships[small].wares[SPICE] == 400, "small member filled to 400, got %d",
           G.ships.ships[small].wares[SPICE]);
    EXPECT(G.ships.ships[big].wares[SPICE] == 200, "big member took remainder 200, got %d",
           G.ships.ships[big].wares[SPICE]);
    EXPECT(o->stock[SPICE] == 0, "office emptied, got %d", o->stock[SPICE]);
    ships_destroy(&G.ships);
}

/* a member that can't fit even one whole unit is skipped */
static void test_convoy_withdraw_skip_tiny(void)
{
    uint16_t cv, tiny, big;
    trade_office_t *o;
    int ret;

    world_init();
    cv = mk_convoy(0, 0);
    big  = mk_trader(0, 0, 100000);
    tiny = mk_trader(0, 0, 100);           /* free hold 100 < unit 200 */
    convoy_add(cv, big);                   /* walked SECOND */
    convoy_add(cv, tiny);                  /* walked FIRST -> skipped */
    o = mk_office(0, 0);
    o->stock[SPICE]     = 600;
    o->avg_price[SPICE] = 2.0f;

    ret = warehouse_transfer_convoy(&G.w, cv, 0, SPICE, 600, 1);
    EXPECT(ret == 600, "withdraw still moved 600 via the big member, got %d", ret);
    EXPECT(G.ships.ships[tiny].wares[SPICE] == 0, "tiny member skipped, got %d",
           G.ships.ships[tiny].wares[SPICE]);
    EXPECT(G.ships.ships[big].wares[SPICE] == 600, "big member took it all, got %d",
           G.ships.ships[big].wares[SPICE]);
    EXPECT(o->stock[SPICE] == 0, "office emptied, got %d", o->stock[SPICE]);
    ships_destroy(&G.ships);
}

/* the owner filter: only members owned by `owner` participate */
static void test_convoy_owner_filter(void)
{
    uint16_t cv, mine, other;
    trade_office_t *o;

    world_init();
    cv = mk_convoy(0, 0);
    mine  = mk_trader(0, 0, 100000);       /* owner 0 */
    other = mk_trader(1, 0, 100000);       /* owner 1 — must be untouched */
    G.ships.ships[mine].wares[SPICE]  = 400;  G.ships.ships[mine].avg_price[SPICE]  = 4.0f;
    G.ships.ships[other].wares[SPICE] = 400;  G.ships.ships[other].avg_price[SPICE] = 4.0f;
    convoy_add(cv, other);
    convoy_add(cv, mine);
    o = mk_office(0, 0);

    warehouse_transfer_convoy(&G.w, cv, 0, SPICE, 10000, 0);   /* deposit all of owner 0 */
    EXPECT(G.ships.ships[mine].wares[SPICE] == 0, "owner-0 member drained, got %d",
           G.ships.ships[mine].wares[SPICE]);
    EXPECT(G.ships.ships[other].wares[SPICE] == 400, "owner-1 member untouched, got %d",
           G.ships.ships[other].wares[SPICE]);
    EXPECT(o->stock[SPICE] == 400, "only owner-0's 400 deposited, got %d",
           o->stock[SPICE]);
    ships_destroy(&G.ships);
}

/* ── op_queue wiring ── */

/* op_make_transfer packs the re-purposed fields (partner@8, good@0xa,
 * owner@0xc, dir@0xe byte) and the op_xfer_* accessors read them back. */
static void test_op_layout(void)
{
    op_t o = op_make_transfer(OP_XFER_CONVOY, 0x11223344, 7, 6, 8, 1);
    const uint8_t *b = (const uint8_t *)&o;
    uint16_t f8, fa, fc;
    uint8_t  fe;

    memcpy(&f8, b + 0x8, 2);
    memcpy(&fa, b + 0xa, 2);
    memcpy(&fc, b + 0xc, 2);
    fe = b[0xe];
    EXPECT(f8 == 7, "partner @ +8, got %u", f8);
    EXPECT(fa == 6, "good @ +0xa, got %u", fa);
    EXPECT(fc == 8, "owner @ +0xc, got %u", fc);
    EXPECT(fe == 1, "dir @ +0xe, got %u", fe);

    EXPECT(op_xfer_partner(&o) == 7, "op_xfer_partner");
    EXPECT(op_xfer_good(&o) == 6,    "op_xfer_good");
    EXPECT(op_xfer_owner(&o) == 8,   "op_xfer_owner");
    EXPECT(op_xfer_dir(&o) == 1,     "op_xfer_dir");
    EXPECT(op_amount(&o) == 0x11223344, "op_amount");

    EXPECT(op_is_ported(OP_XFER_SHIP),   "opcode 8 ported");
    EXPECT(op_is_ported(OP_XFER_CONVOY), "opcode 0x1b ported");
    EXPECT(op_is_ported(OP_XFER_FIT),    "opcode 9 (outfitting) ported too");
}

/* op_dispatch routes opcode 8/0x1b to warehouse.c with the re-purposed fields,
 * and a full submit/drain applies the same result. */
static void test_dispatch_and_queue(void)
{
    uint16_t v, cv, a;
    trade_office_t *o;
    op_t op;
    opq_t q;

    /* ship deposit via op_dispatch */
    world_init();
    v = mk_trader(0, 0, 100000);
    G.ships.ships[v].wares[SPICE]     = 600;
    G.ships.ships[v].avg_price[SPICE] = 3.0f;
    o = mk_office(0, 0);
    op = op_make_transfer(OP_XFER_SHIP, 400, v, SPICE, 0, 0);   /* partner=ship, dir 0 */
    EXPECT(op_dispatch(&op, &G.w) == 400, "dispatch ship deposit moved 400");
    EXPECT(o->stock[SPICE] == 400, "office got 400 via dispatch, got %d", o->stock[SPICE]);
    EXPECT(G.ships.ships[v].wares[SPICE] == 200, "ship hold 200 via dispatch, got %d",
           G.ships.ships[v].wares[SPICE]);
    ships_destroy(&G.ships);

    /* convoy withdraw through the full submit/drain path */
    world_init();
    cv = mk_convoy(0, 0);
    a = mk_trader(0, 0, 100000);
    convoy_add(cv, a);
    o = mk_office(0, 0);
    o->stock[SPICE]     = 400;
    o->avg_price[SPICE] = 2.0f;
    opq_init(&q);
    op = op_make_transfer(OP_XFER_CONVOY, 400, cv, SPICE, 0, 1);   /* owner 0, dir=to ship */
    opq_submit(&q, &op);
    EXPECT(opq_drain(&q, &G.w) == 1, "one op drained");
    EXPECT(G.ships.ships[a].wares[SPICE] == 400, "convoy member filled via queue, got %d",
           G.ships.ships[a].wares[SPICE]);
    EXPECT(o->stock[SPICE] == 0, "office emptied via queue, got %d", o->stock[SPICE]);
    opq_free(&q);
    ships_destroy(&G.ships);

    /* the convoy owner guard: owner 0x100 (>= merchant_count) is rejected
     * before the u8 narrowing, so it can't alias onto merchant 0's members. */
    world_init();
    cv = mk_convoy(0, 0);
    a = mk_trader(0, 0, 100000);
    G.ships.ships[a].wares[SPICE] = 300;
    convoy_add(cv, a);
    o = mk_office(0, 0);
    op = op_make_transfer(OP_XFER_CONVOY, 300, cv, SPICE, 0x0100, 0);
    EXPECT(op_dispatch(&op, &G.w) == 0, "owner 0x100 rejected");
    EXPECT(G.ships.ships[a].wares[SPICE] == 300, "member cargo untouched, got %d",
           G.ships.ships[a].wares[SPICE]);
    EXPECT(o->stock[SPICE] == 0, "office untouched");
    ships_destroy(&G.ships);
}

int main(void)
{
    test_ship_deposit();
    test_ship_deposit_running_avg();
    test_ship_withdraw();
    test_ship_withdraw_hold_clamp();
    test_ship_withdraw_running_avg();
    test_ship_gates();
    test_ship_withdraw_discard();
    test_convoy_deposit();
    test_convoy_withdraw();
    test_convoy_withdraw_skip_tiny();
    test_convoy_owner_filter();
    test_op_layout();
    test_dispatch_and_queue();

    if (failures) {
        fprintf(stderr, "warehouse: %d/%d checks FAILED\n", failures, total);
        return 1;
    }
    printf("warehouse: all %d checks passed\n", total);
    return 0;
}
