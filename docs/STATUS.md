# OpenMare — status at a glance

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py` (the pre-commit hook runs it). Do not edit.

**Emitted: 7101 of 7131 engine functions. Clean in shadow: 2416 (31.5 % of the code bytes), diverged: 122. Clean under replace: 0. Passing in the emulator: 6560 (72.4 %).**

## The generated port (`Patrician3.exe`, engine = below 0x630000)

Emitted and checked are different numbers. Shadow: the port is compared with retail call by call. Replace: it runs instead
of retail and the scenario ends like retail. Emulator: it matches retail's machine code on made-up states.

| | functions | code bytes | of the bytes |
|---|---:|---:|---:|
| engine functions | 7131 | 2,267,746 | 100.0 % |
| emitted as C | 7101 | 2,238,609 | 98.7 % |
| held back: retail's code runs | 26 | 28,543 | 1.3 % |
| no syntax tree from the decompiler | 4 | 594 | 0.0 % |
| reached by the corpus (retail coverage) | 4428 | 1,875,926 | 82.7 % |
| compared with retail in shadow | 2538 | 863,175 | 38.1 % |
| … clean | 2416 | 714,855 | 31.5 % |
| … diverged | 122 | 148,320 | 6.5 % |
| reached in shadow, never compared | 456 | 182,411 | 8.0 % |
| clean under replace | 0 | 0 | 0.0 % |
| passes in the emulator (lockstep) | 6560 | 1,641,938 | 72.4 % |
| mismatches in the emulator | 286 | 374,326 | 16.5 % |
| unsupported by the emulator | 255 | 222,345 | 9.8 % |
| named in kb/ | 5759 | 2,048,312 | 90.3 % |
| with a doc line | 5759 | 2,048,312 | 90.3 % |
| `this` typed | 1905 | 782,350 | 34.5 % |

Not available in this checkout, carried over from the last ledger: emitted / held back and the keys (no src/p3 here).

Coverage did not trap 848 of these functions (they are newer than its list): they count as not reached.

A verdict counts only for the C that exists now. Left out because the C changed since: shadow 67, replace 0, emulator 0.

No passing `corpus --check --port replace:all` batch is on record yet.

| other code (not in the numbers above) | functions | code bytes |
|---|---:|---:|
| static MFC / STL / CRT tail of the exe (from 0x630000) | 1605 | 175,189 |
| ddraw_Dll.dll (SGL renderer) | 2923 | 353,023 |
| Archiver.dll | 908 | 81,250 |
| AIM.dll | 474 | 89,102 |
| Vto.dll | 725 | 69,152 |

Hand-written modules in `src/`: 456 engine functions referenced (406 in a module with a host test):
hand-written, verified where `rhost.py` has a hook, superseded function by function.

## Current front

**Methodology:** in-process retail host (**rhost**), adopted 2026-10-23
(`docs/audits/2026-10-23-rhost-methodology.md`; sibling-proven in openrecet / OpenSummoners /
DioramaEngine). Retail Patrician 3 runs inside `rhost.exe` on the Windows box, hidden,
deterministic; port functions are verified against it on identical state.

**State** (2026-12-22; narrative: `PROGRESS.md`): the plan of record is **`docs/plans/mass-port.md`**: the whole engine as C, emitted from the
decompiler's syntax tree (`tools/port/emit.py`) with names, types and comments from `kb/`, verified in rhost and in an emulator, then a standalone.
7,101 functions compile and link into rhost (0x401000..0x630000), typed. Shadow over 12 scenarios: 2,595 functions compared with retail 137,306 times, 2,453 clean, 142 diverged. The MFC / CRT tail and the game DLLs also emit and compile (not run yet). The corpus
(94 scenarios, `corpus --check --hybrid` 94/94 on Windows 2026-12-22, old hand-written hooks) reaches functions holding 82.7 % of the engine's code bytes (848 functions found later were not trapped in that run); ~120 KB of the rest looks dead (`docs/game/coverage-matrix.md`).

## ★ NEXT
`docs/plans/mass-port.md` "Order", step 3: the 142 diverging functions to 0 (`tools/port/ports_report.py`), the shadow over all 94 scenarios, then
`corpus --check --port replace:all`; fix causes in the emitter or `kb/`, not in the generated files.

## Open, ranked
1. **Diverging functions** (branch `triage`): constructors typed void, variadic calls, result widths (`tools/port/retuse.py`); needs one new IDA export.
2. **Held back** (branch `ctree`): 26 engine functions with a misjudged stack, pops of ~4,000 pointer calls nobody has seen, code IDA has no function for;
   `asm_list.tsv` = what has to be written by hand (CRT helpers, MMX blitters).
3. **Hybrid:** `hookbisect` until `replace:all` ends like retail (frame, rng, pixels, saves) in all 94 scenarios.
4. **DLLs:** the SGL's rows run in rhost (236 compared, 220 clean; `replace:sgl` does not boot); archiver, aim, vto need `emit.py --rebase`; SchnellTransfer
   has no export.
5. **Emulator check** (branch `lockstep`): 251 mismatches, 244 unsupported.
6. **Play** (`docs/plans/campaigns.md`): long chained games and sweeps by agents, so that the corpus reaches the code. Probes nobody has reached: a jail term
   (crime 15 = a successful town plunder), a crime-14 trial (boarding an AI merchant), the extra tax's forced loans, a trial in a 1-seat case, the AI's
   mission types 11 / 19 / 20 / 45.
7. **Speed:** in game ~300 ticks/s under wine (~820 Windows); skip proven-pure render work in live sessions.
8. **Hosts:** wine / bunker differ from Windows in a dozen handle words; a `--port` run is compared with pure retail of the same host.
9. Driver-tool asks: `docs/findings/in-process-retail-host.md` §10.

## Decisions in force
- Owner (2026-11-15): rhost `--own-ddraw` stays OPTIONAL, not the default — revisit only if it becomes more useful
  (defaulting = re-bless every expected.json's state_sem).

### Human queue
0. **Decide: may the generated C (`src/p3/*.c`, 11 MB, made by `emit.py` from the decompiler's tree + `kb/`) be committed?** "Never commit decompiled output"
   is this repo's legal line; OpenSummoners commits its converted code. Until you say so it is gitignored and regenerated locally.
   Also yours: `RHOST_SSHD_MAX` (12) refuses at five parallel ssh sessions although none is orphaned; 20 would let more agents play at once.

## Where to read next

- [`plans/mass-port.md`](plans/mass-port.md) — the plan of record.
- [`AGENT-WORKFLOW.md`](AGENT-WORKFLOW.md) — the porting loop.
- [`port-ledger.md`](port-ledger.md) — these numbers by module, the diverging and held-back functions.
- [`PROGRESS.md`](PROGRESS.md) — dated narrative, newest at the top.
- [`findings/INDEX.md`](findings/INDEX.md) — subsystem writeups; [`game/README.md`](game/README.md) — the game itself.
