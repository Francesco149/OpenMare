# OpenMare — status at a glance

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py` (the pre-commit hook runs it). Do not edit.

**Emitted: 7224 of 7232 engine functions. Clean in shadow: 1976 (17.9 % of the code bytes), diverged: 7. Clean under replace: 4849. Passing in the emulator: 7170 (96.0 %).**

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
| compared with retail in shadow | 1983 | 405,607 | 18.0 % |
| … clean | 1976 | 401,838 | 17.9 % |
| … diverged | 7 | 3,769 | 0.2 % |
| reached in shadow, never compared | 436 | 97,595 | 4.3 % |
| clean under replace | 4849 | 1,930,525 | 85.8 % |
| passes in the emulator (lockstep) | 7170 | 2,159,625 | 96.0 % |
| mismatches in the emulator | 17 | 21,641 | 1.0 % |
| unsupported by the emulator | 35 | 67,553 | 3.0 % |
| named in kb/ | 5861 | 2,032,101 | 90.3 % |
| with a doc line | 5861 | 2,032,101 | 90.3 % |
| `this` typed | 1952 | 774,341 | 34.4 % |

Coverage did not trap 849 of these functions (they are newer than its list): they count as not reached.

A verdict counts only for the C that exists now. Left out because the C changed since: shadow 832, replace 25, emulator 0.

| other code (not in the numbers above) | functions | code bytes | emitted | compared in shadow | … clean | clean under replace |
|---|---:|---:|---:|---:|---:|---:|
| static MFC / STL / CRT tail of the exe (from 0x638a16) | 1500 | 139,277 | | | | |
| ddraw_Dll.dll (SGL renderer) | 2912 | 344,952 | 1275 | 240 | 239 | 396 |
| Archiver.dll | 895 | 79,608 | 228 | 88 | 88 | 125 |
| AIM.dll | 466 | 89,190 | 247 | 58 | 58 | 69 |
| Vto.dll | 723 | 68,072 | 14 | 3 | 3 | 12 |

Hand-written modules in `src/`: 465 engine functions referenced (415 in a module with a host test):
hand-written, verified where `rhost.py` has a hook, superseded function by function.

## Current front

**Methodology:** in-process retail host (**rhost**), adopted 2026-10-23
(`docs/audits/2026-10-23-rhost-methodology.md`; sibling-proven in openrecet / OpenSummoners /
DioramaEngine). Retail Patrician 3 runs inside `rhost.exe` on the Windows box, hidden,
deterministic; port functions are verified against it on identical state.

**State** (2026-12-22 22:15; narrative: `PROGRESS.md`): the plan of record is **`docs/plans/mass-port.md`**: the whole engine as C, emitted from the decompiler's syntax tree (`tools/port/emit.py`) with names,
types and comments from `kb/`, verified in rhost and in an emulator, then a standalone. **Both exist now:**
- **Every function in place of retail's (`replace:all`): 109 of 112 scenarios play like retail** (frame, rng, pixels; build of 20:38), 108 with an equal end state but for bytes retail never sets; no crash, no hang. Two of the
  three (fire-win, builder-tycoon) are fixed since; left: rd-hideout-won.
- **`openmare-standalone.exe`** (`docs/standalone.md`): the port on the live system, retail's files give data only; the proof passes, C++ exceptions as in retail. Played under wine (32 minutes beside retail, network games with a
  retail host); on Windows 11 its check passes, nobody has played it there yet. Under rhost (`standalone --all`, older build) 29 of 31 scenarios ended like retail, none reached retail code.
- **Emulator:** 7,170 of 7,222 exe functions pass, 92.2 % of the blocks reached; 66 KB (3 %) run by neither it nor the corpus.

## ★ NEXT
1. rd-hideout-won (branch `engine`: a town battle, state splits at f50290), rd-pirate-hunt's end state; then `shadow:all`.
2. The whole corpus on the merged build with `replace:all`, then with `standalone --all`; evidence.

## Open, ranked
1. **The product**: played at a Windows desktop (human queue 0); church, shipyard, weapon smith, moneylender, council live; sound heard by somebody.
2. **`shadow:all`** (branch `engine`): 2,349 of 4,515 reached functions clean; 460ef0 4653a0 47c9b0 4c1230 differ in state, unexplained.
3. **Emulator** (branch `emu`): 12 SGL functions with register arguments (0x5029234..0x502e390) read unset variables; 17 mismatches, 11 unsupported, 24 undefined-data; the 66 KB.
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
