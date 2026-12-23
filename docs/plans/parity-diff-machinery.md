# Plan: structural-parity diff machinery (mirror openrecet)

> Goal: methodically chase **structural parity** with retail —
> spot missing/unported calls, locate the writers of opaque state, and
> drive scenarios that trigger specific rendering paths — the same way
> `../openrecet` does. openrecet credits this machinery with accelerating
> convergence to correct rendering-path ports; OpenMare currently has only
> the input-trace replay + frame capture (see `archive/harness-roadmap.md`,
> `project_windowed_input_harness`). This plan brings the rest.
>
> Status 2026-05-29: **Phase 1 DONE + validated end-to-end** (chips 1–6).
> Frida-safe full VA set vetted (`tools/calltrace_vas_frida_safe.json`, 4132
> of 4137; 5 excluded). First whole-engine diff against the retail menu
> hover-redraw frame produced the call-graph-verified menu-render chip list —
> `docs/findings/menu-render-callgraph.md`. Phases 2–5 still open. Sibling
> reference: `/opt/src/openrecet/tools/`.

## What openrecet has (and we're mirroring)

| openrecet tool | what it does | OpenMare status |
|---|---|---|
| `frida_capture.py --call-trace` + `src/call_trace.h` + `call_trace_diff.py` / `call_trace_view.py` | per-frame retail↔port **call-graph diff**: overlap / retail-only (unported) / port-only (divergence) | **Phase 1 — building now** |
| `mem_watch.py` (Frida `MemoryAccessMonitor`) | write-protect a retail region → trap accesses → faulting VA → owning fn → chip to port | Phase 2 |
| `render_diff.py` (`--d3d-trace` both sides) | per-frame D3D/state-trace divergence (SequenceMatcher, state-collapse, scope filters) | Phase 3 (retail SGL/d3d9/ddraw emitters already exist; port side missing) |
| `scenario-test.py` (+ `tests/scenarios/*/`) | deterministic input-trace scenarios → frames + goldens, `--target retail/port/both`, side-by-side | Phase 4 (we have replay+capture; need goldens + port-driving + scenario dir) |
| `state_diff/oracle.c` | native struct/global state oracle, diffed retail↔port at matching frames | Phase 5 (stretch) |

The through-line: **drive both retail and the port through the same
scenario, emit the same trace schema from each, diff, fix the first
divergence, repeat.**

## The frame-anchor problem (user-flagged 2026-05-29)

Absolute frame counts from process start are **not** deterministic across
runs (boot timing varies; later gameplay is non-deterministic by nature).
Every diff/capture must be anchorable to a **deterministic event**, not an
absolute frame. openrecet solves this with `--align-on-first 0xVA` in
`call_trace_diff.py` (each side's frames are renumbered relative to the
first frame a chosen anchor VA fired). We adopt the same convention
everywhere:

- **Anchor event** = a VA (engine fn) or a marker firing once per scenario.
  For the main menu: the first draw of the menu BG (cache key 6) or the
  first `OnMouseMove`/menu-dispatch call once the menu screen is live.
- All tools accept `--anchor 0xVA` (retail) / a matching port marker, and
  diff in **anchor-relative** frame space (frame 0 = anchor fire).
- Where 1:1 retail pinning is impossible (the user noted it's only
  nice-to-have, and later scenarios are non-deterministic), fall back to
  **set-overlap** diffs over a frame *window* after the anchor, not
  exact-frame matching.

## Phase 1 — call-trace diff (the backbone)

### Retail side (`frida_capture.py --call-trace`, agent emitter)
- Agent `Interceptor.attach`es `onEnter` on every VA in a **vetted** list
  (`tools/calltrace_vas.json`), emits `{va, ret_va, frame}` batched per
  frame (flush on frame bump + at a size cap), `frame` = `var_frame_counter`
  (already wired). `va` = Ghidra VA; `ret_va` = caller PC module-relative.
- **VA list:** seed from `docs/decompiled/functions.csv` engine-proper
  functions (entry < `0x630000`, non-thunk). Hooking ~4k functions is
  heavy and **some destabilize the engine when hooked** — port
  `bisect_call_trace_vas.py`: binary-search the set, dropping batches that
  crash/hang retail, to produce a Frida-safe subset (openrecet vetted
  ~1979). Until bisected, scope to a subsystem (e.g. the `0x4b8xxx`–
  `0x4c1xxx` render/menu/input band) via `--call-trace-vas-file`.
- Pair with `--call-trace-frames i,j,k` or an anchor window so output
  doesn't saturate on hot functions.

### Port side (`src/call_trace.{c,h}`)
- `CALL_TRACE_ENTER(0xVA)` macro at the top of each ported function
  declares the engine VA it implements (explicit, lossless, doubles as
  port↔engine documentation — false positives impossible). Cost when off:
  one null-check on a static FILE*.
- `--call-trace <path>` + `--call-trace-frames`; `call_trace_begin_frame(N)`
  / `end_frame()` around the per-frame dispatch in `main.c` (mirror the
  frame counter). Same JSONL schema as the agent.
- Annotate the already-ported chain: winmain/bootstrap (`0x64be10`,
  `0x655732`, `app_init_instance@0x463240`, `ui_screen_message_loop@0x4b70c0`, `main_loop_body@0x4b8a40`,
  `frame_limiter@0x4bd180`, `end_of_frame@0x4b8ff0`), renderer bring-up, the M1 menu path.

### Diff (`tools/analyze/call_trace_diff.py`, `call_trace_view.py`)
- Per (anchor-aligned) frame: **overlap** / **retail-only** (= unported fn
  *or* a ported fn missing its `CALL_TRACE_ENTER`) / **port-only** (=
  structural divergence). Cross-reference VAs against `functions.csv` +
  `port-ledger.json` for names + port status.
- `call_trace_view.py`: ordered per-frame table with a "ported?" hint
  (grep src/ for the VA / `FUN_<off>`), so retail-only rows are
  immediately actionable as the next chips.
- Feeds the **port frontier**: retail-only VAs reachable from ported code
  are exactly `gen_frontier.py`'s "what to port next", now empirically
  confirmed per scenario instead of statically guessed.

## Phase 2 — memory write/read intercept (`tools/mem_watch.py`)
- Frida `MemoryAccessMonitor` write-protects one or more engine regions
  (`--region VA:SIZE[:LABEL]`, Ghidra VAs, page-granular) in retail; every
  trapped access logs the faulting instruction VA → owning engine fn (via
  ledger) → the chip whose port fills/reads that state. Arm **pre-resume**
  so init-time writers are caught on first write.
- Use when a port renders stale/zero because the filler of some struct/
  global isn't ported and can't be found by reading the decompile (indirect
  dispatch / dropped from Ghidra). Output: ranked writer table → owning fn +
  port status. (Direct analogue of openrecet's HOUSE shop_table unblock.)
- OpenMare first targets: the menu/scene globals (`CMainFrame` fields, the
  scene array at `+0x1e8/+0x1f0`), the mouse globals already mapped
  (`g_mouse_x@0x6dab50/48`), and SGL secondary-surface state.

## Phase 3 — render/state-trace diff (`tools/analyze/render_diff.py`)
- Retail already emits `--sgl-trace` / `--d3d9-trace` / `--ddraw-trace`
  (openmare-agent.js). **Missing: the port side** — instrument the port's
  own `sgl_*` calls (a thin wrapper layer logging the same schema, gated by
  `--sgl-trace <path>`), so we can diff retail-vs-port SGL/D3D call streams.
- `render_diff.py`: per-frame align via `difflib.SequenceMatcher` keyed by
  `(op, canonical_args)`, after collapsing redundant state writes; print the
  first divergence with a ±N context window; `--scope VA:VA` to narrow to
  one walker. This is what pinpoints "we drew X, retail drew Y here".

## Phase 4 — scenario harness (`tools/scenario-test.py`)
- `tests/scenarios/<name>/`: `scenario.yaml` (capture frames, anchor VA,
  max-frames), `trace.jsonl` (input trace — the mouse-safe replay we already
  have), `golden/` (port) + `golden-retail/` (Frida `--bless`).
- `--target retail|port|both`; `both` runs each, diffs vs its golden, and
  drops an `ours|retail` side-by-side contact sheet (eog review — see
  `feedback_test_harness_conventions`). Headless + turbo by default.
- **Input injection to trigger rendering paths:** scenarios are the recorded
  WM_* traces driven via the mouse-safe replay (hover item → gold path;
  click → submenu/quit path; key traces → text paths). This is how we
  deliberately reach a render path to diff it, rather than hoping it
  happens. Seed scenarios: `boot-title`, `menu-hover-sweep`, `menu-exit`.
- **Port-driving gap:** the current input-force hook is gated on
  `g_is_retail_target`; the port reads `WM_MOUSEMOVE` via its WndProc, so
  the harness can `SendMessage` it — but the agent must (a) arm input-force
  for the port module too and (b) source frame timing from the port's own
  counter (or the anchor), since the retail RVA frame hook won't bind. Small
  agent change; needed before `--target port` scenarios run.

## Phase 5 — state oracle (stretch)
- A native oracle (à la `state_diff/oracle.c`) that snapshots chosen
  struct/global fields on both sides at the anchor + offsets and diffs
  field-by-field. Higher fidelity than render-trace for "the data feeding
  the draw diverged". Defer until Phases 1–3 expose a concrete need.

## Build order (chips)
1. Port-side `src/call_trace.{c,h}` + `main.c` wiring + first annotations.
2. Retail-side call-trace emitter in `openmare-agent.js` + `frida_capture.py`
   CLI (`--call-trace`, `--call-trace-vas-file`, `--call-trace-frames`).
3. `tools/gen_calltrace_vas.py` — emit a scoped default VA list from
   `functions.csv` (engine-proper, optional address band).
4. `tools/analyze/call_trace_diff.py` (+ `--anchor`/`--align-on-first`).
5. `tools/analyze/call_trace_view.py`.
6. `tools/bisect_call_trace_vas.py` — vet the Frida-safe set.
7. `tools/mem_watch.py` (Phase 2).
8. Port `--sgl-trace` emitter + `tools/analyze/render_diff.py` (Phase 3).
9. `--target port` driving in the agent + `tools/scenario-test.py` + seed
   scenarios (Phase 4).
10. State oracle (Phase 5, stretch).

Each tool mirrors the openrecet counterpart's CLI/schema so the same mental
model + any shared analysis carries across the two projects.
