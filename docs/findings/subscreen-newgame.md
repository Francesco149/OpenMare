# Single-Game new-game-setup sub-screen (scene 3) — `Patrician3.exe`

The first ported main-menu **sub-screen**: the target of clicking **Single
Game** (main-menu item 2). Retail calls it scene id **3**; it is the new-game
setup dialog — retail's **"Game settings"** screen (trader first/surname,
gender, world map, home town, starting year, level of difficulty, objective
conditions, game speed, with **Back** + **Start**).

It is the first hop off the resting main menu (`findings/main-menu.md`
§"Click → sub-screen dispatch"), and the first screen the recorded `new_game`
playthrough reaches after the menu: `MAIN_MENU → SUBSCREEN(this) → INGAME`.

> **Identity correction (2026-06-10).** pm12 tagged scene 3 as the
> *Stadtauswahl* (city-selection) map because `FUN_0042ecc0` loads
> `scripts\Stadtauswahl.ini` near the Single-Game controller. **That was a
> mis-attribution** — verified against retail (studio `newgame-subscreen`):
> scene 3 is the **Game-settings** dialog above. The Hanse **city map**
> (`Vollansichtskarte800.bmp`, `Stadtauswahl.ini`) is a *later* picker reached
> from this screen's **World map / Home town** field, not the scene-3 entry.

## Dispatch — how the menu reaches it (recap of pm12)

The menu's per-step dispatcher `FUN_0042f4f0` (menu `vtable[0x12c]`) consumes
the activate latch and jump-tables the item (`0x42f960`). Item 2's case
(`0x42f6b2`) pushes the **Single-Game controller** as a modal scene:

```
scene_push(ctx=0x6da5f0, controller=[0x6d1c7c], sceneId=[0x66e09c]=3)
  = FUN_004b90e0 ; AddTail onto the active-scene list, run vtable[0x120]
                 ; until -2, then FUN_004b9150 pops it
```

- **controller** `[0x6d1c7c]` = `FUN_00496c90()` — built at menu resource-init
  (`FUN_0042ecc0`). A large C++/MFC object (vtable `0x66f6c8`, first slot
  `0x49a9a0`; the ctor builds a long chain of sub-objects at
  `+0x168/+0x2e8/+0x470/…/+0x1b40`). **We do not reconstruct it** — that's the
  linked tail (PLAN §3). As with the in-game chrome we render the screen's
  *visible payload* directly.
- **sceneId** `[0x66e09c]` = 3.

## Render — the per-sub-screen backdrop family `images/Background/*.jpg`

Each menu sub-screen has a full-screen 800×600 JPG backdrop under
`images/Background/`; the menu level runs at **native 800×600** on both targets
(menu-idle frames are 800×600). The set:

| backdrop | screen |
|---|---|
| **`spieleinstellungen.jpg`** | **new-game "Game settings" (scene 3) ← this** |
| `optionen.jpg` | Options (scene 2) |
| `spielladen.jpg` / `spielspeichern.jpg` | Load / Save game |
| `spielende.jpg` | game over |
| `mehrspielerhaupt.jpg` / `…sammeln.jpg` / `…spielsuchen.jpg` | multiplayer |

`spieleinstellungen.jpg` ("game settings") is the dark half-timbered
wood-panel scene; the settings **panel** (parchment + field rows + values), the
**Back/Start** buttons, and the **"Game settings"** banner all render *on top*
of it.

## Port — `src/subscreen.c`

Explicit-draw, mirroring `worldrender.c`/`menu.c`:

- `subscreen_newgame_init()` — lazy load of
  `images/Background/spieleinstellungen.jpg` via `sgl_LoadTexture(name, slot 3,
  flags 0)` (opaque JPG, exactly like the menu BG `Hauptmenu.jpg`; slots 0/1/2
  are menu BG / feather cursor / gold atlas).
- `subscreen_newgame_render()` — full-screen `DrawBitmapRect(0,0,0,0,800,600)`
  in the menu's 800×600 logical space (top-left of the surface).

### State + dispatch wiring (`src/main.c`, `src/menu.c`)

- `menu.c` exposes `menu_set_scene_push(fn)`; `menu_on_click` items 0–6 now call
  the registered scene_push with the recovered `(controller_va, sceneId)`
  (falling back to the old stub log when no handler is set — host/headless).
- `main.c::main_scene_push` is that handler: `sceneId==3` → load + enter
  `SCREEN_SUBSCREEN_NEWGAME`; other ids log the stub (their screens unported).
- `g_screen` (MENU / SUBSCREEN_NEWGAME) gates the per-frame render (backdrop
  instead of the menu), suppresses the menu gold-hover, and drives
  `anchor_world.subscreen_active` → the **SUBSCREEN anchor** fires on the port
  exactly as on retail (so the input-replay's SUBSCREEN segment opens).
- `screen_on_click` routes clicks: only the menu consumes them; in the
  sub-screen they are deliberately **inert** (the menu colormap is the wrong
  hit-test, and the setup fields / Back / Start are unported) — so a replayed
  click does nothing and the port holds at SUBSCREEN.

### Verified live (2026-06-10)

Studio `newgame-subscreen` (port `--input-trace new_game.seg.jsonl`,
`forced_state:false`, vs retail replaying the same segtrace): `MAIN_MENU@1` →
replay → `scene_push: item 2 → SUBSCREEN (New-Game setup, scene 3)` → backdrop
loaded → **`SUBSCREEN@206`** (retail `@~216`). At `SUBSCREEN+8` the backdrop
matches retail (mean-abs **9.0**, **11%** of pixels >8/ch — vs **65 / 99.6%**
with the wrong asset); the 11% residual is exactly the deferred settings panel
/ fields / buttons drawn on retail only. The port now **replays through to
SUBSCREEN** rather than being force-jumped — `forced_state` shrinks to
INGAME-only for the menu round-trip (trace-studio S3).

## Start button → SUBSCREEN→INGAME (pm56)

The screen's **Start** button is wired to the world load, so the port now
replays the **full** new-game path on its own (MAIN_MENU → SUBSCREEN → INGAME)
— `forced_state` is retired for the whole menu round-trip.

- **Buttons (geometry).** Retail's "Game settings" screen has two gold-pill
  buttons at the bottom: **Back** (left) and **Start** (right). Rects measured
  off the retail frame (studio `newgame-subscreen` frame_00034, gold borders):
  **Back `x[456,600]`, Start `x[617,761]`, both `y[547,577]`**. The recorded
  SUBSCREEN Start click is `client (678,555)` (segtrace `new_game.seg.jsonl`,
  SUBSCREEN-segment-relative frame **110**) — squarely inside Start.
  `src/subscreen.c subscreen_newgame_hit(x,y)` classifies a click into
  NONE / BACK / START against these rects (in the 800×600 menu logical space,
  the coordinate space the replay's client coords arrive in). The setting
  FIELDS are still unported, so a click on them is deliberately inert.
- **Start handler (port side).** Retail runs the Single-Game controller's Start
  handler — the new-game orchestrator **`FUN_00498760`** (`findings/save-load.md`)
  — which loads the world and pushes the in-game scene. We don't reconstruct
  that MFC object; `src/main.c enter_ingame_from_subscreen()` loads the **same**
  world via the ported reader (`worldload_town`, **town 0 = Lübeck**, the
  new-game start) and switches to a new port-side **`SCREEN_INGAME`** state.
  Back → `SCREEN_MENU`.
- **In-game render.** `SCREEN_INGAME` reuses the already-verified
  `render_town_dev` path **unchanged** (terrain + chrome + minimap). The helper
  `ingame_render_active()` (`= g_render_town || g_screen==SCREEN_INGAME`) makes
  the forced `--render-town` dev path and the live Start→INGAME walk drive the
  identical render + the `game_mode==10` INGAME anchor. Framing is still pinned
  (`--scroll-cell 47,59`) — the worldcam scroll derivation is a separate open
  item (`STATUS.md`), not part of this milestone.
- **Verified.** Headless replay reaches `INGAME@317` on its own; studio session
  **`newgame-ingame`** (`forced_state:false`) shows it vs retail (terrain
  aligned; residual = the unported sim-object layer + 565 floor — the same
  render the forced path produces). The world load is synchronous (mirrors
  retail's frame-336 load burst); the anchor-gated replay is turbo-immune, so
  the INGAME segment just waits on the (now port-emitted) INGAME anchor.

## Deferred (next increments)

1. **Settings panel** — the parchment panel + field rows + the "Game settings"
   banner. Parchment/dialog art lives under `images/dialogparchment/`
   (`papier.tga`, `Siegel_mit_Kogge.tga`, …) and `images/sidemenu/Pergament*`.
   Alpha-keyed → the soft-alpha path (`src/sgl_alpha.c`, engine-quirk #22).
2. **Field text + values** (trader name / world map=Standard Map / home
   town=Lübeck / starting year=1345 / difficulty / game speed) — text path like
   the in-game top-bar (`worldrender.c` top-bar text), values from the
   controller's defaults.
3. **Back / Start button RENDER** — the button-widget family (gold-pill art +
   label text, alpha/font-bound). Their **behaviour is now ported** (pm56, see
   below); only drawing them is deferred.
4. The **World map / Home town picker** = the `Stadtauswahl.ini` Hanse-map
   screen (`Vollansichtskarte<W>.bmp` + the 26×26 `p_global_stadt01.tga` city
   dots) — a sub-dialog reachable from this screen, a separate later increment.

> Note: the anchor `SUBSCREEN` is shared by all menu sub-screen kinds
> (single-player setup, the city picker, in-game ESC→quit) — not yet
> sub-distinguished (`findings/main-menu.md` §"Screen-state anchors").
