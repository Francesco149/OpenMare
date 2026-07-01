# M3 game-world tick — entry point, real-time→tick conversion, and exact pacing constants, RESOLVED (pm75/pm76/pm77)

Covers `Patrician3.exe` (ImageBase `0x00400000`). Answers `ROADMAP.md` M3's
long-standing "**Entry: unknown** ... likely needs Frida" and expands/corrects
`engine-quirks.md` #16. See quirks #57/#58 for the load-bearing summaries.

> **Status:** the whole chain from the main loop down to the tick catch-up
> loop is now mapped end to end, with exact pacing constants — cross-
> validated three independent ways (static byte-level disasm, an unrelated
> community RE project, and three live retail captures). `FUN_00402390`
> (main-loop-adjacent) → `FUN_00546870` (the "Operation" pump,
> `this=STATIC_OPERATIONS@0x6df2f0`) → `FUN_00546620` (the fixed-timestep
> real-time→tick accumulator, pm76 — **468 ms/tick at normal speed,
> live-confirmed pm77**) → enqueues a `0xC4` operation → `FUN_00530e80`
> (`this=GAME_WORLD@0x6de4a0`, the catch-up loop, pm75). **The core is now
> PORTED** (`src/worldtick.{c,h}`, this session — structs, accumulator,
> catch-up loop, all host-tested; see §"Port plan"). What's left open is
> narrow: live wiring into `main.c`'s per-frame loop (blocked on the tick
> epoch question), which UI control selects the speed mode, `GAME_WORLD`'s
> full struct layout, and the per-tick side functions' own internals — none
> of it blocks the port that's landed. See §"Still open" at the bottom.

## The headline

`GAME_WORLD` is not a heap object reached through a stored pointer — it's a
**fixed-address struct living directly at VA `0x006DE4A0`**. Its live
simulation-tick counter is the `u32` at `GAME_WORLD+0x14` (VA `0x006DE4B4`).
It is advanced by a plain, non-virtual `__thiscall` —
**`FUN_00530e80`** (`this=GAME_WORLD`) — called from exactly one site in the
whole binary, itself reached through a generic per-"Operation" dispatcher.
None of this goes through a vtable; the `vtable[0x14]`/scene-transition-chain
theory in the old `engine-quirks.md` #16 write-up was a static-only guess
that this session disproves.

## `FUN_00530e80` — the tick catch-up dispatcher

`0x530e80`, 548 bytes, `__thiscall(this=GAME_WORLD, param_1: u32, param_2: i32)`,
`ret 8`. Decompile: `docs/decompiled/by-address/530e80.c`. Disassembly
recipe: `nix develop -c r2 -q -c 'af @ 0x530e80; pdf @ 0x530e80' vendor/original/Patrician3.exe`.

```
while (GAME_WORLD.tick < param_1) {
    if (param_2 != 0 && DAT_006dfc1c != param_2) break;   // abort if required speed mode changed mid-catch-up (pm77: DAT_006dfc1c IS STATIC_OPERATIONS+0x92c, see below)
    tick = ++GAME_WORLD.tick;                             // GAME_WORLD+0x14, stored immediately
    switch (tick & 7) {                                   // 8-way per-tick stagger
        case 0:
            if ((tick & 0xff) == 0) {                     // once per 256 ticks = ONCE PER DAY
                FUN_005310d0();
                is_new_week = (tick % 0x700) == 0;         // 0x700 = 1792 = 7*256 = ONCE PER WEEK
                FUN_005315c0(is_new_week);
                ecx=0x6dfc90; FUN_0054de90();               // already flagged by old quirk #16
                ecx=GAME_WORLD+0xe8; FUN_00535450(tick);    // sub-object tick notify
                if (GAME_WORLD.u8[0x8b] != 0) GAME_WORLD.u8[0x8b]--;
            }
            break;
        case 1: if ((tick>>3) < GAME_WORLD.u16[0xa])  ecx=...; FUN_004f7bb0(tick>>3);        break;
        case 3: if (((tick+0xff)>>3) < GAME_WORLD.u32[0x10]) FUN_0051ba10(GAME_WORLD.u16[4]); break;
        case 4: if ((tick>>3) < 0xf)                  FUN_0052d7d0();                        break;
        case 6: if (((tick+0x100)>>3) < GAME_WORLD.u16[0xa]) FUN_004f7bb0((tick+0x100)>>3);  break;
        case 7: if ((tick>>3) < GAME_WORLD.u32[0x10]) { FUN_0051ba10(GAME_WORLD.u16[4]); FUN_006349f0(); } break;
        // case 2, case 5, default: nothing
    }
    // unconditional, EVERY tick:
    ecx=0x6dd7a0;  FUN_00506720(tick);
    ecx=0x6dd73c;  FUN_004d85c0(tick);
    ecx=0x6e6220;  FUN_00613da0();
    ecx=0x6e55d0;  FUN_006127c0(1);        // <-- "Class11 tick" — see p3-lib cross-ref below
    // per-entity loop, EVERY tick: stride-0x1024 records at *(u32*)0x6df270
    for (i = 0; i < GAME_WORLD.u32[0x10]; i++)
        FUN_00633a90(/* ecx = *(u32*)0x6df270 + i*0x1024 */);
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
> only. The abort path (`param_2 != 0 && DAT_006dfc1c != param_2`, the
> `break` above) exits straight to a bare `return` outside that arm — an
> aborted catch-up run skips the clamp entirely. Ported faithfully in
> `src/worldtick.c worldtick_advance()` (host-tested,
> `tests/test_worldtick.c test_advance_gate_abort_skips_clamp`).

Confirmed via `r2 -q -c 'af @ 0x530e80; pdf @ 0x530e80'` — every offset above
(`+0x14`, `+0xa`, `+0x10`, `+0x78`, `+0x8b`, `+0xe8`) and every global
(`0x6dfc1c`, `0x6dfc90`, `0x6dd7a0`, `0x6dd73c`, `0x6e6220`, `0x6e55d0`,
`0x6df270`) is a literal in the disassembly, not a Ghidra inference.

`param_1` (target tick count) and `param_2` (session gate) are **not**
computed by this function — they arrive from its one caller, below.

## The call site — a generic "Operation" dispatcher, not a tick-specific driver

`FUN_00530e80` has **exactly one call site in the entire binary**: VA
`0x546a2f`, inside `FUN_00546870` (2589 bytes). Found via
`r2 -q -c 'af @ 0x546870; axt @ 0x530e80'`.

```
; FUN_00546870, case 0xC4 (196) of a switch on a per-slot operation-type byte:
mov  ecx, [edi+0xc]      ; param_2 = operation_record.field_0xc  (session gate)
mov  edx, [edi+8]        ; param_1 = operation_record.field_8    (target tick)
push ecx
push edx
mov  ecx, 0x6de4a0       ; ECX = &GAME_WORLD  <-- literal immediate, no vtable
call 0x530e80
```

`edi` is a per-slot record inside a bigger array (`this + slot*5 + 0x121` in
the enclosing Ghidra decompile — `docs/decompiled/by-address/546870.c`).
`FUN_00546870` is itself called from **23 sites** across the binary (grep
`FUN_00546870(` in `docs/decompiled/all.c`) — i.e. it's a shared "process one
pending operation" callback, and "advance the game-world tick" is just
**operation type `0xC4`** among several (`0xC1`-`0xC6`+ seen in the same
switch — `0xC2` looks like a timeout/deadline setup off `DAT_006dccf8`,
`0xC5`/`0xC6` are unexplored). This is the same "Operation" abstraction
`PLAN.md` names for multiplayer sync — tick-advancement rides the identical
queueable-operation mechanism as (per the community cross-reference below)
ship-docked/convoy-docked/repair-complete notifications. Likely relevant to
the eventual multiplayer milestone too, not just M3.

Who calls `FUN_00546870` with a `0xC4`-type record queued, and what computes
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
  `FUN_00530e80`'s byte range** (`0x530e80`..`0x5310a4`) at the exact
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

`FUN_00546870`'s `this` is itself a **fixed-address singleton**, not just
`GAME_WORLD`'s dispatcher-of-convenience: it's called as
`ecx=0x6df2f0; call 0x546870` — and `0x006DF2F0` is exactly `p3-lib`'s
`STATIC_OPERATIONS_ADDRESS` (`p3-agent/src/ffi.rs`). Call it
**`STATIC_OPERATIONS`**. Confirmed via
`r2 -q -c 'af @ 0x402390; pdr @ 0x402390'` (see below).

At the very top of `FUN_00546870`, before it processes any pending
operation, it self-enqueues a fresh tick-advance operation:

```
if (STATIC_OPERATIONS.i32[+0x2c] == 0)   // Ghidra's `in_ECX[0xb]`, uint*-scaled; 0 = local authority, nonzero = network replica
    FUN_00546620();   // same `this` = STATIC_OPERATIONS
```

`FUN_00546620` (`0x546620`, 590 bytes,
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
    elapsed_ms = max(0, DAT_006dccf8 - STATIC_OPERATIONS.u32[+0x938]);  // DAT_006dccf8 = quirk #24's boot-relative ms clock
    speed_mode = STATIC_OPERATIONS.i32[+0x92c];
    if (speed_mode == 0)      { ms_per_tick = STATIC_OPERATIONS.u32[+0x8d4]; cap = 8;   }
    else if (speed_mode == 1) { ms_per_tick = STATIC_OPERATIONS.u32[+0x8d8]; cap = 256; }
    else                      { ms_per_tick = 0xd2f /* 3375 ms, fixed */;    cap = 1;   }
    ticks_due    = min(elapsed_ms / ms_per_tick, cap);
    remainder_ms = elapsed_ms % ms_per_tick;
    STATIC_OPERATIONS.u32[+0x938] = DAT_006dccf8 - remainder_ms;  // carry the fractional tick forward — no drift
    if (ticks_due != 0 && STATIC_OPERATIONS.u16[+0x56] < 0x33) {
        enqueue(type=0xC4, target=GAME_WORLD.tick + ticks_due, gate=0);
        STATIC_OPERATIONS.u8[+0x93c..0x93f] = {1,0,0,0};
    }
    // (+ the same separate 0xC2 timeout-deadline operation, unexplored)
}
```

`enqueue(...)` is `FUN_0054aa70(&record)` on a 5-`u32` stack record
`{type, ?, target_tick, gate, ?}` — `0x0054AA70` is exactly `p3-lib`'s
`INSERT_INTO_PENDING_OPERATIONS_WRAPPER_ADDRESS`, another exact match.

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
same per-frame `FUN_00546870` call** that sets it (enqueue happens at pump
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

**`DAT_006dfc1c` (the "gate" `FUN_00530e80` compares `param_2` against) IS
`STATIC_OPERATIONS+0x92c`** — `0x6df2f0 + 0x92c = 0x6dfc1c` exactly, found
by arithmetic on the two already-known addresses, no new tool call needed.
So `param_2` isn't a generic "session validity" token (this doc's pm75
framing) — it's literally **the speed mode the catch-up run requires to
keep going**. The "jump one day" enqueue passes `gate=1` and the continuous
accumulator passes `gate=0`, i.e. each catch-up run self-aborts if the
speed mode changes away from the one that requested it — sensible if mode 1
is specifically a "fast-forward through today" state a player can cancel
mid-catch-up.

**The main-loop connection.** `FUN_00546870`'s only two-hop path back to the
main loop found so far:
`r2 -q -c 'af @ 0x402390; pdr @ 0x402390' vendor/original/Patrician3.exe`
shows `FUN_00402390` (31 bytes) as
`ecx=0x6dd7a0; call 0x504900` (a per-*frame* notify on the same
`0x6dd7a0` object `FUN_00530e80` calls per-*tick* via `FUN_00506720` — two
different methods on one controller, one frame-paced, one tick-paced) then
`ecx=0x6df2f0; call 0x546870` (the operation pump above) then
**tail-jumps** (`jmp`, not `call`) straight into `0x4b6e80` — a function
`findings/menu-render-callgraph.md` already documents as a **direct child of
`main_loop_body` (`FUN_004b8a40`)**. So the whole tick pipeline
(`FUN_00402390 → FUN_00546870 → [FUN_00546620 enqueue] → FUN_00530e80` catch-up)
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
never-observed-nonzero `inflight` flag, and the `DAT_006dfc1c ==
STATIC_OPERATIONS+0x92c` address identity).

## Still open

- **Which UI control sets `STATIC_OPERATIONS+0x92c`** (the speed-mode
  selector) to `1`, and `+0x928` (the "jump one day" one-shot mode) to `1`
  — not traced; presumably the in-game speed buttons / a "skip to next day"
  action. Their *rates* are now known (pm77: mode-0 468 ms/tick, mode-1 2
  ms/tick in-game) — just not which click sets which.
- **The absolute meaning of `GAME_WORLD+0x14`'s starting value** (~125.7M,
  not small) — seeded from host time? A fixed campaign epoch? Persists
  across sessions? Matters for what the port should initialize it to.
  `p3-api`'s `get_game_time()` math (`year = raw/93440`, `day =
  1+raw/256`) implies year ~1345 at that value, which doesn't read as a
  sensible "new Hanseatic-era game" start — treat `p3-lib`'s calendar
  interpretation as unverified against this fact until reconciled.
- **`GAME_WORLD`'s full struct layout** — only the offsets exercised by
  `FUN_00530e80` are confirmed here (`+0x14`, `+0xa`, `+0x10`, `+0x78`,
  `+0x8b`, `+0xe8`, plus `+0x0`/`+0x4` from the live watch). `p3-api`'s
  `game_world.rs` claims more fields (offices/towns/merchants at `+0x08`,
  `+0x10`, `+0x18`, `+0x68`, `+0x74`, `+0x78`) — **note `+0x10` there is
  typed `u16` (towns_count) but this session's static read treats it as a
  full `u32` loop bound**, an open discrepancy worth resolving before
  trusting either source blindly at that offset.
- **The per-tick side functions are all black boxes** beyond their call
  signature: `FUN_005310d0`, `FUN_005315c0`, `FUN_0054de90`, `FUN_00535450`,
  `FUN_004f7bb0`, `FUN_0051ba10`, `FUN_0052d7d0`, `FUN_006349f0`,
  `FUN_00506720`, `FUN_004d85c0`, `FUN_00613da0`, `FUN_006127c0`,
  `FUN_00633a90`. Each is presumably a whole subsystem's per-tick step
  (economy/AI/ships/notifications) — future sessions' scope, one at a time.
- **`FUN_00546870`'s other operation cases** (`0xC1`-`0xC6`+) and its 23
  call sites are unexplored beyond the `0xC4` path traced here.
- The `ROADMAP.md` subsystem-map's old `0x4e4984 (tick)` citation: confirmed
  tick/day-adjacent (`FUN_004e4984` reads `GAME_WORLD+4` and gates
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
2. ✅ **Ported.** `worldtick_accumulate()` is `FUN_00546620`'s
   `elapsed_ms → ticks_due` conversion verbatim: remainder carried forward,
   per-mode clamp (8/256/1), the one-day one-shot mode. Seeded with the
   exact live-confirmed constants (`static_operations_init()`: 468/2 ms).
   **Deliberately NOT ported** (quirk #59, found while reading the function
   at the byte level for this): the `0xC2` "AUTO" heartbeat side-enqueue,
   the `FUN_00612db0`/`FUN_00535740` bracket calls, and the `+0x56`
   queue-depth gate (meaningless once the queue itself isn't ported — see
   step 4). All orthogonal to ticking; boundary documented in
   `src/worldtick.h`.
3. ✅ **Ported.** `worldtick_advance()` is `FUN_00530e80`'s catch-up loop
   verbatim — the 8-way stagger dispatch, day/week boundary calls, the five
   unconditional every-tick calls, the per-entity loop, and the exit-time
   treasury clamp (success-path only — see the correction above). The
   dozen-plus callees are `worldtick_hooks_t`: NULL-able function pointers
   named by `FUN_<va>` (not guessed semantic names), so the dispatch
   *shape* is faithful today and each callee can be wired to a real
   implementation independently as it's RE'd — start with `FUN_0054de90`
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

**Still open, next session:** `worldtick_step()` isn't wired into `main.c`'s
live per-frame loop yet — deliberately deferred, not forgotten. Two
prerequisites before that's safe: (a) `GAME_WORLD.tick`'s absolute starting
value/epoch (still unresolved — see "Still open" above; wiring live now
would bake in a guessed epoch), and (b) a decision on where `worldtick_step`'s
`now_ms` comes from relative to `main.c`'s existing `timeGetTime()`-based
frame-pacing globals (`g_base_time_ms`/`g_total_ms`, `main.c` around the
`frame_limiter()` function) — likely its own independent checkpoint, not
reused from the render-frame limiter, since retail's `DAT_006dccf8` is a
free-running clock unrelated to `FUN_004bd180`'s pacing state. After that,
`FUN_00530e80`'s dozen-plus per-tick callees remain black boxes — pick one
per session as before.
