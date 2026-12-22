# OpenMare — status at a glance

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py` (the pre-commit hook runs it). Do not edit.

**Emitted: 7224 of 7232 engine functions. Clean in shadow: 3374 (52.6 % of the code bytes), diverged: 12. Clean under replace: 3759. Passing in the emulator: 5725 (40.9 %).**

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
| compared with retail in shadow | 3386 | 1,189,011 | 52.8 % |
| … clean | 3374 | 1,183,533 | 52.6 % |
| … diverged | 12 | 5,478 | 0.2 % |
| reached in shadow, never compared | 161 | 90,145 | 4.0 % |
| clean under replace | 3759 | 857,492 | 38.1 % |
| passes in the emulator (lockstep) | 5725 | 920,278 | 40.9 % |
| mismatches in the emulator | 42 | 28,365 | 1.3 % |
| unsupported by the emulator | 40 | 35,044 | 1.6 % |
| named in kb/ | 5861 | 2,032,101 | 90.3 % |
| with a doc line | 5861 | 2,032,101 | 90.3 % |
| `this` typed | 1952 | 774,341 | 34.4 % |

Coverage did not trap 849 of these functions (they are newer than its list): they count as not reached.

A verdict counts only for the C that exists now. Left out because the C changed since: shadow 108, replace 1017, emulator 1404.

| other code (not in the numbers above) | functions | code bytes | emitted | compared in shadow | … clean | clean under replace |
|---|---:|---:|---:|---:|---:|---:|
| static MFC / STL / CRT tail of the exe (from 0x638a16) | 1500 | 139,277 | | | | |
| ddraw_Dll.dll (SGL renderer) | 2912 | 344,952 | 1275 | 277 | 274 | 373 |
| Archiver.dll | 895 | 79,608 | 228 | 107 | 107 | 102 |
| AIM.dll | 466 | 89,190 | 247 | 68 | 68 | 61 |
| Vto.dll | 723 | 68,072 | 14 | 6 | 6 | 11 |

Hand-written modules in `src/`: 465 engine functions referenced (415 in a module with a host test):
hand-written, verified where `rhost.py` has a hook, superseded function by function.

## Current front

**Methodology:** in-process retail host (**rhost**), adopted 2026-10-23
(`docs/audits/2026-10-23-rhost-methodology.md`; sibling-proven in openrecet / OpenSummoners /
DioramaEngine). Retail Patrician 3 runs inside `rhost.exe` on the Windows box, hidden,
deterministic; port functions are verified against it on identical state.

**State** (2026-12-22 20:25; narrative: `PROGRESS.md`): the plan of record is **`docs/plans/mass-port.md`**: the whole engine as C, emitted from the decompiler's syntax tree (`tools/port/emit.py`) with names,
types and comments from `kb/`, verified in rhost and in an emulator, then a standalone. **Both exist now:**
- **Every function in place of retail's (`replace:all`): 100 of 112 scenarios play like retail** (frame, rng, pixels; build of 18:52, all 7,222 emitted functions), 99 of them with an equal end state but for bytes retail
  never sets; no crash, no hang.
- **`openmare-standalone.exe`** (`docs/standalone.md`): the port on the live system, retail's files give data only; the proof passes. Played under wine (new game, trade, voyage, save, load, network lobby); on Windows 11 its
  check passes, nobody has played it there yet. Under rhost (`standalone --all`) 22 of 23 scenarios end like retail.

## ★ NEXT
1. The 12 scenarios that differ (branch `engine`): battle-won, hideout-won, fire-win in rng, the rest in pixels. Causes found since: 0x608f70 reads stale stack bytes (quirk #121), the SGL's bare `fistp` rounds.
   One plays like retail but ends with another state: rd-pirate-hunt.
2. The whole corpus once more on the merged build, `replace:all` and `standalone --all`; evidence.

## Open, ranked
1. **The product** (branch `product`): C++ exceptions, `__except` (a damaged save ends the game with a message), a played network game, long sittings.
2. **`shadow:all`** over the corpus: 460ef0 4653a0 47c9b0 4c1230 differ in state, unexplained.
3. **Emulator** (`tools/port/lockstep.py`): 84 mismatches in the shared results (`causes`), not worked through.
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
