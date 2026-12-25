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

**State** (2026-12-23 04:10; narrative: `PROGRESS.md`): the plan of record is **`docs/plans/mass-port.md`**: the whole engine as C, emitted from the decompiler's syntax tree (`tools/port/emit.py`) with names,
types and comments from `kb/`, verified in rhost and in an emulator, then a standalone. **Both exist now:**
- **Every function in place of retail's (`replace:all`): the whole corpus, 123 of 123 scenarios, plays like retail** (frame, rng, pixels; 2026-12-23) and ends in an equal state but for bytes retail never sets.
- **`openmare-standalone.exe`** (`docs/standalone.md`): the port on the live system, retail's files give data only; the proof passes, C++ exceptions as in retail. Played under wine (32 minutes beside retail, network games with a
  retail host); the owner played it on Windows 11 on 2026-12-23: everything seemed to work correctly. Under rhost with every retail code section INT3 (`standalone --all`) the whole corpus
  plays like retail too: 123 of 123, pixels included (2026-12-23).
- **Shadow:** 4,632 exe functions (81.6 % of the code bytes) beside retail on the same state, 0 diverge; 56 reached ones cannot be compared (an effect that must not happen twice, `tools/rhost/README.md`).
- **Emulator:** 7,209 of 7,222 exe functions pass; 29,881 bytes (1.3 %) that something can reach were run by neither it nor the corpus.

- **Hold-out** (2026-12-23): 11 scenarios recorded after the port was finished, chosen by unreached code (sea battles, boarding, town raids, a campaign, an expedition, menus, a new game at 1024x768): 11 of 11 play like retail the
  first time, end states equal. Two of them repeat an older movie for their first 32,000 / 23,000 frames. The corpus is 123 scenarios now.

## ★ NEXT
**The mod loader** (owner, 2026-12-23): Patrician III on a modern machine as if it were a remaster, files to drop into the player's own game. **It is released** (0.1.0 on 2026-12-25, <https://github.com/Francesco149/OpenMare/releases/latest>), with a section of its own on the web page. Order of work:
`docs/plans/mod-loader.md`, design `loader/README.md`. 0.2.0 (2026-12-26) is for the Steam Deck and gamepads. Next: comfort, second set (the plan, "Then", 2).

## Open, ranked
1. **The product**: longer sessions by people; church, shipyard, weapon smith, moneylender, council live.
2. **Documentation** per subsystem through `kb/`; format specs in `docs/formats/`.
3. **Emulator**: 8 mismatches (states the game should not produce), 5 unsupported; the 29,881 bytes (`lockstep.py blocks`): `mission_script_run`, the sea map's right click and tick first.
4. **Coverage**: the corpus reaches functions holding 82.7 % of the engine's code bytes (~120 KB of the rest looks dead, `docs/game/coverage-matrix.md`). New play is chosen by unreached code
   (`tools/port/coverage_report.py`). Unseen: a crime-14 trial (boarding an AI merchant), the extra tax's forced loans, a trial in a 1-seat case, the AI's mission types 11 / 19 / 20 / 45, a manual harbour battle won (0x6100d9, 0x610c09), a network game.
5. **Speed:** in game ~300 ticks/s under wine (~820 Windows); skip proven-pure render work in live sessions.
6. Driver-tool asks: `docs/findings/in-process-retail-host.md` §10.
7. **A build by strangers** (the repo is public): a local IDA mode for `tools/ida/ida.py` (today: Windows over ssh only); the pointer-call targets of `icalls.py` as a table in `kb/` (today: a second pass that needs a
   running host); the steps of `docs/plans/mass-port.md` "Commands" tried once on an empty work folder.

## Decisions in force
- Owner (2026-12-22): the generated C (`src/p3/*.c`) is not committed: `emit.py` + `kb/` + the exported trees make it again in seconds. Commit it only if that ever stops being true
  (work in it that nothing regenerates belongs in `src/p3/manual/`, which is tracked).
- Owner (2026-11-15): rhost `--own-ddraw` stays OPTIONAL, not the default — revisit only if it becomes more useful
  (defaulting = re-bless every expected.json's state_sem).

### Human queue
0. More play with the standalone, when he likes: shortcut `OpenMare (standalone)` on cutestation (`C:\om-rhost\product`); the screens nobody visited live: church, shipyard, weapon smith, moneylender, council.
1. `RHOST_SSHD_MAX` (12) refuses at five parallel ssh sessions although none is orphaned; 20 would let more agents play at once.
<!-- FRONT:END -->
