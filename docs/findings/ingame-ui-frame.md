# The in-game HUD frame: top bar and right panel

`Patrician3.exe`: the static chrome, the widgets in it, the top-bar texts and the `CAnimButton` class. From the INI files,
retail's draw calls at 1280x1024 and the disassembly. Views and slots: [main-menu.md](main-menu.md) §"The view classes".

## INI-driven layout

The layout is `scripts\screenGame.ini`, section `[GAMESCREEN0]` (in `p2arch0_eng.cpr`). It names anim ids; each
`[ANIMn]` names a texture entry `[TEXm]` of `scripts\textures.ini`, which names the file. So the executable has no bitmap names.
`textures.ini` contains a stray control byte: use `grep -a`.

## Static chrome

W = screen width (800, 1024, 1280). The pieces anchored to the right are written for width 800 and moved right by `W - 800`
(quirk #44).

| piece | INI key | file | size | position at 1280x1024 |
|---|---|---|---|---|
| top bar over the map | `ObenLinks{W}Anim` | `HauptscreenA{W}.bmp` | (W-284)x42 | (0,0) |
| top bar over the panel | `ObenRechtsAnim` | `HauptscreenB800.bmp` | 284x42 | (996,0) |
| panel left edge | `VertikalRechtsBalkenAnim` | `HauptscreenC800.bmp` | 24x558 | (996,42) |
| panel divider | `HorizontalRechtsBalkenAnim` | `HauptscreenD800.bmp` | 260x69 | (1020,269) |
| ship relief | `RechtsUnten{W}Anim` | `HauptscreenE{W}.bmp` | 284x424 (168 at 1024) | (996,600) |

There is no `RechtsUnten800`. The map viewport is x < W-284, y >= 42.

## The panel, top to bottom (1280x1024)

`panel = W - 284`. "Drawn by" is the function that issues the blit.

| y | x | size | content | drawn by |
|--:|--:|---|---|---|
| 42..280 | 1021 | 257x226 | minimap ([ingame-minimap.md](ingame-minimap.md)) | `town_minimap_draw@0x59c590` |
| 42, 53, 257 | 1020 | strips | carved minimap frame | `anim2d_draw_frame@0x4ad680` |
| 269 | 1029 | 6 x 32x32 | tool buttons | `anim2d_draw_frame` |
| 338 | 1020 | 260x15 | scroll edge `images/menuroll/AniRolleA.bmp` | `CAnimButton` |
| 353 | 1020 | 260x13 | shadow `images/sidemenu/SchattenPergamentrolle.tga` (32-bit alpha) | `ui_menu_base_draw@0x440b20` |
| 353 | 1020 | 260x247 | empty detail area `images/sidemenu/HauptscreenE.bmp` (not the root `HauptscreenE.bmp`) | `ui_menu_base_draw` |

The detail area is the background of the side menu with nothing selected. The scroll edge is the side menu's "menu roll"
(`sidemenu.ini [AnimButton1]`, `TexCol=1`, `Pos=540 338` before the shift); `AniRolleB.bmp` is its other animation frame.
Chrome, frame, buttons, edge and shadow are painted when the town loads and after that only when dirty.

Draws on the SGL's blend path come out slightly darker than the file, `((v - 1) * 254) >> 8` over black; plain and
colour-keyed copies are exact (quirk #48).

## Tool buttons

Atlas `images/menu01.tga` (`[TEX16037]`, 256x128, alpha): 8 columns of buttons x 4 rows of states, 32x32 cells; row 0 is neutral.

| source x | button | `[GAMESCREEN0]` key |
|--:|---|---|
| 0 | build | `BauBtn` |
| 32 | zoom | `ZoomBtn` |
| 64 | news | `NachrichtenBtn` |
| 96 | next player (multiplayer) | `NSpielerBtn` |
| 128 | fast forward | `VorlaufBtn` |
| 160 | options | `OptionenBtn` |
| 192 | leave town | `SeeTownBtn` |
| 224 | ship list | `ShipListBtn` |

In a new single-player game six show, at y 269 and `x = panel + 33 + k*41`: ship list, fast forward, news, build, leave town,
options.

## `CAnimButton` (`ui_anim_button_t`, vtable `0x670430`)

The INI-driven animated button: the coin, the hourglass, the side-menu roll. `ui_anim_button_ctor@0x4af090`.

- **Textures**, `+0x94`: filled from a `[TEXCOL%u]` section by `tex_collection_load@0x4c58d0`: `Count`, `FileMask%u`
  (wildcards), `UseAlpha` (default **1**), `UseColorKey` (default 0, key `0xffffff`), `UseFiltering` (default 0).
  Load flags = `(filtering ? 0x10) | (key ? 7) | (alpha ? 3)`, through `load_memory_texture@0x4bca00`.
  Handles are read back with `gfx_texture_set_get@0x4c5870(set, row, frame)`.
- **Draw** `ui_anim_button_draw@0x4af4f0`: in view state 3 with `+0xdc != -1`, or state 2 with `+0xe4 != -1`, shows frame 0 of
  that row; else row `+0xac`, frame `+0xa8`. Sets the constant colour to `+0xe8` (white from the constructor), does not restore it.
- **Play** `ui_anim_button_play@0x4af740(row, total_ms, start, repeat, force)`: ms per frame (`+0xd0`) =
  `total_ms / (frames(row) * repeat)`. While an animation runs and `force` is 0, the request is queued (`+0xb8`..`+0xc4`).
  `ui_anim_button_set_frame@0x4af970` stops and shows one frame.
- **Tick** `ui_anim_button_tick@0x4af600`: on `g_total_ms` advances `round(elapsed / period)` frames, then counts down the repeat
  (`+0xc8`) or starts the queued animation.

The side menu roll: `ui_menu_base_roll_open@0x440e50` plays row 0 with `2 * g_menu_roll_ms` (`0x6cbd98`).

### The two top-bar buttons

| | `[AnimButton1]` coin | `[AnimButton2]` hourglass |
|---|---|---|
| files | `images/frames_konto/konto00*.tga`, 30x47, 30 frames (other rows: hover `konto01*`, pressed `konto02*`) | `images/frames_sanduhr/sanduhr00*.tga`, 35x29 |
| position | (panel+32, 0) | (panel+252, 0) |
| animation | one glint pass at town entry (1500 ms, 50 ms per frame), then frame 0 | it is the game clock (quirk #50): the game screen (`ui_game_screen_on_frame@0x423840`) sets frames 1..31, about one per 3740 ms, and plays the turn-over row once per game day |

## Top-bar texts

`ui_game_screen_draw@0x4285c0` draws them with constant colour black through
`gfx_font_draw@0x4c1780(slot, dest, x, y, str, mode)`: font slot 2 (`TopFontID=2`, tiepolo_black20), y = 3
(`TopBarYSpacing`). Text mode 2 subtracts the width from x, mode 3 half of it, anything else is left-aligned.

| text | x at 1280 | mode | source |
|---|--:|--:|---|
| money | `panel + 60` = 1056 | 1 | buffer `this+0x123c`, value `this+0x7c0` |
| date `12.Jul 1345` | `panel + 254` = 1250 | 2 | `this+0x1260` |
| town name | `panel / 2` = 498 | 3 | name table `0x6dda00[town]` |
| population | 72 | 1 | `this+0x2630` |
| office count | 944 | 2 | `this+0x262c` |

- **Money** is an odometer: every `MoneyUpdateMS` it moves toward the real balance by `c + 7`, c the smallest power of ten
  `>= gap / 10` (integer division), never past the target (quirk #49). Dots between thousands.
- **Date**: `calendar_update_date@0x5310d0`: `year = tick / ticks_per_year` (365 days, no leap years), month from a
  cumulative-days table, `day = day_of_year - table[month] + 1`; month names at `0x6c0d04`.
- With `this[0x98d] == 1` (sea map) four ship/convoy counts are drawn under the sea-map buttons (`this+0x261c..0x2628`). A
  "Game speed" notice appears at (8,53) in font 0.
- A change marks the text's rectangle with `screen_add_dirty_rect@0x4b9650` (`ui_game_screen_invalidate_money@0x428c70` and
  siblings), so only that part is repainted.

The two icons are cells of `images/einwohner_haus_TP.tga` (`[TEX16033]`, 72x84, 2 x 3 cells of 36x28; resident and office,
neutral/pressed/hover). 32x27 of the neutral cell is drawn: residents at (40,0), office at (`panel - 52`, 0).
