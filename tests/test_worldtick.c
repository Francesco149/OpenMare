/*
 * test_worldtick.c — the M3 tick accumulator + catch-up loop (src/worldtick.c,
 * FUN_00546620 + FUN_00530e80).
 *
 * Pure logic: no fixtures, no I/O. The dispatch-shape expectations (which
 * tick fires which case, over a run of many ticks) were cross-checked
 * against an independent Python re-transcription of the raw decompile
 * (docs/decompiled/by-address/530e80.c) rather than hand-counted alone —
 * 256 iterations of an 8-way stagger is easy to miscount by hand. Mirrors
 * test_worldcam.c's EXPECT/main shape; runs under ASan/UBSan like the rest
 * of the host suite.
 */
#include <stdio.h>
#include <string.h>

#include "worldtick.h"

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

/* ── hook instrumentation ── */

typedef struct {
    int cnt_005310d0, cnt_005315c0, cnt_0054de90, cnt_00535450;
    int cnt_004f7bb0, cnt_0051ba10, cnt_0052d7d0, cnt_006349f0;
    int cnt_00506720, cnt_004d85c0, cnt_00613da0, cnt_006127c0, cnt_00633a90;
    int      last_is_new_week;
    uint32_t last_00535450_tick;
    uint32_t last_004f7bb0_bucket;
    uint16_t last_0051ba10_clockword;
    uint32_t last_00506720_tick;
    uint32_t last_004d85c0_tick;
    int      last_006127c0_param;
    uint32_t last_00633a90_index;
    uint32_t last_0052d7d0_bucket8;
    uint32_t last_006349f0_bucket8;
} hook_state_t;

static hook_state_t H;

static void h_005310d0(void) { H.cnt_005310d0++; }
static void h_005315c0(int is_new_week) { H.cnt_005315c0++; H.last_is_new_week = is_new_week; }
static void h_0054de90(void) { H.cnt_0054de90++; }
static void h_00535450(uint32_t tick) { H.cnt_00535450++; H.last_00535450_tick = tick; }
static void h_004f7bb0(uint32_t bucket) { H.cnt_004f7bb0++; H.last_004f7bb0_bucket = bucket; }
static void h_0051ba10(uint16_t cw) { H.cnt_0051ba10++; H.last_0051ba10_clockword = cw; }
static void h_0052d7d0(uint32_t bucket8) { H.cnt_0052d7d0++; H.last_0052d7d0_bucket8 = bucket8; }
static void h_006349f0(uint32_t bucket8) { H.cnt_006349f0++; H.last_006349f0_bucket8 = bucket8; }
static void h_00506720(uint32_t tick) { H.cnt_00506720++; H.last_00506720_tick = tick; }
static void h_004d85c0(uint32_t tick) { H.cnt_004d85c0++; H.last_004d85c0_tick = tick; }
static void h_00613da0(void) { H.cnt_00613da0++; }
static void h_006127c0(int param) { H.cnt_006127c0++; H.last_006127c0_param = param; }
static void h_00633a90(uint32_t idx) { H.cnt_00633a90++; H.last_00633a90_index = idx; }

static const worldtick_hooks_t ALL_HOOKS = {
    h_005310d0, h_005315c0, h_0054de90, h_00535450,
    h_004f7bb0, h_0051ba10, h_0052d7d0, h_006349f0,
    h_00506720, h_004d85c0, h_00613da0, h_006127c0, h_00633a90,
};

static void reset_hooks(void) { memset(&H, 0, sizeof H); }

/* ── init helpers ── */

static void test_init_defaults(void)
{
    gameworld_t gw;
    static_operations_t ops;

    gameworld_init(&gw);
    EXPECT(gw.tick == 0 && gw.merchant_count == 0 && gw.town_count == 0 &&
           gw.offices_count == 0 && gw.cooldown == 0 && gw.merchants == NULL &&
           gw.towns == NULL && gw.offices == NULL, "gameworld_init zeroes");

    static_operations_init(&ops);
    EXPECT(ops.ms_per_tick_mode0 == 468, "mode0 seed: got %u", ops.ms_per_tick_mode0);
    EXPECT(ops.ms_per_tick_mode1 == 2, "mode1 seed: got %u", ops.ms_per_tick_mode1);
    EXPECT(ops.ticking_enabled == 0, "ticking starts disabled (retail: pre-game)");
    EXPECT(ops.speed_mode == 0 && ops.one_day_mode == 0 && ops.op_in_flight == 0,
           "ops other fields start zero");
}

/* GAMEWORLD_NEWGAME_TICK (docs/findings/game-world-tick.md §"The new-game
 * epoch, RESOLVED"): STARTJAHR's default 1345 * TICKS_PER_YEAR + day-of-year
 * 192 * TICKS_PER_DAY + a same-day remainder of 6, matching the live-
 * captured GAME_WORLD.tick exactly (runs/m3-tick-watch2/watch.jsonl). */
static void test_init_new_game_seeds_epoch(void)
{
    gameworld_t gw;

    gameworld_init_new_game(&gw);
    EXPECT(gw.tick == GAMEWORLD_NEWGAME_TICK,
           "new-game tick seed: got %u", gw.tick);
    EXPECT(gw.tick == 1345u * 93440u + 192u * 256u + 6u,
           "epoch decomposes as year 1345 / day-of-year 192: got %u", gw.tick);
    EXPECT(gw.merchant_count == 0 && gw.town_count == 0 && gw.offices_count == 0 &&
           gw.merchants == NULL && gw.towns == NULL && gw.offices == NULL,
           "new-game seed leaves the rest zeroed (no subsystem owns them yet)");
}

/* ── gameworld_date_from_tick (FUN_005310d0) ──
 * Expected (year, month, day) triples hand-derived against the retail
 * cumulative-month-days table {0,31,59,90,120,151,181,212,243,273,304,
 * 334,365} (docs/findings/game-world-tick.md §"FUN_005310d0"). */

static void test_date_new_game_epoch(void)
{
    /* The live-confirmed ground truth: GAME_WORLD's packed clock read
     * exactly "12 July 1345" at this tick (runs/m3-tick-watch2/watch.jsonl),
     * independently matching a separate session's UI screenshot text. */
    gameworld_date_t d = gameworld_date_from_tick(GAMEWORLD_NEWGAME_TICK);
    EXPECT(d.year == 1345 && d.month == 6 && d.day == 12,
           "new-game date: got %u-%u-%u want 1345-6-12", d.year, d.month, d.day);
}

static void test_date_year_boundaries(void)
{
    /* day_of_year=0 -> Jan 1; day_of_year=364 -> Dec 31 (365-day year, no
     * leap years -- GAMEWORLD_TICKS_PER_YEAR is exactly 365*256). */
    gameworld_date_t jan1 = gameworld_date_from_tick(7u * GAMEWORLD_TICKS_PER_YEAR);
    EXPECT(jan1.year == 7 && jan1.month == 0 && jan1.day == 1,
           "day-of-year 0: got %u-%u-%u want 7-0-1", jan1.year, jan1.month, jan1.day);

    gameworld_date_t dec31 = gameworld_date_from_tick(
        7u * GAMEWORLD_TICKS_PER_YEAR + 364u * GAMEWORLD_TICKS_PER_DAY);
    EXPECT(dec31.year == 7 && dec31.month == 11 && dec31.day == 31,
           "day-of-year 364: got %u-%u-%u want 7-11-31",
           dec31.year, dec31.month, dec31.day);
}

static void test_date_month_boundary(void)
{
    /* January has 31 days (day-of-year 0..30); Feb 1 is day-of-year 31 --
     * the exact off-by-one the cumulative-table walk has to get right. */
    gameworld_date_t jan31 = gameworld_date_from_tick(30u * GAMEWORLD_TICKS_PER_DAY);
    EXPECT(jan31.month == 0 && jan31.day == 31,
           "day-of-year 30: got month=%u day=%u want month=0 day=31",
           jan31.month, jan31.day);

    gameworld_date_t feb1 = gameworld_date_from_tick(31u * GAMEWORLD_TICKS_PER_DAY);
    EXPECT(feb1.month == 1 && feb1.day == 1,
           "day-of-year 31: got month=%u day=%u want month=1 day=1",
           feb1.month, feb1.day);
}

static void test_date_ignores_sub_day_bits(void)
{
    /* The low 8 bits of tick are time-of-day, not date -- any two ticks in
     * the same day (tick>>8 equal) must produce the identical date. */
    gameworld_date_t a = gameworld_date_from_tick(GAMEWORLD_NEWGAME_TICK);
    gameworld_date_t b = gameworld_date_from_tick(
        (GAMEWORLD_NEWGAME_TICK & ~0xffu) | 0xffu);
    EXPECT(a.year == b.year && a.month == b.month && a.day == b.day,
           "sub-day bits don't affect the date");
}

/* ── worldtick_accumulate (FUN_00546620) ── */

static void test_accumulate_disabled(void)
{
    static_operations_t ops;
    static_operations_init(&ops);   /* ticking_enabled = 0 */
    uint32_t target = 0xdeadbeef;
    int gate = 0xdeadbeef;

    int r = worldtick_accumulate(&ops, 1000, 999999, &target, &gate);
    EXPECT(r == 0, "disabled ticking never enqueues");
}

static void test_accumulate_one_day_mode(void)
{
    static_operations_t ops;
    static_operations_init(&ops);
    ops.ticking_enabled = 1;
    ops.one_day_mode = 1;

    uint32_t target = 0;
    int gate = 0;
    int r = worldtick_accumulate(&ops, 1000, 55555, &target, &gate);
    EXPECT(r == 1, "one-day mode enqueues");
    EXPECT(target == 1000 + GAMEWORLD_TICKS_PER_DAY,
           "one-day target: got %u want %u", target, 1000 + GAMEWORLD_TICKS_PER_DAY);
    EXPECT(gate == 1, "one-day gate: got %d want 1", gate);
    EXPECT(ops.op_in_flight == 1, "one-day sets in-flight");

    /* second call while still in flight: no re-enqueue */
    target = 0xdeadbeef; gate = 0xdeadbeef;
    r = worldtick_accumulate(&ops, 1000, 66666, &target, &gate);
    EXPECT(r == 0, "one-day mode blocked while in flight");
}

static void test_accumulate_normal_basic(void)
{
    static_operations_t ops;
    static_operations_init(&ops);
    ops.ticking_enabled = 1;
    ops.speed_mode = 0;
    ops.ms_per_tick_mode0 = 100;
    ops.checkpoint_ms = 1000;

    uint32_t target = 0;
    int gate = -1;
    /* elapsed = 350; ticks_due = 3 (350/100), remainder = 50 */
    int r = worldtick_accumulate(&ops, 5000, 1350, &target, &gate);
    EXPECT(r == 1, "normal mode enqueues when ticks are due");
    EXPECT(target == 5003, "normal target: got %u want 5003", target);
    EXPECT(gate == 0, "normal gate: got %d want 0", gate);
    EXPECT(ops.checkpoint_ms == 1300, "checkpoint carries remainder: got %u want 1300",
           ops.checkpoint_ms);
    EXPECT(ops.op_in_flight == 1, "normal enqueue sets in-flight");
}

static void test_accumulate_zero_elapsed_still_updates_checkpoint(void)
{
    static_operations_t ops;
    static_operations_init(&ops);
    ops.ticking_enabled = 1;
    ops.ms_per_tick_mode0 = 100;
    ops.checkpoint_ms = 2000;

    uint32_t target = 0;
    int gate = 0;
    int r = worldtick_accumulate(&ops, 42, 2000, &target, &gate);
    EXPECT(r == 0, "zero elapsed never enqueues");
    EXPECT(ops.checkpoint_ms == 2000, "checkpoint still recomputed (no-op here): got %u",
           ops.checkpoint_ms);
    EXPECT(ops.op_in_flight == 0, "no enqueue means no in-flight");
}

static void test_accumulate_cap_mode0(void)
{
    static_operations_t ops;
    static_operations_init(&ops);
    ops.ticking_enabled = 1;
    ops.speed_mode = 0;
    ops.ms_per_tick_mode0 = 10;
    ops.checkpoint_ms = 0;

    /* elapsed=1005, raw ticks=100 (>cap 8), remainder=5 */
    uint32_t target = 0;
    int gate = -1;
    int r = worldtick_accumulate(&ops, 0, 1005, &target, &gate);
    EXPECT(r == 1, "cap test enqueues");
    EXPECT(target == WORLDTICK_MODE0_CAP, "mode0 cap: got %u want %u",
           target, WORLDTICK_MODE0_CAP);
    EXPECT(ops.checkpoint_ms == 1000, "mode0 cap checkpoint: got %u want 1000",
           ops.checkpoint_ms);
}

static void test_accumulate_cap_mode1(void)
{
    static_operations_t ops;
    static_operations_init(&ops);
    ops.ticking_enabled = 1;
    ops.speed_mode = 1;
    ops.ms_per_tick_mode1 = 1;
    ops.checkpoint_ms = 0;

    /* elapsed=1000, raw ticks=1000 (>cap 256), remainder=0 */
    uint32_t target = 0;
    int gate = -1;
    int r = worldtick_accumulate(&ops, 0, 1000, &target, &gate);
    EXPECT(r == 1, "mode1 cap test enqueues");
    EXPECT(target == WORLDTICK_MODE1_CAP, "mode1 cap: got %u want %u",
           target, WORLDTICK_MODE1_CAP);
}

static void test_accumulate_mode_other_fixed(void)
{
    static_operations_t ops;
    static_operations_init(&ops);
    ops.ticking_enabled = 1;
    ops.speed_mode = 5;   /* anything other than 0/1 */
    ops.checkpoint_ms = 0;

    /* elapsed=10000; ms_per_tick=0xd2f=3375; raw=2 (6750<=10000<10125); remainder=3250 */
    uint32_t target = 0;
    int gate = -1;
    int r = worldtick_accumulate(&ops, 7000, 10000, &target, &gate);
    EXPECT(r == 1, "fixed-mode test enqueues");
    EXPECT(target == 7001, "fixed-mode capped to 1 tick: got %u want 7001", target);
    EXPECT(ops.checkpoint_ms == 6750, "fixed-mode checkpoint: got %u want 6750",
           ops.checkpoint_ms);
}

static void test_accumulate_in_flight_blocks_whole_block(void)
{
    static_operations_t ops;
    static_operations_init(&ops);
    ops.ticking_enabled = 1;
    ops.op_in_flight = 1;
    ops.checkpoint_ms = 500;

    uint32_t target = 0xdeadbeef;
    int gate = 0xdeadbeef;
    /* now_ms far in the future would normally yield a huge ticks_due */
    int r = worldtick_accumulate(&ops, 0, 999999, &target, &gate);
    EXPECT(r == 0, "in-flight blocks the whole accumulate block");
    EXPECT(ops.checkpoint_ms == 500, "checkpoint untouched while in-flight: got %u",
           ops.checkpoint_ms);
}

/* ── worldtick_advance (FUN_00530e80) ── */

static void test_advance_gating_and_case4(void)
{
    /* merchant_count=0, town_count=0: every case gated by them is blocked. case 4's
     * bound is the fixed literal 15, independent of both fields, so it still
     * fires once at tick 4 — cross-checked against an independent Python
     * transcription of the dispatch, not hand-counted alone. */
    gameworld_t gw;
    gameworld_init(&gw);

    reset_hooks();
    worldtick_advance(&gw, 10, 0, NULL, &ALL_HOOKS);

    EXPECT(gw.tick == 10, "advance reaches target: got %u", gw.tick);
    EXPECT(H.cnt_0052d7d0 == 1, "case4 fires once despite merchant_count=town_count=0: got %d",
           H.cnt_0052d7d0);
    EXPECT(H.cnt_005310d0 == 0 && H.cnt_004f7bb0 == 0 && H.cnt_0051ba10 == 0 &&
           H.cnt_006349f0 == 0, "merchant_count/town_count-gated cases stay blocked");
    EXPECT(H.cnt_00506720 == 10 && H.cnt_004d85c0 == 10 && H.cnt_00613da0 == 10 &&
           H.cnt_006127c0 == 10, "unconditional hooks fire once per tick: got %d/%d/%d/%d",
           H.cnt_00506720, H.cnt_004d85c0, H.cnt_00613da0, H.cnt_006127c0);
    EXPECT(H.last_006127c0_param == 1, "Class11-tick hook param is always 1");
    EXPECT(H.cnt_00633a90 == 0, "no entity loop when town_count=0");
}

static void test_advance_full_dispatch_256_ticks(void)
{
    /* merchant_count=100, town_count=64: large enough that no case-1/3/6/7 call is
     * ever gated by them in one 256-tick day (max bucket value is 63) — turns
     * this into a pure occurrence-by-residue-class count, independently
     * cross-checked (see file header). */
    gameworld_t gw;
    gameworld_init(&gw);
    gw.merchant_count      = 100;
    gw.town_count   = 64;
    gw.cooldown     = 1;
    gw.clockword    = 0x1234;

    reset_hooks();
    worldtick_advance(&gw, 256, 0, NULL, &ALL_HOOKS);

    EXPECT(gw.tick == 256, "reaches day boundary: got %u", gw.tick);
    EXPECT(gw.cooldown == 0, "cooldown decrements once at the day boundary");

    EXPECT(H.cnt_005310d0 == 1 && H.cnt_005315c0 == 1 && H.cnt_0054de90 == 1 &&
           H.cnt_00535450 == 1, "day-boundary hooks fire exactly once");
    EXPECT(H.last_is_new_week == 0, "tick 256 is not a week boundary (256%%1792 != 0)");
    EXPECT(H.last_00535450_tick == 256, "day hook sees the boundary tick");

    EXPECT(H.cnt_004f7bb0 == 64, "case1(32)+case6(32) share fn_004f7bb0: got %d",
           H.cnt_004f7bb0);
    EXPECT(H.cnt_0051ba10 == 64, "case3(32)+case7(32) share fn_0051ba10: got %d",
           H.cnt_0051ba10);
    EXPECT(H.cnt_006349f0 == 32, "case7-only hook: got %d", H.cnt_006349f0);
    EXPECT(H.last_006349f0_bucket8 == 31, "last case7 hit is bucket8=31 (tick 255): got %u",
           H.last_006349f0_bucket8);
    EXPECT(H.cnt_0052d7d0 == 15, "case4 fires while bucket8<15 (ticks 4..116 step 8): got %d",
           H.cnt_0052d7d0);
    EXPECT(H.last_0052d7d0_bucket8 == 14, "last case4 hit is bucket8=14 (tick 116): got %u",
           H.last_0052d7d0_bucket8);
    EXPECT(H.last_0051ba10_clockword == 0x1234, "clockword low16 passed through: got 0x%x",
           H.last_0051ba10_clockword);

    EXPECT(H.cnt_00506720 == 256 && H.cnt_004d85c0 == 256 && H.cnt_00613da0 == 256 &&
           H.cnt_006127c0 == 256, "unconditional hooks fire once per tick (256)");
    EXPECT(H.cnt_00633a90 == 64 * 256, "entity loop fires town_count per tick: got %d want %d",
           H.cnt_00633a90, 64 * 256);
    EXPECT(H.last_00633a90_index == 63, "entity indices are 0..town_count-1: got %u",
           H.last_00633a90_index);
}

static void test_advance_week_boundary(void)
{
    gameworld_t gw;
    gameworld_init(&gw);

    reset_hooks();
    worldtick_advance(&gw, GAMEWORLD_TICKS_PER_WEEK, 0, NULL, &ALL_HOOKS);

    EXPECT(gw.tick == GAMEWORLD_TICKS_PER_WEEK, "reaches week boundary");
    EXPECT(H.cnt_005310d0 == 7, "one day-hook per day across a week: got %d", H.cnt_005310d0);
    EXPECT(H.last_is_new_week == 1, "tick 1792 IS a week boundary (1792%%1792==0)");
}

static void test_advance_cooldown_stops_at_zero(void)
{
    gameworld_t gw;
    gameworld_init(&gw);
    gw.cooldown = 0;

    worldtick_advance(&gw, 256, 0, NULL, NULL);
    EXPECT(gw.cooldown == 0, "cooldown already at 0 never underflows: got %u", gw.cooldown);
}

static void test_advance_gate_abort_skips_clamp(void)
{
    gameworld_t gw;
    gameworld_init(&gw);
    gw.merchant_count = 1;
    uint8_t buf[GAMEWORLD_MERCHANT_STRIDE];
    memset(buf, 0, sizeof buf);
    *(int32_t *)buf = 1000000000;   /* above the ceiling */
    gw.merchants = buf;

    static_operations_t ops;
    static_operations_init(&ops);
    ops.speed_mode = 5;   /* live mode differs from the gate below */

    reset_hooks();
    worldtick_advance(&gw, 10, /*gate=*/7, &ops, &ALL_HOOKS);

    EXPECT(gw.tick == 0, "gate mismatch aborts before the first tick: got %u", gw.tick);
    EXPECT(H.cnt_00506720 == 0, "no per-tick work happens on an immediate abort");
    EXPECT(*(int32_t *)buf == 1000000000, "abort path skips the treasury clamp (quirk #59)");
}

static void test_advance_gate_match_runs_and_clamps(void)
{
    gameworld_t gw;
    gameworld_init(&gw);
    gw.merchant_count = 3;
    uint8_t buf[3 * GAMEWORLD_MERCHANT_STRIDE];
    memset(buf, 0, sizeof buf);
    int32_t *rec0 = (int32_t *)(buf + 0 * GAMEWORLD_MERCHANT_STRIDE);
    int32_t *rec1 = (int32_t *)(buf + 1 * GAMEWORLD_MERCHANT_STRIDE);
    int32_t *rec2 = (int32_t *)(buf + 2 * GAMEWORLD_MERCHANT_STRIDE);
    *rec0 = 500;              /* below ceiling: untouched */
    *rec1 = 1000000000;       /* above ceiling: clamped */
    *rec2 = 999999999;        /* exactly at ceiling: untouched (condition is strict >) */
    gw.merchants = buf;

    static_operations_t ops;
    static_operations_init(&ops);
    ops.speed_mode = 3;

    worldtick_advance(&gw, 5, /*gate=*/3, &ops, NULL);

    EXPECT(gw.tick == 5, "gate match runs to target: got %u", gw.tick);
    EXPECT(*rec0 == 500, "below-ceiling record untouched: got %d", *rec0);
    EXPECT(*rec1 == 999999999, "above-ceiling record clamped: got %d", *rec1);
    EXPECT(*rec2 == 999999999, "at-ceiling record untouched (strict >): got %d", *rec2);
}

static void test_advance_no_gate_needs_no_ops(void)
{
    /* gate==0 must never dereference `ops` — pass NULL and expect no crash
     * (relied on by worldtick_step's normal-speed path). */
    gameworld_t gw;
    gameworld_init(&gw);

    worldtick_advance(&gw, 3, /*gate=*/0, NULL, NULL);
    EXPECT(gw.tick == 3, "gate=0 with ops=NULL still runs: got %u", gw.tick);
}

/* ── worldtick_step (composes accumulate + advance) ── */

static void test_step_disabled(void)
{
    gameworld_t gw;
    static_operations_t ops;
    gameworld_init(&gw);
    static_operations_init(&ops);   /* ticking_enabled = 0 */

    uint32_t advanced = worldtick_step(&gw, &ops, NULL, 123456);
    EXPECT(advanced == 0, "disabled ticking steps nothing");
    EXPECT(gw.tick == 0, "tick stays put when disabled");
}

static void test_step_normal(void)
{
    gameworld_t gw;
    static_operations_t ops;
    gameworld_init(&gw);
    static_operations_init(&ops);
    ops.ticking_enabled = 1;
    ops.ms_per_tick_mode0 = 100;
    ops.checkpoint_ms = 0;

    uint32_t advanced = worldtick_step(&gw, &ops, NULL, 350);
    EXPECT(advanced == 3, "step advances the due ticks: got %u", advanced);
    EXPECT(gw.tick == 3, "gw.tick reflects the step: got %u", gw.tick);
    EXPECT(ops.checkpoint_ms == 300, "remainder carried by the step: got %u", ops.checkpoint_ms);
    EXPECT(ops.op_in_flight == 0, "step clears in-flight after dispatch");
}

static void test_step_one_day_mode_matched_speed(void)
{
    /* Presumed real usage: the "jump one day" flag fires alongside speed
     * mode 1 (the fast-forward speed) — gate=1 then matches the live speed
     * mode throughout, so the run completes uninterrupted. */
    gameworld_t gw;
    static_operations_t ops;
    gameworld_init(&gw);
    gw.tick = 1000;
    static_operations_init(&ops);
    ops.ticking_enabled = 1;
    ops.one_day_mode = 1;
    ops.speed_mode = 1;

    uint32_t advanced = worldtick_step(&gw, &ops, NULL, 0);
    EXPECT(advanced == GAMEWORLD_TICKS_PER_DAY, "one-day step advances a full day: got %u",
           advanced);
    EXPECT(gw.tick == 1000 + GAMEWORLD_TICKS_PER_DAY, "gw.tick after one-day step: got %u",
           gw.tick);
    EXPECT(ops.op_in_flight == 0, "one-day step clears in-flight after dispatch");
}

static void test_step_one_day_mode_cancelled(void)
{
    /* If the live speed mode ISN'T the one the one-day jump requested, the
     * catch-up run self-aborts on its very first tick (gate mismatch) even
     * though accumulate reported a catch-up was due — a genuinely surprising
     * (but faithful) interaction between the two ported functions. */
    gameworld_t gw;
    static_operations_t ops;
    gameworld_init(&gw);
    gw.tick = 1000;
    static_operations_init(&ops);
    ops.ticking_enabled = 1;
    ops.one_day_mode = 1;
    ops.speed_mode = 0;   /* mismatched vs. the gate=1 the one-day enqueue requests */

    uint32_t advanced = worldtick_step(&gw, &ops, NULL, 0);
    EXPECT(advanced == 0, "mismatched speed mode cancels the one-day jump: got %u", advanced);
    EXPECT(gw.tick == 1000, "gw.tick unchanged by the cancelled jump: got %u", gw.tick);
    EXPECT(ops.op_in_flight == 0, "in-flight still clears even on a cancelled run");
}

int main(void)
{
    test_init_defaults();
    test_init_new_game_seeds_epoch();

    test_date_new_game_epoch();
    test_date_year_boundaries();
    test_date_month_boundary();
    test_date_ignores_sub_day_bits();

    test_accumulate_disabled();
    test_accumulate_one_day_mode();
    test_accumulate_normal_basic();
    test_accumulate_zero_elapsed_still_updates_checkpoint();
    test_accumulate_cap_mode0();
    test_accumulate_cap_mode1();
    test_accumulate_mode_other_fixed();
    test_accumulate_in_flight_blocks_whole_block();

    test_advance_gating_and_case4();
    test_advance_full_dispatch_256_ticks();
    test_advance_week_boundary();
    test_advance_cooldown_stops_at_zero();
    test_advance_gate_abort_skips_clamp();
    test_advance_gate_match_runs_and_clamps();
    test_advance_no_gate_needs_no_ops();

    test_step_disabled();
    test_step_normal();
    test_step_one_day_mode_matched_speed();
    test_step_one_day_mode_cancelled();

    if (failures) {
        fprintf(stderr, "test_worldtick: %d/%d checks FAILED\n", failures, total);
        return 1;
    }
    printf("test_worldtick: all %d checks passed\n", total);
    return 0;
}
