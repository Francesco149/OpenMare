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

**State** (2026-12-22 14:00; narrative: `PROGRESS.md`): the plan of record is **`docs/plans/mass-port.md`**: the whole engine as C, emitted from the
decompiler's syntax tree (`tools/port/emit.py`) with names, types and comments from `kb/`, verified in rhost and in an emulator, then a standalone.
7,063 functions of the exe (0x401000..0x630000) compile and link into rhost, 49 are held back. **6,668 of them standing in for retail at once play rh-boot, rh-newgame,
rd-loan and rd-save-load exactly like retail** (status, frame, rng, pixels; bunker, 2026-12-22); of the state 7 dwords still differ. Shadow of record (older trees, 12 scenarios):
2,595 functions compared with retail 137,306 times, 142 diverged. The renderer, archiver, aim and vto (1,713 rows together) also play three scenarios like retail. The corpus
(100 scenarios) reaches functions holding 82.7 % of the engine's code bytes; ~120 KB of the rest looks dead (`docs/game/coverage-matrix.md`).

## ★ NEXT
`docs/plans/mass-port.md` "Order", step 3: the 395 rows not yet in the replace list (`/mnt/ephemeral/openmare/wide2.txt`), the shadow over all scenarios, then
`corpus --check --port replace:all` (on bunker); fix causes in the emitter or `kb/`, not in the generated files.

## Open, ranked
1. **Diverging functions** (branch `triage`): constructors typed void, variadic calls, result widths (`tools/port/retuse.py`); the export of 11:02 (2026-12-22) has most of it; 4 functions got worse.
2. **Held back** (branch `ctree`): 49 engine functions, 16 of the renderer, 22 of aim, 27 of SchnellTransfer; functions that read a local nobody sets (~60);
   `asm_list.tsv` = what has to be written by hand (CRT helpers, MMX blitters).
3. **Hybrid:** `hookbisect` until `replace:all` ends like retail (frame, rng, pixels, saves) in all 94 scenarios.
4. **DLLs** (branch `rhost-port`): `replace:sgl,archiver,aim,vto` plays rh-boot, rh-newgame, rd-save-load like retail; next their shadow, exe + DLLs together, `--standalone-all`.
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
<!-- FRONT:END -->
