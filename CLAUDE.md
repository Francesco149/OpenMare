# OpenMare — Claude session guide

OpenMare is a from-scratch, RE-driven preservation port of **Patrician 3**
(`Patrician3.exe` engine + `ddraw_Dll.dll` SGL renderer). It's a **drop-in**:
`src/` reimplements engine-proper functions and *links* the original CRT/MFC/STL
tail rather than porting it. Verify every visual against retail.

## Orient in 60 seconds (full detail: `docs/AGENT-WORKFLOW.md`)
1. `docs/STATUS.md` — headline % ported, current phase + blocker (DERIVED).
2. Top 1–2 entries of `docs/PROGRESS.md` — the live thread + "Next session"
   picks. **Reverse-chronological: newest at the TOP** (`head`, not `tail`).
3. `docs/ROADMAP.md` + `docs/port-frontier.md` — next milestones / next chips.
4. `docs/findings/<subsystem>.md` for whatever you touch (`findings/INDEX.md` maps).
   Native trace studio: `docs/findings/native-trace-studio-capture.md` (the browser
   SPA under `docs/plans/trace-studio.md` is ARCHIVED — don't reference it).

## Trace Studio — the port↔retail visual workhorse (NATIVE viewer)
The user's main oracle: the **native viewer**
(`tools/trace_studio_native/viewer/viewer.exe`) — a 32-bit ImGui scrubber that
re-renders a captured `sgltrace.bin` through the real in-process SGL core.
**The old browser SPA (`tools/trace_studio.py`, port 8781,
`docs/plans/trace-studio.md`) is ARCHIVED — never start, link, or reference it.**

**Desktop + Start-Menu shortcut** ("OpenMare Trace Studio", installed by
`tools/trace_studio_native/install-studio-shortcut.sh`) opens the viewer on the
CURRENT capture — a STABLE `.lnk` → `C:\openmare-studio\open-studio.bat` → reads
`studio-current.txt` (the viewer argv) → `start viewer.exe`. **Keep it pointed at
the live trace:** `port_capture.py` auto-updates it (`studio_pointer.write_pointer`)
on every capture; repoint by hand with
`python3 tools/trace_studio_native/studio_pointer.py runs/trace-studio-native/<session>`.
(Re-run the install script after rebuilding the viewer; it refreshes the C:\ copy.)

**Capture** → `runs/trace-studio-native/<session>/` (proxy-staged, restores on exit):
```
nix develop --command python3 tools/trace_studio_native/port_capture.py  --session ingame --args --render-town
nix develop --command python3 tools/trace_studio_native/retail_capture.py --session retail-menu --anchor MAIN_MENU
```
**After any render-affecting commit, recapture** (`port_capture.py --session …`) so
the shortcut + the user's next click show the new frames. The viewer is single-
container today (port OR retail; the diff ribbon is a TODO — see
`docs/findings/native-trace-studio-capture.md`). Push pixel-detail crops to the
**llm-feed** (never eog/feh); zoom ≥3:1 NEAREST for single-pixel detail.

## Everything runs inside `nix develop`
`python3`, `frida`, `ghidra-*`, `i686-w64-mingw32-gcc` are flake-provided — they
are NOT on PATH outside the dev shell. (Commonly forgotten.)

## Conventions
- **Subagents forbidden for RE *work*** (`PLAN.md` §7). Carve-outs: pure
  mechanical batch + read-only survey/audit fan-outs (orchestrator synthesizes).
- Derived files (`STATUS.md`, `port-ledger.*`, `port-frontier.md`) regenerate from
  `tools/gen_port_ledger.py` + `tools/gen_frontier.py` and are auto-staged by the
  pre-commit hook — **never hand-edit**.
- Commit autonomously in logical units; cite engine quirks
  (`findings/engine-quirks.md`) in commit messages.
- Tests: `make -C tests run` (C host suite). The pre-commit hook still runs the
  legacy `tools/test_trace_studio_*.py` suite when `tools/trace_studio/**` changes
  — that's the **archived** browser studio (kept green, not the active tool).
- Retail capture goes through `tools/frida_capture.py` against the remote
  frida-server (`cutestation.soy:27042`, baked default). The retail replay path
  (IME class-gate + frame-drain in `tools/frida/openmare-agent.js`) is delicate
  and proven — change carefully and re-verify INGAME@339.
