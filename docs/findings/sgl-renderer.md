# The SGL as `Patrician3.exe` uses it: loading, per-frame path, textures, fonts

The exe's side of Ascaron's renderer library `ddraw_Dll.dll` ("SGL", `sgl_*` exports), read from the disassembly of both binaries and measured on
retail. `ddraw_Dll.dll` is **not** Microsoft's `ddraw.dll`. DLL internals (objects, present, clipping): [`ddraw-dll.md`](ddraw-dll.md). The
pixel loops: [`sgl-asseg.md`](sgl-asseg.md). The `ddraw.dll` underneath: [`gog-ddraw-wrapper.md`](gog-ddraw-wrapper.md).

## Loading

`sgl_load_settings@0x4bc010` reads `gl.cfg` (key `DLL`, default `ddraw_dll.dll`) and `game.ini` (`FullScreen`, `ForceRedraw`, `UseFlip`, sound and
screen values). `sgl_boot_hardware@0x4bc680` calls `sgl_load@0x4bad00(name)`: `LoadLibraryA`, then `GetProcAddress` for 180 names, then
`sgl_init_hardware@0x4bb570`. The table is at `0x6bbc28`, 68 bytes per record:

| offset | size | field |
|---|---|---|
| +0x00 | 4 | address of the `.data` slot that receives the function pointer (`g_imp_sgl_*` in `kb/`) |
| +0x04 | 64 | export name, NUL-terminated |

The exe calls the renderer through small thunks `sgl_*@0x4bb000..0x4bbb40`, one per slot. A missing export shows a message and fails the load.
The DLL exports 198 names, so 18 are never resolved.

## Bring-up (`app_init_instance@0x463240`, [`winmain-and-bootstrap.md`](winmain-and-bootstrap.md))

| step | call | note |
|---|---|---|
| 1 | `sgl_boot_hardware@0x4bc680` | load and `sgl_InitHardware()` |
| 2 | `app_main_window_create@0x4c0a20` | window; client size 0,0 (= the desktop) in full screen |
| 3 | `archive_open@0x4bc880` | the `sgl2d` archive container |
| 4 | `sgl_get_rect_clipper@0x4bb520` | one clipper into `g_clip_region@0x6dcd20[0]` |
| 5 | `set_display_mode@0x4bccc0` | `sgl_InitScreen` the first time, `sgl_SwitchScreenMode` later; then `sgl_SetScreenDimensions(0, 0, w, h, 1.0f, 1000.0f)` and clipper reset |

`sgl_InitScreen(HWND, int fullscreen, char *device, int *dims)`: `fullscreen` is `g_display_settings+0x20` (`0x6dcb90`, **1 = full screen**, forced
to 1 by InitInstance), `device` is a string from the display options that selects the DirectDraw device, `dims` is `{800, 600, 16}` (width, height,
bits) at `0x6dcb78`.

`g_display_settings@0x6dcb70`: +0x00 renderer DLL name, +0x04 device string, +0x08/+0x0c/+0x10 width/height/bits, +0x20 full screen,
+0x24 `g_full_redraw` (`ForceRedraw`).

## Per-frame render path

`main_loop_body@0x4b8a40`, one call per frame:

1. `sgl_SetActiveClipper(clipper)`, then `sgl_Set2dClippingMode(2)` (dirty rectangles through the clipper) or `(1)` if `g_full_redraw`.
   With mode 0 the rasterizer is not clipped by either.
2. Message pump, then `frame_limiter@0x4bd180`.
3. The top screen ticks. Views and the mouse cursor add their dirty rectangles to the clipper (`sgl_AddClipRect_r`).
4. If the screen list's draw flag is set: `sgl_SetZoomFactor(400, 400, 1)`, `sgl_ClearBuffer(2, 0, 1.0)`, `sgl_Begin3D()`.
   Mode 2 clears no colour, so the old picture stays outside the dirty rectangles. `Begin3D` and `Finish3D` are empty (one `ret`).
5. Every screen draws; the cursor is drawn last.
6. `end_of_frame@0x4b8ff0`.

`end_of_frame`:

| call | effect |
|---|---|
| `++g_frame_count@0x6dccec` | second increment of the frame (the limiter does the first) |
| `sgl_SetRenderSource(-1)`, `sgl_SetRenderDest(-3)`, `sgl_Blt_RC(0)` | copy the secondary surface to the back buffer, clipped to the dirty region |
| `sgl_SwapBuffer(2)` | present: back buffer to primary, then wait for vertical blank |
| screenshot, if its keys are down | see below |
| `sgl_ResetClipper()` | empty the dirty region |
| `g_clip_index@0x6dcd04` | advances modulo 1: there is one clipper |

The game presents with `sgl_SwapBuffer`; it never calls `sgl_Flip`.

The town view draws its tiles into an offscreen scroll buffer (`scroll_buffer_*`, cleared by `scroll_buffer_fill_black@0x5861c0`) and copies that to the
secondary surface. On top of that, `water_ripple_apply_to_surface@0x59e8e0` locks the secondary surface and shades and shifts pixels by the slope of a
height field.

## Built-in BMP capture

In `end_of_frame`, when both `g_keys_a@0x6dcbd1` and `g_keys_b@0x6dcc13` are non-zero (entries `VK_CONTROL` and `'S'` of the key state array at
`0x6dcbc0`, so **Ctrl+S**): clear both, `CreateDirectoryA("grabs")`, `sgl_GrabScreen(2, NULL)`, and add the time it took to `g_time_base@0x6dccfc`
so the next frame does not see it.

`sgl_GrabScreen(format, char *name)` (`0x501a390`) saves the **back buffer**. With `name == NULL` the file is `grabs/Grab_NNNN` (a per-process
counter); the extension follows the format.

| format | file |
|---|---|
| 1, 2 | BMP, 8-bit palettized / 24-bit (the game uses 2) |
| 3, 4, 5, 6 | TGA, 8 / 16 / 24 / 32-bit |
| 110, 120 .. 200 | `.jpg` extension |
| other | no file was written for 0 and 7 |

## Surfaces as arguments

`sgl_SetRenderDest` and `sgl_SetRenderSource` take a surface pointer or an index, and return the previous one. Indices are listed in
[`ddraw-dll.md`](ddraw-dll.md) (`-1`/`-4` secondary, `-2` screen, `-3` back buffer, `0` primary).

| call | meaning |
|---|---|
| `sgl_DrawBitmapRect(src_x, src_y, dst_x, dst_y, w, h)` | copy from the source surface |
| `sgl_StretchBitmapRect(src_x, src_y, dst_x, dst_y, src_w, src_h, dst_w, dst_h)` | the same with independent sizes |
| `sgl_FillSolidRect(x, y, w, h)` | in the constant colour |
| `sgl_SetTextMode(mode)` | anchor of `sgl_DrawText(x, y, str)`: 2 = x is the right edge, 3 = x is the centre, else left (the game passes 1) |

## Bitmap-draw vtable dispatch

Both bitmap calls go to slot 15 (offset `0x3c`) of the **destination** surface's table (`0x5014740` for the secondary), with eight arguments
`(src_x, src_y, dst_x, dst_y, src_w, src_h, dst_w, dst_h)`; `DrawBitmapRect` passes `w, h` twice. So eight arguments are enough to reproduce either call.

## Texture blend-mode byte at `+0x37`

The blit takes its blend mode from the **source** texture: `1` normal (colour key or source alpha, chosen by the texture flags), `2` multiply,
`3` add, `5` multiply x 2, anything else a plain copy. The texture flags at `+0x34` are the loader's flags argument (plus `0x40`).
A texture loaded with flag bit 0 and no mode gets mode 1. The tile sprites are loaded by `sprite_texture_load@0x54f330` with flags `7` (with colour
key) or `3` (without).

`sgl_SetBlendMode(m)` writes the byte of the **primary** surface, which only fills and lines read; it has no effect on bitmap blits.

## The blend kernels

The DLL does blend by source alpha: there are kernels for it, 32-bit and palettized, plain and stretched. Which entry a blit takes depends on the
mode, the texture flags, the constant colour and whether the source has a palette: table in [`sgl-asseg.md`](sgl-asseg.md). The kernels are
hand-written code in the DLL's writable `ASSEG` section, not generated at run time.

## Textures and archives

A table of 2048 slots at DLL `0x506e9b0` holds textures loaded by slot: `sgl_LoadTexture(name, slot, flags)`, `sgl_LoadTextureImage(name)` (several
pictures, slots taken from the file), `sgl_GetTexture(slot)`. The exe mostly uses `sgl_LoadMemoryTexture(name, flags)`, which returns a pointer
(two arguments, although a decompiler may show one).

| exe wrapper | does |
|---|---|
| `load_memory_texture@0x4bca00(name, flags)` | selects the game archive, `sgl_LoadMemoryTexture`, restores the archive |
| `load_texture_image@0x4bcb90(name)` | `sgl_LoadTextureImage` with the current archive, then with `g_archive@0x6dccc8` |

The engine's own texture cache by id is described in [`winmain-and-bootstrap.md`](winmain-and-bootstrap.md).

## Font loader (`gfx_font_load@0x4c1230`)

InitInstance loads six fonts, 168 bytes each, at `g_fonts@0x6dcd28`, from `scripts\fonts.ini` (in the `.cpr` archives):

```ini
[Font0] Params=15 16 0   Font=fonts/tiepolo_black16.aim
[Font1] Params=15 16 0   Font=fonts/tiepolo_bold16.aim
[Font2] Params=19 20 0   Font=fonts/tiepolo_black20.aim
[Font3] Type=Kerning Params=26 24 0  Font=fonts/elgreco24.aim
[Font4] Params=25 24 0   Font=fonts/tiepolo_bold24.aim
[Font5] Params=80 75 0   Font=fonts/elgreco72.aim
```

`Params` = cell width, cell height, baseline adjust. `Type` is proportional (default), kerning or fixed; `SpaceWidth` defaults to 4. The atlas is
loaded with `load_memory_texture(name, 3)` and a `Charset` string from the ini names the glyphs in atlas order.

| constructor | arguments | stack |
|---|---|---|
| `sgl_MemoryFont_CreateProportional` / `CreateKerning` | charset, texture, cell_w, cell_h, baseline adjust, space width | 6 (`ret 0x18`) |
| `sgl_MemoryFont_CreateFixed` | charset, texture, cell_w, cell_h, advance | 5 (`ret 0x14`) |

The DLL builds a 256-byte character-to-glyph table (`0x500ec60`, `__thiscall` with the charset on the stack; it stops at the number of cells in
the atlas), then measures each glyph's width as the rightmost column with a non-zero colour (`0x500e7e0`).

| font object | field |
|---|---|
| +0x04 / +0x08 | cell width / height |
| +0x10 | glyph count |
| +0x14 | width per glyph |
| +0x18 | kerning table, indexed by current glyph x count + next glyph |
| +0x1c | atlas texture |
| +0x20 | character to glyph, 256 bytes |
| +0x120 / +0x124 | baseline adjust / space width (fallback for narrow glyphs) |

`sgl_DrawText` draws one blit per character from the single-row atlas (`0x500edb0`). `gfx_font_draw@0x4c1780(slot, dest, x, y, str, mode)` sets
destination, font and text mode and restores the destination; the caller sets the constant colour. `gfx_font_text_width@0x4c1b20` measures
with `sgl_StrLen`.

## What the game never uses (`tools/port/dead.py -t sgl -l`)

Half of the DLL has no caller in the game. The larger pieces:

- **The 3D scene** (`0x5028de8..0x502e6f4`: objects, lights, sorting, hand-written triangle loops with arguments in esi / edi / ebp, plain and SSE).
  `sgl_CreateWorld` and `sgl_SetActiveWorld` have no caller, so the world `0x506e928` is always 0; `sgl_DrawScene`, which the game does call,
  returns at once. The C generated for these functions reads registers nobody sets and could not work; nothing gets there.
- **Polygons** (`sgl_2dPoly*`, `sgl_3dPoly*`, slots +0x70..+0xac of the renderers' tables, `0x5026780..0x5028b00`): exported, never called by the exe
  or `VTO.dll`.
- TrueType fonts, texture saving, the state dump.
