# OpenMare — agent entry point

From-scratch, RE-driven preservation port of **Patrician 3** (`Patrician3.exe` engine + its game DLLs). Goal
(`docs/plans/mass-port.md`, the plan of record since 2026-12-22): `openmare-standalone.exe`, the game played with no
retail code; the user's own exe and DLLs supply data only. The whole engine is **generated as C** from the decompiler's
syntax trees (`tools/port/emit.py` + `kb/` → `src/p3/`), checked against retail on the user's own GOG install. The older
hand-written modules of `src/` are superseded function by function. Legal line: **never redistribute game assets**
(never commit game data, decompiled output or saves; `src/p3/*.c` stays gitignored: `emit.py` makes it again in seconds).

## Session start
1. `git log -n 5 --oneline`
2. `docs/FRONT.md` — the active front, ★ next micro-task, human queue. `docs/STATUS.md` = derived numbers (emitted,
   reached, clean, diverged, documented) + the same front.
3. Top entry of `docs/PROGRESS.md` (**newest at the TOP**) + `docs/findings/<subsystem>.md` for whatever you touch.
4. At session end: report pending human items (FRONT §Human queue), ranked by what they unblock.

| about to touch | read |
|---|---|
| the porting loop, evidence, who owns which file | `docs/AGENT-WORKFLOW.md` |
| the product `openmare-standalone.exe`, the proof | `docs/standalone.md` |
| what comes next and why | `docs/plans/mass-port.md`, `docs/FRONT.md` |
| names, types, comments (`kb/`) | `kb/README.md` |
| rhost, hand hooks, `--port` specs, scenarios, saves | `tools/rhost/README.md`; internals `docs/findings/in-process-retail-host.md` |
| driving retail, play campaigns | `tools/drive/README.md`, `tools/drive/DRIVER.md`, `docs/plans/campaigns.md` |
| the game itself: features, rules, screens, coverage | `docs/game/README.md` |
| a subsystem, an address, an exe / DLL fact | `docs/findings/INDEX.md`, `kb/modules.tsv` |
| float code | `docs/findings/x87-float-semantics.md` |
| a scenario that plays differently | `tools/port/debug/README.md` |
| something that looks like a retail bug | `docs/findings/engine-quirks.md` |
| an old approach | `docs/archive/` |

**Hosts.**
- **maximus** — this Arch box. Native `python3`/`gcc`/`i686-w64-mingw32-gcc`/`wine`;
  `nix develop --command …` = the pinned devshell (port build, tests, hooks, `frida`/`ghidra-*`).
- **`ssh win`** — the Windows 11 desktop (OpenSSH on :2222, PowerShell). rhost jobs go through the queue runner (`tools/rhost/README.md`).
  IDA Pro 9.4 lives here (`C:\om-ida\`). Our dirs/tasks are `C:\om-*` / `om-rhost-runner`.
- **bunker** — rhost headless under wine while its ssh is open, only in our pool (`/var/lib/om-bunker/`,
  `om-bunker-pool.service`; `tools/bunker/`).
- **Exit 75** = a run refused to start: `DISK LOW` or `LOW MEMORY`. Drivers stop and report it, never work around it; the orchestrator
  frees our space (`rhost.py prune --hours 0`, `offload park`) or asks the owner. No ssh / scp client to the box may be killed or
  time out (why: `tools/rhost/README.md` "Windows plumbing").
- **Memory:** every tool here runs in one slice of 10 GB (`tools/memcap.py`); your own heavy scripts: `python3 tools/memcap.py -m MIB -- CMD`.
  Wine batches go to bunker (`--target bunker`).
- If `ssh win`'s address is stale (the box on wifi): `export RHOST_WIN=win-wifi` — rhost.py and rd take it.
- Game: maximus `/mnt/ephemeral/gog/Patrician 3/`; Windows `C:\GOG Games\Patrician 3`
  (the owner's) and `C:\om-rhost\game\` (rhost's pristine copy).

## Methodology (2026-10-23 reset — `docs/audits/2026-10-23-rhost-methodology.md`)
**Verification foundation = rhost** (`tools/rhost/`): retail Patrician 3 runs INSIDE our
process, **hidden** and deterministically. Same scenario ⇒ the same retail state, apart from the
calibrated slots in `volatile.txt`. ~430 fps to the menu, ~150–200 in game. Mirrors openrecet's
reset. **Never let a run take over the desktop**: autonomous runs are hidden; only `record` and
`--show` open a visible window, and those are for the human.

**Porting loop** (`docs/AGENT-WORKFLOW.md` has the commands): emit (`tools/port/emit.py`) → `rhost.py build` → emulator
(`tools/port/lockstep.py`) → shadow (`rhost.py verify --port shadow:all`: beside retail) → replace (`rhost.py corpus --check --port replace:all`:
instead of retail; `hookbisect` names the breaker) → `tools/port/evidence.py`, right after the run → commit with the evidence line
(`rhost shadow: N calls / K scenarios, 0 divergences; replace: …`, or the divergence + why). Never edit a generated file: fix `emit.py` or
`kb/`, else `src/p3/manual/*.c`. "Ported" (emitted) and "verified" are never one number.

**Reading retail:** `python3 tools/ida/show.py VA [--asm|--xrefs]` (IDA 9.4 export in
`/mnt/ephemeral/openmare/decompiled-ida/<p3|sgl|…>/`: `all_ida.c`, `functions_ida.tsv` with callers/callees + FLIRT lib
flag); `tools/ida/peek.py` for bytes/tables. Re-export: `python3 tools/ida/ida.py export [TARGET..] [--kb]`, syntax
trees `ida.py ctree`.

**Hand-written `src/` modules** (superseded function by function): hooks and oracles, `tools/rhost/README.md` "Hooks".

**Scenarios.** `tests/scenarios/rh-*/trace.jsonl` (+ `expected.json`); window-client coords of
the 1280x1024 fake desktop. New ones: `rhost.py record NAME` (the human plays on the Windows
desktop).

**Gates.**
- `rhost.py det SCEN -n 3`: only `volatile.txt` slots may differ.
- `rhost.py corpus --check [--hybrid]`: every scenario vs its `expected.json`
  (`--bless` only for an intended change).

**Visual checks.** Trace Studio **native** viewer (`tools/trace_studio_native/`,
`docs/findings/native-trace-studio-capture.md`) for PORT captures (`port_capture.py`); a rhost
SGL-stream capture for the retail side is a TODO. Retail shots: `rhost.py run SCEN --shot-at F`.
Pixel crops ≥3:1 NEAREST, read them yourself. Human eyes for visual equivalence,
feel and audio only.

**Driving retail live** (`tools/drive/README.md`; a driver's card: `tools/drive/DRIVER.md`): `./rd` steps, clicks, reads state and text, takes
savestates and files a checked run as a scenario. Hosts: `RD_HOST=auto|win|bunker|wine`. Coverage campaigns: a task file in
`tools/drive/tasks/` + DRIVER.md to a subagent; `tools/drive/agent.sh` (API-billed) only when the owner says so (`RD_API_OK=1`).

**Retired, never run, extend or link** (`docs/archive/retired-tools.md`): the Frida drive, the live-probe MCP, the Ghidra exports, the browser
Trace Studio, the from-scratch front end `openmare.exe`.

## Parity rules
- **Attribute a divergence before suspecting logic:** inputs → RNG → timeline → logic. rhost
  pins all of these for retail.
- **x87** (`docs/findings/x87-float-semantics.md`, quirks #103/#104): retail runs at 53 bits (CW 0x027F) and rounds only where it spills. Write
  float code from the disassembly with the primitives of `src/x87.h`, never from pseudocode; `tools/analyze/x87_ops.py VA` shows the spill widths.
- Earlier "byte-faithful / 1:1" claims (ships, econ_tick, mtrack, trade_op, worldsave…) are
  **unverified** until a rhost hook checks them.
- Engine quirks (retail ground truth only) → `docs/findings/engine-quirks.md`; cite them in
  commit messages.
- Saves stay compatible with retail; quirks are reproduced, not fixed.

## Build / run / test
- **Generated port:** `python3 tools/port/emit.py` → `src/p3/` (run it in every fresh checkout / worktree);
  `rhost.py build` compiles it into rhost.
- **Status pages:** `python3 tools/gen_port_ledger.py` (the hook runs it).
- **Host tests:** `nix develop --command make -C tests run` (C, ASan/UBSan).
- **rhost:** `python3 tools/rhost/rhost.py setup|boot|run|det|corpus|verify|coverage|record|diff|prune`
  (auto build + stage; `--target win|wine|bunker`, `--headless`). Results → `/mnt/ephemeral/openmare/rhost-runs/`
  (wine: `rhost-wine/runs/`, bunker: `bunker-runs/`).
- **rd:** `./rd --help`; runs in `/mnt/ephemeral/openmare/drive/runs/`. rhost internals and measurements: `docs/findings/in-process-retail-host.md`.
- **Saves** (`_saves/`) are user data: gitignored, never pushed, never committed, never linked, no `git add -A` in a worktree (why:
  `tools/rhost/README.md` "Saves"). Back them up with `tools/backup-saves.sh` (cold, copy only) after filing scenarios.

## Conventions
- **Delegate** mechanical batch work, searches, read-only surveys and `rd` drivers; keep RE interpretation and parity
  adjudication (the main session synthesizes).
- **Commits:** logical units, without being asked; master only; push only when asked. Hooks
  (`core.hooksPath=tools/git-hooks`, set by `tools/setup.sh`): `pre-commit` regenerates the
  derived `STATUS.md` / `port-ledger.*` (**never hand-edit**; universe = the IDA export; `port-evidence.tsv` is
  `evidence.py`'s) and runs the host suite on C changes; `commit-msg` adds the co-author trailer from
  `OPENMARE_AI_COAUTHOR='<your exact model name> <noreply@anthropic.com>'` (unset: untouched).
- **Knowledge in `docs/`.** `FRONT.md` holds only open work; resolved arcs move to
  `PROGRESS.md` / findings in the same edit. Archive, don't delete prose (`docs/archive/`).
- **Human verification:** one-command setup + exactly what to look for.

## Storage on maximus
Finished batches of `/mnt/ephemeral/openmare/rhost-runs/` are parked on cold (`offload where|fetch|park`); the rest of `/mnt/ephemeral/openmare/`
and the GOG install stay local.
