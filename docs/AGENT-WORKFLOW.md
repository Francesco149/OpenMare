# Agent workflow — porting with the generated engine

The plan is [`plans/mass-port.md`](plans/mass-port.md); rules, hosts and gates are in [`../CLAUDE.md`](../CLAUDE.md). This
page is the loop: what to run in which order, and who owns which file.

## Orient

`git log`, [`FRONT.md`](FRONT.md) (next task, human queue), [`STATUS.md`](STATUS.md) (derived numbers), then the findings
of the subsystem ([`findings/INDEX.md`](findings/INDEX.md)). Then run `python3 tools/port/emit.py`: `src/p3/` is
gitignored, so a fresh checkout or worktree has none and an old one has old C.

## The loop

1. **Emit:** `python3 tools/port/emit.py`. It prints what it keeps retail (broken tree); the reasons are in
   `$OPENMARE_EPHE/decompiled-ida/p3/emit_report.tsv`. A change of `kb/types.h`, prototypes or `kb/this.tsv` needs new
   trees first (`ida.py ctree`, mass-port.md "Commands"). Names and comments do not.
2. **Build:** `python3 tools/rhost/rhost.py build`.
3. **Emulator, no game state:** `python3 tools/port/lockstep.py run --va VA[,VA..]` (or `--module`, `--all`), then
   `show VA` (first divergence with the C line) or `causes` (grouped).
4. **Shadow:** `python3 tools/rhost/rhost.py verify --port shadow:all SCEN.. --headless`, then
   `python3 tools/port/ports_report.py BATCHDIR` (diverged functions grouped by symptom).
5. **Fix the cause, not the output.** One symptom usually has one cause: take the smallest function of a group, compare
   `tools/ida/show.py VA --asm` with the generated C, then fix `tools/port/emit.py` (translation) or `kb/` (types,
   prototypes, `this`). What the tree cannot express goes to `src/p3/manual/*.c` (`PORT_MANUAL(0xVA)`). Never edit a
   generated file. Retail behaviour that looks wrong is kept: log it as a quirk.
6. **Replace:** `python3 tools/rhost/rhost.py corpus --check --port replace:all`: end state, RNG and frames like pure
   retail. A scenario that differs: `rhost.py hookbisect SCEN` names the row. Shadow samples and replace does not, so
   rare paths only show here.
7. **Evidence**, right after a batch and before the next emitter or `kb/` change:
   ```sh
   python3 tools/port/evidence.py add BATCHDIR            # shadow batch
   python3 tools/port/evidence.py add-replace BATCHDIR    # corpus --check --port replace:all
   python3 tools/port/evidence.py add-emu                 # lockstep's results.tsv
   python3 tools/port/evidence.py add-coverage BATCHDIR   # rhost.py coverage: what the corpus reaches
   python3 tools/gen_port_ledger.py                       # STATUS.md, port-ledger (the pre-commit hook runs it too)
   ```
   A verdict is tied to a key of the function's C: a rename keeps it, a code or type change voids it. A run made from
   another checkout's C: `--src THAT/src/p3` (repeat it when unsure which tree built the run). `p3rt.h` is not in the
   key: after a change there, run the gates again.
8. **Commit** in logical units with the evidence line (CLAUDE.md "Porting loop").

Narrowing tools: `verify --port shadow:NAME|VA|A-B|!excluded SCEN`, `shadow:self@4/12` (tests the shadow itself),
`rhost.py run SCEN --trap VA` / `--watch-write VA@F`. SPEC grammar and what a shadow cannot compare:
[`../tools/rhost/README.md`](../tools/rhost/README.md) "Port functions by the thousand".

## Play campaigns: reaching the code

A gate says nothing about a function no scenario calls. Unreached bytes come down by playing:
[`plans/campaigns.md`](plans/campaigns.md) ranks the runs, [`game/coverage-matrix.md`](game/coverage-matrix.md) says what
is covered, `tools/drive/DRIVER.md` + one file of `tools/drive/tasks/` is a driver's whole brief. Acceptance:
`rd check`, `rd verify`, `rd file`, `rhost.py det`, `rhost.py coverage`; then the matrix rows.
`tools/port/coverage_report.py` lists unreached bytes per module.

## Who owns what

| what | written by |
|---|---|
| `src/p3/*.c`, `*.h`, `*.inc` | `emit.py` only (gitignored) |
| `src/p3/manual/`, `tools/port/emit.py`, `lockstep*` | the porting session |
| `kb/` | porting and documentation passes; `python3 tools/kb/check.py` after every edit |
| `tools/rhost/` | the host's session: a change there needs `rhost.py det` again |
| `tests/scenarios/` | `rd` drivers and the human (`rhost.py record`); `--bless` only for an intended change |
| `docs/STATUS.md`, `port-ledger.*` | `gen_port_ledger.py` |
| `docs/port-evidence.tsv` | `evidence.py` |
| `README.md`, `FRONT.md`, `plans/mass-port.md` | the main session |

Parallel agents each take a git worktree and branch under `$OPENMARE_EPHE/wt/`, emit their own `src/p3`, and commit only
their own paths. The main session merges, reads the diverging cases that need judgement, and keeps the front.

## Findings and quirks

Write down once what you had to work out. A fact about a function: its doc line in `kb/names.tsv`. A subsystem's
behaviour: `findings/<subsystem>.md`, by VA, with a row in `findings/INDEX.md` when new.
Anything that makes you blink goes to [`findings/engine-quirks.md`](findings/engine-quirks.md) as a numbered entry (1-3
paragraphs, `> 📍` source), and commit messages cite its number. The test: if the session ended now, would the next one
have to read the same functions again?

Older workflows (hand-written seams, Frida, Ghidra) are in [`archive/`](archive/).
