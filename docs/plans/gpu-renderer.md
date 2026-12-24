# The GPU renderer: a mirror of the SGL, and what the player gets from it

Design of 2026-12-23. Facts and numbers: [`findings/sgl-census.md`](../findings/sgl-census.md). Prototype: `loader/display/mirror/` (test programs, not part of `winmm.dll`). Why the original renderer stays: `loader/README.md`.

**Verdict: feasible, and pixel equality is reached.** 481 short recordings from 14 games (town with scrolling and ripples, battle, siege, storm, winter, sea map, windows,
statistics, menus, loading) were drawn again by Direct3D 11 and compared with the SGL's surfaces and with the screen: 1,443 frames, 3.5 billion pixels, all 32 bits, **0 differ**. Compared are 15 of the 45 entries, among them all that the census
counts often; the rare rest (blend by a mask, stretched blend, add of 32 bits) uses the same formulas and was not seen in a listed recording.
The one part a shader cannot repeat is the ripples (read from the surface being written); at scale 1 they are uploaded. Time on a real card: below, "Order of work".

**State (2026-12-23): the mirror at scale 1 to 4, with sharp letters, is in the loader**, `[display] renderer = auto | mirror | check`; `auto` is the default since it held 144 pictures a second without a difference in both editions on an RTX 5060 (other makers' cards: not tried): [`loader/docs/display.md`](../../loader/docs/display.md) "The mirror". All 45 entries are proven equal, stretched, smooth and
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
for the third. (Merging calls that differ in the clip rectangle only turned out to be unnecessary for scale N: the place in the source does not depend on the clip.)

**Pictures.** Key: address of the pixels, size, and a version that each notice above raises. Proven sufficient: every source hashed in every frame of three long games (town, sea map, siege), 0 changes without a notice, once the constructor counts as one
(without it, thousands: a new surface at the address of a freed one).
Budget 128 MB on the card, least recently used out; nothing kept in the process besides the packets (2 GB limit).

**Targets.** One per SGL surface that is drawn into: secondary, scroll buffer, menus made in textures, and the back buffer (it is not a copy of the secondary: census). Self-copies go through a scratch target.

**Differences and the way back.** While the CPU still draws, its changed rectangles are uploaded once a second, a shader counts unequal pixels, one number comes back. Above 0: log line with frame, rectangle and the calls there, the CPU's picture is
shown from the next frame on, the mirror starts anew from uploaded surfaces; after the third time it stays off until the next start. Lost device or no level 11.0: CPU's picture. In the recorded games every frame is compared.

**Ripples.** Scale 1: upload of the changed pixels (680 a frame in town, 4,500 in battle). Scale 2 and more: the same pixels, repeated. In the zoomed town the card reckons them.

## On top of it
- **Scale N.** The same lists with every rectangle times N. A picture without a larger version is repeated, so nothing changes; one with a larger version is sampled from that.
- **Text.** Glyphs are blits from six atlases (`g_fonts@6dcd28`). Larger atlases with the same cells make sharp text with the original's widths and line breaks. First thing worth having at 4K.
- **Larger pictures.** Planned as a folder that a tool fills from the player's archives; built without either: the card enlarges what is in view with a small network, a slice after each picture shown ([`larger-pictures.md`](../findings/larger-pictures.md)). Season and owner's colours are other contents, so other pieces.
- **World apart from interface.** World calls go to a target of their own, composed below the interface. Since interface colours are blended over the world's, this needs the whole interface drawn in every frame: the game does that itself with
  `g_full_redraw` = 1 (which alone shows nothing: it sets the clip rectangle only, and `Blt_RC` copies the clipper's dirty rectangles, of which there are none then; one dirty rectangle over everything does both). That is 1,000 to 1,600 calls and 2.2 million pixels a frame, little for a card, too much for the CPU at large sizes: from here on the CPU draws nothing, and the check becomes a mode for tests.
- **Zoom in**: the world's target enlarged, by pictures of scale 2 where they exist. **Zoom out**: a larger view (`set_size_xyz@598700`), the town's code fills it. The calls are clipped to the secondary, so the view needs a larger
  surface: while `town_view_draw` runs, `5080b38` (secondary) and the clipper point to one of the view's size. **Done for the town, without a larger surface**: the CPU leaves the calls out, so only the size the surface *says* it has matters. Limits: town map 4,352 x 2,486 pixels, sea map 2,400 x 1,800. `window.c` maps the mouse by region.
- **Scrolling at the screen's rate**: by the pixel as below; between two turns the present thread can shift the finished world by the rest.

## By the pixel on the CPU
Done without a renderer: `loader/display/scroll.c`, `[display] scroll = smooth`; which functions had to know, and the evidence: [`town-scrolling.md`](../findings/town-scrolling.md). `mirror/shift.c` is the first prototype
(it misses the weather's walk over the cells and puts ships a rest beside their names; not to be built upon).

The sea map already moves by whole pixels.

## Order of work
| step | the player gets |
|---|---|
| 1. Pixel scrolling on the CPU: **done** | the town glides at the screen's rate |
| 2. Mirror at scale 1 in the loader, checked over all recorded games; scale N with larger **font atlases**: **done** | sharp text at 1440p and 4K |
| 3. Full redraw on the card, CPU renderer idle | 3440x1440 and 4K game screens at full speed |
| 4. World in its own target; zoom in and out: **done**, town and sea map (`loader/docs/display.md` "Zoom") | the wheel zooms the town, then the sea map |
| 5. Larger pictures, made on the player's card while he plays: **done** (`loader/docs/display.md` "Larger pictures") | the town, the sea map and the windows in fine detail |
| 6. The world at the screen's own pixels, whatever the interface size: today `interface` = 1.5 on 1920x1080 is a game of 1280x720 enlarged, the town too; the world's target would be put into place at the screen's size, after the interface has been enlarged | sharp town beside large letters. **After the first release**: since step 5 the town at 1.5 is drawn 2 times as large and reduced to the screen, so what is left to gain is that one reduction |

Step 2, evidence (RTX 5060, Windows 11, unless noted): `shader_check`, 45 entries on random input, N = 1 to 4: 1.7 billion pixels, 0 wrong. The game with `check` and `sharp-text = off`, each frame compared at scale 1 and at scale N: about 17,000
frames at N = 2 (town, windows, menus), 10,000 at N = 3, 10,000 at N = 4, 5,600 with the town moved by single pixels; four recorded games at N = 2 under wine, 9,179 frames: 0 differ. A town frame until the card is done: 0.1 ms at scale 1, 0.3 at
1920x1080 x 2, 0.45 at 960x540 x 4; everything drawn, 1920x1080 x 2: 1.3 ms. Private memory of the game 130 to 260 MB.

For step 4 the world's calls need a target of their own size, drawn between entry and exit of `town_view_draw` / `ui_nav_map_draw`; the lists, the scale per target (today one N for all) and the large buffer are there. The interface has to be drawn whole
in every frame for that: one dirty rectangle over everything a turn. The letters' method would also do for frames and icons with an alpha channel; not tried.

**The sea map: done** (`loader/docs/display.md` "Zoom on the sea map"). What was found on the way: names and marks are drawn, not part of the map's picture, from one table of places per town (`6ddb90`, 52 bytes each: dot, name, marks, ships' label, harbour); its dirty list does not matter, since everything is drawn
in every turn; the masks of the ships (`448cd0`) are asked in the view's pixels, so ships are zoomed like the ground and only their flags keep their size. Ships and storms lie over the marks and need a layer of their own: drawn over black and over white, every blend of the SGL can be laid over anything afterwards.

**Ripples in the zoomed town: done** (`loader/docs/display.md` "Zoom"). `59e8e0`: for each pixel of the active blocks, from the bytes h of a height field: dy = h(below) - h, dx = h(right) - h; the pixel at (x + 2 (dx / 4), y + dy / 2), less dy in each colour, limited to 0..255. The shader does the
same from an untouched ground; the scratch target is large enough because it holds the finished blocks one behind the other, not the ground. The field did not cover a view larger than the screen: it had to be made larger, and three comparisons with the screen's height in what makes ripples led
to the view's. `shader_check`: 6.2 million pixels against the loop in C reading from a copy, 0 wrong (RTX 5060 and wine).

RTX 5060, 1920x1080, 144 turns: town at 0.5: 144 pictures a second, 3,070 calls and 0.3 MB a frame, 0.13 ms of the game's thread for listening; at 2: 544 calls, 0.03 ms. Private memory 170 to 210 MB, as at zoom 1.

## Looked at and left
| instead | why not |
|---|---|
| a new SGL DLL from scratch | 180 exports, fonts, archives and objects for the same pixels; the 45 entries are below all of that |
| enlarging the finished picture | that is `filter = sharp` today; it cannot know text from sprites, nor zoom out |
| triangles and blending units | rounding differs, order needs a draw call per change of blend; reading the target in a pixel shader needs level 11.3 |
| view one cell larger, shifted at the copy | the panel and windows lie in the same surface and would move along; step 2 above does it at the source |
