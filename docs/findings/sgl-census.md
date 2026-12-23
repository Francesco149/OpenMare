# What the game draws: a census of the SGL's calls

Measured 2026-12-23 in rhost (pure retail, 1280x1024) with `loader/display/mirror/record.c`, which listens at the renderer's 45 drawing entries and at Lock, Unlock,
ChangePalette, FreeMemoryTexture, Blt and Blt_RC. 20 recorded games, 239,000 frames: town, sea map, sea battle, siege, tutorials, storm, winter, plague, fire, tavern, guild and town hall, all town
windows, menus, statistics, loading. The renderer's inside: [`ddraw-dll.md`](ddraw-dll.md), [`sgl-asseg.md`](sgl-asseg.md). What follows from it: [`../plans/gpu-renderer.md`](../plans/gpu-renderer.md).
Night was not looked for; films as a popup are pixels written into a texture (below).

## Size of the job
| what is on the screen | frames | calls a frame | largest | pixels copied to the screen (of 1,310,720) | pictures used a frame |
|---|---|---|---|---|---|
| town, with or without windows | 116,000 | 641 | 56,110 (`rd-fire`, spray and smoke) | 74,000 | 113, about 10 MB |
| sea map | 49,000 | 180 | 2,509 | 41,000 | 16, about 5 MB |
| sea battle | 10,000 | 274 | 3,758 | 147,000 | 14, about 6 MB |
| menus at 800x600 | 34,000 | 11 | 4,534 | few | 1 |
| town, **everything redrawn every frame** (`g_full_redraw@0x6dcb94` = 1) | 8,000 | about 1,560 | 4,556 | all | 265, about 15 MB |
| sea map, the same | 7,000 | 1,022 | 1,313 | all | 48, about 6 MB |

- A call is one entry for one rectangle of the clipper; the same blit comes 1.0 to 20 times in a row with another clip rectangle (scroll buffer to screen: 20.7, ground: 13.5, sprites: 1.3).
- Over all frames: 372 calls and 165,000 pixels drawn, 2.2 million when everything is redrawn.
- 12 % of the frames draw nothing. 95 % stay below 1,024 calls.
- Pictures seen in one game: 400 to 4,000 addresses, 40 to 270 MB counted by address (they are freed and their addresses used again, so this is an upper limit of what was in memory at once). About
  half are 8 bits with a palette. The largest: 4.2 MB, 32 bits.

## Which entries
Calls a frame over everything; destination is the secondary surface unless "buffer" (the town's scroll buffer, 996x982).

| entry | what | calls | pixels a call | share of all pixels | mostly from |
|---|---|---|---|---|---|
| `508d446`, `508d422` | blend, 32 bits | 98 | 128 / 349 | 10 % | text (tinted glyphs), `anim2d_draw_frame`, sea map's marks |
| `508d458` | keyed copy, palette | 74 + 33 buffer | 477 / 454 | 32 % | buildings, trees, creatures, ships; ground tiles into the buffer |
| `508d46a`, `508d48e` | blend, palette | 79 + 8 buffer | 334 / 193 | 18 % | shadows, effects, pictures of rooms, frames of windows |
| `508d4e8` | copy, 32 bits | 28 | 1,433 | 26 % | buffer to screen (`scroll_buffer_present_part`), picture frames, event windows |
| `5097c6e` | smooth multiply x 2, 32 bits | 9.5 buffer | 1,002 | 6 % | the town's light map, enlarged over the ground (`town_view_draw_ground_buffered@0x58fdf0`) |
| `508d4fa` | copy, palette | 6 | 1,213 | 5 % | the sea map itself |
| `50921fb` | filled rectangle | 5 | 113 | 0.4 % | `draw_line`, labels of ships, tooltips |
| `5091154` | line | 1 | 143 | 0.1 % | dashed frames; sloped ones only in the statistics |
| `508d4d6` | add, palette | 0.8 | 2,413 | 1.3 % | `creature_effect_draw` (light, fire) |
| `508d554` | multiply, palette | 0.4 | 1,147 | 0.3 % | shadows in windows |
| `5093259` | stretched blend, palette | 0.07 | 1,689 | 0.1 % | `town_view_draw_ground@0x58fea0` (256 to 1,024) |
| `508d566`, `508d578` | blend by a mask | 0.08 | 618 / 872 | 0 | silhouettes of buildings and trees behind the pointer |
| `508d410`, `508d4b2`, `508d530`, `50932d7` | keyed copy, add, multiply x 2, stretched copy | below 0.3 | | 0 | town minimap, single windows |

- **Fills** use modes 1 (blend: alpha 255, 200, 128, 100, 40) and 3 (add); multiply, and with it quirk 119, never. Constant colours: white, or a tint with alpha.
- **Text** is one blend per glyph and clip rectangle from the 32-bit atlas of a font: about a quarter of all calls, 1 % of the pixels.
- The clip rectangle comes from the clipper (mode 2) in nearly every call.

## Pixels read or written around the entries
| who | what | how often | on a GPU |
|---|---|---|---|
| `water_ripple_apply_to_surface@0x59e8e0`, called by `town_view_draw` between Lock(-4) and Unlock | shades and shifts pixels of the secondary by the slope of a height field, blocks of 8 x 8 | locked in every frame of the town; in 4,449 of the battle's frames 208 blocks, in 7,489 of the town tour's 34 | see below |
| `scroll_buffer_fill_black@0x5861c0` | clears the scroll buffer | when a town is entered | a fill |
| `town_minimap_colour_cells@0x59ca00`, `town_minimap_build@0x59ceb0`, `town_minimap_set_building_marks@0x59d5e0` | write the minimap's picture | a few times per town | upload |
| the film in a window | writes a texture of 400 x 300 x 32 bits | per picture of the film, 480 KB | upload |
| `known_towns_draw@0x534a40` | writes a chart of 400 x 150 and its palette | when shown | upload |
| `ui_nav_map_tick@0x44dce0`, `ui_nav_map_click@0x44fb40`, `0x448cd0`, `town_view_texel_is_opaque@0x58da10`, `ui_title_prepare@0x42f1f0` | **read** a mask or a sprite's texel for the mouse | up to every frame | nothing: they read pictures of the CPU, never a target |
| `sprite_textures_recolor@0x54f4f0`, `texture_fill_from_blob@0x4bd040` | write textures | season, building pictures; not seen in these games | upload |
| `town_view_handle_mouse@0x592e60` | `sgl_Blt(-3 to -3)`: the **back buffer** shifted by what was scrolled | per scroll step | copy through a second surface |
| `end_of_frame@0x4b8ff0` | `Blt_RC`, secondary to back buffer, dirty rectangles; `sgl_GrabScreen` | every frame | a copy; the screenshot reads the CPU's back buffer |

**Nobody but the ripples reads a target.** So a GPU never has to give pixels back to the game.

**The ripples cannot be equal in a shader.** The loop reads the shifted pixel from the surface it is writing to, so it often gets one it has already changed. Its own loops, run again on a copy, give the game's picture
exactly; reading from an untouched copy instead gives another colour for 29 % (town) and 37 % (battle) of the pixels touched, for 17 % and 27 % by more than 8 of 255. The pixels touched are few: 680 a frame in the
town, 4,500 in a battle.

## How a picture is put together
1. **Scroll buffer** (`town_view_draw_terrain@0x590f30`): ground tiles and light map, only for cells that came into view or changed. A ring: its origin moves, by any number of pixels, and the edges wrap.
2. **World**, inside `town_view_draw@0x588880`: buffer to secondary, shadows, ripples, creatures and buildings from back to front, weather, sparkles, smoke, labels of ships. Or inside `ui_nav_map_draw@0x44ab70`: map, waves, towns,
   routes, ships, clouds. Both are called every frame, one of them is hidden and draws nothing.
3. **Interface**: panel, bar, windows, tooltips, pointer.

**The line between 2 and 3 is clean in time**: the world is drawn once a frame, inside one function. What comes before it lies beside the world (minimaps, parts of the panel), but for about 800 calls in 13,000 frames, at the
end of loading and in menus that close. It is not clean by destination: both go to the secondary, and interface colours are blended over the world's.

A frame reads a surface that was drawn in the same frame at most a few times (buffer to secondary; a rolled menu made in a texture): 0 to 6 times, 0.9 on average in the town.

**Unchanged areas persist** in the secondary and in the back buffer. A dirty rectangle is drawn from the bottom up, clipped. When the town scrolls, the back buffer is shifted, the secondary is not; it is right again only where
the dirty rectangles were. So the finished picture is the back buffer, not the secondary.

## A larger view
The town's code draws any size it is told: rows and columns come from the view's width and height (+0x2c, +0x30) at each call. Two kinds of code place things: by map points minus the origin in pixels (+0xc650 x, +0xc654 y: creatures,
light map, effects, labels, ripples), and by walking over cells from the view's corner (+0x14, +0x18): `town_view_draw_terrain`, `town_view_draw_objects@0x591440`, `town_view_draw_shadows@0x591c50`, `town_view_draw_grid_overlay@0x590e20`,
`town_view_animate_tiles@0x592000`. **Given a corner X, Y earlier and a size X, Y larger, these five draw the view between two cells**, correct to its edges. `loader/display/mirror/shift.c` does it: origin (13, 9), the picture
equals the original's moved by 13, 9 in 91 to 92 % of the view's pixels in three of four pictures, the rest being people, waves and birds that move by other random numbers; the same after 13 turns of scrolling by one pixel each,
97 % there. In the fourth a window covers a quarter of the view and stays where it is, as it should. Not tried: a view larger than the screen (the calls are clipped to the surface).
