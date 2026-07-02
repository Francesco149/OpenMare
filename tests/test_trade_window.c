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

/* ── a parchment selection view with owned Max arrays. The arrays are
 *    TRADE_NWARES (24) wide, not ECON_NGOODS (20): block A's provision goods are
 *    ids 20..23, so the Max arrays must be indexable up to good 23. ── */
typedef struct {
    trade_parchment_t v;
    int32_t buy_max[TRADE_NWARES];
    int32_t sell_max[TRADE_NWARES];
} parch_t;

static void parch_init(parch_t *p, int type, uint16_t pidx, uint16_t town,
                       uint16_t player)
{
    int g;
    memset(p, 0, sizeof(*p));
    for (g = 0; g < TRADE_NWARES; g++) {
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

/* ════════════════════════════════════════════════════════════════════════
 * Block A — the office/OUTFIT view (partner type 5): the 4-good PROVISION
 * transfer (opcode 8, trade_window_build_office_goods_op) + the fittings/aux
 * transfer (opcode 9, trade_window_build_outfit_op).
 * ════════════════════════════════════════════════════════════════════════ */

/* ── provision goods: opcode 8, good = table[row], the ×10 unit, field packing ── */
static void test_office_goods_build(void)
{
    parch_t p;
    op_t o;
    int row;

    parch_init(&p, TRADE_PARTNER_OFFICE_WH, /*ship*/ 0x3456, /*town*/ 8, /*player*/ 6);
    p.v.qty_button = 0;                 /* qty 1 */

    /* every row builds opcode 8 with good = trade_office_goods[row] (20..23) */
    for (row = 0; row < TRADE_OFFICE_NGOODS; row++) {
        EXPECT(trade_window_build_office_goods_op(&p.v, row, 1, &o), "row %d builds", row);
        EXPECT(op_opcode(&o) == OP_XFER_SHIP, "row %d -> opcode 8, got %#x", row, op_opcode(&o));
        EXPECT(op_xfer_good(&o) == trade_office_goods[row],
               "row %d good = %u, got %u", row, trade_office_goods[row], op_xfer_good(&o));
    }
    EXPECT(trade_office_goods[0] == 0x14 && trade_office_goods[3] == 0x17,
           "the 4 provision goods are ids 20..23");

    /* field packing (op_xfer_* layout): partner=window+0xf4, owner=player,
     * dir=1 withdraw / 0 deposit. */
    EXPECT(trade_window_build_office_goods_op(&p.v, 0, 1, &o), "withdraw builds");
    EXPECT(op_xfer_partner(&o) == 0x3456, "partner=window+0xf4 @+8, got %#x", op_xfer_partner(&o));
    EXPECT(op_xfer_owner(&o)   == 6, "owner=player @+0xc, got %u", op_xfer_owner(&o));
    EXPECT(op_xfer_dir(&o)     == 1, "withdraw dir=1, got %u", op_xfer_dir(&o));
    EXPECT(trade_window_build_office_goods_op(&p.v, 0, 0, &o) && op_xfer_dir(&o) == 0,
           "deposit dir=0, got %u", op_xfer_dir(&o));

    /* the flat ×10 unit: amount = qty × 10 (button 0->10, 1->50, 2->500). */
    p.v.qty_button = 0;
    trade_window_build_office_goods_op(&p.v, 0, 0, &o);
    EXPECT(op_amount(&o) == 1 * 10, "btn0 -> 10, got %d", op_amount(&o));
    p.v.qty_button = 1;
    trade_window_build_office_goods_op(&p.v, 0, 0, &o);
    EXPECT(op_amount(&o) == 5 * 10, "btn1 -> 50, got %d", op_amount(&o));
    p.v.qty_button = 2;
    trade_window_build_office_goods_op(&p.v, 0, 0, &o);
    EXPECT(op_amount(&o) == 50 * 10, "btn2 -> 500, got %d", op_amount(&o));
}

/* ── the direction picks the Max ARRAY (withdraw=sell_max, deposit=buy_max),
 *    button 3 = Max×10, and a small Max clamps ── */
static void test_office_goods_max_arrays(void)
{
    parch_t p;
    op_t o;
    uint16_t g = trade_office_goods[0];   /* good 20 */

    parch_init(&p, TRADE_PARTNER_OFFICE_WH, 0, 0, 0);
    p.v.qty_button = 3;                    /* Max */
    p.sell_max[g] = 7;                     /* withdraw cap */
    p.buy_max[g]  = 11;                    /* deposit cap */

    trade_window_build_office_goods_op(&p.v, 0, 1, &o);   /* withdraw */
    EXPECT(op_amount(&o) == 7 * 10, "withdraw uses sell_max(7)×10 -> 70, got %d", op_amount(&o));
    trade_window_build_office_goods_op(&p.v, 0, 0, &o);   /* deposit */
    EXPECT(op_amount(&o) == 11 * 10, "deposit uses buy_max(11)×10 -> 110, got %d", op_amount(&o));

    p.v.qty_button = 2;                    /* 50, clamped by a small Max */
    p.sell_max[g] = 4;
    trade_window_build_office_goods_op(&p.v, 0, 1, &o);
    EXPECT(op_amount(&o) == 4 * 10, "50 clamped to sell_max 4 -> 40, got %d", op_amount(&o));
}

/* ── WITHDRAW clamps to free hold (internal-units math), DEPOSIT ignores it ── */
static void test_office_goods_hold_clamp(void)
{
    parch_t p;
    op_t o;

    /* free = hold_capacity - hold_current×200 = 600 - 1×200 = 400 units. Ask
     * button 2 (50 -> 500 units): withdraw clamps to 400/10=40 -> 400; deposit
     * ignores free hold -> 500. */
    parch_init(&p, TRADE_PARTNER_OFFICE_WH, 0, 0, 0);
    p.v.qty_button    = 2;
    p.v.hold_capacity = 600;
    p.v.hold_current  = 1;
    trade_window_build_office_goods_op(&p.v, 0, 1, &o);
    EXPECT(op_amount(&o) == 400, "withdraw clamped to 400 free units, got %d", op_amount(&o));
    trade_window_build_office_goods_op(&p.v, 0, 0, &o);
    EXPECT(op_amount(&o) == 500, "deposit ignores free hold -> 500, got %d", op_amount(&o));
}

/* ── row OOB + zero-amount no-ops ── */
static void test_office_goods_noop(void)
{
    parch_t p;
    op_t o;

    parch_init(&p, TRADE_PARTNER_OFFICE_WH, 0, 0, 0);
    p.v.qty_button = 2;
    memset(&o, 0xcc, sizeof(o));
    EXPECT(trade_window_build_office_goods_op(&p.v, -1, 1, &o) == 0, "row -1 -> no op");
    EXPECT(trade_window_build_office_goods_op(&p.v, TRADE_OFFICE_NGOODS, 1, &o) == 0,
           "row OOB -> no op");
    EXPECT(o.w[0] == 0xccccccccu, "no-op leaves *out untouched");

    p.sell_max[trade_office_goods[0]] = 0;
    EXPECT(trade_window_build_office_goods_op(&p.v, 0, 1, &o) == 0, "sell_max 0 -> no op");
}

/* ── fittings: opcode 9, type packing (aux -1 + types 0..5), install/remove
 *    direction bit, ship/town/count fields ── */
static void test_outfit_build(void)
{
    parch_t p;
    op_t o;
    int t;

    parch_init(&p, TRADE_PARTNER_OFFICE_WH, /*ship*/ 0x789a, /*town*/ 0x0c, /*player*/ 3);
    p.v.qty_button = 0;                 /* count 1 */

    /* INSTALL (buy col): opcode 9, dir bit clear, fields. */
    EXPECT(trade_window_build_outfit_op(&p.v, 0, /*install*/1, /*count_max*/5, &o),
           "install builds");
    EXPECT(op_opcode(&o) == OP_XFER_FIT, "opcode 9, got %#x", op_opcode(&o));
    EXPECT(op_amount(&o) == 0, "type 0 @+4, got %d", op_amount(&o));
    EXPECT(op_outfit_ship(&o) == 0x789a, "ship=window+0xf4 @+0xc, got %#x", op_outfit_ship(&o));
    EXPECT(op_outfit_town(&o) == 0x0c, "town=window+0xf8 low byte, got %u", op_outfit_town(&o));
    EXPECT(op_outfit_remove(&o) == 0, "install -> strip 0, got %d", op_outfit_remove(&o));
    EXPECT(op_outfit_count(&o) == 1, "count @+0x10, got %u", op_outfit_count(&o));

    /* REMOVE (sell col): the town|dir dword gets bit 31 set. */
    EXPECT(trade_window_build_outfit_op(&p.v, 3, /*install*/0, 5, &o), "remove builds");
    EXPECT(op_outfit_remove(&o) == 1, "remove -> strip 1 (bit31), got %d", op_outfit_remove(&o));
    EXPECT(op_outfit_town(&o) == 0x0c, "town byte survives the bit-31 dir, got %u",
           op_outfit_town(&o));
    EXPECT(op_amount(&o) == 3, "type 3 @+4, got %d", op_amount(&o));

    /* the AUX row: raw type -1 -> the handler's unsigned >= 6 aux route. */
    EXPECT(trade_window_build_outfit_op(&p.v, TRADE_OUTFIT_AUX_TYPE, 1, 5, &o), "aux builds");
    EXPECT(op_amount(&o) == -1, "aux type -1 @+4, got %d", op_amount(&o));
    EXPECT((uint32_t)op_amount(&o) >= 6u, "aux amount reads unsigned >= 6");

    /* all six fitting types + aux pack their raw value. */
    for (t = -1; t <= 5; t++) {
        EXPECT(trade_window_build_outfit_op(&p.v, t, 1, 5, &o) && op_amount(&o) == t,
               "type %d packs, got %d", t, op_amount(&o));
    }
}

/* ── fitting count = min({1,5,50,count_max}[btn], count_max); count 0 no-op ── */
static void test_outfit_count(void)
{
    parch_t p;
    op_t o;

    parch_init(&p, TRADE_PARTNER_OFFICE_WH, 0, 0, 0);
    p.v.qty_button = 0;
    trade_window_build_outfit_op(&p.v, 0, 1, 5, &o);
    EXPECT(op_outfit_count(&o) == 1, "btn0 -> 1, got %u", op_outfit_count(&o));
    p.v.qty_button = 1;
    trade_window_build_outfit_op(&p.v, 0, 1, 5, &o);
    EXPECT(op_outfit_count(&o) == 5, "btn1 -> 5 (== count_max), got %u", op_outfit_count(&o));
    p.v.qty_button = 2;                 /* 50, but count_max 5 */
    trade_window_build_outfit_op(&p.v, 0, 1, 5, &o);
    EXPECT(op_outfit_count(&o) == 5, "btn2 50 clamped to count_max 5, got %u", op_outfit_count(&o));
    p.v.qty_button = 3;                 /* Max = count_max */
    trade_window_build_outfit_op(&p.v, 0, 1, 8, &o);
    EXPECT(op_outfit_count(&o) == 8, "btn3 -> count_max 8, got %u", op_outfit_count(&o));

    p.v.qty_button = 0;                 /* count_max 0 -> count 0 -> no op */
    memset(&o, 0xdd, sizeof(o));
    EXPECT(trade_window_build_outfit_op(&p.v, 0, 1, 0, &o) == 0, "count_max 0 -> no op");
    EXPECT(o.w[0] == 0xddddddddu, "no-op leaves *out untouched");
}

/* ── whole path: a PROVISION-goods WITHDRAW click, drained through dispatch,
 *    moves the office's supply stock (good 20, ×10 unit) into the ship with NO
 *    gold change — the retail good gate (< 0x18) now admits it ── */
static void test_office_goods_roundtrip(void)
{
    ships_t ships;
    trade_office_t office;
    trade_world_t w;
    parch_t p;
    opq_t q;
    op_t o;
    uint16_t sid, g;
    ship_t *ship;
    int k;

    memset(&office, 0, sizeof(office));
    ships_init(&ships);
    g = trade_office_goods[0];          /* good 20 (a ×10 supply slot) */
    office.owner = 0; office.town = 1;
    office.stock[g] = 300;              /* office holds 300 supply units */
    office.avg_price[g] = 2.0f;
    g_rt_office = &office;

    memset(&w, 0, sizeof(w));
    w.ships = &ships; w.town_count = NTOWNS; w.merchant_count = NMERCH;
    w.office_ctx = NULL; w.resolve_office = cb_resolve_office;

    sid  = ships_alloc(&ships, 0);
    ship = &ships.ships[sid];
    ship->owner = 0; ship->town = 1; ship->type = 0;
    ship->capacity = 100000; ship->max_health = 6400; ship->health = 6400;
    ship->status = SHIP_ST_IDLE;
    for (k = 0; k < 24; k++) ship->equipment[k] = 0xff;

    /* office/outfit view on this ship at town 1; WITHDRAW button 2 (50 -> 500
     * units), but the office only holds 300. */
    parch_init(&p, TRADE_PARTNER_OFFICE_WH, sid, /*town*/ 1, /*player*/ 0);
    p.v.qty_button = 2;
    EXPECT(trade_window_build_office_goods_op(&p.v, 0, /*withdraw*/1, &o), "builds the withdraw op");
    EXPECT(op_amount(&o) == 500, "amount 500, got %d", op_amount(&o));

    opq_init(&q);
    opq_submit(&q, &o);
    EXPECT(opq_drain(&q, &w) == 1, "one op drained");
    opq_free(&q);

    EXPECT(ship->wares[g] == 300, "ship supply hold +300, got %d", ship->wares[g]);
    EXPECT(office.stock[g] == 0, "office supply stock emptied, got %d", office.stock[g]);

    ships_destroy(&ships);
}

/* ── whole path: an INSTALL outfit click (a fitting, then aux), drained through
 *    dispatch, installs the fitting + debits the office inventory ── */
static void test_outfit_roundtrip(void)
{
    ships_t ships;
    trade_office_t office;
    trade_world_t w;
    parch_t p;
    opq_t q;
    op_t o;
    uint16_t sid;
    ship_t *ship;
    int k;

    memset(&office, 0, sizeof(office));
    ships_init(&ships);
    office.owner = 0; office.town = 1;
    office.fitting_stock[0] = 5000;    /* type-0 (light, weight 1000): 5 available */
    office.aux_pool = 4;
    g_rt_office = &office;

    memset(&w, 0, sizeof(w));
    w.ships = &ships; w.town_count = NTOWNS; w.merchant_count = NMERCH;
    w.office_ctx = NULL; w.resolve_office = cb_resolve_office;

    sid  = ships_alloc(&ships, 0);
    ship = &ships.ships[sid];
    ship->owner = 0; ship->town = 1; ship->type = 0;
    ship->capacity = 100000; ship->max_health = 6400; ship->health = 6400;
    ship->status = SHIP_ST_IDLE;
    for (k = 0; k < 24; k++) ship->equipment[k] = 0xff;

    /* office/outfit view on this ship; INSTALL one type-0 fitting (buy column,
     * button 0 -> count 1). */
    parch_init(&p, TRADE_PARTNER_OFFICE_WH, sid, /*town*/ 1, /*player*/ 0);
    p.v.qty_button = 0;
    EXPECT(trade_window_build_outfit_op(&p.v, /*type*/0, /*install*/1, /*count_max*/5, &o),
           "builds the install op");
    opq_init(&q);
    opq_submit(&q, &o);
    EXPECT(opq_drain(&q, &w) == 1, "one op drained");
    opq_free(&q);
    EXPECT(ship->equipment[0] == 0, "type-0 fitting installed, got %u", ship->equipment[0]);
    EXPECT(office.fitting_stock[0] == 4000, "office fitting stock -1000, got %d",
           office.fitting_stock[0]);

    /* an AUX install (type -1 -> aux mode): 3 units into the ship's aux hold,
     * draining the office pool — proving the -1 -> unsigned>=6 route end to end. */
    p.v.qty_button = 3;                 /* Max = count_max = 3 */
    EXPECT(trade_window_build_outfit_op(&p.v, TRADE_OUTFIT_AUX_TYPE, 1, /*count_max*/3, &o),
           "builds the aux install op");
    opq_init(&q);
    opq_submit(&q, &o);
    opq_drain(&q, &w);
    opq_free(&q);
    EXPECT(ship->aux_hold == 3, "ship aux hold +3, got %u", ship->aux_hold);
    EXPECT(office.aux_pool == 1, "office aux pool 4->1, got %d", office.aux_pool);

    ships_destroy(&ships);
}

int main(void)
{
    printf("test_trade_window: CTradeParchment op-origination (blocks A + B + C)\n");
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

    test_office_goods_build();
    test_office_goods_max_arrays();
    test_office_goods_hold_clamp();
    test_office_goods_noop();
    test_outfit_build();
    test_outfit_count();
    test_office_goods_roundtrip();
    test_outfit_roundtrip();

    printf("  %d checks, %d failures\n", total, failures);
    return failures ? 1 : 0;
}
