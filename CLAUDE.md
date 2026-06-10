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
   Active build: `docs/plans/trace-studio.md`.

## Trace Studio — the port↔retail visual workhorse (`docs/plans/trace-studio.md`)
The user's main oracle: a browser SPA to scrub/compare port vs retail and confirm
parity the moment a fix lands.

**At session start, START THE STUDIO if it isn't already running**, so the user
can open it any time:
```
ss -ltnp | grep :8781        # 8781 = OpenMare's (8778 openrecet, 8780 OpenLords2)
# if absent, run_in_background, inside nix develop:
nix develop --command python3 tools/trace_studio.py serve --session ingame-panel
curl -s --retry-connrefused http://127.0.0.1:8781/web/app.mjs >/dev/null  # readiness
```
Sessions live in `runs/trace-studio/` (`ingame-panel` = the work front,
`menu-idle`). Kill by port via `ss -ltnp` — **never `pkill -f`** (self-matches).

**LINK THE SESSION whenever there's something for the user to check.** Give the
URL + say exactly what to look at, e.g.:
> Ready to check: http://127.0.0.1:8781/?session=ingame-panel — scrub the diff
> ribbon at label 0, the panel widgets diverge.

After any render-affecting commit, `recapture <session> --only port` (or `--only
retail` after a retail-replay change) so the user sees the new frames immediately.
Push pixel-detail crops to the **llm-feed** (never eog/feh); box-select in the SPA
has a 📲 feed button. Zoom ≥3:1 NEAREST for single-pixel detail.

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
- Tests: `make -C tests run` (C host suite); studio Python tests run via the
  pre-commit hook on `tools/trace_studio/**` changes.
- Retail capture goes through `tools/frida_capture.py` against the remote
  frida-server (`cutestation.soy:27042`, baked default). The retail replay path
  (IME class-gate + frame-drain in `tools/frida/openmare-agent.js`) is delicate
  and proven — change carefully and re-verify INGAME@339.
