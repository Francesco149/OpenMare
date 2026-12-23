# OpenMare — status at a glance

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py` (the pre-commit hook runs it). Do not edit.

**Emitted: 7224 of 7232 engine functions. Clean in shadow: 1967 (17.5 % of the code bytes), diverged: 7. Clean under replace: 4877. Passing in the emulator: 7209 (99.1 %).**

## The generated port (`Patrician3.exe`, engine = below 0x638a16)

Emitted and checked are different numbers. Shadow: the port is compared with retail call by call. Replace: it runs instead
of retail and the scenario ends like retail. Emulator: it matches retail's machine code on made-up states.

| | functions | code bytes | of the bytes |
|---|---:|---:|---:|
| engine functions | 7232 | 2,250,461 | 100.0 % |
| emitted as C | 7224 | 2,249,013 | 99.9 % |
| held back: retail's code runs | 8 | 1,448 | 0.1 % |
| no syntax tree from the decompiler | 0 | 0 | 0.0 % |
| reached by the corpus (retail coverage) | 4515 | 1,870,305 | 83.1 % |
| compared with retail in shadow | 1974 | 398,129 | 17.7 % |
| … clean | 1967 | 394,360 | 17.5 % |
| … diverged | 7 | 3,769 | 0.2 % |
| reached in shadow, never compared | 436 | 97,595 | 4.3 % |
| clean under replace | 4877 | 1,969,037 | 87.5 % |
| passes in the emulator (lockstep) | 7209 | 2,229,640 | 99.1 % |
| mismatches in the emulator | 8 | 15,554 | 0.7 % |
| unsupported by the emulator | 5 | 3,625 | 0.2 % |
| named in kb/ | 5861 | 2,032,101 | 90.3 % |
| with a doc line | 5861 | 2,032,101 | 90.3 % |
| `this` typed | 1952 | 774,341 | 34.4 % |

Coverage did not trap 849 of these functions (they are newer than its list): they count as not reached.

A verdict counts only for the C that exists now. Left out because the C changed since: shadow 841, replace 4, emulator 0.

| other code (not in the numbers above) | functions | code bytes | emitted | compared in shadow | … clean | clean under replace |
|---|---:|---:|---:|---:|---:|---:|
| static MFC / STL / CRT tail of the exe (from 0x638a16) | 1500 | 139,277 | | | | |
| ddraw_Dll.dll (SGL renderer) | 2912 | 344,952 | 1275 | 240 | 239 | 397 |
| Archiver.dll | 895 | 79,608 | 228 | 88 | 88 | 125 |
| AIM.dll | 466 | 89,190 | 247 | 58 | 58 | 70 |
| Vto.dll | 723 | 68,072 | 14 | 3 | 3 | 12 |

Hand-written modules in `src/`: 465 engine functions referenced (415 in a module with a host test):
hand-written, verified where `rhost.py` has a hook, superseded function by function.

## Current front

**Methodology:** in-process retail host (**rhost**), adopted 2026-10-23
(`docs/audits/2026-10-23-rhost-methodology.md`; sibling-proven in openrecet / OpenSummoners /
DioramaEngine). Retail Patrician 3 runs inside `rhost.exe` on the Windows box, hidden,
deterministic; port functions are verified against it on identical state.

**State** (2026-12-23 00:55; narrative: `PROGRESS.md`): the plan of record is **`docs/plans/mass-port.md`**: the whole engine as C, emitted from the decompiler's syntax tree (`tools/port/emit.py`) with names,
types and comments from `kb/`, verified in rhost and in an emulator, then a standalone. **Both exist now:**
- **Every function in place of retail's (`replace:all`): the whole corpus, 112 of 112 scenarios, plays like retail** (frame, rng, pixels; master 50996e5, 2026-12-23 00:55) and ends in an equal state but for bytes retail never sets.
- **`openmare-standalone.exe`** (`docs/standalone.md`): the port on the live system, retail's files give data only; the proof passes, C++ exceptions as in retail. Played under wine (32 minutes beside retail, network games with a
  retail host); on Windows 11 its check passes, nobody has played it there yet. Under rhost with every retail code section INT3 (`standalone --all`) the whole corpus
  plays like retail too: 112 of 112, pixels included (2026-12-23).
- **Emulator:** 7,209 of 7,222 exe functions pass; 29,881 bytes (1.3 %) that something can reach were run by neither it nor the corpus.

## ★ NEXT
1. **Hold-out**: new scenarios the port was never tuned on (branch `drive`, two players, chosen by `blocks.tsv`): how many play like retail the first time?
2. `shadow:all`: every reached function beside retail on the same state (branch `engine`).

## Open, ranked
1. **The product**: played at a Windows desktop (human queue 0); church, shipyard, weapon smith, moneylender, council live; sound heard by somebody.
2. **`shadow:all`** (branch `engine`): 2,349 of 4,515 reached functions clean; 460ef0 4653a0 47c9b0 4c1230 differ in state, unexplained.
3. **Emulator**: 8 mismatches (states the game should not produce), 5 unsupported; the 29,881 bytes (`lockstep.py blocks`): `mission_script_run`, the sea map's right click and tick first.
4. **Coverage**: the corpus reaches functions holding 82.7 % of the engine's code bytes (94 scenarios; ~120 KB of the rest looks dead, `docs/game/coverage-matrix.md`). New play is chosen by unreached code
   (`tools/port/coverage_report.py`). Unseen: a crime-14 trial (boarding an AI merchant), the extra tax's forced loans, a trial in a 1-seat case, the AI's mission types 11 / 19 / 20 / 45, a manual harbour battle won (0x6100d9, 0x610c09), a network game.
5. **Speed:** in game ~300 ticks/s under wine (~820 Windows); skip proven-pure render work in live sessions.
6. **Documentation** per subsystem through `kb/`; format specs in `docs/formats/`.
7. Driver-tool asks: `docs/findings/in-process-retail-host.md` §10.

## Decisions in force
- Owner (2026-12-22): the generated C (`src/p3/*.c`) is not committed: `emit.py` + `kb/` + the exported trees make it again in seconds. Commit it only if that ever stops being true
  (work in it that nothing regenerates belongs in `src/p3/manual/`, which is tracked).
- Owner (2026-11-15): rhost `--own-ddraw` stays OPTIONAL, not the default — revisit only if it becomes more useful
  (defaulting = re-bless every expected.json's state_sem).

### Human queue
0. Try the standalone at the Windows desktop: `C:\om-rhost\product\openmare-standalone.exe` (sound, mouse, smoothness; log: `openmare-standalone\openmare.log` there).
1. `RHOST_SSHD_MAX` (12) refuses at five parallel ssh sessions although none is orphaned; 20 would let more agents play at once.

## Where to read next

- [`plans/mass-port.md`](plans/mass-port.md) — the plan of record.
- [`AGENT-WORKFLOW.md`](AGENT-WORKFLOW.md) — the porting loop.
- [`port-ledger.md`](port-ledger.md) — these numbers by module, the diverging and held-back functions.
- [`PROGRESS.md`](PROGRESS.md) — dated narrative, newest at the top.
- [`findings/INDEX.md`](findings/INDEX.md) — subsystem writeups; [`game/README.md`](game/README.md) — the game itself.
