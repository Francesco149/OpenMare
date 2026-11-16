/*
 * ships.h — the SHIPS class (retail singleton @ 0x006dd7a0, p3-lib
 * SHIPS_ADDRESS): the ship/convoy/storm runtime data model and its
 * at-sea core.
 *
 * Full RE: docs/findings/ships-convoys.md (pm95). Engine quirks #72 (the
 * entity array), #77 (storm mechanics), #78 (at-sea wear). Ghidra
 * decompiles: docs/decompiled/by-address/{506720, 5053c0, 505290, 516cc0,
 * 507fb0, 5090e0, 516bc0, 50ce50, 50d040, 50d0c0, 5170f0, 5062f0,
 * 501be0}.c.
 *
 * Faithful boundary — what is HERE vs what is deliberately NOT (yet):
 *
 *   HERE (pure, host-tested — the "at-sea core" slice):
 *     - the container: entity array (ships AND storms share it, stride
 *       0x180 in retail), convoy array, the four free lists, the three
 *       active list heads, the 16-slot storm registry, the per-tick
 *       player counters;
 *     - entity alloc/free: FUN_00507d60's grow-by-0x40 semantics and
 *       FUN_00507fb0's unlink-from-everything destructor;
 *     - the x-sorted order list (+0xa/+0xc): FUN_0050d040 unlink,
 *       FUN_0050ce50 splice (incl. its defensive half-unlink and the
 *       +0xea anchor clamp), FUN_0050d0c0 bubble re-sort;
 *     - ship_speed(): FUN_005170f0 byte-exact (base table 0x67366c
 *       dumped from retail; p3-lib-confirmed factor structure);
 *     - the storm system: ships_storm_spawn() (FUN_005051e0, the
 *       Operation-0x78 handler) and ships_storm_tick() (FUN_005053c0,
 *       runs every 8th tick) — damage/stall/avoid/expiry, quirk #77;
 *     - ship_move_step(): FUN_00516cc0 — at-sea wear (quirk #78),
 *       16.16 movement, waypoint advance, arrival resolution — with
 *       hooks for the nav singleton (class35) calls.
 *     - the cargo/load slice (the trade-Operation prerequisite): ship_
 *       mark_dirty (FUN_00517770), ship_add_cargo (FUN_00517fe0, running
 *       average purchase price), ship_reweigh (FUN_005182b0 — load / hold-
 *       penalty / free-hold recompute, x87 cargo-value r2-verified). The
 *       ware-unit rule reuses economy.h's econ_barrel_flag (the same retail
 *       0x672c14 table); the fitting weight/crew tables are dumped here.
 *     - the convoy at-sea step (the "convoy" block at the foot of this header):
 *       convoy_move_step (retail 0x502110) + its callees convoy_reelect_leader
 *       (0x5017f0), convoy_resync (0x501be0), convoy_expedition_depart (0x5029f0),
 *       and the leaf prims (0x50a240/0x505c30/0x501e10) + ship_is_ready
 *       (0x519c40). Reaches the unmodeled side pools (trade-route ring,
 *       side-record, wreck) + town flags + UI notices through NULL-able seams.
 *
 *   NOT here yet (the next slice — see the findings doc):
 *     - the per-tick state machine walk itself (retail 0x506720's three
 *       list loops + the five fleet-slot daily pump) AND the convoy PUMP
 *       (the status switch that CALLS convoy_move_step); this module's
 *       primitives — now including the convoy at-sea step — are what they compose;
 *     - the in-port AI/autotrade think band (retail 0x518860/0x518b80);
 *     - the side-record pool at SHIPS+0x0 (payload identity unknown);
 *       only the "has one" gate (ship->side_record) is modeled;
 *     - save/load interop: these are idiomatic structs, not the retail
 *       byte layout; a deserializer will map retail records field-wise
 *       (offsets below are the map).
 *
 * List architecture (all links are u16 entity/convoy indices; >= the
 * respective count means "end", retail writes 0xffff):
 *   - ship->next (+0x06) is the GENERIC link: free lists, the port list
 *     (+0xe8), the sea list (+0xea), convoy member lists (+0xa of the
 *     convoy), and the per-town lists (town +0x81c/+0x81e) all thread
 *     through it — an entity is on exactly one of these at a time.
 *   - ship->order_prev/order_next (+0x0a/+0x0c) is a doubly-linked list
 *     sorted ASCENDING by integer x, holding only on-map entities. It
 *     exists to make the storm neighbor scan O(local): walk prev while
 *     x >= storm.x-0x24, next while x <= storm.x+0x24 (quirk #77).
 *   - ship->next_of_merchant (+0x04) threads a merchant's ships (head
 *     at merchant+0xe; pm90/pm95).
 */
#ifndef OPENMARE_SHIPS_H
#define OPENMARE_SHIPS_H

#include <stddef.h>
#include <stdint.h>

#define SHIPS_STORM_SLOTS   16u    /* registry at SHIPS+0x20, stride 0xc */
#define SHIPS_GROW          0x40u  /* FUN_00507d60 grows the array by 0x40 records */
#define SHIPS_NONE          0xffffu

/* Entity classes (FUN_00507d60 arg 3). Only 4 (storm) is confirmed. */
#define SHIP_CLASS_STORM    4u

/* Ship/convoy statuses (shared value space; findings doc "state machine"). */
enum {
    SHIP_ST_IDLE       = 0x00,  /* in port */
    SHIP_ST_WAIT       = 0x01,  /* in port, counter ticks down */
    SHIP_ST_UNDOCK     = 0x02,  /* departure countdown (0x40 ticks) */
    SHIP_ST_DOCK       = 0x03,  /* arrival countdown (0x40 ticks) */
    SHIP_ST_TO_TOWN    = 0x04,  /* transfer onto the town moored list */
    SHIP_ST_VIEWFREE   = 0x05,
    SHIP_ST_MOORED     = 0x06,  /* on a town list */
    SHIP_ST_BATTLE_A   = 0x08,
    SHIP_ST_BATTLE_B   = 0x09,
    SHIP_ST_IDLE2      = 0x0a,  /* resets to IDLE */
    SHIP_ST_HELD       = 0x0c,
    SHIP_ST_SAILING    = 0x0f,  /* at sea, ship_move_step() applies */
    SHIP_ST_WRECK      = 0x11,
    SHIP_ST_LONER      = 0x12,  /* at sea outside a convoy -> auto-wrapped */
    SHIP_ST_AUTOROUTE_ARRIVED = 0x14, /* transient, set by ship_move_step */
    SHIP_ST_STORM      = 0x15,  /* storm entities only */
    SHIP_ST_SINKING    = 0x16,
    SHIP_ST_FREE       = 0xff,
};

/*
 * ship->dirty (+0x3c) — ONE u16 view-flags field. Retail writes it both
 * as a word at +0x3c and as its high byte at +0x3d (e.g. `+0x3c |= 0x100`
 * and `+0x3d |= 1` are the SAME bit — the decompile renders both forms).
 */
#define SHIP_DIRTY_TOWN     0x0008u
#define SHIP_DIRTY_STATUS   0x0020u
#define SHIP_DIRTY_SPEED    0x0080u
#define SHIP_DIRTY_DAMAGE   0x0100u  /* storm damage AND the sinking mark */
#define SHIP_DIRTY_AGED     0x0200u
#define SHIP_DIRTY_STORMOFF 0x0800u
#define SHIP_DIRTY_DOCKING  0x1000u
#define SHIP_DIRTY_MOVED    0x2000u  /* integer cell changed this tick */

/*
 * A solved route — EXACTLY p3-lib's ShipRoute {points*, len}: retail
 * ship+0x24 points at this pair, points are {i16 x, i16 y} waypoints.
 */
typedef struct {
    int16_t (*points)[2];
    int32_t len;
} ship_route_t;

/*
 * One entity record (retail stride 0x180 = SHIP_SIZE). Retail offsets in
 * comments are the deserialization map; see the findings doc for the
 * full annotated table (fields this slice doesn't touch are omitted).
 */
typedef struct {
    uint8_t   owner;          /* +0x000; merchant idx; 0xff none; == env player -> local */
    uint8_t   anim_kind;      /* +0x001; the HEADING selector: retail nav_aim
                               * (FUN_00517410) rewrites it on every re-aim
                               * (quadrant values 1/5/9/0xd +- skew, masked &0xf
                               * — 517410.c:54-105; live-confirmed pm120),
                               * then convoy_set_anim (FUN_0050a240) propagates
                               * leader->members. Nothing in the ported slice
                               * READS it; modeled so the propagation is faithful */
    uint16_t  avoid_latch;    /* +0x002; waypoint idx of the last storm detour (quirk #77) */
    uint16_t  next_of_merchant; /* +0x004 */
    uint16_t  next;           /* +0x006; generic list link (see header) */
    uint16_t  convoy;         /* +0x008 */
    uint16_t  order_prev;     /* +0x00a; x-sorted order list */
    uint16_t  order_next;     /* +0x00c */
    uint8_t   type;           /* +0x00e; low 2 bits index the static tables */
    uint32_t  capacity;       /* +0x010 */
    uint32_t  max_health;     /* +0x014 */
    int32_t   health;         /* +0x018; <1 at sea = lost */
    uint32_t  x;              /* +0x01c; 16.16 fixed point (int part = retail +0x1e) */
    uint32_t  y;              /* +0x020; 16.16 fixed point (int part = retail +0x22) */
    ship_route_t *route;      /* +0x024; NULL = none */
    int32_t   vx;             /* +0x028; per-tick velocity, 16.16 */
    int32_t   vy;             /* +0x02c */
    uint32_t  anim_rate;      /* +0x030; (speed<<6)/0x73+4 sailing, speed>>1 docking */
    uint16_t  waypoint;       /* +0x034; current index into route */
    uint8_t   route_needs_free; /* +0x036 */
    uint8_t   prev_town;      /* +0x037 */
    uint8_t   dest_town;      /* +0x038 */
    uint8_t   town;           /* +0x039; 0xff at sea */
    uint16_t  follow;         /* +0x03a; 0xffff = none */
    uint16_t  dirty;          /* +0x03c; u16, see SHIP_DIRTY_* */
    int16_t   idle_age;       /* +0x03e; ONE s16 (high byte = retail "+0x3f"):
                               * +1/tick in port a day after +0x44, saturates
                               * at 0x700; slow decay at sea (quirk #78).
                               * Untouched by this slice (state-machine turf) */
    uint16_t  crew;           /* +0x040 */
    uint16_t  side_record;    /* +0x042; gates storm avoidance (quirk #77) */
    uint32_t  depart_tick;    /* +0x044 */
    uint32_t  eta_tick;       /* +0x048 */
    uint16_t  target;         /* +0x050; pirate/intercept mark (0xffff none):
                               * acquired by the piracy band (FUN_0050d9e0),
                               * consumed by the convoy pump's 0x12 engage
                               * path; the ship walk clears it on wreck */
    uint16_t  target2;        /* +0x052; secondary mark (FUN_00505c90 shadows
                               * it when cruising; cleared with +0x50) */
    int32_t   wares[24];      /* +0x054; per-good hold, internal units */
    float     avg_price[24];  /* +0x0b4; running average purchase price per
                               * ware unit (maintained by ship_add_cargo) */
    int32_t   cargo_value;    /* +0x114; Sum ftol(ware * avg_price) — display */
    uint32_t  load;           /* +0x118; quantized cargo load (speed input);
                               * stored value is rounded UP to a mult. of 200 */
    int32_t   hold_penalty;   /* +0x11c; hold consumed by over-crew + fittings
                               * + aux_hold; subtracted from free capacity */
    int32_t   crew_need;      /* +0x120; Sum fitting crew requirement — stat */
    int32_t   route_income;   /* +0x124; trade money of the route's last stops: a
                               * convoy stop flagged 4 (report) sums the members'
                               * into a chronicle record and zeroes it (0x503230) */
    float     load_factor_acc;/* +0x12c */
    uint16_t  voyages;        /* +0x130 */
    uint16_t  trade_route;    /* +0x132; ring pool @0x6dd728, not modeled */
    uint16_t  status;         /* +0x134 */
    uint8_t   flags136;       /* +0x136; bit0 = autotrade */
    uint8_t   flags137;       /* +0x137; nonzero -> segregated free list */
    uint16_t  counter;        /* +0x138; state countdowns; 0x100 = one-day wait */
    uint8_t   brain_dest;     /* +0x13b; the AI brain's / a route's destination
                               * copy (FUN_00519b50; 0x503230 sets it with +0x38) */
    uint8_t   equipment[24];  /* +0x13c; fitting slots (0..5 = a fitting from
                               * the weight/crew tables, >=6 = empty) */
    uint16_t  aux_hold;       /* +0x154; extra reserved hold, x10 into the
                               * penalty (semantics unconfirmed) */
    uint8_t   pax;            /* +0x156; bodies adding 2000 load each
                               * (semantics unconfirmed: passengers/marines) */
    uint8_t   autoroute;      /* +0x15c */
    uint16_t  loss_arg;       /* +0x15e; payload of the crew-death Operation 0x16 */
    uint8_t   klass;          /* entity class (allocator arg 3; retail offset
                               * unconfirmed — the allocator was surface-read) */
} ship_t;

/* One convoy record (retail stride 0x3c = CONVOY_SIZE). */
typedef struct {
    uint8_t   owner;          /* +0x00 */
    uint8_t   type_mask;      /* +0x01; OR of member types */
    uint16_t  side_handle;    /* +0x02; index into the FUN_004d8db0 side
                               * pool (the member-death view detour reads
                               * it); ctor default 0xffff = none */
    uint32_t  capacity;       /* +0x04; sum over same-owner members */
    uint16_t  next;           /* +0x08 */
    uint16_t  members;        /* +0x0a; member list head via ship->next */
    uint32_t  speed;          /* +0x0c; min member speed */
    uint16_t  leader;         /* +0x10 */
    uint16_t  status;         /* +0x12 */
    uint16_t  flags;          /* +0x14; bit1 = all same owner */
    uint16_t  counter;        /* +0x16 */
    uint32_t  flags32;        /* +0x18; 0x100 = storm-hit, 0x400 = wrapped */
    uint16_t  town;           /* +0x1c */
    uint8_t   prev_town;      /* +0x1e */
    uint8_t   dest_town;      /* +0x1f */
    int32_t   payout;         /* +0x20; credited to the owner on docking — the
                               * expedition's travel gold (rd-expedition) */
    uint16_t  exp_dest0_x;    /* +0x24; x of expedition destination 0 (+0x24..+0x33
                               * = 4 destinations as x | y<<16, 0xffffffff unused;
                               * +0x34..+0x37 per-destination buy flags; +0x38 the
                               * order — ops 0x1e / 0x1f). The ctor (FUN_00501680)
                               * memsets the region to 0xff; the expedition exit
                               * fires only when this is < 0x7fff, so a fresh /
                               * deserialized convoy must keep 0xffff (calloc'd 0
                               * would read as a destination); the deserializer
                               * maps +0x24. */
    uint8_t   ff26[20];       /* +0x26..+0x39: the rest of the ctor's 0xff fill
                               * (FUN_00501680: memset +0x24 16 bytes, +0x34 4
                               * bytes, +0x38 u16 := 0xffff); unmodeled otherwise */
} convoy_t;

/* One storm registry slot (retail SHIPS+0x20 + slot*0xc). */
typedef struct {
    uint16_t  entity;         /* +0x0; index into the entity array; >= count = free */
    uint16_t  duration;       /* +0x2; ticks; -8 per storm tick, freed < 8 */
    int16_t   x;              /* +0x4; spawn position (cached; the daily town
                               * proximity scan reads THESE, not the entity) */
    int16_t   y;              /* +0x6 */
    uint16_t  type;           /* +0x8; 0/1 summer, 2 winter */
    uint16_t  fade;           /* +0xa; -4 per storm tick, view-dirty at 0 */
} storm_slot_t;

/* The head of a trade-route ring record (pool 0x6dd728: +0 free head,
 * +2 count, +4 records; stride 0xdc). The rest (per-good actions / limits
 * from +0x1c) is not modeled here. */
typedef struct {
    uint16_t  next;           /* +0x0; ring link (a one-stop ring points at itself) */
    uint8_t   town;           /* +0x2; >= town count = a dead stop */
    uint8_t   flags;          /* +0x3; bit0 = repair at this stop (decremented
                               * when the town's yard cannot) */
} route_stop_t;
#define ROUTE_STOP_SIZE 0xdcu      /* the ring record stride (pool 0x6dd728) */

/* The SHIPS container (retail fixed singleton @ 0x6dd7a0). */
typedef struct ships_s ships_t;
struct ships_s {
    ship_t   *ships;          /* +0x04; also holds storms (class-4 entities) */
    uint16_t  ships_size;     /* +0xf4 */
    convoy_t *convoys;        /* +0x08 */
    uint16_t  convoys_size;   /* +0xf6 */
    storm_slot_t storms[SHIPS_STORM_SLOTS]; /* +0x20 */
    uint16_t  side_count;     /* +0xf2; side-record pool size */
    uint16_t  free_side;      /* +0xe0; side-pool free head */
    uint8_t  *side_pool;      /* +0x00; the side records (16 bytes, +0 = the
                               * free-list link); NULL = not modeled */
    uint16_t  free_ships;     /* +0xe2 */
    uint16_t  free_convoys;   /* +0xe4 */
    uint16_t  free_ships_alt; /* +0xe6; entities freed with flags137 != 0 */
    uint16_t  port_head;      /* +0xe8 */
    uint16_t  sea_head;       /* +0xea; ALSO the order-list splice anchor */
    uint16_t  convoy_head;    /* +0xec */
    uint16_t  player_port;    /* +0x100 } per-tick player counters, */
    uint16_t  player_sea;     /* +0x102 } zeroed at tick start */
    uint16_t  player_conv_port; /* +0x104 */
    uint16_t  player_conv_sea;  /* +0x106 */
    /* convoy-pool growth (retail FUN_00509ae0: +0x20 records, the new tail
     * on the free list): NULL = realloc here; set = the owner of the array
     * grows it (s->convoys must stay valid, convoys_size / free_convoys
     * updated) — a host whose arrays live elsewhere */
    void    (*grow_convoys)(ships_t *s);
};

/*
 * Environment seams — everything the at-sea core reaches OUTSIDE the
 * container. NULL hooks are skipped (worldtick_hooks_t convention);
 * `ctx` is passed back verbatim.
 *
 * Retail identities: view_* = class37 (the sea-map view, [0x6cbdd8]);
 * nav_* = class35 (the navigation singleton, [0x6cbdc8]); enqueue_op =
 * retail 0x54aa70 (INSERT_INTO_PENDING_OPERATIONS_WRAPPER).
 */
typedef struct {
    void     *ctx;
    uint8_t   player;         /* DAT_006dfc14: local player merchant index */
    uint8_t   merchant_count; /* GAME_WORLD+0xa (quirk #61); owner >= this
                               * means fleet-slot/neutral, not a merchant */
    uint8_t   town_count;     /* GAME_WORLD+0x10 low byte */
    int       sim_live;       /* retail DAT_006df31c == 0 */

    /* merchant seams (retail 0x5303c0 accessor fields) */
    int  (*merchant_is_ai)(void *ctx, uint8_t merchant);  /* merchant+0x8 != 0 */
    uint8_t (*merchant_home_town)(void *ctx, uint8_t merchant); /* +0x19 */
    /* dock-prep (FUN_00501e10) "touches" each distinct member-owner's merchant
     * record (retail calls the 0x5303c0 accessor and discards it — a cache warm
     * / bookkeeping no-op in this model). Optional; only the visitation matters. */
    void (*merchant_touch)(void *ctx, uint8_t merchant);

    /* static town data seam: the Anfahrt (harbor approach) point
     * (retail 0x6ddb90+0x20 via the GAME_WORLD+0x18 remap) */
    int  (*town_approach)(void *ctx, uint8_t town, int16_t *x, int16_t *y);

    /* nav (class35) */
    /* retail 0x447580: splice a detour around (sx,sy) from the ship position
     * to waypoint safe_wp of ship->route; returns the new needs-free flag. */
    uint8_t (*nav_detour)(void *ctx, ship_t *ship, int16_t sx, int16_t sy,
                          uint16_t safe_wp);
    /* retail 0x517410: aim ship->vx/vy at (wx,wy) with `speed` */
    void (*nav_aim)(void *ctx, ship_t *ship, uint32_t speed,
                    int16_t wx, int16_t wy);
    /* retail 0x446d50: resolve a position to a town index, or -1 */
    int  (*nav_pos_to_town)(void *ctx, int16_t x, int16_t y);

    /* view (class37) */
    void (*view_dirty)(void *ctx);                    /* +0x2b22 = 1 */
    void (*view_invalidate)(void *ctx);               /* FUN_00453df0: its rect */
    void (*view_drop_route)(void *ctx, uint16_t id);  /* retail 0x44f940 */
    /* the heap a solved route lives on (retail operator delete 0x64f7e2): a
     * route the port did not allocate must go back to its owner's heap.
     * NULL = libc free (the port's own routes). */
    void (*route_free)(void *ctx, void *p);

    /* operation queue: rec[5] = the raw operation payload words
     * (retail 0x54aa70 / INSERT_INTO_PENDING_OPERATIONS_WRAPPER) */
    void (*enqueue_op)(void *ctx, const uint16_t rec[5]);

    /* player/event notifications (retail 0x548ca0, 869B, unread —
     * builds a message/operation; codes seen from the ships subsystem:
     * 0, 3, 8, 0x16, 0x22). Codes 8 (open-sea arrival) and 3 (convoy
     * dock/blockade) fire from this subsystem. */
    void (*post_event)(void *ctx, uint8_t merchant, uint16_t code,
                       int16_t x, int16_t y, uint16_t arg);

    /* ---- convoy at-sea step seams (the unmodeled side pools) ---- */

    /* trade-route ring pool (retail 0x6dd728): its live count, and the
     * release primitive FUN_004d4dd0(idx, detach=1). The re-leader releases
     * a would-be leader's own route before it inherits the old leader's. */
    uint16_t trade_route_count;                     /* DAT_006dd72a */
    void (*trade_route_release)(void *ctx, uint16_t idx);

    /* side-record pool (SHIPS+0x0): FUN_005097c0 pops/grows a record and
     * returns its index. The fleet-owner re-leader path allocates one for a
     * would-be leader that lacks it. The impl owns growing s->side_count. */
    uint16_t (*side_record_alloc)(void *ctx);

    /* the member-death view/side-record swap (FUN_004d8db0 + 4f3980/4f3ad0,
     * the C++ __try): when a convoy member is culled at sea, retail detours
     * the convoy's side-record view handle. Modeled as one opaque seam over
     * the unmodeled pool; the port calls it unconditionally on member death. */
    void (*member_view_detach)(void *ctx, uint16_t cid, uint16_t dead_ship);

    /* town record flags word (retail town+0x2c8, the same word ship_move_step
     * consults for the frozen-port bit): bit 0x4000000 = blockaded,
     * 0x400 = docking-restricted, 0x200 = frozen. */
    uint32_t (*town_flags)(void *ctx, uint8_t town);

    /* the "drifting"/can't-reach nudge (retail 0x51a2c0) and the human-owner
     * autotrade blockade notice (retail 0x4d5900); both address a convoy by
     * its leader id. Effects are UI/messaging — modeled as counted seams.
     * rec_id = the record retail passes as `this` / the record argument:
     * the convoy step's ENTRY leader (retail's v3, which a member death may
     * have replaced as c->leader), the lone ship itself in the sea walk. */
    void (*drift_nudge)(void *ctx, uint16_t rec_id, uint16_t leader_id, uint16_t arg);
    void (*human_notify)(void *ctx, uint16_t rec_id, uint16_t leader_id);

    /* expedition departure (FUN_005029f0) externals: the type-18 record from
     * the scheduled-task pool (retail 0x4d8cf0), the on-screen view event
     * (retail 0x4885a0), and the AI owner's travel-gold read/write. */
    void (*expedition_sched_alloc)(void *ctx, uint16_t convoy_id, uint32_t tick);
    void (*view_expedition_event)(void *ctx);
    int32_t (*merchant_gold)(void *ctx, uint8_t merchant);
    void (*merchant_set_gold)(void *ctx, uint8_t merchant, int32_t gold);

    /* ---- convoy pump seams (pm121; retail FUN_00506720's convoy walk) ----
     * All NULL-able. Full reads: findings/ships-convoys.md "Convoy pump". */

    int battle_pending;      /* retail DAT_006de52a/2b (GAME_WORLD+0x8a/+0x8b):
                              * a sea battle is up; gates the AI patrol ops */

    /* ship-view class (pm91 band) */
    void (*view_depart)(void *ctx, uint16_t id);        /* FUN_006135c0(id,0) */
    void (*view_dock)(void *ctx, uint16_t id);          /* FUN_006132c0(id) */
    /* open convoy-list window purge (FUN_00494a80, gated on DAT_006ce6d0 —
     * the impl owns the is-the-window-open gate) */
    void (*view_convoy_close)(void *ctx, uint16_t cid);

    /* the in-port AI brain (0x518xxx/0x519xxx band) */
    void (*ai_think)(void *ctx, uint16_t leader_id);    /* FUN_00518b80 */
    void (*ai_retarget)(void *ctx, uint16_t id);        /* FUN_00519b50 */
    /* the AI patrol mission enqueue tail of FUN_00503b50: the op-record
     * reset (FUN_00535740), CRT rand, FUN_00534f10 arg randomization and
     * the Operation 0x1e + 4x 0x1f enqueues (FUN_0054aa70). The pure
     * preconditions (owner AI, no battle, sim live, every member healthy
     * and light) live in the port; the seam is the dispatch itself. */
    void (*ai_patrol_op)(void *ctx, uint16_t cid);

    /* office-presence tracker clear (FUN_00535400, quirk #97 — src/mtrack) */
    void (*presence_clear)(void *ctx, uint8_t town, uint8_t merchant);

    /* trade-route exec band: continue the leader's route (FUN_00503230) and
     * the autoroute-arrival attach (FUN_006130b0 -> 0x60234c / 0x611d80 +
     * 0x5fbfe0). autoroute_arrive receives the convoy ALREADY UNLINKED from
     * the active list and owns its fate (retail re-links or dissolves it).
     * NB retail's 0x6130b0 args there read a STALE esi (a real engine
     * artifact) — the seam gets the semantic (cid, leader) instead. */
    void (*route_continue)(void *ctx, uint16_t cid);
    /* town = the town retail passes on (FUN_005fbfe0's third argument):
     * the convoy's +0x1e, the lone ship's +0x39 */
    void (*autoroute_arrive)(void *ctx, uint16_t cid, uint16_t leader_id,
                             uint8_t town);
    /* the 0x12 come-home re-route (FUN_00611d80 + FUN_005fbfe0); the convoy
     * is already unlinked, prev_town refreshed */
    void (*pirate_reroute)(void *ctx, uint16_t cid, uint16_t leader_id);

    /* arrival ambush check (FUN_0050ba80): a type-0x24 side record at the
     * arrival town + a status-9 convoy there -> sea battle (FUN_00605420).
     * Returns 1 when a battle consumed the arrival (the pump skips the
     * autoroute attach; the convoy was already unlinked by the caller). */
    int  (*ambush_check)(void *ctx, uint16_t id);

    /* follow/escort chase step (FUN_0050b030); 1 = it intervened (the pump
     * REPROCESSES the convoy — retail leaves the walk cursor in place) */
    int  (*follow_step)(void *ctx, uint16_t id);

    /* route plot (class35 FUN_00445010 + the FUN_005169c0 travel-time
     * estimate): solve (x0,y0)->(x1,y1) into ship->route, add the estimated
     * ticks into *eta, return the needs-free flag. NULL -> no route is
     * plotted (ship->route stays NULL and the ship will drift). */
    uint8_t (*nav_plot)(void *ctx, ship_t *ship, int16_t x0, int16_t y0,
                        int16_t x1, int16_t y1, uint32_t *eta);

    /* the town in-transit ware ledgers (economy-records.md), raw town
     * memory: which 0 = +0x370 outbound s32[24], 1 = +0x670 expected
     * s32[24]; town_arrivals = the u16 +0x996. Retail indexes the town
     * array with whatever it holds (no bound check) — the port checks
     * where retail checks and nowhere else. NULL = no ledgers. */
    int32_t  *(*town_ledger)(void *ctx, uint16_t town, int which);
    uint16_t *(*town_arrivals)(void *ctx, uint16_t town);

    /* the town moored-convoy list head (town+0x820, chained through convoy
     * +8); NULL = none. A moor pushes at the head; a disband of a moored
     * convoy unlinks it and ABORTS when it is missing (retail). */
    uint16_t *(*town_convoy_list)(void *ctx, uint16_t town);

    /* town-to-town distance byte (FUN_00531b70; 0xff when either is not a
     * town or the table is missing) */
    int  (*town_distance)(void *ctx, uint8_t a, uint8_t b);

    /* convoy-captain reputation/XP (FUN_004f9050(n, completed), __thiscall
     * on the owner merchant) */
    void (*captain_repute)(void *ctx, uint8_t merchant, int n, int completed);

    /* merchant income/expense ledgers (+0x4c8 / +0x4bc dwords) */
    void (*merchant_ledger)(void *ctx, uint8_t merchant, int income,
                            int32_t amount);

    /* the merchant record's raw bytes (read-only; the freight notice's
     * route words read +0x19/+0x1a/+0x1c/+0x1d/+0x39c+home); NULL = none */
    const uint8_t *(*merchant_raw)(void *ctx, uint8_t merchant);

    /* a chronicle record to a merchant (FUN_004d6530 on the pool 0x6dd730):
     * rec = the 16-byte record image as the port built it from the ctor's
     * defaults (FUN_0051a850: +1 0x80, +2 0xffff, +4/+5 0xff, +8.. 0) */
    void (*chronicle)(void *ctx, uint8_t to, const uint8_t rec[16]);

    /* ---- ship-walk seams (pm122; the FUN_00506720 port/sea list loops) ---- */

    /* ship-view release (FUN_00613920; the port-walk case-5 row) */
    void (*view_release)(void *ctx, uint16_t id);

    /* the lone-ship autotrade executor (FUN_00518860: runs the trade-route
     * slot for a docked autotrade ship — moves stock, re-departs) */
    void (*ai_autotrade)(void *ctx, uint16_t id);

    /* ship_autotrade_step's own seams (FUN_00518860, ported; the walk still
     * enters it through ai_autotrade). All NULL-able.
     * route_stop: the trade-route ring record idx (pool 0x6dd728 stride 0xdc,
     * route_stop_t is its head), NULL when the impl has none. */
    route_stop_t *(*route_stop)(void *ctx, uint16_t idx);
    void (*route_stop_free)(void *ctx, uint16_t idx);       /* FUN_004d4e80 */
    /* town record +0x76c (econ_town_t.flags); 0x40 = the yard repairs */
    uint32_t (*town_flags76c)(void *ctx, uint8_t town);
    /* the stop's repair order at the town's yard (FUN_0052acd0(town, ship));
     * nonzero = the ship went in for repair */
    int  (*yard_repair)(void *ctx, uint8_t town, uint16_t id);
    /* trade at the stop: FUN_004d5200(ship, FUN_005308a0(owner, town, 0)) —
     * the owner's office in the town, then the stop's goods actions */
    void (*route_trade)(void *ctx, uint16_t id);
    /* FUN_004d5ab0: the stop at ship->trade_route is worth sailing to */
    int  (*route_stop_ok)(void *ctx, uint16_t id);
    /* FUN_005172a0(ship, dest, 0, 0, id): set sail for dest */
    void (*sail_to)(void *ctx, uint16_t id, uint8_t dest);
    /* FUN_00548ca0(owner, 0, 0, town, code, id): the route notice (code 0 =
     * stopped, 0x23 = too damaged, 0x24 = no destination, 0x28 = too few
     * sailors) */
    void (*route_notice)(void *ctx, uint8_t owner, uint8_t town,
                         uint16_t code, uint16_t id);

    /* convoy_route_continue's own seams (FUN_00503230). All NULL-able.
     * route_stop_alloc: FUN_004d4c90 (a fresh ring record; may grow the pool —
     * retail keeps the stop pointer it read before, as the port does);
     * route_ring_free: FUN_004d4dd0(pool, idx, 0) (a ring back to the free
     * list, no renames); route_office: FUN_005308a0(owner, town, 0);
     * route_trade_office: FUN_004d5200(pool, ship, office);
     * side_rec: the 16-byte side record (SHIPS+0 pool), NULL if none;
     * route_report: build the kind-7 chronicle record (FUN_0051a850 ctor,
     * +5 town, +8 w8, +0xa w10, +0xc amount) and FUN_004d6530 it to owner. */
    uint16_t (*route_stop_alloc)(void *ctx);
    void (*route_ring_free)(void *ctx, uint16_t idx);
    int  (*route_office)(void *ctx, uint8_t owner, uint8_t town);
    void (*route_trade_office)(void *ctx, uint16_t id, int office);
    const uint8_t *(*side_rec)(void *ctx, uint16_t idx);
    void (*route_report)(void *ctx, uint8_t owner, uint8_t town, uint16_t w8,
                         uint16_t w10, int32_t amount);

    /* the fleet-slot daily pump (FUN_00514000 over the five SHIPS+0xc
     * slots + their 8-byte-record list decay; runs at tick-of-day 0x6f) */
    void (*fleet_daily)(void *ctx);

    /* merchant voyage stats on launch (FUN_005090e0 tail): +0x544 voyage
     * count ++, +0x540 float += cargo/capacity */
    void (*merchant_voyage)(void *ctx, uint8_t merchant, int32_t cargo,
                            uint32_t capacity);

    /* the human ship-loss message (FUN_00519d90 — builds the 0x1b-coded
     * loss record; internally human-gated in retail, called for every
     * merchant owner) */
    void (*loss_notice)(void *ctx, uint16_t id);

    /* open ship-list window purge on an AI/fleet wreck (FUN_00494990 +
     * FUN_004778a0 with event 0x17, gated on their window singletons) */
    void (*view_ship_purge)(void *ctx, uint16_t id, uint16_t code);

    /* the piracy band (characterized pm121, unported): target scan
     * (FUN_0050d9e0), engage decision (FUN_00515360), boarding/battle
     * launch (FUN_0050bc40 — receives the convoy already unlinked), and
     * the cruise/retarget (FUN_00505c90 — returns 1 when the convoy went
     * home and was absorbed; the SEAM owns unlinking it in that case). */
    int  (*pirate_scan)(void *ctx, uint16_t leader_id);
    int  (*pirate_decide)(void *ctx, uint16_t leader_id);
    void (*pirate_engage)(void *ctx, uint16_t cid);
    int  (*pirate_cruise)(void *ctx, uint16_t cid);

    /* ---- the destructor's owner / town seams (FUN_00507fb0) ---- */
    /* a fleet-slot ship leaves the five slot chains (FUN_00515f00 each) */
    void (*fleet_forget)(void *ctx, uint16_t id);
    /* the merchant's ship-chain head (merchant +0xe; chained through ship
     * +4); NULL = none */
    uint16_t *(*merchant_fleet_head)(void *ctx, uint8_t merchant);
    /* FUN_004f5900 on the merchant after a ship left its chain */
    void (*merchant_fleet_changed)(void *ctx, uint8_t merchant);
    /* the town's ship lists (which 0 = town +0x81c, 1 = +0x81e; chained
     * through ship +6); NULL = none */
    uint16_t *(*town_ship_list)(void *ctx, uint16_t town, int which);
} ships_env_t;

/* Static per-type tables, dumped from retail (provenance in ships.c). */
extern const uint16_t ship_base_speed[4];   /* 0x0067366c (p3-lib base_speed_ptr) */
extern const uint8_t  ship_base_crew[4];    /* 0x00673664 */
extern const uint8_t  ship_min_crew[4];     /* 0x00673660; ship_can_sail's floor */

/* Fitting weight table 0x00672cb4 (u16[6]): the hold each fitting type consumes
 * (ship_reweigh's penalty). Types 0/1/5 are LIGHT (1000), 2/3/4 HEAVY (2000).
 * Exposed for the outfitting transfer (src/outfitting.c), which reads it to
 * size each install/remove against the office's fitting inventory. */
extern const uint16_t ship_fitting_weight[6];

/* Per-fitting crew requirement (the sibling 0x673668-band table). Exposed
 * for the save-load ship reweigh transcription (src/worldsave.c). */
extern const uint8_t  ship_fitting_crew[6];

void ships_init(ships_t *s);
void ships_destroy(ships_t *s);   /* frees the arrays + any owned routes */

/*
 * FUN_00507d60 (semantics; surface-read) — pop a free entity, growing the
 * array by SHIPS_GROW records when both free lists are empty. Returns the
 * entity index or SHIPS_NONE on allocation failure. The record comes back
 * zeroed with status SHIP_ST_FREE cleared to 0, all links = SHIPS_NONE.
 */
uint16_t ships_alloc(ships_t *s, uint8_t klass);

/*
 * FUN_00507fb0 — the destructor: release the route, unlink from the
 * order list / merchant chain / port + sea lists / its convoy, then push
 * onto free_ships (or free_ships_alt when flags137 != 0). Double-free
 * safe (retail scans free_ships; this port checks status == FREE too —
 * a deliberate strengthening). The town-list and side-record unlink
 * steps of retail are NOT here yet (no town model / side pool); the
 * merchant-chain unlink is a seam for the same reason and is skipped.
 */
void ships_free(ships_t *s, const ships_env_t *env, uint16_t id);

/* x-sorted order list (quirk #77's scan structure) */
void ships_order_unlink(ships_t *s, uint16_t id);            /* FUN_0050d040 */
void ships_order_splice(ships_t *s, uint16_t id, uint16_t after); /* FUN_0050ce50 */
void ships_order_resort(ships_t *s, uint16_t id);            /* FUN_0050d0c0 */

/*
 * FUN_005170f0 — current speed. Byte-exact:
 *   load_f  = 0x1000 - load*0x266/capacity
 *   base    = ship_base_speed[type & 3]
 *   healthf = clamp(health*0x82/max_health + 0xa5, 0xcc, 0x100)
 *   speed   = ((load_f*base) >> 12) * healthf >> 10
 * capacity == 0 is retail UB (div0); this port returns 0 (deviation).
 */
uint32_t ship_speed(const ship_t *ship);

/*
 * FUN_005051e0 (the Operation-0x78 handler) — create a storm: find a
 * free registry slot, allocate a class-4 entity, store position both in
 * the slot (cached) and the entity (live), splice into the order list at
 * the sea anchor. All 16 slots busy -> silently dropped (the registry is
 * the real storm cap). Returns the slot index or -1.
 */
int ships_storm_spawn(ships_t *s, const ships_env_t *env,
                      uint16_t type, uint16_t duration, int16_t x, int16_t y);

/*
 * FUN_005053c0 — the storm tick. Retail runs it every 8th tick from the
 * SHIPS per-tick step (`tick & 7 == 0`); the caller owns that gate.
 * Implements quirk #77 verbatim: the ±0x24 order-list neighbor scan,
 * side-record-gated avoidance (via env->nav_detour), core damage
 * (>>6 type 0 / >>5 type 2 / none type 1, min 1 HP, convoy-wide),
 * the fractional-rewind stall (types 0/1), fade decay, and expiry.
 */
void ships_storm_tick(ships_t *s, const ships_env_t *env);

/*
 * FUN_00516cc0 — one movement step for a status-0xf ship. Returns 1 to
 * keep sailing, 0 when the caller must resolve arrival/loss (retail's
 * state machine then docks or wrecks it). Implements the at-sea wear
 * (quirk #78; `tick` is the live game tick for the &3 gate and the
 * staggered derelict-recovery ops), 16.16 movement, waypoint advance
 * with fraction re-centering, inline speed re-aim, and arrival
 * resolution through env->nav_pos_to_town.
 */
int ship_move_step(ships_t *s, const ships_env_t *env, uint16_t id,
                   uint32_t tick);

/* Route release (FUN_00516840): free points+route when needs_free, clear
 * +0x24/+0x34/+0x02, and notify the view for the local player. */
void ship_free_route(ships_t *s, const ships_env_t *env, uint16_t id);

/* ---- cargo & load (the trade-Operation prerequisite) ------------------- */

/*
 * FUN_00517770 — OR `flag` into the ship's view-dirty word (+0x3c) and, if
 * the ship is in a convoy, into that convoy's flags32 (+0x18). The
 * subsystem's generic "mark this ship's view stale" primitive.
 */
void ship_mark_dirty(ships_t *s, uint16_t id, uint16_t flag);

/*
 * FUN_00517fe0 — add `amount` internal units of `good` to the ship's hold,
 * folding `cost` (the gold paid) into the running average purchase price
 * (avg_price[good]); the new ware total is re-rounded down to the good's
 * unit (200 barrel / 2000 load / 10 supply). No-op when amount <= 0.
 * (DEVIATION: bounds good<24 and guards the avg-price divide retail trusts
 * its callers to keep non-zero.)
 */
void ship_add_cargo(ships_t *s, uint16_t id, uint16_t good, int amount,
                    int cost);

/*
 * FUN_005180c0 — stow `amount` units of `good` at a known per-UNIT average
 * price (vs ship_add_cargo, which folds a TOTAL cost). Used by the warehouse
 * transfer (office->ship): the office already tracks a per-unit average, so
 * the ship inherits it directly. Also differs in that the running average
 * divides by the un-rounded (old+amount) BEFORE the hold is re-rounded to a
 * whole unit, and an empty hold takes the price outright. Marks view dirty.
 */
void ship_stow_cargo(ships_t *s, uint16_t id, uint16_t good, int amount,
                     float unit_price);

/*
 * FUN_005182b0 — recompute the ship's cargo_value / load / hold_penalty /
 * crew_need from its wares (each re-rounded to unit), crew, pax and fitting
 * slots; returns the FREE hold capacity = capacity - hold_penalty -
 * (load + pax*2000). May be negative (over capacity). NB: the STORED load
 * (+0x118) is rounded UP to a multiple of 200, but the returned free-hold
 * term uses the un-rounded value — retail keeps the two distinct, and the
 * buy Operation clamps against the (un-rounded) return.
 */
int ship_reweigh(ships_t *s, uint16_t id);

/* ---- convoys (the at-sea step + its composable primitives) -------------
 *
 * The convoy movement chip (retail 0x502110 + callees; RE'd pm118b, see
 * findings/ships-convoys.md "Convoy movement"). This block is the
 * primitive/leaf layer the driver composes; the driver itself and the
 * leader-handover live below (added with their env seams).
 */

/*
 * FUN_00519c40 — is ship `id` fit to LEAD a convoy? Pure (reads only ship
 * fields + the container side-record count). Ready iff: crew >= 20, AND
 * (the ship is in a convoy OR health >= max_health/2), AND crew_need >= 67,
 * AND it owns a side-record (side_record < side_count), AND it is not on an
 * autoroute. Also gates opcode 0x15 (engine-actions.md) — ported once here.
 */
int ship_is_ready(const ships_t *s, uint16_t id);

/*
 * FUN_00501be0 — re-derive a convoy's aggregate state from its members
 * (`this` = convoy). Walks the member list: OR the type mask, take the min
 * member speed (ship_speed), and adopt the LEADER's status/town/counter —
 * with the per-status remaps of the convoy pump (statuses 7/8/0xc/0xd/0xe
 * drop the leader and dissolve; 0x10 forces leader+convoy to 0xf; a 0x15
 * member — a storm — is unlinked from the member list; 0x11 wrecks). Then a
 * second pass propagates status/towns/counter to every member and sums
 * same-owner capacity (a mixed-owner member clears the all-same-owner bit1).
 * No leader in range -> convoy.leader = SHIPS_NONE.
 */
void convoy_resync(ships_t *s, uint16_t cid);

/*
 * FUN_0050a240 — set every member's anim_rate (+0x30), eta (+0x48) and the
 * leader-propagated anim_kind (+0x01). Pure member walk; a no-op if `cid` or
 * the member head is out of range.
 */
void convoy_set_anim(ships_t *s, uint16_t cid, uint32_t eta,
                     uint32_t anim_rate, uint8_t anim_kind);

/*
 * FUN_00505c30 — move a just-culled member onto the sea list as a lone
 * wreck: splice it into the x-order list at the sea anchor, reweigh, push
 * onto the sea list (front), town = 0xff. Composes ships_order_splice +
 * ship_reweigh.
 */
void convoy_wreck_to_sea(ships_t *s, uint16_t id);

/*
 * FUN_00501e10 — dock-prep: when convoy.flags low-3-bits == 1, "touch" the
 * leader owner's merchant record and each DISTINCT member owner's (retail
 * discards the accessor result — a bookkeeping no-op; see env->merchant_touch).
 * `leader_id` is retail's pbVar18 (the ENTRY leader the driver captured, which
 * may differ from convoy.leader after a handover — passed, not re-derived).
 */
void convoy_dock_prep(ships_t *s, const ships_env_t *env, uint16_t cid,
                      uint16_t leader_id);

/*
 * FUN_005017f0 — leader handover (`this` = convoy). Called when the leader
 * is lost. If the current leader is still alive/crewed and still a member,
 * keeps it. Otherwise order-unlinks the dead leader and, for a MERCHANT-owned
 * convoy, tries in order: (1) a READY same-owner member (ship_is_ready) —
 * inheriting the old leader's trade-route slot; (2) a same-owner member that
 * owns a side-record (sets the regroup flag first); (3) any same-owner
 * member; (4) none -> adopt the first member + its owner (flags32 |= 0x400).
 * For a FLEET-owned convoy: the first healthy member with a side-record, else
 * the first healthy member (allocating it a side-record). A found leader that
 * had been in the order list is re-spliced. Returns 1 if a ready/side-record
 * leader was installed, else 0.
 */
int convoy_reelect_leader(ships_t *s, const ships_env_t *env, uint16_t cid);

/*
 * FUN_00502110 — the status-0xf/0x16 convoy at-sea step, the ship_move_step
 * counterpart. `every32` is retail's param_1 (the every-32-ticks idle-age
 * decay gate); `tick` is the live game tick (its &3 / &0x7f phases drive the
 * at-sea wear, quirk #78). Advances the leader, propagates its position to
 * members applying wear (human 1HP/tick&3, AI 1HP on the 0x28/0x50/0x78
 * phase) and culling dead members to the sea list, then resolves the leader's
 * waypoint (advance / dock / autoroute-arrival / loner / expedition / blockade).
 * Returns roughly "still at sea" (retail's byte). Composes the primitives
 * above + convoy_reelect_leader + convoy_expedition_depart + the env seams.
 */
int convoy_move_step(ships_t *s, const ships_env_t *env, uint16_t cid,
                     uint32_t tick, int every32);

/*
 * FUN_005029f0 — the EXPEDITION departure (rd-expedition, 2026-11-16; once
 * misnamed a "derelict spawn"): a convoy with an expedition destination
 * (+0x24 < 0x7fff, written by op 0x1f 0x539c60) reaching the south-west exit
 * rect. Allocates the type-18 scheduler record that brings it back ~75 days
 * later (env->expedition_sched_alloc; handler 0x4e6a54), sets the convoy to
 * status 0x13, order-unlinks the leader, fires the on-screen view event,
 * takes an AI owner's travel gold into convoy.payout (+0x20; gold<40001 ->
 * 10000; else min(gold/4, 100000), deducted — the player's comes from op
 * 0x1e 0x539b50), and parks every member off-map at (30000,30000) status 0x13.
 */
void convoy_expedition_depart(ships_t *s, const ships_env_t *env, uint16_t cid,
                              uint32_t tick);

/* ---- the convoy pump (retail FUN_00506720's convoy walk; pm121) --------
 *
 * The status switch that composes convoy_move_step with the in-port convoy
 * lifecycle. The port-list and sea-list walks of FUN_00506720 are NOT here
 * yet; until they land, ships_convoy_pump() zeroes all four per-tick player
 * counters itself (retail zeroes them once at the pump's entry).
 */

/*
 * FUN_00519ba0 — is ship `id` fit to PUT TO SEA ("manned")? crew >= the
 * per-type minimum (ship_min_crew), at least one full idle day
 * (idle_age >= 0x100), not overloaded (load <= capacity), health >= 20%
 * of max when it owns a side-record, status outside the battle/held/wreck
 * bands (7, 9, 0xc-0xe, >= 0x11), and its town not frozen/blocked
 * (env->town_flags & 0x4000200). The ship_is_ready (lead) sibling.
 */
int ship_can_sail(const ships_t *s, const ships_env_t *env, uint16_t id);

/* FUN_00509030 — every ship on route stop `from` moves to `to`. */
void ships_route_rename(ships_t *s, uint16_t from, uint16_t to);

/* FUN_00518860 — the autotrade executor for a docked route ship (the walk's
 * status-0 row with flags136 bit0): drops dead stops, sails on when the stop
 * is another town, else repairs / trades here and departs for the next stop
 * worth it — or switches the route off with a notice. */
void ship_autotrade_step(ships_t *s, const ships_env_t *env, uint16_t id);
/* FUN_00503230 — a convoy on a trade route (the walk's route_continue) */
void convoy_route_continue(ships_t *s, const ships_env_t *env, uint16_t cid);

/*
 * FUN_00519c90 — finish docking: status 0, speed 0, depart_tick = tick,
 * the town in-transit ledgers reversed (env->town_ledger), counter 0;
 * a human-owned non-autotrade LONE ship posts arrival event 5.
 */
void ship_finish_dock(ships_t *s, const ships_env_t *env, uint16_t id,
                      uint32_t tick);

/*
 * FUN_00509f80 — pop ship `id` out of its convoy and re-place it by the
 * convoy's status (port list for the in-port band with the 2/3 countdown
 * remaps, sea list for 0xf, a re-elect for 0x12); the LEADER of a 2/3/0xf
 * convoy recursively releases every remaining member. No-op when the convoy
 * status is outside {0,1,2,3,4,5,0xf,0x12} (retail's outer switch).
 */
void convoy_release_member(ships_t *s, const ships_env_t *env, uint16_t id);

/*
 * FUN_0050a3d0 — free the convoy record: DESTROYS any remaining members
 * (ships_free — release them first if they are to survive), unlinks from
 * the active list, pushes onto free_convoys (unless already there),
 * status = 0xff.
 */
void convoy_free(ships_t *s, const ships_env_t *env, uint16_t cid);

/*
 * FUN_0050a580 — disband, with the convoy-captain freight settlement: a
 * merchant-owned MIXED convoy (flags bit1 clear) back at its destination
 * charges each foreign owner's group 10·((X·⌊√Σ max(cargo_value,100)⌋ + 99)
 * / 100) gold, X = ⌊√(20·dist(prev, town))⌋ (unsigned arithmetic), credits
 * the owner, posts chronicle kinds 0x32 / 0x31 and reputation; then frees.
 * prev == dest (no leg sailed) releases everyone like the not-at-dest case
 * (reputation for the foreign count, completed = 0). A moored (status 6) convoy is first unmoored (retail ABORTS if it
 * is missing from the town list). DEVIATION: the member-release loops
 * break if the head stops moving (retail would spin forever on a convoy
 * status FUN_00509f80 refuses to release).
 */
void convoy_disband(ships_t *s, const ships_env_t *env, uint16_t cid);

/*
 * FUN_00501eb0 — the departure gate (convoy case 2 at counter 0). Returns 1
 * when the convoy departs (members to status 2 with the in-transit ware
 * accounting, unready members dropped, resync, convoy status 2 counter 1);
 * 0 when it bounced: leader unfit -> everything back to status 0, or dest
 * town frozen -> status 1 with counter 0x100 (the one-day retry loop). Both
 * bounce paths ASSIGN the leader's dirty word = 0xa0 (retail 0x501f56 /
 * 0x502102 — a plain store, clobbering pending view bits).
 */
int convoy_depart_gate(ships_t *s, const ships_env_t *env, uint16_t cid,
                       uint32_t tick);

/* FUN_00503cf0 — every member's anim_rate = convoy.speed >> 1. */
void convoy_member_speeds(ships_t *s, uint16_t cid);

/*
 * FUN_00503930 — the battle-wait (status 9) member sync: members forced to
 * status 9 and decelerated to a stop over 0x20 ticks.
 */
void convoy_battle_walk(ships_t *s, const ships_env_t *env, uint16_t cid);

/*
 * FUN_00506720's convoy walk (the third list loop): reap dead convoys,
 * then per-status handling — see findings/ships-convoys.md "Convoy pump"
 * for the full table. `tick` is the live game tick (the pump runs AFTER
 * the tick increment, pm120); every32 is derived internally.
 * Zeroes the per-tick player counters itself; ships_tick() (which zeroes
 * once for all three walks) calls the internal walk directly.
 */
void ships_convoy_pump(ships_t *s, const ships_env_t *env, uint32_t tick);

/* ---- the ship walks + the composed per-tick step (pm122) ---------------- */

/*
 * FUN_00501680 — the convoy ctor: members = leader = `id`, flags = arg,
 * resync (derives status/towns/speed from the leader), payout 0, the
 * 0xff-region defaults (exp_dest0_x = 0xffff = no expedition destination,
 * side_handle = 0xffff), flags32 |= 0x4401.
 */
void convoy_init(ships_t *s, uint16_t cid, uint16_t id, uint16_t flags);

/*
 * FUN_005062f0 — wrap a lone ship into a fresh convoy linked at *anchor
 * (usually &ships_t.convoy_head; the sea-walk autoroute path uses a local
 * anchor and hands the convoy to the trade-route band). Grows the convoy
 * array by 0x20 (FUN_00509ae0) when the free list is dry. Returns the new
 * convoy id (retail communicates it via *anchor).
 */
uint16_t convoy_wrap(ships_t *s, uint16_t *anchor, uint16_t id);

/*
 * FUN_00509b90 — form a WAITING convoy around docked ship `id` (the AI
 * depart veto's "start a join-me convoy" path): requires a ready leader,
 * status < 2, a valid town and no convoy. mode 0 -> dest = `dest`,
 * counter = wait_days<<8 and ctor flags 0 (OPEN) when dest != cur (else 3);
 * mode != 0 -> counter 0, dest = cur, flags 3.
 */
void convoy_form(ships_t *s, uint16_t id, int mode, int16_t wait_days,
                 uint8_t dest);

/*
 * FUN_00516bc0 — departure prep: zero velocity, park the position on the
 * town's harbor point (fraction 0), plot a route to dest_town when none
 * exists (env->nav_plot; eta = tick + estimate), waypoint 0, avoid latch
 * cleared, anim_kind folded (&7 after -4; >7 -> 2).
 */
void ship_depart_prep(ships_t *s, const ships_env_t *env, uint16_t id,
                      uint32_t tick);

/*
 * FUN_005090e0 — LAUNCH (port-walk case 2 at counter 0x40): stamp
 * depart_tick, reweigh, depart-prep, status 0xf, town 0xff, the dest-town
 * in-transit adds (both ledgers AT the dest — the lone-ship variant),
 * order-splice at the sea anchor, merchant voyage stats (+ ship voyages/
 * load-factor), player view purge; a fleet owner goes to status 0x12.
 * The caller moves the ship from the port list to the sea list.
 */
void ship_launch(ships_t *s, const ships_env_t *env, uint16_t id,
                 uint32_t tick);

/*
 * FUN_00517170 — snap a port-list wreck onto its town's harbor point
 * (town, else prev_town, else dest_town, else town 0).
 */
void ship_wreck_snap(ships_t *s, const ships_env_t *env, uint16_t id);

/*
 * FUN_00519eb0 — the AI depart veto (port-walk case 0, after ai_think
 * chose status 2): JOIN an OPEN (flags bit1 clear) status-1 convoy with
 * matching town+dest (popping the ship from the port list via *cursor);
 * else, unless >10 open convoys are already waiting, FORM one
 * (convoy_form(id,0,5,dest)). Returns 1 when the ship left the port list
 * (the walk must not advance), 0 when it should sail alone (status 2).
 */
int ship_depart_veto(ships_t *s, const ships_env_t *env, uint16_t *cursor,
                     uint16_t id);

/*
 * FUN_00506720 — the complete SHIPS per-tick step: zero the player
 * counters, the tick-of-day-0x6f fleet daily (seam), the port-list walk,
 * the sea-list walk, the convoy walk and the every-8th-tick storm tick.
 * `tick` is the live game tick (already incremented, pm120).
 */
void ships_tick(ships_t *s, const ships_env_t *env, uint32_t tick);

#endif /* OPENMARE_SHIPS_H */
