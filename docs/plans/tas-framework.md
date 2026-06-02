# TAS framework — deterministic anchors for port↔retail parity (OpenMare)

> Mirrors the openrecet TAS framework (`/opt/src/openrecet/docs/plans/
> tas-framework.md`) — the canonical reference — adapted to OpenMare's
> earlier stage (port renders title + main menu only; new-game / in-game
> are unported, so most parity work is *retail ground-truth probing* now,
> converging to port↔retail diffs as porting proceeds).

## Design principle (unchanged from openrecet)

**One TAS trace drives port and retail identically — assuming the port is
accurate.** The input trace (+ pinned RNG/clock) is the single source of
truth; a faithful port is a deterministic function of it. Anchors are both
an alignment crutch (today, while incomplete) and a correctness signal
(later: same trace, any anchor-frame mismatch = a port bug). Determinism
must be pinned before "identical behaviour" is testable.

## Goal in flight

**Structural parity + pixel accuracy on: title → click New Game → first
in-game frame.** The port reaches title + main menu (`findings/main-menu.md`);
beyond is retail-only ground truth until ported.

## What landed (2026-06-01) — foundation, validated against retail

- **Visual diff + llm-feed tooling** (mirrored, project-agnostic):
  `tools/{frame_io,pixel_diff,montage_frames,comparison_page,push_comparison,
  compose_comparison,feed_push_run}.py`. Diff math = amplified white-diff
  (BLACK = bit-identical). The interactive `comparison_page` atlas
  (row0 [openmare|retail], row1 click-to-reveal diff) renders into the
  llm-feed via `feed.py comparison`.
- **`tools/compare_pair.py`** — push ONE openmare|retail image pair to the
  feed as an interactive comparison without the scenario-harness layout.
- **`--watch NAME=0xVA:type`** (Frida agent + driver) — per-frame
  ground-truth state probe: typed reads of chosen engine globals, **emit on
  change** → `watch.jsonl`. The substrate for discovering scene/menu/in-game
  state globals before they become anchors.
- **`tools/synth_trace.py`** — author deterministic WM_* input traces
  (move/click/key) from high-level ops; mouse-safe (pins `var_mouse_x/y`
  via lparam coords, no OS cursor).

### Validated end-to-end

1. **Title parity**: openmare|retail title via `sgl_GrabScreen(2,0)` (both
   800×600 24-bit) → **99.77% pixel-identical**; the only delta is the **2
   cursor sprites** (958-px cluster top-left + 151-px bottom-right; the port
   renders the cursor *blown out*, max per-px Δ 672/765 — corroborates the
   16-bpp secondary-cursor finding, `findings` / commit df8933a). Pushed to
   the feed. The whole BG is bit-identical.
2. **New-game click**: `synth_trace` "click Single Game" @(303,283) f200 →
   retail menu→**new-game-setup screen** at f210 (477k/480k px change),
   static after. User-confirmed on the feed.
3. **`--watch`** confirmed cursor-global pinning live.

## Open items (next)

- **Menu-state globals — FOUND (2026-06-01)** via the mem-dump oracle
  (`--mem-dump` + `tools/analyze/memdiff_state.py`; the first watch basket
  `world/towns/view/rtix` was a miss). `0x006cc6c0` = **clicked menu-item
  index** (255=none → 2=Single Game / 5=Options; matches the colormap palette
  index) → the clean `NEW_GAME` anchor source (`==2`). `0x006cc558/55c` =
  last-click X/Y (replay sanity). Full table in `findings/main-menu.md`.
  **Still open:** a single "current screen id" enumerating *every* screen
  (menu / setup pages / in-game) — needs dumps across more states, which the
  full new-game→in-game trace provides. The oracle is the reusable method.
- **Cursor-global oscillation** during replay: pinned (303,283) flips to
  (35,157) on alternate frames (likely real host cursor leaking past
  `suppress_real_input`, or the defend-every-frame pin only firing on event
  frames). It did **not** break the f200 click, but harden it before
  long/multi-click drives.
- **Full new-game→first-in-game trace** — multi-screen (settings → captain
  name *text entry* → town select → confirm → load). Text entry isn't
  blind-synthesizable → **user records once**, then distill (the project's
  stated record-the-complicated-ones flow). This is the path to the actual
  goal frame.
- **Anchor emission** (retail agent `anchorTick` ✅; port `src/anchor_trace.
  {c,h}` once the port navigates past the title) and **anchor-relative
  capture** (`--capture-at-anchor` ✅) are done; remaining: the **scenario
  harness** + auto comparison gallery (mirror `scenario-test.py`).
- **`new_game.jsonl` replay → INGAME stall — FIXED (2026-06-02 pm).** The
  "dispatch HWND swaps mid-replay" observation was the tell: the f326 confirm
  click was being retargeted onto the `MSCTFIME UI` window (a foreign IME
  top-level sharing the thread pump), not the game frame, so the engine never
  saw it — non-deterministically (IME timing). All three earlier hypotheses
  (persisted-setting drift / coarse SUBSCREEN / suppressed confirm) were
  falsified: the setup screen is pixel-identical between working and stalled
  runs. Fix: `hwndBelongsToGame()` class-gates `g_dispatch_hwnd` to the `Afx:…`
  engine windows. `INGAME@339` is deterministic again (3/3, commit `58a08d8`).
  See `docs/findings/input-trace.md` §"IME-window-clobber bug" + quirk #23.

## Phased plan (OpenMare)

- **P0 — visual diff + llm-feed tooling.** ✅ DONE (above).
- **P1 — ground-truth probe primitives.** `--watch` ✅, `synth_trace` ✅.
  Next: find the scene-state source (global or anchor fn VA); harden the
  replay cursor pin.
- **P2 — anchor emission + anchor-relative capture.** Retail `anchorTick`
  ✅ DONE (2026-06-01): `--anchor-trace` emits `MAIN_MENU/SUBSCREEN/INGAME`
  on transition → `anchors.jsonl`. **`--capture-at-anchor NAME[+k]` ✅ DONE
  (2026-06-02):** grabs a BMP at the frame the named anchor is *entered* (+k),
  written `frames/anchor_<NAME[+k]>.bmp`. Implemented by computing the absolute
  target frame at anchor-fire time and handing it to the existing screenshot
  queue, so anchor-relative and absolute `--capture-frames` share one path.
  Validated live: `--capture-at-anchor MAIN_MENU+120` → f121, `SUBSCREEN` →
  f216 (BG bit-identical to an absolute f218 grab; only the 40×40 cursor
  sprite differs). Degrades gracefully — an anchor the replay never reaches
  (e.g. INGAME on a flaky multi-click run) simply produces no file, instead of
  the blind absolute capture mislabelling whatever frame it lands on. Next:
  the port `anchorTick` mirror once the port reaches these states (then the
  same flag drives port grabs).
- **P3 — scenario harness + auto comparison gallery.** ✅ DONE (2026-06-02).
  `tools/scenario-test.py` mirrors openrecet's, adapted to OpenMare's stage:
  `scenario.yaml` (trace + `captures.{anchors,frames}` + `reference:` +
  `rng_seed:`), retail runner via `run_capture` (anchor plumbing added), bless →
  `golden-retail/` keyed by capture **label** (robust to absolute-frame jitter,
  the win over openrecet's cap-index), bit-exact same-target diff, feed
  auto-push (per-scenario montage + a golden-vs-run click-to-reveal `comparison`
  for the reference captures). Seeded scenarios: `title` (MAIN_MENU, bit-exact)
  and `new-game` (SUBSCREEN bit-exact + INGAME/INGAME+5 reference). Also landed:
  `run_capture(capture_at_anchor=, anchor_trace=, rng_seed=)`; the early-exit
  relaxation (anchor captures no longer stall to `max_frames`).
- **P3.5 — in-game determinism.** Pinned 3 of 4 entropy sources so menu/setup is
  bit-exact: CRT `rand` seed, the turbo virtual-clock origin, and `var_total_ms`
  (a boot-contaminated time accumulator). The 4th (landscape trees, heap-
  flavoured) is OPEN — in-game captures stay `reference:` until the scene is
  ported. Full writeup: `docs/findings/determinism.md` (+ quirk #24).
- **P4 — port↔retail convergence (port grows its own `anchorTick`).** ✅ DONE
  (2026-06-02 pm3) for `MAIN_MENU`. `src/anchor_trace.{c,h}` mirrors the retail
  agent's derivation; `main.c` gained `--anchor-trace` + `--capture-at-anchor
  NAME[+k]` (port self-captures via `sgl_GrabScreen`, no Frida); `scenario-test.py`
  `--target port`/`both` runs the port and pushes a **port↔retail comparison** to
  the feed. `title` declares `targets:[retail,port]`. **User-confirmed 1:1**: the
  resting menu BG + un-highlighted options (2026-06-02 — see
  `findings/verified-parity.md`). The port reaches only `MAIN_MENU`, so
  `SUBSCREEN`/`INGAME` port captures await those screens being ported (the
  derivation is already correct). **Open:** gold-highlight fade parity needs a
  ≥10-frame hover-in/out capture aligned on both targets → requires port input
  replay (the "port-driving gap"). Also: quirk #25 (grab one-frame lag → capture
  at `+k`, never `+0`).
- **P4.1 — full new-game→in-game trace** (user-recorded, distilled) → first
  in-game frame as retail ground truth. The `new_game.jsonl` trace + the
  `new-game` scenario deliver this for retail; converges to port once the port
  reaches in-game.
- **P5 — canonical-state forcing + autonomous trace synthesis** (the long
  game; see openrecet doc).

## Reusable recipes

```sh
# retail grab at a frame (same sgl_GrabScreen the port uses → matched format)
python3 tools/frida_capture.py --remote cutestation.soy:27042 \
    --run-dir runs/<scn> --hide-window --turbo --silent-audio --force-windowed \
    --capture-frames 80,150 --max-frames 360

# drive a synthesized click + probe state
python3 tools/synth_trace.py --out traces/<name>.jsonl --op click:200:303,283
python3 tools/frida_capture.py --remote cutestation.soy:27042 --run-dir runs/<scn> \
    --hide-window --turbo --silent-audio --force-windowed \
    --input-trace traces/<name>.jsonl --force-input \
    --watch world=0x006de4a0:u32 --watch towns=0x006de4b0:u32 \
    --capture-frames 180,210,300

# push an openmare|retail pair to the feed (interactive click-to-reveal diff)
python3 tools/compare_pair.py --a <openmare>.bmp --b <retail>.bmp \
    --title "..." --note "..."
```

> Always `--remote cutestation.soy:27042` (WSL2 loopback firewalled).
> Run inside `nix develop`.
