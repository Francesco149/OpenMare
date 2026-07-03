/*
 * worldtick.h — the M3 game-world simulation tick: GAME_WORLD/STATIC_
 * OPERATIONS as fixed-layout structs, the real-time->tick accumulator
 * (FUN_00546620 @ 0x546620), and the tick catch-up loop (FUN_00530e80
 * @ 0x530e80).
 *
 * Full mechanism + byte-level disassembly + live-retail-confirmed pacing:
 * docs/findings/game-world-tick.md. Engine quirks #57 (the dispatch chain),
 * #58 (the accumulator), #59 (this session's byte-level extras + a doc
 * correction), #60 (the new-game epoch), #61 (the merchant-array field ID).
 * Ghidra decompiles: docs/decompiled/by-address/{530e80, 546620}.c.
 *
 * Faithful boundary — what is HERE vs what is deliberately NOT:
 *
 *   HERE (pure, host-tested):
 *     - GAME_WORLD's tick-relevant fields (gameworld_t) and STATIC_
 *       OPERATIONS's accumulator-relevant fields (static_operations_t);
 *     - worldtick_accumulate(): FUN_00546620's elapsed_ms -> ticks_due
 *       conversion, both speed modes + the fixed third mode, remainder
 *       carry, per-mode catch-up cap, and the one-day one-shot mode;
 *     - worldtick_advance(): FUN_00530e80's catch-up loop verbatim — the
 *       8-way per-tick stagger dispatch, the day/week boundary calls, the
 *       five unconditional every-tick calls, the per-entity loop, and the
 *       exit-time treasury clamp pass;
 *     - worldtick_step(): composes the two into one per-frame call.
 *
 *   NOT here (out of scope for M3's tick — see quirk #59):
 *     - The generic Operation queue (FUN_00546870, 23 call sites, and its
 *       enqueue helper FUN_0054aa70/INSERT_INTO_PENDING_OPERATIONS). Retail
 *       enqueues a 5-word 0xC4 record and dispatches it through a shared
 *       pump; pm77 confirmed that round trip is synchronous within one
 *       frame, so this port calls worldtick_advance() directly from
 *       worldtick_step() instead of replicating the queue. Revisit only if
 *       the multiplayer milestone needs the general Operation-sync
 *       mechanism (the queue is also how ship-docked/convoy-docked/repair-
 *       complete notifications ride, per p3-lib).
 *     - The 0xC2 "AUTO" timeout/heartbeat side effect FUN_00546620 also
 *       fires (gated on STATIC_OPERATIONS+0x940/+0x944/+0x56/bit 0x10 of
 *       +0x0, and excluded when speed_mode==2), and the FUN_00612db0/
 *       FUN_00535740 calls bracketing the whole function. Orthogonal to
 *       ticking — quirk #59.
 *     - STATIC_OPERATIONS+0x56 itself: a retail Operation-queue depth/
 *       capacity counter (gates the 0xC4 enqueue at <0x34 in one-day mode,
 *       <0x33 in continuous mode — likely two different headroom
 *       reservations against one shared bounded array). Meaningless once
 *       the queue itself isn't ported: this port's "enqueue" is a direct
 *       call, which can't overflow a retail-internal fixed array, so it
 *       always succeeds. Not modeled.
 *     - STATIC_OPERATIONS+0x2c (FUN_00546870's `in_ECX[0xb]==0` gate —
 *       "0 = local authority, nonzero = network replica"): this port is
 *       single-player only for now, always local authority. Not modeled;
 *       revisit at the multiplayer milestone.
 *
 * Field provenance (retail `this` offsets):
 *
 *   GAME_WORLD @ 0x006DE4A0 (fixed address, not heap+vtable — quirk #57):
 *     +0x0    (u32 "clock" per the live-watch capture; NOT read by
 *              FUN_00530e80 at all — not modeled here, no known behavior)
 *     +0x4    clockword  day-of-year-like field; only its low u16 is read
 *                        by the catch-up loop (case 3/7 param)
 *     +0x8    offices_count  u16; confirmed quirk #63 — exact match vs
 *                        p3-lib's `get_offices_count()`. Terminator
 *                        sentinel for the per-town office linked list
 *                        `FUN_005315c0` walks (see +0x74); not modeled as
 *                        a dispatch bound here, no office subsystem exists
 *     +0xa    merchant_count  u16; dispatch bound for stagger case 1/6 AND
 *                        the treasury-clamp record count — same field,
 *                        reused (quirk #61: confirmed as the merchant
 *                        count, not a generic "count_a" — see +0x78)
 *     +0x10   town_count  u32; dispatch bound for case 3/7 AND the
 *                        per-tick entity-loop bound/count. Renamed from
 *                        "entity_count" (quirk #63): confirmed exactly
 *                        against p3-lib's `get_towns_count()` (typed u16
 *                        there; this port keeps the full u32 read width
 *                        the disassembly actually uses) AND, independently,
 *                        against `FUN_005315c0`'s own +0x68 array walk
 *                        (below) — both agree it's the town count, not a
 *                        generic entity count
 *     +0x14   tick       u32; the live sim clock. TICKS_PER_DAY=256,
 *                        TICKS_PER_WEEK=1792 (both p3-lib cross-referenced)
 *     +0x18   (40-entry inline `TownId` array — p3-lib's
 *              `get_raw_town_ids()`; NOT a pointer. Resolves the old
 *              "+0x18 offices/towns?" ambiguity flagged in
 *              findings/game-world-tick.md. Not modeled, no consumer yet)
 *     +0x68   towns      pointer to the towns array, stride 0x9f8
 *                        (`GAMEWORLD_TOWN_STRIDE`); confirmed quirk #63
 *                        two independent ways — p3-lib's `get_town()`
 *                        (`towns_address + index*TOWN_SIZE`, TOWN_SIZE ==
 *                        0x9f8 exactly) AND findings/save-load.md's
 *                        already-documented `DAT_006de508` (same stride),
 *                        which is exactly `0x006DE4A0+0x68`
 *     +0x74   offices    pointer to the offices array, stride 0x44c
 *                        (`GAMEWORLD_OFFICE_STRIDE`); confirmed quirk #63
 *                        — p3-lib's `get_office()` (`base + index*
 *                        OFFICE_SIZE`, OFFICE_SIZE == 0x44c exactly)
 *     +0x78   merchants  pointer to the merchants array, stride 0x650;
 *                        confirmed quirk #61 — `FUN_005303c0(i)` (the
 *                        accessor `FUN_0054de90`'s daily merchant walk
 *                        uses) is `i*0x650 + *(this+0x78)` verbatim, and
 *                        0x650 == p3-lib's `MERCHANT_SIZE` /
 *                        `get_merchant()`'s own `i*MERCHANT_SIZE +
 *                        self.get(0x78)` — same offset, same stride,
 *                        independently named. First dword of each record
 *                        clamped to 999,999,999 in the exit-time pass
 *                        (presumably a per-merchant cash/treasury ceiling,
 *                        not independently confirmed by p3-lib); no
 *                        subsystem populates this array yet, so it
 *                        defaults NULL/inert)
 *     +0x8b   cooldown   u8; decremented while nonzero, once per day
 *                        boundary (tick%256==0)
 *     +0xe8   (sub-object `this` for FUN_00535450 — not modeled; see
 *              worldtick_hooks_t)
 *
 *   STATIC_OPERATIONS @ 0x006DF2F0 (fixed address; = p3-lib's
 *   STATIC_OPERATIONS_ADDRESS, cross-referenced quirk #58):
 *     +0x8d4  ms_per_tick_mode0  u32; live-confirmed constant 468 ms/tick
 *     +0x8d8  ms_per_tick_mode1  u32; live-confirmed 2 ms/tick in-game,
 *                        25 ms/tick pre-game (reconfigured elsewhere)
 *     +0x914  ticking_enabled  i32 bool; 0 pre-game, flips to 1 exactly at
 *                        the INGAME frame
 *     +0x928  one_day_mode  i32 bool; 1 = "jump one day" one-shot mode
 *                        (which UI control sets this: unconfirmed)
 *     +0x92c  speed_mode  i32; 0/1/else. ALSO `DAT_006dfc1c`, the gate
 *                        FUN_00530e80's param_2 compares against live each
 *                        iteration (0x6df2f0+0x92c == 0x6dfc1c exactly)
 *     +0x938  checkpoint_ms  u32; last-consumed real-time checkpoint (the
 *                        remainder-carry state)
 *     +0x93c  op_in_flight  u8 bool; true while an enqueued 0xC4 hasn't
 *                        dispatched yet. pm77: never observed nonzero
 *                        live — same-frame synchronous in retail. This
 *                        port's worldtick_step() mirrors that lifecycle
 *                        (set, dispatch, clear, all in one call).
 */
#ifndef OPENMARE_WORLDTICK_H
#define OPENMARE_WORLDTICK_H

#include <stddef.h>
#include <stdint.h>

#define GAMEWORLD_TICKS_PER_DAY   0x100u    /* 256; tick&0xff==0 boundary (p3-lib TICKS_PER_DAY) */
#define GAMEWORLD_TICKS_PER_WEEK  0x700u    /* 1792 = 7*256; tick%0x700==0 boundary */
#define GAMEWORLD_TICKS_PER_YEAR  0x16d00u  /* 93440 = 365*256 (p3-lib TICKS_PER_YEAR); the
                                              * calendar has no leap years -- every year is
                                              * exactly 365 days (FUN_005310d0, quirk #61-adjacent) */
#define GAMEWORLD_MERCHANT_STRIDE 0x650u    /* byte stride of the +0x78 merchants array; ==
                                              * p3-lib's MERCHANT_SIZE (quirk #61) */
#define GAMEWORLD_TOWN_STRIDE     0x9f8u    /* byte stride of the +0x68 towns array; ==
                                              * p3-lib's TOWN_SIZE, and independently ==
                                              * findings/save-load.md's DAT_006de508 stride
                                              * (quirk #63) */
#define GAMEWORLD_OFFICE_STRIDE   0x44cu    /* byte stride of the +0x74 offices array; ==
                                              * p3-lib's OFFICE_SIZE (quirk #63) */

#define WORLDTICK_MODE0_CAP       8u      /* speed_mode==0 catch-up cap, ticks/call */
#define WORLDTICK_MODE1_CAP       256u    /* speed_mode==1 catch-up cap (= one day/call) */
#define WORLDTICK_MODE_OTHER_MS   0xd2fu  /* speed_mode>=2: fixed 3375 ms/tick */
#define WORLDTICK_MODE_OTHER_CAP  1u

/*
 * GAME_WORLD — see the field-provenance block above. Only the fields
 * FUN_00530e80 actually touches are modeled; +0x0 ("clock") is observed
 * live elsewhere but never read by the catch-up loop, so it's omitted.
 */
typedef struct {
    uint32_t tick;           /* +0x14 */
    uint32_t clockword;      /* +0x4  (only the low u16 is used) */
    uint16_t merchant_count; /* +0xa  (quirk #61) */
    uint16_t offices_count;  /* +0x8  (quirk #63) */
    uint32_t town_count;     /* +0x10 (quirk #63; renamed from entity_count) */
    uint8_t  cooldown;       /* +0x8b */
    uint8_t *merchants;      /* +0x78; NULL/merchant_count==0 -> the clamp
                              * pass is a no-op (quirk #61) */
    uint8_t *towns;          /* +0x68; stride GAMEWORLD_TOWN_STRIDE (quirk
                              * #63); no subsystem populates this yet */
    uint8_t *offices;        /* +0x74; stride GAMEWORLD_OFFICE_STRIDE
                              * (quirk #63); no subsystem populates this yet */
} gameworld_t;

/*
 * STATIC_OPERATIONS — the accumulator-relevant fields. See the field-
 * provenance block above for the fields deliberately not modeled (+0x56,
 * +0x2c, +0x940/+0x944, byte 0 bit 0x10).
 */
typedef struct {
    uint32_t ms_per_tick_mode0;  /* +0x8d4; live-confirmed 468 */
    uint32_t ms_per_tick_mode1;  /* +0x8d8; live-confirmed 2 (in-game) / 25 (pre-game) */
    int32_t  speed_mode;         /* +0x92c; also the live gate FUN_00530e80 re-checks */
    int32_t  ticking_enabled;    /* +0x914 */
    int32_t  one_day_mode;       /* +0x928 */
    uint32_t checkpoint_ms;      /* +0x938 */
    int32_t  op_in_flight;       /* +0x93c */
} static_operations_t;

/*
 * Zero-init helpers. static_operations_init seeds the two live-confirmed
 * ms_per_tick constants (pm77) so a caller who never touches speed
 * configuration still gets retail's normal-speed pacing; ticking stays
 * disabled (matches retail's pre-game state) until the caller flips it on.
 */
void gameworld_init(gameworld_t *gw);
void static_operations_init(static_operations_t *ops);

/*
 * The new-game tick epoch — RESOLVED (docs/findings/game-world-tick.md
 * §"The new-game epoch, RESOLVED"). GAME_WORLD.tick's ~125.7M starting
 * value isn't a constant the tick machinery itself picks — it's downstream
 * of the Single-Game settings dialog's STARTJAHR ("start year") field.
 * Retail's dialog-init `FUN_00497130` @ 0x497130 loads it with
 * `GetPrivateProfileIntA(section="SPIELEINSTELLUNGEN", key="STARTJAHR",
 * default=0x541, "P2.cfg")` — i.e. the year defaults to **1345** whenever
 * P2.cfg has no STARTJAHR key (a fresh/never-configured install), clamped
 * to [1300,1400] and rounded to a multiple of 5 (both no-ops at 1345).
 * Confirmed live three independent ways: GAME_WORLD's packed "clock" field
 * (+0x0: day | month<<8 | year<<16) reads exactly 0x0541060c = "12 July
 * 1345" at the INGAME frame (runs/m3-tick-watch2/watch.jsonl); that matches
 * the in-game top-bar date text a separate session captured independently
 * ("12.Jul 1345", findings/ingame-ui-frame.md pm43); and tick=125725958
 * itself decomposes exactly as `1345*93440 + 192*256 + 6` (year*
 * TICKS_PER_YEAR + day_of_year*TICKS_PER_DAY + a small same-day remainder).
 * The month/day (12 July, day-of-year 192) isn't a settings-dialog field —
 * presumably a fixed scenario-template constant — so unlike the year its
 * exact source is still unfound; a low-priority curiosity, not a blocker.
 *
 * This port doesn't model the settings dialog (src/subscreen.c's Start
 * handler always loads town 0 with implicit defaults, no STARTJAHR UI), so
 * this hardcodes the exact value two independent live retail captures
 * measured under that default (pm75 runs/m3-tick-watch2, pm77 runs/
 * m3-tick-watch3; both --rng-seed 0xC0FFEE replaying traces/new_game.
 * seg.jsonl, which never touches the STARTJAHR arrows) rather than
 * recomputing year*93440+day*256 from scratch — same precedent as
 * worldcam's town-0 scroll-origin hardcode.
 */
#define GAMEWORLD_NEWGAME_TICK  125725958u

/*
 * gameworld_init() + seed .tick to GAMEWORLD_NEWGAME_TICK above. The rest
 * of gameworld_t stays zero (merchant_count/offices_count/town_count/
 * merchants/towns/offices) — no subsystem populates offices/towns/
 * merchants yet, so the per-tick dispatch's count-gated cases are inert
 * no-ops until one does.
 */
void gameworld_init_new_game(gameworld_t *gw);

/*
 * tick -> calendar date — `FUN_005310d0` @ 0x5310d0 (142 bytes), the
 * catch-up loop's case-0 (once/day) "recompute the packed clock" callee
 * (`worldtick_hooks_t::fn_005310d0`; still a NULL hook there — this is a
 * standalone port of the pure formula, not that dispatch slot). Confirmed
 * by direct disassembly read (`docs/decompiled/all.c` around the
 * `FUN_005310d0` entry), not inferred:
 *
 *   year         = tick / GAMEWORLD_TICKS_PER_YEAR                (93440)
 *   day_of_year  = (tick >> 8) % 365           -- retail's GAME_WORLD+0x4
 *                                                  "clockword", 0-indexed
 *   month        = the month `m` (0=Jan..11=Dec) with
 *                  MONTH_CUMDAYS[m] <= day_of_year < MONTH_CUMDAYS[m+1]
 *   day_of_month = day_of_year - MONTH_CUMDAYS[month] + 1            (1-31)
 *
 * `MONTH_CUMDAYS` (retail `DAT_00672d78`, live-dumped via r2: {0, 31, 59,
 * 90, 120, 151, 181, 212, 243, 273, 304, 334, 365}) is the standard
 * cumulative-days-per-month table for a fixed 365-day year -- this
 * calendar has NO leap years (`GAMEWORLD_TICKS_PER_YEAR = 365 *
 * GAMEWORLD_TICKS_PER_DAY` exactly, not 366 in any year). Retail's own
 * function is a stateful incremental search (walks `month` up/down from
 * its previous value); this port re-derives `month` fresh from
 * `day_of_year` every call instead (a linear scan over 12 entries -- cheap
 * and needs no carried state), which is behavior-preserving for every
 * input, not just the day-by-day increments retail's call pattern
 * actually produces.
 *
 * Cross-validated against the live-captured GAME_WORLD packed "clock"
 * field (day | month<<8 | year<<16 = 0x0541060c at the new-game tick) and
 * the independently-captured top-bar text "12.Jul 1345"
 * (findings/ingame-ui-frame.md pm43) -- both agree with this formula
 * exactly. See docs/findings/game-world-tick.md §"`FUN_005310d0`".
 */
typedef struct {
    uint32_t year;
    uint8_t  month;   /* 0-11 (0 = January) */
    uint8_t  day;     /* 1-31 */
} gameworld_date_t;

gameworld_date_t gameworld_date_from_tick(uint32_t tick);

/*
 * The per-tick side effects FUN_00530e80 dispatches — most callees are
 * still unRE'd black boxes (docs/findings/game-world-tick.md "Still
 * open"), so each is a NULL-able hook rather than a guessed
 * implementation. Naming is by FUN_<va> (not a guessed semantic name)
 * until a future session RE's one for real. Four exceptions so far — the
 * whole case-0 (once/day) quartet now has a documented identity:
 * `fn_0054de90` (quirk #61), `fn_005315c0` (quirk #63), and `fn_00535450`
 * (quirk #64) all have their SHAPE (full byte-level behavior for the
 * latter two; decompile-level for the first) understood — a daily
 * per-merchant AI walk plus "news" queueing; a monthly-per-town +
 * daily/weekly-per-office walk; a 40-town/16-day rolling history plus an
 * 8-slot merchant office-presence tracker. **`fn_005315c0` is now RE'd AND
 * PORTED (pm111, quirk #96): `src/econ_tick.c` (the daily economy tick);
 * `fn_00535450` is RE'd AND PORTED too (pm112, quirk #97): `src/mtrack.c`
 * (the office-presence tracker).** main.c installs both hooks here
 * (`econ_tick_hook_005315c0`/`mtrack_hook_00535450`) and binds the live
 * world (`econ_tick_bind`/`mtrack_bind`) on --load-missav — two per-tick
 * callees now run live over loaded state, in retail order. The last case-0
 * callee, `fn_0054de90`, stays a NULL hook pending its own port (its
 * per-merchant sub-callees are still black boxes — a bigger lift than the
 * other three). `fn_005310d0` (quirk #62) is fully RE'd
 * AND ported, but as a
 * standalone pure function (`gameworld_date_from_tick()`, called directly
 * for the live top-bar date) rather than through this hook slot — nothing
 * else needs the side effect of refreshing `GAME_WORLD+0x0`/`+0x4` yet, so
 * its slot also stays NULL. NULL hooks are simply skipped — the dispatch
 * *shape* (which tick fires which case, in what order) is what this
 * module ports; the callees themselves are future sessions' scope, one at
 * a time. Outside case-0: `fn_00633a90` (quirk #66) is also fully shaped
 * at its own level — a tiny optional-sub-object tick/keep-alive/free
 * wrapper — but its real work is one level down in the unRE'd
 * `FUN_006281f0` (6713 bytes, the biggest black box in this subsystem);
 * stays NULL too. `fn_006127c0` (quirk #67) is fully byte-verified as
 * two unrelated mechanisms — a countdown-timer-list GC and a UI-
 * readiness dispatch gate — neither ported; p3-lib's own
 * "calculate_game_time" label for it doesn't match the bytes.
 * `fn_0052d7d0` (quirk #68) is also fully shaped — a 15-slot GAME_WORLD
 * sub-array at +0xb10 (byte-adjacent to fn_00535450's SUBOBJ, which ends
 * exactly there), each slot summing a per-town field into a type-scaled
 * growth/decay pair and sweeping a tick-expiring linked list; stays
 * NULL too, same missing town model as the case-0 quartet. `fn_006349f0`
 * (quirk #69) is also fully shaped — a per-town "safe to schedule?" gate
 * (same-category mutual-exclusion scan) before enqueueing a real
 * Operation (opcode 0x8e, unidentified) through the confirmed
 * INSERT_INTO_PENDING_OPERATIONS helper; its single call site (case 7,
 * bucket8<32) means it structurally never reaches town indices 32+ even
 * though GAME_WORLD supports up to 40 — a retail gap, not a port one.
 * Stays NULL too. `fn_0051ba10` (case 3/7, quirk #70) is a PARTIAL
 * exception, not fully shaped like the others: 927 bytes and ~23 unread
 * callees, deliberately surface-characterized only. What's confirmed: a
 * per-town harbor ice-season flag (GAME_WORLD's month byte, Nov-Jan),
 * a merchant-stock update, and the same GAME_WORLD+0x8a/DAT_006df31c
 * closing gate fn_006349f0 uses. Likely the strongest remaining
 * dedicated-deep-dive candidate alongside FUN_006281f0. `fn_004f7bb0`
 * (case 1/6, quirk #71) is ALSO a partial exception, same reason: 2470
 * bytes, ~17 unread callees. Confirmed: the merchant stride (0x650) a
 * third independent way; a per-merchant EWMA "which town to focus on"
 * scorer over GAME_WORLD's towns; and — the actual headline finding —
 * retail 0x530400 (used by fn_005315c0/fn_00535450 internally, NOT a
 * hook itself) is definitively NOT a merchant/ship accessor as
 * engine-quirks.md's old struct-stride cheat sheet claimed; it's the
 * offices accessor, corrected there.
 *
 * Dispatch (tick & 7, inside the catch-up loop, one entry per case):
 *   0  if tick%256==0 (once/day): fn_005310d0(), fn_005315c0(is_new_week),
 *      fn_0054de90(), fn_00535450(tick); then gw->cooldown-- if nonzero.
 *      is_new_week = (tick % 1792 == 0).
 *   1  if bucket8 < gw->merchant_count:            fn_004f7bb0(bucket8)
 *   3  if ((day_bucket+0xff)>>3) < gw->town_count: fn_0051ba10(clockword_lo)
 *   4  if bucket8 < 15:                            fn_0052d7d0()
 *   6  if bucket6 < gw->merchant_count:             fn_004f7bb0(bucket6)
 *      (bucket6 = (day_bucket+0x100)>>3, a distinct bucket from bucket8)
 *   7  if bucket8 < gw->town_count: fn_0051ba10(clockword_lo), fn_006349f0()
 *   (cases 2, 5, default: nothing)
 *   where day_bucket = tick & 0xff, bucket8 = day_bucket >> 3.
 *
 *   every tick, unconditionally, in order:
 *     fn_00506720(tick), fn_004d85c0(tick), fn_00613da0(),
 *     fn_006127c0(1) [p3-lib cross-ref: HANDLE_CLASS11_TICK == 0x6127c0],
 *     then fn_00633a90(i) for i in [0, gw->town_count).
 */
typedef struct {
    void (*fn_005310d0)(void);
    void (*fn_005315c0)(int is_new_week);   /* retail this = GAME_WORLD; quirk #63 */
    void (*fn_0054de90)(void);              /* retail this = 0x6dfc90 */
    void (*fn_00535450)(uint32_t tick);     /* retail this = GAME_WORLD+0xe8; quirk #64 */
    void (*fn_004f7bb0)(uint32_t bucket); /* retail this = merchants[bucket], stride 0x650; quirk #71 (partial) */
    void (*fn_0051ba10)(uint16_t clockword_lo); /* retail this = towns[index], stride 0x9f8; quirk #70 (partial) */
    void (*fn_0052d7d0)(uint32_t bucket8); /* retail this = GAME_WORLD+0xb10 + bucket8*0x2c (bucket8<15); quirk #68 */
    void (*fn_006349f0)(uint32_t bucket8); /* retail this = *0x6df270 + bucket8*0x1024 (bucket8<32); quirk #69 */
    void (*fn_00506720)(uint32_t tick);     /* retail this = 0x6dd7a0 */
    void (*fn_004d85c0)(uint32_t tick);     /* retail this = 0x6dd73c */
    void (*fn_00613da0)(void);              /* retail this = 0x6e6220 */
    void (*fn_006127c0)(int param);         /* retail this = 0x6e55d0, "Class11 tick" */
    void (*fn_00633a90)(uint32_t entity_index); /* retail this = *0x6df270 + i*0x1024 */
} worldtick_hooks_t;

/*
 * FUN_00546620 @ 0x546620 — the fixed-timestep real-time->tick accumulator.
 * `game_tick` is GAME_WORLD's current tick (read live, matching retail
 * reading DAT_006de4b4 at enqueue time). `now_ms` is the boot-relative ms
 * clock (retail DAT_006dccf8).
 *
 * Returns 1 and fills *out_target_tick / *out_gate if a catch-up run is due
 * (mirrors retail's enqueue); 0 if nothing is due yet (ticking disabled,
 * an operation already in flight, or not enough elapsed time for even one
 * tick). On a nonzero return, `ops->op_in_flight` is set — the caller is
 * expected to run worldtick_advance() in the same step and then clear it
 * (worldtick_step() does exactly this; pm77 confirmed retail's own
 * enqueue->dispatch round trip is synchronous within one frame, so
 * collapsing them into one call is behavior-preserving).
 */
int worldtick_accumulate(static_operations_t *ops, uint32_t game_tick,
                         uint32_t now_ms, uint32_t *out_target_tick,
                         int *out_gate);

/*
 * FUN_00530e80 @ 0x530e80 — the tick catch-up loop, this=GAME_WORLD.
 * Advances gw->tick one at a time toward target_tick, running the per-tick
 * dispatch (see worldtick_hooks_t) each step. `gate` mirrors retail's
 * param_2: 0 means no live re-check; nonzero means abort (via `break`,
 * mid-loop) the instant `ops->speed_mode` no longer equals `gate` — the
 * catch-up run self-cancels if the speed mode changes away from the one
 * that requested it. `ops` may be NULL only when gate==0.
 *
 * ⚠ The exit-time treasury clamp (clamping each of gw->merchant_count
 * records at gw->merchants, stride GAMEWORLD_MERCHANT_STRIDE, to a
 * 999,999,999 ceiling — presumably a per-merchant cash cap, quirk #61)
 * runs ONLY when the loop reaches target_tick normally. An aborted run
 * (the gate-mismatch `break`) skips it — this CORRECTS an earlier reading
 * of docs/findings/game-world-tick.md's prose ("on loop exit (target
 * reached OR aborted)"), which a fresh byte-level re-read of FUN_00530e80
 * this session found unsupported: the clamp block sits inside the
 * `target_tick <= tick` arm only; the abort path exits via a bare early
 * return outside it. See quirk #59.
 */
void worldtick_advance(gameworld_t *gw, uint32_t target_tick, int gate,
                       const static_operations_t *ops,
                       const worldtick_hooks_t *hooks);

/*
 * One frame's worth of tick work: worldtick_accumulate() then, if a
 * catch-up run is due, worldtick_advance() in the same step, clearing
 * ops->op_in_flight afterward. Returns the number of ticks actually
 * advanced (0 if none were due, or if the catch-up aborted immediately on
 * a gate mismatch). `hooks` may be NULL (every callee skipped).
 *
 * Not yet wired into main.c's live per-frame loop — GAME_WORLD's absolute
 * starting tick (its epoch) is still an open question (see the findings
 * doc's "Still open"), and wiring this live before that's resolved would
 * bake in a guessed epoch. Host-tested standalone until then.
 */
uint32_t worldtick_step(gameworld_t *gw, static_operations_t *ops,
                        const worldtick_hooks_t *hooks, uint32_t now_ms);

#endif /* OPENMARE_WORLDTICK_H */
