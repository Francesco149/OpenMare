# OpenMare — status at a glance

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py` (the pre-commit hook runs it). Do not edit.

**Emitted: 7110 of 7232 engine functions. Clean in shadow: 2354 (34.8 % of the code bytes), diverged: 15. Clean under replace: 4329. Passing in the emulator: 6787 (81.0 %).**

## The generated port (`Patrician3.exe`, engine = below 0x638a16)

Emitted and checked are different numbers. Shadow: the port is compared with retail call by call. Replace: it runs instead
of retail and the scenario ends like retail. Emulator: it matches retail's machine code on made-up states.

| | functions | code bytes | of the bytes |
|---|---:|---:|---:|
| engine functions | 7232 | 2,250,461 | 100.0 % |
| emitted as C | 7110 | 2,217,723 | 98.5 % |
| held back: retail's code runs | 122 | 32,738 | 1.5 % |
| no syntax tree from the decompiler | 0 | 0 | 0.0 % |
| reached by the corpus (retail coverage) | 4515 | 1,870,305 | 83.1 % |
| compared with retail in shadow | 2369 | 798,283 | 35.5 % |
| … clean | 2354 | 783,288 | 34.8 % |
| … diverged | 15 | 14,995 | 0.7 % |
| reached in shadow, never compared | 608 | 247,836 | 11.0 % |
| clean under replace | 4329 | 1,671,121 | 74.3 % |
| passes in the emulator (lockstep) | 6787 | 1,823,300 | 81.0 % |
| mismatches in the emulator | 83 | 134,837 | 6.0 % |
| unsupported by the emulator | 74 | 117,103 | 5.2 % |
| named in kb/ | 5861 | 2,032,101 | 90.3 % |
| with a doc line | 5861 | 2,032,101 | 90.3 % |
| `this` typed | 1952 | 774,341 | 34.4 % |

Coverage did not trap 849 of these functions (they are newer than its list): they count as not reached.

A verdict counts only for the C that exists now. Left out because the C changed since: shadow 274, replace 88, emulator 267.

| other code (not in the numbers above) | functions | code bytes | emitted | compared in shadow | … clean | clean under replace |
|---|---:|---:|---:|---:|---:|---:|
| static MFC / STL / CRT tail of the exe (from 0x638a16) | 1500 | 139,277 | | | | |
| ddraw_Dll.dll (SGL renderer) | 2912 | 344,952 | 1275 | 252 | 251 | 393 |
| Archiver.dll | 895 | 79,608 | 228 | 104 | 104 | 125 |
| AIM.dll | 466 | 89,190 | 247 | 65 | 65 | 67 |
| Vto.dll | 723 | 68,072 | 14 | 4 | 4 | 12 |

Hand-written modules in `src/`: 465 engine functions referenced (415 in a module with a host test):
hand-written, verified where `rhost.py` has a hook, superseded function by function.

## Current front

**Methodology:** in-process retail host (**rhost**), adopted 2026-10-23
(`docs/audits/2026-10-23-rhost-methodology.md`; sibling-proven in openrecet / OpenSummoners /
DioramaEngine). Retail Patrician 3 runs inside `rhost.exe` on the Windows box, hidden,
deterministic; port functions are verified against it on identical state.

**State** (2026-12-22 17:10; narrative: `PROGRESS.md`): the plan of record is **`docs/plans/mass-port.md`**: the whole engine as C, emitted from the
decompiler's syntax tree (`tools/port/emit.py`) with names, types and comments from `kb/`, verified in rhost and in an emulator, then a standalone.
7,108 functions of the exe (0x401000..0x630000) and 1,764 of its renderer, archiver, aim and vto DLLs compile and link into rhost; 3 of the exe are held back.
**All of them at once in place of retail (`replace:all`) play rh-boot, rh-newgame, rd-loan and rd-save-load like retail** (status, frame, rng, pixels) with equal end states (but for bytes
retail never sets). First whole corpus with `replace:all` (build of
14:42): 52 of 104 scenarios play like retail. Repeated in two halves on the trees of 16:12: the 48 earlier passes all pass, 1 of 8 new scenarios passes, 16 of 29 earlier failures; no crash, no hang left. What differs
is pictures (one cause known: 3 calls that lose an argument, 0x4e2cd4 0x4e45c4 0x4e94a4, new export under way) and the random numbers of rd-battle-won, rd-fire-win, rd-pirate-line-2, rd-sweep-ships-map,
rd-sweep-town-windows. Merge gate (`tools/port/gate14.sh`, 14 scenarios) at 17:07: 12. End states: 2 to 10 dwords differ in a game of 40,000 frames (branch `state`). Standalone (all code of exe and DLLs INT3
but 26 ranges; the renderer's MMX code is written by hand): 9 of 9 tried end like retail. Emulator (trees of 13:35, new flags): 63
mismatches, 44 unsupported, 25 undefined-data. The corpus reaches functions holding 82.7 % of the engine's code bytes (counted at 94 scenarios); ~120 KB of the rest looks dead (`docs/game/coverage-matrix.md`).

## ★ NEXT
`docs/plans/mass-port.md` "Order", step 3: every scenario of the corpus like retail with `corpus --check --port replace:all`
(branch `engine`); beside it the standalone survey (branch `rhost-port`, `docs/findings/standalone-list.md`): which retail code is still reached.

## Open, ranked
1. **The scenarios that differ under `replace:all`** (branch `engine`), grouped by where they leave retail; then `shadow:all` again.
2. **Equal end states** (branch `state`): each dword that still differs is either an error of the port or a field retail never sets (then a narrow RESIDUE rule in `tools/rhost/rhs.py`); evidence counts a scenario
   only with an equal state.
3. **Locals nobody sets:** functions that read a value the tree lost (~28 of the emulator's mismatches).
4. **Standalone** (branch `rhost-port`): the rest of `tools/port/sa_keep.tsv`, then the whole corpus with `standalone --all`. SchnellTransfer emits and compiles, no scenario reaches it (multiplayer over a network).
5. **Emulator check** (`tools/port/lockstep.py`): 63 mismatches, 44 unsupported, 25 undefined-data (trees of 13:35): repeat on the current trees, then by cause.
6. **Play** (`docs/plans/campaigns.md`): a long leg now brings only 6 to 9 new functions (~4 KB); the next ones wait until the corpus plays like retail, and each is chosen by the unreached code it
   should reach (`tools/port/coverage_report.py`). Still unseen: a crime-14 trial (boarding an AI merchant), the extra tax's forced loans, a trial in a 1-seat case, the AI's mission types
   11 / 19 / 20 / 45, a manual harbour battle won (0x6100d9, 0x610c09), SchnellTransfer (multiplayer over a network).
7. **Speed:** in game ~300 ticks/s under wine (~820 Windows); skip proven-pure render work in live sessions.
8. **Hosts:** wine / bunker differ from Windows in a dozen handle words; a `--port` run is compared with pure retail of the same host.
9. Driver-tool asks: `docs/findings/in-process-retail-host.md` §10.

## Decisions in force
- Owner (2026-12-22): the generated C (`src/p3/*.c`) is not committed: `emit.py` + `kb/` + the exported trees make it again in seconds. Commit it only if that ever stops being true
  (work in it that nothing regenerates belongs in `src/p3/manual/`, which is tracked).
- Owner (2026-11-15): rhost `--own-ddraw` stays OPTIONAL, not the default — revisit only if it becomes more useful
  (defaulting = re-bless every expected.json's state_sem).

### Human queue
0. `RHOST_SSHD_MAX` (12) refuses at five parallel ssh sessions although none is orphaned; 20 would let more agents play at once.

## Where to read next

- [`plans/mass-port.md`](plans/mass-port.md) — the plan of record.
- [`AGENT-WORKFLOW.md`](AGENT-WORKFLOW.md) — the porting loop.
- [`port-ledger.md`](port-ledger.md) — these numbers by module, the diverging and held-back functions.
- [`PROGRESS.md`](PROGRESS.md) — dated narrative, newest at the top.
- [`findings/INDEX.md`](findings/INDEX.md) — subsystem writeups; [`game/README.md`](game/README.md) — the game itself.
