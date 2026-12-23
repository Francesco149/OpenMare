# tools/port — retail's syntax trees to C, and the proof

`emit.py` writes the C (plan: `docs/plans/mass-port.md`). This file is about **`lockstep.py`**: every emitted function against retail's
machine code in an x86 emulator, with no game state and no input written by hand. rhost proves what recorded play reaches; this one
reaches nearly all blocks of every function, but knows nothing about what values the game really has.

    python3 tools/port/lockstep.py run --va 52e1d0        # one function: about a second
    python3 tools/port/lockstep.py run --module econ_price
    tools/job start --mem 4000 -- env PYTHONUNBUFFERED=1 python3 tools/port/lockstep.py run --all -j 4
    python3 tools/port/lockstep.py show 52e1d0 [-l] [-c] [-n 40]   # first divergence side by side; -l local writes too, -c the C
    python3 tools/port/lockstep.py causes                 # results.tsv grouped by kind
    python3 tools/port/lockstep.py plant                  # small bugs planted in functions that pass: are they caught?
    python3 tools/port/lockstep.py run --target sgl --all # a DLL (sgl archiver aim vto schnell): its own work directory `<checkout>-<hash>-<target>`
    python3 tools/port/lockstep.py blocks [--corpus DIR]  # code no proof has run, by function; writes blocks.txt for `rhost.py coverage --list`

Setup, once: `uv venv $OPENMARE_EPHE/lockstep/venv && VIRTUAL_ENV=$OPENMARE_EPHE/lockstep/venv uv pip install unicorn`; system `capstone`,
`i686-w64-mingw32-gcc`. The C part (`lockstep/engine.c`) is built when it changed.

## How a function is judged
- **State**: `(seed, address)` → contents, on first touch. Shaped: constants of the function's own compares, object pointers, floats where
  it loads floats. What a cell is used for (pointer, index, float, compared constants) is learnt from traced runs and holds for that field of all objects.
- **Calls** leave the function in both runs: target, `this`, arguments (only the bytes their type defines), the memory written so far and the
  objects in the frame that arguments point at must agree; then the harness answers with the same result and the same invented writes. CRT string
  functions and compiler helpers (`__ftol`, `__allmul`, `__EH_prolog`) run for real and are not logged.
- **At the return**: memory, result by its type, popped bytes, saved registers, x87 depth and control word. Frame addresses compare as "a frame address".
- **More blocks**: a traced run knows which cell, argument or call result fed each compare; those are set to the value, the value ± 1 and the sign edges.
  A pointer or index that would fault is replaced first (`mend`), so that a state goes on where it would have ended; two such changes are tried together
  (`both`: `a < n && b >= n`); the state that reached new code last is taken up first.
- **Which states are traced**: every one that came to a block nobody had seen, proven or not, and six for each jump with an unseen side. A state that runs until its budget is gone
  is taken apart loop by loop (`unloop`): the jumps that go one way to the very end are turned where that began. Conditions kept in registers (`setl; and; test`) are made true together
  (`alltrue`); a counter's constant (`cmp edi, 15h`) sets how long loops run (`wantk`); a cell the function wrote itself can be changed by a call (`K_POKE`: another thread, a callback).
- **Arguments** are compared as far as the callee reads them (`read_bytes` in lockstep.py): a caller may leave the upper half of an `int` as it was when 16 bits are all anybody looks at.
- **Before a mismatch counts**, retail runs eleven times more with other garbage in everything nobody set: what changes is masked, and a state in which
  retail's own path depends on it is dropped. So is one whose index leaves its array (in the frame or among the globals).
- Everything is deterministic: the same sources give the same verdict and `show` replays it. (Until 2026-12-23 it was not: a store the harness refuses still happened, and stayed in the
  port's code for every function after it.)
- Debugging: `LS_AT=VA` says how the states that reach a block end (`LS_AT_LOG=1`: the log of the first that does not return), `LS_JCC=VA` what a jump compares and where that came from, `LS_UNLOOP=1` the loops.

| verdict | meaning |
|---|---|
| `pass` | no divergence in any state; `blocks_hit / blocks` says how much of retail's code that covers |
| `mismatch` | the first divergence is in the row (kind, both program counters, the retail instruction); `show` explains it |
| `undefined-data` | most states make retail itself read what nobody set |
| `unsupported` | registers as arguments, no state that returns within the budget, does not compile |

Not a divergence, on purpose: bytes that change when retail runs again with other garbage in its undefined stack and registers; an index that leaves
its array in the frame; anything after an access below 0x10000 or above 0x7fffffff; a division fault in retail (its state is impossible);
`push ecx` in a prologue (room for a local, not `this`).

## Before a commit to emit.py
`emit.py --out OLD` before the change, `emit.py --out NEW` after it, `lockstep.py changed OLD NEW`: runs the functions that compile to other code, both
versions, and names what got worse (exit 1). A change that fixes ten functions tends to break one or two others.

## Limits
- Planted bugs (`plant`): about nine of ten are caught in functions that pass with every block reached. What slips through: a boundary that only a loop of
  one exact length meets, and values behind a pointer whose size nobody knows. Column `masked` = runs that agree only without bytes the harness took for
  undefined, of all that agree: a `pass` with a high share is worth less.
- Argument **counts** of `cdecl` callees come from the database: a prototype that lost arguments loses them on both sides.
- NaN compares are not generated on purpose; the tree does not model the unordered flag everywhere.
- The port is compiled with `noipa` on every function, a section each and no sibling calls, so that a call is a call. The product is built without:
  gcc may then inline, clone and assume what a callee leaves alone. Correct for C, but two things differ from what was proven here: a function whose
  prototype lies about its results or clobbers, and floats kept in 80-bit registers across an inlined call instead of being rounded at the return.

## Where results are
Every checkout works in a directory of its own, `$OPENMARE_EPHE/lockstep-work/<checkout>-<hash>/` (`--work DIR` or `$LOCKSTEP_WORK` for another). One run at a
time holds its lock; a second one refuses and names the holder. `show` may be used meanwhile. Files made on the way (metadata, headers, objects, the
engine) are named after what they were made from and never rewritten. A run adds its rows to `results.tsv` / `evidence.json` and replaces no others; the
column `engine` tells rows of an older engine. `lockstep.py publish` (or `run --publish`) copies this checkout's rows to `$OPENMARE_EPHE/lockstep/results.tsv`,
which nothing else writes. Never committed.

## `fistp_check.py`: does each float → integer store round like retail's?

`python3 tools/port/fistp_check.py [-v]` reads the machine code of all six modules (library code and the gaps between functions too) and compares every `fist` / `fistp` /
`frndint` / `cvt..2si` with the emitted C: truncating (`__ftol`, or behind a `fldcw`) or to the nearest (`F2IR`). Exit 1 names the open places. After every new export and
every change of the casts in `emit.py`.

## `dead.py`: what nothing can reach

`python3 tools/port/dead.py [-t MODULE] [-l]` follows calls, addresses in code and data, virtual tables and the import slots between the six modules from the entry points. What
is left over has no caller and no pointer; a reference is never dropped on a guess. `dead.tsv` holds the cuts a table cannot know, by hand, each with its reason (the renderer's 3D scene:
there is never a world). `--why VA` prints the chain that reaches a function; `--check FILE` proves the list against addresses that ran. `lockstep.py blocks` counts these functions apart.

## `native.py`: hand-written ports against retail's machine code, without the game

`python3 tools/port/native.py NAME [ROUNDS] [SEED] [ARG..]` builds `native/NAME.c` as a 32-bit Linux program without a C library, maps retail's images at rhost's
addresses (`build/native/*.img`, from the user's install), links the files of `src/p3/manual/` it names, and runs both bodies on the same bytes. For leaf code only (no
imports). `native/nrt.h` holds the loader, the random numbers and the output. Exit code 0 = no difference.
