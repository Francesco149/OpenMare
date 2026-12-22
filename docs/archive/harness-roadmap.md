> **Archived 2026-12-22** (the Frida harness, retired 2026-10-23). Verification is `../../tools/rhost/README.md`.

# Harness roadmap — graphics, audio, and TAS-bot tooling

> Living document. Sub-plan of `PLAN.md`; cross-linked from its §3 and §5.
> Last revised: 2026-05-23.

The OpenMare project is structured so that **the harness is the
foundation** — everything else gets built on top of it. From day 1 the
Frida agent against retail can boot Patrician 3 hidden, drive it in
turbo, capture frames + audio events, and replay scripted input. As we
port code, every subsystem gets a differential test that pits our port
against retail through the same agent.

The end state is a TAS bot: a script can drive years of gameplay
through the game in seconds, capturing scenario-specific frames + audio
+ state at scripted checkpoints, and the bot fails fast on any
divergence between retail and our re-impl.

## Phase A — hidden headless retail boot (target)

Goal: `tools/frida_capture.py --hide-window --turbo --silent-audio` spawns
`Patrician3.exe`, runs hidden, hits the title screen, captures frame 0,
exits cleanly. No interactive window. Wall-clock under 5s.

Hooks needed (mirror of openrecet's agent):

1. **`user32!ShowWindow`** — rewrite first call against engine's main
   window to `SW_HIDE = 0`. Force the engine's pause flag (whatever
   gates the main-loop tick post-`WM_ACTIVATE`) to 1 in the same hook;
   the WM_ACTIVATE message never fires for a never-shown window.
2. **Engine wall-clock reader** — `Interceptor.replace` with a stub
   that returns a virtual clock incremented inside the dispatcher
   entry. Same pattern as openrecet's `fn_clock_ms` / `fn_tick` pair.
3. **Miles volume APIs** (`AIL_*`) — clamp to silence. Engine state
   machine still runs, fade animations still tick; only the audible
   output is suppressed.
4. **DDraw primary surface `Lock` / `Blt`** — on `Flip` or `Blt` to the
   primary, copy the back-buffer bytes out, send to the host as a
   normalised 32-bit BGRA payload + `{frame, w, h}` header. Same shape
   as openrecet's `frame` message.

Outputs (per Phase A scenario `<name>` under `tests/scenarios/<name>/`):

- `golden-retail/frame_NNNNN.bmp` — captured frames (gitignored).
- `audio.jsonl` — Miles call events.
- `trace.jsonl` — input mask sparse JSONL.
- `run.json` — capture metadata.
- `scenario.yaml` — scenario definition (ships with the repo).

## Phase B — pure-fn differential tests

For every port we land, we get an automatic A/B oracle:

- Frida `NativeFunction` calls retail's version with the same inputs.
- A small in-process oracle binary (linked from `src/*.c`) reads
  stdin commands like `rng_seq <seed> <n>` and returns the same
  computation locally.
- The driver pins seed/inputs in both targets, captures output, diffs.

This is *cheap* (no engine resume needed; the Frida thread evaluates
retail functions while the main thread sits suspended), and it
catches porting bugs at the function level — not the integration
level — so the failure mode is "this seed produces a different ship
hitbox X coordinate", not "the title screen looks slightly off."

Same pattern that landed openrecet's LCG and audio-fade ports
bit-exact on the first try.

## Phase C — input injection + scenario harness

Replay sparse JSONL input traces (`{frame, mask}`) against retail
through a hook on the engine's per-frame input read. Combined with
RNG pinning + virtual clock + hidden window + silent audio, this gets
us **deterministic, sub-second runs** of multi-frame scenarios.

Scenario definition format (mirrors openrecet's):

```yaml
# tests/scenarios/<name>/scenario.yaml
description: title screen boot, capture 3 idle frames
capture_frames: [0, 30, 60]
max_frames: 120
duration_ceiling_ms: 30000
# optional:
rng_seed: 0xdeadbeef
input_trace: trace.jsonl
save_inject: ../../golden-saves/year5_lubeck.sav
```

Adapt `tools/scenario-test.py` from openrecet — the format is
engine-agnostic, only the target backend changes. `--target retail`
talks to `frida_capture.py`; `--target openmare` runs our exe directly
(once we have one).

`--target both` runs both back-to-back, diffs each against its own
golden, and emits a per-frame side-by-side PNG at
`runs/scenarios/<run>/sidebyside.png`. The user (or the assistant via
the `Read` tool) eyeballs this for structural regressions.

## Phase D — state-forcing for golden generation

To produce a deterministic golden for "year 5, Lübeck market screen"
without playing through, we need:

- Hook the engine's save loader to inject a pre-built save buffer.
- Hook the scene dispatcher to enter the desired scene directly.
- Pin the simulation clock to a known game-tick value.

This is the closest analog to openrecet's "Phase B+ state-forcing"
work. Defer until we've ported enough of the save format to author
synthetic states.

## Phase E — TAS bot

A single Python orchestrator that:

1. Loads a `script.yaml` describing checkpoints: `(frame, action,
   capture_label)`.
2. Drives retail (and once available, openmare) through the script
   via Phase C input replay.
3. Captures at every checkpoint into `runs/tas/<script>/<label>/`.
4. Diffs against `tests/tas/<script>/golden/<label>/` per checkpoint.
5. Surfaces regressions as red-tint overlays + a summary HTML index.

Same shape as openrecet's `regen-comparisons.py` + `index.html`.

## Multimodality notes

- The assistant can `Read` PNG/JPEG/BMP as images. Frame captures,
  side-by-side composites, waveform plots all land directly in
  conversation context.
- It can't listen to audio. Every audio verification has to terminate
  in a JSON event log, a waveform PNG, or a spectrogram PNG.
- Don't generate giant images. Default tile size 320×240, grid
  4-wide; full PNG output stays under ~2 MB which Read handles
  cleanly.

## Anti-goals

- **No headless render diff via Wine.** Wine DDraw is its own beast;
  side-by-side under wine vs under WSLInterop introduces a confound
  we don't want. Until phase 7 portability, every test runs against
  real Windows DDraw via WSLInterop.
- **No retry loops.** If a frame doesn't capture, that's a bug in the
  hook, not a flake. Fail fast and fix it.
- **No "approximate" pixel comparisons.** Bit-exact + red-tint
  overlay on mismatch. SSIM was rejected by openrecet for a reason
  (it hides single-pixel-offset bugs); we inherit that decision.

## Cross-references

- `PLAN.md` §6 (Frida harness model, TAS bot vision).
- `/opt/src/openrecet/tools/frida/openrecet-agent.js` — the canonical
  reference implementation. Our agent will diverge on engine
  specifics (DDraw vs D3D8, Miles vs DirectMusic, the addresses) but
  the shape of every hook + RPC stays the same.
- `/opt/src/openrecet/docs/harness-roadmap.md` — the lessons learned
  doc; read it before designing a new test pipeline here.
