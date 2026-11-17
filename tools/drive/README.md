# tools/drive — agents drive retail Patrician 3 (`rd`)

An agent authors verified retail traces on its own: it steps the game live, reads state by name, looks at real
frames, searches for inputs on in-process savestates, and files the result as a scenario the port is then compared
against. Human free-play recordings (`rhost.py record`) cover what a player does; this covers what nobody played —
every screen, every building, failure arms, months of simulated trade.

Method = the Kirby playbook (`/opt/src/kirbys-adventure/tas/PLAYBOOK.md`) as openrecet applied it
(`/opt/src/openrecet/tools/drive/README.md`): a trace is a program; a goal is ordered state predicates; the model
names state and designs the search, a local search finds the inputs; done = checked on a fresh replay + looked at.
The agent-facing page is **`DRIVER.md`**; this file is the reference and the campaign recipe.

## What the target provides (measured 2026-11-13)

| level | rhost | figure |
|---|---|---|
| L0 replay | any trace, real device or `--headless` | Windows real 157–502 fps; Windows headless 590–2,459 fps; wine headless 200–1,100 fps |
| L1 step | `rhost --live PORT`: step main-loop iterations, read memory, predicates per tick, screen text, frames | main menu 1,350 ticks/s, in game ~300 ticks/s (wine) |
| L2 snapshot | in-process savestates (`rh_snap.c`) | `--snap-test` PASS (rh-newgame, rh-campaign-church); restore = dirty pages only |
| pictures | `shot`: the SGL back buffer of the live process | free (no replay, no device): the headless frame is the real one |

Why it is fast: retail runs on a fake Direct3D 9 under GOG's DirectDraw wrapper (`tools/rhost/rh_dev9.c`) — no
GPU, no window (message-only windows), no audio device — so a session is one process and all its state is plain
memory in rhost's fixed regions. Why it is right:

- **headless ≡ real device** (Windows): rh-boot, rh-newgame, rh-campaign-church, rh-voyage-1, rh-trade-1 end in the
  identical frame, RNG, semantic state hash and save bytes (2026-11-13).
- **wine / bunker ≡ Windows in game semantics**: frame, RNG and the `.pat/.pst` saves equal on all five; the state
  hash differs by OS-environment slots (TLS indices, CPUID-dependent JPEG decode paths, system colours) and P2.CFG
  by one INI blank line (Windows' WritePrivateProfileString). Hence `rd verify` replays on the session's own host.
- the main-loop coroutine (`rhost.c`, re-entrant for the modal screens' nested loops) is transparent: the corpus
  hashes did not move when it went in.

## Pieces

| file | what |
|---|---|
| `drive.py` (`./rd`) | the stateless CLI: runs, movies, sessions on win / bunker / wine, expressions, search, pictures, check / verify, filing |
| `DRIVER.md` | the one-page card a driving agent reads |
| `vars.json` | named retail state shared by all runs (validated entries only) |
| `tasks/*.md` | task files: start, ordered predicates, forbids, prose |
| `agent.py` / `agent.sh` | the API-billed driver (Messages API tool loop, dollar budget, log); opt-in: `RD_API_OK=1` |
| `../rhost/rh_dev9.c` | `--headless`: the fake D3D9 + the wrapper's memory in the DEV region |
| `../rhost/rh_snap.c` | savestates: anchor (base copy + write tracking), take / restore, diff; overlay disk, handles, threads, input |
| `../rhost/rh_live.c` | `--live`: the command server, programs (postfix), movie, screen text, shot, `explore` |
| `../bunker/` | the third host (temporary NixOS box): `om-bunker-pool.service`, 4 G / 6 CPUs |

State on disk: `/mnt/ephemeral/openmare/drive/runs/<run>/` — `movie.jsonl` (a flat rhost trace: the run),
`meta.json` (start, checkpoints, undo), `vars.json` (the run's own names), `session.json` (the live process: a cache —
host, pid, port), `view/*.png`. A session exits after 30 min without a command; the next command replays the movie.

## Where sessions run (`RD_HOST`)

`auto` (default): the Windows box (`ssh $RHOST_WIN`; `export RHOST_WIN=win-wifi` when it is on wifi) when it answers
and admits (≤ `RD_WIN_MAX_SESSIONS` 8, ≥ 1.5 GB free), else **bunker** (`tools/bunker`, ≤ `RD_BUNKER_MAX_SESSIONS` 4
in a 4 G pool), else **wine** here (`admit_local`: ≤ `RHOST_MAX_PROCS` 10 rhost processes machine-wide, siblings'
included, ≥ 8 GB available). `RD_HOST=win|bunker|wine` forces one. Windows sessions start through WMI in session 0
(fine headless) from a content-addressed `C:\om-rhost\bin\<sha12>\om-rhost.exe` and are reached through an ssh
forward that lives exactly as long as the process; bunker sessions through forwards on one multiplexed ssh master.

## A run, end to end

```sh
./rd new t --from fresh                       # boot (a session on the first host that admits)
./rd play t ".500"                             # the main menu
./rd look t                                    # → view/f000500.png: Read it
./rd play t "cg:330,288 .80"                   # Single Game → Game settings
./rd text t                                    # labels and values with their positions
./rd play t "cg:687,561 .400"                  # Start → in game, Lübeck
./rd status t                                  # frame, date, money, …
./rd ck t save ingame
./rd ram t mark; ./rd play t "c:640,400 .30"; ./rd ram t diff     # what a click changed
./rd sched t --type 50                       # the scheduler pool in due order (loans, contracts, missions, the Diet)
./rd verify t                                  # a fresh replay reaches the same state hash
./rd file t new-game-luebeck                   # → tests/scenarios/new-game-luebeck/trace.jsonl
```

## Campaign recipe (an orchestrating session)

1. **Pick targets from the gaps:** `rhost.py coverage` (retail functions the corpus never reaches), FRONT's corpus
   gaps, the game guide's "every feature" checklist (`docs/reference/game-guide.md` §6). One behaviour per task.
2. **Write the task** (`tasks/NAME.md`): `start:` the latest save that makes the behaviour reachable (`end:SCEN`,
   `save:SHA`, `RUN:CK`), ordered `steps:` as predicates over named state, `forbid:` lines, prose with the guide
   sections / findings / IDA functions that describe the mechanic. If the state is not named yet, say which function
   writes it — finding and naming it is part of the task. Check the precondition first.
3. **Hand each task to a driver** with `DRIVER.md` + the task file:
   - **a subagent of the Claude Code session** (the default; it runs on the session's model): brief = "read
     `tools/drive/DRIVER.md` and `tools/drive/tasks/NAME.md`; your run is NAME; report per the card";
   - **`RD_API_OK=1 tools/drive/agent.sh tasks/NAME.md --run NAME --budget N`** ONLY after the owner said in the current
     session that API credits are available: the credit is shared by several projects and has no balance query, so
     nothing can check it automatically (a run on a near-empty account just drains it). Without RD_API_OK=1 it refuses.
   Drivers are independent: one run each, any number side by side within the hosts' admission.
   **A driver that reports `DISK LOW on HOST` (rd / rhost exit 75) has stopped on purpose:** runs refuse to start on a
   host short of disk (Windows C: < 4 GB — a full C: wedged the box on 2026-11-17 —, maximus < 5 GB, bunker < 3 GB).
   Fix it before resuming any driver: our own space first (`rhost.py prune --hours 0` for `C:\om-rhost\runs`, `offload
   park` for local batches, bunker's pool dir), the owner for anything that is not ours; then SendMessage the driver to
   continue. `agent.sh` drivers exit 75 by themselves.
4. **Accept:** `rd check` PASS, `rd verify` MATCH, a picture of the key moment looked at. Then `rd file R NAME`,
   `rhost.py det NAME -n 3`, `rhost.py corpus --check --bless-missing` (the Windows real-device golden), then
   `tools/backup-saves.sh` (the new end-save blobs to cold).
5. **Keep what was learned:** names → `vars.json` (after you validated them), game facts → `DRIVER.md`'s facts and
   `docs/findings/`, screen layouts (what is where) → `docs/findings/ui-map.md`, tool gaps → fix the tool.
6. **Chain by saves:** every replay starts at boot, so keep movies short: save in game, `rd endsave R` as the run's
   LAST command, start the next run `--from save:SHA`. `rd file` names the producer of each endsave blob in the tracked
   `tests/scenarios/saves-index.json` (rebuild-by-replay if the blob is lost), and `rhost.py det NAME` FAILS when the
   replay's end disk is not that blob (a live session's disk once differed: start dependents from the replay's).

## Limits and known gaps

- Screen text is what the SGL draws through `sub_500EEE0` (labels, values, tooltips, the top bar); sprite UIs (the
  main menu entries, icon buttons) show nothing there — look at the picture. Text drawn once into a cached panel stays
  listed with its age (`rd text --all`).
- Savestates are refused while a retail worker fiber lives (~250 ticks after a load: the music fade-out).
- A savestate is tied to a main-loop nesting level: one taken inside a modal screen cannot be restored after it
  closed (and vice versa) — rd falls back to a replay.
- Search is wall-time bounded (not reproducible): apply or save what you got.
- The default game speed is slow (a day ≈ 6,000 ticks): long-horizon tasks should raise the speed in game.
