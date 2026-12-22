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

**State** (2026-12-22 15:25; narrative: `PROGRESS.md`): the plan of record is **`docs/plans/mass-port.md`**: the whole engine as C, emitted from the
decompiler's syntax tree (`tools/port/emit.py`) with names, types and comments from `kb/`, verified in rhost and in an emulator, then a standalone.
7,108 functions of the exe (0x401000..0x630000) and 1,764 of its renderer, archiver, aim and vto DLLs compile and link into rhost; 3 of the exe are held back.
**All of them at once in place of retail (`replace:all`) play rh-boot, rh-newgame, rd-loan and rd-save-load like retail** (status, frame, rng, pixels) with equal end states (but for bytes
retail never sets). First whole corpus with `replace:all` (build of
14:42): 52 of 104 scenarios play like retail. Since then one cause of 17 hangs fixed (a record split into locals, 0x522c70) and new trees (16:12: 43 calls that lost their last arguments): of the
14 scenarios of the merge gate (`/mnt/ephemeral/openmare/gate14.sh`, ten of them failures before) 11 play like retail; the rest of the corpus is being repeated. Standalone (all code of exe and DLLs INT3 but 40 ranges): 9 of 16. Emulator (trees of 13:35, new flags): 63
mismatches, 44 unsupported, 25 undefined-data. The corpus reaches functions holding 82.7 % of the engine's code bytes (counted at 94 scenarios); ~120 KB of the rest looks dead (`docs/game/coverage-matrix.md`).

## ★ NEXT
`docs/plans/mass-port.md` "Order", step 3: every scenario of the corpus like retail with `corpus --check --port replace:all`
(branch `engine`); beside it the standalone survey (branch `rhost-port`, `docs/findings/standalone-list.md`): which retail code is still reached.

## Open, ranked
1. **The scenarios that differ under `replace:all`** (branch `engine`), grouped by where they leave retail; then `shadow:all` again.
2. **By hand** (branch `rhost-port`): what no tree gives, listed in `tools/port/asm_list.tsv` (183 rows). Done: the save packer, the CRT's x87 and `cpuid` parts. Next: the renderer's MMX blitters (`ASSEG`).
3. **Locals nobody sets:** functions that read a value the tree lost (~28 of the emulator's mismatches).
4. **DLLs** (branch `rhost-port`): they play like retail; next `--standalone-all`. SchnellTransfer emits and compiles, no scenario reaches it (multiplayer over a network).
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
<!-- FRONT:END -->
