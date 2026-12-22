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

**State** (narrative: `PROGRESS.md`): agent-driven play (`rd`) finished twenty-one probe waves, a career to Alderman
included. Most of the scheduler's cases are ported (`src/career.c`); Windows `corpus --check --hybrid` 94/94 PASS
(2026-11-24, all hooks but `career_plague`, REPLACE_EXCLUDE).

## ★ NEXT
Port the rest of the dispatcher table hit by the corpus: 0x12 `0x4e6a54` (4 KB) and 0xe `0x4e4a44` (3 KB: the game-goal /
game-over checker — end popups and videos with register-junk args; seam them as whole retail sequences); the mission
script `0x4ecf64` last. **Port work in a worktree while drivers run** (a rebuild of rhost.exe restarts their live
sessions).

## Open, ranked
1. **Windows gates after the RAM fault** (memslammer 2026-11-25; DioramaEngine `PROGRESS.md` 2026-11-30 records the box
   clean, 0 errors): (1) one full `corpus --check --hybrid` on Windows; (2) watch for `SetDisplayMode failed`: 25
   real-device runs died mid-batch 2026-11-18 and passed on a rerun (cause not proven).
2. **Residues:** `career_pirate_spawn`'s SHADOW run of rd-fleet-build ends at sem d22ad4f0 while pure and replace-only
   end at b8b0c8b1; `career_plague`'s heap call-depth residue (both: `docs/findings/in-process-retail-host.md` §9).
3. **Probes:** a jail term (crime 15 = a SUCCESSFUL town plunder: a fleet that beats the port towers, types 48 / 49 =
   196k / 490k hp; Lübeck has one 48); a crime-14 trial (hit / board an AI merchant: the Pirate flag, Crew panel); the
   extra tax's forced loans + type-48 raise (an outside payer short of money in a non-Hanse council town); a trial in a
   1-seat case (+18 decides); the AI's type 11 / 19 / 20 / 45 (unreached).
4. **Post-load gaps** (matter once `worldstate` drives the sim from a save): the NAMES block's merchant fixups
   (`FUN_004f6420` / `FUN_004f6450`: name pointers +0xe4/+0xe8, and merchant +0x1c bit 7 := `+0x1a == 0`), the
   shared-route re-solve (`FUN_00445010` → ship +0x24 / +0x36), the timer opcode-2 date rebase.
5. Port-side determinism (port↔retail by frame number) + `portshots` (retail | port at the same frame).
6. Speed: in-game ~300 ticks/s under wine (~820 Windows). Profile, skip proven-pure render work in live sessions
   (openrecet's `skip-check`); the game's own speed setting for long-horizon tasks.
7. Host equality: make wine / bunker hash like Windows (TlsAlloc indices, CS SpinCount, GetSysColor, stock-object
   handles, CPUID, rh_scrub thunk order, Windows-faithful WritePrivateProfileString), then `rd verify` across hosts.
   On bunker, rd-demotion's pure retail ends at 91e2f401 vs the Windows bless f9fde13c: compare hybrid against bunker's
   own pure run.
8. Driver-tool asks: `docs/findings/in-process-retail-host.md` §10. `rd scan`, `rd lint`, `rd accept`, `search -j N`.
9. `ship_t` (`src/ships.h`) is not a byte mirror (no `+0x4c` member, gaps at `+0x124..+0x12b`, `+0x157..`): make it one
   when the deserializer needs it.
10. IDA export: 12-16 functions fail per export ("call analysis failed (code -12)"), mostly CRT, plus engine `0x552d90` /
    `0x556680`.

## Unclear, check
- "Re-verify the port's earlier 1:1 claims": the box was open, yet every item it names (trade_op, worldsave, office ops,
  ships_tick, econ_tick_case0, mtrack_daily) has a hook recorded at 0 divergences. Other older claims not audited.
- "Grow the corpus where it is blind": the named targets are reached and hooked; left only "worldsave sub-readers for
  records these saves lack". `0x503230` is both "hooked" and "port + hook it next" in the old text.
- gnu11 audit's "Open: the camera's centre": `docs/findings/save-load.md` update 2026-11-16 still speaks of it.

## Decisions in force
- Owner (2026-11-15): rhost `--own-ddraw` stays OPTIONAL, not the default — revisit only if it becomes more useful
  (defaulting = re-bless every expected.json's state_sem).

### Human queue
1. The next chained play: `python3 tools/rhost/rhost.py record rh-route-1 --from rh-voyage-1` (the window
   opens top-centre as before; your Kam saves + options are on its disk). Any of, most valuable first:
   give a ship an automatic trade route and let it run a leg; move goods ship ↔ Kontor; trade with a
   convoy; buy weapons / outfit a ship; try to buy more than you can pay for; let the date pass a
   month. Alt+F4 / Pause. Then `rhost.py det rh-route-1 -n 3` must PASS (it also compares the saves).
   (Not recorded yet; agent scenarios have since covered the listed actions.)
<!-- FRONT:END -->
