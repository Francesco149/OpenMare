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

### Phase 0 — foundation (in progress)
- ✅ IDA 9.4 headless export (`tools/ida/ida.py`): p3 7812 fns, sgl 2672, archiver/aim/vto,
  gogddraw; 0 decompile failures. Replaces Ghidra as the reading source.
- ✅ rhost boots retail hidden (fixed module slots, sandboxed GOG wrapper, virtual clock, fibers,
  fake Miles, scripted input, overlay): `det rh-boot` / `det rh-newgame` PASS (1 semantic hash).
- ✅ First hybrid proof: `econ_price_sell` / `econ_price_buy` — shadow 72,919 + 5,213 calls,
  0 divergences (after the x87 float32 fix, quirk #103); `corpus --check --hybrid` PASS.
- ☐ **★ NEXT: grow the corpus by chaining** — `record NEXT --from rh-trade-1` (Human queue): a
  ship voyage, a load-game, another town's market. Saves/P2.CFG chain automatically (rhost README
  §Saves); scripted traces for menus.
- ☐ Re-verify the port's earlier "1:1" claims under rhost shadow: ✅ trade_op ship sell/buy
  (`rh_views.c` marshals the port's structs); next ships (the per-tick walk), econ_tick, mtrack,
  worldsave. The convoy / office trade ops (`0x539300`, `0x53d2b0` / `0x53d3c0`) need a scenario
  that reaches them.
- ✅ gnu11 audit (`docs/findings/x87-float-semantics.md`): port builds `-std=gnu11`; `src/x87.h`;
  favour decay + the 4 cargo folds rewritten retail-exact, oracle-verified 5×1M, 0 mismatches
  (2 were port bugs under either flag).
- ☐ Convert + verify the 4 remaining flag-dependent float functions (`x87-affected-functions.tsv`:
  ship_launch, worldcam ×2, worldsave_ships_read) — oracle or hook each.
- ☐ Port-side determinism (port↔retail by frame number) + `portshots` (retail | port at the
  same frame). Includes setting retail's x87 CW 0x027F in the port (it runs at mingw's default
  today) and checking it after the D3D device is created.
- ☐ `ship_t` (`src/ships.h`) is not a byte mirror (no `+0x4c` member, gaps at `+0x124..+0x12b`,
  `+0x157..`): its offset COMMENTS are retail's (`rh_views.c` maps by them; the trade shadow + the
  reweigh oracle confirm every field they touch). Make it a mirror when the deserializer needs one.
- ☐ Wine target (headless logic oracle on maximus), like the siblings.

### Human queue
1. Record a chained play from your save: `python3 tools/rhost/rhost.py record rh-voyage-1 --from rh-trade-1`
   (the window opens top-centre as before; your Kam saves + options are already on its disk). Load
   `test-early`, send a ship to another town and trade there (or anything you like), then Alt+F4 /
   Pause. Then `rhost.py det rh-voyage-1 -n 3` must PASS (it now also compares the saves).
2. Glance at a hidden-run shot: `rhost.py run rh-newgame --shot-at 1999` → the PNG in the run dir
   should look like your game (Luebeck, HUD, minimap, evening light).
<!-- FRONT:END -->
