/*
 * test_trade_window.c — the CTradeParchment op-origination (src/trade_window.c):
 * the block-C buy/sell click that builds the exact synced Operation the
 * engine submits (FUN_004a8cf0), the upstream inverse of op_dispatch.
 *
 * These checks pin the derivation block C performs once a click is resolved
 * to (good, column): the opcode selection per partner type × column
 * (verified against the dispatcher jump table), the qty-button -> internal-
 * units amount (the ×200 barrel / ×2000 load conversion, the buy-side
 * hold-capacity clamp, the load-good whole-unit floor, the per-good Max
 * clamp, and the zero-amount no-op), and the field packing. A final block
 * round-trips a built op through the whole window->submit->drain->dispatch->
 * trade_op path.
 *
 * The second half covers the WAREHOUSE-transfer builder (block B of
 * FUN_004a8cf0, trade_window_build_transfer_op): the ship(0)->0x08 /
 * convoy(3)->0x1b opcode, the two directions (WITHDRAW office->ship dir 1 with
 * the free-hold clamp + sell_max array; DEPOSIT ship->office dir 0 with the
 * buy_max array, no clamp), the shared unit math, the field packing, and a
 * round-trip that proves the transfer moves goods with NO gold change.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "trade_window.h"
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

/* good ids with the two ware units (econ_barrel_flag): spices(6)=barrel,
 * grain(0)=load. */
#define GOOD_BARREL 6
#define GOOD_LOAD   0

/* ── a parchment selection view with owned Max arrays ── */
typedef struct {
    trade_parchment_t v;
    int32_t buy_max[ECON_NGOODS];
    int32_t sell_max[ECON_NGOODS];
} parch_t;

static void parch_init(parch_t *p, int type, uint16_t pidx, uint16_t town,
                       uint16_t player)
{
    int g;
    memset(p, 0, sizeof(*p));
    for (g = 0; g < ECON_NGOODS; g++) {
        p->buy_max[g]  = 1000000;   /* large: Max clamp inert unless a test sets it */
        p->sell_max[g] = 1000000;
    }
    p->v.partner_type    = type;
    p->v.partner_idx     = pidx;
    p->v.town_idx        = town;
    p->v.player_merchant = player;
    p->v.qty_button      = 0;
    p->v.buy_max         = p->buy_max;
    p->v.sell_max        = p->sell_max;
    p->v.hold_capacity   = 1000000000; /* large: capacity clamp inert by default */
    p->v.hold_current    = 0;
}

/* ── opcode selection (partner type × column) — the six verified opcodes ── */
static void test_opcodes(void)
{
    parch_t p;
    op_t o;

    parch_init(&p, TRADE_PARTNER_SHIP, 3, 1, 2);
    p.v.qty_button = 0;  /* qty 1 */
    EXPECT(trade_window_build_op(&p.v, GOOD_BARREL, 1, &o) &&
           op_opcode(&o) == OP_SHIP_BUY,  "ship buy -> 2, got %u", op_opcode(&o));
    EXPECT(trade_window_build_op(&p.v, GOOD_BARREL, 0, &o) &&
           op_opcode(&o) == OP_SHIP_SELL, "ship sell -> 1, got %u", op_opcode(&o));

    parch_init(&p, TRADE_PARTNER_CONVOY, 3, 1, 2);
    EXPECT(trade_window_build_op(&p.v, GOOD_BARREL, 1, &o) &&
           op_opcode(&o) == OP_CONVOY_BUY,  "convoy buy -> 0x1a, got %#x", op_opcode(&o));
    EXPECT(trade_window_build_op(&p.v, GOOD_BARREL, 0, &o) &&
           op_opcode(&o) == OP_CONVOY_SELL, "convoy sell -> 0x19, got %#x", op_opcode(&o));

    parch_init(&p, TRADE_PARTNER_OFFICE, 3, 1, 2);
    EXPECT(trade_window_build_op(&p.v, GOOD_BARREL, 1, &o) &&
           op_opcode(&o) == OP_OFFICE_BUY,  "office buy -> 0x59, got %#x", op_opcode(&o));
    EXPECT(trade_window_build_op(&p.v, GOOD_BARREL, 0, &o) &&
           op_opcode(&o) == OP_OFFICE_SELL, "office sell -> 0x58, got %#x", op_opcode(&o));
}

/* ── field packing: good@8, partner=window+0xf4, owner=player, town=window+0xf8 ── */
static void test_field_packing(void)
{
    parch_t p;
    op_t o;

    parch_init(&p, TRADE_PARTNER_SHIP, /*pidx*/ 0x1234, /*town*/ 7, /*player*/ 5);
    p.v.qty_button = 0;

    EXPECT(trade_window_build_op(&p.v, GOOD_BARREL, 1, &o), "builds an op");
    EXPECT(op_good(&o)    == GOOD_BARREL, "good @ +8, got %u", op_good(&o));
    EXPECT(op_partner(&o) == 0x1234,      "partner=window+0xf4 @ +0xa, got %#x", op_partner(&o));
    EXPECT(op_owner(&o)   == 5,           "owner=player @ +0xc, got %u", op_owner(&o));
    EXPECT(op_town(&o)    == 7,           "town=window+0xf8 @ +0xe, got %u", op_town(&o));
}

/* ── the qty-button table (0->1, 1->5, 2->50, 3->Max) × unit conversion,
 *    on the SELL column (no capacity clamp / load floor to muddy it) ── */
static void test_qty_button_units(void)
{
    parch_t p;
    op_t o;

    /* barrel-good: amount = qty * 200 */
    parch_init(&p, TRADE_PARTNER_SHIP, 0, 0, 0);
    p.v.qty_button = 0;
    trade_window_build_op(&p.v, GOOD_BARREL, 0, &o);
    EXPECT(op_amount(&o) == 1 * 200,  "barrel sell btn0 -> 200, got %d", op_amount(&o));
    p.v.qty_button = 1;
    trade_window_build_op(&p.v, GOOD_BARREL, 0, &o);
    EXPECT(op_amount(&o) == 5 * 200,  "barrel sell btn1 -> 1000, got %d", op_amount(&o));
    p.v.qty_button = 2;
    trade_window_build_op(&p.v, GOOD_BARREL, 0, &o);
    EXPECT(op_amount(&o) == 50 * 200, "barrel sell btn2 -> 10000, got %d", op_amount(&o));
    p.v.qty_button = 3;                       /* Max */
    p.sell_max[GOOD_BARREL] = 12;
    trade_window_build_op(&p.v, GOOD_BARREL, 0, &o);
    EXPECT(op_amount(&o) == 12 * 200, "barrel sell btn3(Max=12) -> 2400, got %d", op_amount(&o));

    /* load-good: amount = qty * 2000 */
    parch_init(&p, TRADE_PARTNER_SHIP, 0, 0, 0);
    p.v.qty_button = 0;
    trade_window_build_op(&p.v, GOOD_LOAD, 0, &o);
    EXPECT(op_amount(&o) == 1 * 2000, "load sell btn0 -> 2000, got %d", op_amount(&o));
    p.v.qty_button = 2;
    trade_window_build_op(&p.v, GOOD_LOAD, 0, &o);
    EXPECT(op_amount(&o) == 50 * 2000, "load sell btn2 -> 100000, got %d", op_amount(&o));
}

/* ── the per-good Max clamp (small quantities capped) ── */
static void test_max_clamp(void)
{
    parch_t p;
    op_t o;

    parch_init(&p, TRADE_PARTNER_SHIP, 0, 0, 0);
    p.v.qty_button = 2;                 /* 50 */
    p.sell_max[GOOD_BARREL] = 10;       /* but Max is 10 */
    trade_window_build_op(&p.v, GOOD_BARREL, 0, &o);
    EXPECT(op_amount(&o) == 10 * 200, "sell 50 clamped to Max 10 -> 2000, got %d", op_amount(&o));
}

/* ── BUY: the load -> barrels -> internal -> floor-to-loads path ── */
static void test_buy_load_conversion(void)
{
    parch_t p;
    op_t o;

    parch_init(&p, TRADE_PARTNER_SHIP, 0, 0, 0);
    p.v.qty_button = 1;                 /* 5 loads */
    /* 5 loads *10 = 50 barrels; capacity inert; *200 = 10000; floor loads =
     * 10000/2000*2000 = 10000 (== 5 loads) */
    trade_window_build_op(&p.v, GOOD_LOAD, 1, &o);
    EXPECT(op_amount(&o) == 5 * 2000, "buy 5 loads -> 10000, got %d", op_amount(&o));
}

/* ── BUY: the hold-capacity clamp (ships only, not office) ── */
static void test_buy_capacity_clamp(void)
{
    parch_t p;
    op_t o;

    /* barrel-good buy: capacity 4000 units = 20 barrels, 15 already aboard,
     * so only 5 barrels of room. Ask for 50 -> clamped to 5 -> 1000 units. */
    parch_init(&p, TRADE_PARTNER_SHIP, 0, 0, 0);
    p.v.qty_button    = 2;              /* 50 */
    p.v.hold_capacity = 4000;
    p.v.hold_current  = 15;
    trade_window_build_op(&p.v, GOOD_BARREL, 1, &o);
    EXPECT(op_amount(&o) == 5 * 200, "buy clamped to 5 barrels of room -> 1000, got %d",
           op_amount(&o));

    /* an OFFICE buy ignores the same tiny capacity (gated at the window). */
    parch_init(&p, TRADE_PARTNER_OFFICE, 0, 0, 0);
    p.v.qty_button    = 2;              /* 50 */
    p.v.hold_capacity = 4000;
    p.v.hold_current  = 15;
    trade_window_build_op(&p.v, GOOD_BARREL, 1, &o);
    EXPECT(op_amount(&o) == 50 * 200, "office buy ignores capacity -> 10000, got %d",
           op_amount(&o));
}

/* ── the zero-amount no-op (Max 0 -> nothing to submit) ── */
static void test_noop_zero(void)
{
    parch_t p;
    op_t o;

    parch_init(&p, TRADE_PARTNER_SHIP, 0, 0, 0);
    p.v.qty_button = 2;
    p.sell_max[GOOD_BARREL] = 0;
    memset(&o, 0xaa, sizeof(o));
    EXPECT(trade_window_build_op(&p.v, GOOD_BARREL, 0, &o) == 0,
           "Max 0 -> no op submitted");
    EXPECT(o.w[0] == 0xaaaaaaaau, "no-op leaves *out untouched");

    /* an out-of-range good is a no-op too (defensive bound). */
    EXPECT(trade_window_build_op(&p.v, ECON_NGOODS, 0, &o) == 0, "OOB good -> no op");
}

/* ── the whole path: build a click's op, submit + drain it, and confirm it
 *    drives a real trade (window -> submit -> drain -> dispatch -> trade_op) ── */
#define NTOWNS 2
#define NMERCH 2

static void test_roundtrip_through_dispatch(void)
{
    ships_t ships;
    econ_town_t towns[NTOWNS];
    trade_merchant_t merch[NMERCH];
    trade_world_t w;
    parch_t p;
    opq_t q;
    op_t o;
    uint16_t sid;
    ship_t *ship;
    int t, g;
    int32_t stock_before;
    int32_t gold_before;

    memset(towns, 0, sizeof(towns));
    memset(merch, 0, sizeof(merch));
    ships_init(&ships);
    for (t = 0; t < NTOWNS; t++) {
        towns[t].flags = ECON_TOWN_TRADES;
        towns[t].specialty = 0xff;
        for (g = 0; g < ECON_NGOODS; g++) {
            towns[t].thr[g][0] = 100; towns[t].thr[g][1] = 200;
            towns[t].thr[g][2] = 300; towns[t].thr[g][3] = 400;
        }
    }
    merch[0].gold = 100000;

    memset(&w, 0, sizeof(w));
    w.ships = &ships; w.towns = towns; w.town_count = NTOWNS;
    w.merchants = merch; w.merchant_count = NMERCH;
    w.sell_scarcity = ECON_SELL_SCARCITY_DEFAULT;

    /* a docked, merchant-0 ship at town 1 carrying 5000 units of the barrel
     * good (25 barrels). */
    sid  = ships_alloc(&ships, 0);
    ship = &ships.ships[sid];
    ship->owner = 0; ship->town = 1; ship->type = 0;
    ship->capacity = 100000; ship->max_health = 6400; ship->health = 6400;
    ship->wares[GOOD_BARREL] = 5000;

    /* the parchment as opened on this ship at this town, selling: button 2
     * (50 barrels) but only 25 aboard -> the handler clamps to cargo. */
    parch_init(&p, TRADE_PARTNER_SHIP, sid, /*town*/ 1, /*player*/ 0);
    p.v.qty_button = 2;                 /* 50 barrels -> amount 10000 */
    EXPECT(trade_window_build_op(&p.v, GOOD_BARREL, 0, &o), "builds the sell op");
    EXPECT(op_amount(&o) == 10000, "amount 10000, got %d", op_amount(&o));

    stock_before = towns[1].stock[GOOD_BARREL];
    gold_before  = merch[0].gold;

    opq_init(&q);
    opq_submit(&q, &o);
    EXPECT(opq_drain(&q, &w) == 1, "one op drained");
    opq_free(&q);

    /* the handler sold the ship's whole 5000-unit hold (< the 10000 asked):
     * town stock rose by 5000, ship hold emptied, owner gold rose. */
    EXPECT(ship->wares[GOOD_BARREL] == 0, "ship hold emptied, got %d",
           ship->wares[GOOD_BARREL]);
    EXPECT(towns[1].stock[GOOD_BARREL] - stock_before == 5000,
           "town stock +5000, got %d", towns[1].stock[GOOD_BARREL] - stock_before);
    EXPECT(merch[0].gold > gold_before, "owner gold credited (%d -> %d)",
           gold_before, merch[0].gold);

    ships_destroy(&ships);
}

/* ════════════════════════════════════════════════════════════════════════
 * Block B — the ship/convoy WAREHOUSE GOODS transfer builder
 * (trade_window_build_transfer_op).
 * ════════════════════════════════════════════════════════════════════════ */

/* ── opcode from partner type: ship(0)->0x08, convoy(3)->0x1b, both dirs ── */
static void test_transfer_opcodes(void)
{
    parch_t p;
    op_t o;

    parch_init(&p, TRADE_PARTNER_SHIP_WH, 3, 1, 2);
    EXPECT(trade_window_build_transfer_op(&p.v, GOOD_BARREL, 1, &o) &&
           op_opcode(&o) == OP_XFER_SHIP, "ship withdraw -> 0x08, got %#x", op_opcode(&o));
    EXPECT(trade_window_build_transfer_op(&p.v, GOOD_BARREL, 0, &o) &&
           op_opcode(&o) == OP_XFER_SHIP, "ship deposit -> 0x08, got %#x", op_opcode(&o));

    parch_init(&p, TRADE_PARTNER_CONVOY_WH, 3, 1, 2);
    EXPECT(trade_window_build_transfer_op(&p.v, GOOD_BARREL, 1, &o) &&
           op_opcode(&o) == OP_XFER_CONVOY, "convoy withdraw -> 0x1b, got %#x", op_opcode(&o));
    EXPECT(trade_window_build_transfer_op(&p.v, GOOD_BARREL, 0, &o) &&
           op_opcode(&o) == OP_XFER_CONVOY, "convoy deposit -> 0x1b, got %#x", op_opcode(&o));
}

/* ── field packing: partner=window+0xf4 @+8, good @+0xa, owner=player @+0xc,
 *    dir @+0xe (1 = to ship, 0 = to office) — the op_xfer_* / warehouse layout ── */
static void test_transfer_fields(void)
{
    parch_t p;
    op_t o;

    parch_init(&p, TRADE_PARTNER_SHIP_WH, /*pidx*/ 0x2345, /*town*/ 9, /*player*/ 4);

    EXPECT(trade_window_build_transfer_op(&p.v, GOOD_BARREL, 1, &o), "builds a withdraw op");
    EXPECT(op_xfer_partner(&o) == 0x2345, "partner=window+0xf4 @ +8, got %#x", op_xfer_partner(&o));
    EXPECT(op_xfer_good(&o)    == GOOD_BARREL, "good @ +0xa, got %u", op_xfer_good(&o));
    EXPECT(op_xfer_owner(&o)   == 4, "owner=player @ +0xc, got %u", op_xfer_owner(&o));
    EXPECT(op_xfer_dir(&o)     == 1, "withdraw dir=1 @ +0xe, got %u", op_xfer_dir(&o));

    EXPECT(trade_window_build_transfer_op(&p.v, GOOD_BARREL, 0, &o), "builds a deposit op");
    EXPECT(op_xfer_dir(&o) == 0, "deposit dir=0 @ +0xe, got %u", op_xfer_dir(&o));
}

/* ── unit math (shared with block C): barrel ×200, load ×2000 ── */
static void test_transfer_units(void)
{
    parch_t p;
    op_t o;

    /* barrel-good deposit: amount = qty * 200 */
    parch_init(&p, TRADE_PARTNER_SHIP_WH, 0, 0, 0);
    p.v.qty_button = 1;                 /* 5 */
    trade_window_build_transfer_op(&p.v, GOOD_BARREL, 0, &o);
    EXPECT(op_amount(&o) == 5 * 200, "barrel deposit btn1 -> 1000, got %d", op_amount(&o));

    /* load-good deposit: qty*10 barrels *200 = qty*2000, floor is a no-op */
    p.v.qty_button = 2;                 /* 50 loads */
    trade_window_build_transfer_op(&p.v, GOOD_LOAD, 0, &o);
    EXPECT(op_amount(&o) == 50 * 2000, "load deposit btn2 -> 100000, got %d", op_amount(&o));
}

/* ── the direction picks the Max ARRAY: WITHDRAW reads sell_max, DEPOSIT reads
 *    buy_max (the deliberate cross-wiring) ── */
static void test_transfer_max_arrays(void)
{
    parch_t p;
    op_t o;

    parch_init(&p, TRADE_PARTNER_SHIP_WH, 0, 0, 0);
    p.v.qty_button       = 2;           /* ask 50 */
    p.sell_max[GOOD_BARREL] = 7;        /* withdraw cap */
    p.buy_max[GOOD_BARREL]  = 11;       /* deposit  cap */

    trade_window_build_transfer_op(&p.v, GOOD_BARREL, 1, &o);   /* withdraw */
    EXPECT(op_amount(&o) == 7 * 200, "withdraw uses sell_max(7) -> 1400, got %d", op_amount(&o));
    trade_window_build_transfer_op(&p.v, GOOD_BARREL, 0, &o);   /* deposit */
    EXPECT(op_amount(&o) == 11 * 200, "deposit uses buy_max(11) -> 2200, got %d", op_amount(&o));
}

/* ── WITHDRAW clamps to free hold; DEPOSIT ignores it ── */
static void test_transfer_hold_clamp(void)
{
    parch_t p;
    op_t o;

    /* capacity 4000 units = 20 barrels, 15 aboard -> 5 barrels of room. Ask 50:
     * withdraw clamps to 5 (fills the hold), deposit does not (empties it). */
    parch_init(&p, TRADE_PARTNER_SHIP_WH, 0, 0, 0);
    p.v.qty_button    = 2;              /* 50 */
    p.v.hold_capacity = 4000;
    p.v.hold_current  = 15;
    trade_window_build_transfer_op(&p.v, GOOD_BARREL, 1, &o);
    EXPECT(op_amount(&o) == 5 * 200, "withdraw clamped to 5 barrels of room -> 1000, got %d",
           op_amount(&o));
    trade_window_build_transfer_op(&p.v, GOOD_BARREL, 0, &o);
    EXPECT(op_amount(&o) == 50 * 200, "deposit ignores free hold -> 10000, got %d",
           op_amount(&o));
}

/* ── the zero-amount no-op + OOB good ── */
static void test_transfer_noop(void)
{
    parch_t p;
    op_t o;

    parch_init(&p, TRADE_PARTNER_SHIP_WH, 0, 0, 0);
    p.v.qty_button = 2;
    p.sell_max[GOOD_BARREL] = 0;        /* withdraw cap 0 */
    memset(&o, 0xbb, sizeof(o));
    EXPECT(trade_window_build_transfer_op(&p.v, GOOD_BARREL, 1, &o) == 0,
           "withdraw Max 0 -> no op");
    EXPECT(o.w[0] == 0xbbbbbbbbu, "no-op leaves *out untouched");
    EXPECT(trade_window_build_transfer_op(&p.v, ECON_NGOODS, 1, &o) == 0, "OOB good -> no op");
}

/* the office resolve seam (retail FUN_005308a0), file-level so its address is
 * a plain function pointer — matches test_warehouse.c's cb_resolve_office. */
static trade_office_t *g_rt_office;
static trade_office_t *cb_resolve_office(void *ctx, uint16_t m, uint16_t t)
{
    (void)ctx;
    return (g_rt_office && m == g_rt_office->owner && t == g_rt_office->town)
               ? g_rt_office : NULL;
}

/* ── the whole path: build a WITHDRAW click's op, drain it through dispatch,
 *    and confirm it moves office stock into the ship with NO gold change ── */
static void test_transfer_roundtrip(void)
{
    ships_t ships;
    econ_town_t towns[NTOWNS];
    trade_merchant_t merch[NMERCH];
    trade_office_t office;
    trade_world_t w;
    parch_t p;
    opq_t q;
    op_t o;
    uint16_t sid;
    ship_t *ship;
    int32_t gold_before, office_before;
    int k;

    memset(towns, 0, sizeof(towns));
    memset(merch, 0, sizeof(merch));
    memset(&office, 0, sizeof(office));
    ships_init(&ships);

    office.owner = 0; office.town = 1;
    office.stock[GOOD_BARREL] = 5000;          /* 25 barrels in the warehouse */
    office.avg_price[GOOD_BARREL] = 3.0f;
    g_rt_office = &office;
    merch[0].gold = 100000;

    memset(&w, 0, sizeof(w));
    w.ships = &ships; w.towns = towns; w.town_count = NTOWNS;
    w.merchants = merch; w.merchant_count = NMERCH;
    w.office_ctx = NULL; w.resolve_office = cb_resolve_office;

    /* a docked, empty merchant-0 ship at town 1, clean equipment (0xff) so the
     * free-hold math is exactly capacity - load. */
    sid  = ships_alloc(&ships, 0);
    ship = &ships.ships[sid];
    ship->owner = 0; ship->town = 1; ship->type = 0;
    ship->capacity = 100000; ship->max_health = 6400; ship->health = 6400;
    ship->status = SHIP_ST_IDLE;
    for (k = 0; k < 24; k++)
        ship->equipment[k] = 0xff;

    /* the parchment opened on this ship in warehouse mode; WITHDRAW button 2
     * (50 barrels) -> amount 10000, but the office only holds 5000. */
    parch_init(&p, TRADE_PARTNER_SHIP_WH, sid, /*town*/ 1, /*player*/ 0);
    p.v.qty_button = 2;
    EXPECT(trade_window_build_transfer_op(&p.v, GOOD_BARREL, 1, &o), "builds the withdraw op");
    EXPECT(op_amount(&o) == 10000, "amount 10000, got %d", op_amount(&o));

    gold_before   = merch[0].gold;
    office_before = office.stock[GOOD_BARREL];

    opq_init(&q);
    opq_submit(&q, &o);
    EXPECT(opq_drain(&q, &w) == 1, "one op drained");
    opq_free(&q);

    /* the handler withdrew the office's whole 5000-unit stock (< the 10000
     * asked): ship hold rose 5000, office emptied, and NO gold moved. */
    EXPECT(ship->wares[GOOD_BARREL] == 5000, "ship hold +5000, got %d",
           ship->wares[GOOD_BARREL]);
    EXPECT(office_before - office.stock[GOOD_BARREL] == 5000,
           "office stock -5000, got %d", office_before - office.stock[GOOD_BARREL]);
    EXPECT(merch[0].gold == gold_before, "NO gold change (%d -> %d)",
           gold_before, merch[0].gold);

    ships_destroy(&ships);
}

int main(void)
{
    printf("test_trade_window: CTradeParchment op-origination (blocks B + C)\n");
    test_opcodes();
    test_field_packing();
    test_qty_button_units();
    test_max_clamp();
    test_buy_load_conversion();
    test_buy_capacity_clamp();
    test_noop_zero();
    test_roundtrip_through_dispatch();

    test_transfer_opcodes();
    test_transfer_fields();
    test_transfer_units();
    test_transfer_max_arrays();
    test_transfer_hold_clamp();
    test_transfer_noop();
    test_transfer_roundtrip();

    printf("  %d checks, %d failures\n", total, failures);
    return failures ? 1 : 0;
}
