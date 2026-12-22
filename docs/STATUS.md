# OpenMare — status at a glance

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py` (the pre-commit hook runs it). Do not edit.

**Emitted: 7074 of 7115 engine functions. Clean in shadow: 1987 (14.5 % of the code bytes), diverged: 30. Clean under replace: 0. Passing in the emulator: 5468 (34.3 %).**

## The generated port (`Patrician3.exe`, engine = below 0x630000)

Emitted and checked are different numbers. Shadow: the port is compared with retail call by call. Replace: it runs instead
of retail and the scenario ends like retail. Emulator: it matches retail's machine code on made-up states.

| | functions | code bytes | of the bytes |
|---|---:|---:|---:|
| engine functions | 7115 | 2,266,412 | 100.0 % |
| emitted as C | 7074 | 2,225,673 | 98.2 % |
| held back: retail's code runs | 23 | 26,995 | 1.2 % |
| no syntax tree from the decompiler | 3 | 574 | 0.0 % |
| reached by the corpus (retail coverage) | 4428 | 1,867,453 | 82.4 % |
| compared with retail in shadow | 2017 | 345,018 | 15.2 % |
| … clean | 1987 | 328,476 | 14.5 % |
| … diverged | 30 | 16,542 | 0.7 % |
| reached in shadow, never compared | 350 | 78,912 | 3.5 % |
| clean under replace | 0 | 0 | 0.0 % |
| passes in the emulator (lockstep) | 5468 | 778,452 | 34.3 % |
| mismatches in the emulator | 106 | 52,007 | 2.3 % |
| unsupported by the emulator | 115 | 44,884 | 2.0 % |
| named in kb/ | 5759 | 2,036,729 | 89.9 % |
| with a doc line | 5759 | 2,036,729 | 89.9 % |
| `this` typed | 1905 | 781,809 | 34.5 % |

Not available in this checkout, carried over from the last ledger: emitted / held back and the keys (no src/p3 here).

Coverage did not trap 834 of these functions (they are newer than its list): they count as not reached.

A verdict counts only for the C that exists now. Left out because the C changed since: shadow 694, replace 0, emulator 1384.

No passing `corpus --check --port replace:all` batch is on record yet.

| other code (not in the numbers above) | functions | code bytes |
|---|---:|---:|
| static MFC / STL / CRT tail of the exe (from 0x630000) | 1662 | 176,125 |
| ddraw_Dll.dll (SGL renderer) | 2909 | 347,433 |
| Archiver.dll | 895 | 81,417 |
| AIM.dll | 474 | 89,102 |
| Vto.dll | 724 | 69,142 |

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
4. **DLLs:** `replace:sgl` (all 1,249 emitted rows; 32 held back and ASSEG stay retail) ends rh-boot and rh-newgame like retail in frame, rng and pixels (wine, 2026-12-22;
   shadow: 243 compared, 243 clean, 113 reached but not compared). Next: archiver, aim, vto (`emit.py --rebase`), then SchnellTransfer.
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
