# M3 game-world tick — entry point, real-time→tick conversion, exact pacing constants, the new-game epoch, the merchant array, and the calendar formula, RESOLVED (pm75-81)

Covers `Patrician3.exe` (ImageBase `0x00400000`). Answers `archive/ROADMAP.md` M3's
long-standing "**Entry: unknown** ... likely needs Frida" and expands/corrects
`engine-quirks.md` #16. See quirks #57/#58 for the load-bearing summaries.

> **Status:** the whole chain from the main loop down to the tick catch-up
> loop is now mapped end to end, with exact pacing constants — cross-
> validated three independent ways (static byte-level disasm, an unrelated
> community RE project, and three live retail captures). `ui_player_list_tick@0x402390`
> (main-loop-adjacent) → `session_drain_ops@0x546870` (the "Operation" pump,
> `this=STATIC_OPERATIONS@0x6df2f0`) → `session_pace_world@0x546620` (the fixed-timestep
> real-time→tick accumulator, pm76 — **468 ms/tick at normal speed,
> live-confirmed pm77**) → enqueues a `0xC4` operation → `game_world_advance@0x530e80`
> (`this=GAME_WORLD@0x6de4a0`, the catch-up loop, pm75). **The core is now
> PORTED** (`src/worldtick.{c,h}`, pm78 — structs, accumulator, catch-up
> loop, all host-tested; see §"Port plan"). **pm79 resolved the tick epoch**
> (§"The new-game epoch, RESOLVED" below) and **wired it live**:
> `main.c` seeds `GAME_WORLD.tick` + flips ticking on when the Start click
> reaches `SCREEN_INGAME`, and calls `worldtick_step()` once per frame —
> confirmed live (the port's own log shows the tick catch-up firing,
> correctly clamped to the 8-tick/call cap on the first call, then steady
> ~468ms/tick after). Same session: **`GAME_WORLD+0xa`/`+0x78` are
> confirmed as the merchant count/array** (quirk #61, §"`stats_daily@0x54de90`"
> below) — exact offset+stride match against `p3-lib`'s `get_merchant()` —
> found while shaping out `stats_daily@0x54de90`, the first per-tick callee to move
> past total black-box status. **Also same session (quirk #62):**
> `calendar_update_date@0x5310d0` — the sibling callee that recomputes `GAME_WORLD`'s packed
> `clock`/`clockword` from `tick` — is fully RE'd (a 142-byte function plus
> two live-dumped tables) and **ported**: `gameworld_date_from_tick()`
> replaces `worldrender.c`'s hardcoded `TOPBAR_DATE` string, so the in-game
> top-bar date is now genuinely live instead of frozen (byte-identical at
> the new-game tick — no regression — verified both via `--render-town`
> and the live Start→INGAME path, pushed to the llm-feed). What's left open
> is narrower still: which UI control selects the speed mode, the rest of
> `GAME_WORLD`'s struct layout, the exact source of the new-game
> day-of-year default (12 July — see below), and the remaining per-tick
> side functions' own internals — none of it blocks the port that's
> landed. See §"Still open" at the bottom.

## The headline

`GAME_WORLD` is not a heap object reached through a stored pointer — it's a
**fixed-address struct living directly at VA `0x006DE4A0`**. Its live
simulation-tick counter is the `u32` at `GAME_WORLD+0x14` (VA `0x006DE4B4`).
It is advanced by a plain, non-virtual `__thiscall` —
**`game_world_advance@0x530e80`** (`this=GAME_WORLD`) — called from exactly one site in the
whole binary, itself reached through a generic per-"Operation" dispatcher.
None of this goes through a vtable; the `vtable[0x14]`/scene-transition-chain
theory in the old `engine-quirks.md` #16 write-up was a static-only guess
that this session disproves.

## `game_world_advance@0x530e80` — the tick catch-up dispatcher

`0x530e80`, 548 bytes, `__thiscall(this=GAME_WORLD, param_1: u32, param_2: i32)`,
`ret 8`. Decompile: `docs/decompiled/by-address/530e80.c`. Disassembly
recipe: `nix develop -c r2 -q -c 'af @ 0x530e80; pdf @ 0x530e80' vendor/original/Patrician3.exe`.

```
while (GAME_WORLD.tick < param_1) {
    if (param_2 != 0 && 0x6dfc1c != param_2) break;   // abort if required speed mode changed mid-catch-up (pm77: 0x6dfc1c IS STATIC_OPERATIONS+0x92c, see below)
    tick = ++GAME_WORLD.tick;                             // GAME_WORLD+0x14, stored immediately
    day_bucket = tick & 0xff;                             // ⚠ masked to 0-255 BEFORE the switch (pm87) —
                                                           // every shift below reads day_bucket, NEVER the raw tick
    switch (day_bucket & 7) {                             // 8-way per-tick stagger (== tick&7, mask is a no-op here)
        case 0:
            if (day_bucket == 0) {                        // once per 256 ticks = ONCE PER DAY
                calendar_update_date@0x5310d0();
                is_new_week = (tick % 0x700) == 0;         // 0x700 = 1792 = 7*256 = ONCE PER WEEK (uses the raw tick)
                game_world_daily_economy@0x5315c0(is_new_week);
                ecx=0x6dfc90; stats_daily@0x54de90();               // already flagged by old quirk #16
                ecx=GAME_WORLD+0xe8; presence_daily@0x535450(tick);    // sub-object tick notify
                if (GAME_WORLD.u8[0x8b] != 0) GAME_WORLD.u8[0x8b]--;
            }
            break;
        case 1: if ((day_bucket>>3) < GAME_WORLD.u16[0xa])  ecx=...; merchant_daily@0x4f7bb0(day_bucket>>3);        break;
        case 3: if (((day_bucket+0xff)>>3) < GAME_WORLD.u32[0x10]) town_daily_update@0x51ba10(GAME_WORLD.u16[4]); break;
        case 4: if ((day_bucket>>3) < 0xf)                  expedition_town_daily@0x52d7d0();                        break;
        case 6: if (((day_bucket+0x100)>>3) < GAME_WORLD.u16[0xa]) merchant_daily@0x4f7bb0((day_bucket+0x100)>>3);  break;
        case 7: if ((day_bucket>>3) < GAME_WORLD.u32[0x10]) { town_daily_update@0x51ba10(GAME_WORLD.u16[4]); prince_daily_tick@0x6349f0(); } break;
        // case 2, case 5, default: nothing
    }
    // unconditional, EVERY tick:
    ecx=0x6dd7a0;  ships_tick@0x506720(tick);    // <-- SHIPS tick: ship/convoy state machine + every-8th-tick storm tick — FULLY SHAPED pm95, see findings/ships-convoys.md (quirks #72/#77/#78)
    ecx=0x6dd73c;  sched_run_due@0x4d85c0(tick);    // <-- 0x6dd73c == p3-lib SCHEDULED_TASKS/MISSIONS_ADDRESS (quirk #72)
    ecx=0x6e6220;  ship_view_tick@0x613da0();        // <-- ship-view sub-tick interpolator — see §ship_view_tick@0x613da0 (quirk #72)
    ecx=0x6e55d0;  battle_mgr_tick@0x6127c0(1);        // <-- "Class11 tick" — see p3-lib cross-ref below
    // per-entity loop, EVERY tick: stride-0x1024 records at *(u32*)0x6df270
    for (i = 0; i < GAME_WORLD.u32[0x10]; i++)
        town_side_tick@0x633a90(/* ecx = *(u32*)0x6df270 + i*0x1024 */);
}
// on loop exit via the TARGET-REACHED arm only (see correction below):
// one-shot clamp pass, up to GAME_WORLD.u16[0xa] records of stride 0x650 at
// GAME_WORLD+0x78, clamping any dword > 999_999_999 down to it (a
// treasury/economic value ceiling).
```

> ✏️ **Correction (quirk #59, this session):** an earlier reading of this
> function claimed the clamp pass ran "on loop exit (target reached OR
> aborted)". A byte-level re-read while porting (`src/worldtick.c`) found
> that's wrong: the clamp block sits *inside* the `param_1 <= tick` arm
> only. The abort path (`param_2 != 0 && 0x6dfc1c != param_2`, the
> `break` above) exits straight to a bare `return` outside that arm — an
> aborted catch-up run skips the clamp entirely. Ported faithfully in
> `src/worldtick.c worldtick_advance()` (host-tested,
> `tests/test_worldtick.c test_advance_gate_abort_skips_clamp`).

> ✏️ **Precision fix (quirk #68, this session):** the block above now
> names `day_bucket` explicitly. Earlier revisions of this doc showed the
> case-1/3/4/6/7 guards as bare `tick>>N` — technically ambiguous, since
> `GAME_WORLD.tick` is a huge absolute value (~125.7M+ at new-game start,
> pm79) and `tick>>3` at that magnitude would never satisfy any of these
> guards. The disassembly (`and edi, 0xff` at `0x530ead`, right after the
> `+0x14` store and before the switch) masks the *register copy* used for
> dispatch to 0-255 first; only the memory store at `+0x14` keeps the
> full value. `src/worldtick.h`'s dispatch comment already modeled this
> correctly (`day_bucket = tick & 0xff, bucket8 = day_bucket >> 3`) — this
> was a doc-only gap between the header and this file's illustrative
> pseudocode, not a port bug.

Confirmed via `r2 -q -c 'af @ 0x530e80; pdf @ 0x530e80'` — every offset above
(`+0x14`, `+0xa`, `+0x10`, `+0x78`, `+0x8b`, `+0xe8`) and every global
(`0x6dfc1c`, `0x6dfc90`, `0x6dd7a0`, `0x6dd73c`, `0x6e6220`, `0x6e55d0`,
`0x6df270`) is a literal in the disassembly, not a Ghidra inference.

`param_1` (target tick count) and `param_2` (session gate) are **not**
computed by this function — they arrive from its one caller, below.

## The call site — a generic "Operation" dispatcher, not a tick-specific driver

`game_world_advance@0x530e80` has **exactly one call site in the entire binary**: VA
`0x546a2f`, inside `session_drain_ops@0x546870` (2589 bytes). Found via
`r2 -q -c 'af @ 0x546870; axt @ 0x530e80'`.

```
; session_drain_ops@0x546870, case 0xC4 (196) of a switch on a per-slot operation-type byte:
mov  ecx, [edi+0xc]      ; param_2 = operation_record.field_0xc  (session gate)
mov  edx, [edi+8]        ; param_1 = operation_record.field_8    (target tick)
push ecx
push edx
mov  ecx, 0x6de4a0       ; ECX = &GAME_WORLD  <-- literal immediate, no vtable
call 0x530e80
```

`edi` is a per-slot record inside a bigger array (`this + slot*5 + 0x121` in
the enclosing Ghidra decompile — `docs/decompiled/by-address/546870.c`).
`session_drain_ops@0x546870` is itself called from **23 sites** across the binary (grep
`session_drain_ops@0x546870(` in `docs/decompiled/all.c`) — i.e. it's a shared "process one
pending operation" callback, and "advance the game-world tick" is just
**operation type `0xC4`** among several (`0xC1`-`0xC6`+ seen in the same
switch — `0xC2` looks like a timeout/deadline setup off `g_total_ms@0x6dccf8`,
`0xC5`/`0xC6` are unexplored). This is the same "Operation" abstraction
`archive/PLAN.md` names for multiplayer sync — tick-advancement rides the identical
queueable-operation mechanism as (per the community cross-reference below)
ship-docked/convoy-docked/repair-complete notifications. Likely relevant to
the eventual multiplayer milestone too, not just M3.

Who calls `session_drain_ops@0x546870` with a `0xC4`-type record queued, and what computes
`param_1` from real elapsed time: **resolved, pm76** — see
§"The real-time→tick conversion" below.

## Independent cross-reference: the community already hooks this live

`/opt/src/ref/p3-lib` (vendored locally, NOT part of this repo) is an
actively-maintained Rust mod-injection framework for retail Patrician 3, with
several shipped mods. Its facts were derived completely independently of
OpenMare, by a different RE effort, and line up byte-for-byte:

- `p3-api/src/game_world.rs`: `GAME_WORLD_ADDRESS: u32 = 0x006DE4A0`,
  `TICKS_PER_DAY: u32 = 256`, `TICKS_PER_YEAR: u32 = 93440`, and
  `get_game_time_raw()` reads a `u32` at `GAME_WORLD + 0x14` — exactly the
  field this session found live-incrementing.
- `p3-agent/src/lib.rs`: `HOOK1_ADDRESS: u32 = 0x00531036 // Class11 tick`,
  patching the 4-byte relative-call operand there to redirect a hook. The
  opcode byte precedes it at `0x531035`; decoding
  `HOOK1_ORIGINAL_VALUE = 0x000E1786` as `orig_target = (0x531036+4) +
  0x000E1786 = 0x006127C0` reproduces `p3-agent/src/ffi.rs`'s own
  `HANDLE_CLASS11_TICK: u32 = 0x006127C0` exactly. **`0x531036` falls inside
  `game_world_advance@0x530e80`'s byte range** (`0x530e80`..`0x5310a4`) at the exact
  `call 0x6127c0` instruction in the "unconditional every tick" block above —
  i.e. the community's hook point and this session's from-scratch find are
  the literal same instruction.
- Their hook wrapper (`handle_class11_tick_hook`) calls through to the
  original then runs their own per-tick mod logic gated by
  `if time & 0b1111 != 0b1111 { return }` — confirms empirically (in a
  different, independently-run copy of the game) that `GAME_WORLD+0x14`
  is already updated by the time this call fires each tick.

This is strong corroboration that OpenMare's vendored `Patrician3.exe` (GOG
release) is byte-identical to whatever build `p3-lib` targets, at least in
this address range — useful precedent for trusting other `p3-lib` VAs
(`p3-api/src/*.rs`) as leads for future subsystems (ships, offices,
merchants, operations — see `p3-api/src/{ships,operation,operations,
merchant,facility}.rs`) without re-deriving them from scratch.

## The real-time→tick conversion — RESOLVED (pm76)

`session_drain_ops@0x546870`'s `this` is itself a **fixed-address singleton**, not just
`GAME_WORLD`'s dispatcher-of-convenience: it's called as
`ecx=0x6df2f0; call 0x546870` — and `0x006DF2F0` is exactly `p3-lib`'s
`STATIC_OPERATIONS_ADDRESS` (`p3-agent/src/ffi.rs`). Call it
**`STATIC_OPERATIONS`**. Confirmed via
`r2 -q -c 'af @ 0x402390; pdr @ 0x402390'` (see below).

At the very top of `session_drain_ops@0x546870`, before it processes any pending
operation, it self-enqueues a fresh tick-advance operation:

```
if (STATIC_OPERATIONS.i32[+0x2c] == 0)   // Ghidra's `in_ECX[0xb]`, uint*-scaled; 0 = local authority, nonzero = network replica
    session_pace_world@0x546620();   // same `this` = STATIC_OPERATIONS
```

`session_pace_world@0x546620`, 590 bytes,
`docs/decompiled/by-address/546620.c`) is the enqueuer, and it **is** the
real-time→tick conversion:

```
if (STATIC_OPERATIONS.i32[+0x914] == 0) return;   // ticking master-off switch (paused/loading?)

if (STATIC_OPERATIONS.i32[+0x928] == 1) {
    // "jump one whole day" mode — one-shot, gated on no operation in flight
    if (STATIC_OPERATIONS.i32[+0x93c]==0 && STATIC_OPERATIONS.u16[+0x56]<0x34) {
        enqueue(type=0xC4, target=GAME_WORLD.tick + 0x100 /* +1 day */, gate=1);
        STATIC_OPERATIONS.u8[+0x93c..0x93f] = {1,0,0,0};   // mark in-flight
    }
    // (+ a separate 0xC2 timeout-deadline operation on a different condition, unexplored)
} else if (STATIC_OPERATIONS.i32[+0x93c] == 0) {
    // continuous real-time accumulation — the normal-play path
    elapsed_ms = max(0, g_total_ms@0x6dccf8 - STATIC_OPERATIONS.u32[+0x938]);  // g_total_ms@0x6dccf8 = quirk #24's boot-relative ms clock
    speed_mode = STATIC_OPERATIONS.i32[+0x92c];
    if (speed_mode == 0)      { ms_per_tick = STATIC_OPERATIONS.u32[+0x8d4]; cap = 8;   }
    else if (speed_mode == 1) { ms_per_tick = STATIC_OPERATIONS.u32[+0x8d8]; cap = 256; }
    else                      { ms_per_tick = 0xd2f /* 3375 ms, fixed */;    cap = 1;   }
    ticks_due    = min(elapsed_ms / ms_per_tick, cap);
    remainder_ms = elapsed_ms % ms_per_tick;
    STATIC_OPERATIONS.u32[+0x938] = g_total_ms@0x6dccf8 - remainder_ms;  // carry the fractional tick forward — no drift
    if (ticks_due != 0 && STATIC_OPERATIONS.u16[+0x56] < 0x33) {
        enqueue(type=0xC4, target=GAME_WORLD.tick + ticks_due, gate=0);
        STATIC_OPERATIONS.u8[+0x93c..0x93f] = {1,0,0,0};
    }
    // (+ the same separate 0xC2 timeout-deadline operation, unexplored)
}
```

`enqueue(...)` is `op_submit@0x54aa70(&record)` on a 5-`u32` stack record
`{type, ?, target_tick, gate, ?}` — `0x0054AA70` is exactly `p3-lib`'s
`INSERT_INTO_PENDING_OPERATIONS_WRAPPER_ADDRESS`, another exact match.

**Where dequeued operations go (pm94b):** inside the pump `session_drain_ops@0x546870`,
opcode `>= 0xc1` is handled by the pump's own switch (`0xc1`–`0xd4`-ish,
engine/meta operations — `0xc4` = the tick, above); opcode `< 0xc1` routes
to **`op_dispatch@0x535760` (6349B) — the low-opcode Operation dispatcher**, a flat
switch over cases `0x0`–`0xc0`: the multiplayer-synced *gameplay action*
table (the op-queue counterpart of quirk #73's wheel table; mapping it is a
session-sized job of its own). First case read: `0x78` = spawn storm
(`storm_create@0x5051e0` — `findings/weather-season.md` §storm creation).

This is a textbook **fixed-timestep accumulator with remainder carry and a
clamped catch-up cap** — precisely the pattern a faithful port needs to
reproduce (drop the clamp and a long stall produces a huge tick jump; drop
the remainder carry and the sim clock drifts slow relative to real time).
Three speed modes have three different `ms_per_tick` divisors/caps: mode 0
(`STATIC_OPERATIONS+0x92c == 0`) uses `+0x8d4`, cap 8 ticks/call; mode 1
uses `+0x8d8`, cap 256 (=1 day)/call; anything else uses a fixed 3375
ms/tick, cap 1/call.

**Exact constants, live-read (pm77)**, same `--watch` recipe as below:
`STATIC_OPERATIONS+0x8d4` (mode 0) = **468 ms/tick constant**, unchanging
across the whole capture (menu through 45s of in-game free-run).
`STATIC_OPERATIONS+0x8d8` (mode 1) reads **25 ms/tick pre-game** (menu/not-
yet-loaded) and **2 ms/tick once `INGAME`** — i.e. mode 1 reconfigures
itself contextually and, in-game, is extremely fast (500 ticks/s
theoretical, capped at 256/call = a whole day in one accumulator pass) —
consistent with mode 1 being a "fast-forward" speed rather than a small
step up from mode 0. The whole 45 s capture stayed in mode 0
(`STATIC_OPERATIONS+0x92c` read `0` throughout), so mode 1's exact retail
trigger (which speed-control UI action selects it) is still unconfirmed —
only its configured rate is now known.

The **measured tick cadence matches the 468 ms constant exactly**: from the
same capture, `GAME_WORLD.tick` advanced by 309 between two samples while
`STATIC_OPERATIONS+0x938` (the ms checkpoint) advanced by 144612 —
`144612/309 = 468.03`, i.e. dead-on. (This *corrects* an earlier same-
session approximation that guessed ~935 ms/tick from raw engine-frame
deltas under `--turbo-step-ms 17` — that frame-counting estimate doesn't
map cleanly to virtual ms 1:1, plausibly related to quirk #3's frame-
counter dual-bump; the checkpoint-delta measurement above is the reliable
number, not the frame-delta one.)

**`STATIC_OPERATIONS+0x928` (the "jump one day" one-shot mode) read `0`
throughout** the capture (never triggered) — consistent, nothing in the
input trace requests it.

**`STATIC_OPERATIONS+0x93c` (the "operation in flight" flag) was observed
as `0` at every single sample**, never caught mid-flight as `1` — meaning
the enqueue-then-dispatch round trip completes **synchronously within the
same per-frame `session_drain_ops@0x546870` call** that sets it (enqueue happens at pump
entry, the just-enqueued operation is processed later in the same pump
call, so a once-per-frame watch never observes the transient `1`). This
answers the "still open" question about where the flag clears: same frame,
no cross-frame queueing for this operation type — a port can treat the
whole enqueue→dispatch as one synchronous step per frame, no separate
queue-draining phase needed.

**`STATIC_OPERATIONS+0x914` (the master ticking-enabled switch) read `0`
for every menu-phase sample and flipped to `1` at the exact frame `INGAME`
was entered**, staying `1` for the rest of the capture — confirms the
"paused/loading?" guess: ticking is genuinely gated off until a game world
is actually live.

**`0x6dfc1c` (the "gate" `game_world_advance@0x530e80` compares `param_2` against) IS
`STATIC_OPERATIONS+0x92c`** — `0x6df2f0 + 0x92c = 0x6dfc1c` exactly, found
by arithmetic on the two already-known addresses, no new tool call needed.
So `param_2` isn't a generic "session validity" token (this doc's pm75
framing) — it's literally **the speed mode the catch-up run requires to
keep going**. The "jump one day" enqueue passes `gate=1` and the continuous
accumulator passes `gate=0`, i.e. each catch-up run self-aborts if the
speed mode changes away from the one that requested it — sensible if mode 1
is specifically a "fast-forward through today" state a player can cancel
mid-catch-up.

**The main-loop connection.** `session_drain_ops@0x546870`'s only two-hop path back to the
main loop found so far:
`r2 -q -c 'af @ 0x402390; pdr @ 0x402390' vendor/original/Patrician3.exe`
shows `ui_player_list_tick@0x402390` (31 bytes) as
`ecx=0x6dd7a0; call 0x504900` (a per-*frame* notify on the same
`0x6dd7a0` object `game_world_advance@0x530e80` calls per-*tick* via `ships_tick@0x506720` — two
different methods on one controller, one frame-paced, one tick-paced) then
`ecx=0x6df2f0; call 0x546870` (the operation pump above) then
**tail-jumps** (`jmp`, not `call`) straight into `0x4b6e80` — a function
`findings/menu-render-callgraph.md` already documents as a **direct child of
`main_loop_body` (`main_loop_body@0x4b8a40`)**. So the whole tick pipeline
(`ui_player_list_tick@0x402390 → session_drain_ops@0x546870 → [session_pace_world@0x546620 enqueue] → game_world_advance@0x530e80` catch-up)
sits on the beaten once-per-frame path out of the main loop, chained right
before a function the render call-graph audit already trusts as main-loop-
adjacent — not a rare/conditional branch.

## Live confirmation (retail, this session)

Watched `GAME_WORLD+0x14` (`tick`), the top 16 bits of `GAME_WORLD+0x0`
(`clock`), and `GAME_WORLD+0x4` (`clockword`, the day-of-year-like field —
see quirk #57) through and past the `INGAME` transition:

```
nix develop --command python3 tools/frida_capture.py \
  --run-dir runs/m3-tick-watch2 \
  --input-trace traces/new_game.seg.jsonl --force-input \
  --hide-window --silent-audio --force-windowed --turbo \
  --force-resolution 1280x1024 --anchor-trace \
  --watch tick=0x6de4b4:u32 --watch clock=0x6de4a0:u32 --watch clockword=0x6de4a4:u32 \
  --rng-seed 0xC0FFEE --max-frames 20000 --duration-ms 60000
```

Do **not** also pass `--capture-at-anchor INGAME` for a long free-run like
this — the harness exits as soon as every requested capture trigger has
fired (`tools/frida_capture.py` "all N triggers fired"), which for a single
anchor capture is right at frame 339. Omit it (keep `--anchor-trace` for the
log lines) and drive the run length with `--duration-ms`/`--max-frames`
instead.

Result (`runs/m3-tick-watch2/watch.jsonl`, 429 samples over ~23,500 engine
frames / 60s wall-clock): `tick` climbs **monotonically by exactly +1** about
every **55 engine frames**, starting the instant `INGAME` is entered
(`frame 339, tick=125725958` → `frame 23845, tick=125726385`, a clean +427
over +23506 frames, no stalls or skips). `clock` and `clockword` each
advanced by exactly +1 in lockstep, once, ~427 raw ticks in — consistent
with a single day boundary (`427/256 ≈ 1.67` days elapsed; one rollover
expected and observed).

The absolute starting value (**~125.7 million**, not near zero) rules out
"ticks elapsed since this new game started" as the reading — it's some kind
of persistent/absolute counter. Its exact epoch is unresolved (see below).

**pm77 follow-up capture** (`runs/m3-tick-watch3/watch.jsonl`, 312 samples
over 45s) — same recipe, swap the watch set for the accumulator fields
(all offsets from `STATIC_OPERATIONS = 0x6df2f0`):

```
--watch tick=0x6de4b4:u32 --watch mode_gate=0x6dfc1c:u32 \
--watch ms0=0x6dfbc4:u32 --watch ms1=0x6dfbc8:u32 \
--watch checkpoint=0x6dfc28:u32 --watch inflight=0x6dfc2c:u32 \
--watch masteron=0x6dfc04:u32 --watch onedaymode=0x6dfc18:u32
```

Results folded into §"The real-time→tick conversion" above (the exact
`ms_per_tick` constants, the `masteron`/`INGAME` correlation, the
never-observed-nonzero `inflight` flag, and the `0x6dfc1c ==
STATIC_OPERATIONS+0x92c` address identity).

## The new-game epoch, RESOLVED (pm79)

pm75-77 left one question open: `GAME_WORLD+0x14`'s ~125.7M starting value
is obviously not "ticks since this new game started" (that would put the
game 1345 *years* in), but its actual source was unknown — host time? a
fixed campaign epoch? This session traced it to ground, purely statically
(no new capture needed — the live watch data pm75/77 already collected
turned out to be enough once cross-read against the right function).

**The year is a settings-dialog default, not a tick-machinery constant.**
The Single-Game "Game settings" sub-screen (`findings/subscreen-newgame.md`,
scene 3) has a **STARTJAHR** ("start year") field — confirmed by name via
its *save* path, `ui_new_game_save_config@0x499be0` (the dialog's "persist to `P2.cfg`"
routine, called from the big per-widget dispatcher `ui_new_game_on_frame@0x498760`):

```
cstring_format@0x64df80(&local_10, &0x6ba894, *(undefined4 *)(in_ECX + 0x1ba0));
WritePrivateProfileStringA(s_SPIELEINST_006ba8b0, s_STARTJAHR_006ba8a4,
                           local_10, s___P2_CFG_006ba898);
```

`in_ECX+0x1ba0` is the same field `ui_new_game_on_frame@0x498760`'s widget handlers step by
`±5`, clamped to `[0x514, 0x578]` = **`[1300, 1400]`** (case `0xa`-adjacent
increment/decrement arms) — a "starting year" slider over exactly the
Hanseatic-era range you'd expect. Its *load* side, `ui_new_game_load@0x497130` (the
dialog's "populate fields from `P2.cfg`" init, `docs/decompiled/by-address`
via `all.c:76070`), is the smoking gun:

```
UVar4 = GetPrivateProfileIntA(s_SPIELEINST_006ba69c, s_STARTJAHR_006ba690,
                              0x541, s___P2_CFG_006ba684);
in_ECX[0x6e8] = UVar4;                          // 0x6e8*4 == 0x1ba0 (same field)
if (((int)UVar4 < 0x514) || (0x578 < (int)UVar4))
    in_ECX[0x6e8] = 0x546;                      // out-of-range fallback: 1350
in_ECX[0x6e8] = (in_ECX[0x6e8] / 5) * 5;        // snap to a multiple of 5
```

`GetPrivateProfileIntA`'s **third argument is the "key absent" default —
`0x541` = **1345 decimal**. A fresh/never-configured `P2.cfg` (no
`STARTJAHR` key) yields exactly **1345**, already a multiple of 5 and
already in-range, so it passes through both guards unchanged.

**Live cross-check, byte-exact.** `runs/m3-tick-watch2/watch.jsonl`'s first
sample (frame 339, the `INGAME` entry) has `clock=88147468` alongside
`tick=125725958`. Decoding `clock` per its packed-date read pattern
(`g_game_world@0x6de4a0 & 0xff`, `>> 8 & 0xff` as a month-string-table index,
`>> 0x10` as year — used verbatim in several UI-formatter call sites, e.g.
`all.c:615-617`) gives **day=12, month_idx=6 (0-based → July), year=1345**
— i.e. `GAME_WORLD+0x0` reads exactly **"12 July 1345"**, matching
`findings/ingame-ui-frame.md` pm43's independently-captured top-bar text
**"12.Jul 1345"** verbatim, from a wholly separate session. And `tick`
itself decomposes exactly:

```
125725958 == 1345*93440 + 192*256 + 6
          == year*TICKS_PER_YEAR + day_of_year*TICKS_PER_DAY + 6
```

(`clockword`, the day-of-year field, read exactly `192` at the same
sample — `day_of_year=192` with a 0-indexed Jan-1-origin calendar is
July 12, consistent with `clock`'s decode above; the trailing `+6` is a
few sub-day ticks past local midnight, not itself significant.) Three
independent readings — a hardcoded fallback constant, a live packed-date
field, and an independently-captured UI screenshot — agree exactly on
**year 1345**. `p3-lib`'s calendar formula (`year = raw/93440`, cited as
"unverified" in the previous version of this section) is correct after
all; the earlier doubt was about the epoch, not the formula.

**What's still not pinned down:** the day-of-year default (12 July /
day-of-year 192) isn't a settings-dialog field — only `STARTJAHR` is
user-facing — so it's presumably a fixed scenario-template constant, but
its exact source function is still unfound. Low priority: it's one fixed
number, already known empirically (see below), and doesn't gate anything.

**Port consequence — wired live (pm79).** `src/worldtick.h`'s
`GAMEWORLD_NEWGAME_TICK = 125725958` hardcodes the live-measured value
directly (rather than recomputing `1345*93440 + 192*256 + 6` from parts,
since the day-of-year offset isn't independently derived) — same precedent
as `worldcam`'s town-0 scroll-origin hardcode. `main.c`'s
`enter_ingame_from_subscreen()` calls `gameworld_init_new_game()` +
`static_operations_init()` + sets `ticking_enabled=1` the moment the Start
click loads the world (retail: `STATIC_OPERATIONS+0x914` flips `0→1`
exactly at the `INGAME` frame, pm77); `main_loop_body()` calls
`worldtick_step(&g_gameworld, &g_static_ops, NULL, g_total_ms)` once per
frame while `g_screen == SCREEN_INGAME`. `now_ms` is `g_total_ms` — retail's
own `g_total_ms@0x6dccf8` (quirk #24), which `session_pace_world@0x546620` reads directly
(`all.c` / `decompiled/by-address/546620.c` line 36 etc.) and which
`main.c` already ported as the frame limiter's own running total, so no
second independent clock was needed after all. Confirmed live (not just
host-tested): running the port's own build through the recorded
`new_game.seg.jsonl` replay shows the seed log firing at the Start click,
then `worldtick_step` firing every few frames afterward — the very first
catch-up call correctly clamped to the mode-0 8-tick/call cap (real time
elapsed during the world-load I/O exceeded 8×468ms), then steady +1/tick
roughly every 468ms of `total_ms` for the rest of the run, no drift. The
`--render-town` dev snapshot path is deliberately NOT wired (it stays the
static baked-snapshot replay it's documented as — see `STATUS.md`).

## `stats_daily@0x54de90` — the daily merchant walk, and `+0xa`/`+0x78` confirmed as the merchant array (quirk #61)

With the tick running live, the next natural step is one of `game_world_advance@0x530e80`'s
per-tick callees (`worldtick_hooks_t` in `src/worldtick.h`, all `NULL`
today). `stats_daily@0x54de90` — the case-0 (once/day) callee called
`ecx=0x6dfc90; stats_daily@0x54de90()` — was already the best-cited starting point
(2026-05-29 survey, pm75). A cheap read (three small callees, no r2 needed —
`docs/decompiled/by-address/54de90.c` plus three of its own callees in
`all.c`) was enough to pin down its *shape* and, as a side effect, resolve
one of the "GAME_WORLD's full struct layout" open questions.

**`GAME_WORLD+0xa`/`+0x78` are the merchant array, confirmed exactly.**
`stats_daily@0x54de90` walks `0x6de4aa` (`GAME_WORLD+0xa`, this port's
`count_a`) down to 0, fetching each record via `merchant_at@0x5303c0(i)`:

```c
int merchant_at@0x5303c0(int param_1) { return param_1 * 0x650 + *(int *)(in_ECX + 0x78); }
```

— i.e. `i*0x650 + *(GAME_WORLD+0x78)`. Compare `p3-lib`'s
`GameWorldPtr::get_merchant()` (`p3-api/src/game_world.rs`):

```rust
pub unsafe fn get_merchant(&self, index: u16) -> MerchantPtr {
    let base_address: u32 = self.get(0x78);
    MerchantPtr::new(base_address + index as u32 * MERCHANT_SIZE)
}
```

Identical offset (`+0x78`), identical stride (`MERCHANT_SIZE = 0x650`,
`p3-api/src/merchant.rs`) — independently named by a wholly different RE
effort. `GAME_WORLD+0xa` is therefore the **merchant count** and `+0x78` a
pointer to the **merchants array** (stride `0x650`), not the generic
"count_a"/"econ_records" placeholder names this port used before this
session (renamed to `merchant_count`/`merchants` throughout
`src/worldtick.{c,h}` and its tests — mechanical rename, no behavior
change). The tick catch-up loop's exit-time clamp (each record's first
dword capped at 999,999,999) is presumably a per-merchant cash/treasury
ceiling, though p3-lib doesn't independently name offset `+0x0` of a
merchant record, so that specific field identity stays an inference, not a
confirmed fact.

**`stats_daily@0x54de90`'s own shape** (not yet byte-verified at the level the tick
functions were — this is a decompile-level read): for each merchant record
where a flags byte (`merchant+8`, bit `0x4`) is clear and the merchant
isn't already linked into a working list (walked via a `+0x1186`-strided
`next` pointer off `this+0xe`, `this=0x6dfc90`), it allocates an 8976-byte
(`0x2310`) record via the generic `_malloc` wrapper (`0x64f7b9`, a
41-byte low-memory-retry helper — not subsystem-specific) and links it in.
It then walks every merchant currently in that list and calls
`stats_merchant_daily@0x54ce20(is_new_day0, bVar4, bVar3)` on each — a per-merchant "step"
call gated by three day-type flags this function computes itself:
`bVar4` = day-of-month `(char)GAME_WORLD == 1` (`GAME_WORLD+0x0`'s packed
clock field, low byte = day-of-month — see the epoch section above for the
decode); `bVar3` = `bVar4 && clockword(GAME_WORLD+0x4) == 0` (day-of-month 1
**and** day-of-year 0 → New Year's Day specifically); and a third,
independent weekly flag `uVar8 == 6` where `uVar8 = (tick>>8) % 7` (a
day-of-week-like counter derived from the tick's day-count). Each of the
three conditions separately allocates+queues a small 12-byte record (via
the same `_malloc` wrapper + a trivial 3-dword zeroing ctor, `stats_town_node_init@0x54d010`,
13 bytes) tagged with a different constant (`7`, `0x18`, `0xc` — plausibly
message/news-category IDs) through a shared queue-insert helper pair
(`stats_town_push@0x54d6c0`/`stats_town_cut@0x54d660`). Read together, this looks like: **a daily
per-merchant AI/economy refresh, plus month/year/weekday-gated "news"
record queueing** — plausibly feeding the in-game logbook/letters system
(`archive/ROADMAP.md`'s subsystem map: "Letters/logbook" band, `0x410000`-ish).

**Spec of the callees (read 2026-11-14 from the IDA export; not yet ported — FRONT).** `this` = 0x6dfc90 is the
STATISTICS object (rd-views-survey: its +0x1c list is the player's history `[0x6dfcac]`, +0x10 the per-town one
`[0x6dfca0]`). Fields: +0 u16 day counter (& 0xfff), +2 / +4 u16 week / month counts (capped 24), +8 u16 year count,
+0xc / +0x10 / +0x14 / +0x18 the town-snapshot lists (daily, weekly, monthly, yearly), +0x1c the merchant-record list,
+0x20..+0x23 day / week / month / year "changed" flags (OR-ed).
- **Town snapshots** — a 12-byte node `{u32 n_towns, u8 *data (516 bytes per town), node *next}` (ctor 0x54d010
  zeroes; `operator new(0xc)`). Daily: 0x54d1d0 fills a node per town: [0..23] office stock Σ + town +0x64..
  (+ +0x5b8…), [24..47] office +0xc4 sums, [48..71] / [72..95] / [96..119] other per-good town arrays (one of them
  town +0x6c8.. zeroed after the copy), +0x1fc = town +0x996 arrivals (then zeroed), +0x200 = town +0x2c8 flags,
  +0x1e0.. = town +0x2d8..+0x2e4 (the four classes), +0x1f0/+0x1f6 two u16 triples from town +0x300 / +0x308. The node
  is pushed at the list head (0x54d6c0 frees the old successor chain beyond, recursively via 0x54d710) and the list is
  cut to 31 (0x54d660). Weekly (day-of-week 6) / monthly (day 1: the month's day count from `word_672d92[month]`) /
  yearly (1 Jan): 0x54d390 averages the first N daily (resp. monthly) nodes — u32 sums, then unsigned / signed division
  by the number of nodes actually summed, flags AND 0xfbfffff9 — pushed and cut to 24.
- **Merchant records** — `operator new(0x2310)` per active merchant (merchant +8 bit 4 clear) not yet listed (ctor
  0x54ca20: +0 merchant, +2 day index & 0x1f, +4 / +5 week / month index, +6 year count, +0x2308 year list, +0x230c
  next); three rings of 112-byte entries with a back link at +0x6c: 32 daily at +8, 24 weekly at +0xe08, 24 monthly at
  +0x1888 (+ one spare each). Step 0x54ce20(day0, month, year): capture today into the next daily slot (0x54c520),
  on a new week average the last 7 daily entries into the next weekly slot (0x54c810 adds, 0x54c940 divides), on a
  new month the month's days into the next monthly slot, on 1 Jan average the last 12 monthly entries into a new
  0x70-byte node pushed on the year list.
- **The 112-byte entry** (0x54c520 capture, f32 unless noted): +0 company value (merchant +0x46c as float), +4 cash
  (merchant +0, 0 if ≤ 0), +8.. the merchant's day accumulators +0x484 / +0x494 / +0x498 / +0x4a0 / +0x49c / +0x4a4 /
  +0x48c / +0x4ac / +0x4c0 / +0x4c4 / +0x4c8 / +0x4b8 / +0x4bc / +0x4b0 / +0x4b4 / +0x4cc (each zeroed after the copy),
  +0x48 Σ positive office production (+0xc4), +0x4c Σ production × the per-good weight table 0x673a18 (f32), +0x56/+0x58/+0x5a u16
  office counts (space short, +0x2d4, offices), +0x5c count of managers / ships, +0x60 merchant +0x474, +0x54 u16
  merchant +0x478, +0x50 merchant +0x470, +0x64 = (float) 0x4f9580(merchant, home), +0x68 = (float)(s16) 0x4f73d0(merchant).
  Every float op is an m32 spill. **PORTED** (src/stats.c `stats_daily`, hooked: quirk #109).

**(Older note, superseded by the spec above:)** Not fully RE'd, and deliberately not ported yet. The four mid-size
callees this shape summary leans on (`stats_town_snapshot@0x54d1d0` 441B, `stats_town_average@0x54d390`
594B, `stats_merchant_daily@0x54ce20` 421B, `stats_merchant_init@0x54ca20` 278B — the per-merchant "step",
the queue-insert bodies, and the big 8976-byte record's own contents) are
still black boxes beyond their call signature; fully resolving them is a
multi-session effort on the scale of the tick mechanism itself (pm75-77
took three sessions for a *smaller* function). More importantly, the port
has **no merchant data model at all** yet — nothing populates
`gameworld_t.merchants`/`merchant_count` — so wiring even a faithful
`stats_daily@0x54de90` port would be inert (a no-op loop over zero merchants) and
premature: the real prerequisite is a merchant-loading subsystem, not this
function. Recorded here as groundwork for whichever session builds that.

## `calendar_update_date@0x5310d0` — the tick→calendar conversion, PORTED and made the top-bar date LIVE (pm81, quirk #62)

`stats_daily@0x54de90`'s case-0 sibling callee, `calendar_update_date@0x5310d0` (142 bytes, called
right before it: `fn_005310d0(); fn_005315c0(is_new_week); fn_0054de90();
fn_00535450(tick);`), turned out to be exactly the missing piece the
epoch section's live decode leaned on: the function that **recomputes
`GAME_WORLD`'s packed `clock` field (`+0x0`) and `clockword` (`+0x4`) from
the raw `tick` (`+0x14`)**, once per day.

```c
void calendar_update_date@0x5310d0(void) {
    *(short *)(this + 2) = (short)(*(uint *)(this + 0x14) / 0x16d00);   // year, this+2 (u16)
    ushort day_of_year = (ushort)((this[0x14] >> 8) % 0x16d);            // 0x16d = 365
    *(ushort *)(this + 4) = day_of_year;                                 // clockword
    // ... walk `this+1` (month, byte) up/down against a cumulative table
    // until MONTH_CUMDAYS[month] <= day_of_year < MONTH_CUMDAYS[month+1] ...
    *this = (day_of_year - MONTH_CUMDAYS[month]) + 1;                    // day-of-month, this+0
}
```

`0x16d00` = **93440** (`GAMEWORLD_TICKS_PER_YEAR`) and `0x16d` = **365** are
both literal immediates in the disassembly, not inferred. `MONTH_CUMDAYS`
(retail `k_month_first_day@0x672d78`) was live-dumped via r2 (`px`/`pxw`, no `af`/`aa`
needed — it's flat data): `{0, 31, 59, 90, 120, 151, 181, 212, 243, 273,
304, 334, 365}` — the standard cumulative-days-per-month table for a fixed
**365-day year with no leap years** (confirmed independently by
`GAMEWORLD_TICKS_PER_YEAR == 365 * GAMEWORLD_TICKS_PER_DAY` exactly, not
366 in any observed year). The month **name** table (retail `0x6c0d04`,
a 12-entry pointer array into a packed `"Jan\0Feb\0Mar\0…Dec\0"` blob,
4 bytes/entry — also live-dumped via r2) confirms the byte layout end to
end: index 6 → `"Jul"`, matching `clock`'s month byte at the new-game tick.

This closes the loop the epoch section's decode leaned on empirically:
`GAME_WORLD+0x0`/`+0x4` aren't independent state at all — they're **fully
derived from `tick`**, recomputed fresh once a day. Ported as a pure
function, `gameworld_date_from_tick()` (`src/worldtick.{c,h}`) — a fresh
scan over the 12-entry table rather than retail's stateful up/down walk
from a carried `month` (behavior-identical for every input, simpler, no
carried state needed) — host-tested against the new-game tick (exact
"1345-6-12") plus year/month-boundary edge cases (day-of-year 0, 30, 31,
364). `docs/decompiled/all.c` doesn't need touching for this — the whole
derivation came from one 142-byte function plus two flat-data dumps.

**Made a real, visible difference (pm81): the top-bar date is now LIVE.**
`findings/ingame-ui-frame.md`'s top-bar text section had hardcoded
`TOPBAR_DATE = "12.Jul 1345"` in `worldrender.c` because, at M2, nothing
ticked and the live formula wasn't found yet ("becomes relevant only when
sessions span a day boundary" — pre-pm79 that was permanently true).
With pm79's tick now running and this formula found, `worldrender_draw()`
takes `tick` and formats the date live via `topbar_fmt_date()` +
`TOPBAR_MONTH_ABBREV` (the same 12-entry table, English abbreviations).
Verified byte-identical to the old hardcoded string at the new-game tick,
both via `--render-town` (the static dev snapshot — seeded via
`gameworld_init_new_game()` so it still shows the right date, but not
ticking) and the live Start→INGAME path — pushed to the llm-feed
(`x4 NEAREST` crop of the rendered top bar, both paths). The population/
town/kontor strings are still hardcoded — no subsystem loads that data yet.

## `game_world_daily_economy@0x5315c0` — monthly per-town + daily/weekly per-office tick callee; confirms `+0x68`/`+0x74`/`+0x8`/`+0x18` against p3-lib (quirk #63)

`calendar_update_date@0x5310d0`'s case-0 sibling on the *other* side (`fn_005310d0();
fn_005315c0(is_new_week); fn_0054de90(); fn_00535450(tick);` — pm81's own
"next session" pick #1), `game_world_daily_economy@0x5315c0` (274 bytes) is exactly the pick
that was flagged "worth a quick look before committing" — and paid off far
past a quick look: a byte-level r2 read (Ghidra's decompile elides every
`this`-pointer setup for its four callees, rendering them as zero-argument
calls since they're all `__thiscall`s) turned into **the richest
GAME_WORLD field confirmation yet**, cross-checked exactly against
`p3-lib`'s independently-written `game_world.rs`/`town/mod.rs`/`office.rs`
(`/opt/src/ref/p3-lib`, already the source for quirks #57/#58/#61).

**Shape** (`this = GAME_WORLD`, `param_1 = is_new_week`):

```c
// Block A — gated on day-of-month==1 (packed clock's day byte, GAME_WORLD+0x0)
if (*this == 1)
    for (i = 0; i < town_count; i++)
        town_monthly_update@0x52a020(&towns[i]);              // this=town; monthly per-town step

// Block B — unconditional, every day
for (i = 0; i < town_count; i++) {
    town = &towns[i];
    for (office_idx = town->first_office_index;  // town+0x784
         office_idx < offices_count;              // GAME_WORLD+0x8
         office_idx = offices[office_idx].next_office_in_town) {  // office+0x2ca
        office_daily_wages@0x500820(&offices[office_idx]);       // this=office; daily per-office step
        if (is_new_week)
            office_weekly@0x5006f0(&offices[office_idx]);   // this=office; weekly per-office step
    }
    if (is_new_week) {
        avg = (town->f0x2d8*3 + town->f0x2dc*2 + town->f0x2e0) * town->b0x6f8 / 10;
        town_ledger_add@0x529f90(town, avg, 1);               // this=town; weekly per-town stat update
    }
}
```

(`towns`/`offices` here are `GAME_WORLD+0x68`/`+0x74`; the exact asm — not
just the Ghidra decompile — is in `docs/decompiled/by-address/5315c0.c`
plus a live r2 disassembly this session, since Ghidra's rendering shows
all four calls as zero-argument (`town_monthly_update@0x52a020(); office_daily_wages@0x500820();
office_weekly@0x5006f0(); town_ledger_add@0x529f90(arg, 1);`) — it silently drops the
`this`-pointer `mov ecx, ...` immediately preceding each `call`. See
quirk #63 for the general caveat: Ghidra can under-attribute a thiscall
receiver the same way it's previously been caught under-counting stack
args, just for a different register.)

**Every offset this function touches matches `p3-lib` exactly** — the
strongest cross-reference run yet, and it resolves three separate open
items from this doc's own "Still open" section in one pass:

| offset | this session (byte-level) | `p3-lib` (`/opt/src/ref/p3-lib/p3-api/src/…`) | match |
|---|---|---|---|
| `GAME_WORLD+0x08` | u16 loop-terminator bound | `game_world.rs get_offices_count()` reads `+0x08` (u16) | exact |
| `GAME_WORLD+0x10` | u32 bound, both blocks | `game_world.rs get_towns_count()` reads `+0x10` (u16) | same offset (port keeps the u32 read width the disassembly uses — see below) |
| `GAME_WORLD+0x68` | array ptr, stride `0x9f8`, walked `town_count` times | `game_world.rs get_town()`: `towns_address=get(0x68)`, `TOWN_SIZE=0x9F8` (`town/mod.rs`) | exact |
| `GAME_WORLD+0x74` | array ptr, stride `0x44c`, indexed by office index | `game_world.rs get_office()`: `base=get(0x74)`, `OFFICE_SIZE=0x44C` (`data/office.rs`) | exact |
| town `+0x784` | u16, linked-list head | `town/mod.rs get_first_office_index()` reads `+0x784` | exact |
| office `+0x2ca` | u16, linked-list "next" | `data/office.rs get_next_office_in_town_index()` reads `+0x2ca` | exact |

Two bonus resolutions this table implies, both flagged as open in this doc
before today:

- **`GAME_WORLD+0x68` is independently confirmed a *second* way**: it's
  exactly `0x006DE4A0 + 0x68 = 0x006DE508` — `findings/save-load.md`'s
  already-documented `0x6de508` ("towns array, stride `0x9f8`"),
  found by a wholly different RE effort (the save/load work, not the tick
  work). Same address, same stride, a third independent source.
- **`GAME_WORLD+0x18`**, previously an open "offices/towns?" ambiguity
  from `p3-api`'s own doc comment, is p3-lib's `get_raw_town_ids()` — a
  **40-entry inline `TownId` array**, not a pointer at all. Not touched by
  `game_world_daily_economy@0x5315c0`, so not independently re-confirmed this session, but the
  ambiguity is resolved by simply reading `p3-lib` more carefully.

**This closes the `entity_count`/`town_count` discrepancy this doc has
flagged since the pm75-77 struct-layout work**: `GAME_WORLD+0x10` is the
**town count**, full stop — not a generically-named "entity count" that
happened to also bound towns. Renamed throughout the port:
`gameworld_t.entity_count` → `.town_count` (mechanical, mirrors quirk
#61's `count_a`→`merchant_count` precedent), plus two new fields for the
now-confirmed arrays: `.offices_count` (`+0x8`), `.towns` (`+0x68`,
`GAMEWORLD_TOWN_STRIDE=0x9f8`), `.offices` (`+0x74`,
`GAMEWORLD_OFFICE_STRIDE=0x44c`) — `src/worldtick.{c,h}`,
`tests/test_worldtick.c`. All three new/renamed fields default NULL/zero
and stay inert: same "no subsystem populates this yet" boundary as
`merchants`/`merchant_count` since quirk #61, now extended to towns and
offices too.

### FULLY RE'd AND PORTED (pm111, quirk #96) — the daily economy tick

The blocker this section flagged — *"the port has no runtime town/office
data model at all"* — is GONE: the save-load campaign (pm108-110,
`save-game-format.md`) now loads the full `0x9f8` town / `0x44c` office /
`0x650` merchant byte-image records into `worldstate`, at the exact retail
strides `game_world_daily_economy@0x5315c0` walks (`gameworld_t.towns/.offices/.merchants`). So
the four callees were byte-decoded and the whole cluster ported:
**`src/econ_tick.{c,h}`** (`tests/test_econ_tick.c`, 49 checks). It operates
directly on the loaded byte images — no re-modeling, byte image stays the
ground truth. Wired as the `worldtick_hooks_t.fn_005315c0` hook (bound to
the live `gameworld_t` via `econ_tick_bind`); runs once per game-day over
the loaded world.

**What the cluster actually does — the office→merchant income pipe:**

- **`office_daily_wages@0x500820` daily/office** (`econ_tick_office_daily`): the core
  income accrual. `inc = (office+0x2d2 + office+0x2d4 + 1) * W` where
  `W = towns[office+0x2c6].u16@0x2c6` (a per-unit rate read from the
  office's *town*; note office+0x2c6 is a **byte town-index**, town+0x2c6 a
  **u16 rate** — same offset, different meaning in the two record types).
  `inc` accumulates into the owning merchant's turnover pair
  (`merchant+0x4a4`/`+0x4a8`, owner = office+0x2c4) and the office's weekly
  window `office+0x438`; a second term `office+0x2d4 * W` → `merchant+0x4d4`.
- **`office_weekly@0x5006f0` weekly/office** (`econ_tick_office_weekly`): rolls each
  this-week accumulator slot into its last-week twin (dst = src+4; the
  pairs are `{0x418,0x41c} {0x420,0x424} {0x428,0x42c} {0x430,0x434}
  {0x438,0x43c} {0x440,0x444}` + the u16 `{0x0,0x2}`), **halves**
  `office+0x438` (signed, toward zero) and feeds the half into the office's
  town ledger as category 0, then zeroes the this-week slots. Resolves this
  section's old `town_ledger_add@0x529f90`-`this`-ambiguity: `this` is the office's
  **town** (`towns[office+0x2c6]`), not the office.
- **`town_ledger_add@0x529f90`** (`econ_tick_town_stat`): the categorized town ledger.
  `amount` → `town+0x704+cat*4` (cat < 0xb); cat < 5 also adds to the
  running total `town+0x700`, cat 5..10 subtract; **cat==2** additionally
  maintains a ~84-day windowed sum `town+0x6f4` whose last-update day-stamp
  packs into `town+0x6f8`'s **high 3 bytes** (low byte = the weekly-average
  weight `W2`, preserved). So the old "weighted-average" note was on the
  right track but incomplete: the driver's weekly per-town stat is
  `avg = (3*town+0x2d8 + 2*town+0x2dc + town+0x2e0) * W2 / 10` (32-bit; the
  `*10/100` is a magic /100 of the `*10`), fed as category 1.
- **`town_monthly_update@0x52a020` monthly/town** (`econ_tick_town_monthly`, day-of-month
  == 1): if the town's special merchant (`town+0x6f1`) is valid and the
  town balance `(town+0x754 - town+0x73c - town+0x710 + town+0x728) > 0`,
  decays that merchant's per-town standing float by `balance/2`; then rolls
  the 11-dword this-month ledger `town+0x704..` into last-month
  `town+0x730..` (`+0x2c` ahead), zeroing the source. The roll writes
  `town+0x754` (a balance input) from `town+0x728` — but only after the
  balance is read, so order matters (the port matches).
- **`merchant_decay_mayor_standing@0x4f9220`** (`econ_merchant_favour_decay`): `*(float*)(merchant +
  0x120 + slot*0xc) -= (amount >= 1e6 ? 10.0 : amount*0.0001)`. NB this
  decays `merchant+0x120+town*12` — the dword **before**
  `trade_book.md`'s per-(merchant,town) FAVOUR at `+0x124+town*12`: a
  distinct field in the same 3-dword-per-town record (monthly standing
  decay vs trade favour), not the same float.
  **Why the corpus never reaches it (2026-11-14):** `town+0x6f1` is the
  town's MAYOR (written by the election `0x528e60`, called from `0x4dbb00`,
  and by op 0x46 — a vacant post taken by a merchant of home rank ≥ 5;
  `0x5286e0` resets it to 0xff). In the corpus's 1,560 monthly calls the gate
  never passed (no mayor, or a balance ≤ 0; which one is not yet read). A hook needs a save with
  a mayor: a campaign entry that starts with one, or a year passing
  (an election).
  **A year of elections (rd-year-1/2, 2026-11-14):** each election is a type-2 timer record (pool `0x6dd73c`: +0 due,
  +8 day of year, +14 town, +15 day, +16 month), rescheduled a year on by `0x4dbb00` after `0x528e60`. Only 12 towns
  hold one (6, 20, 19, 17, 8, 10, 21, 16, 15, 5, 9, 18). Candidates (`0x528cf0`): home town = the town, in its guild
  (merchant+0x468 bit), home rank ≥ 5, `0x4f9360`. With none, four placeholders 0xff / 0xfe / 0xfd / 0xfc are weighed
  `byte_6737B4` {59, 65, 70, 80} + noise ≤ 31, so **0xfc always wins** — and fails the monthly gate (< merchant count).
  In 1345–46 no merchant passed home rank 4: every election gave 0xfc, no letter (the type-56 notice needs a real
  winner). `town+0x6f3` = consecutive re-elections of the same winner (new → 0, same → +1, wraps past 250 to 0xfa).
  A real mayor needs a merchant of home rank ≥ 5 in the guild (a long game, a rich campaign start) or op 0x46.

**Validated** (`tests/test_econ_tick.c`): every sub-step's arithmetic +
field targets asserted to the byte on synthetic records, then the **live
missav\1.pat**: one daily tick over the loaded economy yields exactly the
independently-summed office income (**1480 gold/day** across 24 towns / 64
offices / 37 merchants), every office `+0x438` rises by its own income, each
merchant's turnover pair + `+0x4d4` match the summed income, and unrelated
state (town stocks, merchant gold) is untouched. **Live in the drop-in**
(`--load-missav 1 --econ-warp 30`): 30 game-days of the loaded mission-1
economy → merchant 0's turnover `2920 → 4120` (+1200 office income),
date `13 May → 12 Jun 1300` — the first time the ported world sim *evolves*
loaded state, not just ticks the clock. Quirk #96.

> 📍 `docs/decompiled/by-address/{5315c0,52a020,500820,5006f0,529f90,4f9220}.c`
> (Ghidra) + byte-level `r2 -q -c 'af @ 0x<va>; pdf @ 0x<va>'` (resolves the
> elided `__thiscall` `this`-setups). `/opt/src/ref/p3-lib/p3-api/src/
> {game_world,town/mod,data/office,data/storage}.rs`. Port:
> `src/econ_tick.{c,h}`, `tests/test_econ_tick.c`; wired in `main.c`
> (`econ_tick_bind` + the `fn_005315c0` hook + `--econ-warp`). Quirks #63
> (the GAME_WORLD offsets) + #96 (the cluster).

## `presence_daily@0x535450` — an 8-slot merchant office-presence tracker + a 40-town/16-day rolling history (quirk #64)

The fourth and last case-0 (once/day) callee (`fn_00535450(tick)`,
`this = GAME_WORLD+0xe8` per the existing header comment — a sub-object,
call it `SUBOBJ`), 466 bytes, the biggest of the four. A byte-level r2
read (Ghidra's decompile is usable here — no elided receivers this time,
since the two accessor calls it makes are into already-familiar territory)
confirms a self-consistent two-part layout, and its own accessor calls
give the `+0x74`/`+0x8` offices confirmation (quirk #63) a *second*,
independent source.

**Part 1 — `SUBOBJ+0x0`..`+0x9FF`: a per-town, 16-day rolling history.**
For each of `town_count` towns (`GAME_WORLD+0x10`, the array at `+0x68`,
both already confirmed quirk #63), copy a raw dword from `town+0x2c8`
into `SUBOBJ + town_index*0x40 + ((tick>>8)&0xf)*4` — a 16-slot ring
buffer per town, indexed by day-count mod 16, refreshed once per day. A
bit-sanitize runs on the copied value first: if bits `0x7c0000` (5 bits,
18-22) read `>= 0x600000` as an unsigned compare, bit `0x20000` (bit 17)
is cleared before the store. `town+0x2c8` isn't independently named by
`p3-lib` (nearby `get_town_id()` is `+0x2c1`, a different byte), so its
identity stays unconfirmed — a per-town metric with some kind of clamped/
sanitized encoded sub-field is all this reveals. **This block's own size
is a clean structural check**: 40 towns (the fixed max roster size —
`GAME_WORLD+0x18`'s `raw_town_ids[40]`, quirk #63) × `0x40` bytes =
exactly `0xa00`, which is precisely where Part 2 starts. Three independent
things now agree on "40": the inline `TownId` array, this history block's
implicit town cap, and (below) the per-slot buffer allocation size.

**Part 2 — `SUBOBJ+0xa00`..`+0xa27`: up to 8 concurrently-tracked
merchants.** Two parallel 8-entry arrays: `+0xa00` is 8 bytes (a tracked
merchant's index, or `0xff` as an empty-slot sentinel), `+0xa08` is 8
pointers (each to a per-slot allocated buffer). Once per day, for each of
the 8 slots holding a valid index (`< merchant_count`, `GAME_WORLD+0xa`,
quirk #61):

- Fetch the merchant record (`merchant_at@0x5303c0`, the confirmed quirk #61
  accessor) and check `merchant+8` (u16) `== 0` — the same "active" flag
  `stats_daily@0x54de90` already reads on every merchant.
- **If active:** increment *every* town's byte in this slot's buffer by 1
  (an aging/staleness counter), then walk this merchant's own offices —
  `merchant+0xc` (first office index) through `office_at@0x530400` (see below),
  chained via each office's `+0x2c8` ("next office of same merchant" —
  `p3-lib`'s `get_next_office_of_merchant_index()`, already an exact match
  in the `game_world_daily_economy@0x5315c0` write-up, now confirmed again by a second,
  independent call site) — and **zero** the buffer byte at index
  `office+0x2c6` for each one. `+0x2c6` isn't named by `p3-lib` (it sits
  between the named `+0x2c4` `merchant_index` and `+0x2c8`
  `next_office_of_merchant_index`), but reading it as "which town this
  office is in" is the only interpretation that makes the zero-on-presence
  / increment-on-absence logic coherent. Net effect: **a per-(tracked
  merchant, town) counter of consecutive days with no office there** —
  reset to 0 the instant the merchant re-opens one, growing by 1 every day
  they don't have one. Finishes with `presence_decay_town@0x535630(buffer, ...)` —
  **RESOLVED this session, see §"`presence_decay_town@0x535630`" below**: the "second
  register argument" is a dead/redundant `this` reload, and the callee
  applies a proximity-decay + 15-ceiling saturation pass (quirk #65).
- **If inactive** (`merchant+8 != 0`): reset the slot (`0xff`) and free
  its buffer (`0x64f7e2`, confirmed an 11-byte thin wrapper around
  `0x63a1b6` — the CRT `free()`, pairing with `0x64f7b9`'s
  malloc-wrapper from the `stats_daily@0x54de90` write-up).

A final pass scans **all** `merchant_count` merchants (not just the 8
slots): any that are active but not already occupying a slot claim the
first free one (if any), getting a fresh `0x28`-byte (**40** — the same
town cap as Part 1) buffer allocated and filled with the byte value
`0x0f` (15, not 0 or 0xff — a deliberate non-trivial baseline, presumably
some grace-period constant the unread `presence_decay_town@0x535630` compares against).

**`office_at@0x530400` (40 bytes) is the `+0x74`/`+0x8` offices accessor,
confirmed a second, independent way:**

```c
int office_at@0x530400(int office_index) {   // this = GAME_WORLD
    if ((ushort)office_index >= *(ushort *)(this + 8))   // offices_count
        return 0;
    return office_index * 0x44c + *(int *)(this + 0x74); // offices array
}
```

Bounds-checked (returns 0/NULL out of range) — a stricter sibling of
`merchant_at@0x5303c0`'s unchecked merchant accessor. Same offsets, same stride
(`0x44c`) `game_world_daily_economy@0x5315c0` already confirmed against `p3-lib`'s
`get_office()` — this is corroborating evidence from an unrelated call
site, not a new fact, but it's a clean second data point for quirk #63.

**Reads overall as a per-player merchant office-presence tracker.** The
hard cap of 8 concurrently-tracked merchants lines up with Patrician 3's
well-known max player/competitor roster (1 human + up to 7 AI), which
makes "track office presence for the merchants that matter, not the full
NPC merchant population" a coherent product reason for the cap — plausible
but not independently confirmed by `p3-lib`. The per-town "days absent"
counters this produces are a natural input to AI expansion/withdrawal
decisions or a UI display; the bundled 16-day town-level history (Part 1)
looks like a separate mechanism (perhaps feeding a trend graph) that just
happens to share this callee's once-a-day timing.

### FULLY RE'd AND PORTED (pm112, quirk #97) — the office-presence tracker

The blocker this section flagged — *"`SUBOBJ` isn't modeled ... it needs the
same missing merchant/town/office runtime data model"* — is GONE, exactly as
it was for the economy tick (quirk #96): the save-load campaign (pm108-110)
already loads **all** of this callee's inputs. `worldsave.c`'s `gwblob_read`
(`presence_read@0x5351d0`) writes the SUBOBJ image (`gw[0xe8..0xaf0]` = the 0xa00
history + the 8 slot-index bytes) and the 8 per-slot `0x28` aging buffers
(`wsv.blk28[]`, gate = index != 0xff); the town-distance matrix goes to
`wsv.town_dist`; the towns/offices/merchants arrays are the same ones
`game_world_daily_economy@0x5315c0` walks. So the tracker was byte-decoded and ported:
**`src/mtrack.{c,h}`** (`tests/test_mtrack.c`, 31 checks). `worldstate.c`
copies the SUBOBJ/buffers/matrix into `mtrack_t` before it frees `wsv`;
`main.c` installs `mtrack_hook_00535450` in `worldtick_hooks_t.fn_00535450`
(the case-0 slot the dispatcher already calls right after `fn_005315c0`, in
retail order) and binds the live world on `--load-missav`.

**Faithful boundary (the one real port deviation):** retail holds the 8
per-slot buffers as heap pointers at `SUBOBJ+0xa08` and `malloc`/`free`s
them (`0x64f7b9`/`0x64f7e2`); the port inlines them as
`slot_buf[8][0x28]` and treats `slot_index[i] == 0xff` (or `>=
merchant_count`) as "free". A freed-then-reclaimed slot is `memset(0x0f)` on
reclaim in **both**, so no stale content leaks — behavior-identical. The
malloc-fail branch (retail leaves the slot un-assigned on OOM) collapses to
the always-succeeds path, which is what a fixed array always takes.

**Validated** (`tests/test_mtrack.c`): synthetic byte-exact per behavior
(the history bit-sanitize, `mtrack_dist`, the saturation pass, slot aging +
office-zeroing, inactive release, free-slot assignment), then the **live
missav\1.pat** through the full worldstate chain: four daily passes, then
Part 1's history matches `sanitize(town+0x2c8)` for every town, every
non-free slot indexes an active merchant, the tracked count is `min(8,
active)`, and each tracked merchant's buffer reads **0 exactly at the towns
where it has an office** (walked independently) and **> 0 elsewhere**. At
mission-1 start exactly **one** merchant is active (the player, `merchant+8
== 0`); the AI competitors are dormant (`+8 != 0`) and start being tracked
as the mission activates them — so the 8-slot machinery is real but lightly
exercised at t=0 (the multi-slot assignment path is covered synthetically).
Quirk #97.

> 📍 `docs/decompiled/by-address/{535450,535630,531b70,530400}.c` +
> byte-level r2 (`af @ 0x535450; pdf @ 0x535450`; every constant —
> `0xa00`/`0xa08`/`0x2c8`/`0x2c6`/`0x9f8`/`0x28`/`0x7c0000`/`0x600000`/
> `0xfffdffff` — a literal in the disassembly). Port: `src/mtrack.{c,h}`,
> `tests/test_mtrack.c`; plumbing in `src/worldstate.{c,h}`; wired in
> `main.c` (`mtrack_bind` + the `fn_00535450` hook + `--econ-warp`). Quirk
> #64 (the RE) + #97 (the port).

> 📍 `docs/decompiled/by-address/{535450,530400}.c` +
> `docs/decompiled/all.c` (`0x64f7e2`, `0x64f7b9` — both already
> cited quirk #61). This session's r2 disassembly of both `0x535450` and
> `0x530400`. `/opt/src/ref/p3-lib/p3-api/src/data/office.rs`
> (`get_next_office_of_merchant_index`, already cited quirk #63). Quirk
> #64 (`findings/engine-quirks.md`).

## `presence_decay_town@0x535630` — the merchant-tracker's proximity-decay + saturation pass; resolves "why 15" + a new `GAME_WORLD+0x6c` matrix (quirk #65)

Follow-on to `presence_daily@0x535450` (quirk #64, same day): its own callee,
previously flagged "a natural next read but out of scope." 97 bytes.
Ghidra's decompile is faithful this time (single `param_1`, no elided
receiver) — but pm83's write-up flagged an open loose end at the *call
site*: a "second register argument (some saved local)" feeding the call,
not analyzed. Resolving that needed a byte-level r2 read of both
`presence_decay_town@0x535630` and the `0x535450` call site.

**Confirmed a plain 1-argument free function, not a method.** `ret 4`:
one stack argument, the per-slot 40-byte buffer pointer. No `this` — its
first instruction overwrites `ecx` with `0x6de4b0` (== `GAME_WORLD+
0x10`, `town_count`), reading `GAME_WORLD` fields through the same
fixed-address globals `presence_daily@0x535450` itself uses rather than through a
passed pointer — consistent with `GAME_WORLD` being a fixed-address
singleton: any function can address its fields via `this+off` *or* the
bare `DAT_<addr>` constant, and the compiler picks whichever it likes.

**The "second register argument" is a dead load, not a real parameter.**
At the call site (`presence_daily@0x535450`, `0x535546`), `ecx` is reloaded from
`[esp+0x10]` — a stack spill of the original incoming `this`
(`GAME_WORLD+0xe8`, pushed at function entry, `push ecx` @ `0x535450`) —
immediately before the `call`. But `presence_decay_town@0x535630` clobbers `ecx` as its
very first instruction, so that load is provably unused. The *meaningful*
second read of that same stack slot is the instruction right *after* the
call returns (`mov edi,[esp+0x10]`), which restores `edi` — temporarily
repurposed inside `presence_daily@0x535450`'s own "active merchant" branch as a raw
buffer pointer (`mov edi,[esi]` @ `0x535509`) — back to `this` for the
caller's next loop iteration. Both instructions target the identical
stack slot (`esp` returns to its pre-call value once `presence_decay_town@0x535630`'s own
`ret 4` cleans its one argument); the load-before-call is just redundant
"reload `this` before a call" codegen that happens not to matter here,
not a hidden parameter.

**The algorithm: propagate proximity coverage, then saturate.** For each
town `A` (`0..town_count`) where the buffer already reads 0 (per
`presence_daily@0x535450`'s zero-on-presence write — town `A` currently has one of
this merchant's offices), scan every town `B` and call
`town_distance@0x531b70(GAME_WORLD, A, B)` — a small (45-byte) new accessor that
bounds-checks both indices against `town_count` (`GAME_WORLD+0x10`) and
returns a byte from `*(GAME_WORLD+0x6c)[A * town_count + B]`: a
**`town_count`×`town_count` row-major byte matrix, not previously named
anywhere in this port or in `p3-lib`.** The byte decays to a 1-16 bucket
(`(raw>>4)+1`) and, if smaller than `B`'s current counter, overwrites it
— so a town within the matrix's "close" range of an actual office is
treated as less-stale than its own pure aging counter says (self-distance
never wins outright: `A`'s own decayed value bottoms out at 1, never
`< 0`). Towns with no current presence (buffer byte `!= 0`) instead just
get clamped to 15 if `presence_daily@0x535450`'s daily `+1` pushed them over it:

```c
// this session's transcription — GAME_WORLD read via fixed globals, no `this` arg
void presence_decay_town@0x535630(uint8_t *buffer /* per-slot, town_count-ish bytes */) {
    uint32_t town_count = GAME_WORLD.town_count;              // 0x6de4b0
    for (uint32_t a = 0; a < town_count; a++) {
        if (buffer[a] == 0) {
            for (uint32_t b = 0; b < town_count; b++) {
                uint8_t raw = town_distance@0x531b70(a, b);              // GAME_WORLD+0x6c[a*town_count+b]
                uint8_t decayed = (raw >> 4) + 1;               // 1..16
                if (decayed < buffer[b]) buffer[b] = decayed;
            }
        } else if (buffer[a] > 15) {
            buffer[a] = 15;
        }
    }
}
```

**This closes pm83's "why 15, not 0" question**: 15 is exactly this
function's saturation ceiling, so `presence_daily@0x535450`'s "final pass" seeding a
freshly-tracked merchant's buffer with 15 (via `0x639f20`, confirmed
this session as the CRT `memset` — `rep stosd` dword-fill plus a byte
tail loop, `cdecl` cleanup, the standard MSVC intrinsic shape) means a new
merchant simply starts pre-saturated at the ceiling this function would
clamp it to anyway — no separate "just initialized" branch needed
anywhere.

**`GAME_WORLD+0x6c` and `town_distance@0x531b70` are new — not confirmed by
`p3-lib`.** Every other `GAME_WORLD` offset the case-0 quartet touched
(`+0x8`, `+0x10`, `+0x18`, `+0x68`, `+0x74`, `+0x78`, `+0xa`) had an exact
`p3-lib` match; `+0x6c` doesn't (checked `game_world.rs` directly — no
field between the documented `+0x18` and `+0x68`). Plausibly an
inter-town distance/cost table (a "coverage radius" decay is the natural
fit for a byte matrix gating this kind of logic), but that's a guess from
usage, not an independently confirmed identity — left as an open question
below rather than asserted as fact.

**PORTED (pm112, quirk #97)** — `mtrack_saturate()` in `src/mtrack.c`, with
`GAME_WORLD+0x6c` (the matrix) mapped out of the save (`wsv.town_dist` ->
`mtrack_t.town_dist`) and `town_distance@0x531b70` ported as `mtrack_dist()`. Now that
`presence_daily@0x535450` consumes it (above), the matrix is no longer speculative — it
is a loaded, read-only input, so it lives in `mtrack_t` (not `gameworld_t`,
which stays the lean tick-dispatch struct). Host-tested including the
NULL-matrix degrade path (every lookup reads `0xff` -> decayed `16` never
wins -> the buffer is only clamped to 15). See the PORTED subsection under
`presence_daily@0x535450` above.

> 📍 `docs/decompiled/by-address/{535630,531b70}.c`. This session's r2
> disassembly: `pdf @ 0x535630`, `pdf @ 0x531b70`, and a linear `pD 466 @
> 0x535450` re-read (`docs/decompiled/by-address/535450.c`'s own Ghidra
> decompile elides the call-site `this`-reload the same way quirk #63
> found elsewhere — needed the byte-level read to resolve it).
> `/opt/src/ref/p3-lib/p3-api/{game_world.rs,data/office.rs,town/mod.rs}`
> checked for `GAME_WORLD+0x6c`/`town+0x2c8`/`office+0x2c6` — none
> independently named (unlike every other offset this quartet touched).
> Quirk #65 (`findings/engine-quirks.md`).

## `town_side_tick@0x633a90` — the every-tick per-town object lifecycle wrapper; its own callee is a ~6.7 KB economic-tick function, deliberately out of scope (quirk #66)

First callee RE'd **outside case-0** — the case-0 quartet (quirks #61-#65)
is fully exhausted, so this session picked the next cheapest candidate
from the "every tick, unconditionally" block (`src/worldtick.h`'s dispatch
comment): `town_side_tick@0x633a90`, called once per town every single tick (not
gated on a day/week boundary like the quartet), `this = *(u32*)0x6df270 +
i*0x1024` for `i` in `[0, gw->town_count)` — a stride-`0x1024` array whose
*base pointer* lives at fixed global `0x6df270`, distinct from the
`towns` array at `GAME_WORLD+0x68` (different base, different stride:
`0x1024` vs `0x9f8`). Not named by `p3-lib` (checked — no `0x6df270`
reference anywhere in the crate).

**`town_side_tick@0x633a90` itself (68 bytes) is a plain optional-sub-object
lifecycle wrapper — fully shaped, byte-verified.** `ret` (bare, zero
stack args — Ghidra's `void town_side_tick@0x633a90(void)` is accurate here, unlike
the last two sessions' elided-receiver cases). Reads as:

```c
void town_side_tick@0x633a90(void) {              // this = &slot[i], slot stride 0x1024
    void *sub = this->at_0x8;          // +0x8: an optional sub-object pointer
    if (sub == NULL) return;
    siege_tick@0x6281f0(/* this=sub */);      // tick the sub-object (see below)
    bool keep = siege_is_active@0x629c30(/* this=sub */);
    if (!keep && sub->at_0x3a == 0) {  // re-read; free() requires BOTH
        siege_dtor@0x6278e0(/* this=sub */);  // reset/finalize (see below)
        0x64f7e2(sub);             // free() — confirmed wrapper, quirk #61/#64
        this->at_0x8 = NULL;
    }
}
```

`siege_is_active@0x629c30` (33 bytes, fully read) is a small keep-alive predicate:
`sub+0x3a != 0 ? (sub+0x6a < sub+0x3a) : (sub+0x21e != 0)` — a `u16`
countdown at `+0x3a` gates which of two fields decides "still busy".
Combined with `town_side_tick@0x633a90`'s own direct re-check of `sub+0x3a`, the
**actual free condition collapses to `sub+0x3a == 0 AND sub+0x21e == 0`**
— no active countdown *and* whatever `+0x21e` tracks reads zero too
(usage elsewhere suggests a count or capacity field, not confirmed
which). `siege_dtor@0x6278e0` is a 5-byte thunk to `siege_reset@0x627f70` — a long,
mechanical all-zero reset (dozens of fields, plus freeing two more
owned buffers via already-confirmed `0x63a1b6`/`0x64f7e2`) that
reads exactly like a destructor called before the final `free()`.

**`sub` reads as a per-town trading-office/depot economic actor — not
independently confirmed, inferred from field usage.** It carries its own
town-index backreference (`sub+0x5d3`, a byte used as `*0x9f8 +
0x6de508` — i.e. an index into the *real* towns array, quirk #63's
`+0x68`), several fixed-size sub-arrays whose reset loop bounds are
directly visible in `siege_reset@0x627f70` (40, 22, 18, 15, and 6 entries at
`+0x1f`/`+0x47`/`+0x5d`/`+0x6f`/`+0x7e` respectively — plausibly per-ware
or per-ship-class slots), and a price-setting/ship-dispatch/news-event
call pattern (`town_view_spawn_creature@0x590610` — a 101-byte factory called with class codes
8/9/10/11, storing a returned handle into one of those sub-arrays;
`siege_set_goal@0x62b860`/`siege_release_engine_tiles@0x62dd70`, a 256+562-byte pair shaped just like
`stats_daily@0x54de90`'s news-queue pair but **not the same functions** — a
distinct queue/event mechanism, not yet analyzed).

**`siege_tick@0x6281f0` (6713 bytes) — the actual per-tick work — is
deliberately NOT further analyzed this session.** It dwarfs every
function this whole tick campaign has touched (~12× `game_world_advance@0x530e80`, the
548-byte tick catch-up dispatcher itself); Ghidra's decompile alone is
~900 lines of dense
bit-twiddled field accesses with no recovered structure. Fully RE'ing it
is realistically a multi-session project on its own, same conclusion
already reached for `stats_daily@0x54de90`'s callees and the other every-tick
side functions (`ships_tick@0x506720` 5519B, `sched_run_due@0x4d85c0` 1126B,
`ship_view_tick@0x613da0` 701B, `battle_mgr_tick@0x6127c0` 354B — still black boxes). Recorded
here as groundwork, not a finding: whoever picks this up next should
expect the biggest single RE effort in the tick subsystem so far.

**Not ported, no source changes.** `worldtick_hooks_t::fn_00633a90`
stays a `NULL` hook — same boundary as the case-0 quartet, plus this
session's own new one: no per-town office/depot data model exists either
(distinct from, and in addition to, the missing merchant/town/office
model blocking quirks #61/#63/#64/#65).

> 📍 `docs/decompiled/by-address/{633a90,629c30,6278e0,6281f0,590610,
> 62b860,62dd70}.c`. This session's r2 disassembly: `pdf @ 0x633a90`
> (confirmed bare `ret`, no elided receiver). `/opt/src/ref/p3-lib`
> checked for `0x6df270` — no match. Quirk #66 (`findings/
> engine-quirks.md`).

## `battle_mgr_tick@0x6127c0` — "Class11" tick: a countdown-timer-list GC + a UI-readiness dispatch gate; p3-lib's "calculate_game_time" label doesn't match the bytes (quirk #67)

> **Update (pm110):** the Class11 singleton's SERIALIZED state is the
> `.pat` sixth sub-block (`battle_mgr_save_read@0x611ae0`) — now PORTED as
> `worldsave_aiplayers_read` (`src/worldsave.{c,h}`, quirk #93). The
> fixtures identify Class11's player objects as the PIRATE controllers
> (per-ship unit chains + a manager-level pirate↔prey ship-relation
> table at +0xc30); see `save-game-format.md` block 6.

Second callee shaped outside case-0, same session as `town_side_tick@0x633a90`
(quirk #66) — the next-cheapest candidate from the "every tick,
unconditionally" block, `ecx=0x6e55d0; battle_mgr_tick@0x6127c0(1)` (the `0x6e55d0`
`this` was already independently r2-confirmed as a literal at the
`game_world_advance@0x530e80` call site, not re-derived this session). Picked partly
because it already had external scaffolding: `p3-lib` independently
hooks the *exact* call site (`HOOK1_ADDRESS = 0x00531036`, commented
`// Class11 tick`, landing precisely inside `game_world_advance@0x530e80`'s body) —
a genuine cross-confirmation of the call site from an unrelated RE
effort, matching this port's own dispatch trace exactly.

**But `p3-lib`'s own label for the callee itself is a local-variable
name, not a confirmed identity — and a byte-level read says it's
wrong.** `p3-agent/src/ffi.rs` names its trampoline's original-function
binding `calculate_game_time_orig`. Nothing in `battle_mgr_tick@0x6127c0`'s 354
bytes touches `GAME_WORLD`, a clock/date field, or any calendar
arithmetic. r2-confirmed `ret 4` (`__thiscall`, one stack arg — Ghidra's
`char param_1` is accurate); the function is two unrelated mechanisms
back to back:

**Part 1 (gated on `param_1 != 0`, always true from the tick dispatch —
byte-verified against Ghidra's decompile, register-precise): a
countdown-timer list with in-place eviction and whole-array GC.**
`this+0xc34` = an outer count `N`; `this+0xc30` = a pointer to `N`
stride-`0xc` (12-byte) records, each `[inner_ptr: ptr, _unknown: dword,
inner_count: dword]`. For every outer record's `inner_count` entries
(stride 8: `[dword @ +0, byte countdown @ +4]`): if the countdown byte
is `<= 1`, evict it (swap the last live entry's both fields into this
slot, decrement `inner_count`, re-examine the same index next
iteration — a standard swap-remove); else decrement the countdown byte
and mark "at least one entry survived this pass" (a flag threaded
through both loops). After the full sweep, if the outer array was
non-empty but *nothing* survived anywhere, free the whole outer array
(`0x63a1b6`, the already-confirmed CRT `free()`) and zero both
fields. Reads as a generic short-lived countdown/expiry list — ticked
once per game-tick, evicted individually, garbage-collected wholesale
once fully drained. Neither the outer "record" type nor what the
countdown protects is identified; no offset here matches anything else
this campaign has touched.

**Bonus, in passing: `op_init@0x535740` (already cited quirk #59 as an
"orthogonal" bracket call on `session_pace_world@0x546620`) is a blank-`Operation`-
record constructor, confirmed against `p3-lib`.** The call at this
function's entry (`lea ecx,[local_20_bytes]; call op_init@0x535740`) passes
the address of a **local stack variable**, not `this` — Ghidra's
decompile elides this receiver-substitution too (shows a bare
`op_init@0x535740();`), the same pattern quirk #63/#65/#66 keep finding.
`op_init@0x535740` writes exactly 20 bytes: `[0xffffffff, 0, 0, 0, 0]`.
`p3-lib`'s independently-written `Operation::to_raw(&self) -> [u8; 0x14]`
(`p3-api/src/operation.rs`) is exactly 20 bytes with the opcode in the
first dword — `0xffffffff` is a clean "no opcode" sentinel. So
`op_init@0x535740` is a **generic "construct a blank/invalid Operation
record" helper**, not tick-specific — consistent with quirk #59's
"orthogonal" read, just with a confirmed shape now. In `battle_mgr_tick@0x6127c0`
specifically, the local it constructs is never read again on any path
in this function (no enqueue call anywhere in these 354 bytes) — most
likely a compiler-emitted C++ scope-entry construction for a local the
source declares unconditionally but this compiled path never populates.

**Part 2 (unconditional, independent of `param_1`): a UI/mode-readiness
gate.** Gated on a flag byte `this+0x42c`. If set: call a virtual
method (vtable slot `0xc8`) on a **new, previously-unseen global
singleton pointer** `g_ui_dialog_parchment@0x6cbb10` (not referenced anywhere else in
this project — not `GAME_WORLD`, not `STATIC_OPERATIONS`). **If that
returns true:** check a byte-selector array on `this` itself
(`this[*(byte*)(this+0x42d)]`, i.e. `this`'s own leading dwords used as
a small pointer table indexed by a selector byte) — if the selected
slot is non-null, `return` immediately (skipping the trailing cleanup
below entirely — a genuine early exit, not a shared one). If null
instead, call vtable slot `0x118` on the `g_ui_dialog_parchment@0x6cbb10` object, then
fall through to cleanup. **If that first virtual call instead returns
false:** read a **plain data field** at `g_ui_dialog_parchment@0x6cbb10+0x5a4` and
compare it against a second new global constant (`0x66bdc0`,
statically `10` in the binary); only if equal, do the same
selector-indexed lookup and, if the slot is non-null, call vtable slot
`0x24` on it. Every path except the one early `return` finishes by
clearing both `this+0x42c` and `this+0x3fd`. Reads as: "if a UI/mode
change was requested, check whether some external manager is ready;
if so, either bail out (already pending) or arm it (vtable `0x118`); if
not ready but a *different* external state reads exactly `10`, fire a
distinct per-slot callback (vtable `0x24`) instead" — plausibly a
dialog/screen-transition readiness check, but `g_ui_dialog_parchment@0x6cbb10`'s class
isn't identified and its vtable isn't traced beyond these three call
sites.

**Not ported.** `worldtick_hooks_t::fn_006127c0` stays `NULL` — no
countdown-list or UI-readiness-gate data model exists in the port, and
(unlike the countdown list) the UI-readiness half looks render/dialog-
adjacent rather than simulation-adjacent, so it may never belong in
`worldtick.c` even once ported.

> 📍 `docs/decompiled/by-address/{6127c0,535740}.c`. This session's r2:
> `pdf @ 0x6127c0` (confirmed `ret 4`, traced every register through
> both loops), `afi @ 0x6127c0` (confirmed 354-byte boundary). `/opt/src/
> ref/p3-lib/p3-agent/src/lib.rs` (`HOOK1_ADDRESS = 0x531036`,
> `// Class11 tick`) and `p3-agent/src/ffi.rs` (`HANDLE_CLASS11_TICK`,
> `calculate_game_time_orig` — the label this session's byte read
> doesn't support). `/opt/src/ref/p3-lib/p3-api/src/operation.rs`
> (`Operation::to_raw`, `0x14`-byte layout, opcode-first). `docs/
> findings/engine-quirks.md` quirk #59 (`op_init@0x535740` first cited, as
> "orthogonal," from an unrelated call site). Quirk #67 (`findings/
> engine-quirks.md`).

## `expedition_town_daily@0x52d7d0` — a 15-slot `GAME_WORLD` sub-array, byte-exact adjacent to quirk #64's `SUBOBJ`; a town-wide aggregate driving a growth/decay pair and a tick-expiring record list (quirk #68)

Case 4's callee (376 bytes) — the cheapest of the remaining case-1/3/4/6/7
candidates pm86 shortlisted. Its receiver isn't `GAME_WORLD` itself
(unlike every case-0 callee): the dispatch site computes it from
`day_bucket` (see the precision fix above):

```
bucket8 = day_bucket >> 3;               // 0-31; case 4 only reached while bucket8 < 15
if (bucket8 < 0xf)
    expedition_town_daily@0x52d7d0(/* this = GAME_WORLD + 0xb10 + bucket8*0x2c */);
```

`esi + edi*0x2c + 0xb10` is a literal 3-instruction LEA chain
(`edi*5`, `edi + (edi*5)*2`, `esi + that*4 + 0xb10` — algebraically
`edi*44`), not a Ghidra inference. Fifteen fixed slots, each 0x2c (44)
bytes, embedded directly in `GAME_WORLD`, one slot serviced per 8-tick
window during roughly the first half of every day (`bucket8` 0-14; the
back half of the day, `bucket8` 15-31, services nothing here).

**Structural bonus: `+0xb10` is exactly where quirk #64's `SUBOBJ` ends.**
`SUBOBJ` (`GAME_WORLD+0xe8`) was independently sized at `0xa28` bytes
(`0xa00`-byte rolling history + `0x28`-byte 8-slot tracker) by a
completely unrelated call site (case 0, a different session). `0xe8 +
0xa28 = 0xb10` exactly — this session's new 15-slot array starts on the
byte where that one ends, zero gap. Two independently-derived offsets
agreeing to the byte is a good cross-check on both.

**The function itself, `this` = one slot (call it `SLOT`):**

1. **Sum a per-town field across every town.** `SLOT+5` isn't touched
   yet — first, unconditionally: `for town in towns: sum +=
   *(u32*)(town+0x2d4)`, iterating `0x6de4b0` times over
   `0x6de508`-based records stride `0x9f8`. Both globals are
   `GAME_WORLD+0x10`/`+0x68` (town_count/towns) accessed by their fixed
   absolute address rather than through a passed pointer — the same
   "reads `GAME_WORLD` through fixed-address aliases because `this` is a
   sub-object, not `GAME_WORLD`" shape quirk #65 already documented for
   `presence_decay_town@0x535630`, now recurring a third time. (`GAME_WORLD` sits at the
   fixed VA `0x6de4a0` — `+0x10 = 0x6de4b0`, `+0x68 = 0x6de508` — so this
   is arithmetic, not a new alias to prove.) `town+0x2d4` itself isn't
   independently named by `p3-lib` (checked, no hit) — a new, unidentified
   per-town field.
2. **Scale the sum by a type selector at `SLOT+5`.** A byte 0/1/2 picks a
   fixed divisor — `30.0`/`40.0`/`50.0` (three `double` constants at
   `0x6739c0`/`0x6739c8`/`0x6739d0`, decoded via `struct.unpack`, not
   guessed) — giving `delta = (int)(sum / divisor)`. Any other byte value
   skips this entirely (`delta = 0`). The int→double and double→int
   conversions round-trip through `0x63aae4`/`0x639c28` — both
   ≥ `0x630000`, i.e. **CRT tail, not engine code** (`0x639c28` is
   already confirmed the standard MSVC `__ftol` helper,
   `findings/winmain-and-bootstrap.md`); nothing new to RE here, just
   `(int)(sum / divisor)` in compiler-generated clothing.
3. **Shift `delta*200` between two clamped (source, dest) pairs.**
   `SLOT+0xc` (dest, clamped to a max) / `SLOT+0x14` (source, clamped to
   0), and independently `SLOT+0x10` (dest) / `SLOT+0x18` (source) — both
   pairs move the *same* `delta*200` and clamp against the *same*
   type-indexed max table (`0x673990[SLOT.type]`, read with the raw
   type byte, not just 0-2 — so the table has entries beyond the three
   divisor-bearing types too). Two parallel pairs undergoing an identical
   transfer; why two isn't identified.
4. **Walk an intrusive circular doubly-linked list at `SLOT+0x24`,
   evicting expired/depleted nodes.** Standard sentinel-headed
   `next`(+0)/`prev`(+4) unlink (`prev->next=next; next->prev=prev`),
   confirmed register-by-register, matching Ghidra's decompile exactly —
   no elided receiver this time. A node is evicted when **`node+0x14 <
   GAME_WORLD.tick`** (read via the same `0x6de4b4` fixed alias =
   `GAME_WORLD+0x14`, already named `tick` elsewhere in this doc —
   confirming this is a plain absolute-tick expiry stamp) **OR
   `node+0xc == 0`**. Removal frees the node (`0x64f7e2`, already
   confirmed the CRT `free()` wrapper, quirk #61/#64) and decrements two
   counters in lockstep (`SLOT+0x28` dword, `SLOT+0x1c` word — two
   separate counts for one list, not resolved). If a global singleton
   `g_ui_guild@0x6e5558` is non-NULL and its `+0x12fe` byte flag is set, removal
   also fires `ui_guild_contracts_changed@0x5c7810()` — **engine-proper** (`0x5c0000` band:
   scene-graph/game-mechanics/town-screens per `archive/ROADMAP.md`'s subsystem
   map), read as a UI/news notify callback, not further RE'd this
   session.

**Reads overall as a per-category world aggregate: a town-wide sum feeds
a bounded growth/decay counter, and a per-category list of tick-stamped
records gets swept for expiry (or depletion) once a day, optionally
notifying the UI.** Fifteen categories, a handful with a "growth divisor"
identity (0/1/2) and the rest inert for the pair-update step — a
world-event or price/news-index system is the shape that best fits, but
neither the categories nor `town+0x2d4`/`g_ui_guild@0x6e5558` are independently
confirmed (`p3-lib` has no hit for `0x2d4` on a town, checked). Recorded
as a shape, not an identity.

**Not ported.** `worldtick_hooks_t::fn_0052d7d0` stays `NULL` — no
15-slot data model exists, and (same as quirks #61/#63/#64/#65) the
per-town `+0x2d4` field needs the still-missing town data model regardless.
Its signature now documents the `this` derivation this session resolved
(mirroring `fn_00633a90`'s `entity_index` precedent — the call-site
arithmetic was always available, just not decoded until now):

```c
void (*fn_0052d7d0)(uint32_t bucket8);  /* retail this = GAME_WORLD+0xb10 + bucket8*0x2c (bucket8<15); quirk #68 */
```

> 📍 `docs/decompiled/by-address/52d7d0.c`. This session's r2:
> `pdf @ 0x530e80` (case 4's `this` LEA chain, byte-confirmed), `pdf @
> 0x52d7d0` (bare `ret`, zero stack args, confirmed `this`-only
> `__thiscall`; every offset above is a disassembly literal). `python3`
> `struct.unpack('>d', ...)` for the three divisor constants at
> `0x6739c0`/`0x6739c8`/`0x6739d0`. `/opt/src/ref/p3-lib` checked for
> `0x2d4` on a town struct — no hit. `findings/winmain-and-bootstrap.md`
> (`0x639c28` == `__ftol`, already confirmed). Quirk #61/#64
> (`0x64f7e2` == CRT `free()`, already confirmed). Quirk #65 (the
> fixed-address `GAME_WORLD`-alias pattern, recurring). Quirk #68
> (`findings/engine-quirks.md`).

## `prince_daily_tick@0x6349f0` — case 7's per-town "same-category conflict" gate before enqueueing a real Operation (opcode `0x8e`); structurally reaches only towns 0-31 (quirk #69)

Case 7's second callee (597 bytes) — same session as `expedition_town_daily@0x52d7d0`
(pm87 continuing into pm88). `r2 /r 0x6349f0` finds exactly **one** call
site in the whole binary: `game_world_advance@0x530e80`'s case 7, `this = *(u32*)0x6df270
+ bucket8*0x1024` (the quirk #66 array, `bucket8 = (tick&0xff)>>3`).
Since `bucket8` is only ever 0-31 (case 7 has no `case-6`-style `+0x100`
second pass the way case 1/6 share for merchants), **this function
structurally never reaches towns indexed 32+**, even though
`GAME_WORLD+0x18`'s inline roster (quirk #63) supports up to 40 — a real
gap, not a guess (single confirmed call site, exact index math).

**Confirms `slot+0x8` a second, independent way.** Before anything else,
`if (slot+0x8 != 0) siege_is_active@0x629c30(this=slot+0x8)` — the exact offset and
predicate `town_side_tick@0x633a90` (quirk #66) already reads as "optional
sub-object pointer." Ghidra elides the receiver reload again here (bare
`siege_is_active@0x629c30()` in the decompile) — the same "silently drops `this`
setups for thiscall callees" pattern quirk #63 named, recurring for the
fourth-plus time this campaign.

**Three day-of-month-gated calls open the function**, all `this=slot`,
none analyzed further this session (new leads, not shaped): unconditionally
`overland_process_due@0x636230()`; `prince_choose_goods@0x635220()` only when `GAME_WORLD+0x0 == 1`;
`prince_run_agreements@0x635440()` when `GAME_WORLD+0x0` is `8` or `22`. `GAME_WORLD+0x0`
is the **day-of-month** byte quirk #62 already fully derived
(`calendar_update_date@0x5310d0`) — this is the first call site this doc has found that
*reads* it rather than *writes* it, a nice close of that loop, though
the specific days (1st, 8th, 22nd) aren't otherwise explained.

**A weekly reset of the slot's own embedded Operation header.** On a
day-of-week boundary (`GAME_WORLD+0x4 % 7 == 0`), if the sub-object is
absent or `siege_is_active@0x629c30` says "not busy," `op_init@0x535740(this=slot)` —
the quirk #59/#67-confirmed "write a blank 20-byte Operation record"
helper — runs directly on `slot` itself (a **third** distinct receiver
for that helper: a local stack var in quirk #67, `sub` mid-function
below, now the slot's own base). The natural reading: **the slot's first
20 bytes (`+0x0`..`+0x13`) are themselves an embedded `Operation`
record** — consistent with a later read of `slot+0x0` as a "last
activity" timestamp/opcode dword (below).

**A per-town field this session already summed once, reused.** `slot+4`
holds this town's own index; `town[slot+4]+0x2d4` — quirk #68's mystery
field, read this time for a single town instead of summed across all —
feeds `uVar4 = (int)((0x1019 - 0x190000/field) / 0x32)` when the field is
`> 0x320` (800), else a flat `0x29` (41); the formula ranges roughly
41 (near the 800 floor) up to ~82 asymptotically as the field grows. A
byte at `g_game_options@0x6cc3e8+0x16` (0/1/2) scales it by ~0.7x/1x/1.5x.
`g_game_options@0x6cc3e8` itself is a heavily-referenced singleton (dozens of
unrelated functions touch it — a repo-wide grep hit, not traced to a
single owner); a 3-level 0/1/2 byte fits `subscreen-newgame.md`'s
documented difficulty setting, but that link isn't independently
confirmed.

**The scaled value decrements a per-slot countdown (`slot+0x1018`,
u16).** While there's enough left, it just decrements. Once it would
deplete, a **same-category mutual-exclusion scan** runs: for each of
`town_count` towns (index `b`), if that town looks "busy or recently
active" — its own sub-object non-NULL, or `GAME_WORLD.tick - slot[0] <=
0x1bff` (7167 ticks, ≈28 days; `slot[0]` being the embedded-Operation
timestamp/opcode dword above) — compare a **new, `p3-lib`-unknown
town-indexed table**, `0x6ddbc0[b*0x34]`, against this slot's own
town's entry. A match (or the search "budget," `difficulty+1`,
running out) arms a 1-tick retry cooldown and returns immediately,
generating nothing. Reaching the end of the town list clean — no match,
budget never exhausted, including the `town_count==0` case — resets the
countdown to 0 and falls through.

**On a clean scan, if a global gate (`0x6df31c`) is clear, a real
Operation gets built and enqueued.** `op_init@0x535740(&local)` builds
another blank record (yet another receiver — this time a fresh stack
temp), then the opcode dword is overwritten to **`0x8e`** (142 — not in
`p3-lib`'s `Operation` enum, which only names opcodes up to `0x5b`; a
genuinely new, unidentified opcode) and `slot+4` (town index) is packed
in as an arg. The remaining args are year-gated — `GAME_WORLD+0x2`,
quirk #62's already-confirmed **year** field — `< 1350` → `0`; `< 1400`
→ a `rand()`-derived value roughly in `{-1,0,1}`; else → `rand()%3` —
plus a flat random byte. `op_submit@0x54aa70(this=STATIC_OPERATIONS@0x6df2f0,
&record)` is the already-confirmed generic enqueue helper
(`src/worldtick.h`, `p3-lib`'s `INSERT_INTO_PENDING_OPERATIONS_WRAPPER_
ADDRESS == 0x54aa70` exactly) — so this whole scan is, concretely, "is
it safe to schedule a new per-town event without clashing with a
same-category one nearby, and if so, queue it for the *real* Operation
pump (`session_drain_ops@0x546870`) to eventually run."

**Reads overall as a per-town "special event" scheduler with
anti-clustering by category** — job the sub-object's absence/idleness
and the destination-timestamp check together suggest "don't double up
two same-category events (fairs? festivals? disasters?) too close
together" — but neither opcode `0x8e` nor `0x6ddbc0`'s categories
are independently identified. Recorded as a shape, not an identity, same
discipline as quirks #66/#68.

**Not ported.** `worldtick_hooks_t::fn_006349f0` stays `NULL` — needs the
same town data model as everything else in this file, plus (new) a
model for `0x6ddbc0` and the slot's own embedded-Operation header.

> 📍 `docs/decompiled/by-address/6349f0.c`. This session's r2: `pdf @
> 0x6349f0` (traced every receiver reload register-by-register — the
> `siege_is_active@0x629c30` elision, all three `op_init@0x535740` receivers, the
> `STATIC_OPERATIONS`-bound enqueue), `/r 0x6349f0` (exactly one call
> site, confirming the towns 0-31 structural cap). `/opt/src/ref/p3-lib`
> checked for opcode `0x8e` (no hit) and for `0x6ddbc0`/`0x6cc3e8` (no
> hit); `p3-agent/src/ffi.rs` for `op_submit@0x54aa70` (`INSERT_INTO_PENDING_
> OPERATIONS_WRAPPER_ADDRESS`, already cited `src/worldtick.h`). Quirk
> #62 (`GAME_WORLD+0x0`/`+0x2` day-of-month/year, first-read-not-write
> here), #59/#67 (`op_init@0x535740`), #63 (elided-receiver pattern), #66
> (`slot+0x8`, second confirmation), #68 (`town+0x2d4`, second use).
> Quirk #69 (`findings/engine-quirks.md`).

## `town_daily_update@0x51ba10` — case 3/7's shared per-town daily tick: surface-characterized, ~23 callees deliberately deferred; confirms a harbor ice-season flag

Case 3 and case 7's shared callee (927 bytes, `this=town[index]`,
confirmed `ret 4` — thiscall plus the one pushed `clockword_lo` arg).
Unlike `prince_daily_tick@0x6349f0`, case 3 (`index = (day_bucket+0xff)>>3`, range
32-63) and case 7 (`index = day_bucket>>3`, range 0-31) **together**
cover the *full* town range each day — no towns-32+ gap here, a direct,
useful contrast with quirk #69's finding one dispatch slot over.

This one is a different kind of target than the last three: 927 bytes
touching several dozen distinct `town` fields and calling roughly
**23 different unanalyzed functions** (`town_count_jobs@0x51cd80`, `0x63a790`,
`town_smooth_consumption@0x527cd0`/`d40`/`d20`, `town_business_daily@0x5101d0` — called 21 times in a row
with the *same* `this`, not a loop over an array — `office_update_businesses@0x4ffd40`,
`town_random_building_damage@0x524920`, `town_map_daily@0x4fa6f0`, `town_update_siege_effects@0x51c830`, `town_fill_jobs@0x51cbe0`,
`office_daily@0x4fff20`, `town_node_daily@0x50fe40`, `town_update_classes@0x51c650`, `town_recount_buildings@0x520bd0`,
`town_limit_immigration@0x51c0e0`, `town_update_price_thresholds@0x528070`, `town_most_needed_good@0x51bdb0`, `church_daily@0x4fe877`,
`town_update_beer_mood@0x525f30`, `town_limit_stock@0x528630`, `town_adjust_coffers@0x52a170`, `town_council_daily@0x51e070`,
`town_daily_construction@0x51d870`). Ghidra's decompile is usable here (no elided-receiver
surprises beyond the standard bare `in_ECX` for `this` — spot-checked
against the r2 disassembly for the first quarter of the function, all
receivers explicit). Given the breadth, this session stops at a surface
characterization — same discipline already applied to `siege_tick@0x6281f0`
(quirk #66) and the other oversized every-tick callees — rather than
tracing all 23 callees.

**One concrete, fully byte-confirmed finding: a harbor ice-season flag.**
`(GAME_WORLD+0x0 >> 8) & 0xff` is `GAME_WORLD`'s **month** byte (`+0x1`,
quirk #62's already-derived field, read here for the first time this
doc has seen it *consumed*). If month `< 2` or `> 10` (i.e. Nov/Dec/Jan)
sets bit `0x2` of `town+0x2c8` (a flags dword); any other month clears
it. `archive/ROADMAP.md`'s subsystem map already flagged a *different* function
(`sched_run_season@0x4e4984`) as gating "ice/sailing-season logic against day-of-year
ranges" — this is the same seasonal concept landing on a per-town flag,
a plausible Baltic-harbor-freeze mechanic (not independently confirmed,
but the month range and the existing "ice season" citation line up
cleanly).

**Three more `GAME_WORLD` fixed-address aliases, all reinforcing
already-confirmed fields (no new offsets).** `0x6dd894`/`_DAT_
006de4a8`/`0x6de4aa` appear reading combined dwords: `0x6de4a8`
is loaded as one 32-bit value spanning `GAME_WORLD+0x8`..`+0xb` — its low
16 bits are `offices_count` (`+0x8`, quirk #63) and its high 16 bits are
`merchant_count` (`+0xa`, quirk #61, and `0x6de4aa` independently
reads the same field alone) — the compiler folding two adjacent `u16`
struct fields into one dword load. Not a new fact, just a fourth-plus
instance of the "reads `GAME_WORLD` by fixed address, not a passed
pointer" pattern (quirk #65) and a cheap reinforcement of two existing
IDs.

**The function's directly-visible body reads as a per-town economic
step:** a merchant-stock update gated on a day-of-week boundary (adds
`town+0x990` into a merchant record's running totals via the confirmed
`merchant_at@0x5303c0` accessor, `this=GAME_WORLD`, then `town_ledger_add@0x529f90(amount,
7)` — a notify/log call with a fixed reason code `7`); a 24-slot
(`0x18`) buffer reset at `town+0xc4..+0x18c`-ish; an office walk via the
already-confirmed `office_at@0x530400` accessor, chained through a **`+0x2ca`
"next" field** — distinct from `office+0x2c8`'s already-confirmed
"next office of same *merchant*" (quirk #64) — plausibly a second,
town-scoped office chain, not independently confirmed; and a closing
gate identical to quirk #69's own (`GAME_WORLD+0x8a == 0 &&
0x6df31c == 0`) before calling two more unanalyzed functions
(`town_council_daily@0x51e070`, `town_daily_construction@0x51d870`, both `this=town`) — the same pair of
flags gating two structurally-unrelated per-town mechanisms now,
reinforcing that they're a general "is the economic simulation live"
gate rather than something specific to event-scheduling.

**Not ported, no source changes.** `worldtick_hooks_t::fn_0051ba10`
stays `NULL`. Given its size and callee count, this is a stronger
candidate than `prince_daily_tick@0x6349f0` for a *future* dedicated multi-session
deep-dive — likely the actual "per-town daily economic tick" the case-0
quartet's per-town aggregates (quirk #68 among them) ultimately feed
into, based on how many already-known fields it touches.

> 📍 `docs/decompiled/by-address/51ba10.c`. This session's r2: `pdf @
> 0x51ba10` (confirmed `ret 4`; the month-byte bit-test at `0x51ba1c`
> read directly from `ah`, not inferred from the decompile; the closing
> gate at `0x51bd88`). Quirks #61/#63/#65 (fixed-address aliases,
> reinforced), #62 (month field, first consumer), #64 (`office+0x2c8`
> contrast), #69 (shared closing gate). Full derivation: this section.

## `merchant_daily@0x4f7bb0` — case 1/6's shared per-merchant daily walk: surface-characterized; corrects a 2026-05-29-survey mislabel (quirk #71)

Case 1 and case 6's shared callee (2470 bytes, `this = merchants_array +
bucket*0x650`, confirmed `ret 4`) — the per-merchant counterpart to
`town_daily_update@0x51ba10`'s per-town walk. The `this` computation reconfirms the
merchant stride (`0x650`) a **third** independent way (quirk #61's
treasury-clamp pass, `town_daily_update@0x51ba10`'s own accessor, now this callee's
dispatch site). Like `town_daily_update@0x51ba10`, this is too large (~20 unanalyzed
callees, dense floating-point state, the campaign's first
`ExceptionList`/SEH-wrapped function inside this specific subsystem —
SEH itself isn't new to the project, `findings/winmain-and-bootstrap.md`
already has it) for a full trace this session; surface-characterized
only, same discipline as `town_daily_update@0x51ba10`/`siege_tick@0x6281f0`.

**Corrects a stale label from the 2026-05-29 subsystem survey.**
`findings/engine-quirks.md` quirk #11's struct-stride cheat sheet has
listed `merchant / ship records (via 0x530400)` at stride `0x650` since
that early, broad, admittedly-preliminary survey. Both halves are now
known wrong: `office_at@0x530400` is the **offices** accessor (this=
`GAME_WORLD`, bounds-checked against `offices_count`, array at
`GAME_WORLD+0x74`, stride `0x44c`) — confirmed independently three times
now (quirks #63, #64, and this session's own `town_daily_update@0x51ba10` section) —
and the real `0x650`-stride merchants array (`GAME_WORLD+0x78`) is
reached through `merchant_at@0x5303c0` (quirk #61), not `0x530400`. This
session's `merchant_daily@0x4f7bb0` also calls a close address neighbor,
`business_at@0x5303b0` (10 bytes lower — a sibling accessor, not analyzed), for
the same array. Table corrected below.

**A second cheat-sheet row is now also suspect, flagged but not
re-derived here:** `0x6dd7a4` (labeled "town detail buffer," stride
`0x180`) is walked in *this* function as a **per-merchant linked list**
(`merchant+0xe` is the head, each record's `+4` is a "next" index,
terminated at `0x6dd894`) with a state field at `+0x134` holding
small integers (`3`, `0xe`/14, `0x11`/17 all appear as meaningful
values across this function and `town_daily_update@0x51ba10`). A per-merchant-owned,
state-machine-shaped, linked record reads more like a **ship/vessel
array** than "town detail" — `town_daily_update@0x51ba10` also references it via a
single per-town slot (`town+0x994`, one entry, not a list), consistent
with "the ship currently doing something at this town." Not
independently confirmed; flagged for whoever picks this up next rather
than re-derived from scratch.

**The directly-visible body reads as: settle last week's household
economy, then recompute a per-town 'interest' score for tomorrow.**
On a day-of-week boundary, resets several running totals and (if a
"trip" flag at `merchant+2` is clear) fires `chron_post@0x4d6530` up to three
times for nonzero balances — a settlement/payout-shaped pattern, not
confirmed. Walks the merchant's own ship list (above) accumulating stock
value into a normalized "wealth index" (clamped/rescaled to a 0-1000
range at `merchant+0x47a`). Then, for every town, an EWMA-smoothed
"interest" float (`merchant+0xbf`, `town_count` entries, decayed `*0.99`
per activation, fed by the wealth index plus a same-office-category
bonus) — reads as merchant AI deciding which town to focus on next,
using a `(day + merchant_index) % town_count` rotating pick as a
tie-breaker/exploration term. A day-of-month-`==1`-gated tail (touching
`event_window_queue@0x548ca0`/`ui_event_window_can_start@0x469380`/`ui_event_window_start@0x469af0`, none analyzed) looks like
a monthly bigger decision — a negotiation, contract, or relocation
trigger — left as a lead.

**Not ported, no source changes.** `worldtick_hooks_t::fn_004f7bb0`
stays `NULL`; signature unchanged from pm78 (`uint32_t bucket`, already
correct). Deferred callees: `chronicle_rec_init@0x51a850`/`chronicle_rec_destroy@0x51a880` (a paired
call bracketing the whole function body — profiling/scope-guard shaped,
not confirmed), `0x63a790`, `0x639f20`, `chron_post@0x4d6530`,
`sched_loan_balance@0x4d9080`, `ship_get_value@0x52a7d0`, `ship_captain_wage@0x517f70`, `business_at@0x5303b0`,
`merchant_review_rank@0x4f75f0`, `merchant_title@0x4f9430`, `event_window_queue@0x548ca0`, `ui_event_window_can_start@0x469380`,
`0x64f2c1`, `ui_event_window_start@0x469af0`, `office_find@0x5308a0`, `town_view_place_building@0x590680`,
`town_view_set_build_progress@0x5891c0`.

> 📍 `docs/decompiled/by-address/4f7bb0.c`. This session's r2: `pdf @
> 0x4f7bb0` (confirmed `ret 4`, the SEH prologue at entry, the merchant-
> stride LEA chain at the case-1/6 call sites re-verified from this
> session's earlier `game_world_advance@0x530e80` read). `findings/engine-quirks.md`
> quirk #11 (the stale cheat-sheet row, corrected there). Quirks #61
> (merchant stride, third confirmation), #63/#64 (`office_at@0x530400`
> identity, fourth confirmation counting this session).
> `findings/winmain-and-bootstrap.md` (SEH precedent). Full derivation:
> this section.

## `ship_view_tick@0x613da0` — the every-tick ship-view interpolator; ships/convoy layout confirmed byte-exact against p3-lib; resolves quirk #11's "town detail buffer" suspect row (quirk #72)

The smallest of the three previously-untouched unconditional every-tick
callees (701 bytes, `__thiscall` on a `p3-lib`-unknown singleton at
`0x6e6220` — the `mov ecx, 0x6e6220` at `0x531024` re-verified in r2
this session, plain `ret`, no stack args). Fully shaped this session —
at 701 bytes with only trivially-deferrable callees it didn't need the
surface-only discipline of `town_daily_update@0x51ba10`/`merchant_daily@0x4f7bb0`.

**Structure.** The `0x6e6220` object keeps per-ship *view records* in an
intrusive `u16`-index linked list: slot head at `this+0x10` (`0xffff`
terminator), next[] array pointed to by `this+0xc`, and a parallel
pointer array at `this+0x4` whose elements are the records. Each record:
`+0x4` = ship id (clean `u32` — read as dword for array indexing, word
for call arguments), `+0x12a` = a display-state byte, `+0x13a` = the
smoothed `i16` this function exists to update. The object also carries a
per-slot scratch `i16[]` at `this+0x68`, a `u16` at `+0x5c` (function is
a no-op unless `< 0x80`; also selects a row of a `u16` table at
`+0x2f3c`, row stride `0xff`), a last-run ms timestamp at `+0x64`, and
an optional sub-object pointer at `+0x60` (see tail note).

**Per record, per call:**

```
elapsed  = g_total_ms@0x6dccf8 - this->last_ms;  this->last_ms = g_total_ms@0x6dccf8;   // quirk #24's ms clock
rate     = elapsed * 0x20 / (0x6dfc1c == 0 ? 0x6dfbc4             // = STATIC_OPERATIONS+0x8d4, mode-0 ms_per_tick
                                               : 0xd2f);                  // 3375 ms — magic-number div 0x36b06e71
candidate = rec->smoothed + rate;                                         // via this->scratch[slot]
ship     = 0x6dd7a4 + rec->ship_id * 0x180;                           // ships array, stride = p3-lib SHIP_SIZE
in_convoy = ship->convoy_id (+0x8) < convoys_size (0x6dd896 = SHIPS+0xf6);
status   = in_convoy ? convoy->status (+0x12, stride 0x3c)   : ship->status (+0x134);
target   = (in_convoy && status != 9) ? convoy->target (+0x16) : ship->target (+0x138);
rec->smoothed = |candidate - target*0x20| > 0x20 ? target*0x20            // snap
              : (candidate*7 + target*0x20) >> 3;                        // 7/8 EWMA ease-in
```

The advance rate is exactly **one target-unit (`0x20` sub-units) per
tick-duration of real time**, so the natural reading is *sub-tick
interpolation of a once-per-tick-updated sim value* — the render side of
the fixed-timestep split. Whether the value is a motion phase or a
facing direction is deliberately left undistinguished (nothing in this
function says). Note the speed-mode asymmetry: only mode 0 uses the
accumulator's `ms_per_tick`; modes 1 (turbo) *and* 2 both hit the fixed
`0xd2f` branch, so turbo does not proportionally speed up the visual
interpolation.

**Status side dispatch** (jump table at `0x614060`, statuses `0`-`0xd`):
`{0,1,4,5,6,7,0xa,0xc,0xd}` → `rec->state = 0`; `{2,0xb}` →
`ship_view_depart@0x6135c0(id, 0)`, `rec->state = 8`; `{3}` → `ship_view_dock@0x6132c0(id)`;
`{8,9}` → `ship_view_depart@0x6135c0(id, 0)` plus a flag that triggers a second
full-list pass setting `rec->state = 0x18` on *every* listed ship whose
convoy-resolved status is 8/9; anything `>= 0xe` evicts the record
(`this->table[this->u16_5c * 0xff + slot] = 0xffff`,
`unit_set_remove@0x619330(slot)`). Cross-light from `p3-lib`'s
`mod-scrollmap-render-all-ships`: statuses `0xf`/`0x12` are the "ship
drawn on the scrollmap" states, so the `>= 0xe` band living outside this
list is consistent — this list tracks ships in the `0`-`0xd` states.

**The p3-lib cross-confirmation (the session's real payload).** Five
offsets in one function match `p3-lib`'s ships model byte-exact:
`SHIPS_ADDRESS 0x6dd7a0` (the singleton whose `+0x4`/`+0x8` array
pointers are `0x6dd7a4`/`0x6dd7a8`), `SHIP_SIZE 0x180`,
`CONVOY_SIZE 0x3c`, `ship.get_status() +0x134`, `ship.get_convoy_id()
+0x8`, `convoy.get_status() +0x12`, and the ships/convoys count pair
`+0xf4`/`+0xf6` (`0x6dd894`'s low/high words). This resolves the
quirk #11 row pm90 flagged suspect ("town detail buffer" → ships array,
corrected in place) and retro-identifies pm90's per-merchant linked list
(`merchant+0xe` head, `+4` next, state at `+0x134`) as **the merchant's
ship list** — `ship+0x4` is `p3-lib`'s `get_next_ship_index_of_merchant`.
It also names the receivers of both remaining untouched every-tick
callees for free: `ships_tick@0x506720` is the `SHIPS` class's own tick, and
`sched_run_due@0x4d85c0`'s `0x6dd73c` is `SCHEDULED_TASKS`/`MISSIONS`.

**Class context.** The list is (re)built by `ship_view_set_town@0x6141d0(idx, flag)`
(`ret 8`, SEH-wrapped, same class — walks ships bounded by
`0x6dd894` and towns via `0x6de508 = GAME_WORLD+0x68` at stride
`0x9f8` = `TOWN_SIZE`, then clears `this+0x7eec` and runs this function
once, followed by `ship_view_frame@0x614080`). Its callers include `op_dispatch@0x535760`
(6349B, world-setup-shaped, "rebuild all" `(0xff, 1)` calls) and a
`+0xc324`-sized screen class (`town_view_enter_battle@0x589ed0`). The object is big
(fields out to at least `+0x7eec`).

**Tail gotcha:** if `this+0x60` is nonzero the function *tail-jumps* to
`0x5708f0` with `ecx = *(this+0x60)` — the callee's `this` is the
sub-object, not the singleton. Ghidra renders this as a bare
`0x5708f0()` call (the recurring elided-`ecx` gap, quirk #63).

**Not ported** — needs the missing ship/convoy data model (the standing
five-model gap now has a sixth entry: this view class + its records).
`worldtick_hooks_t::fn_00613da0` stays `NULL`. Deferred callees:
`ship_view_depart@0x6135c0` (852B), `ship_view_dock@0x6132c0` (764B), `unit_set_remove@0x619330` (201B,
slot-unlink-shaped), `0x5708f0` (64B, sub-object method),
`ship_view_set_town@0x6141d0` (1728B), `ship_view_frame@0x614080`.

> 📍 `docs/decompiled/by-address/613da0.c`. This session's r2: `pD 701 @
> 0x613da0` (full byte read: the `0x36b06e71` reciprocal = unsigned div
> by `0xd2f`, the `*7 >> 3` EWMA, the `0x180`/`0x3c`/`0x9f8` stride LEA
> chains, the jump table at `0x614060`, the `jmp 0x5708f0` tail with
> `ecx = [esi+0x60]`, and `mov ecx, 0x6e6220` at the dispatcher call
> site `0x531024`). `p3-lib`: `p3-api/src/ships.rs`, `ship.rs`,
> `data/convoy.rs`, `town/mod.rs`, `mod-scrollmap-render-all-ships/`.
> Quirk #72 (the headline write-up), #11 (cheat-sheet correction).

## `sched_run_due@0x4d85c0` — the scheduled-task queue pump: the engine's generic "run X at tick T" timer wheel (quirk #73)

The second unconditional every-tick callee, fully shaped (the *pump*;
its ~46 opcode handlers are the deferred part — each its own small
function, see the table). `__thiscall` on `0x6dd73c` = `p3-lib`'s
`SCHEDULED_TASKS_ADDRESS` (`mov ecx, 0x6dd73c` at `0x531019`,
byte-verified). Takes the current `GAME_WORLD.tick` as its one argument
— the dispatcher passes `GAME_WORLD+0x14`, other callers pass
`0x6de4b4` (the same field, absolute address form).

**Container** (singleton fields derived here; `p3-lib` only has `+0x0`):

```
+0x0  task array base   (records stride 0x18 = p3-lib SCHEDULED_TASK_SIZE)
+0x4  pump-running reentrancy guard (1 while draining; opcode 4 drops it
      around its handler — the only one allowed to re-enter; pm94: handlers
      that *insert* mid-pump also drop/re-arm it around sched_add@0x4d8cf0 — see
      the freeze step, weather-season.md / quirk #76)
+0x8  due-list head, u16     (list sorted ASCENDING by due tick)
+0xa  free-list head, u16
+0xc  array size, u16        (indexes >= size terminate a list walk,
                              so the 0xffff written on recycle works)
```

**Task record** (`p3-lib scheduled_task.rs` byte-exact on all three):

```
+0x0  due, u32   — an ABSOLUTE GAME_WORLD.tick value (get_due_timestamp)
+0x4  next, u16  (get_next_task_index)
+0x6  opcode, u16 (get_opcode; 0xffff when recycled)
+0x8..0x17 payload (opcode-specific; opcode 0x1b keeps a heap pointer
      at +0xc, freed via the CRT free on completion — the only one)
```

**Pump loop:** while the head task's due `<= tick`: dispatch on opcode.
Handler protocol — nonzero return = still scheduled (the handler
updated its own due), re-sort via `sched_resort_head@0x4d8dd0`; zero return or the
default arm = completed → unlink head into the free list, opcode =
`0xffff`. `sched_resort_head@0x4d8dd0` (158B, fully read) is an insertion-sort step:
if the head's due now exceeds the next task's, unlink it and walk the
list to its sorted slot. Enqueue pattern (from `op_sched_event_12@0x53a2c0`, one of
the two non-dispatcher pump callers): fill a task record, set opcode,
call the pump immediately with the current tick.

**The opcode→handler table** (the real treasure map — `t` = task ptr;
"resort" = the case updates due inline then re-sorts; "complete" =
unconditionally recycled; otherwise the handler's return decides):

| opcode | handler | notes |
|-------:|---------|-------|
| 0 | `sched_run_immigrants@0x4db330(t)` | |
| 1 | `sched_run_debt@0x4db4e0(t)` | |
| 2 | `sched_run_election@0x4dbb00()` | resort |
| 3 | `sched_run_world10@0x4dda40()` | due `+= 0xa00` (10 days), resort |
| 4 | `sched_run_merchant_turn@0x4dfc94(head_idx)` | guard dropped around call — reentrant |
| 5 | `sched_run_trial@0x4e5b84(t)` | |
| 6 | `sched_run_yard_experience@0x4e2144()` | due `+= 0x700` (weekly — the case-0 constant), resort |
| 7 | `sched_run_feast@0x4e23a4(t)` | complete |
| 8 | `sched_run_pirates@0x4e2634(t)` | resort |
| 9 | `sched_run_harvest@0x4e2824(t)` | |
| 0xa, 0x36 | `sched_run_auction@0x4e2cd4(t)` | |
| 0xb | `sched_run_ai_offer@0x4e37f4(t)` | |
| 0xc | `sched_run_land_transport@0x4e38b4()` | enqueued by `op_sched_event_12@0x53a2c0` |
| 0xd | `sched_run_season@0x4e4984(t)` | **the daily weather/season driver** — fully shaped, see §below + quirk #74; self-reschedules `+0x100` (daily) |
| 0xe | `sched_run_game_goal@0x4e4a44(t)` | |
| 0xf | `sched_run_raid@0x4e5664()` | complete |
| 0x10-0x13 | `sched_run_delivery@0x4e63e4/6744/6a54/7a14(t)` | |
| 0x14 | `sched_run_reminder@0x4e7bb4(t)` | survival ANDed with `0x6dfc18` (`STATIC_OPERATIONS+0x928`, the jump-one-day flag) |
| 0x15 | `sched_run_wedding@0x4e7c74(t)` | |
| 0x16 | `sched_run_broker@0x4e8234(t)` | resort |
| 0x17 | `sched_run_bride_letter@0x4e8684(t+8)` | complete; handler gets the *payload* ptr |
| 0x18 | `sched_run_wealth_tax@0x4e8804()` | |
| 0x19 | `sched_run_loan_offers@0x4e8e24(t)` | resort |
| 0x1a | `merchant_refill_town_sailors@0x4f6c10()` per merchant | walks ALL merchants backwards via `merchant_at@0x5303c0` / `GAME_WORLD+0xa` (quirk #61 byte-exact); due = `(due+0x40) & ~0xf`, resort |
| 0x1b | `mission_script_run@0x4ecf64(t)` | owns a heap block at `+0xc`, freed on completion |
| 0x1c | `sched_run_plague@0x4e9094()` | |
| 0x1d | `sched_run_fire@0x4e9564()` | |
| 0x1e | `sched_run_siege@0x4dfd44(t)` | |
| 0x1f | `sched_run_siege_start@0x4e0334(head_idx)` | |
| 0x20 | `sched_run_diet@0x4dbbd0()` | resort |
| 0x21 | `sched_run_hanse_day@0x4dc1f0(head_idx)` | |
| 0x22 | `sched_run_shortages@0x4db7c0()` | resort |
| 0x23, 0x24, 0x34 | `sched_run_hanse_measure@0x4e09d4()` | |
| 0x25 | `sched_run_demolish_at@0x4e1b84()` | |
| 0x26 | `sched_run_demolish_own@0x4e1e54()` | |
| 0x27 | `sched_run_captain_leaves@0x4ddc00()` | |
| 0x28 | `sched_run_captain_demand@0x4ddf40()` | |
| 0x29 | `sched_run_captain_tavern@0x4dde70()` | |
| 0x2a | `sched_run_ai_office@0x4de4f0()` | resort |
| 0x2b | `sched_run_ai_ship_order@0x4de790()` | resort |
| 0x2c | `sched_rescale_ai_build@0x4dea20()` + `sched_run_ai_build@0x4deba0()` | first throttled to once per `> 0x5cff` ticks (~93 days) via a last-run tick in payload `+0x10`; second gated on `0x6df31c == 0` (the sim-live gate, 3rd subsystem seen using it); due `+= payload[+0xc]` (per-task period), resort |
| 0x2d | `sched_run_ai_bid@0x4e2bc4()` | |
| 0x2e | `sched_run_council_vote@0x4e9a94()` | |
| 0x2f | `sched_run_town_growth@0x4ea0d4()` | |
| 0x30 | `sched_run_town_event@0x4ea594()` | |
| 0x31 | `sched_run_extra_tax@0x4eab94()` | complete |
| 0x32 | `sched_run_alderman_mission@0x4eafe4()` | = `p3-lib SCHEDULED_TASK_OPCODE_ALDERMAN_MISSION` |
| 0x33 | `sched_run_goods_gift@0x4ec934()` | complete |
| 0x35 | `sched_run_port_reopen@0x4e94a4()` | complete — **port-reopen after ice**: clears `town+0x2c8` bit `0x4000000`, posts "The port of %s is open again!" (pm94, `weather-season.md`) |
| 0x37 | inline | clears bit `payload[+0x8]` in `merchant(payload[+0xc])+0x608` — new per-merchant flag bitmask; complete |
| 0x38 | `sched_run_mayor_building@0x4ecb14()` | |
| 0x39 | `sched_run_founded_town@0x4ecdf4()` | |
| default | — | complete |

Ghidra shows many handlers as zero-arg — expect the elided-`ecx`/`edx`
pattern (quirk #63) inside them; the void-looking "resort" handlers
necessarily reschedule through side effects on the task.

**`p3-lib` caveat:** their `missions.rs`/`mission.rs` is a *second,
conflicting* read of this same singleton (same address, same stride,
different field meanings — `+0x8` "alderman mission id" vs the due-list
head derived here; mission `+0x8` "end date" vs task `+0x0` due). The
bytes match `scheduled_task.rs`; treat the missions view as an inferred
label (quirk #67 lesson) until byte-confirmed.

**Not ported** — the pump is small but meaningless without handlers;
`worldtick_hooks_t::fn_004d85c0` stays `NULL`. The table above is the
port plan for this subsystem: each handler is independently shapeable,
mostly small, all in the `0x4db330`-`0x4ecf64` band.

> 📍 `docs/decompiled/by-address/4d85c0.c`, `4d8dd0.c` (both fully
> read). This session's r2: the `mov ecx, 0x6dd73c` at `0x531019`.
> Enqueue example: `op_sched_event_12@0x53a2c0` (opcode `0xc`); the third pump caller
> is `battle_town_damage_tower@0x60130b`. `p3-lib`: `p3-api/src/scheduled_tasks/` (matches),
> `data/missions.rs` (conflicts). Quirk #73 (headline write-up).

## `sched_run_season@0x4e4984` — timer-wheel opcode 0xd: the daily weather/season driver; `GAME_WORLD+0x4` = day-of-year, calendar-anchored (quirk #74)

Shaped as a same-session chaser off quirk #73's opcode table (181
bytes, takes the task pointer, self-reschedules). The function archive/ROADMAP.md
and quirk #70 had independently cited as "ice/sailing-season" is the
**daily season/weather step**, dispatched from the timer wheel once per
day:

```
day = (u16)GAME_WORLD+0x4;                        // "clockword" — now PROVEN day-of-year
if (day < 59 || day > 332)  sched_freeze_step@0x4e45c4();       // freeze step  (≈ Nov 29 - Feb 28)
else                        season_thaw_step@0x4f34a4();       // thaw/normal step
if ((day & 3) == 0)         season_rotate_town@0x4f3354();       // every 4th day
if (0x6df31c == 0) {                          // sim-live gate — 4th subsystem using it
    if (day < 90 || day > 333) { if ((day+2)%3 == 0) sched_spawn_winter_storm@0x4e43e4(); }   // winter periodic
    else                       { if  (day%3    == 0) sched_spawn_summer_storm@0x4e3f44(); }   // summer periodic (Apr 1-Nov 30)
}
season_update_storm_flags@0x4f3264();                                   // daily, unconditional
task->due += 0x100;  task->payload_day_counter++; // reschedule: tomorrow
```

The calendar windows are the payoff: absolute day-of-year bounds in a
weather function anchor `GAME_WORLD+0x4`'s meaning semantically (pm76
inferred it from live-watch correlation, pm81's port derives it as
`(tick >> 8) % 365` — this is the first *gameplay* confirmation). The
freeze window brackets quirk #70's Nov-Jan harbor-ice months exactly,
and `town_daily_update@0x51ba10`'s `param_1` (dispatcher case 3/7 passes
`GAME_WORLD.u16[4]`) is therefore the day-of-year.

**All six step-function bodies are now read (pm94)** — the full
subsystem derivation lives in
[`weather-season.md`](weather-season.md): the harbor-ice model
(`town+0x9b8/0x9bc/0x9bd/0x9c0/0x9c4`, port closure via `town+0x2c8`
bit `0x4000000` + wheel task `0x35` to reopen), the deterministic
stack-local weather RNG (`0x46c320` family, quirk #76), the storm
system (16-slot registry at `SHIPS+0x20`, spawners enqueue Operation
`0x78`; the winter spawner has an original-engine table-stride bug,
quirk #75), and the seasonal calendar-edge writers. The "guard pair"
this note used to flag (`rng_ctor@0x46c320/340`) is that RNG's init/seed.
One wheel-protocol detail found inside: the freeze step receives the
wheel as `this` and **drops the `+0x4` reentrancy guard around its
mid-pump task insert**, re-arming it after.

**Not ported** — the family needs the town model, the wheel, and the
operation queue; the handler shell itself is a trivial port once they
exist.

> 📍 `docs/decompiled/by-address/4e4984.c`, `4e45c4.c` (surface).
> Quirk #74 (headline), #73 (the wheel), #70 (harbor ice, consumer
> side). `src/worldtick.h` §calendar.

## Still open

- **Which UI control sets `STATIC_OPERATIONS+0x92c`** (the speed-mode
  selector) to `1`, and `+0x928` (the "jump one day" one-shot mode) to `1`
  — not traced; presumably the in-game speed buttons / a "skip to next day"
  action. Their *rates* are now known (pm77: mode-0 468 ms/tick, mode-1 2
  ms/tick in-game) — just not which click sets which.
- **The new-game day-of-year default's exact source** (12 July / day-of-
  year 192) — known empirically (see §"The new-game epoch, RESOLVED" above)
  but not traced to a function the way `STARTJAHR` was; presumably a fixed
  scenario-template constant. Low priority — a single fixed number, not a
  formula gap.
- **`GAME_WORLD`'s full struct layout** — mostly resolved now. `+0xa`/
  `+0x78` are the **merchant count / merchants array** (quirk #61, exact
  match vs `p3-lib`'s `get_merchant()`). `+0x0`/`+0x4` (packed clock /
  clockword) are fully derived from `tick` by `calendar_update_date@0x5310d0`, byte-verified
  (quirk #62). **`+0x8`/`+0x10`/`+0x18`/`+0x68`/`+0x74` are now ALSO
  confirmed** (quirk #63, §"`game_world_daily_economy@0x5315c0`" above) — `+0x8` =
  offices_count, `+0x10` = **town_count** (this resolves the discrepancy
  this bullet used to flag: `p3-api` types it `u16` but the disassembly
  reads/writes the full `u32`; both agree it's the *town* count, not a
  generic "entity count" — renamed in the port), `+0x18` = a 40-entry
  inline `TownId` array (not a pointer), `+0x68` = towns array (stride
  `0x9f8`, independently ALSO == `findings/save-load.md`'s `0x6de508`),
  `+0x74` = offices array (stride `0x44c`). Still only inferred-not-
  confirmed: `+0x14` (tick — solid via usage, just not independently named
  by `p3-lib`), `+0x8b`, `+0xe8`. **New this session (quirk #65), also
  unconfirmed:** `+0x6c` — a pointer to a `town_count`×`town_count`
  row-major byte matrix, read by `town_distance@0x531b70(GAME_WORLD, a, b)`
  (bounds-checked). Only reader found so far; no producer/writer traced
  yet (world-load time is the obvious place to look, alongside the
  towns/offices arrays) and `p3-lib` has no field there at all. Distance
  or travel-cost table is the working guess from usage (gates a
  proximity-decay pass in `presence_decay_town@0x535630`), not an independently confirmed
  identity.
- ~~One per-tick side function is still a black box~~ **RESOLVED (pm95)**:
  `ships_tick@0x506720` (5519B) is fully shaped — the ship/convoy state machine
  over three intrusive lists, with the storm tick (`ships_storm_tick@0x5053c0`) as its
  every-8th-tick tail. Every every-tick dispatcher callee now has at
  least a full shape. See `findings/ships-convoys.md`, quirks #77/#78.
  `ship_view_tick@0x613da0` and `sched_run_due@0x4d85c0`
  are no longer black boxes — fully shaped (quirks #72/#73, their own
  sections); the latter's ~46 opcode handlers are the remaining depth
  there. `town_daily_update@0x51ba10` (case 3/7, 927 bytes) and `merchant_daily@0x4f7bb0` (case
  1/6, 2470 bytes, quirk #71) are both partial exceptions —
  surface-characterized this session (see their own sections: a
  confirmed harbor ice-season flag and a shared closing gate for the
  first; a third independent merchant-stride confirmation, a stale
  2026-05-29-survey mislabel corrected, and a per-merchant "which town
  to focus on" EWMA scorer for the second) but neither's callees (~23
  and ~17 respectively) are read, so neither is "shaped" the way the
  list below is — both are candidates for a future dedicated deep-dive,
  alongside `siege_tick@0x6281f0`. Eight exceptions now — every case-0
  (once/day) callee has been
  shaped out: `stats_daily@0x54de90`, `game_world_daily_economy@0x5315c0`, and `presence_daily@0x535450`'s
  *shapes* (not full byte-level behavior for the first two;
  `presence_daily@0x535450` IS fully byte-verified, just not wired) are understood
  (see their dedicated sections), but none of the three is port-ready
  (no merchant/town/office data model exists yet); `calendar_update_date@0x5310d0` is
  fully RE'd **and ported** (its own section above) —
  `gameworld_date_from_tick()`, wired live into the top-bar date text.
  Note `worldtick_hooks_t::fn_005310d0` itself is still a `NULL` hook (the
  port calls the date function directly for display, not through the
  tick-dispatch hook slot — nothing else needs the side-effect of
  `GAME_WORLD+0x0`/`+0x4` being refreshed yet); `fn_005315c0` and
  `fn_00535450` are also still `NULL` (neither port-ready). The fifth,
  `town_side_tick@0x633a90` (an every-tick, not case-0, callee — quirk #66), is
  fully shaped at its own level (an optional sub-object's tick/keep-
  alive/free lifecycle) but its real work lives one level down in
  `siege_tick@0x6281f0` (6713 bytes — untouched, likely the single biggest RE
  target left in this subsystem); `fn_00633a90` also stays `NULL`. The
  sixth, `battle_mgr_tick@0x6127c0` ("Class11 tick" — quirk #67), is fully
  byte-verified as two unrelated mechanisms (a countdown-timer-list GC,
  and a UI-readiness dispatch gate through an unidentified singleton
  `g_ui_dialog_parchment@0x6cbb10`); `fn_006127c0` also stays `NULL` — no data model for
  either half, and the UI half may not belong in this module at all. The
  seventh, `expedition_town_daily@0x52d7d0` (case 4 — quirk #68), is fully shaped: a
  15-slot `GAME_WORLD` sub-array (`+0xb10`, byte-adjacent to quirk #64's
  `SUBOBJ`), each slot summing a per-town field across all towns into a
  type-scaled growth/decay pair and sweeping a tick-expiring linked list;
  `fn_0052d7d0` also stays `NULL` — no 15-slot data model, and the
  per-town field it sums needs the same missing town model as the case-0
  quartet. The eighth, `prince_daily_tick@0x6349f0` (case 7's second callee — quirk
  #69), is fully shaped: a per-town "safe to schedule?" gate — a
  same-category mutual-exclusion scan — before enqueueing a real
  Operation (opcode `0x8e`, unidentified) through the already-confirmed
  `STATIC_OPERATIONS` enqueue helper; `fn_006349f0` also stays `NULL`.
  Its single confirmed call site means it structurally never reaches
  town indices 32+ even though the engine supports up to 40 — a real
  gap in retail's own coverage, not a port simplification.
- **New this session (quirk #66): a second per-town array, unrelated to
  `GAME_WORLD`'s own `towns`/`offices`.** A pointer at fixed global
  `0x6df270` to a `town_count`-length, stride-`0x1024` array — not the
  same base or stride as `GAME_WORLD+0x68`'s towns array (`0x9f8`
  stride), and no `p3-lib` reference to `0x6df270` at all. Each slot has
  an optional sub-object at `+0x8` (freed/reallocated dynamically —
  `town_side_tick@0x633a90`'s job) that itself reads like a per-town trading-office/
  depot economic actor (own town-index backref at `+0x5d3`; array
  capacities 40/22/18/15/6 visible in its reset routine's loop bounds).
  Neither the outer array's nor the sub-object's identity is independently
  confirmed — both inferred from usage only. No allocation site for
  either has been located (out of scope this session — would need tracing
  backward from a write, not forward from the tick dispatch).
- **New this session (quirk #67): a third unidentified global singleton,
  `g_ui_dialog_parchment@0x6cbb10`.** A pointer to a polymorphic (vtable-based) object,
  read by `battle_mgr_tick@0x6127c0`'s UI-readiness gate three ways: two virtual
  calls (vtable slots `0xc8` and `0x118`) and one plain field read
  (`+0x5a4`, compared against a fourth new global, `0x66bdc0`,
  statically the constant `10`). Not `GAME_WORLD`, not
  `STATIC_OPERATIONS`, not the `0x6df270` array above — a fourth
  distinct fixed-address singleton this tick campaign has now
  encountered. Class/identity unknown; vtable not traced beyond these
  three slots. Plausibly a screen/dialog/UI-mode manager given the
  "readiness gate" shape, but that's a guess from usage, not confirmed.
- **New this session (quirk #68): a per-town field at `+0x2d4`, a
  type-indexed max-value table at `0x673990`, and a fifth
  fixed-address singleton `g_ui_guild@0x6e5558`.** `town+0x2d4` (summed across
  all towns by `expedition_town_daily@0x52d7d0`) has no `p3-lib` hit — identity unknown.
  `0x673990` is read as `int[type]` with the *raw* `SLOT+5` byte, so
  its real extent is unknown (only indices 0-2 are known-populated, via
  the three divisor constants at `0x6739c0`/`0x6739c8`/`0x6739d0`).
  `g_ui_guild@0x6e5558` gates a UI-notify callback (`ui_guild_contracts_changed@0x5c7810`, engine-
  proper) through a `+0x12fe` flag byte — a fifth distinct fixed-address
  singleton this tick campaign has run into (after `GAME_WORLD`,
  `STATIC_OPERATIONS`, the `0x6df270` array, and `g_ui_dialog_parchment@0x6cbb10`), not
  traced beyond that one flag read.
- **New this session (quirk #69): a fourth per-town-indexed structure
  (`0x6ddbc0`, stride `0x34`), a heavily-referenced settings-like
  singleton (`g_game_options@0x6cc3e8`), a new global gate (`0x6df31c`), and a
  new, unidentified `Operation` opcode (`0x8e`/142).** `0x6ddbc0` is
  distinct from `GAME_WORLD+0x68`'s towns (`0x9f8` stride), the
  `0x6df270` array (`0x1024` stride), and `GAME_WORLD+0x6c`'s
  town×town matrix (quirk #65) — a fourth, separate town-indexed
  structure; only byte `+0`, read as a "category," is touched.
  `g_game_options@0x6cc3e8+0x16` (a 0/1/2 byte, difficulty-shaped) is on an object a
  repo-wide grep shows referenced from dozens of unrelated functions —
  not traced to a single owner this session. `0x6df31c` gates the
  whole enqueue step; not traced beyond the one read. Opcode `0x8e` isn't
  in `p3-lib`'s `Operation` enum (checked; its highest named opcode is
  `0x5b`) — a genuinely new one for a future session to place.
- **`session_drain_ops@0x546870`'s other operation cases** (`0xC1`-`0xC6`+) and its 23
  call sites are unexplored beyond the `0xC4` path traced here.
- The `archive/ROADMAP.md` subsystem-map's old `0x4e4984 (tick)` citation: confirmed
  tick/day-adjacent (`sched_run_season@0x4e4984` reads `GAME_WORLD+4` and gates
  ice/sailing-season logic against day-of-year ranges) but is **not** the
  dispatcher — it's a day-boundary *consumer*, downstream of the mechanism
  documented here. Its own caller is unconfirmed.

## Port plan — steps 1-4 LANDED (this session), live wiring still open

The full chain is mapped end to end — main loop → operation pump →
fixed-timestep accumulator → tick catch-up loop — and steps 1-4 below are
now `src/worldtick.{c,h}` (host-tested, `tests/test_worldtick.c`, 72
checks). Modulo the black-box callees, this is no longer a research task:

1. ✅ **Ported.** `gameworld_t`/`static_operations_t` in `src/worldtick.h` —
   fixed-layout structs with the confirmed offsets above (not a byte-exact
   memory mirror of retail — a clean struct, like `worldcam_t`/`world_t`,
   carrying only the fields the ported logic actually touches; full
   provenance table in the header).
2. ✅ **Ported.** `worldtick_accumulate()` is `session_pace_world@0x546620`'s
   `elapsed_ms → ticks_due` conversion verbatim: remainder carried forward,
   per-mode clamp (8/256/1), the one-day one-shot mode. Seeded with the
   exact live-confirmed constants (`static_operations_init()`: 468/2 ms).
   **Deliberately NOT ported** (quirk #59, found while reading the function
   at the byte level for this): the `0xC2` "AUTO" heartbeat side-enqueue,
   the `battle_mgr_frame@0x612db0`/`op_init@0x535740` bracket calls, and the `+0x56`
   queue-depth gate (meaningless once the queue itself isn't ported — see
   step 4). All orthogonal to ticking; boundary documented in
   `src/worldtick.h`.
3. ✅ **Ported.** `worldtick_advance()` is `game_world_advance@0x530e80`'s catch-up loop
   verbatim — the 8-way stagger dispatch, day/week boundary calls, the five
   unconditional every-tick calls, the per-entity loop, and the exit-time
   treasury clamp (success-path only — see the correction above). The
   dozen-plus callees are `worldtick_hooks_t`: NULL-able function pointers
   named by `FUN_<va>` (not guessed semantic names), so the dispatch
   *shape* is faithful today and each callee can be wired to a real
   implementation independently as it's RE'd — start with `stats_daily@0x54de90`
   (cited by the 2026-05-29 survey and pm75 both).
4. ✅ **Done, by direct call instead of a replicated queue.** Confirmed:
   the `0xC4`-specific path doesn't need the full generic Operation queue.
   `worldtick_step()` calls `worldtick_accumulate()` then, if due,
   `worldtick_advance()` in the same step — collapsing retail's
   enqueue-then-pump-dispatches-it round trip into one call, which pm77's
   live finding (the in-flight flag never observed nonzero) confirms is
   behavior-preserving. Revisit only at the multiplayer milestone, which
   needs the general Operation-sync mechanism for other traffic (ship-
   docked/convoy-docked/repair-complete notifications, per p3-lib).

5. ✅ **Wired live (pm79).** Both prerequisites this section used to list
   are resolved — see §"The new-game epoch, RESOLVED" above. `main.c`
   seeds `g_gameworld`/`g_static_ops` and flips `ticking_enabled` on in
   `enter_ingame_from_subscreen()`, and `main_loop_body()` calls
   `worldtick_step(&g_gameworld, &g_static_ops, NULL, g_total_ms)` once per
   frame while `g_screen == SCREEN_INGAME` — `now_ms` turned out to need no
   new checkpoint at all, since `g_total_ms` already ports the exact global
   (`g_total_ms@0x6dccf8`) `session_pace_world@0x546620` reads. Confirmed live against the port's
   own build (see above), not just host-tested.

**Still open, next session:** `game_world_advance@0x530e80`'s dozen-plus per-tick callees
remain black boxes (`worldtick_hooks_t`, all `NULL` today) — pick one per
session, starting with `stats_daily@0x54de90` (cited by the 2026-05-29 survey and
pm75 both). Nothing currently reads `gameworld_t`/`static_operations_t` for
rendering, so wiring a real callee is the next thing that would make M3's
tick *visible*, not just running.
