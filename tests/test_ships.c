/*
 * test_ships.c — the M3 SHIPS at-sea core (src/ships.c): entity
 * alloc/free, the x-sorted order list, the byte-exact speed formula,
 * the storm system (quirk #77), and the movement/wear step (quirk #78).
 *
 * Pure logic: no fixtures, no I/O. Expected speed values are hand-derived
 * from the FUN_005170f0 formula with the dumped 0x67366c table; storm
 * expectations follow docs/findings/ships-convoys.md's storm-tick section
 * verbatim (incl. the solo-vs-convoy damage-clamp asymmetry).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ships.h"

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

/* ── env instrumentation ── */

typedef struct {
    int dirty_calls;
    int drop_route_calls;
    uint16_t last_dropped;
    int detour_calls;
    uint16_t last_safe_wp;
    int aim_calls;
    uint32_t last_aim_speed;
    int16_t last_aim_x, last_aim_y;
    int pos_to_town_ret;
    int op_calls;
    uint16_t last_op[5];
    int event_calls;
    uint16_t last_event_code;
    uint8_t  last_event_merchant;
    int ai_merchants;      /* bitmask by merchant index */
    int touch_count;
    uint8_t touched[16];
    int route_release_calls;
    uint16_t last_route_released;
    int side_alloc_calls;
    uint16_t side_alloc_ret;      /* value the alloc seam hands back */
    int detach_calls;
    uint16_t last_detach_cid, last_detach_ship;
    int exp_sched_calls;
    int exp_view_calls;
    int drift_calls;
    uint16_t last_drift_leader, last_drift_arg;
    int human_notify_calls;
    uint16_t last_human_leader;
    uint32_t town_flag_val;       /* what town_flags returns */
    int32_t merchant_gold_val;    /* what merchant_gold returns */
    int32_t merchant_gold_set;    /* last value written by merchant_set_gold */
    int set_gold_calls;

    /* ── convoy pump seams (pm121) ── */
    int use_gold8;                /* 1 -> gold lives in gold8[] per merchant */
    int32_t gold8[8];
    int nav_plot_calls;
    int16_t last_plot_x1, last_plot_y1;
    uint32_t nav_plot_eta;        /* added into *eta by cb_nav_plot */
    int view_depart_calls; uint16_t last_view_depart;
    int view_dock_calls;   uint16_t last_view_dock;
    int convoy_close_calls;
    int ai_think_calls;
    int ai_retarget_calls; uint16_t last_retarget;
    int ai_patrol_calls;
    int presence_calls; uint8_t last_presence_town, last_presence_merchant;
    int route_continue_calls;
    int autoroute_arrive_calls; uint16_t last_arrive_cid, last_arrive_leader;
    int reroute_calls;
    int ambush_calls, ambush_ret;
    int follow_calls, follow_ret;
    int32_t ledger[16][2][24];   /* per town: +0x370 outbound, +0x670 expected */
    uint16_t arrivals[16];
    uint16_t convoy_list[16];          /* town +0x820 heads */
    uint16_t ship_list[16][2];         /* town +0x81c / +0x81e heads */
    uint8_t merchant_raw[0x650];
    int distance_ret;
    int repute_calls, last_repute_n, last_repute_done; uint8_t last_repute_m;
    int ledger_calls; int32_t ledger_out, ledger_in;
    int notice_calls; uint8_t last_notice_to; uint8_t last_notice[16];
    int pirate_scan_calls, pirate_scan_ret;
    int pirate_decide_calls, pirate_decide_ret;
    int pirate_engage_calls; uint16_t last_engage_cid;
    int pirate_cruise_calls, pirate_cruise_ret;
    int view_release_calls;
    int ai_autotrade_calls;
    int fleet_daily_calls;
    int voyage_calls; int32_t last_voyage_cargo;
    int loss_notice_calls;
    int ship_purge_calls;
} envstate_t;

static int cb_is_ai(void *ctx, uint8_t m)
{ return ((envstate_t *)ctx)->ai_merchants >> m & 1; }

static uint8_t cb_home(void *ctx, uint8_t m)
{ (void)ctx; (void)m; return 7; }

static int cb_approach(void *ctx, uint8_t town, int16_t *x, int16_t *y)
{ (void)ctx; *x = (int16_t)(town * 100); *y = (int16_t)(town * 100 + 50); return 1; }

static uint8_t cb_detour(void *ctx, ship_t *ship, int16_t sx, int16_t sy,
                         uint16_t safe_wp)
{
    envstate_t *st = (envstate_t *)ctx;
    (void)ship; (void)sx; (void)sy;
    st->detour_calls++;
    st->last_safe_wp = safe_wp;
    return 0;                 /* static test route: never heap-owned */
}

static void cb_aim(void *ctx, ship_t *ship, uint32_t speed,
                   int16_t wx, int16_t wy)
{
    envstate_t *st = (envstate_t *)ctx;
    (void)ship;
    st->aim_calls++;
    st->last_aim_speed = speed;
    st->last_aim_x = wx;
    st->last_aim_y = wy;
}

static int cb_pos_to_town(void *ctx, int16_t x, int16_t y)
{ (void)x; (void)y; return ((envstate_t *)ctx)->pos_to_town_ret; }

static void cb_dirty(void *ctx)
{ ((envstate_t *)ctx)->dirty_calls++; }

static void cb_drop_route(void *ctx, uint16_t id)
{
    envstate_t *st = (envstate_t *)ctx;
    st->drop_route_calls++;
    st->last_dropped = id;
}

static void cb_op(void *ctx, const uint16_t rec[5])
{
    envstate_t *st = (envstate_t *)ctx;
    st->op_calls++;
    memcpy(st->last_op, rec, sizeof(st->last_op));
}

static void cb_event(void *ctx, uint8_t merchant, uint16_t code,
                     int16_t x, int16_t y, uint16_t arg)
{
    envstate_t *st = (envstate_t *)ctx;
    (void)x; (void)y; (void)arg;
    st->event_calls++;
    st->last_event_code = code;
    st->last_event_merchant = merchant;
}

static void cb_merchant_touch(void *ctx, uint8_t m)
{
    envstate_t *st = (envstate_t *)ctx;
    if (st->touch_count < 16)
        st->touched[st->touch_count] = m;
    st->touch_count++;
}

static void cb_route_release(void *ctx, uint16_t idx)
{
    envstate_t *st = (envstate_t *)ctx;
    st->route_release_calls++;
    st->last_route_released = idx;
}

static uint16_t cb_side_alloc(void *ctx)
{
    envstate_t *st = (envstate_t *)ctx;
    st->side_alloc_calls++;
    return st->side_alloc_ret;
}

static void cb_member_detach(void *ctx, uint16_t cid, uint16_t dead)
{
    envstate_t *st = (envstate_t *)ctx;
    st->detach_calls++;
    st->last_detach_cid = cid;
    st->last_detach_ship = dead;
}

static void cb_exp_sched(void *ctx, uint16_t cid, uint32_t tick)
{ (void)cid; (void)tick; ((envstate_t *)ctx)->exp_sched_calls++; }

static void cb_exp_view(void *ctx)
{ ((envstate_t *)ctx)->exp_view_calls++; }

static void cb_drift(void *ctx, uint16_t rec, uint16_t leader, uint16_t arg)
{
    envstate_t *st = (envstate_t *)ctx;
    (void)rec;
    st->drift_calls++;
    st->last_drift_leader = leader;
    st->last_drift_arg = arg;
}

static void cb_human_notify(void *ctx, uint16_t rec, uint16_t leader)
{
    envstate_t *st = (envstate_t *)ctx;
    (void)rec;
    st->human_notify_calls++;
    st->last_human_leader = leader;
}

static uint32_t cb_town_flags(void *ctx, uint8_t town)
{ (void)town; return ((envstate_t *)ctx)->town_flag_val; }

static int32_t cb_merchant_gold(void *ctx, uint8_t m)
{
    envstate_t *st = (envstate_t *)ctx;
    return st->use_gold8 ? st->gold8[m & 7] : st->merchant_gold_val;
}

static void cb_merchant_set_gold(void *ctx, uint8_t m, int32_t gold)
{
    envstate_t *st = (envstate_t *)ctx;
    st->set_gold_calls++;
    st->merchant_gold_set = gold;
    if (st->use_gold8)
        st->gold8[m & 7] = gold;
}

/* ── convoy pump seam callbacks ── */

static uint8_t cb_nav_plot(void *ctx, ship_t *ship, int16_t x0, int16_t y0,
                           int16_t x1, int16_t y1, uint32_t *eta)
{
    envstate_t *st = (envstate_t *)ctx;
    (void)ship; (void)x0; (void)y0;
    st->nav_plot_calls++;
    st->last_plot_x1 = x1;
    st->last_plot_y1 = y1;
    *eta += st->nav_plot_eta;
    return 0;                     /* test routes are never heap-owned */
}

static void cb_view_depart(void *ctx, uint16_t id)
{
    envstate_t *st = (envstate_t *)ctx;
    st->view_depart_calls++;
    st->last_view_depart = id;
}

static void cb_view_dock(void *ctx, uint16_t id)
{
    envstate_t *st = (envstate_t *)ctx;
    st->view_dock_calls++;
    st->last_view_dock = id;
}

static void cb_convoy_close(void *ctx, uint16_t cid)
{ (void)cid; ((envstate_t *)ctx)->convoy_close_calls++; }

static void cb_ai_think(void *ctx, uint16_t id)
{ (void)id; ((envstate_t *)ctx)->ai_think_calls++; }

static void cb_ai_retarget(void *ctx, uint16_t id)
{
    envstate_t *st = (envstate_t *)ctx;
    st->ai_retarget_calls++;
    st->last_retarget = id;
}

static void cb_ai_patrol(void *ctx, uint16_t cid)
{ (void)cid; ((envstate_t *)ctx)->ai_patrol_calls++; }

static void cb_presence(void *ctx, uint8_t town, uint8_t merchant)
{
    envstate_t *st = (envstate_t *)ctx;
    st->presence_calls++;
    st->last_presence_town = town;
    st->last_presence_merchant = merchant;
}

static void cb_route_continue(void *ctx, uint16_t cid)
{ (void)cid; ((envstate_t *)ctx)->route_continue_calls++; }

static void cb_autoroute_arrive(void *ctx, uint16_t cid, uint16_t leader, uint8_t town)
{
    envstate_t *st = (envstate_t *)ctx;
    st->autoroute_arrive_calls++;
    st->last_arrive_cid = cid;
    st->last_arrive_leader = leader;
}

static void cb_reroute(void *ctx, uint16_t cid, uint16_t leader)
{ (void)cid; (void)leader; ((envstate_t *)ctx)->reroute_calls++; }

static int cb_ambush(void *ctx, uint16_t id)
{
    envstate_t *st = (envstate_t *)ctx;
    (void)id;
    st->ambush_calls++;
    return st->ambush_ret;
}

static int cb_follow(void *ctx, uint16_t id)
{
    envstate_t *st = (envstate_t *)ctx;
    (void)id;
    st->follow_calls++;
    return st->follow_ret;
}

static int32_t *cb_town_ledger(void *ctx, uint16_t town, int which)
{ return ((envstate_t *)ctx)->ledger[town & 15][which]; }

static uint16_t *cb_arrivals(void *ctx, uint16_t town)
{ return &((envstate_t *)ctx)->arrivals[town & 15]; }

static uint16_t *cb_convoy_list(void *ctx, uint16_t town)
{ return &((envstate_t *)ctx)->convoy_list[town & 15]; }

static uint16_t *cb_ship_list(void *ctx, uint16_t town, int which)
{ return &((envstate_t *)ctx)->ship_list[town & 15][which & 1]; }

static const uint8_t *cb_merchant_raw(void *ctx, uint8_t m)
{ (void)m; return ((envstate_t *)ctx)->merchant_raw; }

static int cb_distance(void *ctx, uint8_t a, uint8_t b)
{ (void)a; (void)b; return ((envstate_t *)ctx)->distance_ret; }

static void cb_repute(void *ctx, uint8_t m, int n, int done)
{
    envstate_t *st = (envstate_t *)ctx;
    st->repute_calls++;
    st->last_repute_m = m;
    st->last_repute_n = n;
    st->last_repute_done = done;
}

static void cb_ledger(void *ctx, uint8_t m, int income, int32_t amount)
{
    envstate_t *st = (envstate_t *)ctx;
    (void)m;
    st->ledger_calls++;
    if (income) st->ledger_in += amount; else st->ledger_out += amount;
}

static void cb_chronicle(void *ctx, uint8_t to, const uint8_t rec[16])
{
    envstate_t *st = (envstate_t *)ctx;
    st->notice_calls++;
    st->last_notice_to = to;
    memcpy(st->last_notice, rec, 16);
}

static int cb_pirate_scan(void *ctx, uint16_t id)
{
    envstate_t *st = (envstate_t *)ctx;
    (void)id;
    st->pirate_scan_calls++;
    return st->pirate_scan_ret;
}

static int cb_pirate_decide(void *ctx, uint16_t id)
{
    envstate_t *st = (envstate_t *)ctx;
    (void)id;
    st->pirate_decide_calls++;
    return st->pirate_decide_ret;
}

static void cb_pirate_engage(void *ctx, uint16_t cid)
{
    envstate_t *st = (envstate_t *)ctx;
    st->pirate_engage_calls++;
    st->last_engage_cid = cid;
}

static int cb_pirate_cruise(void *ctx, uint16_t cid)
{
    envstate_t *st = (envstate_t *)ctx;
    (void)cid;
    st->pirate_cruise_calls++;
    return st->pirate_cruise_ret;
}

static void cb_view_release(void *ctx, uint16_t id)
{ (void)id; ((envstate_t *)ctx)->view_release_calls++; }

static void cb_ai_autotrade(void *ctx, uint16_t id)
{ (void)id; ((envstate_t *)ctx)->ai_autotrade_calls++; }

static void cb_fleet_daily(void *ctx)
{ ((envstate_t *)ctx)->fleet_daily_calls++; }

static void cb_voyage(void *ctx, uint8_t m, int32_t cargo, uint32_t cap)
{
    envstate_t *st = (envstate_t *)ctx;
    (void)m; (void)cap;
    st->voyage_calls++;
    st->last_voyage_cargo = cargo;
}

static void cb_loss_notice(void *ctx, uint16_t id)
{ (void)id; ((envstate_t *)ctx)->loss_notice_calls++; }

static void cb_ship_purge(void *ctx, uint16_t id, uint16_t code)
{ (void)id; (void)code; ((envstate_t *)ctx)->ship_purge_calls++; }

static envstate_t ES;

static int16_t ship_ix(const ship_t *e) { return (int16_t)(e->x >> 16); }
static int16_t ship_iy(const ship_t *e) { return (int16_t)(e->y >> 16); }

static int f_near(float a, float b)
{ float d = a - b; return d < 1e-4f && d > -1e-4f; }

static ships_env_t make_env(void)
{
    ships_env_t env;
    memset(&env, 0, sizeof(env));
    memset(&ES, 0, sizeof(ES));
    memset(ES.convoy_list, 0xff, sizeof ES.convoy_list);
    memset(ES.ship_list, 0xff, sizeof ES.ship_list);
    ES.pos_to_town_ret = -1;
    env.ctx = &ES;
    env.player = 0;
    env.merchant_count = 4;
    env.town_count = 40;
    env.sim_live = 1;
    env.merchant_is_ai = cb_is_ai;
    env.merchant_home_town = cb_home;
    env.town_approach = cb_approach;
    env.nav_detour = cb_detour;
    env.nav_aim = cb_aim;
    env.nav_pos_to_town = cb_pos_to_town;
    env.view_dirty = cb_dirty;
    env.view_drop_route = cb_drop_route;
    env.enqueue_op = cb_op;
    env.post_event = cb_event;
    env.merchant_touch = cb_merchant_touch;
    env.trade_route_count = 10;
    env.trade_route_release = cb_route_release;
    env.side_record_alloc = cb_side_alloc;
    env.member_view_detach = cb_member_detach;
    env.town_flags = cb_town_flags;
    env.drift_nudge = cb_drift;
    env.human_notify = cb_human_notify;
    env.expedition_sched_alloc = cb_exp_sched;
    env.view_expedition_event = cb_exp_view;
    env.merchant_gold = cb_merchant_gold;
    env.merchant_set_gold = cb_merchant_set_gold;
    env.view_depart = cb_view_depart;
    env.view_dock = cb_view_dock;
    env.view_convoy_close = cb_convoy_close;
    env.ai_think = cb_ai_think;
    env.ai_retarget = cb_ai_retarget;
    env.ai_patrol_op = cb_ai_patrol;
    env.presence_clear = cb_presence;
    env.route_continue = cb_route_continue;
    env.autoroute_arrive = cb_autoroute_arrive;
    env.pirate_reroute = cb_reroute;
    env.ambush_check = cb_ambush;
    env.follow_step = cb_follow;
    env.nav_plot = cb_nav_plot;
    env.town_ledger = cb_town_ledger;
    env.town_arrivals = cb_arrivals;
    env.town_convoy_list = cb_convoy_list;
    env.town_ship_list = cb_ship_list;
    env.merchant_raw = cb_merchant_raw;
    env.town_distance = cb_distance;
    env.captain_repute = cb_repute;
    env.merchant_ledger = cb_ledger;
    env.chronicle = cb_chronicle;
    env.pirate_scan = cb_pirate_scan;
    env.pirate_decide = cb_pirate_decide;
    env.pirate_engage = cb_pirate_engage;
    env.pirate_cruise = cb_pirate_cruise;
    env.view_release = cb_view_release;
    env.ai_autotrade = cb_ai_autotrade;
    env.fleet_daily = cb_fleet_daily;
    env.merchant_voyage = cb_voyage;
    env.loss_notice = cb_loss_notice;
    env.view_ship_purge = cb_ship_purge;
    return env;
}

static void set_pos(ship_t *e, int16_t x, int16_t y)
{
    e->x = (uint32_t)(uint16_t)x << 16;
    e->y = (uint32_t)(uint16_t)y << 16;
}

/* alloc + place a plain ship at (x,y) with sane vitals */
static uint16_t mk_ship(ships_t *s, int16_t x, int16_t y)
{
    uint16_t id = ships_alloc(s, 0);
    ship_t *e = &s->ships[id];
    set_pos(e, x, y);
    e->owner = 0;
    e->capacity = 1000;
    e->max_health = 6400;
    e->health = 6400;
    return id;
}

/* walk the order chain leftmost-first; returns count, ids into out[] */
static int order_chain(ships_t *s, uint16_t from, uint16_t *out, int max)
{
    uint16_t cur = from;
    int n = 0;
    /* rewind to the leftmost */
    while (cur < s->ships_size && s->ships[cur].order_prev < s->ships_size)
        cur = s->ships[cur].order_prev;
    while (cur < s->ships_size && n < max) {
        out[n++] = cur;
        cur = s->ships[cur].order_next;
    }
    return n;
}

/* ── tests ── */

static void test_alloc_free(void)
{
    ships_t s;
    uint16_t a, b;
    ships_init(&s);

    a = ships_alloc(&s, 0);
    EXPECT(a != SHIPS_NONE, "first alloc works");
    EXPECT(s.ships_size == SHIPS_GROW, "grew by 0x40, got %u", s.ships_size);
    EXPECT(s.ships[a].status == 0, "fresh record status 0");
    EXPECT(s.ships[a].next == SHIPS_NONE, "fresh record unlinked");
    EXPECT(s.ships[a].owner == 0xff, "fresh record unowned");

    /* exhaust the first block */
    {
        int i;
        for (i = 1; i < (int)SHIPS_GROW; i++)
            (void)ships_alloc(&s, 0);
        b = ships_alloc(&s, 0);
        EXPECT(s.ships_size == 2 * SHIPS_GROW, "second grow, got %u",
               s.ships_size);
        EXPECT(b == SHIPS_GROW, "second block starts at 0x40, got %u", b);
    }

    /* free + reuse */
    s.ships[a].flags137 = 0;
    ships_free(&s, NULL, a);
    EXPECT(s.ships[a].status == SHIP_ST_FREE, "freed record marked FREE");
    EXPECT(s.free_ships == a, "freed record heads the free list");
    ships_free(&s, NULL, a);                 /* double free must be safe */
    EXPECT(s.free_ships == a, "double free is a no-op");
    b = ships_alloc(&s, 0);
    EXPECT(b == a, "freed record is reused");

    /* segregated free list */
    s.ships[b].flags137 = 1;
    ships_free(&s, NULL, b);
    EXPECT(s.free_ships_alt == b, "flags137 lands on the alt list");
    {
        uint16_t c = ships_alloc(&s, 0);
        EXPECT(c != b, "alloc does not draw from the alt list");
    }
    ships_destroy(&s);
}

static void test_order_list(void)
{
    ships_t s;
    uint16_t a, b, c, chain[8];
    int n;
    ships_init(&s);

    a = mk_ship(&s, 20, 0);
    b = mk_ship(&s, 10, 0);
    c = mk_ship(&s, 30, 0);

    /* anchor the list on `a` (retail: the first at-sea entity) */
    s.sea_head = a;
    s.ships[a].order_prev = SHIPS_NONE;
    s.ships[a].order_next = SHIPS_NONE;

    ships_order_splice(&s, b, SHIPS_NONE);   /* clamps to anchor a */
    ships_order_splice(&s, c, a);
    n = order_chain(&s, a, chain, 8);
    EXPECT(n == 3, "3 entities linked, got %d", n);
    EXPECT(chain[0] == b && chain[1] == a && chain[2] == c,
           "ascending x order b(10) a(20) c(30), got %u %u %u",
           chain[0], chain[1], chain[2]);

    /* move b to the right and resort */
    set_pos(&s.ships[b], 25, 0);
    ships_order_resort(&s, b);
    n = order_chain(&s, a, chain, 8);
    EXPECT(n == 3 && chain[0] == a && chain[1] == b && chain[2] == c,
           "resort moved b between a and c, got %u %u %u",
           chain[0], chain[1], chain[2]);

    /* unlink the middle */
    ships_order_unlink(&s, b);
    n = order_chain(&s, a, chain, 8);
    EXPECT(n == 2 && chain[0] == a && chain[1] == c,
           "unlink patched neighbors, got n=%d", n);
    EXPECT(s.ships[b].order_prev == SHIPS_NONE &&
           s.ships[b].order_next == SHIPS_NONE, "unlinked entity cleared");

    /* re-splicing an already-linked entity only resorts */
    set_pos(&s.ships[c], 5, 0);
    ships_order_splice(&s, c, a);
    n = order_chain(&s, a, chain, 8);
    EXPECT(n == 2 && chain[0] == c && chain[1] == a,
           "splice of linked entity resorted to front, got %u %u",
           chain[0], chain[1]);
    ships_destroy(&s);
}

static void test_speed(void)
{
    ship_t e;
    memset(&e, 0, sizeof(e));
    e.type = 0;                     /* base 635 */
    e.capacity = 1000;
    e.max_health = 1000;
    e.health = 1000;
    e.load = 0;
    /* full health: factor = 1000*0x82/1000 + 0xa5 = 0x127 -> clamp 0x100;
     * speed = ((0x1000*635)>>12) * 0x100 >> 10 = 635*256/1024 = 158 */
    EXPECT(ship_speed(&e) == 158, "empty/full-health snaikka = 158, got %u",
           ship_speed(&e));
    /* half load: load_f = 0x1000 - 500*0x266/1000 = 0x1000-307 = 3789;
     * (3789*635)>>12 = 587; *0x100>>10 = 146 */
    e.load = 500;
    EXPECT(ship_speed(&e) == 146, "half-load = 146, got %u", ship_speed(&e));
    /* battered: health 10 -> 10*0x82/1000+0xa5 = 0xa6 < 0xcc floor;
     * empty: 635 * 0xcc >> 10 = 126 */
    e.load = 0;
    e.health = 10;
    EXPECT(ship_speed(&e) == 126, "low-health floor = 126, got %u",
           ship_speed(&e));
    /* type table: cog (2) base 520 empty full = 520*256>>10 = 130 */
    e.type = 2;
    e.health = 1000;
    EXPECT(ship_speed(&e) == 130, "cog = 130, got %u", ship_speed(&e));
    e.capacity = 0;
    EXPECT(ship_speed(&e) == 0, "div0 guard");
}

static void test_storm_spawn_expiry(void)
{
    ships_t s;
    ships_env_t env = make_env();
    int slot, i;
    uint16_t eid;

    ships_init(&s);
    /* anchor: one ship on the sea list so the splice has an anchor */
    eid = mk_ship(&s, 500, 500);
    s.sea_head = eid;

    slot = ships_storm_spawn(&s, &env, 0, 0xf, 100, 100);
    EXPECT(slot == 0, "first storm in slot 0, got %d", slot);
    EXPECT(s.storms[0].entity < s.ships_size, "entity allocated");
    EXPECT(s.ships[s.storms[0].entity].klass == SHIP_CLASS_STORM,
           "class-4 entity");
    EXPECT(ES.dirty_calls == 1, "map dirtied on spawn");
    {
        uint16_t chain[4];
        int n = order_chain(&s, eid, chain, 4);
        EXPECT(n == 2, "storm entered the order list, chain=%d", n);
        EXPECT(chain[0] == s.storms[0].entity,
               "storm (x=100) sorted left of the ship (x=500)");
    }

    /* fill the registry: 15 more spawn, the 17th is dropped */
    for (i = 1; i < 16; i++)
        EXPECT(ships_storm_spawn(&s, &env, 0, 0x100, (int16_t)(1000 + i), 0)
                   == i, "slot %d", i);
    EXPECT(ships_storm_spawn(&s, &env, 0, 0x100, 2000, 0) == -1,
           "registry full -> dropped");

    /* stationary + expiry: duration 0x10 -> 8 -> expired */
    {
        uint16_t storm = s.storms[0].entity;
        uint32_t ox = s.ships[storm].x;
        ships_storm_tick(&s, &env);
        EXPECT(s.ships[storm].x == ox, "storms do not drift");
        EXPECT(s.ships[storm].status == SHIP_ST_STORM,
               "storm status re-forced to 0x15");
        EXPECT(s.storms[0].duration == 7, "duration -8, got %u",
               s.storms[0].duration);
        ships_storm_tick(&s, &env);
        EXPECT(s.storms[0].entity == SHIPS_NONE, "slot freed");
        EXPECT(s.ships[storm].status == SHIP_ST_FREE, "entity freed");
        EXPECT(s.free_ships == storm, "entity on the free list");
        EXPECT(s.ships[storm].order_prev == SHIPS_NONE,
               "entity left the order list");
    }
    ships_destroy(&s);
}

static void test_storm_damage_stall(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t solo, m1, m2, far_y, far_x;

    ships_init(&s);
    solo = mk_ship(&s, 110, 105);     /* dist^2 = 100+25 < 784: in core */
    far_y = mk_ship(&s, 110, 140);    /* |dy| = 40 > 36: outside the box */
    far_x = mk_ship(&s, 300, 100);    /* outside the x window */
    m1 = mk_ship(&s, 95, 95);
    m2 = mk_ship(&s, 96, 200);   /* out of the box: only hit convoy-wide */
    s.sea_head = solo;
    s.ships[solo].order_prev = SHIPS_NONE;
    s.ships[solo].order_next = SHIPS_NONE;
    ships_order_splice(&s, far_y, SHIPS_NONE);
    ships_order_splice(&s, far_x, SHIPS_NONE);
    ships_order_splice(&s, m1, SHIPS_NONE);
    ships_order_splice(&s, m2, SHIPS_NONE);

    /* convoy for m1+m2 */
    s.convoys = (convoy_t *)calloc(1, sizeof(convoy_t));
    s.convoys_size = 1;
    s.convoys[0].members = m1;
    s.ships[m1].next = m2;
    s.ships[m2].next = SHIPS_NONE;
    s.ships[m1].convoy = 0;
    s.ships[m2].convoy = 0;
    s.ships[m1].health = 50;          /* would go negative unclamped */
    s.ships[m2].health = 200;

    s.ships[solo].health = 50;        /* solo: NOT clamped (quirk #77) */
    s.ships[solo].vx = 0x8000;        /* +0.5 cells/tick */
    s.ships[solo].x = ((uint32_t)110 << 16) | 0x8000u; /* x = 110.5 */

    EXPECT(ships_storm_spawn(&s, &env, 0, 0x100, 100, 100) == 0, "spawned");
    ships_storm_tick(&s, &env);

    /* type 0: damage max>>6 = 100 */
    EXPECT(s.ships[solo].health == 50 - 100,
           "solo ship unclamped: %d", s.ships[solo].health);
    EXPECT(s.ships[solo].dirty & SHIP_DIRTY_DAMAGE, "damage flag set");
    EXPECT(s.ships[m1].health == 1, "convoy member clamped to 1, got %d",
           s.ships[m1].health);
    EXPECT(s.ships[m2].health == 100, "member 2 took 100, got %d",
           s.ships[m2].health);
    EXPECT(s.convoys[0].flags32 & 0x100u, "convoy storm-hit flag");
    EXPECT(s.ships[far_y].health == 6400, "outside y window: untouched");
    EXPECT(s.ships[far_x].health == 6400, "outside x window: untouched");

    /* the stall rewound the fraction but not the cell */
    EXPECT(s.ships[solo].x == ((uint32_t)110 << 16),
           "stall rewound to the cell edge, got %08x", s.ships[solo].x);

    /* convoy positions synced to the stalled member */
    EXPECT(s.ships[m2].x == s.ships[m1].x && s.ships[m2].y == s.ships[m1].y,
           "convoy positions synced");

    ships_destroy(&s);
}

static void test_storm_types(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t v;

    /* type 1: stall only, no damage */
    ships_init(&s);
    v = mk_ship(&s, 105, 100);
    s.sea_head = v;
    s.ships[v].vx = 0x4000;
    s.ships[v].x |= 0x8000u;
    EXPECT(ships_storm_spawn(&s, &env, 1, 0x100, 100, 100) == 0, "type 1");
    ships_storm_tick(&s, &env);
    EXPECT(s.ships[v].health == 6400, "type 1 does no damage, got %d",
           s.ships[v].health);
    EXPECT((s.ships[v].x & 0xffffu) == 0, "type 1 stalls");
    ships_destroy(&s);

    /* type 2 (winter): double damage, NO stall */
    ships_init(&s);
    v = mk_ship(&s, 105, 100);
    s.sea_head = v;
    s.ships[v].vx = 0x4000;
    s.ships[v].x |= 0x8000u;
    EXPECT(ships_storm_spawn(&s, &env, 2, 0x100, 100, 100) == 0, "type 2");
    ships_storm_tick(&s, &env);
    EXPECT(s.ships[v].health == 6400 - (6400 >> 5),
           "winter damage max>>5, got %d", s.ships[v].health);
    EXPECT((s.ships[v].x & 0xffffu) == 0x8000u, "winter storms do not stall");
    ships_destroy(&s);
}

static void test_storm_avoidance(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t v;
    static int16_t pts[4][2] = { {105, 100}, {102, 102}, {120, 100}, {300, 300} };
    static ship_route_t route;

    ships_init(&s);
    v = mk_ship(&s, 105, 100);
    s.sea_head = v;
    s.side_count = 1;                /* one side-record exists */
    route.points = pts;
    route.len = 4;
    s.ships[v].route = &route;
    s.ships[v].route_needs_free = 0; /* static route: never freed */
    s.ships[v].waypoint = 0;
    s.ships[v].vx = 0x1234;
    s.ships[v].avoid_latch = 3;      /* points[3] far from the storm */

    /* no side-record: no detour */
    s.ships[v].side_record = SHIPS_NONE;
    EXPECT(ships_storm_spawn(&s, &env, 1, 0x100, 100, 100) == 0, "spawn");
    ships_storm_tick(&s, &env);
    EXPECT(ES.detour_calls == 0, "no side-record -> no avoidance");

    /* with a side-record: detour to the first waypoint >36 units out */
    s.ships[v].side_record = 0;
    ships_storm_tick(&s, &env);
    EXPECT(ES.detour_calls == 1, "avoidance ran");
    EXPECT(ES.last_safe_wp == 3,
           "wp0-wp2 are all within 36 units (wp2 is 20 away), wp3 is the "
           "first safe one; got %u", ES.last_safe_wp);
    ships_destroy(&s);
}

static void test_move_wear_and_derelict(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t v;

    ships_init(&s);
    v = mk_ship(&s, 100, 100);
    s.ships[v].owner = 1;
    ES.ai_merchants = 1 << 1;        /* owner 1 is an AI merchant */

    /* wear: only on tick&3==0 */
    EXPECT(ship_move_step(&s, &env, v, 1) == 1, "keep sailing");
    EXPECT(s.ships[v].health == 6400, "no wear off-cadence");
    EXPECT(ship_move_step(&s, &env, v, 4) == 1, "keep sailing");
    EXPECT(s.ships[v].health == 6399, "wear -1 on tick&3==0");

    /* death by wear */
    s.ships[v].health = 1;
    EXPECT(ship_move_step(&s, &env, v, 8) == 0, "health<1 -> caller wrecks");

    /* derelict AI: staggered synced op; (id ^ tick)&0x3f == 0 */
    s.ships[v].health = 100;
    s.ships[v].dest_town = 0xff;     /* invalid -> home town (7) */
    EXPECT(ship_move_step(&s, &env, v, v ^ 0x40) == 1, "derelict step");
    EXPECT(ES.op_calls == 1, "op enqueued");
    EXPECT(ES.last_op[0] == 0 && ES.last_op[1] == v && ES.last_op[2] == 7,
           "op {0, ship, home town}, got {%u,%u,%u}",
           ES.last_op[0], ES.last_op[1], ES.last_op[2]);
    EXPECT(ES.last_op[3] == 700 && ES.last_op[4] == 750,
           "op carries the approach point, got {%u,%u}",
           ES.last_op[3], ES.last_op[4]);
    /* off-cadence: no op */
    EXPECT(ship_move_step(&s, &env, v, (uint32_t)(v ^ 0x40) + 1) == 1, "step");
    EXPECT(ES.op_calls == 1, "stagger gate holds");
    ships_destroy(&s);
}

static void test_move_route(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t v;
    static int16_t pts[2][2] = { {101, 100}, {150, 150} };
    static ship_route_t route;

    ships_init(&s);
    v = mk_ship(&s, 100, 100);
    s.ships[v].owner = 0;            /* the human player */
    route.points = pts;
    route.len = 2;
    s.ships[v].route = &route;
    s.ships[v].waypoint = 0;
    s.ships[v].vx = 0x10000;         /* one cell/tick east */
    s.ships[v].load = 0;

    /* tick 1: 100 -> 101 = exact hit on wp0 -> advance + re-aim */
    EXPECT(ship_move_step(&s, &env, v, 1) == 1, "sailing");
    EXPECT(s.ships[v].waypoint == 1, "waypoint advanced");
    EXPECT((s.ships[v].x & 0xffffu) == 0x7fffu, "fraction re-centered");
    EXPECT(ES.aim_calls == 1, "velocity re-aimed");
    EXPECT(ES.last_aim_x == 150 && ES.last_aim_y == 150, "aimed at wp1");
    EXPECT(ES.last_aim_speed == 158, "aim got the current speed, %u",
           ES.last_aim_speed);
    EXPECT(s.ships[v].anim_rate == (158u << 6) / 0x73 + 4,
           "anim rate derived, got %u", s.ships[v].anim_rate);
    EXPECT(s.ships[v].dirty & SHIP_DIRTY_MOVED, "cell-change dirty");

    /* teleport onto wp1 and arrive at a town */
    set_pos(&s.ships[v], 149, 150);
    s.ships[v].vx = 0x10000;
    s.ships[v].vy = 0;
    ES.pos_to_town_ret = 3;
    EXPECT(ship_move_step(&s, &env, v, 2) == 0, "arrival returns 0");
    EXPECT(s.ships[v].town == 3, "docked town recorded");
    EXPECT(ship_ix(&s.ships[v]) == 300 && ship_iy(&s.ships[v]) == 350,
           "snapped to the approach point, got %d/%d",
           ship_ix(&s.ships[v]), ship_iy(&s.ships[v]));
    EXPECT(s.ships[v].vx == 0 && s.ships[v].anim_rate == 0, "stopped");

    ships_destroy(&s);
}

static void test_move_open_sea_arrival(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t v;
    static int16_t pts[1][2] = { {101, 100} };
    static ship_route_t route;

    ships_init(&s);
    v = mk_ship(&s, 100, 100);
    s.ships[v].owner = 2;            /* human merchant (not AI) */
    route.points = pts;
    route.len = 1;
    s.ships[v].route = &route;
    s.ships[v].route_needs_free = 0;
    s.ships[v].waypoint = 0;
    s.ships[v].vx = 0x10000;
    ES.pos_to_town_ret = -1;         /* not a town */

    EXPECT(ship_move_step(&s, &env, v, 1) == 1, "open-sea endpoint sails on");
    EXPECT(s.ships[v].route == NULL, "route dropped");
    EXPECT(ES.event_calls == 1 && ES.last_event_code == 8,
           "human owner notified with event 8");
    EXPECT(ES.last_event_merchant == 2, "event addressed to the owner");
    ships_destroy(&s);
}

/* ── cargo & load (the trade-Operation prerequisite) ── */

static void test_cargo_load(void)
{
    ships_t s;
    uint16_t v;
    int free_hold;

    ships_init(&s);
    v = ships_alloc(&s, 0);
    s.ships[v].type = 0;                  /* base crew 10 */
    s.ships[v].capacity = 10000;

    /* (1) empty ship: full free hold, no load/penalty */
    free_hold = ship_reweigh(&s, v);
    EXPECT(free_hold == 10000, "empty: free hold = capacity, got %d", free_hold);
    EXPECT(s.ships[v].load == 0, "empty: load 0, got %u", s.ships[v].load);
    EXPECT(s.ships[v].hold_penalty == 0, "empty: no penalty");

    /* (2) cargo: load = Σ wares, cargo_value = Σ ftol(ware*avg_price).
     * grain(0) is a load-good (unit 2000); beer(3) a barrel-good (unit 200). */
    s.ships[v].wares[0] = 4000; s.ships[v].avg_price[0] = 0.5f;   /* -> 2000 */
    s.ships[v].wares[3] = 600;  s.ships[v].avg_price[3] = 0.25f;  /* -> 150  */
    free_hold = ship_reweigh(&s, v);
    EXPECT(s.ships[v].load == 4600, "cargo load 4600, got %u", s.ships[v].load);
    EXPECT(s.ships[v].cargo_value == 2150,
           "cargo value 2000+150, got %d", s.ships[v].cargo_value);
    EXPECT(free_hold == 10000 - 4600, "free hold 5400, got %d", free_hold);

    /* (3) reweigh rounds each ware DOWN to its unit */
    s.ships[v].wares[0] = 4500;           /* load-good -> 4000 */
    s.ships[v].wares[3] = 650;            /* barrel-good -> 600 */
    (void)ship_reweigh(&s, v);
    EXPECT(s.ships[v].wares[0] == 4000 && s.ships[v].wares[3] == 600,
           "wares rounded to unit, got %d/%d",
           s.ships[v].wares[0], s.ships[v].wares[3]);

    /* (4) over-crew penalty: 400 per body above base crew (10) */
    ships_destroy(&s);
    ships_init(&s);
    v = ships_alloc(&s, 0);
    s.ships[v].type = 0; s.ships[v].capacity = 10000; s.ships[v].crew = 15;
    free_hold = ship_reweigh(&s, v);
    EXPECT(s.ships[v].hold_penalty == 2000, "overcrew penalty (15-10)*400");
    EXPECT(free_hold == 8000, "overcrew free hold 8000, got %d", free_hold);

    /* (5) fittings: weight into penalty, crew into crew_need; slot>=6 empty */
    ships_destroy(&s);
    ships_init(&s);
    v = ships_alloc(&s, 0);
    s.ships[v].type = 0; s.ships[v].capacity = 10000;
    s.ships[v].equipment[0] = 2;          /* weight 2000, crew 22 */
    s.ships[v].equipment[1] = 0;          /* weight 1000, crew 9  */
    s.ships[v].equipment[2] = 6;          /* empty: skipped */
    free_hold = ship_reweigh(&s, v);
    EXPECT(s.ships[v].hold_penalty == 3000, "fitting weight 2000+1000");
    EXPECT(s.ships[v].crew_need == 31, "fitting crew 22+9, got %d",
           s.ships[v].crew_need);
    EXPECT(free_hold == 7000, "fitting free hold 7000, got %d", free_hold);

    /* (6) pax add 2000 load each */
    ships_destroy(&s);
    ships_init(&s);
    v = ships_alloc(&s, 0);
    s.ships[v].type = 0; s.ships[v].capacity = 10000; s.ships[v].pax = 3;
    free_hold = ship_reweigh(&s, v);
    EXPECT(s.ships[v].load == 6000, "pax load 3*2000, got %u", s.ships[v].load);
    EXPECT(free_hold == 4000, "pax free hold 4000, got %d", free_hold);

    /* (7) stored load rounds UP to 200; the free-hold return uses the
     * un-rounded body count (supply slot 20 has unit 10). */
    ships_destroy(&s);
    ships_init(&s);
    v = ships_alloc(&s, 0);
    s.ships[v].type = 0; s.ships[v].capacity = 10000;
    s.ships[v].wares[20] = 35;             /* supply, unit 10 -> 30 */
    free_hold = ship_reweigh(&s, v);
    EXPECT(s.ships[v].load == 200, "load rounded up to 200, got %u",
           s.ships[v].load);
    EXPECT(free_hold == 10000 - 30, "free hold uses un-rounded 30, got %d",
           free_hold);

    /* (8) add_cargo to an empty slot: rounds, sets avg = cost/amount */
    ships_destroy(&s);
    ships_init(&s);
    v = ships_alloc(&s, 0);
    ship_add_cargo(&s, v, 3, 600, 300);    /* beer barrel-good */
    EXPECT(s.ships[v].wares[3] == 600, "add_cargo stored 600, got %d",
           s.ships[v].wares[3]);
    EXPECT(f_near(s.ships[v].avg_price[3], 0.5f), "avg price 300/600=0.5, got %f",
           s.ships[v].avg_price[3]);
    EXPECT(s.ships[v].dirty & 4, "add_cargo marks dirty(4)");

    /* (9) running weighted average across two buys */
    ship_add_cargo(&s, v, 3, 200, 200);    /* +200 @ cost 200 -> 800 total */
    EXPECT(s.ships[v].wares[3] == 800, "add_cargo total 800, got %d",
           s.ships[v].wares[3]);
    EXPECT(f_near(s.ships[v].avg_price[3], 0.625f),
           "avg (200 + 0.5*600)/800 = 0.625, got %f", s.ships[v].avg_price[3]);

    /* (10) amount<=0 is a no-op */
    ship_add_cargo(&s, v, 3, 0, 0);
    ship_add_cargo(&s, v, 3, -5, 100);
    EXPECT(s.ships[v].wares[3] == 800, "add_cargo(<=0) no-op");

    /* (11) mark_dirty propagates to the convoy's flags32 */
    s.convoys = (convoy_t *)calloc(1, sizeof(convoy_t));
    s.convoys_size = 1;
    s.ships[v].convoy = 0;
    ship_mark_dirty(&s, v, 0x20);
    EXPECT(s.ships[v].dirty & 0x20, "mark_dirty set the ship word");
    EXPECT(s.convoys[0].flags32 & 0x20, "mark_dirty propagated to the convoy");
    ships_destroy(&s);
}

/* FUN_005180c0 — ship_stow_cargo, the SIBLING of ship_add_cargo: a per-UNIT
 * price (not a total cost), the running average over the UN-rounded total
 * computed BEFORE the hold is re-rounded, and an explicit empty-hold branch. */
static void test_cargo_stow(void)
{
    ships_t s;
    uint16_t v;

    ships_init(&s);
    v = ships_alloc(&s, 0);

    /* (1) empty slot: takes the per-unit price outright, rounds the hold */
    ship_stow_cargo(&s, v, 3, 600, 0.5f);   /* beer barrel-good, unit 200 */
    EXPECT(s.ships[v].wares[3] == 600, "stow stored 600, got %d", s.ships[v].wares[3]);
    EXPECT(f_near(s.ships[v].avg_price[3], 0.5f), "empty stow avg = price 0.5, got %f",
           s.ships[v].avg_price[3]);
    EXPECT(s.ships[v].dirty & 4, "stow marks dirty(4)");

    /* (2) running weighted average with a per-UNIT price:
     * (200*1.0 + 600*0.5)/800 = 0.625 */
    ship_stow_cargo(&s, v, 3, 200, 1.0f);
    EXPECT(s.ships[v].wares[3] == 800, "stow total 800, got %d", s.ships[v].wares[3]);
    EXPECT(f_near(s.ships[v].avg_price[3], 0.625f),
           "running avg (200 + 0.5*600)/800 = 0.625, got %f", s.ships[v].avg_price[3]);

    /* (3) the UN-rounded denominator: a non-unit-aligned amount divides by the
     * pre-round total (1000+50=1050), then floors the hold to 1000 — a rounded
     * denominator (1000) would give a different average. */
    ships_destroy(&s);
    ships_init(&s);
    v = ships_alloc(&s, 0);
    s.ships[v].wares[3]     = 1000;          /* 5 barrels already aboard */
    s.ships[v].avg_price[3] = 1.0f;
    ship_stow_cargo(&s, v, 3, 50, 3.0f);     /* +50 units (a quarter barrel) @ 3.0 */
    EXPECT(s.ships[v].wares[3] == 1000, "hold floored to whole barrels (1000), got %d",
           s.ships[v].wares[3]);
    EXPECT(f_near(s.ships[v].avg_price[3], (50.0f * 3.0f + 1000.0f) / 1050.0f),
           "avg uses the un-rounded 1050 denominator, got %f", s.ships[v].avg_price[3]);

    /* (4) amount <= 0 is a no-op */
    ship_stow_cargo(&s, v, 3, 0, 9.0f);
    ship_stow_cargo(&s, v, 3, -5, 9.0f);
    EXPECT(s.ships[v].wares[3] == 1000, "stow(<=0) no-op");
    ships_destroy(&s);
}

/* ── convoys (the at-sea step's composable primitives) ── */

/* allocate a convoy array of `n` and thread `members[cnt]` through
 * ship->next as convoy 0's member list, with `leader` as its leader. */
static void mk_convoy(ships_t *s, int n, const uint16_t *members, int cnt,
                      uint16_t leader)
{
    int i;
    s->convoys = (convoy_t *)calloc(n, sizeof(convoy_t));
    s->convoys_size = (uint16_t)n;
    s->convoys[0].members = cnt ? members[0] : SHIPS_NONE;
    s->convoys[0].leader = leader;
    s->convoys[0].exp_dest0_x = 0xffff;    /* retail ctor default: no expedition destination */
    for (i = 0; i < cnt; i++) {
        s->ships[members[i]].convoy = 0;
        s->ships[members[i]].next =
            (i + 1 < cnt) ? members[i + 1] : SHIPS_NONE;
    }
}

static void test_ship_is_ready(void)
{
    ships_t s;
    uint16_t v;
    ships_init(&s);
    s.side_count = 4;
    v = mk_ship(&s, 0, 0);
    /* the fit baseline: 20 crew, half+ health, crew_need>=67, has a side
     * record, not on autoroute, no convoy */
    s.ships[v].crew = 20;
    s.ships[v].convoy = SHIPS_NONE;
    s.ships[v].health = 6400; s.ships[v].max_health = 6400;
    s.ships[v].crew_need = 100;
    s.ships[v].side_record = 0;
    s.ships[v].autoroute = 0;
    EXPECT(ship_is_ready(&s, v) == 1, "baseline ship is ready");

    s.ships[v].crew = 19;
    EXPECT(ship_is_ready(&s, v) == 0, "crew<20 unfit");
    s.ships[v].crew = 20;

    /* not in a convoy + under half health -> unfit; a valid convoy rescues it */
    s.ships[v].health = 3199;          /* max/2 = 3200 */
    EXPECT(ship_is_ready(&s, v) == 0, "loner under half health unfit");
    s.ships[v].convoy = 0;             /* now "in a convoy" (0 < convoys_size?) */
    s.convoys_size = 1;                /* make convoy id 0 valid */
    EXPECT(ship_is_ready(&s, v) == 1, "in-convoy ship ignores the health gate");
    s.convoys_size = 0;
    s.ships[v].convoy = SHIPS_NONE;
    s.ships[v].health = 6400;

    s.ships[v].crew_need = 66;
    EXPECT(ship_is_ready(&s, v) == 0, "crew_need<67 unfit");
    s.ships[v].crew_need = 67;
    EXPECT(ship_is_ready(&s, v) == 1, "crew_need==67 fit");

    s.ships[v].side_record = 4;        /* >= side_count */
    EXPECT(ship_is_ready(&s, v) == 0, "no side-record unfit");
    s.ships[v].side_record = 3;

    s.ships[v].autoroute = 1;
    EXPECT(ship_is_ready(&s, v) == 0, "autoroute unfit");
    s.ships[v].autoroute = 0;
    EXPECT(ship_is_ready(&s, v) == 1, "back to fit");
    ships_destroy(&s);
}

static void test_convoy_resync(void)
{
    ships_t s;
    uint16_t a, b, c, mem[3];
    ships_init(&s);

    /* a = leader, b same owner, c different owner */
    a = mk_ship(&s, 0, 0);
    b = mk_ship(&s, 0, 0);
    c = mk_ship(&s, 0, 0);
    s.ships[a].type = 1; s.ships[a].owner = 5; s.ships[a].status = SHIP_ST_DOCK;
    s.ships[a].town = 9; s.ships[a].prev_town = 8; s.ships[a].dest_town = 7;
    s.ships[a].counter = 0x20; s.ships[a].capacity = 1000;
    s.ships[a].max_health = 6400; s.ships[a].health = 6400;
    s.ships[b].type = 2; s.ships[b].owner = 5; s.ships[b].town = 4;
    s.ships[b].counter = 0x10; s.ships[b].capacity = 2000;
    s.ships[b].max_health = 6400; s.ships[b].health = 6400;
    s.ships[c].type = 0; s.ships[c].owner = 6; s.ships[c].capacity = 4000;
    s.ships[c].max_health = 6400; s.ships[c].health = 6400;

    mem[0] = a; mem[1] = b; mem[2] = c;
    mk_convoy(&s, 1, mem, 3, a);
    s.convoys[0].flags = 0x2;           /* all-same-owner bit set going in */

    convoy_resync(&s, 0);

    EXPECT(s.convoys[0].type_mask == (1 | 2 | 0), "type mask OR = 3, got %u",
           s.convoys[0].type_mask);
    /* min speed: type1(693)->173, type2(520)->130, type0(635)->158; min 130 */
    EXPECT(s.convoys[0].speed == 130, "min member speed 130, got %u",
           s.convoys[0].speed);
    EXPECT(s.convoys[0].status == SHIP_ST_DOCK, "adopted leader status 3");
    EXPECT(s.convoys[0].town == 9 && s.convoys[0].prev_town == 8 &&
           s.convoys[0].dest_town == 7, "adopted leader towns");
    EXPECT(s.convoys[0].owner == 5, "adopted leader owner");
    EXPECT(s.convoys[0].counter == 0x20, "counter from leader (status!=1)");
    /* capacity: same-owner a+b = 3000; c (owner 6) excluded + clears bit1 */
    EXPECT(s.convoys[0].capacity == 3000, "same-owner capacity 3000, got %u",
           s.convoys[0].capacity);
    EXPECT((s.convoys[0].flags & 0x2) == 0, "mixed owner cleared all-same bit1");
    /* propagation: b/c adopt status 3, town 9, counter 0x20 */
    EXPECT(s.ships[b].status == SHIP_ST_DOCK && s.ships[c].status == SHIP_ST_DOCK,
           "members adopted convoy status");
    EXPECT(s.ships[b].town == 9 && (s.ships[b].dirty & SHIP_DIRTY_TOWN),
           "member town synced + dirtied, got town=%u", s.ships[b].town);
    EXPECT(s.ships[c].counter == 0x20 && s.ships[b].counter == 0x20,
           "members counter synced");
    ships_destroy(&s);
}

static void test_convoy_resync_dissolve(void)
{
    ships_t s;
    uint16_t a, mem[1];
    ships_init(&s);
    a = mk_ship(&s, 0, 0);
    s.ships[a].status = 7;              /* case 7: dissolve */
    s.ships[a].max_health = 6400; s.ships[a].health = 6400; s.ships[a].capacity = 100;
    mem[0] = a;
    mk_convoy(&s, 1, mem, 1, a);
    convoy_resync(&s, 0);
    EXPECT(s.convoys[0].status == 0, "status-7 leader -> convoy status 0");
    EXPECT(s.convoys[0].leader == SHIPS_NONE, "status-7 leader dropped");
    /* found==0: no capacity summed (propagation skipped) */
    EXPECT(s.convoys[0].capacity == 0, "dissolve skips member propagation");

    /* a status-0x10 leader forces both to sailing (0xf) */
    s.ships[a].status = 0x10;
    s.convoys[0].leader = a;
    convoy_resync(&s, 0);
    EXPECT(s.convoys[0].status == SHIP_ST_SAILING, "0x10 -> convoy 0xf");
    EXPECT(s.ships[a].status == SHIP_ST_SAILING, "0x10 -> leader forced 0xf");
    EXPECT(s.ships[a].dirty & SHIP_DIRTY_STATUS, "0x10 dirtied status");
    ships_destroy(&s);
}

static void test_convoy_set_anim(void)
{
    ships_t s;
    uint16_t a, b, mem[2];
    ships_init(&s);
    a = mk_ship(&s, 0, 0);
    b = mk_ship(&s, 0, 0);
    mem[0] = a; mem[1] = b;
    mk_convoy(&s, 1, mem, 2, a);
    convoy_set_anim(&s, 0, 1234, 56, 7);
    EXPECT(s.ships[a].anim_rate == 56 && s.ships[b].anim_rate == 56,
           "anim_rate set on all members");
    EXPECT(s.ships[a].eta_tick == 1234 && s.ships[b].eta_tick == 1234,
           "eta set on all members");
    EXPECT(s.ships[a].anim_kind == 7 && s.ships[b].anim_kind == 7,
           "anim_kind propagated");
    ships_destroy(&s);
}

static void test_convoy_wreck_to_sea(void)
{
    ships_t s;
    uint16_t anchor, w, chain[4];
    int n;
    ships_init(&s);

    anchor = mk_ship(&s, 500, 0);
    s.sea_head = anchor;
    s.ships[anchor].order_prev = SHIPS_NONE;
    s.ships[anchor].order_next = SHIPS_NONE;
    s.ships[anchor].next = SHIPS_NONE;

    w = mk_ship(&s, 100, 0);
    s.ships[w].wares[0] = 4000;         /* a load-good -> load 4000 */
    s.ships[w].capacity = 10000;

    convoy_wreck_to_sea(&s, w);

    EXPECT(s.sea_head == w && s.ships[w].next == anchor,
           "wreck pushed onto the sea list head");
    EXPECT(s.ships[w].town == 0xff, "wreck town cleared");
    EXPECT(s.ships[w].load == 4000, "wreck reweighed (load %u)", s.ships[w].load);
    n = order_chain(&s, anchor, chain, 4);
    EXPECT(n == 2 && chain[0] == w && chain[1] == anchor,
           "wreck (x=100) sorted left of the anchor (x=500) in the order list");
    ships_destroy(&s);
}

static void test_convoy_dock_prep(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, c, mem[3];
    ships_init(&s);
    /* owners must be < merchant_count (4); a >=mc owner skips dock-prep whole */
    a = mk_ship(&s, 0, 0); s.ships[a].owner = 1;   /* leader */
    b = mk_ship(&s, 0, 0); s.ships[b].owner = 2;   /* distinct owner */
    c = mk_ship(&s, 0, 0); s.ships[c].owner = 1;   /* == leader: skipped */
    mem[0] = a; mem[1] = b; mem[2] = c;
    mk_convoy(&s, 1, mem, 3, a);

    /* gate closed: flags low-3 != 1 */
    s.convoys[0].flags = 0x2;
    convoy_dock_prep(&s, &env, 0, a);
    EXPECT(ES.touch_count == 0, "flags&7!=1: dock-prep is a no-op");

    /* a leader whose owner is a fleet slot (>= merchant_count) skips it all */
    s.convoys[0].flags = 0x1;
    s.ships[a].owner = 9;
    convoy_dock_prep(&s, &env, 0, a);
    EXPECT(ES.touch_count == 0, "fleet-owned leader: dock-prep is a no-op");
    s.ships[a].owner = 1;

    /* gate open: touch leader owner (1) + each distinct member owner (2) */
    convoy_dock_prep(&s, &env, 0, a);
    EXPECT(ES.touch_count == 2, "touched leader + one distinct owner, got %d",
           ES.touch_count);
    EXPECT(ES.touched[0] == 1 && ES.touched[1] == 2,
           "touched owners {1,2}, got {%u,%u}", ES.touched[0], ES.touched[1]);
    ships_destroy(&s);
}

/* ── leader handover (FUN_005017f0) ── */

static void test_reelect_keep(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, mem[2];
    ships_init(&s); s.side_count = 4;
    a = mk_ship(&s, 0, 0); b = mk_ship(&s, 0, 0);
    s.ships[a].owner = 1; s.ships[a].health = 100; s.ships[a].crew = 20;
    s.ships[b].owner = 1;
    mem[0] = a; mem[1] = b;
    mk_convoy(&s, 1, mem, 2, a);
    s.convoys[0].owner = 1;
    EXPECT(convoy_reelect_leader(&s, &env, 0) == 1, "alive+crewed leader kept");
    EXPECT(s.convoys[0].leader == a, "leader unchanged");
    ships_destroy(&s);
}

static void test_reelect_merchant(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, mem[2];

    /* PASS 1: dead in-port leader; a READY same-owner member inherits + the
     * route handover releases the candidate's own route first */
    ships_init(&s); s.side_count = 4;
    a = mk_ship(&s, 0, 0); b = mk_ship(&s, 0, 0);
    s.ships[a].owner = 1; s.ships[a].health = 0; s.ships[a].status = 0;
    s.ships[a].trade_route = 7; s.ships[a].side_record = SHIPS_NONE;
    s.ships[b].owner = 1; s.ships[b].health = 6400; s.ships[b].max_health = 6400;
    s.ships[b].crew = 20; s.ships[b].crew_need = 100; s.ships[b].side_record = 0;
    s.ships[b].autoroute = 0; s.ships[b].trade_route = 3;
    mem[0] = a; mem[1] = b; mk_convoy(&s, 1, mem, 2, a); s.convoys[0].owner = 1;
    EXPECT(convoy_reelect_leader(&s, &env, 0) == 1, "PASS1 ready member leads");
    EXPECT(s.convoys[0].leader == b, "new leader is the ready member");
    EXPECT(ES.route_release_calls == 1 && ES.last_route_released == 3,
           "candidate's own route released first");
    EXPECT(s.ships[b].trade_route == 7 && s.ships[a].trade_route == SHIPS_NONE,
           "old leader's route slot handed over");
    ships_destroy(&s);

    /* PASS 2: no ready member, a same-owner member with a side-record; regroup */
    ships_init(&s); s.side_count = 4;
    a = mk_ship(&s, 0, 0); b = mk_ship(&s, 0, 0);
    s.ships[a].owner = 1; s.ships[a].health = 0; s.ships[a].status = 0;
    s.ships[a].side_record = SHIPS_NONE;
    s.ships[b].owner = 1; s.ships[b].health = 6400; s.ships[b].max_health = 6400;
    s.ships[b].crew = 20; s.ships[b].crew_need = 100; s.ships[b].side_record = 0;
    s.ships[b].autoroute = 1;             /* NOT ready */
    mem[0] = a; mem[1] = b; mk_convoy(&s, 1, mem, 2, a); s.convoys[0].owner = 1;
    EXPECT(convoy_reelect_leader(&s, &env, 0) == 1, "PASS2 side-record leads");
    EXPECT(s.convoys[0].leader == b, "new leader is the side-record member");
    EXPECT(s.convoys[0].flags & 0x10, "regroup flag requested");
    ships_destroy(&s);

    /* none: no same-owner member -> adopt the first member + its owner */
    ships_init(&s); s.side_count = 4;
    a = mk_ship(&s, 0, 0); b = mk_ship(&s, 0, 0);
    s.ships[a].owner = 2; s.ships[a].health = 0; s.ships[a].status = 0;
    s.ships[b].owner = 2;
    mem[0] = a; mem[1] = b; mk_convoy(&s, 1, mem, 2, a);
    s.convoys[0].owner = 1;               /* no member owned by 1 */
    EXPECT(convoy_reelect_leader(&s, &env, 0) == 0, "none -> returns 0");
    EXPECT(s.convoys[0].leader == a && s.convoys[0].owner == 2,
           "adopted the first member + its owner");
    EXPECT(s.convoys[0].flags32 & 0x400, "wrapped flag32 set");
    ships_destroy(&s);
}

static void test_reelect_fleet(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, mem[2];

    /* PASS A: first healthy member with a side-record leads, regroup cleared */
    ships_init(&s); s.side_count = 4;
    a = mk_ship(&s, 0, 0); b = mk_ship(&s, 0, 0);
    s.ships[a].owner = 9; s.ships[a].health = 0;      /* dead: skipped */
    s.ships[b].owner = 9; s.ships[b].health = 100; s.ships[b].side_record = 0;
    mem[0] = a; mem[1] = b; mk_convoy(&s, 1, mem, 2, a);
    s.convoys[0].owner = 9; s.convoys[0].flags = 0x10;
    EXPECT(convoy_reelect_leader(&s, &env, 0) == 1, "fleet PASS A");
    EXPECT(s.convoys[0].leader == b, "healthy+side-record member leads");
    EXPECT((s.convoys[0].flags & 0x10) == 0, "regroup cleared");
    ships_destroy(&s);

    /* PASS B: first healthy member without a side-record -> alloc one */
    ships_init(&s); s.side_count = 4;
    a = mk_ship(&s, 0, 0);
    s.ships[a].owner = 9; s.ships[a].health = 100;
    s.ships[a].side_record = SHIPS_NONE;
    mem[0] = a; mk_convoy(&s, 1, mem, 1, a); s.convoys[0].owner = 9;
    ES.side_alloc_ret = 2;
    EXPECT(convoy_reelect_leader(&s, &env, 0) == 1, "fleet PASS B");
    EXPECT(s.convoys[0].leader == a, "healthy member leads");
    EXPECT(ES.side_alloc_calls == 1 && s.ships[a].side_record == 2,
           "allocated a side-record for it");
    ships_destroy(&s);

    /* fail: all members dead -> leader advanced past the end, return 0 */
    ships_init(&s); s.side_count = 4;
    a = mk_ship(&s, 0, 0);
    s.ships[a].owner = 9; s.ships[a].health = 0;
    mem[0] = a; mk_convoy(&s, 1, mem, 1, a); s.convoys[0].owner = 9;
    EXPECT(convoy_reelect_leader(&s, &env, 0) == 0, "fleet all-dead -> 0");
    EXPECT(s.convoys[0].leader >= s.ships_size, "leader advanced past the end");
    ships_destroy(&s);
}

static void test_reelect_order(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t anchor, a, b, mem[2], chain[4];
    int n;
    ships_init(&s); s.side_count = 4;

    anchor = mk_ship(&s, 50, 0); s.sea_head = anchor;
    s.ships[anchor].order_prev = SHIPS_NONE;
    s.ships[anchor].order_next = SHIPS_NONE;
    a = mk_ship(&s, 100, 0); b = mk_ship(&s, 200, 0);
    ships_order_splice(&s, a, anchor);    /* A joins the order list (has a neighbor) */
    s.ships[a].owner = 1; s.ships[a].health = 0; s.ships[a].status = SHIP_ST_SAILING;
    s.ships[a].side_record = SHIPS_NONE; s.ships[a].trade_route = SHIPS_NONE;
    s.ships[b].owner = 1; s.ships[b].health = 6400; s.ships[b].max_health = 6400;
    s.ships[b].crew = 20; s.ships[b].crew_need = 100; s.ships[b].side_record = 0;
    s.ships[b].trade_route = SHIPS_NONE;
    mem[0] = a; mem[1] = b; mk_convoy(&s, 1, mem, 2, a); s.convoys[0].owner = 1;

    EXPECT(convoy_reelect_leader(&s, &env, 0) == 1, "at-sea re-elect");
    EXPECT(s.convoys[0].leader == b, "B leads");
    EXPECT(s.ships[a].order_prev == SHIPS_NONE &&
           s.ships[a].order_next == SHIPS_NONE, "dead leader A order-unlinked");
    n = order_chain(&s, anchor, chain, 4);
    EXPECT(n == 2 && chain[0] == anchor && chain[1] == b,
           "B re-spliced into the order list, got n=%d", n);
    ships_destroy(&s);
}

/* ── the convoy at-sea step (FUN_00502110) ── */

static void test_convoy_move_basic(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, mem[2];
    static int16_t pts[2][2] = { {200, 100}, {300, 100} };
    static ship_route_t route = { pts, 2 };
    ships_init(&s);
    a = mk_ship(&s, 100, 100); b = mk_ship(&s, 100, 100);
    s.ships[a].owner = 1; s.ships[a].route = &route; s.ships[a].vx = 0x10000;
    s.ships[b].owner = 1;
    mem[0] = a; mem[1] = b; mk_convoy(&s, 1, mem, 2, a);
    s.convoys[0].owner = 1; s.convoys[0].status = SHIP_ST_SAILING;

    EXPECT(convoy_move_step(&s, &env, 0, 5, 0) == 1, "still sailing");
    EXPECT(ship_ix(&s.ships[a]) == 101, "leader moved east, got %d",
           ship_ix(&s.ships[a]));
    EXPECT(ship_ix(&s.ships[b]) == 101 && ship_iy(&s.ships[b]) == 100,
           "member snapped to the leader's new position");
    EXPECT((s.ships[a].dirty & SHIP_DIRTY_MOVED) &&
           (s.ships[b].dirty & SHIP_DIRTY_MOVED), "MOVED dirty propagated");
    ships_destroy(&s);
}

static void test_convoy_move_wear(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t human, ai, mem[2];
    static int16_t pts[1][2] = { {999, 999} };  /* never reached */
    static ship_route_t route = { pts, 1 };
    ships_init(&s);
    human = mk_ship(&s, 100, 100); ai = mk_ship(&s, 100, 100);
    s.ships[human].owner = 1; s.ships[human].route = &route;
    s.ships[ai].owner = 2;
    ES.ai_merchants = 1 << 2;              /* owner 2 is AI */
    mem[0] = human; mem[1] = ai; mk_convoy(&s, 1, mem, 2, human);
    s.convoys[0].owner = 1; s.convoys[0].status = SHIP_ST_SAILING;

    /* tick 4: wear_phase 0 (human -1); phase7f 4 not an AI phase (AI +0) */
    convoy_move_step(&s, &env, 0, 4, 0);
    EXPECT(s.ships[human].health == 6399, "human -1 on tick&3==0, got %d",
           s.ships[human].health);
    EXPECT(s.ships[ai].health == 6400, "AI no wear off-phase, got %d",
           s.ships[ai].health);

    /* tick 0x28: wear_phase 0 (human -1) AND an AI wear phase (AI -1) */
    s.ships[human].health = 6400; s.ships[ai].health = 6400;
    convoy_move_step(&s, &env, 0, 0x28, 0);
    EXPECT(s.ships[human].health == 6399, "human -1 (0x28 & 3 == 0)");
    EXPECT(s.ships[ai].health == 6399, "AI -1 on phase 0x28, got %d",
           s.ships[ai].health);
    ships_destroy(&s);
}

static void test_convoy_move_cull(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t leader, dying, mem[2];
    static int16_t pts[1][2] = { {999, 999} };
    static ship_route_t route = { pts, 1 };
    ships_init(&s);
    leader = mk_ship(&s, 100, 100); dying = mk_ship(&s, 100, 100);
    s.ships[leader].owner = 1; s.ships[leader].route = &route;
    s.ships[dying].owner = 1; s.ships[dying].health = 1;  /* dies from wear */
    mem[0] = leader; mem[1] = dying; mk_convoy(&s, 1, mem, 2, leader);
    s.convoys[0].owner = 1; s.convoys[0].status = SHIP_ST_SAILING;

    convoy_move_step(&s, &env, 0, 4, 0);   /* wear_phase 0 -> dying hits 0 */
    EXPECT(s.ships[dying].health == 0, "culled member health floored to 0");
    EXPECT(s.ships[dying].convoy == SHIPS_NONE, "culled member left the convoy");
    EXPECT(s.ships[dying].status == SHIP_ST_SAILING, "culled member -> 0xf");
    EXPECT(s.ships[dying].dirty & 0x160, "culled member wreck-dirty 0x160");
    EXPECT(s.sea_head == dying, "culled member pushed onto the sea list");
    EXPECT(ES.detach_calls == 1 && ES.last_detach_ship == dying &&
           ES.last_detach_cid == 0, "member_view_detach for the culled member");
    EXPECT(s.convoys[0].members == leader, "member list now just the leader");
    ships_destroy(&s);
}

static void test_convoy_move_waypoint(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, mem[1];
    static int16_t pts[2][2] = { {101, 100}, {200, 100} };
    static ship_route_t route = { pts, 2 };
    ships_init(&s);
    a = mk_ship(&s, 100, 100);            /* type 0 -> speed 158 */
    s.ships[a].owner = 1; s.ships[a].route = &route; s.ships[a].vx = 0x10000;
    mem[0] = a; mk_convoy(&s, 1, mem, 1, a);
    s.convoys[0].owner = 1; s.convoys[0].status = SHIP_ST_SAILING;

    EXPECT(convoy_move_step(&s, &env, 0, 5, 0) == 1, "sailing after advance");
    EXPECT(s.ships[a].waypoint == 1, "waypoint advanced to 1");
    EXPECT((s.ships[a].x & 0xffffu) == 0x7fffu, "fraction re-centered");
    EXPECT(s.ships[a].vx == 0, "velocity zeroed (nav_aim seam re-aims it)");
    /* convoy_resync recomputes convoy.speed = min member speed = 158 */
    EXPECT(ES.aim_calls == 1 && ES.last_aim_x == 200 && ES.last_aim_y == 100,
           "nav_aim at wp1");
    EXPECT(ES.last_aim_speed == 158, "aimed at the resync'd convoy speed, got %u",
           ES.last_aim_speed);
    EXPECT(s.ships[a].anim_rate == (158u * 0x40) / 0x73 + 4,
           "member anim rate set, got %u", s.ships[a].anim_rate);
    ships_destroy(&s);
}

static void test_convoy_move_dock(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, mem[2];
    static int16_t pts[1][2] = { {101, 100} };
    static ship_route_t route = { pts, 1 };
    ships_init(&s);
    a = mk_ship(&s, 100, 100); b = mk_ship(&s, 100, 100);
    s.ships[a].owner = 1; s.ships[a].route = &route; s.ships[a].vx = 0x10000;
    s.ships[b].owner = 1;
    mem[0] = a; mem[1] = b; mk_convoy(&s, 1, mem, 2, a);
    s.convoys[0].owner = 1; s.convoys[0].status = SHIP_ST_SAILING;
    s.convoys[0].flags = 1;                /* dock_prep gate (flags&7==1) */
    ES.pos_to_town_ret = 5;                /* arrives at town 5 */
    ES.town_flag_val = 0;                  /* open port */

    EXPECT(convoy_move_step(&s, &env, 0, 5, 0) == 0, "dock returns 0");
    EXPECT(s.convoys[0].status == SHIP_ST_DOCK, "convoy status 3");
    EXPECT(s.convoys[0].town == 5 && s.convoys[0].dest_town == 5,
           "convoy town/dest = 5");
    EXPECT(s.ships[a].status == SHIP_ST_DOCK && s.ships[b].status == SHIP_ST_DOCK,
           "members status 3");
    EXPECT(s.ships[b].town == 5 && s.ships[b].dest_town == 5, "member town/dest = 5");
    EXPECT(s.convoys[0].flags32 & 8, "flags32 |= 8");
    EXPECT(ES.touch_count == 1, "dock_prep touched the (sole) owner, got %d",
           ES.touch_count);
    ships_destroy(&s);
}

/* the 0x400 "docking-restricted" flag: a non-autoroute convoy may still dock
 * unless the leader is on autotrade (flags136 bit0) — the exact middle term
 * that reads the LEADER's owner/flags, not the convoy's. */
static void test_convoy_move_dock_restricted(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, mem[1];
    static int16_t pts[1][2] = { {101, 100} };
    static ship_route_t route = { pts, 1 };

    /* 0x400 set + autotrade leader -> blocked (falls to the blockade branch) */
    ships_init(&s);
    a = mk_ship(&s, 100, 100);
    s.ships[a].owner = 1; s.ships[a].route = &route; s.ships[a].vx = 0x10000;
    s.ships[a].flags136 = 1;               /* autotrade */
    mem[0] = a; mk_convoy(&s, 1, mem, 1, a);
    s.convoys[0].owner = 1; s.convoys[0].status = SHIP_ST_SAILING;
    s.convoys[0].flags = 2;
    ES.pos_to_town_ret = 5; ES.town_flag_val = 0x400;
    convoy_move_step(&s, &env, 0, 5, 0);
    EXPECT(s.convoys[0].status != SHIP_ST_DOCK,
           "0x400 + autotrade leader: not docked (got status %u)",
           s.convoys[0].status);
    ships_destroy(&s);

    /* 0x400 set + NON-autotrade leader -> docks anyway */
    ships_init(&s);
    a = mk_ship(&s, 100, 100);
    s.ships[a].owner = 1; s.ships[a].route = &route; s.ships[a].vx = 0x10000;
    s.ships[a].flags136 = 0;               /* not autotrade */
    mem[0] = a; mk_convoy(&s, 1, mem, 1, a);
    s.convoys[0].owner = 1; s.convoys[0].status = SHIP_ST_SAILING;
    ES.pos_to_town_ret = 5; ES.town_flag_val = 0x400;
    EXPECT(convoy_move_step(&s, &env, 0, 5, 0) == 0, "0x400 + non-autotrade -> dock");
    EXPECT(s.convoys[0].status == SHIP_ST_DOCK, "docked despite 0x400");
    ships_destroy(&s);
}

static void test_convoy_move_autoroute(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, mem[1];
    static int16_t pts[1][2] = { {101, 100} };
    static ship_route_t route = { pts, 1 };

    /* not frozen: convoy.town stays 0x00ff (members at sea) */
    ships_init(&s);
    a = mk_ship(&s, 100, 100);
    s.ships[a].owner = 1; s.ships[a].route = &route; s.ships[a].vx = 0x10000;
    s.ships[a].autoroute = 1;
    mem[0] = a; mk_convoy(&s, 1, mem, 1, a);
    s.convoys[0].owner = 1; s.convoys[0].status = SHIP_ST_SAILING;
    ES.pos_to_town_ret = 5; ES.town_flag_val = 0;
    EXPECT(convoy_move_step(&s, &env, 0, 5, 0) == 0, "autoroute arrival -> 0");
    EXPECT(s.convoys[0].status == 0x14, "convoy status 0x14 (autoroute-arrived)");
    EXPECT(s.convoys[0].town == 0x00ff, "unfrozen: convoy town stays 0xff");
    EXPECT(s.ships[a].status == 0x14 && s.ships[a].town == 0xff,
           "member status 0x14, at sea");
    ships_destroy(&s);

    /* frozen (0x200): convoy adopts the town */
    ships_init(&s);
    a = mk_ship(&s, 100, 100);
    s.ships[a].owner = 1; s.ships[a].route = &route; s.ships[a].vx = 0x10000;
    s.ships[a].autoroute = 1;
    mem[0] = a; mk_convoy(&s, 1, mem, 1, a);
    s.convoys[0].owner = 1; s.convoys[0].status = SHIP_ST_SAILING;
    ES.pos_to_town_ret = 5; ES.town_flag_val = 0x200;
    EXPECT(convoy_move_step(&s, &env, 0, 5, 0) == 0, "frozen autoroute -> 0");
    EXPECT(s.convoys[0].town == 5 && s.ships[a].town == 5,
           "frozen: convoy + member adopt the town");
    ships_destroy(&s);

    /* fully blockaded (0x4000000): notify human, result stays every32 */
    ships_init(&s);
    a = mk_ship(&s, 100, 100);
    s.ships[a].owner = 1; s.ships[a].route = &route; s.ships[a].vx = 0x10000;
    s.ships[a].autoroute = 1;
    mem[0] = a; mk_convoy(&s, 1, mem, 1, a);
    s.convoys[0].owner = 1; s.convoys[0].status = SHIP_ST_SAILING;
    ES.pos_to_town_ret = 5; ES.town_flag_val = 0x4000000;
    EXPECT(convoy_move_step(&s, &env, 0, 5, 1) == 1,
           "blockaded autoroute returns every32 (=1)");
    EXPECT(ES.event_calls == 1 && ES.last_event_code == 3,
           "human owner notified code 3");
    ships_destroy(&s);
}

static void test_convoy_move_strand(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, mem[1];

    /* no route: AI drift nudge, members stopped */
    ships_init(&s);
    a = mk_ship(&s, 100, 100);
    s.ships[a].owner = 2; ES.ai_merchants = 1 << 2;
    s.ships[a].route = NULL; s.ships[a].prev_town = 15;
    s.ships[a].vx = 0x1234; s.ships[a].anim_rate = 99;
    mem[0] = a; mk_convoy(&s, 1, mem, 1, a);
    s.convoys[0].owner = 2; s.convoys[0].status = SHIP_ST_SAILING;
    EXPECT(convoy_move_step(&s, &env, 0, 5, 0) == 1, "no-route stays at sea");
    EXPECT(ES.drift_calls == 1 && ES.last_drift_leader == a, "AI drift nudge");
    EXPECT(ES.last_drift_arg == 15, "drift arg = prev_town mod town_count = 15");
    EXPECT(s.convoys[0].flags32 & 0x80, "flags32 |= 0x80 (drifting)");
    EXPECT(s.ships[a].vx == 0 && s.ships[a].anim_rate == 0, "members stopped");
    ships_destroy(&s);

    /* the south-west exit rect + an expedition destination (exp_dest0_x<0x7fff): the expedition departs */
    ships_init(&s);
    a = mk_ship(&s, 50, 1600);            /* x<0x82, 0x578<y<0x708 */
    s.ships[a].owner = 2; ES.ai_merchants = 1 << 2;
    {
        static int16_t dpts[1][2] = { {50, 1600} };
        static ship_route_t droute = { dpts, 1 };
        s.ships[a].route = &droute;
    }
    mem[0] = a; mk_convoy(&s, 1, mem, 1, a);
    s.convoys[0].owner = 2; s.convoys[0].status = SHIP_ST_SAILING;
    s.convoys[0].exp_dest0_x = 0;              /* an expedition destination set (< 0x7fff) */
    ES.pos_to_town_ret = -1; ES.merchant_gold_val = 80000;
    EXPECT(convoy_move_step(&s, &env, 0, 5, 0) == 0, "expedition departure returns 0");
    EXPECT(ES.exp_sched_calls == 1 && ES.exp_view_calls == 1,
           "type-18 scheduler record + view event");
    EXPECT(s.convoys[0].status == 0x13, "convoy status 0x13 (on the expedition)");
    EXPECT(ship_ix(&s.ships[a]) == 30000 && ship_iy(&s.ships[a]) == 30000,
           "member parked off-map");
    EXPECT(s.ships[a].status == 0x13, "member status 0x13");
    EXPECT(s.convoys[0].payout == 20000, "salvage bounty 80000/4, got %d",
           s.convoys[0].payout);
    EXPECT(ES.set_gold_calls == 1 && ES.merchant_gold_set == 60000,
           "AI owner gold reduced by the bounty, got %d", ES.merchant_gold_set);
    ships_destroy(&s);

    /* open-sea strand outside the rect: notify a human owner (code 3) */
    ships_init(&s);
    a = mk_ship(&s, 500, 500);
    s.ships[a].owner = 1;
    {
        static int16_t opts[1][2] = { {500, 500} };
        static ship_route_t oroute = { opts, 1 };
        s.ships[a].route = &oroute;
    }
    mem[0] = a; mk_convoy(&s, 1, mem, 1, a);
    s.convoys[0].owner = 1; s.convoys[0].status = SHIP_ST_SAILING;
    ES.pos_to_town_ret = -1;
    EXPECT(convoy_move_step(&s, &env, 0, 5, 1) == 1, "open-sea strand result=1");
    EXPECT(ES.event_calls == 1 && ES.last_event_code == 3, "human notified code 3");
    EXPECT(s.ships[a].route == NULL, "route dropped");
    ships_destroy(&s);
}

static void test_convoy_move_fleet(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, mem[1];
    static int16_t pts[1][2] = { {100, 100} };
    static ship_route_t route = { pts, 1 };
    ships_init(&s);
    a = mk_ship(&s, 100, 100);
    s.ships[a].owner = 9;                  /* fleet (>= merchant_count) */
    s.ships[a].route = &route;
    mem[0] = a; mk_convoy(&s, 1, mem, 1, a);
    s.convoys[0].owner = 9; s.convoys[0].status = SHIP_ST_SAILING;
    s.convoys[0].prev_town = 3;
    ES.pos_to_town_ret = 5;                /* new town, != prev_town */
    EXPECT(convoy_move_step(&s, &env, 0, 5, 0) == 0, "fleet arrival -> 0");
    EXPECT(s.convoys[0].status == 0x12, "fleet convoy -> loner 0x12");
    EXPECT(s.convoys[0].town == 5, "fleet convoy adopts the town");
    EXPECT(s.ships[a].status == 0x12, "leader status 0x12");
    ships_destroy(&s);
}

static void test_convoy_move_blockade(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, mem[1];
    static int16_t pts[1][2] = { {100, 100} };
    static ship_route_t route = { pts, 1 };

    /* human + all-same-owner + dest==town: post_event 3, town cleared */
    ships_init(&s);
    a = mk_ship(&s, 100, 100);
    s.ships[a].owner = 1; s.ships[a].route = &route; s.ships[a].dest_town = 5;
    mem[0] = a; mk_convoy(&s, 1, mem, 1, a);
    s.convoys[0].owner = 1; s.convoys[0].status = SHIP_ST_SAILING;
    s.convoys[0].flags = 2;                /* all-same-owner */
    ES.pos_to_town_ret = 5; ES.town_flag_val = 0x4000000;   /* blockaded */
    EXPECT(convoy_move_step(&s, &env, 0, 5, 0) == 1, "blockaded result=1");
    EXPECT(s.convoys[0].town == 0xff, "convoy town cleared (stuck at sea)");
    EXPECT(s.convoys[0].prev_town == 5, "prev_town = the blockaded town");
    EXPECT(ES.event_calls == 1 && ES.last_event_code == 3,
           "human-at-dest notified code 3");
    ships_destroy(&s);

    /* AI owner: the drift nudge instead */
    ships_init(&s);
    a = mk_ship(&s, 100, 100);
    s.ships[a].owner = 2; ES.ai_merchants = 1 << 2; s.ships[a].route = &route;
    mem[0] = a; mk_convoy(&s, 1, mem, 1, a);
    s.convoys[0].owner = 2; s.convoys[0].status = SHIP_ST_SAILING;
    ES.pos_to_town_ret = 5; ES.town_flag_val = 0x4000000;
    EXPECT(convoy_move_step(&s, &env, 0, 5, 0) == 1, "AI blockaded result=1");
    EXPECT(ES.drift_calls == 1 && ES.last_drift_arg == 5,
           "AI drift nudge at the blockaded town");
    ships_destroy(&s);
}

static void test_convoy_move_idleage(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, mem[1];
    static int16_t pts[1][2] = { {999, 999} };  /* never reached */
    static ship_route_t route = { pts, 1 };
    ships_init(&s);
    a = mk_ship(&s, 100, 100);
    s.ships[a].owner = 1; s.ships[a].route = &route;
    mem[0] = a; mk_convoy(&s, 1, mem, 1, a);
    s.convoys[0].owner = 1; s.convoys[0].status = SHIP_ST_SAILING;

    /* every32: idle_age -1 crosses a 0x100 boundary -> AGED dirty */
    s.ships[a].idle_age = 0x100;
    convoy_move_step(&s, &env, 0, 5, 1);
    EXPECT(s.ships[a].idle_age == 0xff, "idle_age decremented, got %d",
           s.ships[a].idle_age);
    EXPECT(s.ships[a].dirty & SHIP_DIRTY_AGED, "AGED dirty on the crossing");

    /* the high-byte floor: idle_age clamps to -1 */
    s.ships[a].idle_age = (int16_t)0xfe00;   /* -512 */
    convoy_move_step(&s, &env, 0, 5, 1);
    EXPECT(s.ships[a].idle_age == -1, "idle_age floored to -1, got %d",
           s.ships[a].idle_age);

    /* off every32: no decrement */
    s.ships[a].idle_age = 0x50;
    convoy_move_step(&s, &env, 0, 5, 0);
    EXPECT(s.ships[a].idle_age == 0x50, "no idle decrement off every32");
    ships_destroy(&s);
}

/* ── the convoy pump (pm121) ── */

/* a ship that passes BOTH ship_is_ready and ship_can_sail */
static uint16_t mk_crewed(ships_t *s, int16_t x, int16_t y)
{
    uint16_t id = mk_ship(s, x, y);
    ship_t *e = &s->ships[id];
    e->crew = 20;
    e->crew_need = 100;
    e->idle_age = 0x200;
    e->side_record = 0;
    e->town = 3;
    return id;
}

static void test_can_sail(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t v;
    ships_init(&s);
    s.side_count = 4;
    v = mk_crewed(&s, 0, 0);
    EXPECT(ship_can_sail(&s, &env, v) == 1, "baseline can sail");

    s.ships[v].crew = ship_min_crew[0] - 1;
    EXPECT(ship_can_sail(&s, &env, v) == 0, "under min crew");
    s.ships[v].crew = ship_min_crew[0];
    EXPECT(ship_can_sail(&s, &env, v) == 1, "at min crew");

    s.ships[v].idle_age = 0x00ff;      /* no full idle day yet */
    EXPECT(ship_can_sail(&s, &env, v) == 0, "needs one idle day");
    s.ships[v].idle_age = 0x100;
    EXPECT(ship_can_sail(&s, &env, v) == 1, "one idle day is enough");

    s.ships[v].load = s.ships[v].capacity + 1;
    EXPECT(ship_can_sail(&s, &env, v) == 0, "overloaded");
    s.ships[v].load = 0;

    /* side-record holders need >= 20% health; others don't */
    s.ships[v].health = s.ships[v].max_health / 5 - 1;
    EXPECT(ship_can_sail(&s, &env, v) == 0, "side-record + <20%% health");
    s.ships[v].side_record = 9;        /* >= side_count: gate skipped */
    EXPECT(ship_can_sail(&s, &env, v) == 1, "no side record ignores health");
    s.ships[v].side_record = 0;
    s.ships[v].health = (int32_t)s.ships[v].max_health;

    s.ships[v].status = 9;
    EXPECT(ship_can_sail(&s, &env, v) == 0, "battle band blocked");
    s.ships[v].status = 0x0c;
    EXPECT(ship_can_sail(&s, &env, v) == 0, "held blocked");
    s.ships[v].status = 0x11;
    EXPECT(ship_can_sail(&s, &env, v) == 0, "wreck blocked");
    s.ships[v].status = 0x0f;
    EXPECT(ship_can_sail(&s, &env, v) == 1, "sailing is fine");
    s.ships[v].status = 0;

    ES.town_flag_val = 0x200;          /* frozen port */
    EXPECT(ship_can_sail(&s, &env, v) == 0, "frozen town blocked");
    s.ships[v].town = 0xff;            /* at sea: the town gate is skipped */
    EXPECT(ship_can_sail(&s, &env, v) == 1, "no town ignores the freeze");
    ES.town_flag_val = 0;
    ships_destroy(&s);
}

static void test_finish_dock(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t v;
    ships_init(&s);
    v = mk_ship(&s, 10, 10);
    s.ships[v].status = SHIP_ST_DOCK;
    s.ships[v].anim_rate = 77;
    s.ships[v].town = 4;
    s.ships[v].dest_town = 9;
    s.ships[v].counter = 5;
    s.ships[v].convoy = SHIPS_NONE;
    s.ships[v].wares[0] = 30;
    ES.ledger[9][1][0] = 20;          /* expected clamps at 0, outbound not */
    ES.ledger[9][0][0] = 20;
    ship_finish_dock(&s, &env, v, 1234);
    EXPECT(s.ships[v].status == 0, "docked ship idles");
    EXPECT(s.ships[v].anim_rate == 0, "docked ship stops");
    EXPECT(s.ships[v].depart_tick == 1234, "arrival tick recorded");
    EXPECT(s.ships[v].counter == 0, "counter cleared");
    EXPECT(ES.arrivals[4] == 1, "arrival counted at the town");
    EXPECT(ES.ledger[9][1][0] == 0 && ES.ledger[9][0][0] == -10,
           "dest ledgers reversed: expected %d outbound %d",
           ES.ledger[9][1][0], ES.ledger[9][0][0]);
    EXPECT(ES.event_calls == 1 && ES.last_event_code == 5,
           "lone human ship posts arrival event 5");

    /* autotrade / AI / convoyed ships stay silent */
    ES.event_calls = 0;
    s.ships[v].flags136 = 1;
    ship_finish_dock(&s, &env, v, 1);
    s.ships[v].flags136 = 0;
    s.ships[v].convoy = 0;             /* pretend convoyed */
    s.convoys_size = 1;
    ship_finish_dock(&s, &env, v, 1);
    EXPECT(ES.event_calls == 0, "autotrade/convoyed dock is silent");
    s.convoys_size = 0;
    ships_destroy(&s);
}

static void test_release_member(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, c, mem[3];
    ships_init(&s);
    a = mk_ship(&s, 0, 0);
    b = mk_ship(&s, 0, 0);
    c = mk_ship(&s, 0, 0);
    mem[0] = a; mem[1] = b; mem[2] = c;
    mk_convoy(&s, 2, mem, 3, a);
    s.convoys[0].status = 0;
    s.convoys[0].town = 6;
    s.convoys[0].dest_town = 8;

    /* in-port release: same status, towns from the convoy, port list */
    convoy_release_member(&s, &env, b);
    EXPECT(s.ships[b].convoy == SHIPS_NONE, "released from the convoy");
    EXPECT(s.ships[b].status == 0 && s.ships[b].counter == 0,
           "in-port release keeps status 0");
    EXPECT(s.ships[b].town == 6 && s.ships[b].dest_town == 6 &&
           s.ships[b].prev_town == 6, "towns from the convoy record");
    EXPECT(s.port_head == b, "pushed onto the port list");
    EXPECT(s.convoys[0].members == a && s.ships[a].next == c,
           "member chain re-linked");
    EXPECT((s.convoys[0].flags32 & 0x4000) == 0,
           "in-port release skips the 0x4000 mark (retail early return)");

    /* undocking (2) non-leader: remapped onto a DOCK countdown */
    s.convoys[0].status = 2;
    s.convoys[0].counter = 0x10;
    convoy_release_member(&s, &env, c);
    EXPECT(s.ships[c].status == SHIP_ST_DOCK, "undock release re-docks");
    EXPECT(s.ships[c].counter == 0x30, "counter mirrored 0x40-0x10");
    EXPECT((s.convoys[0].flags32 & 0x4000) != 0, "0x4000 marked");

    /* leader release of a status-2 convoy releases everyone */
    EXPECT(s.convoys[0].members == a, "only the leader remains");
    convoy_release_member(&s, &env, a);
    EXPECT(s.convoys[0].members >= s.ships_size, "convoy emptied");
    EXPECT(s.ships[a].status == 2, "the leader keeps the convoy status");
    EXPECT(s.ships[a].dest_town == 8, "the leader keeps the dest");
    ships_destroy(&s);
}

static void test_release_member_sea(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, mem[2];
    ships_init(&s);
    a = mk_ship(&s, 100, 100);
    b = mk_ship(&s, 101, 100);         /* right of the leader: stays after
                                        * it through the splice's re-sort */
    mem[0] = a; mem[1] = b;
    mk_convoy(&s, 1, mem, 2, a);
    s.convoys[0].status = 0x0f;
    ships_order_splice(&s, a, SHIPS_NONE);
    s.ships[b].vx = 5; s.ships[b].vy = 5; s.ships[b].anim_rate = 9;

    convoy_release_member(&s, &env, b);
    EXPECT(s.ships[b].status == SHIP_ST_SAILING, "sea release keeps sailing");
    EXPECT(s.ships[b].town == 0xff, "no town at sea");
    EXPECT(s.sea_head == b, "pushed onto the sea list");
    EXPECT(s.ships[b].vx == 0 && s.ships[b].vy == 0 &&
           s.ships[b].anim_rate == 0, "non-leader stops dead");
    EXPECT(s.ships[a].order_next == b, "spliced next to the leader");

    /* out-of-band convoy status: the release refuses */
    s.ships[a].convoy = 0;
    s.convoys[0].members = a;
    s.convoys[0].status = 0x15;
    convoy_release_member(&s, &env, a);
    EXPECT(s.ships[a].convoy == 0, "status 0x15 release is a no-op");
    ships_destroy(&s);
}

static void test_convoy_free_destroys(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, mem[2];
    ships_init(&s);
    a = mk_ship(&s, 0, 0);
    b = mk_ship(&s, 0, 0);
    mem[0] = a; mem[1] = b;
    mk_convoy(&s, 2, mem, 2, a);
    s.convoy_head = 0;
    s.convoys[0].next = SHIPS_NONE;
    s.free_convoys = SHIPS_NONE;

    convoy_free(&s, &env, 0);
    EXPECT(ES.convoy_close_calls == 1, "open-window purge consulted");
    EXPECT(s.ships[a].status == SHIP_ST_FREE && s.ships[b].status == SHIP_ST_FREE,
           "remaining members are DESTROYED");
    EXPECT(s.convoy_head >= s.convoys_size, "off the active list");
    EXPECT(s.free_convoys == 0, "on the free list");
    EXPECT(s.convoys[0].status == 0xff, "record marked free");
    /* double free: already on the free list -> no re-push */
    convoy_free(&s, &env, 0);
    EXPECT(s.convoys[0].next >= s.convoys_size, "double free is safe");
    ships_destroy(&s);
}

static void test_disband_freight(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, c, d, mem[4];
    ships_init(&s);
    a = mk_ship(&s, 0, 0);             /* owner 0 (captain) */
    b = mk_ship(&s, 0, 0);
    c = mk_ship(&s, 0, 0);             /* owner 1, foreign */
    d = mk_ship(&s, 0, 0);             /* owner 1, foreign */
    s.ships[c].owner = 1;
    s.ships[d].owner = 1;
    s.ships[c].cargo_value = 50;       /* floors to 100 */
    s.ships[d].cargo_value = 900;
    s.ships[a].loss_arg = 0x77;
    mem[0] = a; mem[1] = b; mem[2] = c; mem[3] = d;
    mk_convoy(&s, 1, mem, 4, a);
    s.convoy_head = 0;
    s.convoys[0].next = SHIPS_NONE;
    s.free_convoys = SHIPS_NONE;
    s.convoys[0].status = 0;
    s.convoys[0].owner = 0;
    s.convoys[0].flags = 0;            /* MIXED: the captain-service case */
    s.convoys[0].town = 5;
    s.convoys[0].dest_town = 5;        /* completed leg: town==dest != prev */
    s.convoys[0].prev_town = 3;
    ES.use_gold8 = 1;
    ES.gold8[0] = 1000;
    ES.gold8[1] = 20000;
    ES.distance_ret = 7;               /* X = floor(sqrt(7*20)) = 11 */

    convoy_disband(&s, &env, 0);
    /* group value = max(50,100)+900 = 1000; charge = 10*((11*floor(sqrt(1000)) + 99)/100)
     * = 10*((11*31 + 99)/100) = 40 */
    EXPECT(ES.gold8[1] == 20000 - 40, "foreign owner charged 40, got %d",
           ES.gold8[1]);
    EXPECT(ES.gold8[0] == 1000 + 40, "captain collects the total, got %d",
           ES.gold8[0]);
    EXPECT(ES.ledger_out == 40 && ES.ledger_in == 40,
           "expense/income ledgers move");
    EXPECT(ES.notice_calls == 2, "both sides notified");
    EXPECT(ES.last_notice[4] == 0x31 && ES.last_notice_to == 0,
           "the collect notice (0x31) goes to the captain last");
    EXPECT(ES.last_notice[8] == 40 && ES.last_notice[14] == 0x77 &&
           ES.last_notice[10] == 0x77 && ES.last_notice[5] == 5,
           "notice payload: amount, leader word (+0xe; +0xa kept from the 0x32), dest");
    EXPECT(ES.repute_calls == 1 && ES.last_repute_done == 1 &&
           ES.last_repute_n == 2, "captain reputation for the LAST group of 2");
    EXPECT(s.ships[c].status == 0 && s.ships[c].convoy == SHIPS_NONE,
           "foreign members released, not destroyed");
    EXPECT(s.convoys[0].status == 0xff, "convoy freed");

    ES.use_gold8 = 0;
    ships_destroy(&s);
}

static void test_disband_moored_abort(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, mem[1];
    ships_init(&s);
    a = mk_ship(&s, 0, 0);
    mem[0] = a;
    mk_convoy(&s, 1, mem, 1, a);
    s.free_convoys = SHIPS_NONE;
    s.convoys[0].status = 6;
    s.convoys[0].town = 4;
    /* town 4's moored list is empty: not on it */
    convoy_disband(&s, &env, 0);
    EXPECT(s.convoys[0].status == 6, "retail bails: nothing disbanded");
    EXPECT(s.ships[a].convoy == 0, "member untouched");

    ES.convoy_list[4] = 0;             /* found: proceeds via status 0 */
    convoy_disband(&s, &env, 0);
    EXPECT(s.convoys[0].status == 0xff, "found on the list -> disbanded");
    EXPECT(s.ships[a].convoy == SHIPS_NONE && s.ships[a].status == 0,
           "sole member released to port before the free");
    ships_destroy(&s);
}

static void test_depart_gate(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, c, mem[3];
    ships_init(&s);
    s.side_count = 4;
    a = mk_crewed(&s, 0, 0);
    b = mk_crewed(&s, 0, 0);
    c = mk_crewed(&s, 0, 0);
    s.ships[c].crew = 0;               /* c cannot sail */
    s.ships[c].owner = 1;
    s.ships[b].wares[0] = 42;
    mem[0] = a; mem[1] = b; mem[2] = c;
    mk_convoy(&s, 1, mem, 3, a);
    s.convoys[0].status = 2;
    s.convoys[0].owner = 0;
    s.convoys[0].flags = 2 | 0x10;
    s.convoys[0].town = 3;
    s.convoys[0].dest_town = 9;
    s.ships[a].eta_tick = 555;

    /* 1: unfit leader bounces everything to status 0 */
    s.ships[a].crew = 0;
    EXPECT(convoy_depart_gate(&s, &env, 0, 77) == 0, "unfit leader bounces");
    EXPECT(s.convoys[0].status == 0, "convoy back to idle");
    EXPECT(s.ships[a].dirty == 0xa0, "leader dirty ASSIGNED 0xa0");
    EXPECT(s.ships[a].dest_town == s.ships[a].town, "leader dest reset");
    s.ships[a].crew = 20;

    /* 2: frozen port bounces to the one-day retry. NB the leader must be
     * townless to reach the CONVOY freeze branch — ship_can_sail reads the
     * same town flags first and would bounce via the unfit path (retail
     * shadows this branch identically) */
    ES.town_flag_val = 0x200;
    s.ships[a].dirty = 0;
    s.ships[a].town = 0xff;
    s.convoys[0].status = 2;
    EXPECT(convoy_depart_gate(&s, &env, 0, 77) == 0, "frozen port bounces");
    EXPECT(s.convoys[0].status == 1 && s.convoys[0].counter == 0x100,
           "one-day retry loop");
    EXPECT(s.ships[a].counter == 0x100 && s.ships[a].dirty == 0xa0,
           "leader mirrors the wait");
    ES.town_flag_val = 0;
    s.ships[a].town = 3;

    /* 3: departure */
    s.convoys[0].status = 2;
    s.convoys[0].counter = 0;
    s.ships[a].status = 0;
    s.ships[a].counter = 0;
    EXPECT(convoy_depart_gate(&s, &env, 0, 77) == 1, "gate opens");
    EXPECT(ES.nav_plot_calls == 1, "leader departure prep plotted a route");
    EXPECT(ES.drop_route_calls >= 1, "player view purge ran");
    EXPECT((s.convoys[0].flags & 0x10) == 0, "disband request cleared");
    EXPECT(s.ships[b].status == 2 && s.ships[b].dest_town == 9 &&
           s.ships[b].prev_town == 3, "manned member set to undock");
    /* the ported depart prep re-plots the routeless leader: eta = tick */
    EXPECT(s.ships[a].eta_tick == 77, "leader eta re-derived by the prep");
    EXPECT(s.ships[b].eta_tick == 77, "eta copied from the leader");
    EXPECT(ES.ledger[3][0][0] == 42 && ES.ledger[9][1][0] == 42,
           "in-transit adds: outbound at the town, expected at the dest");
    EXPECT(s.ships[c].status == 0 && s.ships[c].convoy == SHIPS_NONE,
           "unmanned member dropped to port, status forced 0");
    EXPECT((s.convoys[0].flags32 & 0x4020) == 0x4020, "drop marked");
    EXPECT(s.convoys[0].status == 2 && s.convoys[0].counter == 1,
           "convoy undocking");
    EXPECT(s.convoys[0].prev_town == 3, "prev town recorded");
    ships_destroy(&s);
}

static void test_pump_reaping(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, mem[1];
    ships_init(&s);
    a = mk_ship(&s, 0, 0);
    mem[0] = a;
    mk_convoy(&s, 2, mem, 1, a);
    s.free_convoys = SHIPS_NONE;
    /* convoy 1: empty members -> freed; convoy 0: no leader -> disbanded */
    s.convoy_head = 1;
    s.convoys[1].members = SHIPS_NONE;
    s.convoys[1].leader = SHIPS_NONE;
    s.convoys[1].next = 0;
    s.convoys[1].exp_dest0_x = 0xffff;
    s.convoys[0].next = SHIPS_NONE;
    s.convoys[0].leader = SHIPS_NONE;  /* dead leader */
    s.convoys[0].status = 0;
    s.convoys[0].dest_town = 1;        /* not at its dest: members released */

    ships_convoy_pump(&s, &env, 1);
    EXPECT(s.convoys[1].status == 0xff, "empty convoy reaped");
    EXPECT(s.convoys[0].status == 0xff, "leaderless convoy disbanded");
    EXPECT(s.ships[a].convoy == SHIPS_NONE && s.ships[a].status == 0,
           "its member released to port");
    EXPECT(s.convoy_head >= s.convoys_size, "active list empty");
    ships_destroy(&s);
}

static void test_pump_wait_depart_disperse(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, mem[2];
    int i;
    ships_init(&s);
    s.side_count = 4;
    a = mk_crewed(&s, 5, 5);
    b = mk_crewed(&s, 5, 5);
    mem[0] = a; mem[1] = b;
    mk_convoy(&s, 1, mem, 2, a);
    s.convoy_head = 0;
    s.convoys[0].next = SHIPS_NONE;
    s.free_convoys = SHIPS_NONE;
    s.convoys[0].status = 1;
    s.convoys[0].owner = 0;
    s.convoys[0].town = 3;
    s.convoys[0].dest_town = 9;
    s.ships[a].counter = 1;

    ships_convoy_pump(&s, &env, 1);    /* case 1: counter drains */
    EXPECT(s.convoys[0].status == 2 && s.ships[b].status == 2,
           "wait over -> undock propagated");

    ships_convoy_pump(&s, &env, 2);    /* case 2 counter 0: the gate */
    EXPECT(ES.view_depart_calls == 1 && ES.last_view_depart == a,
           "undock view event for the leader");
    EXPECT(s.convoys[0].flags32 == 0x20, "flags32 ASSIGNED 0x20");
    EXPECT(s.convoys[0].counter == 1, "counting");

    for (i = 0; i < 0x41; i++)         /* count 1..0x40 then disperse */
        ships_convoy_pump(&s, &env, 3 + i);
    EXPECT(s.convoys[0].status == SHIP_ST_SAILING, "dispersed to sea");
    EXPECT(s.convoys[0].flags32 == 0xffffffffu,
           "flags32 ASSIGNED all-ones (retail 0x507573)");
    EXPECT(s.convoys[0].town == 0xff, "town cleared");
    EXPECT(s.ships[a].status == SHIP_ST_SAILING &&
           s.ships[b].status == SHIP_ST_SAILING, "members sail");
    EXPECT(s.ships[a].town == 0xff && s.ships[b].town == 0xff,
           "members' towns cleared");
    EXPECT((s.convoys[0].flags & 2) == 2, "same-owner flag holds");
    EXPECT(ES.ai_patrol_calls == 0, "human convoys never patrol");
    ships_destroy(&s);
}

static void test_pump_dock_cycle(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, mem[2];
    int i;
    ships_init(&s);
    s.side_count = 4;
    a = mk_crewed(&s, 5, 5);
    b = mk_crewed(&s, 5, 5);
    s.ships[a].town = 7; s.ships[b].town = 7;
    s.ships[a].dest_town = 7; s.ships[b].dest_town = 7;
    mem[0] = a; mem[1] = b;
    mk_convoy(&s, 1, mem, 2, a);
    s.convoy_head = 0;
    s.convoys[0].next = SHIPS_NONE;
    s.free_convoys = SHIPS_NONE;
    s.convoys[0].status = 3;
    s.convoys[0].owner = 0;
    s.convoys[0].flags = 2;            /* pure: survives the dock */
    s.convoys[0].town = 7;
    s.convoys[0].payout = 500;
    s.ships[b].autoroute = 3;
    ES.use_gold8 = 1;
    ES.gold8[0] = 100;

    ships_convoy_pump(&s, &env, 10);   /* counter 0 -> view dock */
    EXPECT(ES.view_dock_calls == 1 && ES.last_view_dock == a,
           "dock view event");
    EXPECT((s.ships[b].dirty & SHIP_DIRTY_DOCKING) != 0 &&
           s.ships[b].autoroute == 0, "members marked docking");

    for (i = 0; i < 0x40; i++)
        ships_convoy_pump(&s, &env, 11 + i);
    EXPECT(s.convoys[0].status == 0, "docked");
    EXPECT(s.ships[a].status == 0 && s.ships[b].status == 0,
           "members finished docking");
    EXPECT(ES.arrivals[7] == 2, "an arrival per member");
    EXPECT(ES.gold8[0] == 600, "payout credited, got %d", ES.gold8[0]);
    EXPECT(s.convoys[0].payout == 0, "payout cleared");
    EXPECT(ES.last_event_code == 3, "human dock notice (op 3)");
    EXPECT(s.convoys[0].status != 0xff, "pure convoy survives the dock");

    /* a MIXED convoy disbands on dock instead */
    s.convoys[0].status = 3;
    s.convoys[0].counter = 0x40;
    s.convoys[0].flags = 0;
    s.convoys[0].town = 7;
    s.convoys[0].dest_town = 7;
    s.convoys[0].prev_town = 7;        /* same leg: no freight charge */
    ships_convoy_pump(&s, &env, 100);
    EXPECT(s.convoys[0].status == 0xff, "mixed convoy disbands after docking");
    /* prev == dest: the plain release (asm 0x50a712 → 0x50aa10) */
    EXPECT(s.ships[a].convoy == SHIPS_NONE && s.ships[a].status == 0,
           "members released");
    ES.use_gold8 = 0;
    ships_destroy(&s);
}

static void test_pump_moor(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, mem[1];
    ships_init(&s);
    a = mk_ship(&s, 0, 0);
    mem[0] = a;
    mk_convoy(&s, 1, mem, 1, a);
    s.convoy_head = 0;
    s.convoys[0].next = SHIPS_NONE;
    s.free_convoys = SHIPS_NONE;
    s.convoys[0].status = 4;
    s.convoys[0].town = 5;
    ships_convoy_pump(&s, &env, 1);
    EXPECT(ES.convoy_list[5] == 0 && s.convoys[0].next == SHIPS_NONE,
           "pushed onto town 5's moored list");
    EXPECT(s.convoys[0].status == SHIP_ST_MOORED, "convoy moored");
    EXPECT(s.ships[a].status == SHIP_ST_MOORED, "member moored");
    EXPECT(s.convoy_head >= s.convoys_size, "off the active list");

    /* invalid town -> back to sea instead */
    s.convoy_head = 0;
    s.convoys[0].status = 4;
    s.convoys[0].next = SHIPS_NONE;
    s.convoys[0].town = 99;
    ships_convoy_pump(&s, &env, 2);
    EXPECT(s.convoys[0].status == SHIP_ST_SAILING, "invalid town -> status f");
    ships_destroy(&s);
}

static void test_pump_case0(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, c, mem[3];
    ships_init(&s);
    s.side_count = 4;
    a = mk_crewed(&s, 0, 0);           /* leader, human owner 0 */
    b = mk_crewed(&s, 0, 0);           /* human member */
    c = mk_crewed(&s, 0, 0);           /* AI member (owner 2), not at dest */
    s.ships[c].owner = 2;
    ES.ai_merchants = 1 << 2;
    s.ships[a].town = 3; s.ships[a].dest_town = 9;
    s.ships[b].town = 3;
    s.ships[c].town = 3;
    mem[0] = a; mem[1] = b; mem[2] = c;
    mk_convoy(&s, 1, mem, 3, a);
    s.convoy_head = 0;
    s.convoys[0].next = SHIPS_NONE;
    s.free_convoys = SHIPS_NONE;
    s.convoys[0].status = 0;
    s.convoys[0].owner = 0;
    s.convoys[0].town = 3;
    s.convoys[0].dest_town = 9;

    ships_convoy_pump(&s, &env, 50);
    EXPECT(ES.presence_calls == 2, "human members clear presence (a+b)");
    EXPECT(ES.ai_retarget_calls == 1 && ES.last_retarget == c,
           "AI member retargeted toward the new dest");
    EXPECT(s.ships[c].dest_town == 9, "AI member dest propagated");
    EXPECT(s.convoys[0].status == 1, "resync propagates the leader's WAIT");
    EXPECT(s.player_conv_port == 1, "player convoy counted");
    EXPECT(s.player_port == 2,
           "player-owned members (a,b) count on the SHIP port counter");

    /* an AI leader thinks + gets its counter floored */
    s.convoys[0].status = 0;
    s.ships[a].owner = 2;
    s.convoys[0].owner = 2;
    s.ships[a].dest_town = s.ships[a].town = 3;   /* staying */
    s.ships[a].counter = 7;
    ships_convoy_pump(&s, &env, 51);
    EXPECT(ES.ai_think_calls == 1, "AI leader thinks");
    EXPECT(s.ships[a].counter == 0x200, "AI counter floored to 0x200");

    /* disband request wins over everything */
    s.convoys[0].status = 0;
    s.convoys[0].flags |= 0x10;
    ships_convoy_pump(&s, &env, 52);
    EXPECT(s.convoys[0].status == 0xff, "flags 0x10 -> disband");
    ships_destroy(&s);
}

static void test_pump_sea_dock(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, mem[2];
    static int16_t pts[1][2];
    static ship_route_t route;
    ships_init(&s);
    s.side_count = 4;
    a = mk_crewed(&s, 200, 300);
    b = mk_crewed(&s, 200, 300);
    mem[0] = a; mem[1] = b;
    mk_convoy(&s, 1, mem, 2, a);
    s.convoy_head = 0;
    s.convoys[0].next = SHIPS_NONE;
    s.free_convoys = SHIPS_NONE;
    s.convoys[0].status = 0x0f;
    s.convoys[0].owner = 0;
    s.ships[a].status = 0x0f; s.ships[b].status = 0x0f;
    ships_order_splice(&s, a, SHIPS_NONE);
    ships_order_splice(&s, b, a);
    pts[0][0] = 200; pts[0][1] = 300;  /* already at the endpoint */
    route.points = pts; route.len = 1;
    s.ships[a].route = &route;
    s.ships[a].route_needs_free = 0;
    s.ships[a].waypoint = 0;
    ES.pos_to_town_ret = 12;           /* resolves to town 12, docking open */
    ES.town_flag_val = 0;

    ships_convoy_pump(&s, &env, 65);   /* not every32 */
    EXPECT(s.convoys[0].status == SHIP_ST_DOCK, "arrived: docking");
    EXPECT(s.ships[a].order_prev >= s.ships_size &&
           s.ships[a].order_next >= s.ships_size &&
           s.ships[b].order_prev >= s.ships_size &&
           s.ships[b].order_next >= s.ships_size,
           "leader AND members off the order list");
    EXPECT(s.player_conv_sea == 1, "player sea convoy counted");
    EXPECT(s.convoy_head == 0, "still on the active list (docking next)");
    s.ships[a].route = NULL;           /* the route is a stack fixture */
    ships_destroy(&s);
}

static void test_pump_sea_autoroute(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, mem[1];
    static int16_t pts[1][2];
    static ship_route_t route;
    ships_init(&s);
    s.side_count = 4;
    a = mk_crewed(&s, 200, 300);
    mem[0] = a;
    mk_convoy(&s, 1, mem, 1, a);
    s.convoy_head = 0;
    s.convoys[0].next = SHIPS_NONE;
    s.free_convoys = SHIPS_NONE;
    s.convoys[0].status = 0x0f;
    s.convoys[0].owner = 0;
    s.ships[a].status = 0x0f;
    s.ships[a].autoroute = 1;          /* the trade-route branch */
    ships_order_splice(&s, a, SHIPS_NONE);
    pts[0][0] = 200; pts[0][1] = 300;
    route.points = pts; route.len = 1;
    s.ships[a].route = &route;
    s.ships[a].route_needs_free = 0;
    s.ships[a].waypoint = 0;
    ES.pos_to_town_ret = 12;

    ships_convoy_pump(&s, &env, 65);
    EXPECT(ES.ambush_calls == 1, "arrival ambush checked");
    EXPECT(ES.autoroute_arrive_calls == 1 && ES.last_arrive_cid == 0 &&
           ES.last_arrive_leader == a, "handed to the trade-route band");
    EXPECT(ES.presence_calls == 1, "presence cleared at the arrival town");
    EXPECT(s.convoy_head >= s.convoys_size, "unlinked from the active list");
    s.ships[a].route = NULL;
    ships_destroy(&s);
}

static void test_pump_pirate(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, v, mem[1];
    ships_init(&s);
    s.side_count = 4;
    a = mk_crewed(&s, 100, 100);       /* the pirate leader (fleet owner) */
    v = mk_crewed(&s, 120, 100);       /* the victim */
    s.ships[a].owner = 5;              /* >= merchant_count: fleet */
    s.ships[v].status = 0x0f;
    mem[0] = a;
    mk_convoy(&s, 1, mem, 1, a);
    s.convoy_head = 0;
    s.convoys[0].next = SHIPS_NONE;
    s.free_convoys = SHIPS_NONE;
    s.convoys[0].status = 0x12;
    s.convoys[0].owner = 5;
    s.convoys[0].counter = 3;
    s.ships[a].status = 0x12;
    s.ships[a].target = v;
    s.convoys[0].flags = 0x40;         /* engage forced */

    ships_convoy_pump(&s, &env, 65);   /* tick&3 != 0: no scan needed */
    EXPECT(s.convoys[0].counter == 2 && s.ships[a].counter == 2,
           "counter sync-decremented");
    EXPECT((s.convoys[0].flags & 0x40) == 0, "engage flag consumed");
    EXPECT(ES.pirate_engage_calls == 1 && ES.last_engage_cid == 0,
           "boarding launched");
    EXPECT(s.convoy_head >= s.convoys_size, "convoy handed to the battle");

    /* cruise: no route, no target -> the retarget seam is consulted */
    s.convoy_head = 0;
    s.convoys[0].next = SHIPS_NONE;
    s.convoys[0].status = 0x12;
    s.convoys[0].flags = 0;
    s.ships[a].target = SHIPS_NONE;
    ships_convoy_pump(&s, &env, 65);   /* tick&3!=0: the scan is skipped */
    EXPECT(ES.pirate_scan_calls == 0, "scan only every 4th tick");
    EXPECT(ES.pirate_cruise_calls == 1, "cruise seam consulted (no route)");
    EXPECT(s.convoy_head == 0, "still cruising on the list");

    ES.pirate_scan_ret = 1;
    ES.pirate_decide_ret = 0;
    ships_convoy_pump(&s, &env, 68);   /* tick&3 == 0: scan runs, no engage */
    EXPECT(ES.pirate_scan_calls == 1 && ES.pirate_decide_calls == 1,
           "scan+decide on the 4th tick");
    EXPECT(ES.pirate_engage_calls == 1, "no second boarding");
    ships_destroy(&s);
}

static void test_pump_ai_patrol(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, mem[2];
    int i;
    ships_init(&s);
    s.side_count = 4;
    a = mk_crewed(&s, 5, 5);
    b = mk_crewed(&s, 5, 5);
    s.ships[a].owner = 2;
    s.ships[b].owner = 2;
    ES.ai_merchants = 1 << 2;
    mem[0] = a; mem[1] = b;
    mk_convoy(&s, 1, mem, 2, a);
    s.convoy_head = 0;
    s.convoys[0].next = SHIPS_NONE;
    s.free_convoys = SHIPS_NONE;
    s.convoys[0].status = 2;
    s.convoys[0].owner = 2;
    s.convoys[0].counter = 0x41;       /* disperse on the next pump */
    s.convoys[0].flags = 2;

    ships_convoy_pump(&s, &env, 1);
    EXPECT(s.convoys[0].status == SHIP_ST_SAILING, "dispersed");
    EXPECT(ES.ai_patrol_calls == 1, "healthy light pure AI convoy patrols");
    EXPECT((s.convoys[0].flags & 2) == 0,
           "the AI check clears the purity bit (retail side effect)");

    /* a damaged member suppresses the mission */
    for (i = 0; i < 2; i++) s.ships[mem[i]].status = 0;
    s.ships[a].order_prev = SHIPS_NONE; s.ships[a].order_next = SHIPS_NONE;
    s.sea_head = SHIPS_NONE;
    s.convoys[0].status = 2;
    s.convoys[0].counter = 0x41;
    s.convoys[0].flags = 2;
    s.ships[b].health = 1000;          /* < 6400 - 400 */
    ES.ai_patrol_calls = 0;
    ships_convoy_pump(&s, &env, 2);
    EXPECT(ES.ai_patrol_calls == 0, "a worn member cancels the patrol");
    ships_destroy(&s);
}

static void test_battle_walk_and_speeds(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t a, b, mem[2];
    int i;
    ships_init(&s);
    a = mk_ship(&s, 0, 0);
    b = mk_ship(&s, 0, 0);
    mem[0] = a; mem[1] = b;
    mk_convoy(&s, 1, mem, 2, a);
    s.convoys[0].speed = 600;
    convoy_member_speeds(&s, 0);
    EXPECT(s.ships[a].anim_rate == 300 && s.ships[b].anim_rate == 300,
           "member speeds = convoy speed >> 1");

    s.convoys[0].status = 9;
    s.ships[a].anim_rate = 111;
    convoy_battle_walk(&s, &env, 0);
    EXPECT(s.ships[a].status == 9 && s.ships[a].counter == 1,
           "members forced into the battle wait");
    for (i = 0; i < 0x20; i++)
        convoy_battle_walk(&s, &env, 0);
    EXPECT(s.ships[a].counter == 0x20 && s.ships[a].anim_rate == 0,
           "stopped dead after 0x20 ticks");
    EXPECT((s.ships[a].dirty & SHIP_DIRTY_SPEED) != 0, "speed dirtied");
    ships_destroy(&s);
}

/* -- the ship walks + ships_tick (pm122) -- */

static void test_depart_prep_and_launch(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t v;
    ships_init(&s);
    s.side_count = 4;
    v = mk_crewed(&s, 50, 60);
    s.ships[v].vx = 7; s.ships[v].vy = 8;
    s.ships[v].town = 3;
    s.ships[v].dest_town = 9;
    s.ships[v].anim_kind = 9;
    ES.nav_plot_eta = 40;

    ship_depart_prep(&s, &env, v, 1000);
    EXPECT(s.ships[v].vx == 0 && s.ships[v].vy == 0, "velocity zeroed");
    /* cb_approach: town 3 -> (300,350) */
    EXPECT(ship_ix(&s.ships[v]) == 300 && ship_iy(&s.ships[v]) == 350,
           "parked on the harbor point");
    EXPECT((s.ships[v].x & 0xffff) == 0, "fraction zeroed");
    EXPECT(ES.nav_plot_calls == 1 && ES.last_plot_x1 == 900,
           "route plotted to the dest approach");
    EXPECT(s.ships[v].eta_tick == 1040, "eta = tick + estimate");
    EXPECT(s.ships[v].waypoint == 0 && s.ships[v].avoid_latch == 0,
           "route cursor reset");
    EXPECT(s.ships[v].anim_kind == 2, "anim kind folded (>7 -> 2)");

    /* launch: wares ledger at the dest, stats, sea order splice */
    s.ships[v].wares[0] = 4000;          /* whole units survive the reweigh */
    s.ships[v].wares[1] = -4000;         /* negative wares don't count */
    memset(ES.ledger, 0, sizeof ES.ledger);
    ES.use_gold8 = 0;
    ship_launch(&s, &env, v, 2000);
    EXPECT(s.ships[v].status == SHIP_ST_SAILING && s.ships[v].town == 0xff,
           "launched to sea");
    EXPECT(s.ships[v].depart_tick == 2000, "depart tick stamped");
    EXPECT(ES.ledger[9][0][0] == 4000 && ES.ledger[9][1][0] == 4000 &&
           ES.ledger[9][0][1] == 0, "lone-ship ledgers BOTH at the dest, positive wares only");
    EXPECT(s.ships[v].voyages == 1, "voyage counted");
    EXPECT(ES.drop_route_calls >= 1, "player view purge");

    /* a fleet launch becomes a loner */
    s.ships[v].owner = 5;
    s.ships[v].status = 2;
    ship_launch(&s, &env, v, 2001);
    EXPECT(s.ships[v].status == SHIP_ST_LONER, "fleet launch -> loner");
    ships_destroy(&s);
}

static void test_wrap_and_form(void)
{
    ships_t s;
    uint16_t v, w, cid;
    ships_init(&s);
    s.side_count = 4;
    v = mk_crewed(&s, 10, 10);
    s.ships[v].status = 0x0f;
    s.ships[v].town = 4;
    s.ships[v].prev_town = 2;
    s.ships[v].dest_town = 6;

    cid = convoy_wrap(&s, &s.convoy_head, v);
    EXPECT(cid < s.convoys_size, "convoy allocated (grow path)");
    EXPECT(s.convoys_size == 0x20, "array grew by 0x20");
    EXPECT(s.convoy_head == cid, "linked at the anchor");
    EXPECT(s.convoys[cid].leader == v && s.convoys[cid].members == v,
           "sole member leads");
    EXPECT(s.convoys[cid].owner == s.ships[v].owner, "owner copied");
    EXPECT(s.convoys[cid].counter == 0x100, "wrap counter 0x100");
    EXPECT(s.convoys[cid].status == 0x0f, "status mirrors the ship");
    EXPECT(s.convoys[cid].exp_dest0_x == 0xffff && s.convoys[cid].side_handle == 0xffff,
           "ctor 0xff defaults (no expedition destination)");
    EXPECT((s.convoys[cid].flags32 & 0x4401) == 0x4401, "ctor view mask");
    EXPECT(s.ships[v].convoy == cid, "back link");

    /* form: a docked ready ship starts an OPEN waiting convoy */
    w = mk_crewed(&s, 10, 10);
    s.ships[w].town = 4;
    s.ships[w].next = SHIPS_NONE;
    s.port_head = w;
    convoy_form(&s, w, 0, 5, 9);
    EXPECT(s.ships[w].convoy < s.convoys_size, "formed a convoy");
    EXPECT(s.port_head >= s.ships_size, "popped off the port list");
    EXPECT(s.ships[w].status == SHIP_ST_WAIT && s.ships[w].counter == 0x500,
           "waiting five days");
    EXPECT(s.ships[w].dest_town == 9, "dest set");
    EXPECT((s.convoys[s.ships[w].convoy].flags & 2) == 0,
           "OPEN convoy (others may join)");
    ships_destroy(&s);
}

static void test_depart_veto(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t v, w;
    ships_init(&s);
    s.side_count = 4;
    /* w waits in an open convoy 4->9; v (AI) wants the same leg */
    w = mk_crewed(&s, 10, 10);
    s.ships[w].town = 4;
    s.port_head = w;
    s.ships[w].next = SHIPS_NONE;
    convoy_form(&s, w, 0, 5, 9);

    v = mk_crewed(&s, 10, 10);
    s.ships[v].town = 4;
    s.ships[v].dest_town = 9;
    s.ships[v].status = SHIP_ST_UNDOCK;
    s.ships[v].next = SHIPS_NONE;
    s.port_head = v;
    EXPECT(ship_depart_veto(&s, &env, &s.port_head, v) == 1,
           "vetoed: joined the waiting convoy");
    EXPECT(s.ships[v].convoy == s.ships[w].convoy, "same convoy");
    EXPECT(s.ships[v].status == SHIP_ST_WAIT, "waiting too");
    EXPECT(s.port_head >= s.ships_size, "off the port list");
    EXPECT(s.convoys[s.ships[w].convoy].members == v, "pushed as a member");

    /* no matching convoy -> forms its own */
    {
        uint16_t u = mk_crewed(&s, 10, 10);
        s.ships[u].town = 5;
        s.ships[u].dest_town = 7;
        s.ships[u].status = SHIP_ST_UNDOCK;
        s.ships[u].next = SHIPS_NONE;
        s.port_head = u;
        EXPECT(ship_depart_veto(&s, &env, &s.port_head, u) == 1,
               "vetoed: formed a new convoy");
        EXPECT(s.ships[u].convoy < s.convoys_size && s.ships[u].convoy != s.ships[w].convoy,
               "its own convoy");
    }
    ships_destroy(&s);
}

static void test_port_walk_cycle(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t v;
    int i;
    ships_init(&s);
    s.side_count = 4;
    v = mk_crewed(&s, 5, 5);
    s.ships[v].town = 3;
    s.ships[v].dest_town = 9;
    s.ships[v].status = SHIP_ST_UNDOCK;
    s.ships[v].next = SHIPS_NONE;
    s.port_head = v;
    ES.nav_plot_eta = 100;

    ships_tick(&s, &env, 1);             /* counter 0: view depart */
    EXPECT(ES.view_depart_calls == 1, "cast-off view event");
    EXPECT(s.ships[v].anim_rate == ship_speed(&s.ships[v]) >> 1,
           "half speed while undocking");
    for (i = 0; i < 0x40; i++)
        ships_tick(&s, &env, 2 + i);
    EXPECT(s.ships[v].status == SHIP_ST_SAILING, "launched");
    EXPECT(s.port_head >= s.ships_size, "off the port list");
    EXPECT(s.sea_head == v, "on the sea list");
    EXPECT(ES.nav_plot_calls == 1, "route plotted at launch");
    EXPECT(s.ships[v].order_prev < s.ships_size ||
           s.ships[v].order_next < s.ships_size || s.sea_head == v,
           "in the order list");

    /* frozen-port bounce instead */
    {
        uint16_t w = mk_crewed(&s, 5, 5);
        s.ships[w].town = 3;
        s.ships[w].status = SHIP_ST_UNDOCK;
        s.ships[w].next = SHIPS_NONE;
        s.port_head = w;
        ES.town_flag_val = 0x200;
        ships_tick(&s, &env, 200);
        EXPECT(s.ships[w].status == SHIP_ST_WAIT &&
               s.ships[w].counter == 0x100, "frozen port bounces the cast-off");
        ES.town_flag_val = 0;
    }
    ships_destroy(&s);
}

static void test_port_walk_moor_and_wreck(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t v, w;
    ships_init(&s);
    v = mk_ship(&s, 5, 5);
    w = mk_ship(&s, 6, 6);
    s.ships[v].status = SHIP_ST_TO_TOWN;
    s.ships[v].town = 4;
    s.ships[v].flags136 = 1;
    s.ships[w].status = SHIP_ST_WRECK;
    s.ships[w].town = 4;
    s.ships[w].crew = 9;
    s.ships[v].next = w;
    s.ships[w].next = SHIPS_NONE;
    s.port_head = v;

    ships_tick(&s, &env, 1);
    EXPECT(s.ships[v].status == SHIP_ST_MOORED, "transferred to the town");
    EXPECT(s.ships[v].flags136 == 2, "autotrade suspended while moored");
    EXPECT(ES.ship_list[4][1] == v && s.ships[v].next == SHIPS_NONE,
           "appended to town 4's ship list (+0x81e)");
    /* the human wreck persists, snapped to the harbor */
    EXPECT(s.ships[w].status == SHIP_ST_WRECK, "player wreck persists");
    EXPECT(s.ships[w].crew == 0 && s.ships[w].health == 0, "hulk emptied");
    EXPECT(ship_ix(&s.ships[w]) == 400, "snapped to town 4's harbor");
    EXPECT(s.port_head >= s.ships_size, "both left the port list");

    /* an AI wreck is destroyed instead */
    s.ships[v].status = SHIP_ST_WRECK;
    s.ships[v].owner = 2;
    ES.ai_merchants = 1 << 2;
    s.ships[v].next = SHIPS_NONE;
    s.port_head = v;
    ships_tick(&s, &env, 2);
    EXPECT(s.ships[v].status == SHIP_ST_FREE, "AI wreck destroyed");
    ships_destroy(&s);
}

static void test_sea_walk_dock_and_wreck(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t v, w;
    static int16_t pts[1][2];
    static ship_route_t route;
    ships_init(&s);
    s.side_count = 4;
    v = mk_crewed(&s, 200, 300);
    s.ships[v].status = SHIP_ST_SAILING;
    ships_order_splice(&s, v, SHIPS_NONE);
    pts[0][0] = 200; pts[0][1] = 300;
    route.points = pts; route.len = 1;
    s.ships[v].route = &route;
    s.ships[v].route_needs_free = 0;
    s.ships[v].waypoint = 0;
    s.ships[v].next = SHIPS_NONE;
    s.sea_head = v;
    ES.pos_to_town_ret = 12;

    ships_tick(&s, &env, 65);
    EXPECT(s.ships[v].status == SHIP_ST_DOCK, "arrival docks");
    EXPECT(s.port_head == v && s.sea_head >= s.ships_size,
           "moved sea -> port list");
    EXPECT(s.ships[v].order_prev >= s.ships_size &&
           s.ships[v].order_next >= s.ships_size, "off the order list");
    EXPECT(s.ships[v].route == NULL, "route released");

    /* lost at sea: human notice + persists off-list */
    w = mk_crewed(&s, 100, 100);
    s.ships[w].status = SHIP_ST_SAILING;
    s.ships[w].health = 0;               /* the move step reports loss */
    s.ships[w].loss_arg = 0x99;
    s.ships[w].counter = 0x40;           /* a convoy's countdown, culled with it */
    s.ships[w].next = SHIPS_NONE;
    s.sea_head = w;
    ships_tick(&s, &env, 66);
    EXPECT(s.ships[w].status == SHIP_ST_WRECK, "lost at sea");
    EXPECT(s.ships[w].counter == 0x40,
           "lost at sea keeps +0x138 (retail 0x506720; rd-demotion ship 114)");
    EXPECT(ES.loss_notice_calls == 1, "loss message built");
    EXPECT(ES.last_event_code == 0x16 && ES.last_event_merchant == 0,
           "crew-death operation posted");
    EXPECT(s.sea_head >= s.ships_size, "off the sea list");
    ships_destroy(&s);
}

static void test_sea_walk_loner_wraps(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t v;
    ships_init(&s);
    v = mk_ship(&s, 40, 40);
    s.ships[v].status = SHIP_ST_LONER;
    s.ships[v].owner = 5;                /* fleet */
    s.ships[v].next = SHIPS_NONE;
    s.sea_head = v;

    ships_tick(&s, &env, 1);
    EXPECT(s.ships[v].convoy < s.convoys_size, "loner wrapped into a convoy");
    EXPECT(s.convoy_head == s.ships[v].convoy, "convoy on the active list");
    EXPECT(s.sea_head >= s.ships_size, "off the sea list");
    /* the new convoy pumps on the SAME tick order next tick */
    ships_tick(&s, &env, 2);
    EXPECT(s.convoys[s.ships[v].convoy].status != 0xff, "convoy alive");
    ships_destroy(&s);
}

static void test_ships_tick_composition(void)
{
    ships_t s;
    ships_env_t env = make_env();
    uint16_t v;
    ships_init(&s);
    v = mk_ship(&s, 5, 5);
    s.ships[v].next = SHIPS_NONE;
    s.port_head = v;                     /* one idle player ship */
    s.ships[v].depart_tick = 0;

    ships_tick(&s, &env, 0x6f);          /* tick-of-day 0x6f */
    EXPECT(ES.fleet_daily_calls == 1, "fleet daily at tick-of-day 0x6f");
    ships_tick(&s, &env, 0x70);
    EXPECT(ES.fleet_daily_calls == 1, "only once per day");
    EXPECT(s.player_port == 1, "counters rebuilt every tick");

    /* storm tick every 8th */
    ships_tick(&s, &env, 0x78);
    ships_tick(&s, &env, 0x79);
    EXPECT(s.player_port == 1, "player ship still counted");
    ships_destroy(&s);
}

/* ---- ship_autotrade_step (FUN_00518860) ---- */
static route_stop_t g_at_ring[4];
static int g_at_freed, g_at_traded, g_at_ok_at, g_at_ok_calls, g_at_sail, g_at_code, g_at_repair, g_at_notices;
static route_stop_t *at_stop(void *c, uint16_t i) { (void)c; return i < 4 ? &g_at_ring[i] : NULL; }
static void at_free(void *c, uint16_t i) { (void)c; g_at_freed = i; }
static uint32_t at_f76c(void *c, uint8_t t) { (void)c; return t == 2 ? 0x40u : 0; }
static int at_repair(void *c, uint8_t t, uint16_t id) { (void)c; (void)t; (void)id; g_at_repair++; return 1; }
static void at_trade(void *c, uint16_t id) { (void)c; (void)id; g_at_traded++; }
static int at_ok(void *c, uint16_t id) { (void)c; (void)id; return ++g_at_ok_calls == g_at_ok_at; }
static void at_sail(void *c, uint16_t id, uint8_t d) { (void)c; (void)id; g_at_sail = d; }
static void at_notice(void *c, uint8_t o, uint8_t t, uint16_t code, uint16_t id)
{ (void)c; (void)o; (void)t; (void)id; g_at_code = code; g_at_notices++; }

static void test_autotrade_step(void)
{
    ships_t s;
    ships_env_t env = { 0 };
    uint16_t v, w;
    ship_t *e;
    ships_init(&s);
    env.town_count = 10;
    env.trade_route_count = 4;
    env.route_stop = at_stop; env.route_stop_free = at_free; env.town_flags76c = at_f76c;
    env.yard_repair = at_repair; env.route_trade = at_trade; env.route_stop_ok = at_ok;
    env.sail_to = at_sail; env.route_notice = at_notice;
    v = mk_ship(&s, 0, 0);
    w = mk_ship(&s, 0, 0);
    e = &s.ships[v];
#define AT_RESET() do { g_at_freed = -1; g_at_traded = g_at_ok_calls = g_at_repair = g_at_notices = 0; \
    g_at_sail = g_at_code = -1; g_at_ok_at = 0; } while (0)
    /* ring 0 -> 1 -> 2 -> 0; stop 3 dead (town 0xff) pointing at itself */
    g_at_ring[0] = (route_stop_t){ 1, 5, 0 };
    g_at_ring[1] = (route_stop_t){ 2, 6, 0 };
    g_at_ring[2] = (route_stop_t){ 0, 7, 0 };
    g_at_ring[3] = (route_stop_t){ 3, 0xff, 0 };

    /* a stop in another town: sail there, nothing else */
    AT_RESET();
    e->town = 5; e->trade_route = 1; e->status = 0;
    ship_autotrade_step(&s, &env, v);
    EXPECT(e->status == 2 && e->dest_town == 6 && e->prev_town == 5 && g_at_traded == 0, "other-town stop: status 2");

    /* here: trade, wait, then the next stop worth it (the 2nd tried) */
    AT_RESET();
    e->town = 5; e->trade_route = 0; e->status = 0; e->crew = 20; e->type = 0;
    e->health = 100; e->max_health = 100; e->idle_age = 0x0010; e->counter = 0x20;
    g_at_ok_at = 2;
    ship_autotrade_step(&s, &env, v);
    EXPECT(g_at_traded == 1 && e->status == 1, "traded, status 1");
    EXPECT(e->counter == (uint16_t)(0x20 + 0x500 - 0x0010) && (e->idle_age >> 8) == 1, "young ship: counter += 0x500-age, age byte 1");
    EXPECT(e->trade_route == 2 && g_at_sail == 7 && e->dest_town == 7, "second stop chosen, sails to 7");

    /* a full lap with nothing worth it: off with 0x24 */
    AT_RESET();
    e->town = 5; e->trade_route = 0; e->flags136 = 3; e->dirty = 0; e->idle_age = 0x0300;
    ship_autotrade_step(&s, &env, v);
    EXPECT(e->counter == 0x40, "old ship: counter 0x40");
    EXPECT(g_at_code == 0x24 && e->flags136 == 0 && (e->dirty & 0x0800) && e->trade_route == 0, "lap: off, 0x24");

    /* unfit (too few sailors): off with 0x28 */
    AT_RESET();
    e->trade_route = 0; e->flags136 = 1; e->crew = 0;
    ship_autotrade_step(&s, &env, v);
    EXPECT(g_at_code == 0x28 && g_at_ok_calls == 0, "unfit: 0x28");
    e->crew = 20;

    /* dead stop: unlinked (one-stop ring -> 0xffff), every rider follows, record freed, route off */
    AT_RESET();
    e->trade_route = 3; s.ships[w].trade_route = 3;
    ship_autotrade_step(&s, &env, v);
    EXPECT(e->trade_route == 0xffff && s.ships[w].trade_route == 0xffff && g_at_freed == 3, "dead stop unlinked");
    EXPECT(g_at_code == 0 && g_at_notices == 1, "no live stop: off, notice 0");

    /* repair flag: a town without the yard consumes it; a yard town under 90 % repairs */
    AT_RESET();
    g_at_ring[0].flags = 1; e->town = 5; e->trade_route = 0;
    ship_autotrade_step(&s, &env, v);
    EXPECT(g_at_ring[0].flags == 0 && g_at_traded == 1, "no yard: flag consumed, trades");
    AT_RESET();
    g_at_ring[2].flags = 1; e->town = 7; e->trade_route = 2; e->health = 89;
    ship_autotrade_step(&s, &env, v);
    EXPECT(g_at_repair == 0 && g_at_ring[2].flags == 0, "town 7 has no yard");
    AT_RESET();
    g_at_ring[2] = (route_stop_t){ 0, 2, 1 }; e->town = 2; e->trade_route = 2;
    ship_autotrade_step(&s, &env, v);
    EXPECT(g_at_repair == 1 && g_at_traded == 0 && g_at_ring[2].flags == 1, "yard + 89 pct: repair, return");
    AT_RESET();
    e->health = 90;
    ship_autotrade_step(&s, &env, v);
    EXPECT(g_at_repair == 0 && g_at_traded == 1 && g_at_ring[2].flags == 1, "yard + 90 pct: no repair, flag kept");
#undef AT_RESET
    ships_destroy(&s);
}

int main(void)
{
    test_autotrade_step();
    test_alloc_free();
    test_order_list();
    test_speed();
    test_storm_spawn_expiry();
    test_storm_damage_stall();
    test_storm_types();
    test_storm_avoidance();
    test_move_wear_and_derelict();
    test_move_route();
    test_move_open_sea_arrival();
    test_cargo_load();
    test_cargo_stow();
    test_ship_is_ready();
    test_convoy_resync();
    test_convoy_resync_dissolve();
    test_convoy_set_anim();
    test_convoy_wreck_to_sea();
    test_convoy_dock_prep();
    test_reelect_keep();
    test_reelect_merchant();
    test_reelect_fleet();
    test_reelect_order();
    test_convoy_move_basic();
    test_convoy_move_wear();
    test_convoy_move_cull();
    test_convoy_move_waypoint();
    test_convoy_move_dock();
    test_convoy_move_dock_restricted();
    test_convoy_move_autoroute();
    test_convoy_move_strand();
    test_convoy_move_fleet();
    test_convoy_move_blockade();
    test_convoy_move_idleage();

    test_can_sail();
    test_finish_dock();
    test_release_member();
    test_release_member_sea();
    test_convoy_free_destroys();
    test_disband_freight();
    test_disband_moored_abort();
    test_depart_gate();
    test_pump_reaping();
    test_pump_wait_depart_disperse();
    test_pump_dock_cycle();
    test_pump_moor();
    test_pump_case0();
    test_pump_sea_dock();
    test_pump_sea_autoroute();
    test_pump_pirate();
    test_pump_ai_patrol();
    test_battle_walk_and_speeds();

    test_depart_prep_and_launch();
    test_wrap_and_form();
    test_depart_veto();
    test_port_walk_cycle();
    test_port_walk_moor_and_wreck();
    test_sea_walk_dock_and_wreck();
    test_sea_walk_loner_wraps();
    test_ships_tick_composition();

    if (failures) {
        fprintf(stderr, "test_ships: %d/%d checks FAILED\n", failures, total);
        return 1;
    }
    printf("test_ships: all %d checks passed\n", total);
    return 0;
}
