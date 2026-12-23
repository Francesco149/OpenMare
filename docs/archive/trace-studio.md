# Trace Studio (OpenMare) — the port↔retail side-by-side workhorse

**Status (2026-06-10): S1 landed; S2 in progress; S3 core complete.** Canonical
plan; sibling of openrecet's `docs/plans/trace-studio-v2.md` (the proven design
we adapt). Multi-session build; `/clear` at phase boundaries. S1 core (package +
SPA + the `ingame-panel`/`menu-idle` live sessions + the recapture loop) is in
use; S2 — `triage` + enforced studio tests (pm49b), crop-zoom → llm-feed push
(pm50); S3 — segtrace v1 distiller (pm51) + port `--input-trace` replay
(pm52/pm53, menu hover verified) + **retail agent segment-gated replay (pm54,
INGAME@339 re-verified)** all landed; both targets now consume the SAME
segtrace. Only the TraceEditor return remains.

## Why

The user's standing directive (2026-06-10): bring OpenMare's tooling up to
openrecet's standard, with **trace_studio as the main workhorse** — run retail
and the port side by side, synth or record input traces, flag divergences,
and keep a **live session** the user can open in a browser to scrub, compare,
and confirm parity the moment a fix lands. Today's flow (one-off
`--capture-at-anchor` grabs → crop/zoom → llm-feed pushes) verifies one still
at a time; the studio packages the same primitives into a *recapturable,
scrubable, ordinal-paired* session with a per-frame diff ribbon, so the loop
"fix widget → `recapture --only port` → user scrubs + confirms" replaces
hand-built comparison pages.

## What openrecet has that we adapt

`tools/trace_studio/` package (model/drive/transport/analysis/edits/record/
server) + `tools/trace_studio_web/` SPA (Preact+htm, no build step), v2
segmented session schema, ordinal pairing, two-tier cadence (overview stride →
drill dense), jobs registry, mark/registry system. ~6k lines, mostly
game-agnostic. We keep the **v2 session.json schema and the SPA contract
verbatim** so the web tree ports nearly unchanged.

## Where OpenMare differs (the adaptation surface)

1. **Trace format.** openrecet replays distilled *segtraces* (button-mask rows
   + `{wait ANCHOR}`/`{caprange}` ops) natively in both targets. OpenMare's
   traces are **raw window-message JSONL** (`{frame, msg, wparam, lparam,
   pt_x, pt_y}` from the DispatchMessage recorder) replayed via
   Send/PostMessage by the retail agent at absolute frames. There is **no
   port-side input replay yet** and no ops-in-trace.
2. **Port reachable surface.** The drop-in renders title + MAIN_MENU live
   (clicks = stubs that log scene_push targets), and INGAME only as a
   **forced state** (`--render-town`, static town-0 @ 1280x1024). No saves, no
   loading screens, no sub-screens yet.
3. **Capture primitives.** Both targets already do **anchor-relative capture**
   (`--capture-at-anchor NAME+k`, repeatable) + anchor streams
   (`anchors.jsonl`); the port self-captures via sgl_GrabScreen into the game
   dir's `grabs/`, retail captures via the Frida agent into the run dir.
   Anchor-label keying is *more* robust than openrecet's cap-order keying
   (scenario-test.py already relies on this).
4. **Pixel baseline.** The port renders 16-bit 565 vs retail 32-bit (global
   quirk, see `findings/ingame-ui-frame.md` §565) → cross-target diff is
   never bit-exact; thresholds (differ_px / meanabs / amp) are the metric,
   plus human eyes on the diff ribbon.

## The v1 trick: windows lower to repeated anchor captures

A session's capture window `(anchor, start, count, stride)` expands to
`count` specs `ANCHOR+(start+i*stride)` on **both** targets — no new engine
or agent capture machinery. Frame files are renamed to the openrecet label
contract (`frame_<start+i*stride>.png`, label = anchor-relative frame), so
ordinal pairing, the diff ribbon, drill math (`label = start + at*stride`)
and the SPA work unchanged. Only engine change needed: `ANCHOR_CAP_MAX`
8 → 64 (`src/main.c`).

**Session spec replaces the working trace (v1).** openrecet embeds window
ops in an editable working trace; OpenMare's raw message traces can't carry
ops, so each session keeps a `spec.json`:

```json
{
  "trace": "traces/new_game.jsonl",      // retail input replay (null = idle)
  "window": {"anchor": "INGAME", "start": 0, "count": 24, "stride": 4},
  "port":   {"args": ["--render-town"], "forced_state": true,
              "frames": 400},
  "retail": {"resolution": [1280, 1024], "max_frames": 1200}
}
```

`forced_state: true` marks the port side as *jumped* to the state rather than
having replayed there — surfaced in the manifest (`port.forced_state`) and the
UI note, never silent. When the port gains real trace replay (S3) the spec
migrates into trace ops and `forced_state` dies.

## Phases

### S1 — studio core + first live session  ← NOW (2026-06-10)
- `ANCHOR_CAP_MAX` 8→64 (one line) so a 24–64-frame window fits.
- `tools/trace_studio/` package: paths, model (spec/ops/segments/timeline/
  session/drill), drive (port via run-openmare.sh + grabs collection; retail
  via `frida_capture.run_capture` with `input_trace_path` +
  `capture_at_anchor` expansion + `anchor_trace`; concurrent runner; caps
  probe), transport (label rename + `frame_io.convert_dir` + ffmpeg all-intra
  encode), analysis (pixeldiff per-label + anchor-parity verdict), edits
  (marks registry: note/crop; apply → worklist.md), server (routes table,
  jobs, HTTP-Range), record (wrap `--record-input`), capture orchestrator
  (spec-driven), cli (`capture|recapture|drill|serve|triage|record`).
- `tools/trace_studio_web/` SPA: port verbatim minus TraceEditor (segtrace
  editor — meaningless for message traces until S3); SessionPicker, Filmstrip,
  VideoStage (+box-select crop), DiffRibbon, ScrubBar, MarkBar, JobTray,
  RecordPanel, IteratePanel, DrillBar, VerdictPanel.
- Tests: `tools/test_trace_studio_*.py` (spec, session/timeline, label math,
  drill window) wired into the pre-commit suite.
- **First live sessions**: `ingame-panel` (port `--render-town` forced vs
  retail `new_game.jsonl`→INGAME, window INGAME+0..; the current work front —
  panel widgets) and `menu-idle` (true both-sides-live MAIN_MENU window).
  Serve, user scrubs + confirms. Acceptance: kept-count parity, diff ribbon
  flags the known gaps (565 noise, unported widgets), recapture `--only port`
  loop works end-to-end.

### S2 — divergence workflow depth
- ✅ **`triage` (pm49b)** — `analysis/triage.rank_labels` + the `triage` CLI:
  ranks a session's labels by **gt8** (pixels >8/ch — sees through the 565
  noise floor), reports the static floor + each label's excess above it, and
  prints `drill --at` commands for the frame-specific outliers. On
  `ingame-panel` it correctly flags only label 0 (the port pre-present black
  frame, +487 K gt8) and treats the ~805 K clustered rest as the floor.
  Tested (`tools/test_trace_studio_triage.py`), and the studio's Python tests
  are now **actually run** by the pre-commit hook (a `tools/trace_studio/**`
  or `test_trace_studio_*` change gates on them — the S1 wiring that was
  claimed but missing).
- ✅ **crop-zoom → llm-feed push (pm50)** — the box→pixel-detail→phone loop the
  user runs by hand, packaged into the studio. `analysis/zoom.build_zoom`
  resolves a label's port+retail frame pngs, crops to the SPA box, and
  NEAREST-upscales ≥3× (the zoom-3to1 rule, floored) into a port│retail│Δ sheet
  on disk; `analysis/feed.push_zoom` pushes it to the llm-feed (best-effort —
  feed-down still renders the zoom, never fatal). Surfaced three ways: CLI
  `feed <session> --label L [--box X0,Y0,X1,Y1]`, route `POST /s/<sess>/feed`,
  and a **📲 feed** button in the MarkBar crop lightbox + on every box mark.
  The Δ panel uses threshold 8 (== the triage gt8 criterion), so the red-tint
  flags structural divergence, not the 565 1-LSB floor. The NEAREST renderer is
  the single source of truth in `tools/analyze/zoom_compare.render_sheet`
  (refactored out of its `main()`; the CLI is unchanged). Tested
  (`tools/test_trace_studio_zoom.py`).
- ✅ **per-session `worklist.md` from marks** — `edits/apply.apply` + the
  `apply` CLI/route turn a session's marks (`edits.jsonl`) into an actionable
  divergence list (landed with S1; the `apply` path is live).
- TODO: SUBSCREEN coverage as port menu screens land.
- Anchor-parity verdict hardened: ordered anchor-sequence compare within the
  window; load/screen transitions as seams once a NOWLOADING anchor exists.

### S3 — port-side trace replay (the big engine milestone)  ← IN PROGRESS
- ✅ **segtrace v1 distiller (pm51)** — `trace_studio.model.distill` (pure core)
  + `tools/distill_segtrace.py` (CLI). Takes a recording's two absolute-frame
  streams (input.jsonl messages + anchors.jsonl firings) → the anchor-gated
  segtrace: every anchor firing becomes a `{"wait": NAME}` sync op, the messages
  after it rebase to frames relative to it, and a spec capture window →
  `{"caprange":[start,count,stride]}`. The emitted op vocabulary is exactly what
  `model/segments.parse_segments` already reads, so one format feeds the studio
  timeline, the port parser, and the retail replay. Slims off recording-only
  fields (seq/t_ms/hwnd); `--drop-moves` for button-only. Named
  `distill_segtrace.py` (not the plan's `distill_trace.py`) to avoid colliding
  with the existing ddmin minimiser `tools/analyze/distill_trace.py`. Tested
  (`test_trace_studio_distill.py`: segment/rebase + caprange + slim + a
  round-trip through parse_segments/resolve_bases that proves the rebase is
  invertible). Verified on the real new_game trace: New-Game click → MAIN_MENU
  seg, Start confirm → SUBSCREEN-relative f110, caprange in the INGAME seg.
- ✅ **port exe `--input-trace` (pm52/pm53)** — `src/input_segtrace.{c,h}`: a
  PURE replay scheduler (parse + segment-gate + schedule, host-tested,
  `tests/test_input_segtrace.c` 24 checks) wired into `src/main.c`. The main
  loop ticks it each frame; anchor firings (tee'd off `anchor_trace`'s sink)
  open segments at the firing frame; due rows dispatch into the port's own input
  path (`g_mouse_x/y` for moves, `menu_on_click` for left-down). Coords from
  lParam (CLIENT == the port's 800×600 menu space). **Verified live:** the port
  replays the new_game MAIN_MENU hover — gold tracks the cursor onto Single Game
  (change-bbox = its atlas slot), the replayed click hit-tests item 2 →
  scene_push stub. Because the menu sub-screens are unported, the replay stops
  at MAIN_MENU (the SUBSCREEN/INGAME segments never open on the port) — i.e.
  `forced_state` shrinks to INGAME-only exactly as planned, until scene_push +
  the sub-screens land.
- ✅ **retail agent segment-gated replay (pm54)** — `frida_capture.py` auto-
  detects a segtrace (`--input-trace …seg.jsonl`, by content) and passes its op
  stream as `input_segtrace`; the agent unifies replay on the port's segment
  model (`g_input_segs`: segment 0 = raw rows at base 0 == absolute replay, the
  proven path; later segments wait on an anchor). `anchorTick` tees each
  screen-state edge to the replay; the input-force `onLeave` opens the awaited
  segment based at the firing frame and drains its rebased rows — the per-row
  injection (IME class-gate + Send/Post/globals split) is byte-identical to the
  absolute path, **only the scheduling changed**. Both targets now consume the
  SAME segtrace. **Re-verified live** (`runs/seg-verify-retail/`): MAIN_MENU@1 /
  SUBSCREEN@216 / INGAME@339, confirm click at abs 326 (SUBSCREEN base 216 + rel
  110) — turbo-immune. The `ingame-panel` spec now points at `new_game.seg.jsonl`
  (recaptured). See findings/input-trace.md §"Anchor-gated segtrace replay".
- Menu round-trip traces now replay anchor-gated on both targets; `forced_state`
  shrinks to INGAME only (until scene_push/save-load port).
- ✅ **port scene_push → first sub-screen replays (pm55)** — the menu's
  scene_push now has a port seam (`menu_set_scene_push` → `main_scene_push`),
  and the first sub-screen renders: Single Game (item 2, scene 3) = the new-game
  "Game settings" backdrop (`src/subscreen.c`). The port-side SUBSCREEN anchor
  fires (`anchor_world.subscreen_active`), so the port **genuinely replays
  MAIN_MENU → SUBSCREEN** — `forced_state` is now retired for the menu
  round-trip up to SUBSCREEN (INGAME-only remains). New live session
  **`newgame-subscreen`** (`forced_state:false`, both sides replay the same
  segtrace; backdrop user-confirmed 1:1, pm55). The port drive now stages the
  spec's input trace into the game dir so a port-replay session is
  self-contained (`drive/port.py`).
- TraceEditor returns (message-row flavored), working-trace model from
  openrecet (edit → recapture without re-recording).

### S4 — state oracle + call-trace verdict
- Wire the existing call-trace machinery (port `--call-trace`; retail
  calltrace VAs via `tools/gen_calltrace_vas.py`) into a flow_diff-style
  verdict + StatePanel state.jsonl; PHASE-CLEAN gating for ported subsystems.

### Deferred / anti-goals
- Load-seam suppression (D1) and local-disk staging (D2): pointless until the
  port has loads; retail runs are short (≤ ~1500 turbo frames). Revisit when a
  session's wall-clock exceeds ~60 s.
- No SSIM, no approximate gates (archive/harness-roadmap.md anti-goals hold).
- No Wine.

## Layout

```
tools/trace_studio.py            # launcher (mirrors openrecet)
tools/trace_studio/              # package (see S1 list)
tools/trace_studio_web/          # SPA
runs/trace-studio/<session>/     # spec.json, session.json, port/, retail/,
                                 # diff/, *.mp4, edits.jsonl, marks…
```

## Conventions
- Serve: `nix develop --command python3 tools/trace_studio.py serve
  --session <name>` via the Bash tool's run_in_background. Default port
  **8781** (8778 = openrecet's studio, 8780 = OpenLords2's — the sibling
  studios run side by side).
  Readiness: `curl --retry-connrefused`. Kill by port (`ss -ltnp`), never
  `pkill -f` (self-match).
- The user's browser is the visual oracle; headless guard = curl every
  `/web/...` import path → 200 + `node --check` each .mjs.
- Sessions are the standing live artifact: after any render-affecting commit,
  `recapture <live-session> --only port` so the user can immediately check.
