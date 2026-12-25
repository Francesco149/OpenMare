# What is below the mouse: town, sea battle, sea map

How the game decides what a click on its two maps means, read in the disassembly and tried in the running game, 2026-12-25. The loader asks the same functions for a pointer that jumps from thing to
thing: `loader/display/places.c`, `mod.game.places` ([`mods.md`](../../loader/docs/mods.md)), test `loader/tests/places.py`.

## Town, harbour, battle: `town_view_on_mouse@587aa0`
Nothing is heard while a parchment is open (`462310`) or a building hangs on the mouse (view +0xc6b0). At the release of the left button (event -2), if no frame was pulled:

1. `town_view_building_at@58d500` (view, point, cell to fill): walks down from the cell below the mouse, as many rows as the "tall" byte of the ground cell says, and asks each picture for its texel (`58da10`: not the colour key).
   The last hit is the one in front. Returns 1 and the cell (layer of objects), or 0 and the cell of the ground.
2. `town_view_creature_at@58d250`: the same for ships, people, animals; only those whose method +0x3c says yes. The lowest row wins.
3. The creature gets the click if its row is not above the building's: `town_view_creature_command@5956b0`; else `town_view_command@594dd0`.

Both tests only read. They take a point of the **view**: the loader turns the mouse into one (`dp_zoom_point`) and hides the rest of the smooth scrolling from them ([`town-scrolling.md`](town-scrolling.md)).

**A building is several cells**, each with a strip of the picture as wide as a cell. `town_view_find_sprite_origin@590960` leads from any of them to the one that names the building. The strip of the cell (c, r) on the map:
left = 34 c (odd rows 17 more), or right-aligned to the cell from `get_rows()` on; bottom = 21 + 22 (r / 2) (odd rows 11 more); size from `get_frames()[part]`. Minus the origin (+0xc650) plus the corner of the view = screen.
The owner is byte 3 of the cell in the grid of creatures (+0xc310): a merchant's number, 255 nobody's.

**What a click does goes by the type of the sprite** (`get_type`, vtable +0x50); its tooltip is string 30000 + type. Under construction (`+0x64` > 1) there is neither.

| types | |
|---|---|
| 0 market hall, 1 shipyard, 2 tavern, 3 town hall, 4 church, 5 money lender, 6 market (stalls), 7 guild, 8 weapon smith, 9 bath house, 10 and 55 town information, 11 arsenal, 21 harbourmaster, 22 trade (cranes), 27 repair dock (= shipyard), 44 trading office, 45 competition, 47 town gate (three sprites), 51 barn, 82 well | a window or panel of its own |
| 42 half-timbered, 80 gabled, 81 merchant's house | the panel of a house |
| 83 .. 94, 96 .. 100 businesses; 101 hospital, 102 warehouse, 103 mint, 104 school, 105 chapel | their panel |
| 95 coal mine | has a tooltip, but no answer to a click |
| 14 water, 22 | right button with ships chosen: leave the town, trade |
| 41 towers | right button in a battle: attack |

**Creatures** (method +0x20): 0 .. 6 and 24 are people who say something; 13 a ship: number at +0x34, chosen by a click unless its status is 12, 13, 14 or 19. In a battle the same, and the right button attacks.

## Sea map: `ui_nav_map_on_mouse@4499d0`
Nothing answers while a parchment is open, not even beside it (tried). At the release of the left button, all in points of the view (the loader's `point` in `sea.c` makes them):

1. `ui_nav_map_click@44fb40`: ships. His own under way (status 15, 22; of a convoy the leader) and for each of them the two it sees (`target`, `target_b`, status 15, 18, 22). The picture is centred on the ship's place; a texel that is not 0 is a hit.
   One hit is chosen, two or more open a list. The same ships are in the map's own list (+0x28a4, count +0x2908), filled in every turn for drawing.
2. A **town's dot** (`nav_pos_to_town@446d50`): above 0 and below 22 pixels from the first pair of the town's record `6ddb90`. It is entered if he has an office or a ship there, else its information opens. It works through a ship that lies on it: the ship is chosen as well.
3. `ui_nav_map_pick_battle@451140`: a symbol of a running battle, 20 pixels around its place.
4. `ui_nav_map_pick_port@44f980`: the label beside a town (fourth pair of its record, 55 x 25): the player's ship there, or the list of them.

A pirate hideout he has found is one more dot, record number `merchant.hideout` (+0xe1). The town below the mouse is `hover_town` (+0x2b04).
Right button: ships first, then town, hideout or water as a goal for what is chosen; the arrow to the Mediterranean is the area 68 .. 118, 1483 .. 1736 of the map.
