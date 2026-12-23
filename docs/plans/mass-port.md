# The pipeline: the whole engine as C, then a standalone

How `openmare-standalone.exe` is made from the user's own GOG copy of Patrician 3, how it is checked, how to build it, and
what is left. The product itself: [`../standalone.md`](../standalone.md). The porting loop for one change:
[`../AGENT-WORKFLOW.md`](../AGENT-WORKFLOW.md).

The goal: the game played with no retail code. `Patrician3.exe` and the game DLLs supply data only; every instruction that
runs is built from this repository and the user's files.

## Why it works from syntax trees

Porting function by function behind hand-written seams was too slow for 5,500 functions. Converting the decompiler's *text*
loses types, `this`, stack layout and signedness. So the pipeline takes the Hex-Rays *syntax tree*.

## The pipeline
1. **Export** (`tools/ida/om_ctree.py`, inside IDA): for every function the syntax tree, the locals with their stack offsets,
   types and prototypes, as JSON. It is derived from the user's binary and never committed.
2. **Stack depths** (`tools/port/spsolve.py`): what every call pops, solved from the machine code. `tools/port/retuse.py` adds
   which results and registers the callers really use.
3. **Emit** (`tools/port/emit.py`, seconds): tree + `kb/` → C in `src/p3/` (the exe) and `src/{sgl,archiver,aim,vto,schnell}/`.
   - Every function has retail's calling convention, so it is a drop-in for its address.
   - Engine functions and globals are C symbols. One that is not ported is bound to retail's address at link time
     (`tools/port/link_syms.py`), so a caller never changes when its callee is ported.
   - Signedness, widths and float roundings come from the tree's operators; stack neighbours that an address can reach are
     laid out as retail has them.
   - Retail data is read in place at its address. No retail string or table is in `src/`.
4. **Knowledge base** `kb/` (committed): names, doc lines, structs, enums, module ranges ([`../../kb/README.md`](../../kb/README.md)).
   Names and comments apply at the next `emit.py`; types and prototypes need a new tree export. Documenting the engine means
   editing `kb/` and regenerating, and the checks then run again.
5. **By hand** where the tree cannot express it (inline assembler, register arguments, C++ exceptions, some runtime
   functions): `src/p3/manual/*.c`. An address defined there is skipped by the emitter.

## How it is checked

The host is **rhost** (`tools/rhost/`): retail runs inside our process, hidden and deterministic.

| check | what it proves |
|---|---|
| shadow (`verify --port shadow:all`) | each port function beside retail on identical state (memory and result), sampled: names the function that is wrong |
| replace (`corpus --check --port replace:all`) | the ports run instead of retail; every scenario ends like pure retail (frame, random numbers, pixels, state) |
| standalone (`standalone --all`) | every retail code section is INT3; only the ports can run ([`../findings/standalone-list.md`](../findings/standalone-list.md)) |
| emulator (`tools/port/lockstep.py`) | every function against retail's machine code on made-up states, no game needed ([`../../tools/port/README.md`](../../tools/port/README.md)) |

"Emitted" and "verified" are separate numbers. The current ones are in [`../STATUS.md`](../STATUS.md), counted from
`docs/port-evidence.tsv`; a function whose C changes loses its verdicts.

## Where it stands
- 7,224 of the exe's 7,232 engine functions are emitted; the DLLs and the static runtimes come with them.
- With every function in place of retail's, all 123 recorded games play like retail.
- The standalone plays the game. Under wine it has been run beside retail for half an hour and as a network client of a
  retail host. On Windows 11 only its self-check has passed.
- The hand-written modules in `src/*.c` and the front end `openmare.exe` are superseded. rhost still links some of them for
  its old per-function hooks.

## What is left
1. A sitting with the product at a Windows desktop: picture, sound, the screens not yet visited live.
2. Documentation per subsystem through `kb/`, and file format specs.
3. The last unproven code: a few emulator mismatches and unsupported functions, about 1.3 % of the reachable bytes that
   neither the emulator nor a recorded game has run (`lockstep.py blocks`), and functions the shadow cannot compare.
4. More recorded play, chosen by unreached code (`tools/port/coverage_report.py`, [`campaigns.md`](campaigns.md)).

## Commands

### Build from a fresh clone

You need:
- The GOG release of Patrician III, English. Other builds have other addresses and are refused.
- IDA Pro 9.x with the x86 decompiler. `tools/ida/ida.py` drives it **on a Windows machine over ssh**: an entry `win` in
  `~/.ssh/config`, OpenSSH server with PowerShell as its default shell, IDA under `C:\Program Files\IDA*`, the game in
  `C:\GOG Games\Patrician 3`. It works in `C:\om-ida\`. There is no local-IDA mode.
- A Linux machine with Nix (or your own `python3`, `i686-w64-mingw32-gcc` and, for runs without Windows, `wine`) and a
  systemd user session (the heavy tools cap their memory with it, `tools/memcap.py`).
- The Python packages `capstone` (export and emit) and `unicorn` (emulator only). The flake does not provide them yet.
- A copy of the game files on the Linux machine.

Environment:

| variable | meaning | default |
|---|---|---|
| `OPENMARE_EPHE` | work directory for everything derived (exports, run results); a few GB | `/mnt/ephemeral/openmare` (set it) |
| `OPENMARE_GAME` | the game files, read by the analysis tools and the proof | `/mnt/ephemeral/gog/Patrician 3` (set it) |
| `OPENMARE_GOG` | the same folder, for `rhost.py --target wine` | as above (set it) |
| `OPENMARE_IDA_LOCAL` | the exports | `$OPENMARE_EPHE/decompiled-ida` |

`tools/port/kb_ida.py` and `tools/port/icalls.py` still read the game from the default path and ignore `OPENMARE_GAME`:
link or copy the game there, or edit the two paths.

```sh
T="sgl p3 archiver aim vto schnell"
python3 tools/ida/ida.py export $T                  # analyse: the .i64 files, function list, disassembly
python3 tools/ida/ida.py ctree $T --kb              # first trees, typed from kb/
python3 tools/port/retuse.py --target all           # which results and registers the callers use
python3 tools/ida/ida.py ctree $T --kb --fresh      # trees again, with that
for x in "p3 670000" "sgl 5060000" "archiver 5116000" "aim 5158000" "vto 5192000" "schnell 5340000"; do
  set -- $x; python3 tools/port/emit.py --target $1 --hi $2   # --hi: with the static MFC / CRT, which the product needs
done
python3 tools/rhost/rhost.py build --product        # build/rhost/openmare-standalone.exe
python3 tools/standalone/prove_no_retail_code.py
```
Then copy the exe into the game folder and start it.

This order is read from the scripts; it has not been replayed on an empty work directory. The author's trees also used the
real targets of pointer calls, recorded from play; where `emit.py` reports functions as "kept retail", add them:

```sh
python3 tools/port/icalls.py sites -o calls.txt
python3 tools/rhost/rhost.py coverage --list calls.txt      # needs a host, below
python3 tools/port/icalls.py merge BATCHDIR                 # then export the trees again
```

### Run the checks
`rhost.py` runs on the Windows machine (`setup` once; a user must be logged in), or with `--target wine` on the Linux one.
Scenario saves are not in git: a scenario that starts from a save replays the scenario that produced it first.

```sh
python3 tools/rhost/rhost.py setup
python3 tools/rhost/rhost.py corpus --check --port replace:all
python3 tools/rhost/rhost.py verify --port shadow:all rh-boot rh-newgame --headless -j 5 "--extra=--stall-wall 600000"   # the map load compares for minutes in one frame
python3 tools/port/ports_report.py BATCHDIR          # what ran, what is clean, what diverged
python3 tools/port/coverage_report.py                # engine bytes the corpus reaches, per module
```
