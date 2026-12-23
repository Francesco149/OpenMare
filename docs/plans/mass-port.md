# Plan: the whole engine as C, then a standalone (2026-12-22)

**Goal.** `openmare-standalone.exe`: Patrician 3 played with no retail code. The user's own `Patrician3.exe` and game DLLs
supply data only; every executed instruction is ours; documented. Models: `../OpenSummoners/docs/standalone.md`,
`../DioramaEngine/docs/plans/standalone.md`.

**Why a new pipeline.** Function by function with hand-written seams gave 11 % of the engine's bytes in two months
(5,527 functions, 2.17 MB). The siblings converted the decompiler's *text* with regexes (OpenSummoners' `decomp2c`) and
spent most of their fixes on what text loses: types, `this`, stack layout, signedness. We take the *syntax tree*.

## The pipeline (`tools/port/`)
1. **`tools/ida/om_ctree.py`** (in IDA, `ida.py ctree`): per function the Hex-Rays syntax tree, the locals with their stack offsets, every
   type, prototypes, as JSON → `$OPENMARE_EPHE/decompiled-ida/<t>/ctree.jsonl` (derived from the user's binary: never committed).
2. **`tools/port/emit.py`** (here, seconds): tree → C in `src/p3/<module>.c`, with
   - retail's calling convention on every function (`thiscall` / `stdcall` / …): a port function IS a drop-in for its VA, no wrapper;
   - every engine function and global a C symbol. The ones not ported are linked as absolute symbols at retail's address
     (`retail_syms.s`, generated at link time): a caller never changes when its callee gets ported. No seams, no gates;
   - signedness, widths and float roundings from the tree's operators, never guessed; stack neighbours an address can reach
     laid out as retail has them;
   - retail data read in place at its VA (rhost and the standalone map the data sections there); no retail string or table in `src/`.
3. **The knowledge base `kb/`** (committed, ours): `names.tsv` (functions, globals: name, one-line doc), `types.h` (structs, enums), `modules.tsv` (VA range → module), `layout.tsv`, `this.tsv`, `notcode.tsv`: see `kb/README.md`. Names and comments apply without IDA; new struct types need one `ida.py ctree` run.
   **Documenting = editing `kb/` and regenerating**: it cannot change behaviour unnoticed (the gate runs again).
4. **By hand** where the tree is not enough (inline asm, register calling conventions, exceptions): `src/p3/manual/*.c`; a VA defined there is skipped by the emitter.

## Verification (rhost)
- **shadow:all** — each ported function the corpus runs is compared with retail on identical state (memory + return value), sampled: the first calls,
  then ever more rarely. Names the function that is wrong.
- **replace:all (hybrid)** — all of them instead of retail; every scenario's end state, RNG and frames must equal pure retail. `hookbisect` names the breaker.
- **standalone** — the exe's code range is INT3; the same gate; `standalone-survey` lists what is still reached.
- **Unreached functions** — more play (`rd` campaigns), then crafted calls of retail and port on the same snapshot (the oracle idea, generalised).
An evidence line per batch, as before. "Ported" and "verified" stay two different numbers in `STATUS.md`.

## The older modules in `src/`
career, econ_tick, trade_op … are hand-written with seams and verified. They stay as they are, as documentation and as a source of names for `kb/`,
until the generated function at the same VA passes the same scenarios; then they retire to `docs/archive/`-style history. The from-scratch front end
(`openmare.exe`: sgl.c, menu.c, view.c …) is legacy: the product is the standalone.

## Order (2026-12-22)
1. ☑ Export + emitter: 7,101 engine functions compile and link, typed from `kb/` (26 stay retail: a misjudged stack; `emit.py` lists them; 4 more have no tree at all).
   With `--hi 670000` the static MFC / CRT tail comes along: 8,648 functions, 0 compile errors, 75 held back (assembly helpers and misjudged stacks).
   The held-back ones: branch `ctree` (pops of pointer calls inferred, `asm_list.tsv` = what needs a hand).
2. ☑ rhost: port table, replace by entry patch, `verify --port shadow:all` → ports.tsv, `corpus --port`, `hookbisect`, standalone skeleton (`tools/rhost/README.md`).
   Next: port rows for the DLLs, rebased to rhost's places.
3. ☑ `replace:all`: 112 of 112 scenarios like retail (2026-12-23). ◐ shadow:all → causes fixed in the emitter / `kb/`; then hybrid = pure in frames, rng, pixels and saves, scenario by scenario
   (`state_sem` cannot be equal: uninitialized stack bytes copied to the heap; `hookbisect --on status|frame|rng|fb` names the breaker). 2026-12-22, 12 scenarios, 137,306 compares: 3,061 functions
   reached, 2,595 compared, **2,453 clean, 142 diverged** (branch `triage`: constructors decompiled as void, variadic calls short of arguments), 466 reached but not compared.
   First hybrid, 2026-12-22 (wine): rh-boot with 742 of the clean functions instead of retail's ends with the same frame, rng and pixels; rh-newgame plays its
   2,000 frames with 1,846, rng and pixels differ (`hookbisect` running: 0x55e8c0 is the first cause).
4. ◐ `tools/port/lockstep.py` (branch `lockstep`): every function against retail's code in an emulator, no game state needed.
5. ◐ The same pipeline for `ddraw_Dll.dll` (SGL: 2,650 functions emitted, 90 held back), Archiver (878 / 24), AIM (438 / 17), Vto (703 / 26): exported, emitted, compile.
   All four in rhost, alone and with the exe, their static libraries included: rh-boot, rh-newgame, rd-loan, rd-save-load play like retail, state equal but for residue; shadow: 421 functions compared, 1 diverged (junk). SchnellTransfer: a target of `ida.py` now. Third-party DLLs (Miles `mss32`, Intel
   JPEG `ijl11`, Bink) load as the game loads them.
6. ☑ `rhost.py standalone --all`: the exe's and the DLLs' code is INT3 but for the lines of `tools/port/sa_keep.tsv` (data, and what rhost replaces itself; `docs/findings/standalone-list.md`). Whole corpus: 112 of 112 (2026-12-23).
   ☑ The product exe on the live system and the proof (`docs/standalone.md`). ☑ C++ exceptions, a played network game. ☐ A sitting on Windows 11.
7. ◐ `STATUS.md` / ledger are counted from `docs/port-evidence.tsv` (`tools/port/evidence.py add BATCHDIR` after every batch; a changed function loses its evidence).
   ☐ Documentation passes per subsystem through `kb/`, format specs in `docs/formats/`.

## Commands
```sh
python3 tools/ida/ida.py ctree p3 --fresh --db ct --kb     # after a change of kb/types.h, prototypes, this.tsv (~18 min on the Windows box); --fetch-only: files of a finished run
python3 tools/port/icalls.py sites|merge                    # real targets of pointer calls (coverage --list), applied by the export
python3 tools/port/emit.py                                  # trees + kb/ → src/p3 (10 s; gitignored); report: src/p3/emit_report.tsv
python3 tools/rhost/rhost.py build                          # 30 s
python3 tools/rhost/rhost.py verify --port shadow:all rh-boot rh-newgame --headless -j 5 "--extra=--stall-wall 600000"   # the map load compares for minutes in one frame
python3 tools/port/ports_report.py BATCHDIR                 # what ran, what is clean, what diverged and how
python3 tools/port/coverage_report.py                       # engine bytes the corpus reaches, per module
```
Memory: heavy tools cap themselves (`tools/memcap.py`; one uncapped python took the whole machine down on 2026-12-22). Windows box: at most 12 sshd
processes (the listener + 2 per live session): two players + one batch + one IDA run fit.
