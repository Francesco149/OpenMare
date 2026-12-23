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
| `vsync` | `on`, `off` | off: shown at once, may tear where the system allows it |
| `pointer` | `system`, `game` | system: the game's pointer as a cursor of Windows, at the screen's rate. game: drawn into the picture, as in 2003 |
| `confine` | `on`, `off` | borderless only: the pointer stays on the picture's monitor while the game has the focus |
| `driver` | `d3d11`, `gdi` | gdi: without Direct3D (also the automatic way out when Direct3D 11 fails; the log says so) |
| `renderer` | `original`, `mirror`, `check` | who draws. original: the renderer library on the CPU. mirror: its calls are drawn again by the graphics card (level 11.0) and that picture is shown; compared with the CPU's about once a second. check: compared in every frame (a test, slow). See "The mirror" |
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
| `film.c` | plays the films one by one through `binkplay.exe`, in a window without a border where the film belongs, over black |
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
- **Trust.** After every beginning frames are compared until one is right; only then the card's picture is shown and the copy of the CPU's is left out. A difference: a line in the log with the rectangle and the calls there (their
  callers only with `check`), the CPU's picture in the same frame, a new beginning; the third time it stays off until the next start. Lost device: the same without counting.
- **Somebody else who changes the back buffer**: through our `ddraw.c` it is seen by itself (a shift inside it by any number of pixels: `dp_mirror_moved`). Who changes arguments or origin of the ripples (`59e8e0`) puts them back only after `mirror.c`'s hook has run.
- **Tests**: `make -C loader shader-check` makes one `shader_check.exe` for any Windows, no window needed: all 45 entries on random input against the C of `src/p3/manual/sgl_*.c`, then the time of frames like the town's. The recorded games:
  `RHOST_DISPLAY=:N rhost.py run SCEN --target wine --extra="--attach Z:/DIR/winmm.dll"` with `[dev] mirror = on` in `DIR\openmare\settings.ini`: every frame of the secondary surface is compared, the result is in the log there.
  `OM_TEST_WRONG=N` in the environment spoils a pixel before each Nth comparison.

## Tests
`tools/ml.py start gog --wm --screen 2560x1440 --ini 'display.stats=on'`, then `do` with `grab` (with the pointer), `g W H X Y` (click a pixel of the game), `other` (a second program for Alt+Tab).
`OM_TEST_LOST=N` in the environment treats the Nth shown picture as the loss of the device. Exact copy: a screen of 800x600, Ctrl+S in the menu, and the file in `grabs\` must equal the screenshot.
