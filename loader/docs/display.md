# The display part: picture, window, mouse, films

Code: `loader/display/`. The 2003 renderer (`ddraw_Dll.dll`, "SGL") goes on drawing on the CPU; everything between it and the screen is ours. GOG's `ddraw.dll` and Windows' DirectDraw are not used,
in either edition.

## Settings: `openmare\settings.ini`, section `[display]`
| key | values (first = default) | what |
|---|---|---|
| `mode` | `borderless`, `window` | over the whole monitor at the desktop's size, no mode switch; or an ordinary window. **Alt+Enter** switches and is remembered |
| `monitor` | `0`, `1`, `2` .. | the monitor for the start: 0 = the main one, else its number in Windows' list. Alt+Enter uses the one the window is on |
| `size` | `auto`, `original`, `WxH` | what the entry "1280 x 1024" of the game's options is. auto: the monitor, or the client area of the window, divided by `interface`. original: 1280x1024. WxH: the game draws exactly that, 800x600 to 2684x1842. Acts when a game is entered or the options are left; the first start with the loader chooses this entry (`size_row = taken` remembers that; without the line it is chosen again) |
| `interface` | `auto`, `1` .. `3` | how much the finished picture is enlarged. auto: the smallest step (1, 1.25, 1.5, 1.75, 2, 2.5, 3 ..) at which the game is at most about 1200 high and not larger than its sea map: 2560x1440 is drawn as 2048x1152, 3840x2160 as 1920x1080, 3440x1440 as 2294x960. With `filter = integer` whole steps only |
| `filter` | `sharp`, `integer`, `smooth` | sharp: the picture's pixels stay sharp squares at any scale, only their seams are mixed. integer: whole multiples only, with wider black bars. smooth: bilinear |
| `scroll` | `smooth`, `original` | smooth: town, harbour and battles glide by single pixels, at the original's speed, and may stand between two cells. original: whole cells of 34 x 22. Acts at once |
| `zoom` | `on`, `off` | the wheel over the town: larger up to 3 times, smaller down to half; over the sea map: up to 3 times, down to the whole map; each keeps its own; **Home**, Ctrl+0 or a click with the wheel: back to 1. Needs `renderer` other than original, for the town also `scroll = smooth`. Off: nothing of it is hooked (from the next start, if it was on). See "Zoom" |
| `pictures` | `fine`, `original` | fine ("Pictures" on the options page, acts at once): where the picture is enlarged (scale 2 and more) or the town or sea map is zoomed in, the game's pictures get clean lines, some seconds after they come into view; a cubic curve until then. Needs what `renderer = auto` needs, not with `filter = smooth`. A card that is too slow keeps what there was, and the log says so. original: every pixel of 2003. See "Larger pictures" |
| `fps` | `auto`, `50`, `60` .. `360` | turns of the game a second. auto: the monitor's rate. Under Wine and Proton, which always say 60, it is measured (`display.c`, `measure`): the smallest multiple of the screen's real rate from 50 on, so 80 at 40 Hz |
| `slow-card` | written by the loader | the name of a graphics card that did not keep up eight times within minutes: `auto` does not try it again until the player touches "Letters" or "Zoom" |
| `vsync` | `on`, `off` | off: shown at once, may tear where the system allows it |
| `pointer` | `system`, `game` | system: the game's pointer as a cursor of Windows, at the screen's rate. game: drawn into the picture, as in 2003 |
| `confine` | `on`, `off` | borderless only: the pointer stays on the picture's monitor while the game has the focus |
| `driver` | `d3d11`, `gdi` | gdi: without Direct3D (also the automatic way out when Direct3D 11 fails; the log says so) |
| `renderer` | `auto`, `original`, `mirror`, `check` | who draws. original: the renderer library on the CPU. auto ("Letters: sharp" on the options page, acts at once): where the picture is enlarged on the monitor, the graphics card (level 11.0) draws it again 2, 3 or 4 times as large, with sharp letters; not with `filter = smooth`, not without a real card. mirror: the card draws it at scale 1. check: that, compared with the CPU's picture in every frame (a test, slow; the others compare about once a second). See "The mirror" |
| `stats` | `off`, `on` | every 10 s a line in the log: pictures drawn and shown, time per picture on the game's thread, memory |
| `window` | written by the game | place and size of the window: left, top, width, height, `max` |

## How it hangs together
| file | does |
|---|---|
| `display.c` | reads the settings; replaces the game's `LoadLibraryA`, so that the SGL and `AIM.dll` get our DirectDraw as soon as they are loaded; `dp_view`: where the picture lies in the window |
| `ddraw.c` | DirectDraw as plain memory, always 32 bits (a "16 bit" mode no longer loses colours). Screen and back buffer share one memory: the SGL's one Blt per picture copies nothing and means "finished" |
| `present.cpp` | a thread with the Direct3D 11 device. Three buffers: the game copies its picture into a free one and goes on, the thread shows the newest. Flip-model swap chain, one picture queued. A lost device is made again |
| `present.hlsl`, `shaders.h` | the shader and its bytecode; after a change `tools/shaders.py` |
| `window.c` | 16 imports of user32 answer the game and the SGL as if the window were a screen of the game's size at 0,0. A window procedure in front of theirs translates the mouse and keeps size, activation and system commands away from them |
| `pointer.c` | makes the cursor from the texture the game would draw, in the picture's scale; follows changes of picture, hot spot and size |
| `mirror.c`, `mirror_card.cpp`, `mirror.hlsl` | the mirror: listener and packets on the game's thread, drawing on the present thread, the shader |
| `mirror_font.c` | the game's fonts N times as large, on a thread of its own |
| `fine.cpp`, `fine.hlsl`, `net.hlsl`, `weights/` | the game's pictures 2 or 4 times as large, made on the card while he plays, with `openmare\pictures.dat` (without it: as `pictures = original`, and the log says so) |
| `film.c` | plays the films one by one through `binkplay.exe`, in a window without a border where the film belongs, over black |
| `zoom.c` | the town larger or smaller: size of the view, glide, mouse, what the interface is told |
| `sea.c` | the same for the sea map |
| `places.c` | what a player can click in the town, a battle and on the sea map, as points of the screen: [`map-targets.md`](../../docs/findings/map-targets.md) |
| `scroll.c` | the town by the pixel: [`town-scrolling.md`](../../docs/findings/town-scrolling.md). `original` hooks nothing |

## Rules worth knowing
- **Mouse.** A pixel of the game goes to the middle of its area on the screen and comes back as itself at every scale from 1 up; below 1 the place set last is remembered. Beside the picture counts as its edge, so the map
  scrolls from the black bars too. The game takes the place of a click from the last movement: `window.c` sends one first if it is missing.
- **Focus.** On Alt+Tab everything pressed counts as released, the pointer is free, and the game's idea of it moves away from the edge so that the map stops scrolling. The game itself runs on, as it always did.
  The click that brings the window back does nothing in the game.
- **Closing.** The game ignores `WM_CLOSE` and crashes after `WM_QUIT` inside a game. The window's button (and Alt+F4) asks, then every loop of the game returns -5, its own answer for "Exit".
- **Films.** Any key or click ends one, Esc all of them. If the player does not start, the game goes on.
- **Dialogs** of Windows get the game's window as their owner and are above it; the counter of `ShowCursor` is left alone, so they have a pointer.
- **Overlay.** `om_overlay(fn)` (`om.h`): drawn over the picture on the present thread, after it, before `Present`.
- **The size of the game** (`size.c`): menus stay 800x600; a running game has the player's size, its frame put together from pieces of the original pictures. How and why: [`screen-modes.md`](../../docs/findings/screen-modes.md).
- Nothing else assumes a size: the picture's comes from the game's `SetDisplayMode`.

## The mirror
Design and what comes on top of it: [`gpu-renderer.md`](../../docs/plans/gpu-renderer.md). The CPU still draws everything too, so its surfaces hold the truth at every moment and any trouble costs one upload.

- **`mirror.c`** hooks 45 drawing entries, Lock, Unlock, ChangePalette, FreeMemoryTexture, Resize, the constructor, `Blt_RC` and the ripples, at the first picture. It alone decides where on the card a picture (store, 128 MB, least recently
  used out) or a surface that is drawn into (targets, 5 screens + 24 MB, 128 MB at most) lies; `mirror_card.cpp` only follows. So nothing has to come back, and after a loss both sides begin with an empty card.
- **Packets**: three of 8 MB, one being filled, two on their way. A frame that needs more goes in parts. The game waits only for the third, 100 ms at most (`check`: 3 s); then the CPU's picture for 1 s, 2 s, 4 s .., after the eighth time until the next start.
- **Never more than two packets with the driver** (`card_free`): it takes work without end and keeps a copy of every upload in the game's memory until the card gets to it. Wine's software Direct3D, a hundred times too slow, had 1.4 GB of them after 20 s of a
  zoomed town, the SGL found no room and stopped with the box "Out of memory": that was the hang, no loop in a shader. Now memory stands still (590 MB there, driver and all), the game notices after 100 ms, and the CPU's picture at zoom 1 is back.
- **Trust.** After every beginning frames are compared until one is right; only then the card's picture is shown and the copy of the CPU's is left out. A difference: a line in the log with the rectangle and the calls there (their
  callers only with `check`), the CPU's picture in the same frame, a new beginning; the third time within two minutes it stays off until the next start. Lost device: the same without counting.
- **The beginning.** All hooks go in at once, before the first picture (`om_hooks_begin`: MinHook lists every thread of the machine for each hook, 48 ms a time on Windows 11; 57 of them were the stall of 2.8 s). The driver makes the
  shaders, and the buffers for each new size, while nobody listens yet (`card_ready`, `card_prepare`); until then the CPU's picture is shown. RTX 5060: no turn above 5 ms in the menu, 19 ms on entering a game at 1920x1080 x 2.
- **Scale N** (2, 3, 4; `scale_for`: the smallest whole number that is not below the enlargement on the monitor). The lists of calls are drawn twice: into the targets of scale 1, which are what is compared with the CPU, and into others N times
  as wide and high, where the shader reckons for the pixel P / N. So everything but letters is the old pixel repeated, ripples too, and clip rectangles need no merging. `present.hlsl` weighs the pixels by area when it makes the
  large picture smaller: that shows what `sharp` shows at scale 1. The large targets take 256 MB on the card (up to 512 for 5K); a card without that room gets a smaller N.
- **Only what is needed** (2026-12-25, everywhere): the finished screen goes into the texture for `present.hlsl` by the tiles that were drawn into (`g_fresh`, `show_tiles`), and tiles without anything enlarged are drawn by the plain shader, which gives the same in two thirds of the time (`NEEDS_LARGE`, `NEEDS_BOTH`).
- **A chip that has to save** (`card.frugal`: memory shared with the processor, as Direct3D says, or a Steam Deck; `[dev] frugal = 0 | 1`): the zoomed view gets as many pixels as the monitor shows, not as the N times larger picture has (at 65 % on the Deck 1 times and not 2), and goes into its place by squares with mixed seams instead of the
  cubic curve, because `present.hlsl` reduces it again; people of the town stay with the curve where a pixel of the game gets less than 1.5 of the monitor's (`NEAR_ONE`, `steps` in `fine.cpp`). Numbers: [`steam-deck.md`](../../docs/findings/steam-deck.md).
- **Letters.** `mirror_font.c`: enlarged with a cubic curve, then six rounds of smoothing, steepening and correcting, until every pixel of the game has its own coverage again: same weight, same cells, same line breaks, even edges. 0.1 to
  0.4 s a font at N = 2, up to 2 s at N = 4, once in a start, nothing on the disk. What was on the screen before is drawn again by one dirty rectangle over everything (`redraw`). Words that are part of a picture (main menu) stay as they are.
- **Switches for tests**, section `[dev]`: `mirror-scale = 1..4` fixes N, also for `mirror` and `check`; `sharp-text = off`: then `check` also compares the large picture with the small one, pixel for pixel.
  `OpenMareShot("FILE.bmp", what)`, exported by `winmm.dll`, from the dev server: 0 = what the card has drawn, 1 = the window, 2 = as 0 with the letters of scale 1.
- **Somebody else who changes the back buffer**: through our `ddraw.c` it is seen by itself (a shift inside it by any number of pixels: `dp_mirror_moved`). Who changes arguments or origin of the ripples (`59e8e0`) puts them back only after `mirror.c`'s hook has run.
- **Tests**: `make -C loader shader-check` makes one `shader_check.exe` for any Windows, no window needed: all 45 entries on random input against the C of `src/p3/manual/sgl_*.c`, then the time of frames like the town's. The recorded games:
  `RHOST_DISPLAY=:N rhost.py run SCEN --target wine --extra="--attach Z:/DIR/winmm.dll"` with `[dev] mirror = on` in `DIR\openmare\settings.ini`: every frame of the secondary surface is compared, the result is in the log there.
  `OM_TEST_WRONG=N` in the environment spoils a pixel before each Nth comparison.

## Larger pictures
Why this way, what else was tried, how it looks: [`larger-pictures.md`](../../docs/findings/larger-pictures.md). `mirror.c` tells the card what a picture is (`M_PICTURE`), where the town's ground lies on the map (`M_GROUND`) and at which scale the zoomed view is drawn (`M_VIEW`); `fine.cpp` does the
rest on the present thread; `mirror.hlsl`, compiled with `FINE`, draws with it. Nothing of it exists at scale 1: what is compared with the CPU stays as it was, and with `pictures = original` the shader of before is used.

| step | what |
|---|---|
| picture | known by a hash of its content, taken from the upload (its own bytes only: what fills up the last four is random). So what is finished stays good after a new beginning of the mirror (size, loaded game), and when a season comes back |
| part, piece | a part is a rectangle as the game draws it. Parts of a picture that touch there and are drawn with the same shift are one piece: a house comes in columns of 17 pixels. A piece that grows is made anew, the old one is shown meanwhile. Pictures above 512 pixels (sea map, rooms): squares of 256 |
| shadows | black with a hard outline: only the network for outlines goes over them, in sheets of their own, 35 times as fast; never more than 2 times as large |
| ground | drawn three times at scale 1: as ever, without its light (`bare`), and the light alone. Squares of 128 pixels of the map, made with the 34 around them that the network sees, so they meet; the light falls on them when the ground is drawn. What is drawn where on the map is remembered: a changed tile makes its square anew, one that keeps changing (surf) is left to the curve by a mark in the highest byte of `bare` |
| sheet | the most wanted pieces (largest, middle of the view, ground first), each with 8 or 12 pixels around it, in up to 352 x 352. New ones are only cut between whole frames |
| work | about 170 dispatches a sheet, as many after each picture shown as fit into 30 % of the time between two (6 ms at most) and leave a quarter of it free beside the picture itself, by timestamps; none while the picture needs it all. The first sheet is a small one: below 0.1 million pixels a second it ends there |
| page | 2,048 x 2,048, R8G8B8A8: 24 of them (384 MB) where Windows gives a program 6 GB of the card, 16 with 3 GB, else 8. 2 times as large for scale 2, 4 times for 3 and 4. The longest unused go out, never what was drawn within a minute (people and trees go through their steps, and it would go round for ever); no room: the curve stays. Nothing on the disk, nothing in the process |
| shown | mixed with the curve for 250 ms. A picture with many parts (people) is shown once all that was asked of it lately is there, or a walking man would change from step to step. What stands still on the screen is drawn again by the game: 32 x 32 cells become dirty rectangles (`fine_cells`, `finer`), asked for until the place has been drawn in its last form, or three times since it could be: what lies partly below the panel never is as a whole |

- **The zoomed view** has targets at a scale of its own then: the smallest whole number that gives the screen all its pixels (4 at most, less if 256 MB do not hold it). Where it has exactly the screen's pixels they are taken as they are. If a quarter of the pictures or more come while the last but one is not finished, for 1.5 s, and the drawing takes more than 60 % of the time between two (a weak card, or one that something else uses), one scale less for two minutes. The time alone says nothing: a chip that saves power lowers its clock until the drawing takes that long (the Steam Deck lost its sharp town that way, 2026-12-24). At `original`, and zoomed out, scale 1 as before.
- **Left to the curve**: smoke, light, fog, stretched pictures, surf, pictures that are written again and again. **Left as they are**: letters, small maps and charts, lines, fills, ripples (moved by whole pixels of the game), films.
- **Houses in the fog** are drawn through a mask: colours from the same pieces, the mask between its four pixels.
- **Tests**: `[dev] slow-pictures = on`: on any card; `busy-card = N`: in N of 16 pictures the card has no time (`soak.py --card --sizes`); `pictures-ms = N`: so many ms after each picture. `shader_check` runs all 45 entries with both shaders. `stats = on`: every 10 s how much was made, in what time, how much room it takes, and what the card needs for a picture. A still screen is final when a dirty rectangle over everything changes nothing but what moves.
- **Without a fast card at hand**: DXVK's `d3d11.dll` and `dxgi.dll` (32 bits, from a Proton) in the test prefix as native libraries, `MESA_VK_WSI_DEBUG=sw`, `display.vsync = off`: the game runs on the computer's own graphics in the hidden display.
- **Measured, 2026-12-24, RTX 5060, 1280 x 720 at scale 2** (the interface at 1.5 on a screen of 1920 x 1080): 2.2 to 2.8 million pixels a second with their surroundings; a town with all steps of its people, trees and waves (7 to 9 million) 10 to 15 s after it was entered, 3 to 4 s of them the card's; 144 pictures a second shown while it works, standing, gliding over the town (142 to 144) and at zoom 150, 200 and 300 %;
  a picture takes the card 1.6 ms at 200 %; the game's thread 35 to 80 us for listening, the present thread 1 %; 165 to 200 MB private memory, 85 MB of pages a town, 290 to 340 zoomed. With another program that took 80 % of the card: 44 to 80 shown at 200 %, with `pictures = original` 63.

## Zoom
A view of a town draws whatever size it is told (`+0x2c`, `+0x30`, scroll buffer), so at zoom Z it is 1 / Z times as large as its place on the screen. `zoom.c` decides, `mirror.c` leads the calls, one shader step (`world` in `mirror.hlsl`) puts the town into its place.

- **Only while zoomed** (`dp_zoom.on`): the calls inside `town_view_draw@588880` go to a target of their own (it and the ground behind it lie behind `m_begin.large` and exist at scale 1 only, but for "Larger pictures"); then `M_WORLD`; then the interface as ever, over it. One dirty rectangle over
  everything in every turn, because the interface is blended over what lies below. At zoom 1 the game draws as without all this, after one turn that draws everything on the CPU.
- **The CPU draws nothing of the town then**: the 45 entries return at once. So a comparison is impossible, and if the mirror breaks the town goes to 1, with the same middle, until the card is trusted again.
- **The way back to 1** (`dp_mirror_back`, both views): the turn draws everything, but no view draws below an open window (`sgl_sub_clip_rect_4i`), and the window is blended over what is there. That is not the same on both sides: the CPU has left the window
  out while zoomed. So the card first takes over the CPU's surface, one upload. Without that the parchment differed by 1 of 255 (its edge by 30), until 2026-12-24: three differences, and the mirror was off for good.
  And the picture on the screen must not be moved: when a view scrolls the game shifts the finished picture and takes that part out of the dirty rectangles (the sea map up to 128 pixels a turn, `4538e0`; the town `592e60`), and what it shifts is no picture at zoom 1. `anew` in
  `zoom.c` and `sea.c` clears the game's own mark for it. The sea map's was missing until 2026-12-24: the zoom ending while the mouse scrolled at the edge left most of the view as it had been before the zoom.
- **When the card gives up** the player is told so in a line (`dp_zoom_gives_up`): at once if it is off until the next start, else after 5 s without it.
- **Clipping**: for the time of `town_view_draw` the SGL clips by a rectangle (mode 1, `506e758`) instead of the clipper, and the secondary surface says it has the view's size (`+0x20`): each blit cuts to that. In the scroll buffer the rectangle is the buffer's (`5864a0`).
- **Mouse**: `town_view_on_mouse@587aa0` gets the view's pixels; its comparison with the screen's height (`587ada`) one with the view's. Who asks for the view's size from outside of 540000..5a0000 (windows that centre themselves, the test what is below the mouse) is told the size on the screen.
- **What is written on the town** (names, icons, tooltips) is drawn after `M_WORLD`, in its usual size, its middle where the zoom puts it.
- **Glide**: 130 ms; the view has the larger of the two sizes meanwhile, the visible part moves with fractions of a pixel, also when scrolling. `om_town_place` speaks of the screen's pixels while zoomed, so dragging follows the hand.
- **Filter**: larger: a cubic curve that stays between its four neighbours; smaller: by area. `[dev] zoom-filter = 1`: sharp squares. Compared by eye on the card at 1.5, 2 and 3: hardly a difference at 1.5; above, the squares break slopes, roofs and faces into steps, so the curve stays. A filter that follows edges was not tried.
- **Ripples**: the CPU still moves the waves; the card shades and shifts the ground by them (`M_RIPPLES`: 9 x 9 heights for each active block of 8 x 8), all blocks into the scratch target first, then into their places, so no block reads what another has written.
  Two dispatches, 0.1 KB a block. The original reads what it has just written, which speckles steep waves; zoomed they are smooth. The field of heights has the size of the view (at 0.5 24 MB) and keeps its waves when that changes (`field` in `zoom.c`). Never more than
  4,000 blocks, as in the original: on a very large view with many ships some waves may be missing. RTX 5060, about 175 blocks: 144 pictures a second at 1.5 and at 0.5.
- **The course of a game**: another zoom draws other random numbers, as another screen size does; in a network game nobody gets out of step: [`town-scrolling.md`](../../docs/findings/town-scrolling.md) "Zoom and the random numbers". `[dev] host-zoom = 50 .. 300`: a recorded game at that zoom, `host-zoom-from = TURN`: from there on.
- **Place**: a new size of the screen, the options, a loaded game keep zoom and middle (`g_left`: the game itself comes back up to a cell beside it). Only failures of the card count towards "it stays at 1" (three within two minutes), not new sizes.
- **After a glide** the game hears again where the mouse is (`dp_mouse_again`), else the tooltip of the building that was there stays. Mods ask the view for its size (vtable +0x44, +0x48), not its fields: those hold the zoomed one.
- **Seen, 2026-12-24.** RTX 5060, 1920x1080, zoom 0.5, 1.5, 2, 3: a building carried and built (at 0.5, right cell), rain, fog, plague and snow, windows and news over the town, sea map and back by double click, options with another size, five saves loaded, the overview window, a film,
  and 960x600 on the 1920x1080 screen (scale 2 and zoom). wine: dragging (100 pixels of the hand are 100 of the ground), W and arrows, Ctrl+0, Alt+Tab, window mode. rhost, without pictures of the zoomed town: a sea battle and a raid on a town with zoom 2 chosen end with the random
  state of zoom 1, and their pictures are whole. **Not seen**: fire, a siege, saving by hand while zoomed (the autosave did), a battle on the card, the red of a forbidden place.
- **Tests**: `tests/zoom.py`: windows open while the zoom begins, glides and ends, every picture compared. `[dev] zoom-test = on`: zoom 1 by way of the target, the CPU draws too; with `renderer = check` every picture is compared. `OpenMareZoom(percent)`, exported, 0 only asks; the town or the sea map, whichever is shown. `[dev] patience = 4000`: for a "card" that is a program; wine's software Direct3D then shows two to four zoomed pictures a second, enough for tests.

## Zoom on the sea map
`sea.c`, with the same target, shader step, glide and rules as the town's (`dp_sea`; never `on` together with `dp_zoom`). The map has 2,400 x 1,800 pixels, so the least zoom is what fills the view: 0.68 at 1920x1080, never below 0.5.

- **Three layers** (`dp_mirror_sea`), in the original's order: map, animals and the circle around a pulled route into the view's own target, then `M_WORLD`; marks straight onto the screen; ships, storms, fog, icebergs. The last ones have to lie over the marks and are blended, so they are drawn
  twice, over black and over white, and the shader reckons from both how much of its own each pixel has and how much shows through (`m_world.over`). Only in the cells of 64 x 64 that something is drawn into.
- **What keeps its size**: all that hangs on a town (dot, name, goods and event marks, ships' label) keeps its distance from the dot: for these four functions the table of places `6ddb90` holds zoomed ones, and the game draws them as at zoom 1 (`flat`). Numbered points of a route, wrecks: their middle goes
  where the zoom puts it. Lines (routes, the rectangle around ships): only their ends move. Flags and arrows of ships: drawn last, beside and above the zoomed ship.
- **Mouse** (`point`): a pixel of the screen becomes one of the view. On a mark it becomes the pixel where the mark would be without zoom, so the game's own code finds it; `dp_mirror_mark_at` knows what the last picture had there. Zoomed in, the ground a mark covered at zoom 1 still belongs to it: the area to
  hit is larger than the mark, never smaller. `4b77f0` answers the code of the sea map so, `4499d0` gets it as an argument; who asks for the size from outside is told that on the screen.
  Read in the machine code of 448c70..45c110: nobody there reads the mouse in another way than by `4b77f0`; those who make a point themselves (the small map, the town's view) give the view's pixels to `455b50`, which is not hooked.
- **Scrolling**: the tick is made to move by a pixel or two, which tells the way; how far is time and zoom, with fractions (`my_preview`, the first thing after it). On the screen it is as fast as at zoom 1. Its two comparisons with the screen's size read ours. The corner always lies on a whole pixel of the screen, so
  marks and map do not tremble against each other.
- **The small map** jumps and draws its frame by the view's fields, which hold the zoomed size: nothing to do but tell it (`frame`).
- **Mods**: `game.sea_place` speaks of the screen's pixels, as `town_place` does; `mods/camera` drags with it.
- **Nothing of the world**: hooked are drawing, the mouse, the view's tick (place only). In a network game others may look at anything at any size.
- **Seen, 2026-12-24, wine, 1920x1080**: the hover of every town in view at 0.68, 0.8, 1.25, 2 and 3 (128 places, none wrong), ships chosen by a click on them and beside them (nothing), by their label at the town, by the rectangle; travelling time, an order to a town, a route of three points, a route pulled; edges, middle button,
  small map; own and others' ships, storm, fog, iceberg over marks; the town and back with a zoom of its own each; a window over the map. RTX 5060: the game's own mouse function and tick asked with the mouse at every fifth pixel of the screen, at all four corners of the map, at 0.68, 1.25, 2 and 3 (1.5 million):
  none past the map; at 1.25 13 of them, on a mark at the lower edge, got no answer: mended, asked again under wine; 144 pictures a second at 0.68, 2 and 3 (75 us of the game's thread and 1,007 calls at 0.68), 180 MB, both editions; ships chosen, convoy flags. At zoom 1 with `check` 5,692 pictures, none different. Two copies in a network game, both zoomed: the same world
  (`tests/network.py zoom`). **Not seen**: a real pirate attack, wrecks, two real machines, another size of the game while zoomed there.

## Tests
`tools/ml.py start gog --wm --screen 2560x1440 --ini 'display.stats=on'`, then `do` with `grab` (with the pointer), `g W H X Y` (click a pixel of the game), `other` (a second program for Alt+Tab).
`OM_TEST_LOST=N` in the environment treats the Nth shown picture as the loss of the device. Exact copy: a screen of 800x600, Ctrl+S in the menu, and the file in `grabs\` must equal the screenshot.
