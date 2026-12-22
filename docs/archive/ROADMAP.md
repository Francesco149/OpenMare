> **Archived 2026-12-22** (May 2026 approach: function by function). The plan is `../plans/mass-port.md`; the map by address is `../../kb/modules.tsv`.

# OpenMare — porting roadmap (next milestones + subsystem map)

> Hand-maintained. The mechanical "what's reachable from ported code" frontier
> lives in `port-frontier.md` (removed 2026-12-22) (derived from the call graph);
> this file adds the *semantic* layer the call graph can't give: the
> user-facing milestone order, a map of which subsystem lives where in
> `Patrician3.exe`, and per-milestone port-readiness cards.
>
> The subsystem map + cards below were **seeded by the
> `openmare-subsystem-survey` workflow** (2026-05-29; 23 read-only Explore
> agents — 15 mapping address bands, 8 scouting the forward path). Findings are
> **decompile-grade**: strong leads, but verify exact offsets/strides at the
> byte level before a port depends on them. Re-run that survey, or
> `gen_frontier.py`, to refresh. Quirks the survey found are in
> [`findings/engine-quirks.md`](../findings/engine-quirks.md) #8–#21.

> **2026-10-23 — verification changed.** Milestones and ports are now verified against retail
> running inside our process (rhost, `docs/audits/2026-10-23-rhost-methodology.md`): shadow /
> replace hooks on identical state + the scenario corpus, not Frida frame diffs. Rows below
> marked done/1:1 under the old harness stay **unverified** until a rhost hook or scenario
> covers them; the open work is in [`FRONT.md`](../FRONT.md).

## Milestone order (user-facing, from PLAN §5)

The port advances along the path a player walks, because each milestone is a
visually-verifiable checkpoint against retail (the harness diffs frames).

| # | milestone | state | notes |
|---|-----------|-------|-------|
| 0 | Title screen renders | ✅ done | 3 C2DAnimation draws (BG + cursor + text-cursor); see `findings/sgl-renderer.md`, PROGRESS 2026-05-25/26 |
| 0b | True 800×600 windowed mode | ✅ done | Root cause = the **GOG `ddraw.dll` wrapper** (not the SGL DLL) forced borderless desktop window + desktop swapchain. Fixed in-process by `src/winhook.c` (IAT/vtable hook of the wrapper's window + D3D9 device-creation calls → 800×600); user-confirmed 1:1. Windowed default; `--fullscreen` skips it. See `findings/gog-ddraw-wrapper.md`. |
| 1 | Title → main menu → settings → exit | 🔲 **next** | scene index `CMainFrame+0x214`; card below. `moderate` |
| 2 | Campaign init: load a save, render the scrollmap | 🔲 | save loader + game-world populate + map render. `moderate`+ (binary save format still TBD) |
| 3 | Game-world tick (`TICKS_PER_DAY=256` sim clock) | 🔲 | core ported pm78, epoch resolved + wired live pm79 (`src/worldtick.{c,h}`, host-tested + confirmed running against the port's own build) — structs, real-time accumulator, catch-up loop all ticking once per frame from `main.c`'s Start→INGAME transition; per-tick callees (`worldtick_hooks_t`) still need RE one at a time before the tick is visible, not just running (`findings/game-world-tick.md`) |
| 4 | Town interior screens (tavern, shipyard, …) | 🔲 | town/city screens cluster at `0x5e****` |
| 5 | Ship handling + trade routes | 🔲 | `.rou` documented in p3modding; trade-route UI at `0x41****` |
| 6 | Sea battles | 🔲 | sea-battle system at `0x60****`; math documented in p3modding |
| 7 | Multiplayer synchronization | 🔲 | operation-sync model documented in p3modding |

## Subsystem map — `Patrician3.exe` (engine-proper, below `0x630000`)

Where each subsystem lives, by address band. Representative VAs are entry/driver
functions, not exhaustive. **The forward path is non-contiguous**: the menu/UI
shell is scattered across `0x40****`–`0x4a****`, the bootstrap + main loop sit
at `0x4b****`–`0x4c****`, and the *simulation* (the bulk of the eventual port)
is the large contiguous block `0x4e****`–`0x62****`.

| band | dominant subsystems | representative VAs |
|------|---------------------|--------------------|
| `0x401000` | low-level class/vtable ctors+dtors; **arc_\* CPR file-IO wrappers**; display-adapter enumeration + HW gate (registry `SOFTWARE\Ascaron\Patrizier 3`); per-screen UI composition renderers | `0x402760` (arc file ctor), `0x402e00` (adapter enum), `0x403720`/`0x404b50`/`0x406d50` (screen renderers) |
| `0x410000` | **City/warehouse goods UI**, ship cargo UI, trade-route/convoy UI, town population UI, letters/logbook, Kontor UI, dialog/string formatting | `0x4115d0` (city goods), `0x415700` (routes), `0x416040` (population), `0x41d9b0` (Kontor) |
| `0x420000` | `CGameScreen` (12 embedded scene objects); dialog render/dispatch; **game init/subsystem setup** (`FUN_0042ecc0` MFC-widget/cache init); shutdown | `0x422fc0` (CGameScreen), `0x42ecc0` (game init), `0x427960` (cleanup) |
| `0x430000` | game-screen setup; **frame-and-game-logic**; **game-state save/load**; asset/resource lookup; animation updates; **title→menu event dispatch** | `0x43d030` (title event loop), `0x4335b0`/`0x436ad0` (save/load), `0x43a2a0` (frame logic) |
| `0x440000` | menu/UI framework; **AIL-based audio system**; entity/NPC simulation; pathfinding/navmesh | `0x441e10` (audio init), `0x444800`/`0x44c3b0` (NPC sim), `0x445010` (pathfinding) |
| `0x450000` | ship-convoy dialog; port/harbor render+validation; Miles sample mgmt; object state-machine/scripting eval; 2D viewport + dirty-rect; NPC dialogue; vertex/poly lists | `0x458050` (scripting eval), `0x453e30` (viewport), `0x45a470` (audio) |
| `0x460000` | **CWinApp init / CMainFrame bootstrap**; UI/dialog text render+layout; event/input message handling; CPR texture init; 2D sprite/bitmap render+clip; string-pool allocator | `0x463240` (InitInstance), `0x462520` (text fmt), `0x460d10` (scrollbar), `0x464530` (string pool) |
| `0x480000` | UI layer render dispatcher + scene composition; character/unit sprite anim; crew/fleet inventory overlay; game-state bootstrap; trade-route viz | `0x48dd70` (UI dispatcher), `0x490f80` (unit anim), `0x489b80` (bootstrap) |
| `0x4a0000` | main UI screen dispatcher + world-view render (27-state switch); **archive/resource loading**; UI component lifecycle; town economic display; SGL thunk wrappers | `0x4a5dd0` (screen dispatch), `0x4ae030` (archive), `0x4b0120` (SGL thunks) |
| `0x4b0000` | **main loop + frame limiter**; SGL renderer init + thunks; audio init; **config/settings parse (gl.cfg, P2.cfg)**; scene-graph dispatch; input/frame-time | `0x4b8a40` (main loop), `0x4bd180` (limiter), `0x4bc010` (cfg), `0x4bc880` (archive loader) |
| `0x4c0000` | window init + input capture; SFX/voice audio; **vector/matrix math** (rotations); script/config parse + UI init; **game sim/economy** (cargo/production/trade); memory/list utils | `0x4c0a20` (window init), `0x4c1f60` (vec math), `0x4d3b40` (economy) |
| `0x4e0000` | **trade-contract bytecode VM**; per-town economic sim (prices/supply/demand); character/merchant mgmt; ship/fleet movement; port/city state | `0x4ecf64` (contract VM), `0x4e2144` (town econ), `0x4e4984` (day-boundary/ice-season consumer, NOT the dispatcher — corrected pm75, see below), `0x4e9564` (ship move) |
| `0x510000` | settlement/city data mgmt; trade goods + caravan logistics; caravan/merchant pathfinding; settlement economics; message/event queue; diplomacy; building/infra; naval ops | `0x51d870` (sim step), `0x520840` (goods), `0x51f3a0` (caravan path), `0x51a070` (diplomacy) |
| `0x560000` | NPC/entity AI state machine; **hex-grid pathfinding + LOS + terrain**; 2D anim sprite system; map/terrain tile gen+render; NPC melee; rect/bbox math | `0x560970` (NPC AI), `0x58b740` (hex pathfind), `0x595ca0` (map render), `0x579380` (melee) |
| `0x5c0000` | scene-graph/screen lifecycle; **game-mechanics engine** (auctions/trades/warehouses/contracts); town-mgmt screens (alderman/goods/construction/welfare); ship/maritime UI; **sea-battle/naval combat**; merchant/NPC mgmt; commodity/inventory | `0x5c3dd0` (mechanics), `0x5e6190` (town screens), `0x60c1c9` (sea battle), `0x5c9a60` (commodities) |

> `0x630000`+ is the CRT / MSVCP60 STL / MFC42 boilerplate tail — linked by
> the drop-in, not ported (see `STATUS.md`).

## Next-chip triage

Mechanical leaves reachable from ported code are in `port-frontier.md` (15
leaves today; the touched set is still small because `src/` is a thin shell).
The **semantic** next move is milestone 1 (title→menu) — it's reachable, fully
scouted, and the first new visible frame. After that, milestone 0b (windowed
mode) unblocks clean side-by-side diffing for everything downstream.

For raw leaf ports while between milestones, `0x4bae80` (53 B, 2 ported
callers) and the `0x464***` string-pool/cache-init helpers are the cheapest
real wins; everything else in the leaf list is a 1-caller helper.

## Per-milestone port-readiness cards

> Each card: best entry VA, key functions, load-bearing globals, dependencies,
> difficulty, gotchas, quirks. Seeded by the milestone scouts (2026-05-29).

### M1 — Main-menu interactivity (hover highlight + Exit) `[moderate]` ← NEXT

> **Re-scoped 2026-05-29 after empirical RE** — see `findings/main-menu.md`.
> The menu is already *visible* (baked into `Hauptmenu.jpg`); M1 is making it
> *interactive*. The old card pointed at `FUN_0043d030` as the "title
> dispatcher" — **that was wrong** (it's an in-game convoy/screen-tab handler;
> `scene[0]`/`scene[1]` are the cursor layers, not title/menu scenes).

- **What it is (RE'd, empirical):** the main menu draws only BG
  (`Hauptmenu.jpg`, ext instance `0x6cc5d0`) + feather/text cursors — which
  the drop-in already renders. Hover fades an item's text to gold via a
  **bitmap overlay** blit (not text). Two purpose-built assets:
  - `images/Options/hmenu_colormap.bmp` — 800×600 palettized **hit-test
    mask**: `colormap[y][x]` = item 0–7, or 255 = none (pixel-perfect; the
    item rects overlap in y, so a bbox test is wrong).
  - `images/Options/p_hmenu01.bmp` — 251×624 magenta-keyed **gold-overlay
    atlas**; per-item `(src_y, w, h, dst_x, dst_y)` table in the finding.
- **Exit (item 7) just quits**, no dialog (user-confirmed). No globe on the
  main menu (`Kugel_*` is a sub-menu asset).
- **Port plan:** load the colormap (CPU hit-test) + the atlas (magenta-keyed
  texture); per frame `item = colormap[my][mx]`, animate a per-item fade
  alpha, blit the hovered item's atlas region with `SetConstantColor(alpha)`;
  `WM_LBUTTONDOWN` over item 7 → `PostQuitMessage`. Full table + step list in
  `findings/main-menu.md` §"Port plan".
- **Validated:** colormap hit-test against the recorded hover trace
  (`tests/traces/mainmenu_hover_exit.jsonl`) recovers the exact item order.
- **Click handler RESOLVED (pm11):** the real chain is `OnLButtonDown
  FUN_004c0c20` → forwarder `FUN_004b9320` → active-screen `subobj->vtable[0x13c]`
  = `FUN_004b5d60` (base-CView container OnLButtonDown). The menu's input subobj
  is the **static** object at `0x6cc434` (vtable `0x66ccf8`); all the `0x6cc***`
  click globals are its fields. `FUN_0043d030` is **confirmed NOT** the menu
  driver (call-trace: 0 hits across the whole menu lifecycle). Full writeup +
  the corrected `main-menu-scene-state.md`: `findings/main-menu.md` §"Click
  dispatch — the real chain (pm11)".
- **Per-item dispatch RESOLVED (pm12):** the child-control hypothesis was
  **wrong** — the menu has **zero children** (`subobj+0x94` array is empty at
  runtime). The colormap hit-test is the menu's *own* `vtable[0x18]`
  (`FUN_0042f9b0`: `item = colormap[y*stride+x]`, sets activate latch `+0x2b4`);
  the item→sub-screen switch is its *own* `vtable[0x12c]` (`FUN_0042f4f0`, jump
  table `0x42f960`) → scene-push `FUN_004b90e0(controller, sceneId)`. Full
  item→(controller,sceneId) table + scene push/pop primitives:
  `findings/main-menu.md` §"Click → sub-screen dispatch (pm12)". The port's
  `menu_on_click` now carries the wiring map (`MENU_TARGET[8]`).
- **Remaining for full M1 interactivity:** the items' **target sub-screens**
  themselves aren't ported (new-game/city-select/load/options/credits) — those
  are M2+ scopes. Only Exit (item 7) is wired through to behaviour; items 0–6
  are mapped-but-stubbed pending their screens.

### M0b — True 800×600 windowed mode `[✅ DONE — src/winhook.c]`

- **Complete (2026-05-29, user-confirmed 1:1 in-process, no Frida).** The
  override is built into the drop-in: `src/winhook.c`
  (`winhook_install_ddraw_windowed`), called from `main.c` SGL bring-up.
- **Solved at the recipe level (2026-05-29, user-confirmed 1:1).** Root
  cause is the **GOG `ddraw.dll` wrapper** (NOT the SGL DLL): it forces the
  game window to a borderless desktop WS_POPUP (gated on
  `GetClassNameA != "VideoRenderer"`) and creates a desktop-size D3D9
  swapchain. Full RE + lever map: `findings/gog-ddraw-wrapper.md`.
- **Working recipe** (`tools/analyze/force_windowed.py`): override the
  wrapper's `SetWindowLongA`/`SetWindowPos` (→ WS_CAPTION + 800×600) **and**
  `IDirect3D9::CreateDevice`/`Reset` present-params (→ 800×600 backbuffer;
  Windowed was already 1).
- **Remaining:** port the override into `src/` as an in-process inline/IAT
  hook (the wrapper issues the calls, so not a simple proxy DLL).

### M2 — Save-file load → scrollmap render `[moderate, partial]`

- **Binary deserializer — RESOLVED (2026-06-02).** Located via the new
  `--arc-file-trace` probe + static cross-check; full map in
  [`findings/save-load.md`](../findings/save-load.md). The world loads as a burst
  of binary CPR members (frames 336–337, just before `INGAME`), each read via a
  `CArcFile` over `Archiver.dll` (`FUN_004027{40,60,80,a0,860}`):
  - `iso\towns/N.town` (231 KB terrain grid: `u16 tag, i32 W, i32 H`, 2× W·H
    4-byte tile layers, origin trailer) ← `FUN_0058e8c0` ← `FUN_0058eb30`.
    **PORTED 2026-06-02** (`src/town.c`/`town.h`, host-tested vs real `0.town`
    128×226 — `tests/test_town.c`). Confirmed: tag `0x0100`, trailer
    `{67, 74, 0, 0}`. See [`findings/save-load.md`](../findings/save-load.md).
  - `iso\towns/N.spawn` (flat spawn-point buckets) / `N.nodes` (nested
    path-graph adjacency) ← `FUN_0058eb30`. **PORTED 2026-06-02**
    (`src/townrec.c`/`.h`, `spawn_parse`/`nodes_parse`, host-tested vs real
    `0.spawn` 528 B / `0.nodes` 2704 B — `tests/test_townrec.c`). Both formats
    confirmed byte-for-byte; the pm13 doc that swapped them is corrected.
  - `NavData\{nav_matrix,matrix_int,nav_vec}.dat` (sea-nav grids) ← `FUN_00444d30`.
    **PORTED 2026-06-02** (`src/navmap.c`/`.h`, three pure parsers +
    `navmap_load`, host-tested vs real `0.*` navdata 640×472 / N=350 —
    `tests/test_navmap.c`). matrix_int is the per-cell-read outlier (quirk #33,
    #37); INI-keyed path build (`FUN_004be060`) stays with the integration.
  - `iso/towns/stadtplatzNN.tow` ×24 ← `FUN_004f9b40` (decode `FUN_004f9770`).
    **PORTED 2026-06-02** (`src/tow.c`/`.h`, version-gated `tow_square_parse`,
    host-tested vs real `stadtplatz00.tow` 128×226 — `tests/test_tow.c`); the
    shared four-version record ladder, quirk #38. CArcFile read + index→0
    fall-back stay with the integration. `missions_addon/*.p2m` ×66 ←
    `FUN_005116f0`; `iso\let|lcr\*` sprites ← `FUN_00589360` (generic).
  - **Orchestrators (static-verified):** `FUN_00498760` (new game) and
    `FUN_004335b0` (load save) both drive the same readers.
- **Entry (metadata):** `FUN_00636dd0` reads the `SaveGame=` INI name; campaign
  *list* screen `FUN_00430020` is INI-only (not the world loader).
- **Globals:** `DAT_006de4a0` (packed game time — quirk #16), `DAT_006de4b0`
  (town count), `DAT_006de508` (towns array, stride `0x9f8`), `DAT_006dd7a4`
  (town detail, stride `0x180`).
- **Integration data half — DONE (2026-06-02 pm20).** `src/worldload.{c,h}` +
  the `--load-town N` dev flag feed the ported decoders **live** through the
  CPR container (`arc_read_member`): town 0 reads+decodes to 128×226 / spawn
  [17,15,1,10,18] / nodes [24,3,3,1,29] / navmap 640×472 N=350 / .tow 128×226 —
  all matching the host-test ground truth. Confirmed `archiver.dll` normalizes
  member-name separator + case (forward-slash names resolve the backslash-
  stored index). The `world_t` is kept in `main.c`'s `g_world` for the render.
- **Engine-state camera tail — PURE MATH DONE (2026-06-02 pm21).**
  `src/worldcam.{c,h}` ports the pure half of `FUN_0058eb30`'s tail + the pure
  core of the scroll setter `FUN_00590ae0`: the town-index remap
  (`DAT_006de4e0`, fallback quirk #39), the visible-tile span (quirk #40), the
  initial scroll origin from the `.town` centre, the clamp + even-row snap, and
  the map extents `+0xc31c/+0xc320`. Host-tested (`tests/test_worldcam.c`, 30
  checks). Takes the viewport geometry as a `worldcam_viewport_t` the caller
  fills. See the camera-tail section in `findings/save-load.md`.
- **Scrollmap-screen bring-up MAPPED (2026-06-02 pm22).** The render's true
  entry is `FUN_0058a4f0` (switch-to-town orchestrator), not a bare
  `worldcam_place`+blit; reset/init is `FUN_00587530` (zeroes the viewport
  fields); centre-on-tile = `FUN_00593a70`, visible-rows = `FUN_00593b70`
  (independently confirms quirk #40), arrow-scroll = `FUN_0058e440`. The six
  viewport fields (`+0x2c/30/4d0/4d4/510/514`) start zeroed and must be read
  **live** off the object (client rect + `scrollmaps.ini` tile geometry).
  Camera centre is `DAT_006de508[town]+0x800` (global town record), not the
  `.town` trailer. Full blueprint in the bring-up subsection of
  `findings/save-load.md`.
- **Scrollmap terrain render — LIVE + framing VERIFIED (2026-06-03 pm26/pm27).**
  `src/worldrender.{c,h}` (behind `--render-town`) renders real `0.town`
  terrain+vegetation through the SGL DLL. The render resolution is config-driven
  (`gl.cfg Size`, default **1280×1024**); framing drives off retail's live
  ground truth — viewport (0,42,996,982), scroll (row 48, col 59). **User
  confirmed the terrain layout/framing is 1:1** (`findings/verified-parity.md`).
  Buildings/ships/NPCs (sim objects, not in the `.town`) and the in-game UI
  frame are still absent.
- **In-game UI frame chrome — DONE (2026-06-03 pm28).** The static
  `GAMESCREEN0` frame (`scripts/screenGame.ini`) renders in `--render-town`:
  42px top bar (`HauptscreenA1280`+`B800`) + right 284px panel bars
  (`C800`/`D800`) + the ship-relief (`E1280`), positions template-confirmed vs
  retail (`E1280` meanAbs 0.00); terrain is now clipped to the map viewport so
  it no longer bleeds into the chrome. User-confirmed placement
  (`findings/verified-parity.md`). See
  [`findings/ingame-ui-frame.md`](../findings/ingame-ui-frame.md) + quirk #44.
- **Next (in-game, smaller → larger):**
  > ✅ **Re-audited pm74 (2026-07-01), staleness warning resolved.** The
  > pm73 warning below asked for a full re-check of the sim-object render
  > layer against pm44-73 before trusting this card. Done: rebuilt HEAD,
  > confirmed the host suite is 837/837 (incl. `test_worldsim_obj` 154/154),
  > and pulled a fresh native-studio still (`ingame-pm70`, captured just after
  > the pm70 565 fix — no rendering-relevant `src/` commit since) for a direct
  > visual check. **Buildings, creatures/NPCs, market stalls, ground shadows,
  > the city wall/gate, and the terrain all render correctly together** at
  > 888 color depth — the pm58-66 sim-object work is healthy post-565-fix, not
  > stale. One false alarm surfaced and was root-caused, **not** a regression:
  > the tool-button row / coin / hourglass / detail-square shadow appeared
  > missing in the studio still, but that's a capture-tooling blind spot
  > (`sgl_blit_alpha` resolves the wrong DLL base under the capture proxy) —
  > full root-cause in
  > [`native-trace-studio-capture.md`](../findings/native-trace-studio-capture.md)
  > §"sgl_blit_alpha is fully BLIND under port capture"; the pm40-46
  > human confirmations of those widgets stand. **What the sim-object layer
  > actually is** (worth restating since older prose undersold it as
  > "far larger, not started" — see the corrected bullet 3 below): a
  > **baked-snapshot replay** of one retail town-load capture
  > (`src/worldsim_snapshot.c` + `worldsim_snapshot_data.h`, 846 entries),
  > scroll-driven by the same camera as the terrain (pm65) — route 2 of
  > `findings/ingame-sim-objects.md`'s "Port plan", not the live sim (route 1,
  > = M3 below, still unstarted). Genuinely open, unchanged from pm66: only
  > viewport-visible objects are captured (panning off the town-0 view would
  > show gaps), and a minor veg-shadow/tree paint-order skew (low urgency,
  > visually fine). The below is the now-superseded pm73 warning, kept
  > verbatim for the session trail:
  > ⚠️ **Staleness warning (pm73, 2026-07-01):** this subsection's prose was
  > last meaningfully updated around pm39-43; PROGRESS.md has ~30 more
  > sessions on top of it (pm44-pm73) that fixed several items this section
  > still calls "deferred"/"remaining" below (confirmed while chasing an
  > unrelated water-tint lead — the discrepancy was found by accident, not a
  > systematic audit). The two corrections below are verified against
  > `findings/ingame-ui-frame.md` + actual `src/` code; the rest of this
  > subsection (sim-object render layer especially — `src/worldsim_snapshot.c`/
  > `creature.c` exist and `tests/test_worldsim_obj.c` passes 154/154, citing
  > pm64/pm65 building+creature work this card doesn't mention at all) has
  > **not** been re-verified and should not be trusted at face value. A full
  > re-audit against `PROGRESS.md`'s pm44-73 entries is warranted before
  > relying on this card for "what's left" — don't take "far larger" /
  > "Next" framings below as current without checking the dated log first.
  1. **Dynamic panel widgets** — the bands the static chrome leaves gray:
     minimap, tool-button row (`[BUTTON*]`/`AnimButton*`), the carved detail
     square, and the top-bar money/town/date text (`TopFontID`). The sub-views
     named in `[GAMESCREEN0]`. **Top-bar text + einwohner/kontor icons ported
     (pm43, 2026-06-10):** the font/text path RE'd live via the new
     `--text-trace` (FUN_004285c0 → FUN_004c1780 DrawString; SetTextMode =
     alignment; quirk #49 money odometer); band maxAbs 8 / 0 px>30 vs retail —
     see `findings/ingame-ui-frame.md` §top-bar text. **Minimap display path RE'd live (2026-06-03
     pm30); source = asset `iso\towns\<idx>.aim` confirmed (pm31):** build
     `FUN_0059ceb0` (stretch a 272×155 source → (grid_w*2+1)×grid_h
     = 257×226, LUT-recolor via `this+0xc4`); draw `FUN_0059c590` (composite →
     panel (1021,42), gray viewport box 61×91 @ (1139,90), 3×3 town markers from
     `DAT_006e2d50`, rectilinear projection). Geometry CONFIRMED visually.
     **Source hop CLOSED (pm31):** `grid[+0xc32c]` is the loaded asset
     `iso\towns\<idx>.aim` (272×155 RGB888; producer `FUN_0058f1b0`, seasonal
     `_Winter_<s>` variants), NOT a rasterizer — live-traced + byte-decoded.
     **CORRECTION (pm32): that build is only the LOADING PLACEHOLDER.** The
     `0.aim` stretch+LUT pipeline above was ported (`src/minimap.c`) and
     byte-verified == retail's build output (0.0 diff) — but it paints a blurry
     teal placeholder, not the in-game minimap.
     **MECHANISM RESOLVED (pm34, user-confirmed):** the minimap terrain is a
     **STATIC town-load build product** (`FUN_0059ceb0`), not a live per-frame
     render — built once at town-load, composited unchanged every frame after.
     **TERRAIN RENDERER FOUND (pm35):** within that build, the green terrain is
     painted by **`FUN_0059ca00`** — a **CPU per-grid-cell terrain colorizer**
     that Locks the display surface (`this+0x94`) and pokes an ARGB color per
     cell, keyed by the cell's terrain type (`objtable[cellval]->vtable[0x50]()`
     → ~106-case color switch; the `0x2a–0x69` range via `FUN_005303c0`'s
     `0x650`-stride record table). It reads the **two `.town` tile layers** the
     port already loads (`world.h this+0xc308[2]`). The `.aim` stretch (pm30/31,
     ported in `src/minimap.c`) is only a **detail overlay** composited between
     two colorize passes — NOT the terrain (this corrects pm34's ".aim blit-out
     palette" sub-claim; pm34's draw-census missed `FUN_0059ca00` because a CPU
     `Lock`+poke is not a draw export). The SGL-3D-render model (pm33) is
     **abandoned**. **✅ PORTED (pm36):** `FUN_0059ca00` is in `src/minimap.c` —
     the tile→type accessor `vtable[0x50]` resolved to the **`.let` param**
     (exposed as `worldrender_tile_type`), the color switch is transcribed, and
     the colorizer paints both `.town` layers into a flag-0 32-bit surface. The
     minimap now renders **structurally-1:1 green terrain** (roads/water/land/
     harbour line up with retail; port mean RGB `[75,120,66]` vs retail
     `[83,118,64]`). **✅ Carved wooden frame PORTED (pm37):** the `*RandKarte=
     59..62` border anims (TGA atlases `RahmenHoch`/`RahmenQuer`) now wrap the
     minimap (`src/minimap.c draw_frame`); opaque blit (additive-only alpha wall,
     quirk #22 — soft bevel rendered crisp). **Remaining (deferred):** the `.aim`
     detail overlay (its work→display blit needs a render context), the sim
     markers (need the live object list), and the viewport-box generalization
     (derive from live camera, not the hardcoded town-0 box). The same
     `--minimap-trace` log already captured the **button-row** (`0x551ffb`) +
     **detail-square** (`0x440c3e`) draw routines — the likely next widgets. See
     [`findings/ingame-minimap.md`](../findings/ingame-minimap.md) §pm36/pm37 +
     PROGRESS pm37. **(terrain + frame user-confirmed 2026-06-03.)**
     **✅ Carved DETAIL SQUARE PORTED (pm38):** the empty town-detail panel is a
     single opaque 260×247 blit of `images/sidemenu/HauptscreenE.bmp` @
     (panel+24,353), drawn once at town-load by `FUN_00440b20` (ret `0x440c3e`);
     replicated as `build_chrome` piece F in `src/worldrender.c` (meanAbs 5.09 vs
     retail). Whole panel composition now mapped — see
     `findings/ingame-ui-frame.md` §"Panel composition map". **(detail square
     user-confirmed 1:1 2026-06-04; top border deferred.)**
     **✅ TOOL-BUTTON ROW PORTED (pm39 RE, pm40 rendered, user-confirmed
     2026-06-04 — corrects this card, found stale pm73):** 6 alpha
     icon-glyphs from `images/menu01.tga` (`TEX16037`, 8 buttons × 4 states,
     32×32 cells) drawn once at town-load via the chrome channel `ret 0x4ad829`
     (NOT `0x551ffb` — that's the NPC-sprite path; pm38 guess corrected) at
     `dy=269`, `dx=panel+33+k·41` — L→R ShipList/Vorlauf/News/Build/LeaveTown/
     Options (Zoom + NextPlayer hidden in single-player). The SGL-internal
     source-alpha wall (quirk #22) was resolved at pm40 (`src/sgl_alpha.c`
     `sgl_blit_alpha`, a CPU lerp) and the toolbar now composites true
     source-alpha over the chrome-D wood. **The cursor and detail lip/shadow
     landed the same way (pm40/42)** — only the **minimap bevel** is still
     on the old opaque/additive technique, left as-is because it's already
     human-confirmed-1:1 and changing its blend mode needs a re-confirm, not
     a unilateral "fix" (`findings/ingame-ui-frame.md` §"Tool-button row",
     `findings/verified-parity.md`). **The top-bar money/date text + coin/
     hourglass buttons are also done** (pm43/45/46 — odometer + animated
     glint/clock, frame-parity-verified vs retail), so this is **not** a
     remaining panel gap either.
  2. ~~**32-bit texture path**~~ — **RESOLVED (pm70, corrects this card,
     found stale pm73):** the port-wide 565 was the 16-bit `back_buffer`
     DirectDraw surface the GOG wrapper handed the SGL in windowed mode, not
     a texture-format flag; fixed by passing `sgl_InitScreen fullscreen=1`
     (`findings/render-565-quantization.md`). Chrome and terrain are both
     888 now.
  3. Reconcile the scroll-row derivation 44↔48; coastline-cliff seasonal blit
     (param 26). ~~far larger — the sim-object render layer (buildings/ships/
     NPCs, not in the .town)~~ — **stale (corrected pm74): this shipped
     pm58-66** as a baked-snapshot replay (buildings/creatures/NPCs/shadows,
     scroll-driven, host-tested 154/154) and was re-confirmed rendering
     correctly post-565-fix this session — see the re-audit note above. What's
     still actually open in this area: only-viewport-visible capture (panning
     gap), the minor veg-shadow paint-order skew (pm66, low urgency), and the
     **live sim** driving these objects (M3 below — the baked snapshot is a
     frozen moment, not a ticking simulation; that's the real remaining
     "far larger" scope, not the render layer itself).
- Already ported 2026-06-02: the
  **CArcFile read plumbing** (`src/arc.c` — `arc_file`/`arc_read_member`, 7
  Archiver.dll exports), the **world-load core** (`src/world.c` —
  `world_load_town`: parsers + id-table scatter + id-4 flag array + overlay
  grid, host-tested vs the real town-0 triplet, `tests/test_world.c`), and the
  **navmap `.dat` readers** (`src/navmap.c` — `navmap_load`, host-tested vs the
  real navdata triplet, `tests/test_navmap.c`).
- **Quirks:** #16 (packed clock), #17 (silent read fail), #32 (FUZZY backtrace
  caveat), #33 (`.town` whole-file read + index-gated trailer), #34 (dead
  pre-zero + verbatim cell copy), #35 (`.spawn`/`.nodes` depth mismatch +
  id-4 all-1 flag array), #36 (CArcFile's phantom mode arg), #37 (navmap's
  6-in-8-byte cells + nav_vec's discarded header word), #38 (`.tow`'s
  four-version record ladder + soft-fail cursor on OOM).

### M3 — Game-world simulation tick `[hard→moderate, core ported pm78; SIMULATES loaded state pm111-112]`

- **The tick now SIMULATES loaded state (pm108-112), not just ticks the
  clock.** The save-load campaign (pm108-110, `save-game-format.md`) loads
  the full `.pat` main state, and `worldstate.{c,h}` maps it to the runtime
  views, so `--load-missav N` boots the drop-in from a shipped mission
  scenario. Two of the case-0 daily quartet's callees now run LIVE over that
  loaded state: the **economy** (`FUN_005315c0` + cluster → `src/econ_tick.c`,
  pm111 quirk #96 — office income → merchant turnover) and the **office-
  presence tracker** (`FUN_00535450`/`FUN_00535630` → `src/mtrack.c`, pm112
  quirk #97 — per-(merchant,town) days-absent counters + a 16-day town
  history). Plus `FUN_005310d0` (date, pm81). The only unported case-0 callee
  is `FUN_0054de90` (merchant news/logbook — black-box sub-callees). Both
  ports are host-tested over `missav\1.pat` (inert accumulators, no pixel to
  diff — the verification is the deterministic host suite). The every-tick
  callees (ships/`FUN_006281f0`/etc.) remain NULL hooks. Details below +
  `findings/game-world-tick.md`.

- **Core ported (pm78, 2026-07-01).** `src/worldtick.{c,h}`: `gameworld_t`/
  `static_operations_t` structs, `worldtick_accumulate()` (`FUN_00546620`
  verbatim — elapsed_ms→ticks_due, remainder carry, per-mode cap, one-day
  mode), `worldtick_advance()` (`FUN_00530e80` verbatim — the 8-way
  per-tick stagger, day/week boundaries, unconditional every-tick calls,
  per-entity loop, exit-time treasury clamp), and `worldtick_step()`
  (composes the two, calling the catch-up loop directly instead of
  replicating the generic Operation queue — see `findings/game-world-
  tick.md` §"Port plan" step 4). Host-tested, 72 checks
  (`tests/test_worldtick.c`), cross-checked against an independent Python
  transcription of the dispatch for the multi-tick counts. The dozen-plus
  per-tick callees are `worldtick_hooks_t` — NULL-able `FUN_<va>`-named
  hooks, not yet RE'd, one subsystem at a time from here. **Not yet wired
  into `main.c`'s live loop** — blocked on `GAME_WORLD.tick`'s absolute
  starting value/epoch (open question) and a `now_ms` source decision; see
  the findings doc's "Still open". A byte-level re-read while porting also
  found and corrected a documentation bug (the treasury clamp is
  success-path-only, not "either exit") and an unrelated "AUTO" heartbeat
  side-mechanism riding the same enqueue call, deliberately not ported —
  quirk #59.
- **Since pm78 (pm79-84, 2026-07-01): wired live, epoch resolved, the
  case-0 quartet is fully shaped — the "not yet wired" line above is
  STALE.** RESOLVED pm79: `GAME_WORLD.tick`'s epoch is the Single-Game
  settings dialog's STARTJAHR default (1345, quirk #60), and
  `worldtick_step()` now runs live once per frame from `main.c`'s
  Start→INGAME transition (confirmed against the port's own build —
  steady pacing, correct catch-up clamp, no drift). Since then:
  `FUN_0054de90` (quirk #61), `FUN_005315c0` (quirk #63), and
  `FUN_00535450` (quirk #64) all got their *shapes* identified — a daily
  per-merchant walk plus news-record queueing; a monthly-per-town +
  daily/weekly-per-office walk; a 40-town/16-day history plus an 8-slot
  merchant office-presence tracker — but none is port-ready (no
  merchant/town/office runtime data model exists yet). `FUN_005310d0`
  (quirk #62) is fully RE'd **and ported** — `gameworld_date_from_tick()`
  makes the in-game top-bar date genuinely live for the first time. With
  `FUN_00535450` shaped, **all four case-0 (once/day) callees now have a
  documented identity** — a complete sweep of that dispatch case. Quirk
  #63 also resolved `GAME_WORLD`'s remaining struct-layout ambiguity
  against `p3-lib` (`offices_count`/`town_count`/`towns`/`offices`, all
  exact offset/stride matches — `town_count` was previously the
  ambiguously-named `entity_count`), and quirk #64 cross-confirmed the
  `+0x74`/`+0x8` offices fields a second, independent way. **pm84**: the
  quartet's last loose end, `FUN_00535450`'s own `FUN_00535630` callee,
  is shaped too (quirk #65) — a proximity-decay + 15-ceiling saturation
  pass over the merchant-tracker buffer, closing pm83's "why 15, not 0"
  question and turning up a new, `p3-lib`-unconfirmed `GAME_WORLD+0x6c`
  inter-town byte matrix. Full session-by-session trail:
  `findings/game-world-tick.md`.
- **pm85, 2026-07-01: first callee shaped OUTSIDE case-0** (quirk #66) —
  `FUN_00633a90`, part of the every-tick unconditional block (not a
  day/week-gated case), runs once per town every tick. Turns out to be a
  tiny lifecycle wrapper (tick/keep-alive/free) around an optional
  per-town sub-object; the real work is one level down in `FUN_006281f0`
  (6713 bytes — by far the largest function this tick campaign has
  touched, deliberately deferred as its own future multi-session target).
  Also surfaced a second per-town array (fixed pointer at `0x6df270`,
  stride `0x1024`) distinct from `GAME_WORLD`'s own `towns`/`offices`,
  unconfirmed by `p3-lib`. Not ported — a second, independent missing
  data model (on top of the merchant/town/office one already blocking
  the case-0 quartet).
- **pm86, 2026-07-01: `FUN_006127c0` shaped** (quirk #67) — `p3-lib`
  independently hooks this exact call site ("Class11 tick"), but its own
  inferred name for the callee (`calculate_game_time_orig`) doesn't
  match the bytes: no calendar/clock logic anywhere in it. Byte-verified
  as two unrelated mechanisms — a countdown-timer-list GC (evict-in-
  place + whole-array free once fully drained) and a UI/mode-readiness
  gate through a fourth new fixed-address singleton, `DAT_006cbb10`
  (unidentified). Bonus: confirmed `FUN_00535740` (quirk #59) constructs
  a blank `Operation` record, cross-matched against `p3-lib`'s own
  `Operation::to_raw()` layout. Not ported.
- **Entry: RESOLVED (pm75, 2026-07-01).** `GAME_WORLD` @ `0x006DE4A0` is a
  fixed-address struct (not heap+vtable — that theory was a dead lead, see
  below). Its tick counter (`+0x14`) is advanced by a plain non-virtual
  `__thiscall`, `FUN_00530e80` (`this=GAME_WORLD`, target-tick + session-gate
  args), reached through exactly one call site: a generic per-"Operation"
  dispatcher `FUN_00546870` where "advance the tick" is operation type
  `0xC4`. Full dispatch table (`TICKS_PER_DAY=256`, `TICKS_PER_WEEK=1792`,
  five every-tick side calls including the community-cross-referenced
  "Class11 tick"), byte-level r2 disassembly, and a live retail capture
  confirming `GAME_WORLD+0x14` climbing +1 every ~55 engine frames from
  `INGAME` onward: `findings/game-world-tick.md`, quirk #57. **The
  real-time→tick conversion is ALSO resolved (pm76):** a fixed-timestep
  accumulator (`FUN_00546620`, `this=STATIC_OPERATIONS@0x6df2f0` — matches
  `p3-lib`'s `STATIC_OPERATIONS_ADDRESS`) self-enqueues the `0xC4` operation
  once per frame from elapsed real ms, with remainder carry + a per-speed
  clamped catch-up cap — quirk #58. Chained straight off the main loop
  (`FUN_00402390` → `FUN_00546870` → tail-jumps into the already-known
  main-loop child `0x4b6e80`). Still open: the exact `ms_per_tick`
  constants and which UI control sets the speed mode — see the findings
  doc's "Still open" section.
  ~~Entry: unknown. The `GAME_WORLD` object @ `0x006DE4A0` and its vtable do
  not appear in the static export (ctor is in code Ghidra didn't surface).
  The tick seems to fire through `vtable[0x14]` reached via a scene-
  transition chain (`FUN_004caad0 → FUN_004d2ed0`), not from the title main
  loop.~~ — **wrong, corrected above:** no vtable is involved anywhere in
  the chain; `FUN_004caad0`/`FUN_004d2ed0` are unrelated generic container
  helpers (~100+ callers each) that happened to be near a `DAT_006de4a0`
  read in one function, not causally connected.
- **Approach (superseded by the above):** ~~Frida — set `ECX = 0x006DE4A0`,
  hook the candidate dispatchers, and capture the tick entry + vtable
  live.~~ The whole `0x4e****`–`0x62****` simulation block hangs off the
  resolved entry above; next is porting `GAME_WORLD`/`STATIC_OPERATIONS` +
  the accumulator + catch-up loop (a straight port now, not research), then
  `FUN_00530e80`'s per-tick callees one at a time.
- **Quirks:** #3 (frame counter dual-bump — sim may depend on it), #16,
  #57, #58, #59, #60, #61, #62, #63, #64.

### M-input — Input subsystem `[moderate]` — **CRITICAL: not DirectInput**

- The engine does **not** use DirectInput. Input is pure Win32 message pump
  (`PeekMessageA`/`DispatchMessageA`) in `FUN_004b8a40`, routed through the MFC
  message map. `sgl_GetCursorData` is dead code (zero callers). A headless
  harness **must inject `WM_*` messages**, not synthesize `GetDeviceState`.
- Mouse globals `DAT_006dab50/48`; input-block gate at main-object `+0x229`.
  The MFC handlers are FLIRT-compiled-away — to map them, hook `DispatchMessageA`
  and log `(msg, wParam, lParam)`. Cross-ref `findings/input-trace.md`.

### M-audio — Miles Sound System `[moderate]`

- **Entry:** `FUN_00441e10` (AIL_startup + device init). Manager singleton
  `DAT_006cbdb8` (allocated in `InitInstance` via `FUN_004419a0`). Config from
  `scripts/sound.ini`. 38 `AIL_*` calls across 9 wrappers.
- **Quirks:** #14 (sample-rate fallback ladder), #15 (stream-slot ordering,
  delta position, percent→127 scaling).

### M-strings — Localization / strings.dat `[moderate]`

- Two-tier: CPR text files + hand-rolled INI parse. **Entry:** `FUN_004be1e0`
  (manual INI parser). City names `FUN_005125e0`; name-list index
  `FUN_005128d0`. Active CPR container `DAT_006dccc8`.
- **Quirks:** #13 (hand-rolled parser, shared 4 KB buffer, silent truncation).

### M-cpr — CPR archive loader internals `[moderate, mostly done]`

- **Entry:** `FUN_004bc880` (creates `arc_CreateContainerEx("sgl2d",1)`, loops
  `arc_AppendArchive`, stores handle in `DAT_006dccc8`). Iteration via
  `FUN_004aecd0` (`arc_GetFirstFileStart`/`GetNextFileName` + `PathMatchSpecA`).
  Already largely covered by `src/arc.c` + `findings/cpr-archives.md`.
- **Quirks:** #1 (4 KB-aligned index pages), #7 (German names), #19 (path
  separator inversion — add to `arc.c` if not present).
