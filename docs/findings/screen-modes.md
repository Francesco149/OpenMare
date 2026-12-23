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

Heights with (H - 42) % 11 == 1 (**1440** is the one common height, 1088, 1429 and 1451 are others) have black upright holes along the lower edge of the town, where tall
sprites from below reach in. `rh_gamesize.c` gives the view one row more, off the screen. That hides the holes but is **wrong**: the map scrolls in a buffer of the view's height,
and after a jump on the minimap the row that is never drawn shows as a line across the town. Take another height (the loader: one row more or less). The instruction at fault was not looked for.

Do 1 and 2 once per loaded screen; the function runs again after every visit to the options.

## Seen to work

1920x1080 (new game and a 1347 save): town view, minimap click (the view goes where the click shows), sea map and its minimap, trade window, letters, ship overview,
town hall and guild with picture and menu, statistics, news popup with film, options from the game and back, twice. 1600x900 and 1280x720: town, minimap click, trade window, sea map, options and
back. 1366x768, 960x600, 2560x1440 and 3440x1440: town view, trade window, sea map. At 960x600 the trade window just fits. Battles and the rest: below.

## The loader's version (`loader/display/size.c`, 2026-12-23)

One hook on `set_display_mode` instead of the ten immediates "option to size": all five callers read the size again from the record they passed, so 1280x1024 is replaced in there. The
three comparisons stay patches; for a player's size 800 or 1024 wide the comparisons with 800 (`0x429ac6`, `0x429fe9`) and 1024 (`0x429ad1`, `0x429ff6`) are put out of action.
What the study left wrong, and what was found on the way:

| what | cause | now |
|---|---|---|
| Pillar in the middle of the top bar, double relief | one picture repeated | a layer's picture number is a rectangle in `texture_entry_t.rects`, a list that can be made longer (`0x4b3710`), so the frame is put together from pieces of the game's own pictures: planks, beam heads (39.05 pixels apart), mouldings, the nested wooden panel (texture 20004) at any height, the two reliefs whole |
| Opening view off the town | **no save holds a view**: loading centres the town, but while the view still has the menu's 800x600, and `0x429a40` then keeps the upper left cell | the middle is kept through every change of the size, town and sea map |
| Fast forward: towns, ships and date beside the map | `ui_player_list_draw@0x401350`: only the picture is centred, the rest is reckoned from the corner of the screen. Wrong at every size but the three | nine calls that draw and mark go through wrappers that add the window's place |
| The same map larger than the screen (1366x768) | the section of `accelMap.ini` belongs to the option, not to the size | `push 2` at `0x429b77` is patched to the largest section that fits; the large town marks (`0x401472`) go with section 2 |
| Sea map repeats | W > 2684 or H > 1842 | never drawn larger; the picture is enlarged more |
| Small texts | nothing scales | drawn smaller, enlarged by the presenter |

Seen in pictures at 1920x1080 under wine: town in all seasons, sea map and its left and lower edge, sea battle (from a save; map edges, options and back), siege save, night, event films, town hall and
church, fast forward, the first tutorial with its marks, load from a running game, quit to the menu, 26 visits to the options (private memory 288 MB after 12, 292 MB after 26). Town at 1366x768, 1280x800,
1024x900, 968x606, 1450x900, 2048x1152, 2294x960, 2560x1080 and 2562x1441; sea map at 1280x720. **Not seen:** fighting in a town (raid), statistics, hall of fame, multiplayer beyond its menus (800x600, not touched), hours of play, Windows.

Still open: water ripples may thin out on large water (at most 4000 active blocks of 8 x 8 pixels, `water_ripple_activate_block@0x59e290`; dropped, not overrun; read).

Work of the game's thread per turn (`[display] pace_log = on`), save "storm", Luebeck in January, 60 turns a second, on a machine with a load of 40, so only the relation counts: town 7.6 to 9.0 ms at 1920x1080 against
5.0 to 7.6 at 1280x1024, sea map 5.0 against 3.2 to 3.7. Of that about 2 ms at 1920x1080 are the copy of the finished picture for the presenter: whole, every turn, whether something changed or not.

## Limits

- **Memory:** no buffer sized for 1280x1024 was found. The scroll buffer (`scroll_buffer_resize@0x5860d0`), the height fields, block bits and offset tables of the water
  (`water_ripple_set_size@0x59da40`), the list of tall sprites (`0x590f30`) and the sea map's dirty list (`0x453e30`) are allocated by size or grow. The SGL's own
  clipper lists were not checked.
- **Town map:** 128 x 226 cells of 34 x 22 / 2 pixels: W <= 4619, H <= 2517 before the map is smaller than the view (read).
- **Safe today:** W <= 2684 and H <= 1842 (set by the sea map; the highest seen in pictures is 1440). Smallest: 800x600, below that the panel and the trade window do not fit.
- **Speed:** the CPU draws every pixel. rhost under wine in a new game, on a machine loaded by other work, so only the order of size counts: 5.5 ms a frame at 1280x1024,
  9 to 16 at 1920x1080, 14 at 2560x1440, 26 at 3440x1440. The game's slice is 20 ms, so 3440x1440 needs a faster renderer.
- The size changes the random numbers drawn (the random state differs between sizes at the same frame), so a recorded game does not replay the same at another size.
