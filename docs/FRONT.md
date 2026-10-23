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
- ☐ **★ NEXT: grow the corpus** — human recordings (`rhost.py record NAME`, Human queue) of the
  trading loop, a ship voyage, a save/load; scripted traces for menus.
- ☐ Save-file scenarios: `{"savefile": ...}` staging into `<run>\save\` works; record a save and
  chain scenarios from it (openrecet's `record --from`).
- ☐ Re-verify the port's earlier "1:1" claims under rhost shadow (ships, econ_tick, mtrack,
  trade_op, worldsave): one hook row each in `tools/rhost/rh_hooks.c`.
- ✅ gnu11 audit (`docs/findings/x87-float-semantics.md`): port builds `-std=gnu11`; `src/x87.h`;
  favour decay + the 4 cargo folds rewritten retail-exact, oracle-verified 5×1M, 0 mismatches
  (2 were port bugs under either flag).
- ☐ Convert + verify the 6 remaining flag-dependent float functions (`x87-affected-functions.tsv`:
  ship_reweigh, ship_launch, book_favour, worldcam ×2, worldsave_ships_read) — oracle or hook each.
- ☐ Port-side determinism (port↔retail by frame number) + `portshots` (retail | port at the
  same frame). Includes setting retail's x87 CW 0x027F in the port (it runs at mingw's default
  today) and checking it after the D3D device is created.
- ☐ `ship_t` (`src/ships.h`) has no `+0x4c` member: everything from `target` sits 4 bytes below its
  documented/retail offset. Add the field (make it a byte mirror) or fix the comments.
- ☐ Wine target (headless logic oracle on maximus), like the siblings.

### Human queue
1. Record a first real play: `python3 tools/rhost/rhost.py record rh-trade-1` (the first attempt's
   crash on clicking the church is fixed — quirk #105, kept as `rh-campaign-church`; a window appears
   at the top centre of the Windows desktop, taskbar button flashing; click into it once, then
   play: new game → open the market → buy/sell → Alt+F4 or Pause to stop; Ctrl-C aborts). Then
   `rhost.py det rh-trade-1 -n 3` must PASS.
2. Glance at a hidden-run shot: `rhost.py run rh-newgame --shot-at 1999` → the PNG in the run dir
   should look like your game (Luebeck, HUD, minimap, evening light).
<!-- FRONT:END -->
