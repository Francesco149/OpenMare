# Harness determinism — pinning the engine for bit-exact captures

> Covers `Patrician3.exe` (ImageBase 0x00400000). How the Frida harness forces
> the engine to replay a trace **identically run-to-run**, so anchor captures
> past the menu can be bit-exact-gated rather than visually eyeballed. The TAS
> framework (`docs/plans/tas-framework.md`) needs this: "determinism must be
> pinned before *identical behaviour* is testable."

The harness pins entropy in layers. As of 2026-06-02 three sources are pinned
(menu/setup is fully bit-exact); one remains (the in-game landscape trees).
Driven by `--rng-seed N` (`tools/frida_capture.py`); the scenario harness sets
it via `scenario.yaml`'s `rng_seed:`.

## 1. CRT `rand` seed — the engine's only RNG  ✅ pinned

The engine has **no custom LCG**. Its sole randomness source is the
statically-linked CRT `_rand` (`0x639c03`, the classic MSVC
`seed = seed*0x343fd + 0x269ec3; return seed>>16 & 0x7fff`), with **346 call
sites** across the engine. It's seeded by the CRT `srand` (`0x639bf6` @
`0x639bf6`, `__cdecl srand(unsigned)` — writes the thread `_holdrand` at
`getptd()+0x14`).

`srand` is called with **`timeGetTime()`** at two sites:
- the engine init path (near `0x55934`, `g_now_ms@0x6dccf0 = timeGetTime()` then srand)
- **new-game start**, `new_game_start@0x547f10` (`DVar2 = timeGetTime(); srand(DVar2)`)

Under turbo the clock is virtual, but game-start lands on a jittering frame, so
the seed varied run-to-run. **Fix:** the agent hooks `0x639bf6` and overwrites
the seed stack arg (`[esp+4]`) with `g_rng_seed`. Both calls observed firing
(frame 3 init + frame ~336 new-game). This makes the menu / setup path fully
deterministic (anchor `SUBSCREEN` is bit-exact).

> 📍 `tools/frida/openmare-agent.js` `installRngSeedHook` / `ADDR.fn_srand`.

## 2. Turbo virtual-clock origin  ✅ pinned

Turbo v2 virtualises `winmm!timeGetTime` for the engine main thread, returning
`g_virtual_now_ms` (stepped `+g_turbo_step_ms` per frame_limiter call). It was
**seeded from the real wall-clock** at hook-install (`g_virtual_now_ms =
realTGT()`), so the *absolute* virtual time at any frame differed run-to-run,
and time-driven animation phase was sampled differently each run.

**Fix:** in determinism mode (`g_rng_seed !== null`) seed the clock from a fixed
base `DETERMINISTIC_CLOCK_BASE_MS = 0x10000000` instead of the real clock. The
absolute virtual time at frame N is now identical across runs.

> 📍 `installVirtualClockHook` (the `g_virtual_now_ms = … ? BASE : realTGT()` line).

## 3. `var_total_ms` (0x006dccf8) — load-variance accumulator  ✅ pinned

Found via a **mem-dump diff** (`--mem-dump 0x6c0000:0x30000@339` on two pinned
runs → diff the `.bin`s): of the engine's timer globals, exactly one differed
at the INGAME frame — `var_total_ms` (`0x006dccf8`), by ~50448 ms between runs,
while `var_last_elapsed_ms`/`var_frame_delta_ms` matched.

The frame limiter `frame_limiter@0x4bd180` accumulates it:
```c
iVar3 = timeGetTime() - g_time_base@0x6dccfc;          // current elapsed (virtual)
... ; iVar1 = g_now_ms@0x6dccf0;                    // prev elapsed
g_total_ms@0x6dccf8 = g_total_ms@0x6dccf8 + (iVar3 - iVar1); // var_total_ms += frame_delta
```
The contamination: the main thread is virtualised **lazily** (on the first
frame_limiter call), so the boot init `g_now_ms@0x6dccf0 = timeGetTime()` read a
**real** wall-clock value. When virtual time then took over, the first frame's
`delta = virtual_base − real_boot_ticks` was a huge, run-varying number
(≈224M ms) baked into `var_total_ms`. The terrain reads `(float)var_total_ms`
as an animation-phase input.

**Fix (surgical, in the existing frame-counter hook):** on the first limiter
frame in determinism mode, pin `var_last_elapsed_ms` (`0x006dccf0`) to the
current virtual elapsed and zero `var_total_ms` (`0x006dccf8`), so it
accumulates `+step`/frame from a clean origin — matching what natural retail
(small real frame deltas) produces; the huge value was purely our virtual
clock's artifact. **Verified:** `var_total_ms` went from 224269141/224218693
(differ) to 2873/2873 (identical) across two runs.

> 📍 `installFrameCounterHook` onEnter, the `g_det_total_ms_fixed` one-shot.
> A WinMain main-thread latch was tried first and reverted: an
> `Interceptor.attach` on `fn_winmain` (never returns until process exit) hangs
> Frida's script unload at teardown. The in-limiter scrub avoids any new hook.

## 4. Landscape trees — OPEN (a 4th source)

After 1–3, the static screens are bit-exact but the **in-game starting-city
scene still drifts ~58–92k px per launch**, isolated (diff mask) to the
**landscape tree canopies** — same positions, differing canopy detail; the
user's "more fog than last push". Pinning `var_total_ms` (a confirmed time
accumulator) did **not** fix it (diffs only 8326→7854 bytes), so the trees read
a different source.

Evidence it's **not** rand/clock/var_total_ms:
- The only `srand`/`_rand` in the binary are both pinned.
- Pairwise run diffs vary in magnitude (56k/89k/93k) — not a fixed missed seed
  (which would give identical/zero pairwise diffs) but a continuous per-launch
  value.
- The differing memory is a large region of near-zero floats + pointers
  (e.g. `g_ui_game_screen@0x6cbb40`, a struct pointer) — heap/allocation-layout-flavoured.

**Leading hypothesis:** heap/allocation-order varies per launch → some
object-iteration order or `_rand()` *consumption count* before the tree render
varies → with the seed fixed, the trees still land at a different position in
the (fixed) rand sequence. Pinning this would need deterministic heap layout or
finding the specific rand-consuming iteration.

**Decision (2026-06-02):** ship the harness with trees as visual-**reference**
(montaged + diff-pushed to the feed for spotting *non-tree* discrepancies, but
not bit-gated). The tree-sway phase is expected to fall out cheaply once the
scene is ported and the phase derivation lives in our own code — revisit then.

> 📍 mem-dump method: two `--rng-seed`-pinned runs with `--mem-dump
> 0x6c0000:0x30000@339`, diff the `.bin`s; the differing globals are the
> non-deterministic state. Re-run this once the terrain renderer is mapped.
