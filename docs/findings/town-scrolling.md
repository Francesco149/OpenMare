# The town by single pixels

The view of a town, `g_town_view@0x6e51ac`, stands on a cell. It is also the view of the harbour, a sea battle, a raid and a siege: one object, one tick, one way to scroll, so all of it holds for them too.
How the loader lets it stand between two cells: `loader/display/scroll.c`, `[display] scroll`. Read in the disassembly and the emitted C, 2026-12-23.

## The place
| field (bytes) | what |
|---|---|
| `+0xc640`, `+0xc644` | row (always even) and column of the first cell shown |
| `+0xc648`, `+0xc64c` | the same at the last turn; `+0xc5f4` = 0: the finished picture is not moved but drawn anew |
| `+0xc650`, `+0xc654` | the origin: the same place in pixels, x = 34 (column + 1) - 17, y = 21 + 22 (row / 2) - 11 |
| `+0x14`, `+0x18`, `+0x2c`, `+0x30` | corner (0, 42) and size of the view |
| `+0x4e4`, `+0x4e8` | time of the next step, ms between two (25; the camera mod changes it) |

Cell and origin are written together in five places: `reset@587530`, `enter_battle@589ed0`, `enter_town@58a4f0`, `scroll_step@58e440`, `set_scroll@590ae0` (and `590cc0`, which nobody calls). The **rest** is therefore not kept
anywhere: it is origin minus the place of the cell, 0..33 and 0..21, and 0 by itself after a click on the minimap, `center_on_cell@593a70`, another town, a loaded game. A save holds nothing of the view, before and now.

At rest the town stays where it was left, between cells.

## Who reads the cell
| function | needs the rest? | how |
|---|---|---|
| `draw_terrain@590f30`, `draw_grid_overlay@590e20`, `58ff40` (night, rain, fog; not in IDA's list, called by `town_view_draw`) | yes: walk over the cells from the corner | for the call: corner a rest earlier, size a rest larger, origin a rest smaller |
| `draw_objects@591440`, `draw_shadows@591c50`, `animate_tiles@592000` | yes, the same | the same, but the origin's **x stays true**, and `get_x` of the view (vtable `677998` + 0x6c) answers with the true edge, 0. See below |
| `creature_at@58d250`, `building_at@58d500` | yes: mouse to cell, cell to rectangle | as terrain |
| `on_mouse@587aa0`, `set_build_progress@5891c0`, `sprite_town_gate_set_build_progress@582820`, `clear_sprite@58dd70` (2), `put_tile@58e180`, `draw_highlights@593880` | yes: ask `cell_to_screen@58dac0` for a cell of the view; `on_mouse` also `world_to_cell@58d030` for the building at the mouse | seven calls and one go to functions that take the rest off, or add it |
| `handle_mouse@592e60` (no mouse in it: it moves back buffer, scroll buffer and ripples by what was scrolled) | yes | for the call a cell is one pixel and the cells are the origins, now and before |
| `scroll_step@58e440`, `tick@58b7f0` | yes | the tick is made to ask keys and edges in every turn; the step only notes the way; the view moves before `update_sounds@5948d0`, by time |
| `set_cursor_mode@58cc90`, `submit_build@590840`, `592e00` | no | cell of the view + cell of the building at the mouse = cell of the map. That one must be right, so `scroll.c` works it out again whenever the ground has moved below the mouse |
| `creature_draw_shadow_sprite@559520` (ships, people, animals) | yes: the only one inside the walks that reads the view's left edge itself, not by `get_x` | gets the true edge for the call. Missed at first: shadows ran away by the rest and jumped back at every cell (the owner saw it, 2026-12-24) |
| `get_current_tooltip_id@593cd0` | no, but it takes the mouse as it is on the screen and does not look for the end of the map | written anew. In a zoomed town it was another building, and at the lower or right end of the map a crash (the owner had it at zoom 3) |
| `update_sounds@5948d0` | no | loudness anew when the cell changes: often enough |
| `town_minimap_set_view_rect@59d400` | no | a pixel of the minimap is 17 of the town |
| `set_visible@589010`, `enter_battle`, `enter_town_battle@58a310`, `enter_town`, `update_weather@58f4e0`, `set_season@591ec0`, `reset_drag@593910`, `set_highlight_mode@593980`, `cancel_drag@59a1e0`, `next_own_town@59b7b0` | no | set "last turn" to "now" and have everything drawn anew. `scroll.c` sees that by `+0xc5f4` and does not move the picture either |
| `ui_game_screen_enter_game@429a40` | no | sets the same cell again: nothing happens, the rest stays |

**`cell_to_screen` itself must not be changed**: `place_building@590680`, `command@594dd0`, `remove_building@599040` and `set_warning_sign@59bc90` give it a cell of the *map* and use the answer as a place on the map.

## Who reads the origin
73 more functions, all of them right as they are when they run outside the walks over cells: creatures and their rectangles, ships with names, icons and marks, rain, snow, projectiles, effects, tooltips, the frame pulled around ships, speech,
clouds, orders in a battle, sparkles, disturbed water, the ground's light.

**Inside the walks one thing matters: the view's left edge is 0, and half of the code leaves it out.** `creature_draw_sprite@559470`, soldiers, birds, fish, effects and others add `get_x`; `creature_ship_draw@56b980`,
`sprite_site_animate@550a70`, `sprite_fisherman_house_animate@555b00` and `note_building_sound@594c00` do not. With the origin a rest smaller, as in the first prototype, ships would stand up to 33 pixels beside their names.
With the true origin and the true edge both kinds are right. Up and down everything adds the edge (42), so there the shorter way works.

## Moving
2,720 pixels a second across, 1,760 up and down, as the original's two cells every 25 ms; the exact length of the turn (`om_turn_ms`), fractions kept. 80 ms from standing to full speed, and as long to a stop. The ends of the
map are the original's. Dragging with the middle button (`mods/camera`): the ground stays below the hand, `mod.game.town_place(x, y)`.

Each turn that moves shifts the finished picture and draws only the uncovered strips and what moves, with the original's own code for that. It was never the whole view.

## Evidence (wine, GOG unless noted)
| checked | result |
|---|---|
| All hooks in, never scrolled: `rd-town-hall`, `rd-storm`, `rd-winter-ice` in rhost (`--attach`, `[dev] host-scroll = on`), a chained hash of every picture | equal to the run without them, 20,527 frames, same random state |
| .. `rd-battle-manual` (sea battle) | equal, 15,508 frames |
| `original` against no loader at all, `rd-town-hall` | pictures, random state and the hash of the game's state are equal |
| 24 to 40 moves by any number of pixels with the clock stopped, then all drawn anew at the same place; 1920x1080, 1366x768, 1280x720 (Steam's edition), town, town in snow, town at war | 9 of 23 places equal or below 520 pixels, the rest below 5,000 of up to 1.7 million: people, birds, ripples, a tooltip. By whole cells with `original` the same kind and number remain |
| the 80 lowest rows at all 22 rests up and down, 1920x1080, against the same ground in the middle of the view | 0 to 63 pixels differ: no hole |
| What is at the mouse: 14,241 points of the map at the rests 20,15 33,21 1,0 0,1 17,11, asked of `building_at` and `creature_at` in one turn, both editions | 0 differ from rest 0,0; 345 of the points meet a person or a ship |
| Real clicks: church at rest 20,15, a ship at 33,21; a house carried along while the view glides, then built at 20,15 | the right window, the right ship, the house stands where it was shown |
| Fog, rain and plague set by hand, rests 17,11 and 33,21 | tints and shadows lie on their buildings |
| Speed at 144 turns, wine | 19 pixels in 7 ms across, 12 to 13 up and down |
| Paused (`mods/time`), a window open, minimap, switch in the options during a game, 3440x1440 in a sea battle, 2560x1440 | work; with a window open the view stays, as in the original |

Work of the game's thread at 1920x1080 and 144 turns, `pace_log`, on a machine with a load of 40 on 20 cores, so only the relation counts: standing 5.2 ms a turn; scrolling 6.7 to 7.5, by cells 4.9 to 5.8 (which moves in about
every second turn). A turn may take 6.9. What moving adds: 1.4 ms to shift the finished picture (6.8 MB), 1.3 ms for the ground that comes into view; objects and shadows cost the same as at rest. On this loaded machine 127 to 135
turns a second were reached instead of 144. A late turn does not slow the glide, which goes by time. To save the shift the picture would have to be a ring or live on the graphics card (`plans/gpu-renderer.md`).

**Not seen:** Windows and a real 144 Hz screen; fighting in a siege or a raid while scrolling (the town at war was); a height with (H - 42 + rest) % 11 = 1 made to show its holes: the view is given one row more there as a precaution.

## Zoom and the random numbers
Another size of the view (another zoom, another screen) draws other numbers from the CRT's one stream: birds, people, smoke and sparkles ask for as many as are seen. Read and measured 2026-12-23.

**Single player: another zoom is another random course, as another screen size or another start is.** `rd-month-boundary` in rhost, 7,000 turns, with `[dev] host-zoom` of the attached loader (the game does all it does at that zoom, nothing is drawn); compared
are the 62,000 words of towns, merchants, offices, businesses, ships, convoys, captains and scheduler:

| against zoom 1 | words that differ: towns, merchants, ships, convoys, scheduler |
|---|---|
| zoom 2 / zoom 0.5, the world's ticks with a stream of their own (`--sim-rng`) | **0 / 0** (one word more is an address: the same route of twelve points in another place of the heap): nothing but the random numbers leads from the view to the world |
| zoom 2 | 797, 350, 461, 10, 18 (181,616 draws instead of 171,172) |
| zoom 0.5 | 674, 348, 448, 8, 16 (188,189 draws) |
| zoom 1, another start of the generator (`--seed`), as in every start of the original | 673, 348, 388, 8, 20 |

**Network: zoom cannot put a player out of step.** There is no common stream that it could disturb. Each machine seeds its own with `timeGetTime()` (engine start `463240`; `new_game_start@547f10`, the host only), and each player may look at another town at another
screen size. So the original never lets a rule depend on a draw that others do not see: where the world needs one, only the machine with `session.player_slot` (+0x2c, `6df31c`) = 0 draws, and sends the result to all as an operation (`op_submit@54aa70`).
Read in all 62 functions of 4d0000..550000 and 600000..640000 that call `rand`: `sched_run_due` (AI building), `sched_run_world10`, `town_daily_update` (construction), `convoy_ai_patrol`, `sched_run_loan_offers`, `merchant_ai_raise_money`, `prince_daily_tick`,
`sched_run_immigrants` .. test the slot; `sched_run_trial@4e5b84` even has both ways side by side: in a network game (flags & 0xc) operation 0x80 with two numbers, else two draws on the spot. Weather and battles have generators of their own that start from the
game's state (`rng_next@46c350`, `battle_rand@60d259`); what a battle takes from `rand` are sounds, smoke, the arc of a shot and the places of figures. One draw is made on every machine, the hour of the next reminder (`sched_run_reminder@4e7bb4`): it differs between
two machines of the original too. So the loader lets the town be zoomed in network games. Not tried with two machines.
