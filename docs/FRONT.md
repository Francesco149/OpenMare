<!--
  The ONE hand-edited status block. tools/gen_port_ledger.py injects everything between the
  markers into docs/STATUS.md's "Current front". Keep it short (a 60-second read) and ONLY
  open / forward-looking: when an item resolves, move its story to PROGRESS.md / findings in the
  same edit. Old snapshots: docs/archive/ (STATUS-front-2026-10-23.md = the pre-reset front).
-->
<!-- FRONT:BEGIN -->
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
<!-- FRONT:END -->
