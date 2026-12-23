# Town view objects: buildings, creatures, shadows

`Patrician3.exe`, the town view `town_view_t` (`g_town_view@0x6e51ac`): what stands on the map and how it is drawn. From the
disassembly, checked by tracing retail's placement calls and blits on a new game in town 0 (Lübeck).

Two separate systems stand on the cell grid:

| | buildings, walls, docks, trees | creatures (people, animals, birds, ships, flags) |
|---|---|---|
| grid | `+0xc30c`, 4 bytes per cell: u16 tile, u8 sub-image | `+0xc310`: u16 creature id, u8 footprint cell, u8 owner |
| table | tile sprites at `+0x94` (data pointer `+0x98`) | `creature_table_t` at `+0x3f8` (items `+0x3fc`) |
| files | `iso\let\*.let`, buildings created at run time | `iso\lcr\*.lcr` |

`+0xc308` is the ground grid. Grid size `+0xc314` x `+0xc318`. Scroll offset in pixels `+0xc650`, `+0xc654`. Creatures outside
the grid are listed at `+0xc634` (u16 count `+0xc638`; `town_view_add_overlay@0x59a260`, `remove@0x59a2c0`,
`town_view_draw_overlays@0x59a320`).

## Where the buildings come from

The `.town` file's two layers hold ground and vegetation only (`save-load.md`). Buildings are added to `+0xc30c` at run time:
`town_view_add_all@0x521580` puts every building of the town into the view, each through
`town_view_place_building@0x590680`, which creates a tile sprite (`sprite_create@0x54f7e0`), registers it in the tile table and
writes its cells. That is why building tile ids (up to about 1000 here) lie beyond the `.let` range (1..923). In town 0 every
added cell is on a non-zero cell of `iso/towns/stadtplatz00.tow` (`town_map_load_tow@0x4f9b40`).

`.spawn` files are not building placements.

## Drawing

- `town_view_draw_terrain@0x590f30`: the ground layer.
- `town_view_draw_objects@0x591440`: back to front over the grid, mixing tile sprites (virtual `+0xc` from the tile table) and
  creatures (virtual `+8` from the creature table). People are partly hidden behind buildings by this order; it is not a sort
  by screen y.

### A building cell

With tile size 34 wide, rows 11 apart and odd rows shifted by 17, the cell anchor in the world is
`wx = col*34 + (row & 1 ? 17 : 0)`, `wy = row*11 + 10`; screen = world - scroll. The sprite's frame record for the cell's
sub-image is 8 bytes `{src_x, src_y, w, h}` (array at `sprite+0x10`, texture at `+0xc`):

`dst_x = sx` (`sx + w` for the mirrored wide strips), `dst_y = sy - h + 11`.

Vegetation and buildings share this anchor: both draw at y minus the image height, and the 11 is the half tile height that
`town_view_draw_objects@0x591440` adds to its first row (quirk #54). Which shared sprite definition a building uses is per
class (virtual `+0x74`): e.g. `sprite_house_get_def@0x54eac0` indexes `sprite_house_defs@0x6dfcc0`,
`sprite_lighthouse_get_def@0x583ca0` returns `0x6e48c0`. Draw functions: `sprite_building_draw@0x552c90`,
`sprite_def_draw@0x551c80`.

### A creature

`creature_draw@0x558560(cell)` gets the object's `.lcr` template (virtual `+0x4c`), draws its frame
(`creature_draw_sprite@0x559470`), then `creature_draw_next_in_cell@0x5599d0` draws the **next occupant of the same cell** (the
links at `creature+4`; several creatures can share a cell). There is no composite of parts.

```
dir   = ((creature.dir * dir_count + 0x80) >> 8) & (dir_count - 1)
frame = frames[dir][creature.frame]          // {src_x, src_y, w, h, off_x, off_y}, 16-bit each
dst   = world position of the creature + (off_x, off_y) - scroll
```

### Shadows

Building, wall, dock and tree shadows (`sprite_def_draw_shadow@0x551f70`) and creature shadows are 8-bit palettized textures
(most a 0/1 mask) drawn by the ordinary `sgl_DrawBitmapRect` with constant colour `0x64ffffff`. The tile shadows are drawn
in an early block, before trees and buildings, so they lie under them.

## Creature types and the factory

`creature_create@0x557d10(type)`; each `.lcr` file declares its type.

| type | class | type | class |
|--:|---|--:|---|
| 0 / 1 / 2 | poor / wealthy / rich citizen | 18 | single animation (effect) |
| 3 | child | 19 | splinter |
| 4 | beggar | 20 | cloud |
| 5 | market crier | 21 | catapult |
| 6 | juggler | 22 | battering ram |
| 7 | official | 23 | projectile |
| 8 | swordsman | 24 | fisherman |
| 9 | archer | 25 | town gate |
| 10 | crossbowman | 26 | plague rat |
| 11 | musketeer | 27 | fish |
| 13 | ship | 28 | fog |
| 14 | cannonball | 29 | snowflake |
| 15 | bird | 30 | flag |
| 16 | forest animal | 31 | carriage |
| 17 | town animal | 32 | ladder soldier |
| 33 | rain (drawn as lines) | 34 | warning sign |
| 35 | prince | 36 | squire |

Type 12 is unused.

`town_view_load_tiles@0x589360` reads `iso\lcr\files.lst` (287 names): it reads the type at offset 4
(`lcr_file_read_type@0x558d00`), creates a prototype, appends it to the class list (`creature_table_add_class@0x568c40`) and
loads the file (virtual `+0x10`). Ships (type 13, 100 files) and effects (type 18, 111) are most of them.

## Creation and placement

```
creature_create(type) -> creature_table_find_free_id@0x568a70(table, 1) -> creature_table_register@0x568b20(table, obj, id)
  -> spawn (virtual +0x40) -> creature_add_to_map@0x559790 or a class's own
       -> creature_get_screen_rects@0x559260, town_view_invalidate_screen_rect@0x59b5b0
       -> creature_stamp_footprint@0x559810(template, placement) -> town_view_occupy_cell@0x5934e0(&col, &row, &id, &cell)
```

- Ids are first free, so they follow creation order. The table grows to `id + 100`.
- `town_view_occupy_cell` writes `+0xc310[row * width + col]`; on a taken cell it links with `creature_cell_insert@0x559a50`
  (unlink `creature_cell_remove@0x559bb0`, leave `town_view_vacate_cell@0x593540`, test `town_view_cell_is_blocked@0x593580`).
- On a town switch `town_view_enter_town@0x58a4f0` calls `town_view_place_market_people@0x598280` (juggler, criers) and
  `town_view_place_citizens@0x595ca0` (citizens, children, swordsmen, rats). Citizen positions use `rand`.
- On a new game in town 0: 134 creatures, 108 of them on the grid: ships 2,4,6 (4..5 cells each), flags 1,3,5,7, birds 8..27,
  town animals 28..37, forest animals 38..57, juggler 58, criers 59..68, people 69..132.

## The `.lcr` format (`creature_loader_load@0x558770` into `creature_template_t`)

Read with one forward cursor. Header, 0x1d bytes:

| off | type | field |
|--:|---|---|
| 0x00 | u16 | magic `0x0600` |
| 0x02 | u16 | not read |
| 0x04 | u32 | type |
| 0x08 | u32 | colour key of the textures |
| 0x0c | u32 | template +0x04 |
| 0x10 | u32 | template +0x0c |
| 0x14 | u32 | directions: 1, 8, 16 or 32 |
| 0x18 | u32 | frames per second; stored as `1000 / rate` ms, at least 1 |
| 0x1c | u8 | has footprint records |

Then:

1. class data, skipped by virtual `+4` (`creature_loader_skip_class_data@0x558e90`: u32 N, N u32);
2. u32 N0, then N0 sequences of 12 bytes (`+0x28`, `+0x2c`);
3. u32 length of the shadow texture path; if non-zero, the path (`.aim`);
4. per direction: u32 frame count; per frame: u32 anchor x, y; if shadow, 6 u32 (rectangle and anchor); if footprint flag,
   u32 K and K rectangles `{x1,y1,x2,y2}`; then the frame rectangle `{x1,y1,x2,y2}`. Stored as
   `{x1, y1, x2-x1+1, y2-y1+1, x1-ax, y1-ay}`;
5. u32 length and path of the main texture;
6. u32 M, then M overlay sprites, skipped by virtual `+8` (`creature_loader_skip_overlays@0x558eb0`).

Textures are cached by path (`creature_texture_get@0x557bb0`).
