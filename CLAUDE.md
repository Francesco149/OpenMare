# OpenMare — agent entry point

From-scratch, RE-driven preservation port of **Patrician 3** (`Patrician3.exe` engine +
`ddraw_Dll.dll` SGL renderer). A **drop-in**: `src/` reimplements engine-proper functions and
*links* the original CRT/MFC/STL tail rather than porting it. Goal: structural parity with the
retail engine, proven behaviorally against the user's own GOG install. Legal line: **never
redistribute game assets** (never commit game data, decompiled output or saves).

## Session start
1. `git log -n 5 --oneline`
2. `docs/FRONT.md` — the active front, ★ next micro-task, human queue. (`docs/STATUS.md` =
   derived headline + the same front.)
3. Top entry of `docs/PROGRESS.md` (**newest at the TOP**) + `docs/findings/<subsystem>.md`
   for whatever you touch (`findings/INDEX.md` maps).
4. At session end: report pending human items (FRONT §Human queue), ranked by what they unblock.

**Hosts.**
- **maximus** — this Arch box. Native `python3`/`gcc`/`i686-w64-mingw32-gcc`/`wine`;
  `nix develop --command …` = the pinned devshell (port build, tests, hooks, `frida`/`ghidra-*`).
- **`ssh win`** — the Windows 11 desktop (OpenSSH on :2222, PowerShell). sshd runs in session 0
  (no desktop ⇒ no D3D), so rhost jobs go through the queue runner (`tools/rhost/README.md`).
  IDA Pro 9.4 lives here (`C:\om-ida\`). Our dirs/tasks are `C:\om-*` / `om-rhost-runner`;
  **never touch the siblings' `C:\orc-*` (openrecet), `C:\oss-*` (OpenSummoners), `C:\ol2-*`
  (OpenLords2), `C:\de-*` (DioramaEngine); never kill processes by name** (by PID + our exe path only).
- **bunker** — temporary NixOS box, `root@10.0.10.58` (`RHOST_BUNKER`; access is lost on reboot): rhost headless
  under wine in OUR pool only (`/var/lib/om-bunker/`, `om-bunker-pool.service`, 4 G / 6 CPUs; `tools/bunker/`).
  Never touch the siblings' `/var/lib/orc-bunker` / `orc-bunker-*`. Teardown: `python3 tools/bunker/bunker.py teardown`.
- **Disk space gates every run** (2026-11-17: a full C: wedged the Windows box — every sshd session born then spun a
  core): runs refuse to start when the Windows C: < 4 GB, maximus < 5 GB or bunker < 3 GB free, exit 75 `DISK LOW`.
  Drivers stop and report it; the orchestrator frees our space (`rhost.py prune --hours 0`, `offload park`) or asks the
  owner, then resumes them. Never work around it. No ssh/scp client to the box may end a session on its own (rhost.py
  `SSH_OPTS`: no ServerAlive give-up, no kill, no retry after a mid-transfer failure).
- If `ssh win`'s address is stale (the box on wifi): `export RHOST_WIN=win-wifi` — rhost.py and rd take it.
- Game: maximus `/mnt/ephemeral/gog/Patrician 3/`; Windows `C:\GOG Games\Patrician 3`
  (the owner's) and `C:\om-rhost\game\` (rhost's pristine copy).

## Methodology (2026-10-23 reset — `docs/audits/2026-10-23-rhost-methodology.md`)
**Verification foundation = rhost** (`tools/rhost/`): retail Patrician 3 runs INSIDE our
process, **hidden** and deterministically. Same scenario ⇒ the same retail state, apart from the
calibrated slots in `volatile.txt`. ~430 fps to the menu, ~150–200 in game. Mirrors openrecet's
reset. **Never let a run take over the desktop**: autonomous runs are hidden; only `record` and
`--show` open a visible window, and those are for the human.

**Porting loop (per function):**
1. **Read:** `python3 tools/ida/show.py VA [--asm|--xrefs]` (IDA 9.4 export in
   `/mnt/ephemeral/openmare/decompiled-ida/<p3|sgl|…>/`: `all_ida.c`, `functions_ida.tsv` with
   callers/callees + FLIRT lib flag); `tools/ida/peek.py` for bytes/tables. Re-export:
   `python3 tools/ida/ida.py export [TARGET..] [--kb]`. The Ghidra tree (`docs/decompiled/`) is
   legacy.
2. **Write** the C port with retail semantics; cite the VA.
3. **Verify vs retail on identical state:** wrapper + row in `tools/rhost/rh_hooks.c`, name in
   `VERIFY_HOOKS` (`rhost.py`); `rhost.py verify` (shadow: port runs beside retail, divergences
   reported) then `rhost.py corpus --check --hybrid` (replace: port runs INSTEAD of retail; end
   state + frame hashes must match). A port fn never calls its own retail VA. For a function the
   corpus rarely reaches that only touches the record it is handed: an oracle in
   `rh_hooks.c` ORACLES, `rhost.py oracle NAME|all` (retail called directly on 1M inputs).
4. **Commit with the evidence line:** `rhost shadow: N calls / K scenarios, 0 divergences;
   replace: corpus --check --hybrid PASS` (or the divergence + why).

**Scenarios.** `tests/scenarios/rh-*/trace.jsonl` (+ `expected.json`); window-client coords of
the 1280x1024 fake desktop. New ones: `rhost.py record NAME` (the human plays on the Windows
desktop). The older `new-game`/`title` dirs are Frida-era `scenario.yaml` specs (legacy).

**Gates.**
- `rhost.py det SCEN -n 3`: only `volatile.txt` slots may differ.
- `rhost.py corpus --check [--hybrid]`: every scenario vs its `expected.json`
  (`--bless` only for an intended change).

**Visual checks.** Trace Studio **native** viewer (`tools/trace_studio_native/`,
`docs/findings/native-trace-studio-capture.md`) for PORT captures (`port_capture.py`); a rhost
SGL-stream capture for the retail side is a TODO. Retail shots: `rhost.py run SCEN --shot-at F`.
Pixel crops → the **llm-feed** (never eog/feh), ≥3:1 NEAREST. Human eyes for visual equivalence,
feel and audio only.

**Agent-driven probing (2026-11-13 — `tools/drive/README.md`, card `tools/drive/DRIVER.md`).**
- `./rd` drives retail LIVE on rhost's headless devices (fake D3D9 under GOG's wrapper: `rh_dev9.c`): step,
  click (`c:X,Y`, `cg:` game coords), read state by name (`tools/drive/vars.json`), screen text with positions,
  real frames for free (`rd look`), in-process savestates, exploration search. A run = its movie (a flat trace);
  `rd check TASK` / `rd verify` / `rd file R NAME` → a scenario nobody played.
- Sessions: Windows box (WMI, session 0) → bunker (`tools/bunker`, own `om-bunker` pool) → wine here
  (`RD_HOST=auto|win|bunker|wine`). `rhost.py --target wine|bunker` / `--headless` for batches.
- Coverage campaigns: write `tools/drive/tasks/NAME.md`, hand DRIVER.md + the task to a subagent (on the
  session's model). `tools/drive/agent.sh` (API-billed) only with `RD_API_OK=1`, after the owner says in the session
  that credits are available (shared across projects, no balance query).
  Game knowledge for drivers: `docs/reference/game-guide.md`.

**Open Phase-0 items** (FRONT): grow the corpus (now by agents too); re-verify earlier "1:1" claims under rhost;
port-side determinism + portshots; host equality (wine / bunker hash like Windows).

**Retired (owner decision 2026-10-23) — kept for reference, never run or extend:**
- the Frida retail drive (`tools/frida_capture.py`, `tools/frida/`, remote frida-server,
  anchor traces in `traces/`, `scenario-test.py --target retail`, `retail_capture.py`);
- the live-probe MCP (`tools/openmare_mcp.py`, `tools/probe_daemon.py`; `.mcp.json` removed) and
  its client `tools/xcheck/`.

**Legacy — superseded, keep for reference, don't extend:**
- the Ghidra exports (`tools/ghidra-*`, `docs/decompiled*/`);
- the browser Trace Studio SPA (`tools/trace_studio.py`, `docs/plans/trace-studio.md`) — archived
  earlier; never start or link it.

## Parity rules
- **Attribute a divergence before suspecting logic:** inputs → RNG → timeline → logic. rhost
  pins all of these for retail.
- **x87** (quirks #103/#104, `docs/findings/x87-float-semantics.md`): retail CW = 0x027F (53-bit);
  MSVC6 rounds only where it spills, and the spill width (m32 vs m64) varies per function. The
  port builds `-std=gnu11`, but neither flag is retail-exact: write float code per `src/x87.h`
  (long double chains, `spill32`/`spill64` at retail's `fstp`s, `static const float` constants,
  `x87_ftol`) from the disassembly — `tools/analyze/x87_ops.py VA` shows the spill widths —
  and verify with an oracle or hook. `tools/analyze/cstd_diff.py` lists flag-dependent code.
- Earlier "byte-faithful / 1:1" claims (ships, econ_tick, mtrack, trade_op, worldsave…) are
  **unverified** until a rhost hook checks them.
- Engine quirks (retail ground truth only) → `docs/findings/engine-quirks.md`; cite them in
  commit messages.

## Build / run / test
- **Port:** `nix develop --command make -C src` → `build/openmare.exe` (+ `openmare-debug.exe`).
- **Host tests:** `nix develop --command make -C tests run` (C, ASan/UBSan).
- **rhost:** `python3 tools/rhost/rhost.py setup|boot|run|det|corpus|verify|coverage|record|diff|prune`
  (auto build + stage; `--target win|wine|bunker`, `--headless`). Results → `/mnt/ephemeral/openmare/rhost-runs/`
  (wine: `rhost-wine/runs/`).
- **rd:** `./rd new|play|click|key|type|status|text|eval|look|strip|ram|ck|undo|search|check|verify|movie|endsave|file|stop|ls`
  (`tools/drive/drive.py`); runs in `/mnt/ephemeral/openmare/drive/runs/`. Internals and
  measurements: `docs/findings/in-process-retail-host.md`.
- **Saves** (`_saves/`) are user data: gitignored, never pushed, never committed (pre-commit refuses any `_saves`
  path). Back them up with `tools/backup-saves.sh` (cold, copy only) after filing scenarios. **Git worktrees:** never put
  a link under `_saves` and never `git add -A` there — rhost.py finds the main checkout's `_saves` itself
  (`$RHOST_SAVES` overrides); a committed link once replaced master's blobs on merge (git deletes ignored files that
  collide with tracked paths).
- **Port exe on Windows:** `tools/run-openmare.sh`.

## Conventions
- **Subagents forbidden for RE *work*** (`docs/PLAN.md` §7). Carve-outs: pure mechanical batch +
  read-only survey/audit fan-outs (the orchestrator synthesizes).
- **Commits:** logical units, without being asked; master only; push only when asked. Hooks
  (`core.hooksPath=tools/git-hooks`, set by `tools/setup.sh`): `pre-commit` regenerates the
  derived `STATUS.md` / `port-ledger.*` / `port-frontier.md` (**never hand-edit**; universe = the
  IDA export) and runs the host suite on C changes; `commit-msg` stamps the co-author trailer
  (the model name lives only there).
- **Knowledge in `docs/`.** `FRONT.md` holds only open work; resolved arcs move to
  `PROGRESS.md` / findings in the same edit. Archive, don't delete prose (`docs/archive/`).
- **If a tool can't show you something, improve the tool.**
- **Human verification:** one-command setup + exactly what to look for.
- More: `docs/AGENT-WORKFLOW.md`.

## Storage on maximus (2026-11-06)

- **On cold, not local:** `/mnt/ephemeral/openmare/rhost-runs/`. The rest of `/mnt/ephemeral/openmare/` and the
  GOG install `/mnt/ephemeral/gog/` stay local.
- **Park run output aggressively:** once a batch is no longer needed day to day (the work it was evidence for is committed), `offload park --fast <batch dirs>` — the copy in and out of cold is cheap (~100–250 MB/s), local disk is not.
- Before recreating any of it (re-running a batch, re-extracting, re-exporting, re-downloading), check cold: the stub `OFFLOADED.md` at the old path, `offload where <path>`, `offload list`; `offload fetch <path>` brings back the whole thing or any sub-path (the cold copy stays, so re-parking is cheap). `/mnt/ephemeral` is now a symlink to `~/data` on maximus rootfs (the btrfs array is retired); cold mirrors it 1:1 at `cold:/gigavault/staging/maximus-ephemeral/<same path>`. Policy: maximus `/opt/src/maximus/AGENTS.md` "Disk space".
