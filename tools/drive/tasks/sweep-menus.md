# sweep-menus — options, load screen, game set-up screens, credits, letter settings

start: save:649e03d79d3f

A late free game whose disk holds several saves (`candidate`, `alderman`, `AUTO`), which the load screen needs. The run
starts at the main menu. Manual §6 (options list, game settings) and coverage-matrix.md "Start-up" and "set-up".

Checklist, in this order:
1. **Load screen:** both tabs, click rows (description pane), scroll if possible, **Delete savegame** on `AUTO` (answer
   No first, then Yes), Back.
2. **Credits**, let it run a while, leave with ESC / right click.
3. **Single Game:** type a first and last name; gender; click **World map** (every entry); click **Home town** → the
   start-town map: choose another town (e.g. Visby), look at others, back; start year (to 1355); each difficulty preset;
   **Details**: every row through all values, OK and Cancel; every objective; game speed; Back. Then set Visby, 1355,
   Patrician, objective Alderman with its shortest limit, Start; play 2 game days.
4. In game: gear → every button; **letter settings** (F7 → Configure 1185,317): each row, OK; volume sliders; game speed
   slider; save over an existing name (confirm box).
5. Quit to menu → **Options**: event videos, tooltips, convoy display, autosave (shortest), weather, details, colour
   depth, volumes; Cancel once, OK once. Load a game, play past the autosave interval (`rd` ticks are game time, the
   interval is real minutes: note whether `AUTO` changes).
6. **Resolution** 800x600 → 1024x768 → 1280x1024, last (coordinates change: `rd look` each time). If a change kills the
   session, `rd undo`, report it.
Do not press Exit.

steps:
- ticking == 1
- year >= 1355
forbid:
- money < 0

Should newly reach: `ui_start_town_screen` 0x49c410 0x49b290 0x49b5c0, `ui_load_screen` 0x435da0 0x436450 0x435510
0x435950, `ui_credits` 0x40e170 0x40e3b0, `ui_viper_list` message box, `ui_new_game_screen` 0x496e80, `engine_options`.

Report: each item, new layouts, what did nothing. Save IN GAME (`menus`), `rd endsave` last. Run name: `sweep-menus`.
