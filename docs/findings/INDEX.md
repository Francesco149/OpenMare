# Findings index

Map of the per-subsystem RE writeups under `docs/findings/`. Each doc
captures the **why** behind a port: which Ghidra addresses cover which
behavior, calling conventions, globals touched, and the subtle behavior
the obvious port would miss. Findings are the *durable* output of a
session — they outlive the conversation context.

> New to the repo? Start at [`../STATUS.md`](../STATUS.md) for a
> 60-second orientation, then [`../PLAN.md`](../PLAN.md) for goal +
> phased roadmap, and [`../ROADMAP.md`](../ROADMAP.md) for the next
> milestones. This index is the map of the deep dives.

OpenMare reverse-engineers **two binaries**: `Patrician3.exe` (the game,
ImageBase 0x00400000) and `ddraw_Dll.dll` (the Ascaron *SGL* renderer DLL,
loaded at 0x05000000). Docs note which binary they cover.

## Bootstrap & main loop

| doc | covers |
|-----|--------|
| [winmain-and-bootstrap.md](winmain-and-bootstrap.md) | WinMain, MFC bootstrap (CWinApp/CMainFrame), main loop, frame limiter, CScreenList / C2DAnimation scene graph, texture-cache singleton |
| [main-menu.md](main-menu.md) | The main menu (M1) — empirical render spec (BG + 2 cursors, no widgets), `hmenu_colormap.bmp` pixel hit-test mask, `p_hmenu01.bmp` gold hover-overlay atlas + 8-item table; corrects the `scene[0]=title` / `FUN_0043d030=dispatcher` mis-IDs; replay-fidelity caveat |
| [menu-render-callgraph.md](menu-render-callgraph.md) | Call-graph-verified menu render path (parity-diff Phase 1) — the 18 retail per-frame menu fns the port doesn't call, with the `FUN_004b8a40` call tree; the next-port chip list behind the gold-snap/fade gap; **CView object model Inc-0 RE** (both vtables, data layout) |
| [main-menu-scene-state.md](main-menu-scene-state.md) | **Inc-3 RE** — `FUN_0043d030`, the menu hover/transition driver: 8-item per-item arrays (`+0x204` selection bitfield, bit 0x80 = selected), the two-view-per-item highlight model, `+0xcc` (`0x4b21a0`) visible-setter that drives the Inc-2 `+0xd4`/`+0x0c` hooks; **resolves the gold-fade source** (CPU view anim, not ddraw) |
| [subscreen-newgame.md](subscreen-newgame.md) | **First ported menu sub-screen** — Single Game (item 2, scene 3) = the new-game "Game settings" dialog. The menu→sub-screen seam in the port (`menu_set_scene_push` → `main_scene_push` → `SCREEN_SUBSCREEN_NEWGAME`, `src/subscreen.c`); the `images/Background/*.jpg` per-sub-screen backdrop family; backdrop `spieleinstellungen.jpg` ported + user-confirmed 1:1; the port now **replays** to SUBSCREEN (forced_state retired for the menu round-trip). Corrects pm12's scene-3=Stadtauswahl mis-attribution (that's a later city-map picker) |

## Graphics — the SGL renderer (`ddraw_Dll.dll`)

| doc | covers |
|-----|--------|
| [sgl-renderer.md](sgl-renderer.md) | SGL renderer + per-frame render path; the ported `sgl_*` surface; texture blend-mode byte `+0x37`; first-frame validation |
| [ingame-ui-frame.md](ingame-ui-frame.md) | **M2 in-game HUD frame** — the static `GAMESCREEN0` chrome (`scripts/screenGame.ini`): the 5 frame anims (top bar A+B, panel bars C/D, ship-relief E), their `textures.ini`→`Hauptscreen*.bmp` mapping, template-confirmed 1280 positions + the `(W−800)` right-anchor offset (quirk #44), the deferred dynamic widgets, and the global 16-bit/565 render-color gap (NOT chrome-specific). Port: `src/worldrender.c` `draw_chrome` + viewport clip |
| [ingame-minimap.md](ingame-minimap.md) | **M2 in-game minimap** (first dynamic panel widget) — survey: the panel's top widget is an **iso-flattened, downscaled `.town` terrain render** (CONFIRMED by offline shape-match, *not* north-up top-down) in a carved frame (karte-border anims 59–62), plus a viewport box. Sampled palette; the three dynamic panel bands (minimap/button-row/detail-square). Open: exact scale/crop/centering + color source → find the builder fn live. No `src/` yet |
| [ingame-sim-objects.md](ingame-sim-objects.md) | **M3 in-game SIM-OBJECT layer** — the buildings / city wall / warehouses / NPCs (the dominant remaining INGAME diff; absent in the port). Architecture cracked + confirmed live: a per-cell **object-id grid** `scrollmap+0xc310` + **object table** `+0x3fc` (id→object*), populated by the runtime sim world-build (NOT the `.town`; `.spawn` ruled out — 13/106 match). Objects are composite **creature** sprites (`iso\lcr\`, class hierarchy `FUN_0056adxx`/`00557a00`); rendered by the object pass `FUN_00591440` (paired with terrain `FUN_00590f30`) via `obj->vtable[+8]`=`FUN_00558560`→recursive `FUN_005599d0`→`sgl_DrawBitmapRect`. Live dump `dumpScrollmapObjects` (town-0: 132 cells / 108 objects). Port plan (faithful vs draw-trace) + open type-resolution. No `src/` yet |
| [ddraw-dll.md](ddraw-dll.md) | `ddraw_Dll.dll` internals — surface/back-buffer/screen object layout, the D3D9-wrapper-behind-fake-DDraw shape |
| [native-trace-studio-capture.md](native-trace-studio-capture.md) | **Native Trace Studio capture layer** — the SGL **rasterizer-hook** capture (patch secondary vtable 15/24/25, where exports + scene-graph + glyph blits all funnel; retires the pixel-delta text hack). SGL facts: draw exports forward args 1:1 to vtable[15]; `ClearBuffer`→vtable[24] re-entry needs a depth guard; `sgl_SetClipRect_4i` writes `DAT_0506e758..764` (mode-2 uses the clipper object); the effective-clip global `0x6e314..320` goes stale (don't read post-call). Port menu bit-exact; retail menu captured (content 1:1; backdrop-bg blend-1/dest-inheritance is P1) |
| [render-565-quantization.md](render-565-quantization.md) | **The port-wide 565-vs-888 gap — FIXED (pm70).** The lever is the GOG wrapper's DirectDraw surface depth (`back_buffer+0x48` ddsurf), gated by the `sgl_InitScreen` fullscreen arg: retail passes 1 → exclusive-DDraw 32-bit surface → 888; the port passed 0 → 16-bit 565 emulation → the composite (`Blt_RC`→`AIM_CONVERT_RAW`) truncated. Fix = pass fullscreen=1 windowed (winhook pins D3D9 Windowed=1). Headline box has the GetSurfaceDesc evidence; the audit trail keeps the ruled-out levers + the wrong pm69 "back_buffer-object depth" framing |
| [water-desaturation.md](water-desaturation.md) | **Coastal water renders gray vs retail's teal** (pm68b→pm70) — the now-top in-game fidelity gap. Bisected: the raw `iso\let\Wasser_NEU.lgr` asset palette is **gray** and the port loads it faithfully via the shared SGL, so **retail re-tints/​lights the water teal at runtime** (the unported pass). NOT a 565 artefact. Candidates (runtime recolor / per-blit modulate / seasonal variant) + the decisive retail-loaded-palette experiment |
| [gog-ddraw-wrapper.md](gog-ddraw-wrapper.md) | The **GOG** `ddraw.dll` DDraw→D3D9 wrapper (`dxcfg.exe`/`dxcfg.ini`) — window-takeover root cause (M0b), the `class=="VideoRenderer"` gate, dxcfg config behavior, the working windowed-override hook; reusable for future GOG ports |

## Simulation (M3)

| doc | covers |
|-----|--------|
| [economy-records.md](economy-records.md) | **M3 economic-record model** — the GAME_WORLD (`0x6de4a0`) container of three parallel entity arrays: **towns** `+0x68` (=`DAT_006de508`, stride `0x9f8`), **offices** `+0x74` (stride `0x44c`), **merchants** `+0x78` (stride `0x650`), counts at `+0x10`/`+0xa`. Decodes the accessors (merchant `FUN_005303c0` = `id*0x650+[gw+0x78]`; office directory `FUN_005308a0` = a per-town singly-linked office chain keyed by (town, owner), head at `town+0x784`, next at `office+0x2ca`, sentinel `gw+0x8`) + consolidated town/merchant/office field maps. Read-path office lookup ported (`src/office.{c,h}`, quirk #89). The deserializer/initializer that FILLS the arrays is scoped but unported — new-game is RNG-seeded (determinism #4), so the load-save path (`FUN_004335b0`) is the tractable next chip |
| [game-world-tick.md](game-world-tick.md) | **M3 tick — RE RESOLVED + CORE PORTED + WIRED LIVE.** `GAME_WORLD` (`0x006DE4A0`)/`STATIC_OPERATIONS` (`0x6df2f0`) are fixed-address structs, not heap objects; the tick counter (`+0x14`) is advanced by a plain non-virtual `__thiscall` (`FUN_00530e80`) reached through a generic per-"Operation" dispatcher (`FUN_00546870`, tick = operation type `0xC4`), self-enqueued each frame by a fixed-timestep accumulator (`FUN_00546620`, exact constants 468/2 ms live-confirmed). All three ported (`src/worldtick.{c,h}`, host-tested 72 checks) and running live from `main.c`'s `SCREEN_INGAME` transition — the epoch (STARTJAHR 1345) is resolved (quirk #60). The once-per-day (case-0) dispatch slot is fully shaped AND largely ported: the ECONOMY tick (`FUN_005315c0` + cluster, quirk #96, `src/econ_tick.c`, pm111) and the OFFICE-PRESENCE TRACKER (`FUN_00535450`/`FUN_00535630`, quirk #97, `src/mtrack.c`, pm112) both run LIVE over loaded `missav\` state (the save-load campaign built the runtime data model that once blocked them); `FUN_005310d0` (quirk #62) makes the top-bar date live. Only `FUN_0054de90` (the merchant news/logbook walk, quirk #61) is unported — its per-merchant sub-callees are still black boxes. Two every-tick (non-case-0) callees are shaped too — `FUN_00633a90` (quirk #66) is a tiny per-town sub-object lifecycle wrapper around a deferred ~6.7 KB black box (`FUN_006281f0`), surfacing a second, `p3-lib`-unknown per-town array at `0x6df270`; `FUN_006127c0` (quirk #67, "Class11 tick") is a countdown-timer-list GC plus a UI-readiness gate through a fourth unidentified singleton `DAT_006cbb10` — notably, `p3-lib`'s own inferred name for it ("calculate_game_time") doesn't match the bytes. Open: which UI control sets the speed mode, and the remaining per-tick callees (still black-box hooks, `FUN_006281f0` foremost). See quirks #57-#67, #96-#97 |
| [ships-convoys.md](ships-convoys.md) | **The SHIPS class (`0x6dd7a0`) fully shaped (pm95)** — `FUN_00506720`, the last untouched every-tick callee: the ship/convoy state machine (port list `+0xe8` / sea list `+0xea` / convoy list `+0xec`, per-status switches), the every-8th-tick **storm tick** `FUN_005053c0` (storms are STATIONARY — damage 1/64 / 1/32, fractional-rewind stall, side-record-gated auto-avoidance; closes pm94's drift/expiry trail, quirk #77), movement `FUN_00516cc0` (at-sea wear −1 HP/4 ticks, quirk #78), departure/destructor, the byte-exact p3-lib speed formula. Completes the container (4 free lists, the 5 pirate-fleet slots, player counters) + ~25 new ship fields, convoy layout. Resolves `[0x6cbdc8]`=nav class35, `[0x6cbdd8]`=sea-map class37, `0x6ddbb0`=static-town-data Anfahrt coords, `DAT_006dfc14`=local player, and finds the trade-route ring pool `0x6dd728`. Not ported; the doc is the `src/ships.c` spec |
| [gameplay-trading-loop.md](gameplay-trading-loop.md) | **The core trading gameplay loop** (manual + strategy-guide research, not RE) — what a player actually does turn-to-turn (town view → dock crane/`Space` trade window → buy → `F8` sea map → right-click destination → sail → sell), the full §17.1 hotkey + mouse-gesture tables (the trace-authoring vocabulary), trade-window mechanics the port must honor (load=10 barrels, per-transaction price movement, average-price column, capacity/money no-op), and the **incremental gameplay-trace plan** (`traces/trade_loop.seg.jsonl` arcs 1–7; combat out of scope) |
| [trade-window.md](trade-window.md) | **The trade window (`CTradeParchment`) + in-game input dispatch** (gameplay-trace inc-1) — the keystate table `0x6dcbc0` (bit0 edge / bit1 level, VK-indexed, mouse buttons included) and the two-tier key flow (MFC map → `CGameScreen::OnKeyDown FUN_004247a0` vtable `0x66c8a0`+0x1c, vs per-frame keystate polls); the **Space poll** in CLightningView's tick (`0x58b7f0`+`0x58cc18`) → `FUN_0059ae40` → **`CTradeParchment::Open FUN_004a9690`(type, idx, town)**; the window factory `FUN_00424d50` (all UI singletons + sizes), the class map (singleton `DAT_006d9584`, vtable `0x66fea0`, Draw `0x4a7390`, Tick `0x4a81b0`, Toggle `+0x118`), the town-view command dispatcher `FUN_00594dd0` (case 0x16 = dock-crane trade), `CSideMenu_Ship`; first sightings of the **town array `DAT_006de508`** (stride 0x9f8, count `0x6de4b0`) and the **office lookup `FUN_005308a0`(merchant, town, 0)** |
| [weather-season.md](weather-season.md) | **Weather & season system (timer-wheel opcode `0xd` family, pm94)** — the daily driver's six step functions fully read: harbor-ice model (`town+0x9b8/0x9bc/0x9bd/0x9c0/0x9c4`, freeze rate `(x−2y+3600)/50` from the per-town coordinate table `0x6ddbb0`; port closure `town+0x2c8` bit `0x4000000` + "frozen/open again" messages + wheel task `0x35` reopen), the deterministic **stack-local weather RNG** (`0x46c320` ror-1 LCG family, seeded from a game-state hash — quirk #76), storm system (16-slot registry embedded at `SHIPS+0x20`, seasonal template tables, spawns via Operation `0x78`; the **winter spawner's table-stride bug**, quirk #75), calendar-edge season markers, chosen-town rotation (`GAME_WORLD+0x8f`). Chaser (pm94b): Operation `0x78` traced end-to-end — `FUN_00535760` identified as **the low-opcode (0x0–0xc0) synced gameplay-action dispatcher**, its case `0x78` = `FUN_005051e0` storm creator (class-4 scrollmap entity via allocator `FUN_00507d60`). Not ported (needs town model + wheel + op queue); the doc is the port plan |

## File formats & assets

| doc | covers |
|-----|--------|
| [cpr-archives.md](cpr-archives.md) | CPR archive format (`p2arch*_eng.cpr`) — index pages, Latin-1 path entries; cross-ref p3modding spec + `tools/extract/cpr.py` / `src/arc.c` |
| [save-load.md](save-load.md) | **M2 world-load** — the binary save/scenario deserializer (resolved). The `CArcFile` read API over `Archiver.dll`; the world-load file set + each file's deserializer (static-verified); the `.town` terrain-grid format + `.spawn`/`.nodes` record lists; new-game (`FUN_00498760`) vs load-save (`FUN_004335b0`) orchestrators. Located via the new `--arc-file-trace` probe |
| [save-game-format.md](save-game-format.md) | **M3 save-game format** — the load-save chain (`FUN_004335b0` → header `FUN_00547be0` → loader `FUN_005476e0` → deserializers `FUN_00549f40` `.pat` / `FUN_0054da60` `.pst`), member naming (`Save_Ein\`/`Kam\`/`Mehr\`/`MISSAV\` + `.pat`/`.pst`), and the shipped `missav\*` scenarios as deterministic fixtures. **The container codec `FUN_006387e0` (bitstream LZSS, shared with `.rou`) is PORTED** (`src/savegame.{c,h}`, quirk #90, host-tested vs real `1.pat`/`Tut0.pst`) — the keystone that makes every save member readable. **The `.pat` main state is largely PORTED** (`src/worldsave.{c,h}`, quirks #91-#95, 2195 host checks): the GAME_WORLD block (`FUN_0052fb60` — full 0x9f8 town records + townext/offices/merchants + the gw+0xb10 timer-slot array), the SHIPS block (`FUN_00504230` — 0x180 ships/0x3c convoys/fleets), the pending-op queue (`FUN_004d6350`), block 4 (`FUN_004d4bc0`) and the timer wheel (`FUN_004d81e0`), and the AI-player/PIRATE block (`FUN_00611ae0` — the Class11 singleton @ 0x6e55d0, quirk #93), and the NAMES block (`FUN_00511e30`, quirk #94) — **`FUN_00549f40` is CLOSED: the whole `.pat` main state parses with zero trailing slack**, byte-validated by the 0xAFFE marker landings across all 12 v0x82 fixtures — plus the `.pst` second half (`FUN_0054da60` = the 0x6dfc90 logbook singleton, quirk #95): **the ENTIRE load-save chain deserializes**, cross-validated against the retail 1.51 autosave (v0x85 `.pat` + v0xb `.pst`, optional content-agnostic fixtures) |

## Input

| doc | covers |
|-----|--------|
| [input-trace.md](input-trace.md) | Input trace recording via `user32!DispatchMessage*`; the engine's per-frame input-poll surface |

## Methodology

| doc | covers |
|-----|--------|
| [cpp-recovery-workflow.md](cpp-recovery-workflow.md) | How to recover C++ class layouts / vtables from the MSVC6+MFC42 decompile |
| [determinism.md](determinism.md) | Pinning the engine for bit-exact captures — CRT `rand` (`srand`@0x639bf6, 346 `_rand` sites), the turbo virtual-clock origin, `var_total_ms` (0x006dccf8, boot-contaminated accumulator, quirk #24); the open 4th source (in-game trees); the mem-dump-diff method |
| [verified-parity.md](verified-parity.md) | **Human-confirmed parity ledger** — elements a human eyeballed and signed off as correct (don't "fix" on suspicion; re-confirm first). First in-game frame: terrain/houses/ships/NPC-sprites/UI confirmed faithful (2026-06-02). Scoped per-row. |
| [live-probe-harness.md](live-probe-harness.md) | **The live-probe MCP harness** (pm113) — persistent frida session drives & probes live retail: agent `probe_mode` op queue (mouse/keyboard via the proven replay path, read/poke/read_chain, engine-thread calls, screenshots, `set_gold`/`set_ms_per_tick` cheats) → `probe_daemon.py` → `openmare_mcp.py` (+ sibling `ghidra` MCP). Curated-state VAs, the `/nointro` requirement, and two open RE targets (live tick offset; CWnd-button lParam) |

## Engine quirks

| doc | covers |
|-----|--------|
| [engine-quirks.md](engine-quirks.md) | Running log of load-bearing bugs, hand-rolled hashes, off-by-ones (#1–#57 and growing; #8–#21 from the 2026-05-29 subsystem survey). Faithful-reproduce targets — **cite the quirk number in commits**. |

---

*This index is hand-maintained. When you add a `findings/<subsystem>.md`,
add a row here (and a `PROGRESS.md` dispatch entry). When you find a quirk,
append it to `engine-quirks.md` — see `AGENT-WORKFLOW.md` §"Note engine
quirks as you find them".*
