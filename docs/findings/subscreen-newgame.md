# The new-game screen ("Game settings")

`Patrician3.exe`, title item 2 (Single Game): trader name, gender, world map, home town, starting year, difficulty, objectives,
game speed, Back and Start. Text layout recorded from retail's draw calls; control flow from the disassembly.

## Objects

- Controller `[0x6d1c7c]`, `ui_new_game_t` (0x2698 bytes, vtable `0x66f6c8`), `ui_new_game_ctor@0x496c90`, built by
  `ui_title_load@0x42ecc0`. Opened as in [main-menu.md](main-menu.md) §"Click dispatch";
  `ui_new_game_set_defaults@0x497ee0` sets the default map and texts.
- Start is handled by `ui_new_game_on_frame@0x498760`, which builds the world and enters the game (`save-load.md`).
- The World map / Home town field leads to the Hanse map (`scripts\Stadtauswahl.ini`, `Vollansichtskarte800.bmp`), a separate
  screen.

## Backdrops

Menu screens run at 800x600 over a full-screen `images/Background/*.jpg`:

| file | screen |
|---|---|
| `spieleinstellungen.jpg` | this one |
| `optionen.jpg` | Options |
| `spielladen.jpg`, `spielspeichern.jpg` | load, save |
| `spielende.jpg` | game over |
| `mehrspielerhaupt.jpg`, `...sammeln.jpg`, `...spielsuchen.jpg` | multiplayer |

There is no parchment panel: labels are white text on the wood, and each value sits in a gold-bordered pill.

## Text

Each string is `sgl_SetConstantColor`, `sgl_SetFont`, `sgl_SetTextMode`, `sgl_DrawText`. Mode 2: x is the right edge; mode 3:
x is the centre. 21 draws, all white except the banner shadow:

| element | font | mode | position | strings |
|---|---|--:|---|---|
| banner (shadow `0x90000000` 2 px down-right, then white) | 5 (elgreco72, pre-coloured gold) | 2 | (759,13) / (757,11) | `Game settings` |
| 9 labels | 4 (tiepolo_bold24) | 2 | x 493; y 115, 141, 175, 223, 261, 295, 361, 433, 499 | `First name of trader` .. `Game speed` |
| 8 values | 2 (tiepolo_black20) | 3 | x 625; y 177, 225, 263, 297, 363, 395, 435, 501 | `male`, `Standard Map`, `Luebeck`, `1345`, `Shopkeeper`, `Details`, `none`, `very slow` |
| buttons | 2 | 3 | (527,552), (688,552) | `Back`, `Start` |

The default trader name (`Georg` `Stromberg`) is in edit fields and is not drawn by these calls.
Button rectangles: Back x 456..600, Start x 617..761, both y 547..577.
