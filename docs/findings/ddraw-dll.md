# `ddraw_Dll.dll` (the SGL renderer): objects, present, clipping

Internals of Ascaron's renderer library (about 540 KB, MSVC 6), from the disassembly and run-time reads of retail. How the exe drives it:
[`sgl-renderer.md`](sgl-renderer.md). Pixel loops: [`sgl-asseg.md`](sgl-asseg.md).

It exports 198 `sgl_*` functions: flat C entry points over a C++ object model. It draws on the CPU into its own surfaces and uses DirectDraw
(through [`ddraw.dll`](gog-ddraw-wrapper.md)) to put the result on screen. It imports only `DirectDrawCreate` and `DirectDrawEnumerateA` from it.

## Global state

| VA | what |
|---|---|
| `0x506e898` | 2D clipping mode |
| `0x508d084` | clipping enabled (mode != 0) |
| `0x506e92c` | active clipper |
| `0x506e93c` | constant colour |
| `0x506e758..764` | 2D clip rectangle (`sgl_SetClipRect_4i`) |
| `0x506e314..320` | effective clip rectangle of the running draw. Not rewritten on every path, so stale after a call |
| `0x506e960` | dispatch state: +0x20 source surface (`0x506e980`), +0x24 destination (`0x506e984`) |
| `0x5080acc` | colour key for new textures |
| `0x5080b34` | primary surface (index 0) |
| `0x5080b38` | secondary surface: the game draws here |
| `0x5080b3c` | active screen |
| `0x5080b40` | default screen, restored when the active one is destroyed |
| `0x50889ac` / `0x50889b0` | DirectDraw primary surface / its attached back buffer |
| `0x506e9b0` | 2048 texture slots |

`sgl_SetRenderDest` / `SetRenderSource` translate indices in `0x500fd30`: `-4` and `-1` secondary, `-3` the screen's back buffer (screen +0x6c),
`-2` the screen, `0` and other negatives the primary, positive values are surface pointers. `0x500fd80` translates back.

## Object hierarchy

Surfaces share a base class (constructor `0x5012e60`, table `0x5050ad0`):

| offset | type | field |
|---|---|---|
| +0x00 | ptr | vtable |
| +0x04 | int | class: 1 primary, 3 secondary, 4 screen and back buffer |
| +0x08 | u32 | colour key |
| +0x0c..+0x14 | ptr x 3 | list node |
| +0x18 | ptr | pixels |
| +0x1c | ptr | palette (8-bit surfaces) |
| +0x20 / +0x22 | u16 | width / height |
| +0x24 / +0x25 | u8 | bytes per pixel |
| +0x28 | u32 | stride in bytes, rounded up to 4 |
| +0x34 | u32 | flags: bit 0 alpha, bit 5 palette, bit 6 set by Resize |
| +0x37 | u8 | blend mode |
| +0x38 | i16 | reference count |

| object | size | vtable | made by |
|---|---|---|---|
| screen | 0x7c | `0x50512b8` (default screen `0x5050e78`) | `sgl_InitScreen` |
| back buffer of a screen | 0x254 | `0x5051188` (DirectDraw surface class; a subclass `0x5050d70` belongs to the default screen) | `0x5024a20` |
| clipper | 0x70 | `0x5050f64` | `sgl_GetRectClipper` |
| primary | 0x70 | `0x5050ca0` | library init `0x501c450` |
| secondary | 0x48 | `0x5050fc8` | library init |

`Resize` (`0x5013800`) is what allocates pixels: it frees the old buffer and makes a zeroed one, 32 bits per pixel, or 8-bit with a palette when
flag `0x20` is set. There is no 16-bit case. The secondary's slot 5 (`0x501bf60`) clamps both sizes to at least 32 and calls it on a size change.

Slots of the secondary surface's table:

| slot | address | role |
|---|---|---|
| 1 | `0x501bfb0` | acquire as destination or source |
| 2 | `0x501c0e0` | release |
| 5 | `0x501bf60` | resize |
| 15 | `0x5014740` | bitmap blit (both `DrawBitmapRect` and `StretchBitmapRect`) |
| 19 | `0x5014f50` | `Blt_RC` |
| 23 | `0x50152c0` | fill one clipped rectangle |
| 24 | `0x5015330` | `FillSolidRect`: clips and calls slot 23 per region |
| 25 | `0x5015440` | `ClearBuffer` |

Every draw goes through these slots, whether it comes from an export or from inside the DLL (text glyphs use slot 15). The primary's slot 1 returns 0
and its slot 24 does nothing.

## `sgl_dispatch::set_dest` (`0x501dbf0`)

The only writer of the destination global. It releases the old surface, calls the new one's slot 1, and **falls back to the primary** if that
fails (palettized surface, or no pixels yet). Draws to the primary do nothing, so a secondary that was never resized gives a black screen without
an error.

## `sgl_InitScreen` (`0x5019df0`)

`Screen *sgl_InitScreen(HWND, int fullscreen, char *device, int *dims)`, `dims` = `{width, height, bits}`; NULL means 640x480x16 at 60 Hz. Options
read by the DLL can override the values and force full screen on or off.

1. Allocate the screen; slot 47 (`0x5024a20`) stores the window and the device string, makes the back buffer and subclasses the window.
2. Slot 49 takes width, height, bits, full screen.
3. Slot 51, **activate** (`0x5024cb0`, also used by `sgl_SwitchActiveScreen`). On failure the previous screen is restored and NULL returned.

Activate creates DirectDraw if needed (`0x5003280`), sets the cooperative level (`0x5025030`: `0x11` = exclusive full screen, else `8` = normal),
sets the display mode, creates the primary with one back buffer (`0x5025340`, which gets `0x50889b0` with `GetAttachedSurface`), resizes the
secondary to the screen size (windowed: the client size), and binds the back buffer object to `0x50889b0` (`0x50213e0`, stored at its +0x48).

### WS_POPUP takeover

In full screen, activate strips the window styles (`GWL_STYLE & 0xff30ffff`: caption, system menu, sizing frame, buttons;
`GWL_EXSTYLE & 0xfffdfc7e`) and moves the window over the whole desktop. The GOG wrapper does its own takeover on top
([`gog-ddraw-wrapper.md`](gog-ddraw-wrapper.md)).

## Clipping

`sgl_Set2dClippingMode(mode)` returns the previous mode. 0 = off, 1 = the clip rectangle global, 2 = the active clipper's rectangles, 3 = both
intersected. The clip test is `0x5001a90`; `0x5001dd0` steps to the next region, and a draw loops over all of them.

## ClearBuffer (`0x5015440`)

`sgl_ClearBuffer(mode, colour, depth)`: saves blend and clipping mode, and only if `mode & 1` fills the whole surface with `colour` through slot 24.
The secondary has no depth buffer. The game passes mode 2, which therefore clears nothing: it redraws only what changed. The first draw after a
screen change paints the background; later frames may consist of the cursor alone.

## Composite and present

- `Blt_RC` to the back buffer (`0x5003c50`): for a source of class 4 it uses DirectDraw `Blt`. For the secondary (class 3) it locks the DirectDraw
  surface (`Lock`, vtable offset 0x64), converts the 32-bit pixels to the surface's format with AIM, and unlocks (offset 0x80).
- `sgl_SwapBuffer(flags)` (`0x501a1b0`): bit 0 tries a flip; otherwise (and if the flip fails) the screen copies the back buffer to the primary.
  Bit 3 locks and unlocks the back buffer, bit 1 waits for vertical blank. The game passes 2.

The DirectDraw surfaces have the depth of the display mode: 16-bit (565) at 800x600x16, 32-bit in a 32-bit mode. The secondary is 32-bit either
way, so a 16-bit screen loses the low bits only in this last copy, and `sgl_GrabScreen` (which reads the back buffer) shows that.

## Small facts

- `sgl_Begin3D` and `sgl_Finish3D` are a single `ret`.
- The DLL's allocator is `0x50419f6`.
