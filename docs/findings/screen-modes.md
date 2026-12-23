# Screen sizes: how retail picks one, and how to give it any other

Can `Patrician3.exe` (GOG) run its game screen at W x H? **Yes**: thirteen immediates and one hook on a function entry. Everything else follows the
two globals. Tried with `--game-size WxH` (`tools/rhost/rh_gamesize.c`, `tools/rhost/README.md`), which is this list in code. "Seen" = looked at in a
picture; "read" = from the code only.

## Mechanism

- A mode is an option index 0 / 1 / 2 (`display_opts_set_resolution@0x402980`; settings object +360, depth +356). Five places turn it into a size on the
  stack and call `set_display_mode@0x4bccc0`: `0x423840` (game screen, after the options), `0x42ce50`, `0x4324a0`, `0x45f1d0` (options), `0x463d20`. Miss one and the game falls back to
  1280x1024 on that way, without bars and panel. The other three callers are the start and the menus: they ask
  for 800x600x16 with their own constants (`0x42ce50`, `ui_options_change_resolution@0x45e3d0`, `app_init_instance@0x463240`), so they stay as they are.
- `set_display_mode` takes any size. It writes `g_screen_w@0x6dab4c`, `g_screen_h@0x6dab44`, the client size `0x6dcce0` / `0x6dcce4` and the mouse limits
  `0x6bed64..0x6bed70`, clamps the cursor and gives the SGL the size (`sgl_SetScreenDimensions`). The renderer makes its surfaces in that size.
- `ui_game_screen_enter_game@0x429a40` runs after every switch to the game. Its `switch` on the client width knows 800, 1024 and 1280 only: it picks the top bar
  picture (`ObenLinks{800,1024,1280}Anim`, screen object +0x8e0 / +0x9b8 / +0xa90), the relief (`RechtsUnten{1024,1280}Anim`, +0xd18 / +0xdf0) and the section 0..2 of
  `scripts/accelMap.ini`. Any other width: no bar, no relief, no keys.
- **The panel starts where the top bar ends.** All of the right column, the town view (`0x6e51ac`), the sea map (`0x6cbdd8`) and the texts of the bar are
  placed from that bar's width through `get_width`; heights come from `g_client_h`. An `anim2d_t` has no width of its own: `anim2d_get_size@0x4add50` is the
  box around the layers of the current frame (`frame_x[0][layer]` = x, y, w, h). So one number moves the whole layout: map = (W - 284) x (H - 42).
- `ui_game_screen_layout@0x429fe0` spreads the bar's texts by the same width (its own `switch`), and `0x42a1eb` treats everything but 800 and 1024 like 1280.
- Screens and windows: `ui_screen_load@0x4b5380` centres a screen picture that is not the client size; parchment windows, building pictures and message
  boxes are centred on the map area.
- Mouse: `0x4c0d30` scales by client / screen (1 : 1). Edge scrolling and the tutorial's marks compare with the client size.

## Patches

Checked against the GOG exe; the option "1280 x 1024" becomes W x H. The address is that of the 32-bit immediate.

| immediate at | was | new | in |
|---|---|---|---|
| `0x423bf4`, `0x42d16c`, `0x432d3a`, `0x45fe6c`, `0x463ff1` | 1280 | W | option to size |
| `0x423bfc`, `0x42d174`, `0x432d42`, `0x45fe74`, `0x463ff9` | 1024 | H | option to size |
| `0x429adc` | 1280 | W | `ui_game_screen_enter_game`, case 1280 |
| `0x429ffd` | 1280 | W | `ui_game_screen_layout`, case 1280 |
| `0x401472` | 1280 | W | `ui_player_list_draw`: picture for 1280 (read) |

Hook on the entry of `0x429a40` (`51 53 55 56 8b f1`, 6 bytes, ecx = game screen), before the original and only if `0x6dcce0` == W:

1. Top bar (+0xa90): make the box of its layers W - 284 wide. A layer is **not stretched**: past the picture (996 wide) the texture's padding and then its start
   appear. For W > 1280 use several layers with the same texture and picture number, 996 apart, the last flush with the end; for W < 1280 shorten the one layer.
   `frame_tex`, `frame_pic`, `frame_x` (+0x98, +0x9c, +0xa0) are arrays per frame, `frame_y` (+0xa4) is the number of layers. The game frees them: allocate with
   its `operator new` (`0x64f7b9`).
2. Relief (+0xdf0): `off_x` (+0x20) = W - 284, because its ini position is absolute (996); in height H - 600, the same way (picture 424 high).

After the original, 3.: if (H - 42) % 11 == 1 (**1440** is the one common height), call the town view's `set_size_xyz` (slot +0x4c) with its own width, height + 1 and depth.
Without it the town has black upright holes along the lower edge, where tall sprites from below reach in. Measured at one camera position: holes at 1088, 1429, 1440
and 1451, none at 1200, 1400, 1424, 1432, 1434, 1438, 1442 and 1500; with the extra row none at 1088 and 1440. The instruction at fault was not looked for.

Do 1 and 2 once per loaded screen; the function runs again after every visit to the options.

## Seen to work

1920x1080 (new game and a 1347 save): town view, minimap click (the view goes where the click shows), sea map and its minimap, trade window, letters, ship overview,
town hall and guild with picture and menu, statistics, news popup with film, options from the game and back, twice. 1600x900 and 1280x720: town, minimap click, trade window, sea map, options and
back. 1366x768, 960x600, 2560x1440 and 3440x1440: town view, trade window, sea map. At 960x600 the trade window just fits. **Not tried:** battles, sieges, multiplayer, tutorial, long play, a real screen.

## What is wrong

| what | from | why, and what to do |
|---|---|---|
| Sea map repeats at the right | W > 2684 | the map picture is 2400 x 1800; the view is clamped to position 0 and the texture wraps. Limit the view's width or scale the map |
| Sea map repeats below | H > 1842 (read) | same |
| The relief shows twice: 56 rows of a second one at 1080, two whole ones at 1440 | H > 1024 | no picture for it; the loader should bring its own panel |
| The relief is cut at the bottom | 600 < H < 1024 | same; at 768 it looks intended |
| A pillar in the middle of the top bar | W > 1280 | the seam between two copies; own picture |
| The options still say "1280 x 1024" | always | text at `0x69ad98` |
| Opening view off the town | wide screens | a save keeps the top left cell, not the centre; call `town_view_center_on_cell@0x593a70` after loading |
| Interface and text are small | 1440 and up | nothing scales; that is the renderer's work |
| Water ripples may thin out | large water areas | at most 4000 active blocks of 8 x 8 pixels (`water_ripple_activate_block@0x59e290`), 256,000 pixels; dropped, not overrun (read) |
| Width rounded up to a multiple of 8 | GOG's `ddraw.dll` | 1366 gives surfaces of 1368; not with rhost's own DirectDraw |

## Limits

- **Memory:** no buffer sized for 1280x1024 was found. The scroll buffer (`scroll_buffer_resize@0x5860d0`), the height fields, block bits and offset tables of the water
  (`water_ripple_set_size@0x59da40`), the list of tall sprites (`0x590f30`) and the sea map's dirty list (`0x453e30`) are allocated by size or grow. The SGL's own
  clipper lists were not checked.
- **Town map:** 128 x 226 cells of 34 x 22 / 2 pixels: W <= 4619, H <= 2517 before the map is smaller than the view (read).
- **Safe today:** W <= 2684 and H <= 1842 (set by the sea map; the highest seen in pictures is 1440). Smallest: 800x600, below that the panel and the trade window do not fit.
- **Speed:** the CPU draws every pixel. rhost under wine in a new game, on a machine loaded by other work, so only the order of size counts: 5.5 ms a frame at 1280x1024,
  9 to 16 at 1920x1080, 14 at 2560x1440, 26 at 3440x1440. The game's slice is 20 ms, so 3440x1440 needs a faster renderer.
- The size changes the random numbers drawn (the random state differs between sizes at the same frame), so a recorded game does not replay the same at another size.
