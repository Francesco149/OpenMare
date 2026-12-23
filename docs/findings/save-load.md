# Binary world data and the town view

The binary files a town and the sea map are loaded from (`.town`, `.spawn`, `.nodes`, `.tow`, navigation matrices, `.let` tiles) and how
the town view draws them. `Patrician3.exe`; from disassembly, checked against the real files and with a file trace of the running game.
Saved games are in `save-game-format.md`; archives in `cpr-archives.md`.

## Reading files

All game data is read through a small `CArcFile` class over `Archiver.dll` (the archive container is `g_archive` `0x6dccc8`, built by
`archive_open@0x4bc880`).

| function | does |
|---|---|
| `arc_file_init@0x402740` | constructor (vtable `0x66a7dc`, handle at `+4`) |
| `arc_file_open@0x402760(name, mode)` | `arc_CreateFile(g_archive, name)`; `mode` is ignored (quirk #36) |
| `arc_file_read@0x4027a0(dst, n)` | `arc_Read` |
| `arc_file_length@0x402860` | `arc_FileLength` |
| `arc_file_close@0x402780` | `arc_ReleaseFile` |

Names are looked up regardless of `/` or `\` and of case: the code builds `iso/towns/0.town` (format `%s/%u.%s`), the index stores
`iso\towns\0.town`. Lookup by container lets patch archives override base ones.

## What a world load reads

| files | reader | content |
|---|---|---|
| `iso\towns\N.town` | `town_view_load_town_file@0x58e8c0` | terrain grid, two layers |
| `iso\towns\N.spawn`, `.nodes` | `town_view_load_town_map@0x58eb30` | spawn lists, path graph |
| `navdata\nav_matrix.dat`, `nav_vec.dat`, `matrix_int.dat` | `nav_load@0x444d30` | sea navigation |
| `iso\towns\stadtplatzNN.tow` (24) | `town_map_load_tow@0x4f9b40` from `town_init_map@0x51e8d0` | building plots of each town |
| `missions_addon\NNNN.p2m` | `mission_script_load@0x5116f0` | mission scripts |
| `iso\let\*.let`, `iso\lcr\*.lcr` | `town_view_load_tiles@0x589360` | tile and creature descriptors |

`N` is the town index. A new game (`ui_new_game_on_frame@0x498760`) and a load (`ui_load_start_game@0x4335b0`) use the same readers.

## `.town`: the terrain grid

Read whole, parsed in memory. All 4-byte cells are copied verbatim.

| offset | content |
|---|---|
| 0 | u16 tag (0x0100; not read) |
| 2 | i32 width W |
| 6 | i32 height H |
| 10 | layer 0, W*H cells |
| then | layer 1, W*H cells |
| then | i32 centre x, i32 centre y |
| optional | i32, i32 (forced to 0 for town index > 192) |

A cell is `{u16 tile id, u8 sub-image, u8 tall}`. Sub-image 0xff means empty. `tall` is a look-ahead: the distance in double rows
south (down the map, same column) to the furthest sprite that can still cover this cell (quirk #41). `0.town` (Luebeck) is 128 x 226 with trailer 67, 74, 0, 0.

- **Layer 0** is ground: grass, water, cliffs, roads. Only cliffs have `tall` set.
- **Layer 1** is scenery: trees, bushes, goods, stalls, fences, and `{tile 0, tall = n}` markers.
- **Houses, ships and people are not in the file.** They come from the game state (`ingame-sim-objects.md`).

The town view keeps three grids: `+0xc308` ground, `+0xc30c` scenery, `+0xc310` a zeroed runtime grid of creatures; size at
`+0xc314` / `+0xc318`.

## `.spawn` and `.nodes`

Two different formats, both read to end of file.

```
.spawn:  { i32 id; i32 count; {i32 a, i32 b} * count }
.nodes:  { i32 id; i32 node_count; { i32 pair_count; {i32 a, i32 b} * pair_count } * node_count }
```

| file | ids | counts stored at | arrays at |
|---|---|---|---|
| `.spawn` | 5 (0..4); pairs look like (x, y) points | `+0xc688` | `+0xc69c` |
| `.nodes` | 6 table slots; per node a neighbour list | `+0xc658` | `+0xc670` |

For `.nodes` id 4 the loader also makes a `node_count` byte array at `+0xc59c` and sets every byte to 1: a runtime "active" set, not
file data (quirk #35).

## Navigation files

The names come from `./scripts/scrollmaps.ini`, section `Navmap0` (`ini_read_string@0x4be060`). The reading order is fixed because the
third file's size comes from the second.

| ini key | file | format | field of the nav object (`*0x6cbdc8`) |
|---|---|---|---|
| `Navigationsmatrix` | `nav_matrix.dat` | u16 W = 640, u16 H = 472, W*H bytes | `+0x14` grid, `+0x18` W, `+0x1a` H |
| `Navigationsvektor` | `nav_vec.dat` | u16 N = 350, u16 unused, N u32 | `+0x0c` points, `+0x1c` N |
| `Navpointmatrix` | `matrix_int.dat` | N*N cells of 6 bytes (u32, u16), no header | `+0x04` row pointers, 8-byte cells |

`matrix_int.dat` is read one 6-byte cell at a time (quirk #33). `+0x28` = 1 on success; the two pad bytes of each cell are uninitialised
(quirk #37).

## `.tow`: town plots

`town_map_parse@0x4f9770` parses the record into the town's `town_map_t` (`town+0x7a4`), returning the bytes used. The loader passes
version 0x85; other callers (saved site maps) pass the version of their data. All `.tow` files are 29,028 bytes: a 100-byte header and a
128 x 226 byte grid (same size as the terrain).

| record offset | content |
|---|---|
| `+0x00` | set to 1 |
| `+0x04`, `+0x08` | rows / columns of the grid |
| `+0x0c` | wall ring starts (8 bytes) |
| `+0x14`..`+0x5b` | blocks of 8, 16, 32, 16 bytes, not interpreted |
| `+0x5c` | 4 (row, column) centres, the first the town centre |
| `+0x64` | 4 bytes |
| `+0x68` | pointer to the flag grid |

Older versions have shorter headers (quirk #38): below 0x69 the header is 0x4c bytes and the 2 bytes of `+0x64` are read early and
duplicated; 0x69..0x7b has 0x44 bytes (half of the 32-byte block, the rest 0xff, no 16-byte block); 0x7c has 0x4c bytes; 0x7d and above
have 0x64.

## Entering a town

`town_view_enter_town@0x58a4f0(town, ..)` on the town view (`g_town_view` `0x6e51ac`, class `CLightningView`, `town_view_ctor@0x586ff0`,
current town `+0xc324`). If the town changes: leave the old one, `town_view_load_town_map`, compute the pixel origin, place ships,
market people and the rest. If it is the same town and re-centring is asked, only the camera moves, to the town record's centre
(`town+0x800` used as x, `+0x801` as y). On first load the camera centres on the two words of the `.town` trailer.

The town index is first remapped: 0xff stays; below the town count, `0x6de4e0[index & 0x7f]`. The codes 0xfe down to 0xfa are
the pirate hideouts of `g_ships.fleets[0..4]`, with map `0xfe - (fleet[0xf] & 3)` (quirk #39).
Without a `.town` file, `town_view_load_fallback@0x58b680` runs.

### The camera

Viewport fields of the view object. The values are those of a 1280x1024 window (a 42-pixel top bar and a 284-pixel right panel):

| offset | field | value |
|---|---|---|
| `+0x14`, `+0x18` | map origin in pixels | 0, 42 |
| `+0x2c`, `+0x30` | map size | 996, 982 |
| `+0x510`, `+0x514` | tile size | 34, 21 |
| `+0x4d0`, `+0x4d4` | half tile | 17, 11 |
| `+0xc31c`, `+0xc320` | map size in pixels: `tile_w * W`, `(H >> 1) * (tile_h + 1)` | |
| `+0xc640`, `+0xc644` | scroll row, column (top-left cell) | |
| `+0xc650`, `+0xc654` | pixel origin of the scroll position | |

Tile sizes come from `scripts/iso.ini` `[LIGHTNINGVIEW0]` (`TileSize=34 21`, `DownVector=17 11`) and do not scale with resolution.

```
visible columns = ceil((half_w + view_w) / tile_w)
visible rows    = ceil(2 * (view_h + half_h) / (tile_h + 1))        (town_view_get_visible_rows@0x593b70, quirk #40)
scroll          = centre - visible / 2
```

`town_view_set_scroll@0x590ae0` clamps to the map, rounds the row down to even, and marks the view dirty. `town_view_center_on_cell@0x593a70`
centres on a cell; `town_view_scroll_step@0x58e440` is the arrow-key step (0, 0x40, 0x80, 0xc0 = up, right, down, left).

## Drawing the terrain

`town_view_draw_terrain@0x590f30` walks the ground grid: `screen_x = col * 34 + (row & 1) * 17`, `screen_y = row * 11`.

1. Ground pass: each cell's sprite, virtual slot `+0x18`.
2. Look-ahead pass over the rows just below the view: a cell with `tall = n` visits n more cells, two rows further down each, and
   puts the sprites that reach up into the view into a list sorted by screen y
   (`+0x4e0`, 0x14-byte records), so overlapping structures paint in order.
3. Draw the list.
4. Draw the marker if `+0xc328` / `+0xc32c` are set.

`town_view_draw_grid_overlay@0x590e20` is a different pass: one fixed bitmap over every marked cell of a byte grid (`+0x51c`), the
build/selection highlight.

## The tile-sprite table

`view+0x94` holds a `tile_table_t`: items pointer `+0x04` (= `view+0x98`, indexed by tile id), last id, loaded last id, capacity (grows
by 100), then per-type lists. Helpers `tile_table_set@0x586d90`, `tile_table_remove@0x586e50`, `tile_table_finish_load@0x586e40`.

`town_view_load_tiles@0x589360`:

1. Reads `iso\let\files.lst`, a NUL-separated list of 923 `.let` files; their ids are exactly 1..923.
2. Per file: tile id (u16 at offset 2, `let_file_read_tile_id@0x551300`) and type (u32 at offset 4, `let_file_read_type@0x5512d0`);
   `sprite_create@0x54f7e0(type, 0, 1)` picks the class; `vtable+0x34` loads it.
3. Sorts tile ids by sprite category and builds draw-priority counts.
4. Does the same for `iso\lcr\files.lst` into the creature classes (`creature_table_add_class@0x568c40`).

The type doubles as the terrain type of a tile (`sprite_tile_get_type@0x552ad0`, slot `+0x50`): water 14, grass 40, cliffs 26, trees 20,
road edges 23. The minimap uses it (`ingame-minimap.md`).

## Tile load and blit

The `.let` file is a descriptor, not pixels (quirks #42, #43). Names like `2_9.let` are variants: several share one `.aim` image.

| offset | field |
|---|---|
| 0 | u16 magic 0x5200 |
| 2 | u16 tile id |
| 4 | u32 type |
| 8 | u32 colour key (0xffff00ff) |
| 0x14, 0x18 | u16 width, height |
| 0x1c, 0x20 | u8 counts A, B |
| 0x24 | class data (`u32 N`, a u32, N u32s), then A+B records `{u32 src_x, src_y, src_w, src_h}`, then `{u32 len, char path[len]}` of the `.aim` |

Parsed by `sprite_def_load@0x551000`; the texture comes from `sprite_texture_get@0x54f290` (cached by path) and `sprite_texture_load@0x54f330`:
`sgl_SetColorKey`, `sgl_SetArchive(g_archive)`, `sgl_LoadMemoryTexture(path, flags)` (flags 7 with a key), restore. A second texture
from `fogmaps/` is loaded too.

The plain terrain class (`sprite_tile_ctor@0x552820`, vtable `0x673ec8`; most cells) draws with `sprite_tile_draw_ground@0x552900`: take
record `sub`, blit it bottom-anchored at `(x, y - src_h)`. `sprite_tile_get_frames@0x552ae0` returns the records. Other classes share the
load but have their own blit: cliffs (`sprite_cliff_ctor@0x581650`, a seasonal multi-part draw in `sprite_cliff_draw_ground@0x581710`),
trees (`sprite_tree_ctor@0x582f20`), road edges (`sprite_road_edge_ctor@0x582e50`), buildings.

## Open

- Meaning of the two optional `.town` trailer words.
- Meaning of the four uninterpreted `.tow` header blocks, and of the two halves of a `matrix_int` cell.
- Whether `town+0x800` is (x, y), as the camera uses it, or (row, column) as `types.h` names it.
