# The in-game minimap

`Patrician3.exe`, `CTownMap` (vtable `0x677ac8`, `town_minimap_ctor@0x59c200`): the picture at the top of the right panel. From
the disassembly; the blend was fitted against a dump of retail's surface.

The terrain picture is **built once, when the town loads**, into a `(2W+1) x H` surface (W, H = map cells: 128x226 gives
257x226). Each frame only composites it, then draws the view box and the ships.

## Build: `town_minimap_build@0x59ceb0`

1. New 32-bit surface `+0x94`.
2. `town_minimap_colour_cells@0x59ca00(0)`: flat colours from the ground grid (`town_view+0xc308`).
3. If the town has a ground picture (`town_view+0xc32c`): stretch it to 257x226 into a work surface (flags `0x5000010`), with
   `sgl_change_texture_flags@0x4bb220` around the stretch; run **every byte** of the work surface through the table at `+0xc4`;
   blit onto `+0x94`.
4. `town_minimap_colour_cells(1)`: flat colours from the sprite grid (`+0xc30c`): roads, walls, buildings, on top.
5. If the surface is larger than the widget (`+0x2c`, `+0x30`), scale it down.

**The blit in step 3 modulates**: `shown = clip(2 * picture * base / 256)` per channel (D3D MODULATE2X), fitted to a mean
error below 1 level. So the picture only supplies mottling; hue comes from the flat colour below. Cells with a sprite have no
mottling. The picture is used bottom-up as stored, with its bytes read as B,G,R. The blend is presumably what the texture flag
call selects (not read in `ddraw_Dll.dll`).

The byte table (from the constructor) clamps contrast: `i < 93: 93 - i/13`; `93..152: i`; `>= 153: i/13 - 103` (mod 256).

### Colours

The build writes surface pixels directly (lock and poke), two per cell, odd rows shifted by one pixel. Cells with tile 0 are
skipped. The class of a cell is the tile sprite's type, `sprite_tile_get_type@0x552ad0` (virtual `+0x50`, the byte at offset 4 of
the `.let` file).

| sprite type | ARGB |
|---|---|
| 0..11, 21, 22, 27, 41, 46..49, 55, 82 | `FF004841` (deep water) |
| 14 | `FF226192` (water) |
| 15 | unchanged |
| 16, 23, 24 | `FFAB9F8C` (road) |
| 18 / 19 | `FF226192` for a town map, else `FF828282` / `FFFFFF00` |
| 20 | `FF1C5D19` (trees) |
| 44 / 45 | `FF0A0099` / `FF930012` |
| 42, 51, 80, 81, 83..105 (buildings) | by owner, the byte at occupancy cell +3: no merchant `FF39342D`; the local player `FF0A0099`; merchant with AI flags `FFFFFFFF`; other merchant `FF93000A` |
| anything else | `FF5A832D` (grass) |

## The ground picture: `iso\towns\<n>.aim`

`town_view_load_ground_texture@0x58f1b0` loads it with `sgl_load_memory_texture` (flags `0x5000010`), only when the byte
`+0xc328` is set:

- n = town id (`+0xc324`) through the table `0x6de4e0` (bit 7 kept); ids past the town count use a pirate hideout's map;
  id 255 uses its own name format.
- season (`+0x504`) 1 or 6: `<n>.aim`. Otherwise `<n>_Winter_<s>.aim` with s = season - 1, trying lower s until a file exists,
  0 meaning the plain file.

Format: `"AIM\0"`, width u32 at `0x2f` (272), height at `0x33` (155), row stride at `0x37`, uncompressed 24-bit pixels in the
last `width*height*3` bytes, rows bottom-up.

## Draw: `town_minimap_draw@0x59c590`

1. Blit `+0x94` (and the second surface `+0xc0`, if set) at (1021,42).
2. View box: colour `0xff646464`, four `draw_line@0x4bd680` calls in blend mode 3. It is **additive**: pixels under it get +100
   per channel, the corners +200.
3. Ships: walk `creature_ship_list@0x6e2d50` (next at +0x30). World position to cell (`town_view_world_to_cell@0x58d030`), then a
   3x3 square in colour `ship+0x34` at
   `x = left + 1 + w*2*col / (2W+1)`, `y = top + 1 + h*row / (H-1)` (odd rows rounded up). If `ship+0x3a` is set, a grey square
   (level `widget+0x1c8`) is drawn over it.

The box corners come from the scroll cell (`town_minimap_set_view_rect@0x59d400`):
`x1 = left + 2w*scroll_col / (2W+1)`, `y1 = top + h*scroll_row / (H-1)`, `x2 = x1 + 2w*cols / (2W+1)`,
`y2 = y1 + h*(rows-1) / (H-1)`; scroll row/column at `town_view+0xc640/+0xc644`, cols/rows from
`town_view_get_visible_cols@0x593bf0` and `_rows@0x593b70`.

## Widget fields

| off | what |
|---|---|
| `+0x94` | displayed surface |
| `+0x98`, `+0x9c` | screen position (1021, 42) |
| `+0xa4`, `+0xa8` | size (257, 226) |
| `+0xac`..`+0xb8` | view box x1, y1, x2, y2 |
| `+0xc0` | second surface |
| `+0xc4`..`+0x1c3` | byte table |
| `+0x1c8` | grey level of the second ship square |

## Carved frame

Four alpha strips (`[GAMESCREEN0] *RandKarte` = anims 59..62) drawn over the edges of the picture; x from the panel's left
edge `panel = screen_w - 284`:

| key | texture, source | size | at |
|---|---|---|---|
| `LinkerRandKarte` | `images/Hauptscreen_RahmenHoch.tga` (0,0) | 9x204 | (panel+24, 53) |
| `RechterRandKarte` | same (9,0) | 10x204 | (panel+274, 53) |
| `ObererRandKarte` | `images/Hauptscreen_RahmenQuer.tga` (0,0) | 260x11 | (panel+24, 42) |
| `UntererRandKarte` | same (0,11) | 260x12 | (panel+24, 257) |
