# The GPU renderer: a mirror of the SGL, and what the player gets from it

Design of 2026-12-23. Facts and numbers: [`findings/sgl-census.md`](../findings/sgl-census.md). Prototype: `loader/display/mirror/` (test programs, not part of `winmm.dll`). Why the original renderer stays: `loader/README.md`.

**Verdict: feasible, and pixel equality is reached.** 481 short recordings from 14 games (town with scrolling and ripples, battle, siege, storm, winter, sea map, windows,
statistics, menus, loading) were drawn again by Direct3D 11 and compared with the SGL's surfaces and with the screen: 1,443 frames, 3.5 billion pixels, all 32 bits, **0 differ**. Compared are 15 of the 45 entries, among them all that the census
counts often; the rare rest (blend by a mask, stretched blend, add of 32 bits) uses the same formulas and was not seen in a listed recording.
The one part a shader cannot repeat is the ripples (read from the surface being written); at scale 1 they are uploaded. Not measured: time on a real graphics card (everything ran on software Direct3D under wine).

**State (2026-12-23): the mirror at scale 1 is in the loader**, `[display] renderer = mirror | check`, off by default: [`loader/docs/display.md`](../../loader/docs/display.md) "The mirror". All 45 entries are proven equal, stretched, smooth and
multiplied (quirk 119) ones included. The prototype below stays as the census tool (`record.c`).

## How the prototype draws
A **compute shader** (feature level 11.0) walks, for each pixel, through the list of calls that touch its tile of 16 x 16, in the game's order, with the SGL's own integer formulas (`mirror.hlsl`, 60 lines of arithmetic).

- Blending units are not used: they round, the SGL cuts (`s c >> 8`). With a blend that rounds, the same comparison fails on 18,000 to 45,000 pixels a frame, so the test sees such things.
- One dispatch draws everything until a surface is read that has been drawn into: 2 to 3 dispatches a frame.
- All pictures and palettes lie in one buffer, all targets in another: nothing is bound per call. 8-bit pictures stay 8 bits.
- A call is 96 bytes; with the tile lists 0.15 to 0.25 MB a frame. Lines become one rectangle per run, uploads a copy.

To run it: `nix develop --command make -C loader/display/mirror`, then `rhost.py run SCEN --target wine --extra="--attach Z:/DIR/record.dll"` with a `record.ini` (`auto 20`) beside the DLL, then `wine replay.exe stream_N.bin`
(needs a display; Xvfb and software OpenGL do). The recordings hold pictures of the game: they stay out of git.

## Parts
**Where to hook.** `ddraw_Dll.dll`, base from `GetModuleHandle` (both editions have this code at the same offsets):

| place | what it gives |
|---|---|
| 45 entries of ASSEG: `508d410 + 18 i` (21), `50931ff + 18 i` (19), `5097c4a + 18 i` (3), `50921fb`, `5091154` | every pixel drawn, text too; all arguments are globals from `508d018` on, the kind of blend is already decided |
| `506e980`, `506e984` | source and destination object |
| `sgl_LockTexture@501d630` (flag bit 1 = writes), `sgl_UnlockTexture@501d650`, `sgl_ChangePalette@501d610`, `sgl_FreeMemoryTexture@501d070`, `Resize@5013800`, constructor of all surfaces `5012e60` | contents that change |
| `50019f0` in `Blt_RC`; `Blt` of our own `ddraw.c` | dirty rectangles to the back buffer; the shift when the town scrolls |
| `town_view_draw@588880`, `ui_nav_map_draw@44ab70`, entry and exit | the world in the stream of calls |

**Stream.** The game's thread appends calls to a frame packet and copies a picture into it at first use or after a change (then it may be freed). At `end_of_frame` the packet goes to the present thread; two in flight, the game waits
for the third. Consecutive calls that differ in the clip rectangle only are one blit: merged for scale 2 and more.

**Pictures.** Key: address of the pixels, size, and a version that each notice above raises. Proven sufficient: every source hashed in every frame of three long games (town, sea map, siege), 0 changes without a notice, once the constructor counts as one
(without it, thousands: a new surface at the address of a freed one).
Budget 128 MB on the card, least recently used out; nothing kept in the process besides the packets (2 GB limit).

**Targets.** One per SGL surface that is drawn into: secondary, scroll buffer, menus made in textures, and the back buffer (it is not a copy of the secondary: census). Self-copies go through a scratch target.

**Differences and the way back.** While the CPU still draws, its changed rectangles are uploaded once a second, a shader counts unequal pixels, one number comes back. Above 0: log line with frame, rectangle and the calls there, the CPU's picture is
shown from the next frame on, the mirror starts anew from uploaded surfaces; after the third time it stays off until the next start. Lost device or no level 11.0: CPU's picture. In the recorded games every frame is compared.

**Ripples.** Scale 1: upload of the changed pixels (680 a frame in town, 4,500 in battle). Scale 2 and more: the height field's active blocks go up and a shader reads from a copy: looks alike, is not equal, and needs no equality there.

## On top of it
- **Scale N.** The same lists with every rectangle times N. A picture without a larger version is repeated, so nothing changes; one with a larger version is sampled from that.
- **Text.** Glyphs are blits from six atlases (`g_fonts@6dcd28`). Larger atlases with the same cells make sharp text with the original's widths and line breaks. First thing worth having at 4K.
- **Larger pictures.** `openmare\pictures\NAME.png`, found by the name given to `sgl_LoadMemoryTexture` (loaded pictures) and the size; made on the player's machine by a tool that reads his archives and enlarges, never distributed. Palettes that change
  (season, owner's colours) need one enlarged index picture or one picture per palette: to be decided on the first building.
- **World apart from interface.** World calls go to a target of their own, composed below the interface. Since interface colours are blended over the world's, this needs the whole interface drawn in every frame: the game does that itself with
  `g_full_redraw` = 1. That is 1,000 to 1,600 calls and 2.2 million pixels a frame, little for a card, too much for the CPU at large sizes: from here on the CPU draws nothing, and the check becomes a mode for tests.
- **Zoom in**: the world's target enlarged, by pictures of scale 2 where they exist. **Zoom out**: a larger view (`set_size_xyz@598700`), the town's code fills it. The calls are clipped to the secondary, so the view needs a larger
  surface: while `town_view_draw` runs, `5080b38` (secondary) and the clipper point to one of the view's size. **Untried, the riskiest part left.** Limits: town map 4,352 x 2,486 pixels, sea map 2,400 x 1,800. `window.c` maps the mouse by region.
- **Scrolling at the screen's rate**: by the pixel as below; between two turns the present thread can shift the finished world by the rest.

## By the pixel on the CPU: the cheap way, tried
No renderer needed, no larger back buffer, no shift at the copy. `mirror/shift.c` scrolls the town by single pixels with the original's code; the core is there, what is left is below.

1. Keep a rest X (0..33), Y (0..21) beside the cell. After every change: origin `+0xc650 = 34 (col + 1) - 17 + X`, `+0xc654 = 21 + 22 (row / 2) - 11 + Y` (from the fields, see `place`).
2. Around the five functions that walk over cells (`590f30`, `591440`, `591c50`, `590e20`, `592000`): corner `+0x14`, `+0x18` minus X, Y; size `+0x2c`, `+0x30` plus X, Y; origin minus X, Y. Undo afterwards.
3. Around `town_view_handle_mouse@592e60`, which shifts back buffer, scroll buffer and ripples by "cells scrolled x size of a cell": size of a cell (`+0x510`, `+0x4d4`) = 1, cells now and before (`+0xc640..c64c`) = origin now and before. Undo.
4. Replace `town_view_scroll_step@58e440` (ten calls in `town_view_tick`): move the place by speed x time, 2,720 pixels a second across and 1,760 up and down (today's), split it into cell and rest, keep today's limits (one column and two rows
   less at the far ends, for the larger view), mark the view dirty (`4b9650`).
5. **Left to do:** the functions that turn cells into places for the mouse and for dirty rectangles (`building_at@58d500`, `creature_at@58d250`, `clear_sprite@58dd70`, `put_tile@58e180`, `set_cursor_mode@58cc90`, `draw_highlights@593880`): most add
   the view's corner and need step 2; clicks on buildings at a rest of 20, 15 are the test. `set_scroll@590ae0` (minimap, centring) sets the rest to 0. Ripples while scrolling. With X = Y = 0 nothing differs, so the recorded games stay the test for "off".

The sea map already moves by whole pixels.

## Order of work
| step | the player gets |
|---|---|
| 1. Pixel scrolling on the CPU, as above; switch `[display] scroll = smooth` | the town glides at the screen's rate |
| 2. Mirror at scale 1 in the loader, off by default, checked over all recorded games; then scale N with larger **font atlases** | sharp text at 1440p and 4K |
| 3. Full redraw on the card, CPU renderer idle | 3440x1440 and 4K game screens at full speed |
| 4. World in its own target; zoom in, then out | the wheel zooms the town, then the sea map |
| 5. Larger pictures: tool, folder, buildings first | the town in fine detail |

Step 2, first half done. For scale N: `mirror_card.cpp` multiplies rectangles, lines and target sizes (the packets stay as they are), the shader divides positions by N; the targets then need N x N the room and may no longer fit into one buffer of
128 MB (screen and scratch target can become buffers of their own); clip rectangles of one blit that follow each other are one blit; font atlases are found by the texture at `+0x1c` of the six fonts.

## Looked at and left
| instead | why not |
|---|---|
| a new SGL DLL from scratch | 180 exports, fonts, archives and objects for the same pixels; the 45 entries are below all of that |
| enlarging the finished picture | that is `filter = sharp` today; it cannot know text from sprites, nor zoom out |
| triangles and blending units | rounding differs, order needs a draw call per change of blend; reading the target in a pixel shader needs level 11.3 |
| view one cell larger, shifted at the copy | the panel and windows lie in the same surface and would move along; step 2 above does it at the source |
