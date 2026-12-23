# tools/rhost — in-process retail host (Patrician 3)

Runs the user's own GOG `Patrician3.exe` (+ its game DLLs and GOG's DirectDraw wrapper) **inside
our process** on the Windows box, **hidden** and **deterministically**, so the retail side of every
comparison is a reproducible function of (save, input trace). Ported from openrecet's `tools/rhost`
(its 2026-10-13 methodology reset) via OpenSummoners and DioramaEngine. Findings + measurements:
`docs/findings/in-process-retail-host.md`; decision record: `docs/audits/2026-10-23-rhost-methodology.md`.

## Quick use (from maximus; runs on the Windows box)

```sh
python3 tools/rhost/rhost.py setup                        # one-time: build, stage, runner task, game copy
python3 tools/rhost/rhost.py boot --frames 600 --shot-at 599     # smoke: boot → main menu (hidden)
python3 tools/rhost/rhost.py run rh-newgame --shot-at 1999       # replay a scenario
python3 tools/rhost/rhost.py det rh-newgame -n 3                 # determinism gate (3 runs, end dumps, diff)
python3 tools/rhost/rhost.py det rh-newgame -n 4 --calibrate     # learn new pointer/handle slots → volatile.txt
python3 tools/rhost/rhost.py corpus --check                      # every scenario vs its expected.json
python3 tools/rhost/rhost.py corpus --check --hybrid             # same, with every VERIFY_HOOKS port fn REPLACING retail
python3 tools/rhost/rhost.py corpus --bless                      # (re)write expected.json from pure retail
python3 tools/rhost/rhost.py verify                              # every scenario × every shadow hook → evidence lines
python3 tools/rhost/rhost.py oracle all [-n N]                   # retail functions called DIRECTLY on N crafted inputs vs the port
python3 tools/rhost/rhost.py coverage rh-newgame                 # first-hit coverage of every IDA function (p3 + sgl)
python3 tools/rhost/rhost.py record my-play                      # HUMAN PLAY: visible window (click it once) → tests/scenarios/my-play/
python3 tools/rhost/rhost.py record my-next --from my-play       # ... starting from the saves (+ P2.CFG) my-play ENDS with
python3 tools/rhost/rhost.py record my-x --save SAVEDIR|BLOB|SHA # ... from a save dir (the game's save\), a blob, or a sha prefix
python3 tools/rhost/rhost.py endsave my-play [--refresh]         # the disk state my-play ends with → tests/scenarios/_saves/<sha>.disk.tgz
python3 tools/rhost/rhost.py diff A.rhs B.rhs                    # classify the differences between two dumps
python3 tools/rhost/rhost.py prune --hours 12                    # drop Windows run dirs older than 12 h (batches do it too)
python3 tools/rhost/rhost.py run X --extra="--watch-write 2033779c@0"   # every write to a dword (+ writer chain)
python3 tools/rhost/rhost.py run X --extra="--trap 4c0d30 --trap-max 5"  # registers at an instruction
python3 tools/rhost/rhost.py run X --extra="--trap 41da05 --trap-mem 58fff800"  # + 16 dwords there, the scrub frames (depth/rdepth)
python3 tools/rhost/rhost.py run X --extra="--watch-write 58fff82c@5400 --watch-ext"  # only non-retail writers (NB: a hot stack slot can stall the run)
python3 tools/rhost/rhost.py run X --extra="--log-files --log-win --log-input --log-miles"
```
Results land in `/mnt/ephemeral/openmare/rhost-runs/<batch>/<run>/` (`rhost.log`, last line
`RESULT key=value…`; `shot_fNNNNNN.png`; `state_*.rhs`; `disk/` = the game's files at exit). The driver rebuilds + restages
automatically when `tools/rhost/*` or `src/` change. Common options: `--frames N --seed S
--hook SPEC --dump-at F,..|end --shot-at F,..|end --shot-every N --hash-every N --fb-hash --show
-j J --extra "raw rhost args"`. Raw rhost options: `rhost.c` header comment.

## Scenarios — `tests/scenarios/<name>/trace.jsonl`

```
# comments
{"meta": {...}}                                  optional
{"savefile": "../_saves/<sha>.disk.tgz", "from": "rh-x"}   optional: the disk state the run starts with (below)
{"frame": 100, "move": [501, 483]}              WM_MOUSEMOVE to the game window at frame 100
{"frame": 104, "ldown": [501, 483]}             move + WM_LBUTTONDOWN   ("lup", "rdown", "rup" alike)
{"frame": 110, "lup": [501, 483]}
{"frame": 120, "keydown": 13}  {"frame": 121, "keyup": 13}  {"frame": 122, "key": 27}  {"frame": 123, "char": 65}
{"frame": 130, "m": [[512, 0, 31719925], [513, 1, 31719925]]}   raw [msg, wParam, lParam] (what `record` writes)
{"frame": 1850, "end": 1}                       the last frame of interest (+150 tail frames run after it)
```
Frame N = after N presents. Coordinates are **window-client pixels of the 1280x1024 desktop**; the
GOG wrapper maps them into the game through a 4:3 fit: in the 800x600 menus game = (x/1.6,
(y-32)/1.6), in game (1280x1024) 1:1. The main menu hit-tests a slanted per-pixel mask
(`images/Options/hmenu_colormap.bmp`, findings/main-menu.md). `expected.json` (corpus gate) holds
frame / rng / state_sem / fb (the chained hash of every presented back buffer).

### Saves: a run's disk state, and chaining scenarios

The game's file overlay lives in `<rundir>\disk\` (`rh_files.c`): everything retail writes (its saves
`save\<profile>\NAME.pat/.pst`, `P2.CFG`'s options) lands there and nothing else does, so that folder IS
the run's disk state. A **blob** is that folder as a canonical `.tgz` (game-relative members, sorted, no
times / owners), named by the sha256 of its tar: `tests/scenarios/_saves/<sha>.disk.tgz` — user data,
**gitignored, never pushed**. A scenario's `{"savefile": …}` blob is unpacked into `disk\` before boot
(a bare save dir there is copied to `disk\save\`; `"@fresh"` = none).

- Every pure, complete replay (`run`, `det`, `corpus` without `--hybrid` / `--frames`) fetches `disk/`
  and records the blob it ends with in `_saves/endsaves.json` (key: the trace file's sha256, which covers
  its own savefile line). `det` fails when its runs end with different disk states.
- `record NEXT --from PREV` starts NEXT from the disk PREV ends with (cached, else one hidden replay) and
  writes `{"savefile": "../_saves/<sha>.disk.tgz", "from": "PREV"}`. On a machine without the blob,
  resolving NEXT replays PREV and checks it still ends with that sha (chains resolve recursively).
- `tests/scenarios/saves-index.json` (**tracked**): blob → the scenario whose replay ends with it, updated by every
  replay that records an end save. A missing blob whose savefile line names no `"from"` (rd-filed traces) is rebuilt
  from it, recursively. Back the blobs up with `tools/backup-saves.sh`; in a git worktree rhost.py uses the main
  checkout's `_saves` (`$RHOST_SAVES` overrides) — never link or commit anything under `_saves` (a committed link once replaced
  master's blobs on merge: git deletes ignored files that collide with tracked paths).
- `record` also stores what the live recording itself left on disk and puts its sha in the trace's meta
  (`"disk"`); `endsave` reports whether the replay matches it (rh-trade-1: byte-identical, 4 files).
- Not carried over: file times (a staged file reports the fixed 2003 epoch, so the load menu dates every
  staged save the same) and a deleted *game* file (a whiteout lives only in memory).

## What makes a run deterministic

| source of run-to-run difference | rhost layer |
|---|---|
| wall clock (timeGetTime; QPC, GetTickCount, local time) | virtual: base 1,000,000 ms; advances only in Sleep(ms) — the limiter 0x4bd180 sleeps to a 20 ms slice ⇒ 50 frames / virtual s; creeps 1 ms/read after 5000 reads without a Sleep |
| worker threads (the music fade-out 0x442090) | fibers stepped at main's Sleeps; per-fiber TLS swap; fixed thread ids 0x1000.. (`rh_thread.c`) |
| heap placement (every module's static CRT heap, Global/LocalAlloc) | fixed-address arena 0x20000000.. (`rh_heap.c`) |
| module placement (five game DLLs prefer 0x10000000) | fixed slots inside rhost's image hole; DLL unload/reload like Windows (`rh_load.c`) |
| kernel handles; file-view addresses (the 248 MB CPR) | sequence-numbered fakes; a fixed view window 0x80000000.. (`rh_handles.c`) |
| system-DLL garbage on retail's stack (MSVC6 std::string's uninitialized allocator byte, quirk #98) | every external call on a system stack, callbacks back on the retail stack (`rh_scrub.c`) |
| uninitialized heap reads (quirk #105: a recycled block's stale pointer crashed a building click) | `uninit-fix`: arena + every module's MSVC6 small-block allocations zeroed (`--no-uninit-fix`) |
| MFC handle-map buckets keyed by handle values (quirk #99) | `mfc-hash-fix`: 3 hash sites hash a first-seen sequence number (`--no-mfc-hash-fix`) |
| stored HWND/HMENU/HDC/HHOOK values, wrapper COM pointers | masked by address: `volatile.txt` (calibrated by `det --calibrate`), handle values recorded into dumps |
| Miles audio thread | Miles replaced: silent virtual-time playback (`rh_miles.c`) |
| intro videos (binkplay.exe), ShellExecute, FindWindowA, WinHelp | a finished process / no-ops / "not found" |
| config, saves, registry, OS version, drives, file times, cmdline, environment | canonical `cfg/`, overlay (game dir read-only, `save\` whited out), in-memory registry, fixed values (`rh_files.c`, `rhost.c`) |
| OS input, activation, paint, timers, broadcasts | scripted queue + window-procedure filter + synthetic activation (`rh_input.c`, `rh_display.c`) |

Residual run-to-run differences: only the address-masked slots (23 today). `det` fails on any other
class of difference.

## The hidden display

Retail stays in FULLSCREEN mode (its surfaces / pixel formats are the fullscreen ones) while
nothing reaches the desktop: a fixed 1280x1024 "desktop", ChangeDisplaySettings / SPI SETs never
applied, windows off-screen + never activated + no taskbar button, ClipCursor / SetCursorPos never
touch the real cursor, the GOG wrapper's D3D9 device forced windowed, its window takeover ignored.
`--show` (and `record`) put a visible window at the top centre of the real screen instead
(`--show-at X,Y` to choose); retail sees exactly what a hidden run sees. See findings §3 and §6.

## Hooks — port functions vs retail on identical state (`--hook shadow:NAME,replace:NAME`)

`rh_hooks.c` registry; port code is linked in (`build.sh` `PORT_MODS`, compiled with the port's own
`-std`). Shadow keeps retail's result and records divergences (`hook-result … first: …`); replace
runs the port instead of retail (the hybrid). A port function never calls its own retail VA. Add
one = a wrapper + a table row + the name in `VERIFY_HOOKS` (rhost.py; `CHECK_HOOKS` for a row with no replace wrapper). `rh_shadow_ex` (full-state
shadow for functions that write state: snapshot retail modules' .data + arena + allocator + clock,
run retail, restore, run the port, compare every dword) is available for non-pure functions.

Evidence line for a commit: `rhost shadow: NAME N calls / K scenarios, 0 divergences; replace:
corpus --check --hybrid PASS`.

**Glue every seam, never skip one** (convoy_move_step, 2026-11-14): a seam left NULL or wired to
`rh_shadow_abort` shows up in shadow only as a `skipped` count, but in replace mode the abort is a no-op
and the port silently runs the path without the effect (an AI expedition departure's task + travel gold: 12 hybrid
scenarios ended with another state hash while shadow said 0 divergences). **Sampling** (a hook shadowing
1 call in N because a full-state shadow per call is too slow, e.g. every convoy every tick) leaves rare
paths to the hybrid: run `corpus --check --hybrid` before trusting a sampled shadow.

**Compare-after checks** (shadow only; `CHECK_HOOKS` in rhost.py, run by `verify`, never by `--hybrid`): for
functions the port cannot stand in for yet. Retail runs as always; on its return the port runs on the same
input and its output is compared with what retail left in memory. `rh_wscheck.c` does this for the save
loader (`ws_pat`, `ws_gw`, `ws_ships`, `ws_pendops`, `ws_blk4`, `ws_timerops`, `ws_aiplayers`, `ws_names`,
`ws_pst`): cursor landing + every record image byte for byte, pointer slots by their pointees. Each
difference is a `ws-diff HOOK fF what[i]+0xOFF retail .. port ..` line in rhost.log (capped at 300), and
each call logs `ws-check HOOK fF: walked … compared … differences` (the coverage of the comparison).

**Oracles** (`ORACLES` in `rh_hooks.c`, `rhost.py oracle NAME|all`, openrecet's P1): for functions that
touch only the record they are handed (monthly ticks and cargo folds the corpus rarely reaches),
retail's function is called directly on host buffers, on N inputs from a fixed stream, at frame 2
under retail's CW. Results are compared bit-exactly with the port's, and the run logs
`oracle-result NAME n= mismatches=`. Port modules linked in: `build.sh` `PORT_MODS` (economy econ_tick
worldtick ships warehouse trade_op trade_book worldsave), compiled with the port's own `-std` (gnu11).

## Port functions by the thousand (`--port SPEC`, 2026-12-22)

`src/p3/**/*.c` is compiled in retail's own calling convention, so a function needs a row and no wrapper:
`PORT_ROW(va, symbol, argbytes, PR_x)` (callee pops), `PORT_ROW_C` (cdecl), `PORT_ROW_TEST` (self-test: only by name), in
`src/p3/port_rows.inc` or `src/p3/manual/*rows.inc`. PR_VOID / I8 (al) / I16 / I32 / I64 / F (st0).

```sh
python3 tools/rhost/rhost.py corpus --check --port replace:all [--hybrid]   # the ports INSTEAD of retail; must end like pure retail
python3 tools/rhost/rhost.py verify --port shadow:all [SCEN ..]             # each port compared with retail → ports.tsv, diverged first
python3 tools/rhost/rhost.py verify --port shadow:self@4/12 rh-newgame      # retail against itself: tests the shadow, not a port
python3 tools/rhost/rhost.py hookbisect SCEN [--port SPEC]                  # the minimal set of replaced rows that breaks SCEN
python3 tools/rhost/rhost.py rngdiff SCEN.. [--port SPEC]                   # the first random number drawn differently, and by whom: before any hookbisect
python3 tools/rhost/rhost.py standalone-survey [SCEN ..]                    # unported functions reached, with callers → worklist.tsv
python3 tools/rhost/rhost.py standalone [SCEN ..]                           # the exe's code is INT3 but for the ports: the first hit
```
SPEC: `replace:` / `shadow:` / `shadow@FIRST/CAP:` + `all`, names, VAs, ranges `A-B`, `@FILE`, `!exclusions`. `all` and ranges
leave out `tools/port/exclude.tsv` (va, mode, reason). With `--hybrid` a row wins over a default hand hook at its VA; an
explicit `--hook` wins over the row (the log says which). Grammar and mechanics: the head of `rh_port.c`.

- **Binding** (`tools/port/link_syms.py`, by `build.py`): every reference from port code to an engine symbol (`src/p3/syms.tsv`,
  `manual/*syms.tsv`) becomes retail's VA, ported callees included; the definition is renamed `rhp_SYM`. So an excluded row
  is retail for every caller, a shadow names the wrong function and not its callers, and a stored `&fn` is retail's value.
- **Replace** = a jmp at retail's entry. **Shadow** = the references move to a thunk: calls, jumps, push / mov / cmp immediates at
  instruction starts (`insn.bin`, from the IDA listing), pointers in .rdata / .data. Code the listing does not define keeps
  calling retail.
- **ecx / edx.** Some retail callers count on them surviving a call (`keeps.tsv`, tools/port/retuse.py → `<batch>/keeps.txt`): the ports
  of those callees run inside a stub that restores them, in both modes, and the shadow compares them. `RH_NO_KEEP=1` = without the stubs.
- **What a shadow compares, rolls back, gives up on:** the head of `rh_shx.c`. A crash, hang (5 s) or throw in the port is a
  divergence and the run goes on with retail's result. "Not compared: WHAT" = retail reached an effect that must not happen
  twice (present, message pump, thread, file write, window call).
- **Limits.** A shadow samples (8 calls, then doubling gaps, 40 in all): rare paths are left to `replace`. VAs rhost took over
  (OWNED in `rh_port.c`) take no row. `--standalone` alone seals the exe only.
- **A run that splits at frame F** (`rngdiff` says where): state dumps of both sides just before (`--dump-at`, `rhs.py`) give the first wrong dword;
  `verify --port 'shadow@100000/100000:A-B' --passes 6 SCEN --frames F+3 --extra "--shadow-from F-1"` compares every call of a range there. A function that
  reads like retail and still differs reads something nobody set: `--trap VA --trap-mem ADDR` shows a stack slot above
  esp in retail (the exception frame overwrites what lies below: `--probe VA/LEN:OFF,..` reads that), and takes a port function's address in rhost.exe too.
- **Reading `ports.tsv`:** `class` = crash, hang, effect, state, stack, regs, x87, or ret (ONLY the return register differs). A result
  that differs in nothing but bytes of eax which retail's code leaves unset is no divergence: `UNSET RESULT` in the output, proven by `tools/port/retbytes.py`. Functions called only inside other compares get a pass of their own (`--passes`, 2).
  Bytes that retail stores without having set them are left out, field by field (`unset_bytes` in `rh_shx.c`, the same list as in `rhs.py`: add to both).
  Compared are calls on the main stack, on a worker fiber's (the call must not yield) and in a DLL's DllMain. A function called once that draws: `--shadow-dev`
  (the later passes set it).
- **Never compared, and why** (2026-12-23, 57 of the exe, 28 of the DLLs): the call itself makes an effect that must not happen twice: presents and message pumps
  (`ui_screen_run_modal`, `end_of_frame`), window and display set-up, mapped files (`town_view_load`, `archive_open`), files written (`save_game_write`), directory scans,
  thread and Tls set-up, video files. What they call is compared by itself; they are left to `replace`.
- **Every open function in few runs:** `shadow:@FILE` with the functions that have no clean row yet, over the scenarios that reach them: what is clean already
  is not shadowed again and hides nothing.
- **Two verdicts** (`corpus --check --port ..`): *plays like retail* (status, frame, rng, fb) and *state equal*, both against pure retail of the
  same lane. `state_cmp` = `state_sem` without main-stack addresses in the heap. Where it differs, the two end dumps are compared (pure retail's is kept
  in `lane-dumps/`): every differing dword is shown to be residue (`rhs.py` RESIDUE), or the first few are printed. Only games whose blocks of memory
  differ are replayed with `--alloc-log` (`allocs.txt`: every allocation, small CRT blocks included, and who asked): the first other allocation is named.
  Small frees are not logged ("other addresses" = one of them differs). Who wrote a dword: `run SCEN --extra="--watch-write VA@0"`, `hookbisect SCEN --on state_cmp`.
- **Unset locals.** Retail copies fields it never set (a view's z, padding of a record) from its stack into the game's objects. That gate therefore runs a second
  build, `build/rhost-unset` (`-ftrivial-auto-var-init=pattern`: every local the C never sets holds fe fe fe fe; `--as-built` = the usual build). A
  difference is class `unset` only if the port's bytes are fe AND `rhs.py` `unset_bytes` names the field with the retail instruction that copies the unset
  bytes; fe anywhere else is `unset-by-port`, an error of the port until retail's code shows the same; a value the code computed is never fe and stays a difference.
- **Game DLLs:** `src/sgl/`, `src/archiver/`, `src/aim/`, `src/vto/` (`emit.py --target T`), rows named `T__SYM`, selectors `p3` and the four; `all` =
  every module. Addresses are rhost's places (`REBASE` in `emit.py`, `MT` in `rh_port.c`, `MODULES` in `rhost.py`; `TARGETS` in `link_syms.py`); kb/ and
  the IDA export keep the DLL's own. Patched at every map. `standalone --all` seals the DLLs too, but for `tools/port/sa_keep.tsv`
  (`docs/findings/standalone-list.md`); the survey covers them as well. The static MFC / CRT: `emit.py --hi`; hand-written functions of every module: `src/p3/manual/`.
- **Test of the machinery:** `shadow:self`, and `OPENMARE_P3=$PWD/tests/rhost-samples` (hand-written rows, some wrong on purpose).
- **Lanes.** `state_sem` is blessed in the Windows box's interactive session; session 0 (`--headless` on Windows: starts at once,
  beside the FIFO queue; `RHOST_QUEUE=1` = the queue), wine and bunker differ in a dozen handle words. `corpus --check` there
  compares with pure retail of the same lane, run once per trace (`lane-refs.json`), which itself must give the blessed frame / rng (and fb in session 0; wine draws text its own way).

## Windows plumbing (separate from the siblings — all can run at once)

- `ssh win` = Windows OpenSSH (PowerShell). sshd runs in session 0 (no desktop ⇒ no D3D9 device),
  so batches go through **`win/runner.ps1`**, a FIFO queue runner in the interactive logon session:
  scheduled task **`om-rhost-runner`** (`conhost.exe --headless`: no console window), queue
  `C:\om-rhost\queue`. Siblings: `orc-` (openrecet), `oss-` (OpenSummoners), `ol2-` (OpenLords2),
  `de-` (DioramaEngine) — never touch their dirs/tasks/processes. Ctrl-C on a batch stops only that
  batch's processes (exe path `C:\om-rhost\bin\om-rhost.exe` + the batch id in the command line).
- **Disk space gates every run** (2026-11-17: a full C: wedged the box, every sshd session born then spun a core): runs refuse to start when
  the Windows C: < 4 GB, maximus < 5 GB or bunker < 3 GB free, exit 75 `DISK LOW`. For the same reason no ssh / scp client to the box may end a
  session on its own (`SSH_OPTS` in `rhost.py`: no ServerAlive give-up, no kill, no retry after a mid-transfer failure).
- `C:\om-rhost\{bin,game,runs,queue}`; the binary is `om-rhost.exe` (never kill processes by name).
  `game\` = a pristine copy of `C:\GOG Games\Patrician 3` (`win/stage-game.ps1`; Frida-era leftovers
  and the owner's config excluded; `cfg/` copied in).

## Stopping and leaks (hardened 2026-11-16)

A batch ends with its client on every host, however the client dies:
- **Windows:** Ctrl-C / SIGTERM / SIGHUP (also SIGINT inherited ignored by a `&` job) → `stop_batch` (job script by PID ≠
  its own — it used to match its own command line and kill itself before the exes: the 2026-11-14 "kept running" bug),
  then the exes. A client killed outright (SIGKILL, a dropped link): **the lease** — rhost.py renews
  `queue\<batch>.alive` every 20 s over its own short ssh (`lease_beat`); `go.ps1` stops its runs and exits once it is
  older than `RHOST_LEASE_S` (180 s). The renewal can't live on the box: Windows' sshd leaves a remote command running
  after its client is gone. win_job's waiting loop on the box also ends when its job files vanish. Every `ssh_win`
  child gets `PR_SET_PDEATHSIG`.
- **wine (maximus):** runs are `setpriv --pdeathsig TERM`; an interrupt kills the started groups, starts nothing new.
  `reap_wine_orphans` (at every `admit_local`, after every wine kill, `rhost.py reap` by hand): processes carrying our
  `WINEPREFIX` (raw or resolved — `/mnt/ephemeral` is a symlink) while no wineserver of that prefix lives = wineboot's
  system processes a group kill left behind (the sibling OpenSummoners found 5-day-old ones).
- **bunker:** the local ssh is `setpriv --pdeathsig`; `pool.py run` stops the container when its client goes (ppid →
  1 on a plain connection; POLLERR on its stdout under the ControlMaster, where sshd-session stays).
Tested 2026-11-16: SIGTERM / SIGINT / SIGKILL on each host → nothing of ours left on any of them.

## Headless, wine, bunker, savestates, live (2026-11-13)

`--headless`: retail on a fake D3D9 under GOG's wrapper (`rh_dev9.c`; the wrapper's memory in the DEV region
0x60000000..). `rhost.py --target wine` (maximus, no X server) / `--target bunker` (`tools/bunker`) are always
headless; `--headless` on the Windows box too. `--snap-test A:B:K` exercises the savestates (`rh_snap.c`),
`--live PORT` serves `rd` (`rh_live.c`, `tools/drive/`). The main-loop coroutine (`rhost.c`, every run) gives the
host the boundaries between main_loop_body calls, nested modal loops included. PROGRESS 2026-11-13.

`--own-ddraw` (implies `--headless`): rhost's own DirectDraw + an emulation of the wrapper's window layer instead of
GOG's wrapper (`rh_ddraw.c`; same rng / frames / fb on the whole corpus, state_sem differs by host artifacts —
findings/in-process-retail-host.md §4 "Own DirectDraw"). `--ddraw-census` (wrapper runs): the wrapper's COM calls,
answers and patched imports → `rhost.log` + `ddraw_census.txt` (input of `gen_ddraw_ref.py`).

## Not yet

Port-side determinism + `portshots`; SGL/D3D stream capture for the trace viewer; audible record mode; more hooks;
wine ≡ Windows state hashes (FRONT).
