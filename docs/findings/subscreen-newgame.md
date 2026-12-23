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
> *Stadtauswahl* (city-selection) map because `ui_title_load@0x42ecc0` loads
> `scripts\Stadtauswahl.ini` near the Single-Game controller. **That was a
> mis-attribution** — verified against retail (studio `newgame-subscreen`):
> scene 3 is the **Game-settings** dialog above. The Hanse **city map**
> (`Vollansichtskarte800.bmp`, `Stadtauswahl.ini`) is a *later* picker reached
> from this screen's **World map / Home town** field, not the scene-3 entry.

## Dispatch — how the menu reaches it (recap of pm12)

The menu's per-step dispatcher `ui_title_on_frame@0x42f4f0` (menu `vtable[0x12c]`) consumes
the activate latch and jump-tables the item (`0x42f960`). Item 2's case
(`0x42f6b2`) pushes the **Single-Game controller** as a modal scene:

```
scene_push(ctx=0x6da5f0, controller=[0x6d1c7c], sceneId=[0x66e09c]=3)
  = ui_screen_list_push@0x4b90e0 ; AddTail onto the active-scene list, run vtable[0x120]
                 ; until -2, then ui_screen_list_remove@0x4b9150 pops it
```

- **controller** `[0x6d1c7c]` = `ui_new_game_ctor@0x496c90()` — built at menu resource-init
  (`ui_title_load@0x42ecc0`). A large C++/MFC object (vtable `0x66f6c8`, first slot
  `0x49a9a0`; the ctor builds a long chain of sub-objects at
  `+0x168/+0x2e8/+0x470/…/+0x1b40`). **We do not reconstruct it** — that's the
  linked tail (archive/PLAN.md §3). As with the in-game chrome we render the screen's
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
  handler — the new-game orchestrator **`ui_new_game_on_frame@0x498760`** (`findings/save-load.md`)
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

## Game-settings text — PORTED + user-confirmed 1:1 (pm57)

The dialog's **entire static-text layer** — the title banner, the field-row
labels, the field values, and the Back/Start button labels — is ported
(`src/subscreen.c subscreen_newgame_render_text`) and **user-confirmed 1:1**
(2026-06-10, `findings/verified-parity.md`). It uses the **same text path as
the in-game top-bar** (`worldrender.c draw_topbar_text`): per draw
`sgl_SetConstantColor` → `sgl_SetFont` → `sgl_SetTextMode` → `sgl_DrawText`.

> **Correction to the old "parchment panel" guess (item 1 below, retired):**
> there is **no parchment panel**. The labels are white text drawn **directly
> on the wood backdrop**; each value sits in a thin **gold-bordered pill**
> (the only chrome). So the dialog is *text + pill widgets*, not a parchment
> sheet — `images/dialogparchment/*` is unrelated to this screen.

### The oracle (retail scene-3 text trace)

RE'd live: `frida_capture.py --text-trace --text-trace-from-frame 150`
(the from-frame bypasses the INGAME gate so a SUBSCREEN screen is captured)
`--sgl-trace --sgl-trace-until-frame 260`, replaying `traces/new_game.seg.jsonl`
+ rng `0xC0FFEE`, force-windowed/turbo/hidden → `runs/scene3-oracle/`. The
settled dialog at **SUBSCREEN frame 216** is **21 `sgl_DrawText` draws** (all
white except the banner shadow); alignment `mode 2` = right-align (`x` = right
edge), `mode 3` = centre (`x` = centre):

| element | font | mode | (x, y) | string(s) |
|---|---|---|---|---|
| **banner** (shadow `0x90000000` +2px, then white) | 5 elgreco72 | 2 | (759,13)/(757,11) | `Game settings` |
| **labels** (×9) | 4 tiepolo_bold24 | 2 | x=493, y∈{115,141,175,223,261,295,361,433,499} | `First name of trader` … `Game speed` |
| **values** (×8) | 2 tiepolo_black20 | 3 | x=625, y∈{177,225,263,297,363,395,435,501} | `male`,`Standard Map`,`Luebeck`,`1345`,`Shopkeeper`,`Details`,`none`,`very slow` |
| **buttons** | 2 tiepolo_black20 | 3 | (527,552)/(688,552) | `Back` / `Start` |

The banner's gold look is the **font atlas's own glyph color** (elgreco72.aim
is pre-colored), preserved because the white constant-color modulates. The
values are the new-game **scenario defaults** (town 0 = Lübeck → ASCII
`Luebeck`, year 1345, Shopkeeper); the port has no live controller state, so
they are the captured constants — same fidelity class as the top-bar's
window-stable strings. `Details` is the difficulty sub-row.

### Verified

Studio `newgame-subscreen` (port self-replays, `forced_state:false`): the
settled SUBSCREEN diff drops **mean-abs 9.0 → 4.11, px>8 11% → 7.4%, px>30
4.0%**. The Δ residual is **only** the still-deferred gold pill/arrow widget
art — every text glyph aligns (user-confirmed 1:1).

## Deferred (next increments)

1. **Gold pill / arrow widget art** — the value-field pill frames (rounded
   gold borders + dark fills), the ◄ ► spinner-arrow buttons, the dropdown
   down-arrows, the **First/Surname text-input pills**, and the Back/Start
   button pills. Alpha-keyed → the soft-alpha path (`src/sgl_alpha.c`, now
   proven for the in-game toolbar/minimap-bevel, quirk #22). **The draw path is
   NOT trace-capturable (pm57):** neither `--sgl-trace` (caught only the frame-0
   init burst) nor `--minimap-trace` (`DrawBitmapRect`/`StretchBitmapRect`/
   `FillSolidRect` hooks — caught only `rdest`/SetRenderDest calls at SUBSCREEN
   frame 216, **zero blit geometry**, `runs/scene3-widgets/`) sees the menu-level
   art. At the menu/sub-screen level the **backdrop AND the widgets** are drawn
   by some SGL primitive outside the hooked set — only `sgl_DrawText` is on a
   hooked path. So the pills/arrows must be ported by **measuring geometry from
   the retail frame** (`studio newgame-subscreen` `frame_00034`, 800×600) +
   finding the gold-pill / arrow assets in the CPR (`p2arch{0,1}_eng.cpr`),
   not from a draw trace. (Or: RE the unhooked menu-composition primitive and
   hook it directly.) Low perceptual payoff — thin gold borders on a screen
   whose text is already 1:1 — so a deliberate later increment.
2. **First/Surname default name** `Georg` / `Stromberg` — these are **NOT** in
   the text trace (0 draws): the editable name fields render via the MFC edit
   control's own paint, not the controller's `sgl_DrawText`. They come with the
   input-widget port (item 1), not the static-text layer.
3. The **World map / Home town picker** = the `Stadtauswahl.ini` Hanse-map
   screen (`Vollansichtskarte<W>.bmp` + the 26×26 `p_global_stadt01.tga` city
   dots) — a sub-dialog reachable from this screen, a separate later increment.

> Note: the anchor `SUBSCREEN` is shared by all menu sub-screen kinds
> (single-player setup, the city picker, in-game ESC→quit) — not yet
> sub-distinguished (`findings/main-menu.md` §"Screen-state anchors").
