# M3 game-world tick — the entry point AND the real-time→tick conversion, RESOLVED (pm75/pm76)

Covers `Patrician3.exe` (ImageBase `0x00400000`). Answers `ROADMAP.md` M3's
long-standing "**Entry: unknown** ... likely needs Frida" and expands/corrects
`engine-quirks.md` #16. See quirks #57/#58 for the load-bearing summaries.

> **Status:** the whole chain from the main loop down to the tick catch-up
> loop is now mapped end to end — cross-validated three independent ways
> (static byte-level disasm, an unrelated community RE project, and a fresh
> live retail capture). `FUN_00402390` (main-loop-adjacent) → `FUN_00546870`
> (the "Operation" pump, `this=STATIC_OPERATIONS@0x6df2f0`) →
> `FUN_00546620` (the fixed-timestep real-time→tick accumulator, pm76) →
> enqueues a `0xC4` operation → `FUN_00530e80` (`this=GAME_WORLD@0x6de4a0`,
> the catch-up loop, pm75). What's still open is narrower now: the exact
> `ms_per_tick` constants, which UI control sets the speed mode, and the
> per-tick side functions' own internals. See §"Still open" at the bottom.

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
    if (param_2 != 0 && DAT_006dfc1c != param_2) break;   // stale-session abort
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
// on loop exit (target reached OR aborted): one-shot clamp pass, up to
// GAME_WORLD.u16[0xa] records of stride 0x650 at GAME_WORLD+0x78, clamping any
// dword > 999_999_999 down to it (a treasury/economic value ceiling).
```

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
Three speed modes have three different `ms_per_tick` divisors/caps (mode 0:
some value at `STATIC_OPERATIONS+0x8d4`, cap 8 ticks/call; mode 1: a faster
value at `+0x8d8`, cap 256 (=1 day)/call; anything else: a fixed 3375
ms/tick, cap 1/call) — almost certainly the game's normal/fast/pause-
adjacent speed settings, though which UI control maps to which mode number
isn't confirmed yet. The exact `+0x8d4`/`+0x8d8` millisecond values weren't
read live this session — a cheap follow-up `--watch` (same recipe as below)
would nail them exactly; the observed live cadence (+1 tick per ~55 engine
frames ≈ 935ms under `--turbo-step-ms 17`) is consistent with whatever the
default/mode-0 divisor is, within turbo-timing slop.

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

## Still open

- **The exact `ms_per_tick` divisors** (`STATIC_OPERATIONS+0x8d4` for speed
  mode 0, `+0x8d8` for mode 1) weren't read live — only their *role* (a
  runtime-configurable ms-per-tick, presumably set when the player changes
  game speed) is confirmed statically. A `--watch` on those two offsets
  (same recipe as below) during a speed-change would nail the exact values
  and let the port match retail's pacing exactly instead of approximating
  from the ~55-frames/tick turbo observation.
- **Which UI control sets `STATIC_OPERATIONS+0x92c`** (the speed-mode
  selector) and `+0x928` (the "jump one day" one-shot mode) — not traced;
  presumably the in-game speed buttons / a "skip to next day" action.
- **The `+0x93c` "operation in flight" flag's clear site** — set to `1`
  right before each enqueue, but this doc didn't trace where it's reset to
  `0` (needed so the port knows exactly when the accumulator is allowed to
  enqueue the next batch — likely on the `0xC4` operation's own completion,
  possibly in `FUN_00546870`'s case-`0xC4` handler itself, which this doc's
  disassembly excerpt didn't cover beyond the `FUN_00530e80` call).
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

## Port plan (sketch, not started)

The full chain is now mapped end to end — main loop → operation pump →
fixed-timestep accumulator → tick catch-up loop — so this is a straight
porting task, not a research one, modulo the black-box callees:

1. Port `GAME_WORLD` and `STATIC_OPERATIONS` as fixed-layout structs (start
   with the confirmed offsets above; extend as more are needed).
2. Port `FUN_00546620`'s accumulator verbatim (`elapsed_ms → ticks_due`,
   remainder carried forward, per-mode clamp) — this is small, fully mapped,
   and is exactly the faithful-pacing piece a naive port would get wrong
   (no drift-free remainder carry, no catch-up cap). The exact `ms_per_tick`
   divisors are the one still-missing constant (see "Still open") — an
   approximate placeholder (matching the observed ~55-frames/tick cadence)
   can unblock a visibly-ticking town before that's nailed down exactly.
3. Port `FUN_00530e80`'s catch-up loop verbatim (the dispatch table is small
   and fully mapped) — but its callees (`FUN_005310d0`,
   `FUN_0054de90`, `FUN_00633a90`, etc.) are stubs until each is RE'd in
   turn, one subsystem at a time.
4. The `0xC4`-specific path doesn't need the full generic "Operation" queue
   (23 unrelated call sites, `0xC1`-`0xC6`+ other cases) — the port can call
   the accumulator + catch-up loop directly from its own per-frame update
   without replicating the queue machinery, unless/until the multiplayer
   milestone needs the general Operation-sync mechanism.
