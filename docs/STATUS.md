# OpenMare — status at a glance

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py` (the pre-commit hook runs it). Do not edit.

**Emitted: 7101 of 7131 engine functions. Clean in shadow: 2453 (34.1 % of the code bytes), diverged: 142. Clean under replace: 0. Passing in the emulator: 6469 (66.6 %).**

## The generated port (`Patrician3.exe`, engine = below 0x630000)

Emitted and checked are different numbers. Shadow: the port is compared with retail call by call. Replace: it runs instead
of retail and the scenario ends like retail. Emulator: it matches retail's machine code on made-up states.

| | functions | code bytes | of the bytes |
|---|---:|---:|---:|
| engine functions | 7131 | 2,267,746 | 100.0 % |
| emitted as C | 7101 | 2,238,609 | 98.7 % |
| held back: retail's code runs | 26 | 28,543 | 1.3 % |
| no syntax tree from the decompiler | 4 | 594 | 0.0 % |
| reached by the corpus (retail coverage) | 4428 | 1,875,926 | 82.7 % |
| compared with retail in shadow | 2595 | 953,359 | 42.0 % |
| … clean | 2453 | 773,197 | 34.1 % |
| … diverged | 142 | 180,162 | 7.9 % |
| reached in shadow, never compared | 466 | 229,000 | 10.1 % |
| clean under replace | 0 | 0 | 0.0 % |
| passes in the emulator (lockstep) | 6469 | 1,510,153 | 66.6 % |
| mismatches in the emulator | 251 | 281,999 | 12.4 % |
| unsupported by the emulator | 244 | 203,237 | 9.0 % |
| named in kb/ | 5758 | 2,047,890 | 90.3 % |
| with a doc line | 5758 | 2,047,890 | 90.3 % |
| `this` typed | 1905 | 782,350 | 34.5 % |

Coverage did not trap 848 of these functions (they are newer than its list): they count as not reached.

A verdict counts only for the C that exists now. Left out because the C changed since: shadow 0, replace 0, emulator 137.

No passing `corpus --check --port replace:all` batch is on record yet.

| other code (not in the numbers above) | functions | code bytes |
|---|---:|---:|
| static MFC / STL / CRT tail of the exe (from 0x630000) | 1605 | 175,189 |
| ddraw_Dll.dll (SGL renderer) | 2901 | 343,178 |
| Archiver.dll | 904 | 80,926 |
| AIM.dll | 455 | 87,385 |
| Vto.dll | 729 | 68,727 |

Hand-written modules in `src/`: 456 engine functions referenced (406 in a module with a host test):
hand-written, verified where `rhost.py` has a hook, superseded function by function.

## Current front

**Methodology:** in-process retail host (**rhost**), adopted 2026-10-23
(`docs/audits/2026-10-23-rhost-methodology.md`; sibling-proven in openrecet / OpenSummoners /
DioramaEngine). Retail Patrician 3 runs inside `rhost.exe` on the Windows box, hidden,
deterministic; port functions are verified against it on identical state.

**State** (2026-12-22; narrative: `PROGRESS.md`): the plan of record is **`docs/plans/mass-port.md`**: the whole engine as C, emitted from the
decompiler's syntax tree (`tools/port/emit.py`) with names, types and comments from `kb/`, verified in rhost and in an emulator, then a standalone.
7,101 functions compile and link into rhost (0x401000..0x630000), typed. Shadow over 12 scenarios: 2,174 functions compared with retail 125,027 times, 2,021 clean, 153 diverged. The MFC / CRT tail and the game DLLs also emit and compile (not run yet). The corpus
(94 scenarios, `corpus --check --hybrid` 94/94 on Windows 2026-12-22) reaches functions holding 84.7 % of the engine's code bytes; ~120 KB of the rest looks dead (`docs/game/coverage-matrix.md`).

## ★ NEXT
`docs/plans/mass-port.md` "Order", step 3: the 153 diverging functions to 0 (`tools/port/ports_report.py`), the shadow over all 94 scenarios, then
`corpus --check --port replace:all`; fix causes in the emitter or `kb/`, not in the generated files.

## Open, ranked
1. **Play** (`docs/plans/campaigns.md`): long chained games and sweeps by agents, so that the corpus reaches the code.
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
0. **Decide: may the generated C (`src/p3/*.c`, 11 MB, made by `emit.py` from the decompiler's tree + `kb/`) be committed?** "Never commit decompiled output"
   is this repo's legal line; OpenSummoners commits its converted code. Until you say so it is gitignored and regenerated locally.
   Also yours: `RHOST_SSHD_MAX` (12) refuses at five parallel ssh sessions although none is orphaned; 20 would let more agents play at once.
1. The next chained play: `python3 tools/rhost/rhost.py record rh-route-1 --from rh-voyage-1` (the window
   opens top-centre as before; your Kam saves + options are on its disk). Any of, most valuable first:
   give a ship an automatic trade route and let it run a leg; move goods ship ↔ Kontor; trade with a
   convoy; buy weapons / outfit a ship; try to buy more than you can pay for; let the date pass a
   month. Alt+F4 / Pause. Then `rhost.py det rh-route-1 -n 3` must PASS (it also compares the saves).
   (Not recorded yet; agent scenarios have since covered the listed actions.)

## Where to read next

- [`plans/mass-port.md`](plans/mass-port.md) — the plan of record.
- [`AGENT-WORKFLOW.md`](AGENT-WORKFLOW.md) — the porting loop.
- [`port-ledger.md`](port-ledger.md) — these numbers by module, the diverging and held-back functions.
- [`PROGRESS.md`](PROGRESS.md) — dated narrative, newest at the top.
- [`findings/INDEX.md`](findings/INDEX.md) — subsystem writeups; [`game/README.md`](game/README.md) — the game itself.
