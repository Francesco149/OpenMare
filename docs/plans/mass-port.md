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
3. **The knowledge base `kb/`** (committed, ours): `names.tsv` (functions, globals: name, one-line doc), `types.h` (structs, enums), `modules.tsv` (VA range → module),
   `locals.tsv`, `notes/` (longer comments per function). Names and comments apply without IDA; new struct types need one `ida.py ctree` run.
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

## Order
1. ☐ Export + emitter: every engine function compiles.
2. ☐ rhost: port table, replace by entry patch, shadow:all, hookbisect, dirty-page snapshots.
3. ☐ hybrid = pure over the corpus, module by module.
4. ☐ The static MFC / CRT tail (0x630000+), the SGL DLL (`ddraw_Dll.dll`), Archiver / AIM / Vto / SchnellTransfer through the same pipeline. Third-party DLLs
   (Miles `mss32`, Intel JPEG `ijl11`, Bink) load as the game loads them.
5. ☐ `--standalone`, the proof (`prove_no_retail_code.py`), the product exe on real DirectDraw.
6. ☐ Documentation passes per subsystem through `kb/`, format specs in `docs/formats/`.
Beside all of it: agents play (`docs/plans/campaigns.md`), so that the corpus reaches the code.
