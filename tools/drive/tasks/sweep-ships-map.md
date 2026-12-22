# sweep-ships-map — every ship, convoy, route and sea-map control, every hotkey

start: save:e921011bae07

A free game, Lübeck, Councillor, 1 Jan 1346, ~642k, 7 ships, guild member. Manual §7, §9, appendix 17.1
(`docs/reference/game-guide.md` §7); ui-map.md for the panels.

Checklist:
1. **Selection:** drag a box on the sea map; Ctrl+click two ships; Ctrl+names in the F6 list; click water to deselect.
2. **Control groups** (not in the manual, `0x4247a0` → op 0xbf): hold Ctrl (`kd:17`), press 1, release; select another
   ship; press 1 alone and see the group return. Same for 2 and 9.
3. **Keys:** Tab, Shift+Tab, CapsLock then Tab; Tab on the sea map and with a window open; Keypad + and −; Pause
   (`k:19`) then give an order; ESC; F1-F11; Enter (chat box: type `players`); Del in the news; 1-4 in the trade window.
4. **Sea map:** Ctrl+right-click waypoints (more than 8), drag a route line, right-click open water (ship waits), the
   four counters in the top bar, spyglass panel of a foreign ship and convoy.
5. **F6 ship overview:** every column header, arrows, names, weapons/trade toggle, scroll.
6. **Ship panel:** goods, crew, deck pages; dismiss a captain (then try to hire sailors: the refusal); move crew,
   captain and cutlasses between two ships.
7. **Route editor** (hire a captain: Torun / Cologne / Novgorod tavern): ten stops, delete one, drag a town, drag goods
   to reorder, set-all / Max / 0 / Undo, skip and repair-only flags; **File: Save, Load onto another ship, Delete**.
8. **Convoy:** join a rival's public convoy (guild Convoys page) and leave it at sea; change a waiting public convoy's
   destination; disband one that has joiners.
9. **Blocked ships:** overload, understaff, and send a ship under repair: read each message.

steps:
- ticking == 1
forbid:
- money < 0

Should newly reach: `ui_ship_list` 0x478120 0x477da0 0x477f70 0x478340, `ui_side_menu_ship` 0x492ee0 0x495550,
`ui_autoroute_file` 0x4720d0 0x471f10, `ui_game_screen` 0x429490 0x4296c0, `ui_nav_map` 0x44d780; ops 0x6b, 0x20, 0xbf.

Report: each item, what each key did (or nothing). Save IN GAME (`shipsweep`), `rd endsave` last. Run name:
`sweep-ships-map`.
