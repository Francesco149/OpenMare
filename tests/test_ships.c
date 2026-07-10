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
    int wreck_alloc_calls;
    int wreck_view_calls;
    int drift_calls;
    uint16_t last_drift_leader, last_drift_arg;
    int human_notify_calls;
    uint16_t last_human_leader;
    uint32_t town_flag_val;       /* what town_flags returns */
    int32_t merchant_gold_val;    /* what merchant_gold returns */
    int32_t merchant_gold_set;    /* last value written by merchant_set_gold */
    int set_gold_calls;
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

static void cb_wreck_alloc(void *ctx, uint16_t cid, uint32_t tick)
{ (void)cid; (void)tick; ((envstate_t *)ctx)->wreck_alloc_calls++; }

static void cb_wreck_view(void *ctx)
{ ((envstate_t *)ctx)->wreck_view_calls++; }

static void cb_drift(void *ctx, uint16_t leader, uint16_t arg)
{
    envstate_t *st = (envstate_t *)ctx;
    st->drift_calls++;
    st->last_drift_leader = leader;
    st->last_drift_arg = arg;
}

static void cb_human_notify(void *ctx, uint16_t leader)
{
    envstate_t *st = (envstate_t *)ctx;
    st->human_notify_calls++;
    st->last_human_leader = leader;
}

static uint32_t cb_town_flags(void *ctx, uint8_t town)
{ (void)town; return ((envstate_t *)ctx)->town_flag_val; }

static int32_t cb_merchant_gold(void *ctx, uint8_t m)
{ (void)m; return ((envstate_t *)ctx)->merchant_gold_val; }

static void cb_merchant_set_gold(void *ctx, uint8_t m, int32_t gold)
{
    envstate_t *st = (envstate_t *)ctx;
    (void)m;
    st->set_gold_calls++;
    st->merchant_gold_set = gold;
}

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
    env.wreck_alloc = cb_wreck_alloc;
    env.view_wreck_event = cb_wreck_view;
    env.merchant_gold = cb_merchant_gold;
    env.merchant_set_gold = cb_merchant_set_gold;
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
    s->convoys[0].word24 = 0xffff;    /* retail ctor default: suppresses derelict */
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

    /* open-sea strand in the special rect + word24<0x7fff: derelict + bounty */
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
    s.convoys[0].word24 = 0;              /* enable derelict (< 0x7fff) */
    ES.pos_to_town_ret = -1; ES.merchant_gold_val = 80000;
    EXPECT(convoy_move_step(&s, &env, 0, 5, 0) == 0, "derelict spawn returns 0");
    EXPECT(ES.wreck_alloc_calls == 1 && ES.wreck_view_calls == 1,
           "wreck entity + view event");
    EXPECT(s.convoys[0].status == 0x13, "convoy status 0x13 (derelict)");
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

int main(void)
{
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

    if (failures) {
        fprintf(stderr, "test_ships: %d/%d checks FAILED\n", failures, total);
        return 1;
    }
    printf("test_ships: all %d checks passed\n", total);
    return 0;
}
