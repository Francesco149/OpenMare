# M3 game-world tick — the entry point, RESOLVED (pm75)

Covers `Patrician3.exe` (ImageBase `0x00400000`). Answers `ROADMAP.md` M3's
long-standing "**Entry: unknown** ... likely needs Frida" and expands/corrects
`engine-quirks.md` #16. See quirk #57 for the load-bearing summary.

> **Status:** the tick dispatcher, its call site, its calling convention, and
> its per-tick side effects are all resolved — cross-validated three
> independent ways (static byte-level disasm, an unrelated community
> RE project, and a fresh live retail capture). What's still open: the
> real-time→tick conversion (who *enqueues* a tick-advance and computes its
> target count) and the meaning of the per-tick side functions. See
> §"Still open" at the bottom.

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

**Not yet traced:** who calls `FUN_00546870` with a `0xC4`-type record queued
(i.e. who *enqueues* the tick-advance operation and computes `param_1` from
real elapsed time) — see §"Still open".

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

- **The real-time→tick conversion.** This session confirms *that* the tick
  advances and exactly *how* (the catch-up loop + dispatch table above), but
  not *what decides how far to catch up* — i.e. who constructs the `0xC4`
  operation record (`param_1`=target tick, `param_2`=gate) and how often.
  Needs either a static trace of `INSERT_INTO_PENDING_OPERATIONS_WRAPPER`
  (`0x0054AA70` per `p3-lib`) callers that build a type-`0xC4` record, or a
  live hook on `FUN_00546870`'s entry filtering for that case. This is the
  piece the port actually needs to drive its own main loop.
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

1. Port `GAME_WORLD` as a fixed-layout struct (start with the confirmed
   offsets above; extend as more are needed).
2. Port `FUN_00530e80`'s catch-up loop verbatim (the dispatch table is small
   and fully mapped) — but its callees are stubs until each is RE'd in turn.
3. The real port blocker is the still-open real-time→tick conversion above;
   without it there's no faithful `param_1` to drive the loop. A
   non-faithful placeholder (e.g. fixed ticks-per-real-second matching the
   observed ~1 tick/55 frames cadence) could unblock a visibly-ticking town
   sooner, flagged clearly as an approximation pending the real mechanism.
