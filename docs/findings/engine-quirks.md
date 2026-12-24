# Engine quirks

Mistakes and oddities of the original Patrician III, by number. **The port reproduces them.** Commits, code and other files cite the numbers, so a number never changes its
subject and is never used again; an entry that proved wrong says so and tells what is really there.

Every entry was checked against the machine code of the English GOG build on 23 December 2026. *Status*: confirmed, amended (true in the core, details corrected), or wrong
(retracted). *Class*: bug, oddity, fact, tool. Functions are written `name@0xADDRESS`. Entries first described by the [P3Modding wiki](https://p3modding.github.io/) link to it. The web page
[tells the best ones](https://francesco149.github.io/OpenMare/quirks.html).

New entry: the next number, the same three fields, 1 to 3 paragraphs, the proof as addresses. Log whatever makes you blink before you forget why.

**Bugs: mistakes of the original** (49): 17, 67, 75, 77, 80, 82, 83, 86, 88, 105, 107, 108, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133, 134, 135, 137, 140, 141, 143, 145, 147, 148, 149, 150, 151, 152, 153, 154

**Oddities: it works, but strangely** (41): 3, 13, 14, 21, 29, 31, 33, 34, 35, 36, 37, 39, 48, 49, 50, 57, 58, 59, 60, 62, 64, 65, 69, 76, 78, 81, 91, 94, 95, 96, 97, 98, 101, 110, 111, 136, 138, 139, 142, 144, 146

**Facts about formats and structure** (54): 1, 2, 7, 8, 9, 10, 11, 12, 15, 16, 18, 19, 20, 22, 23, 27, 28, 30, 38, 40, 41, 42, 43, 44, 45, 47, 51, 52, 53, 55, 56, 61, 63, 66, 68, 70, 71, 72, 73, 74, 79, 84, 85, 87, 89, 90, 92, 93, 99, 102, 103, 104, 106, 109

**Around the engine: GOG's wrapper, our tools** (10): 4, 5, 6, 24, 25, 26, 32, 46, 54, 100

## 1. The index pages of a CPR archive are always 4,096 bytes
**Class:** fact · **Status:** confirmed 2026-12-23 (archive files and assembly) · **In play:** nothing visible

A CPR archive is a chain of chunks. Each begins with an index page: `{u32 page size, u32 used bytes, u32 file count, u32 data size}`, then the entries. The page size is 0x1000 in all 87 chunks of the two shipped archives, `used bytes` is exact, and the rest is zeros. `archiver.dll` carries the reason: its page class starts with that size (0x10002bd7) and can create an empty page (0x10002c50). The archive is mapped into memory (0x10004360), so pages are not read one by one. The DLL also accepts a second container, marked `BAUM` ("tree"), whose names are XORed with 0x89abcdef (0x10003886); the game ships none.

> 📍 `findings/cpr-archives.md`; `tools/extract/cpr.py`.

## 2. The game loads its own renderer by name, and one missing entry unloads all of it
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

`Patrician3.exe` does not import DirectDraw. `sgl_load@0x4bad00` loads `ddraw_dll.dll`, Ascaron's own renderer, despite a name that looks like Microsoft's. It looks up exactly 180 `sgl_*` functions from a table of 0x44-byte rows (a pointer to the slot, then the name). The rest of the program calls them through one-instruction jumps such as `sgl_swap_buffer@0x4bb460`.

A name that is not found gives a message box, "Missing Dll Entry: ..". The loop still tries the remaining names, then the DLL is freed again and the function returns 0. A replacement DLL must therefore export all 180.

> 📍 `sgl_load@0x4bad00`; `findings/sgl-renderer.md`, `findings/ddraw-dll.md`.

## 3. The frame counter goes up by two per frame, and nothing reads it
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

`g_frame_count@0x6dccec` is incremented in `frame_limiter@0x4bd180`, before the screen is updated and drawn, and again in `end_of_frame@0x4b8ff0`, before the picture is presented. `main_loop_body@0x4b8a40` calls both once, so the counter runs at twice the frame rate.

The only other instruction that names the address sets it to 0 at start-up (0x4bc71c). No code compares it, saves it or sends it over the network. It is probably a leftover debugging aid that two authors each counted in their own place. The double step has no effect on the game.

> 📍 `frame_limiter@0x4bd180`, `end_of_frame@0x4b8ff0`.

## 4. The `ddraw.dll` of the GOG release is a wrapper around Direct3D 9
**Class:** tool · **Status:** confirmed 2026-12-23 (assembly) · **In play:** the wrapper's own options in `dxcfg.ini`

The `ddraw.dll` beside the GOG game is not Microsoft's and not part of the original. It implements DirectDraw on top of `Direct3DCreate9`, reads `dxcfg.ini`, and shadows the system DLL because Windows searches the program's directory first. It imports `EnumDisplaySettingsA` but no `ChangeDisplaySettings`. Ascaron's renderer (quirk 2) is the layer above it.

> 📍 `findings/gog-ddraw-wrapper.md`.

## 5. GOG's DirectDraw object starts with eight method tables, one per interface version
**Class:** tool · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

The constructor at 0x1801a560 of GOG's `ddraw.dll` stores eight method tables in the first 32 bytes: IDirectDraw, 2, 4, 7 (23, 24, 28 and 30 methods), then IDirect3D, 2, 3, 7 (9, 9, 12 and 8). It first stores other tables whose entries all lead to 0x180f9a53, then replaces them. Those are the compiler's tables for the abstract base classes: the stub ends the program with "pure virtual function call". Nothing about the double write is strange.

> 📍 `findings/gog-ddraw-wrapper.md`.

## 6. GOG's wrapper creates its device when the display mode is set, not in SetCooperativeLevel
**Class:** tool · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

`SetCooperativeLevel` (0x1801c3e0) tests the flags against 0x11 (full screen or exclusive) and remembers whether the program asked for a normal window. It creates no device itself. The device is made in the display mode function (0x1801c870). When the level changes between normal and exclusive, `SetCooperativeLevel` calls that function again. A program that stays at the normal level and never sets a mode does not get there, which earlier looked like a test of the flag.

> 📍 `findings/gog-ddraw-wrapper.md`.

## 7. File names inside the archives are German in the English version too
**Class:** fact · **Status:** confirmed 2026-12-23 (archive index) · **In play:** nothing visible

Only the texts were translated. The archive `p2arch0_eng.cpr` has 6,485 files: 452 names contain `kneipe` (tavern), 655 `gebaeude` (building), 380 `mauer` (wall), 50 `kapelle` (chapel); none contains `tavern`, `church` or `chapel`. Section and key names in the ini files are German as well, for example `[Gebaeude] Titel` in `scripts\sound.ini`.

Useful words: `Abstimmung` vote, `Brief` letter, `Kontor` trading office, `Pergament` parchment, `Rahmen` frame, `Seeschlacht` sea battle, `Stadtkarte` town map, `Wappen` coat of arms, `Werft` shipyard. Search for the German word first.

> 📍 `findings/cpr-archives.md`.

## 8. The value 0x28 in the network menu means "no home town chosen"; there is no "no scene" marker
**Class:** fact · **Status:** wrong, retracted 2026-12-23 (assembly) · **In play:** nothing visible

Two classes with a field at the same offset were taken for one. In the network menu (`ui_menu_t`) +0x214 is a town number: `ui_menu_tick@0x43fa80` compares it with the number of towns and uses it to look up a name. `ui_menu_enter_page@0x4392e0` and `ui_menu_fill_sessions@0x439680` set it to 0x28 = 40, one more than the highest town number the world has room for, and 0x43e9bd refuses to go on while it is still 40.

In the screen list (`g_screen_list@0x6da5f0`) +0x214 is the number of the current mouse cursor. `ui_screen_list_get_cursor@0x4b9540` returns 0 when it is negative and otherwise the cursor view from +0x1e8. It has no test for 0x28.

> 📍 `findings/main-menu.md`.

## 9. The screen list contains two animations of 216 bytes: the mouse cursors
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

`ui_screen_list_ctor@0x4b8740` builds an array of two `anim2d_t`, 0xd8 bytes each, at +0x20 of `g_screen_list@0x6da5f0`. They are the animations of the two cursors, not the title and menu screens. The main game screen (`ui_game_screen_ctor@0x422fc0`) also embeds its parts: two arrays of five text boxes of 0xa0 bytes at +0x168 and +0x494, and 13 separate `anim2d_t` from +0x808 on.

> 📍 `ui_screen_list_t` in `kb/types.h`.

## 10. A button remembers one click until somebody asks; only repeat buttons use a timer
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** holding an arrow button repeats, holding others does nothing

`ui_viper_button_poll@0x4c78b0` answers "did it fire?" and clears the answer. For normal buttons it is a flag (+0xbc), set when the mouse button goes up over a button that was also pressed there. There is no debounce timer.

Buttons of kind 2 (+0xb8) keep the flag while they are held. They fire at once, after the first delay (+0xe0) again, and then every +0xdc milliseconds; both values come from the button's ini section. The clock is `g_total_ms@0x6dccf8`. The eight state bytes at +0x204 belong to the network menu and its eight items (0x80 = selected, 0x02 = activated), not to buttons in general.

> 📍 `ui_viper_button_on_mouse@0x4c6b90`, `ui_menu_tick_items@0x43d030`.

## 11. The world is a set of flat arrays with fixed record sizes
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

Records are found by multiplying the index with the size, written into the code as shifts and additions. A record can therefore not grow without changing many places.

| record | array pointer | size |
|---|---|---:|
| town | `g_game_world` +0x68 (0x6de508) | 0x9f8 |
| business | +0x70 | 0x14 |
| trading office | +0x74, `office_at@0x530400` | 0x44c |
| merchant | +0x78, `merchant_at@0x5303c0` | 0x650 |
| ship | `g_ships` +4 (0x6dd7a4) | 0x180 |
| convoy | `g_ships` +8 (0x6dd7a8) | 0x3c |
| second town record | `g_town_sides@0x6df270` | 0x1024 |

> 📍 `kb/types.h`, `kb/layout.tsv`; `findings/economy-records.md`, `findings/ships-convoys.md`.

## 12. The debug dialogs use ordinary Windows list boxes
**Class:** fact · **Status:** wrong, retracted 2026-12-23 (assembly) · **In play:** nothing visible

The entry claimed a private message protocol. The numbers are standard Windows messages: 0x180 `LB_ADDSTRING`, 0x184 `LB_RESETCONTENT`, 0x186 `LB_SETCURSEL`, 0x19a `LB_SETITEMDATA`. Next to them the same dialogs send the combo box versions 0x143, 0x14b, 0x14e and 0x151. The value 0xffffff is data attached to a list line (`CB_SETITEMDATA`, 0x42066b), not a "nothing selected" code. All of it is in the developers' debug dialogs; the windows of the game are drawn by the engine.

> 📍 `dlg_debug_b_update@0x41fc40`, `dlg_debug_d_fill_convoys@0x420490`.

## 13. Every ini file is parsed once into memory, and a loose file on disk beats the archive
**Class:** oddity · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible; useful for modding

`ini_lookup@0x4be1e0` finds a key in a map that holds whole files. A file is parsed at its first use by `ini_parse_file@0x4be680`: it tries `fopen` on the plain path first and opens the archive member only if that fails. A file `scripts\sound.ini` in the game directory thus replaces the packed one. Lines go through a buffer of 1,024 bytes.

There is a second path without the map: the Windows function `GetPrivateProfileStringA`, then a scan of the archived file by hand. It needs caching to be off (+0x30), which happens only when the program shuts down (0x463c72).

Many callers share one result buffer, `g_ini_text_buf@0x6dbb58` (4,096 bytes), and must copy the text before the next read.

> 📍 `ini_read_string@0x4be060`, `ini_set_caching@0x4bf110`.

## 14. If the sound card refuses, the game halves the sample rate, then starts again with 8 bits
**Class:** oddity · **Status:** amended 2026-12-23 (assembly) · **In play:** worse sound, or silence without a message

`sound_mgr_open_device@0x441e10` first asks the Miles library for DirectSound. If that fails, or the driver calls itself "Emulated", it switches to the older waveOut at the same rate. If waveOut fails too, the rate is halved: 44,100, 22,050, 11,025 Hz. Below 11,025 Hz it sets 8 bits, goes back to 44,100 and walks down once more. After that the driver pointer (+0x68) stays 0, every sound function returns at once, and the player is told nothing.

At start-up `sgl_load_settings@0x4bc010` limits the configured rate to 11,025..44,100 and replaces values that are not a multiple of 11,025 with a default.

> 📍 `g_sound_mgr@0x6cbdb8`.

## 15. A new piece of music pushes the old one into a second slot
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** music changes, volume

`sound_mgr_play_music@0x4426c0` keeps the current stream at +8 of the sound manager and the previous one at +0xc; the time of the change is stored too. Speech has its own stream at +0x10.

- `sound_mgr_get_music_left@0x442c20` returns the total length minus the position: the milliseconds still to play. It is not a distance from a loop start.
- Volume is `setting in percent * volume of the title / 100`, cut to a whole number and limited to 0..127, the range of the Miles library.
- `sound_mgr_load_titles@0x441cd0` allocates one extra dword in front of its list. That is where the C++ compiler stores the length of an array of objects, not a spare entry.

> 📍 `g_sound_mgr@0x6cbdb8`.

## 16. The game date is stored as day, month and year beside a clock of 256 ticks a day
**Class:** fact · **Status:** wrong, retracted 2026-12-23 (assembly) · **In play:** nothing visible

The first bytes of `g_game_world@0x6de4a0` are not month, town and season. They are: +0 day of the month (from 1), +1 month (0 = January), +2 year (16 bits), +4 day of the year (from 0). The code sometimes reads the first four bytes as one number to compare dates.

The clock is +0x14: `game_world_advance@0x530e80` adds 1 per tick and does the daily work when the low byte is 0, so a day has 256 ticks. The function is called directly by `session_drain_ops@0x546870`; no virtual call or screen change is involved.

> 📍 `game_world_t` in `kb/types.h`; `findings/game-world-tick.md`.

## 17. The program checks whether its map data loaded, and then ignores the answer
**Class:** bug · **Status:** amended 2026-12-23 (assembly) · **In play:** a missing file gives a broken world instead of an error message

The low-level functions do report errors: `arc_file_open@0x402760` returns 0 for a missing file. The callers lose it. `nav_load@0x444d30` returns 0 when one of the three sea navigation files cannot be opened, and none of its five callers looks at the result. The game goes on with the tables read so far.

Read lengths are not checked here either. Only `town_map_load_tow@0x4f9b40` compares the number of bytes read with the file length. For a missing town map there is a plan B: `town_view_load_town_map@0x58eb30` fills the grid with plain ground (`town_view_load_fallback@0x58b680`).

> 📍 `nav_load@0x444d30`; `findings/save-load.md`.

## 18. Missions are small byte code programs, run by one function of 24 KB
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** the campaign and mission maps

`mission_script_run@0x4ecf64` is 24,270 bytes long. It takes the current line of a compiled mission file, reads one byte as the command and jumps through a table: codes 1 to 0xfb, of which 138 are in use. Code 0 and codes from 0xfd up leave the normal path. It is started by the scheduler as task type 27. Ordinary trade contracts do not use it.

The "sizes from 0x16d00 to 0x2ac600" once listed here are times. They come from `sched_run_game_goal@0x4e4a44`, which checks the goal of a game: 0x16d00 is one year (365 days of 256 ticks), 0x2ac600 is 30 years.

> 📍 `mission_script_load@0x5116f0`, `sched_run_game_goal@0x4e4a44`.

## 19. The archive accepts both kinds of slash and ignores case, umlauts included
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

The game asks for `iso/towns/stadtplatz01.tow`; the archive stores the name with backslashes. `archiver.dll` compares names through a table of 256 characters (0x10004bb0) that turns A..Z into a..z, `Ä Ö Ü` into `ä ö ü` and `/` into `\`. An ordinary open therefore needs no preparation.

Only the wildcard search replaces the slashes in the game itself: `file_find_first@0x4aecd0` changes them in its pattern, because it compares with the Windows function `PathMatchSpecA`. It then adds the matching names in alphabetical order.

> 📍 `file_find_first@0x4aecd0`; `findings/cpr-archives.md`.

## 20. Directions in a town are one byte: a full turn is 256, one step is 32
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

`town_view_step_cell@0x58b740` knows eight directions, 0x00, 0x20 .. 0xe0, through a chain of comparisons. Rows of the map are shifted by half a tile, so "up" (0) moves two rows and a diagonal moves one row; whether the column changes depends on the row being odd.

`town_view_world_to_cell@0x58d030` uses the same bytes for a neat trick. It divides the pixel position by the tile size, then looks up the pixel in a picture of one tile. The value there is either a direction, "you are really in the neighbour on that side", or above 0xe0 for "inside". A ratio 0x22/0x16 does not occur in it.

`creature_create@0x557d10` makes the moving figures: types 0..36 without 12, so 36 classes of 0x24 to 0x9c bytes.

> 📍 `findings/ingame-sim-objects.md`.

## 21. The ship menu shows false figures for other people's ships, and five more small formulas
**Class:** oddity · **Status:** wrong in most points, rewritten 2026-12-23 (assembly) · **In play:** crew, artillery, condition and load of foreign ships are off

- **Foreign ships.** For a ship that is not yours, the menu shows `v - ((ship index % k) - k/2) * v / 100`. For condition and artillery k is 20 (about 10 % either way), for the crew 40 (20 %), for the load 70 (35 %). The deviation hangs on the ship's index, so it is always the same for one ship.
- **Hold.** 200 units are one barrel. `ui_menu_ship_sum_convoy@0x492150` rounds the space taken by weapons up to whole barrels. 200 is not a number of ticks.
- **Citizens.** The next change in the number of walking figures of a class comes after `2,000,000 / gap` milliseconds. The gap is the distance to the wanted number and at least 10, so at most 200 seconds pass (0x59693c).
- **Shaking picture.** `ui_menu_ship_shake_picture@0x48db50` moves a picture by up to one pixel per axis every 150 ms and draws a new direction with `rand() % 3 - 1` at the edge.
- **Animals on the sea map.** `ui_nav_map_tick_animals@0x458050` picks one of ten areas; the weights at 0x66d918 are percentages and add up to 100.
- **Text.** `text_layout_parse@0x462520` understands `\l`, `\r` and `\c` (alignment), `\f` (font) and more.

> 📍 `ship_get_shown_health@0x495340`, `ship_get_shown_sailors@0x4953c0`, `ship_get_shown_cannons@0x495450`, `ship_get_shown_load@0x4954c0`.

## 22. A texture carries its own blend mode, and mode 1 is real transparency
**Class:** fact · **Status:** wrong, retracted 2026-12-23 (assembly) · **In play:** nothing visible

The mode does not depend on the colour depth of the target, and the renderer can blend by alpha. The function at 0x5014050 of Ascaron's renderer picks a drawing routine from the mode byte of the source texture (+0x37), its format flags (+0x34) and the constant colour:

| mode | result |
|---|---|
| 1 | by format and colour: copy with a colour key, or blend `d + (s - d) * alpha` |
| 2 | multiply |
| 3 | add |
| 5 | multiply times two, saturated |
| others | plain copy |

Textures with a palette have a parallel set, 11 numbers higher. For modes 2 and 3 a constant colour of white selects a faster routine without the extra multiplication. The routines are hand-written assembler in the DLL's `ASSEG` section, not code generated at run time; at start-up only the jumps to the variant for the processor are patched.

> 📍 `findings/sgl-asseg.md`, `findings/sgl-renderer.md`.

## 23. The message loop serves every window of the thread, not only the game's
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

`main_loop_body@0x4b8a40` calls `PeekMessageA` with no window handle and no filter, so messages for helper windows of Windows (text input, OLE) pass through the same loop. A tool that watches the loop must recognise the game window by its MFC class name (`Afx:..`), not by "the last window that got a message".

The loop dispatches everything until the queue is empty, then draws one frame. While the flag at +0x229 of the screen list is set, it removes messages without dispatching them.

> 📍 `main_loop_body@0x4b8a40`; `findings/input-trace.md`.

## 24. Under a virtual clock the running time can start with a huge jump
**Class:** tool · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

`g_total_ms@0x6dccf8` is the sum of all frame times. At start-up it is set to 0 and `g_now_ms@0x6dccf0` to the Windows time (0x4bc726). Each frame adds the difference to the previous one, with no upper limit. A test tool that replaces the Windows clock only after start-up makes the first difference enormous, and animations read that sum. Replace the clock before the first call. In the normal game the jump does not occur.

> 📍 `frame_limiter@0x4bd180`.

## 25. The first hand-written port captured its pictures one frame late
**Class:** tool · **Status:** unsettled 2026-12-23 (that program is retired) · **In play:** nothing visible

A picture grabbed on the first frame of a screen came out black in the old program `openmare.exe`. The cause was never found, and the program is no longer in use. The original has a fixed order: `end_of_frame@0x4b8ff0` first presents the frame and then, if the screenshot keys were pressed, calls `sgl_grab_screen@0x4bb550` with the arguments 2 and 0. Running the old program with the grab at that place would settle it.

> 📍 `end_of_frame@0x4b8ff0`.

## 26. The mark 0x80 in mouse messages comes from GOG's wrapper, not from the game
**Class:** tool · **Status:** wrong about the cause, corrected 2026-12-23 (assembly) · **In play:** nothing visible

Replayed mouse moves lit up the main menu only when bit 0x80 was set in `wParam`. The game does not test that bit: `app_main_window_on_mouse_move@0x4c0d30` hands the flags on, and `ui_screen_on_mouse_move@0x4b6650` never reads them.

The bit belongs to GOG's `ddraw.dll`. Its replacement for `PeekMessageA` converts the mouse position from the desktop to the game picture and sets 0x80 as "already converted". Its window procedure removes the mark, and converts every message without it. An unmarked artificial message was therefore converted once too often and landed beside the menu item.

> 📍 `findings/gog-ddraw-wrapper.md`, "Handlers" and "Window procedure".

## 27. Screens are repainted by dirty rectangles; the item in slot +0xd4 is the one being dragged
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

`ui_view_invalidate@0x4b1b10` (virtual slot +0xd4) draws nothing. It passes the full size of the view to `ui_view_invalidate_rect@0x4b1ad0`, which stores the rectangle at +0x4c and hands it to the parent. `ui_view_add_clip@0x4b1980` later adds it to the clip list of each screen buffer.

`ui_screen_draw_children@0x4b57c0` invalidates one child in every frame: the one whose number is in the field +0xd4. That is the view that follows the mouse, not a selected menu item.

The golden glow of the title menu is separate. `ui_title_draw@0x42f280` draws the lit item at full strength and lets items that were left fade out over 500 ms.

> 📍 `findings/main-menu.md`.

## 28. The "draw me anyway" flag of a view lives for one frame
**Class:** fact · **Status:** wrong, retracted 2026-12-23 (assembly) · **In play:** nothing visible

The entry claimed that the flag +0xc is never cleared. It is. `ui_view_set_visible@0x4b21a0` sets it when a view is shown or hidden, and so does adding a screen (0x4b9107). At the end of each frame `main_loop_body@0x4b8a40` calls the screens' second pass, `ui_screen_post_tick@0x4b7020`. That calls slot +0xf8 of every child that is visible or forced, and `ui_view_post_tick@0x4b2410` writes 0.

The purpose is simple: a view that was just hidden must be visited once more, so that its rectangle gets into the clip list and the background is painted over it.

> 📍 `ui_view_post_tick@0x4b2410`, `ui_screen_draw_children@0x4b57c0`.

## 29. Interface sounds hang on the state of a button, and leaving the hover state is silent
**Class:** oddity · **Status:** amended 2026-12-23 (assembly) · **In play:** the clicks and ticks of buttons

Every view has four sound numbers at +0x70, one per state: disabled, normal, under the mouse, pressed; -1 is silent. `ui_view_set_state@0x4023e0` plays the sound of the new state, except when the old state was "under the mouse". So moving off a button is silent.

`ui_view_press@0x4b2320` therefore plays the press sound itself and then sets the state. If the button was not in the hover state before, both functions play it.

`effect_list_play@0x4c45a0` has four sample handles. If all are busy, the sound is dropped. `g_effect_list@0x6dccdc` is a pointer to the list; it is 0 without a sound device.

> 📍 `ui_view_play_state_sound@0x4b1ea0`.

## 30. Mouse events reach a screen through three layers that no direct call shows
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

Windows messages enter through an MFC message map, a table of 24-byte rows in the data section; the one for `WM_MOUSEMOVE` at 0x671070 names `app_main_window_on_mouse_move@0x4c0d30`. Such handlers have no caller in the code, so a disassembler may miss them. The handler scales the position to the game screen and calls `ui_screen_list_on_mouse_move@0x4b93e0`, which takes the screen on top and calls its virtual slot +0x14c. A left click goes the same way: 0x4c0c20, `ui_screen_list_on_left_down@0x4b9320`, slot +0x13c.

> 📍 `findings/main-menu.md`.

## 31. The main menu has no buttons: a hidden picture tells which item is under the mouse
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** the clickable areas follow the drawn shapes

`ui_title_on_mouse@0x42f9b0` looks only at the part left of x = 427 and below y = 186. There it reads one byte at `y * width + x` from a mask as large as the screen. Values 0..7 are the menu items; anything higher is no item. The texts are part of the artwork.

Pressing plays sound 8000 and remembers the item. Letting go counts only on the same item. `ui_title_on_frame@0x42f4f0` then opens the screen through a table of eight cases.

An item that the mouse leaves gets the time "now + 500 ms", and `ui_title_draw@0x42f280` fades its glow until then.

> 📍 `findings/main-menu.md`.

## 32. Guessed call stacks from Frida are reliable only for the first caller
**Class:** tool · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

Frida's `Backtracer.FUZZY` takes everything on the stack that looks like a return address. It once named `ui_view_set_visible@0x4b21a0` as a caller of the town loader `town_view_load_town_map@0x58eb30`. The real callers are only `town_view_enter_town_battle@0x58a310` and `town_view_enter_town@0x58a4f0`. This project no longer uses Frida; for other projects the rule is to check every deeper frame in the code.

## 33. A town map is read in one piece, and the last eight bytes are ignored for pirate hideouts
**Class:** oddity · **Status:** amended 2026-12-23 (assembly and files) · **In play:** nothing visible

`town_view_load_town_file@0x58e8c0` reads a whole `.town` file into memory: two bytes, width and height, two grids of `width * height` cells of 4 bytes, the start position of the view, and a second pair of numbers if bytes are left. The size of the file is never compared with width and height, so a cut-off file is read past its end.

All 61 shipped maps are 128 x 226 and have both pairs. The second one is set to 0 for map numbers above 0xc0, the four pirate hideouts. In `253.town` it contains 1 and 4, which are thrown away.

`nav_load@0x444d30` does the opposite with `matrix_int.dat`: 350 x 350 separate reads of 6 bytes.

> 📍 `findings/save-load.md`.

## 34. The town loader clears its grids and then overwrites every cell
**Class:** oddity · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

`town_view_load_town_file@0x58e8c0` allocates two grids of `width * height * 4` bytes, or keeps the old ones if the size is unchanged. It fills them with 0 and then copies all `width * height` cells from the file, one 16-bit value and two bytes each. The copy always covers the whole grid, so the clearing never matters, neither for new nor for reused memory. It is a harmless habit.

> 📍 `town_view_load_town_file@0x58e8c0`.

## 35. In the path files of a town, group 4 holds the places for anglers
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** anglers spread over the fishing places

A town has two files with points. `.spawn` is a list of groups `{id, count, count pairs}`. `.nodes` is one level deeper: `{id, number of paths}`, and each path has its own count and pairs. Both are read until the file ends.

One group is special. For id 4 in `.nodes`, `town_view_load_town_map@0x58eb30` allocates an extra byte per path (+0xc59c) and sets it to 1, which means "free". `creature_fisherman_spawn@0x569c20` goes through these places, takes the free one nearest to the wanted position and sets its byte to 0. If none is free, it uses the first. The id is compared as a plain number in the loader; nothing in the file says what it stands for.

> 📍 `town_view_load_town_map@0x58eb30`; `findings/save-load.md`.

## 36. Opening an archive file takes a mode that is never used
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

`arc_file_open@0x402760` has two arguments, a name and a mode, and removes both from the stack, but reads only the name. `arc_CreateFile` in `archiver.dll` has no parameter for a mode either. Callers still pass one: 0x8000 for town maps, 0x8020 for navigation data, 0 for town squares.

The numbers fit the C function `_open`: 0x8000 is `_O_BINARY` and 0x20 is `_O_SEQUENTIAL`. The class was probably written for ordinary files first and later switched to the archive without touching its callers.

> 📍 `arc_file_open@0x402760`.

## 37. The table of sea routes leaves two bytes of every cell uninitialised
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly and files) · **In play:** nothing visible

`nav_load@0x444d30` reads `matrix_int.dat` cell by cell: 6 bytes from the file into slots of 8. The memory is not cleared, so the last two bytes of each cell keep whatever was there before. With 350 x 350 cells that is 245,000 bytes. They are padding of the record; it matters only to someone who compares memory dumps.

`nav_vec.dat` starts with two 16-bit numbers, 350 and 0. The first is the count; the second is read into a local variable and forgotten.

> 📍 `nav_load@0x444d30`; `findings/save-load.md`.

## 38. The reader of town squares still understands three older versions
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

`town_map_parse@0x4f9770` serves the `.tow` files (always version 0x85) and the maps in saved games (version of the save):

- below 0x69: two bytes for +0x64 come early and are copied to +0x66; ten more bytes are skipped;
- below 0x7d: only 16 of the 32 bytes at +0x2c are read, the rest is 0xff. The block at +0x4c is 0, except that version 0x7c itself brings its first 8 bytes;
- from 0x7d on: both blocks are read in full, 32 and 16 bytes.

If there is no memory for the tiles, rows and columns become 0, but the function still returns the position behind the tiles. The rest of the save can then be read correctly.

> 📍 `town_map_load_tow@0x4f9b40`, `town_map_t` in `kb/types.h`.

## 39. Five pirate fleets share four hideout maps
**Class:** oddity · **Status:** wrong, retracted 2026-12-23 (assembly) · **In play:** two pirate hideouts can look the same

What was described as a fallback for bad town numbers is the normal way to a pirate hideout. A map code whose low 7 bits are not below the number of towns counts down from 0xfe: 0xfe is the first of the five fleets in `g_ships` (+0xc), 0xfa the last. The code computes the address backwards from 0x6ddba4 and does not check it. 0xff has a meaning of its own.

`pirate_fleet_town_map@0x515d20` then returns `0xfe - (fleet[0xf] & 3)`, one of the files `251.town` to `254.town`. The value is chosen when the fleet is set up (`pirate_fleet_setup@0x513d80`): 1 for certain places, otherwise 0, 2 or 3 from a number modulo 3. The same translation is repeated in three functions.

> 📍 `town_view_load_town_map@0x58eb30`, `town_view_load_ground_texture@0x58f1b0`, `town_view_get_map_index@0x59b4b0`.

## 40. The number of visible map rows is twice the height in tiles, rounded up
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

Rows of the town map are half a tile apart. The engine therefore computes `r = (float)(view height + offset) / (tile height + 1)` and takes `ceil(2 * r)`; columns are a plain `ceil(width / tile width)`. A view 616 pixels high with 32 pixels per tile has r = 19.25 and shows 39 rows. All steps are rounded to 32-bit floats.

The formula stands in three places: `town_view_load_town_map@0x58eb30`, `town_view_set_scroll@0x590ae0` and `town_view_get_visible_rows@0x593b70`. `town_view_set_scroll` also makes the row even, so the map always scrolls by whole tiles.

> 📍 `findings/save-load.md`, `findings/x87-float-semantics.md`.

## 41. Byte 3 of a ground cell says how far down the map to look for tall sprites
**Class:** fact · **Status:** retracted and rewritten 2026-12-23 (assembly) · **In play:** nothing visible

A ground cell is 4 bytes: `u16 tile, u8 sub-image (0xff = empty), u8 look-ahead`. `town_view_draw_terrain@0x590f30` draws the rows inside the view, then walks the rows just below its lower edge. For a cell there with byte 3 = n it visits n more cells, each two rows further **down** the map in the same column (`cell + 8 * map_width`), and lets the sprites that reach up into the view join a list sorted by screen y. So the byte is no height and no object count: it is the distance, in double rows, to the furthest sprite below that can still cover this cell.

The shipped `0.town` agrees: all 2,777 non-zero bytes of the ground layer, and 4,883 of 4,891 in the object layer, lead to a cell with a sprite. In the object layer 4,234 of them sit on cells with no sprite of their own.

The neighbour `town_view_draw_grid_overlay@0x590e20` looks similar but reads another grid, one byte per cell (`+0x51c`), and draws one fixed bitmap on every marked cell.

> 📍 `town_view_draw_terrain@0x590f30`, `town_view_draw_objects@0x591440`, `town_view_draw_grid_overlay@0x590e20`; `findings/save-load.md`

## 42. A tile's id is stored inside its .let file, not in its name or its place in the list
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

`town_view_load_tiles@0x589360` goes through `iso\let\files.lst` (923 names; without that list it searches the folder for `*.let`). It reads the tile id as a u16 at offset 2 and the sprite type at offset 4, creates the sprite and stores it with `tile_table_set@0x586d90`. The shipped ids are exactly 1..923. The table is a growing array embedded at `view + 0x94`, so its data pointer is `view + 0x98`; it grows to id + 100 entries when an id does not fit.

> 📍 `town_view_load_tiles@0x589360`, `tile_table_set@0x586d90`; `findings/save-load.md`

## 43. Many .let file names say nothing: the picture path inside tells what a tile is
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

A `.let` file describes a sprite; the pixels are in an `.aim` file it names. The game's own `sprite_def_load@0x551000` reads it: bytes `00 52`, u16 tile id at 2, u8 sprite type at 4, colour key at 8 (`0xffff00ff`, magenta, in all 923), four u16 at 12, 16, 20 and 24 (the last two are the image size), u8 rows at 28 and columns at 32, a block that depends on the class, then rows + columns - 1 source rectangles of four u32, and the length-prefixed image path. Names such as `1_1.let`, `2_9.let` and `8_1.let` are all variants of the harbour water `wasser_neu.aim`.

> 📍 `sprite_def_load@0x551000`, `sprite_tile_load@0x552a70` (virtual slot +0x34), `sprite_create@0x54f7e0`

## 44. The right-hand frame of the game screen is placed by adding up picture widths
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** the side panel keeps its size at every resolution; only the map grows

`scripts/screenGame.ini` has three versions (800, 1024, 1280) of the top-left bar and of the bottom-right corner, but one version of the three right-hand bars, with positions for 800 x 600. `ui_game_screen_enter_game@0x429a40` replaces their x: the top-right bar and the vertical bar start where the top-left bar of this resolution ends, and the horizontal bar starts one vertical bar width (24) further right. The result is the 800 position plus (screen width - 800): 516 becomes 740 at 1024 and 996 at 1280. The panel is always 284 pixels wide.

> 📍 `ui_game_screen_enter_game@0x429a40`; `findings/ingame-ui-frame.md`

## 45. The minimap is painted once when a town loads: flat colours with a stretched picture over them
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

`town_minimap_build@0x59ceb0` makes a surface of (2 * map width + 1) x map height, 257 x 226 for a map of 128 x 226 cells. `town_minimap_colour_cells@0x59ca00` fills it with one flat colour per ground tile type. The town's own painting (`view + 0xc32c`, 272 x 155 in the first town) is stretched to that size, every byte goes through a 256-entry table, and it is multiplied over the colours (quirk #51). A second colour pass adds the object layer, where a building gets the colour of its owner. If the result is larger than the widget it is shrunk once more.

The table flattens contrast: 0..92 become 93..86, 93..152 stay, 153..255 become 164..172. The dark end is reversed (0 gives 93, 92 gives 86).

Per frame only the finished picture, the grey view frame (`0xff646464`) and a 3 x 3 dot per ship are drawn.

> 📍 `town_minimap_build@0x59ceb0`, `town_minimap_colour_cells@0x59ca00`, `town_minimap_ctor@0x59c200`, `town_minimap_draw@0x59c590`

## 46. The minimap surface is drawn by the CPU; the "GPU surface" explanation was wrong
**Class:** tool · **Status:** retracted and rewritten 2026-12-23 (assembly) · **In play:** nothing visible

An earlier entry explained a hardware watchpoint that never fired by saying the minimap is rendered on the graphics card. It is not. The SGL renderer draws into ordinary memory with its own assembler kernels, and the texture flags `0x5000010` mean blend mode 5 (the high byte) plus smooth stretching (`0x10`), not "render target". Why the watchpoint missed the writes is not known.

> 📍 SGL `0x5014740`, `0x5014050`; `findings/sgl-asseg.md`

## 47. A tile's terrain type is one byte copied from its .let file
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

The minimap asks each tile sprite for its type through virtual slot +0x50. For plain terrain that is `sprite_tile_get_type@0x552ad0`: return the byte at definition +0x2d. `sprite_def_load@0x551000` copied it from offset 4 of the file, the same value the loader gave to `sprite_create@0x54f7e0` to pick the class. The constructor only clears it. Terrain, cliffs (type 26) and trees (type 20) share the base class.

> 📍 `sprite_tile_get_type@0x552ad0`, `sprite_def_load@0x551000`, `sprite_tile_ctor@0x552820`

## 48. Every blended sprite comes out slightly too dark: full white is multiplied by 255/256, twice
**Class:** oddity · **Status:** amended 2026-12-23 (assembly) · **In play:** colours up to 3 of 255 too dark; not noticeable by eye

The SGL's blend kernels multiply without rounding up: `(source * colour) >> 8`, then `target + ((source - target) * alpha >> 8)`. A sprite drawn with the neutral colour, opaque white, should come out unchanged. But `v * 255 >> 8` is v - 1, and the alpha of 255 has itself become 254. Over black an opaque pixel v therefore ends as `((v - 1) * 254) >> 8`: 129 gives 127, 214 gives 211, 255 gives 252.

This is not a property of palette textures, as first thought. It concerns every draw that takes the blend path (blend mode 1 with an alpha texture). Plain and colour-keyed copies are exact, which is why neighbouring parts of the same screen can be exact and off by 2 or 3.

> 📍 SGL kernel `0x508e523` (8-bit with palette), `0x508ddc9` (32-bit), chosen by `0x5014050`; `findings/sgl-asseg.md`

## 49. The money display is an odometer that rolls in steps of 8, 17, 107, 1007 ..
**Class:** oddity · **Status:** amended 2026-12-23 (assembly) · **In play:** the gold figure runs after your real balance for a second or two

`ui_game_screen_on_frame@0x423840` keeps a displayed amount (`+0x7c0`) apart from the merchant's gold and moves it once per `MoneyUpdateMS` (60 ms). The step is c + 7, where c is the smallest power of ten that is at least a tenth of the gap (divided as integers). So the step is 8 for a gap below 20, 17 up to 109, 107 up to 1,009, 1,007 up to 10,009, and so on; it never passes the target. The 7 keeps the last digits turning. From 0 to 30,000 takes 24 steps, a million takes 39. Late frames catch up by doing several steps.

The coin beside the figure is animated for exactly as long: before it starts, the code runs the whole roll once in a loop just to count its steps.

> 📍 `ui_game_screen_on_frame@0x423840` (count `0x424028`, roll `0x424124`); `findings/ingame-ui-frame.md`

## 50. The hourglass is the clock of the game day, and it turns over at midnight
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** the sand shows the time of day; the glass flips when the date changes

A day has 256 ticks. The widget has 32 sand pictures, so each stands for 8 ticks: `ui_game_screen_on_frame@0x423840` shows picture (tick & 0xff) / 8 as a still. During the first 8 ticks of a day it plays the turn-over animation instead, for 200 ms scaled down by the ticks already gone, starting at the matching frame. The speed of the sand is therefore the speed of the game: about two minutes per glass at the slowest setting, 20 seconds at the fastest (quirk #58).

> 📍 `ui_game_screen_on_frame@0x423840` (flip `0x423f92`, still `0x423fe8`), `ui_anim_button_play@0x4af740`

## 51. The minimap's texture is a painting multiplied over flat colours at double strength
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

In `town_minimap_build@0x59ceb0` the stretched painting is a surface with flags `0x5000010`. The high byte is the SGL's blend mode; 5 means `2 * source * target / 256`, saturated. So a painting value of 128 leaves the terrain colour as it is, darker values shade it and lighter ones brighten it: the colour comes from the terrain type, the grain from the painting. Before the stretch the painting's own flags are set to 0 with `sgl_ChangeTextureFlags`, to get a plain copy, and restored afterwards.

The 24-bit pixels in the `.aim` file are stored blue, green, red, the usual order of Windows bitmaps.

> 📍 `town_minimap_build@0x59ceb0`, SGL kernel `0x508d530`; `findings/ingame-minimap.md`

## 52. An object in the town view gets the first free number, and buildings are not in that list
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

`creature_table_find_free_id@0x568a70` returns the first empty slot of the view's creature table, so an id only tells what was free at that moment. The type 0..36 given to `creature_create@0x557d10` is the class (type 12 is unused). A creature may build others as its parts, and those are never registered, so far more objects are created than have an id. The table holds figures such as citizens, birds, ships and flags; the houses of a town are tiles of the object grid.

> 📍 `creature_table_find_free_id@0x568a70`, `creature_table_register@0x568b20`, `creature_create@0x557d10`

## 53. A creature sprite needs 1, 2, 4, 8 .. directions, and its file names its own class
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

`creature_draw_sprite@0x559470` picks the direction with a mask: `((heading * n + 0x80) >> 8) & (n - 1)`, with n from offset 0x14 of the `.lcr` file. A count that is no power of two would silently show wrong directions. The 267 files in `iso\lcr\files.lst` use 1, 8, 16 and 32. Offset 4 holds the creature type, which the loader passes to `creature_create@0x557d10`: there is no separate table of files and classes. The 267 files cover 35 types.

> 📍 `creature_draw_sprite@0x559470`, `lcr_file_read_type@0x558d00`, `creature_loader_load@0x558770`

## 54. Trees and buildings share one anchor: the "11 pixels lower" rule was ours
**Class:** tool · **Status:** retracted and rewritten 2026-12-23 (assembly) · **In play:** nothing visible

An earlier entry said that building tiles stand 11 pixels lower than plants. In the game both end at the same line: `sprite_tile_draw@0x552980` (through `sprite_def_draw@0x551c80`) and `sprite_building_draw@0x552c90` both draw at y minus the image height, and `town_view_draw_objects@0x591440` gives both the same y. The 11 is the half tile height that the object pass adds to its first row, for every tile in it; our old renderer had left it out for one of the two groups.

> 📍 `town_view_draw_objects@0x591440`, `sprite_def_draw@0x551c80`, `sprite_building_draw@0x552c90`

## 55. The renderer picks its drawing routine from blend mode, four flag bits, colour and palette
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

The SGL's `0x5014050` computes a case number 0..21. Blend modes 3, 2 and 5 give 5/6, 7/8 and 9/10; the first of each pair is used when the constant colour is not white. Mode 1 looks at the source flags in this order: all of 7, all of 3, `0x8000`, 1, and then at the constant colour (exactly `0xffffffff`; with only bit 0 set also opaque alpha or white colour). Any other mode is a plain copy. A palette adds 11. Terrain takes case 12: colour-keyed copy with a palette. The blend mode is the high byte of the same flags dword (+0x34, so byte +0x37). A second table with the same numbers serves stretched drawing.

> 📍 SGL `0x5014050`, table `0x501449c`; `findings/sgl-asseg.md`

## 56. The per-frame shading pass over the town view is moving water, not terrain relief
**Class:** fact · **Status:** retracted and rewritten 2026-12-23 (assembly) · **In play:** ripples on the water behind ships, when the water effect is on

`water_ripple_apply_to_surface@0x59e8e0` works on a height field of small waves, not on the terrain. `town_view_draw@0x588880` calls it only when the effect is on (`+0x524`), after the ground and before buildings and figures. For every active 8 x 8 block it reads the slope between neighbouring points, fetches the picture from a slightly displaced place (refraction) and subtracts the slope from red, green and blue alike, clamped to 0..255. Blocks fall asleep when their waves have died down. `town_view_tick@0x58b7f0` and `town_view_disturb_water@0x5986a0` start new waves.

> 📍 `water_ripple_apply_to_surface@0x59e8e0`, `water_ripple_step@0x59e6e0`, `water_ripple_set_point@0x59edf0`

## 57. Even the passing of time is an operation in the command queue
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

Everything a player does is submitted as a 20-byte operation, so that all machines of a network game execute the same list. Time works the same way: operation `0xc4` (OP_WORLD_ADVANCE) carries a target tick, and `session_drain_ops@0x546870`, the only caller of `game_world_advance@0x530e80`, runs the world up to it. The world is one object at the fixed address `0x6de4a0`, its clock is at +0x14, and a day has 256 ticks. Most work is spread over the day by the low bits of the tick: towns, merchants and Mediterranean towns each get their own tick, while ships, the scheduler, the harbour view, battles and sieges run on every one.

> 📍 `game_world_advance@0x530e80`, `session_drain_ops@0x546870`; `findings/game-world-tick.md`

## 58. Pause does not stop time: it slows a day down to 15 minutes
**Class:** oddity · **Status:** amended 2026-12-23 (assembly) · **In play:** leave the game on Pause long enough and the date still changes

`session_pace_world@0x546620` turns real time into ticks: elapsed / (ms per tick), with the remainder kept for the next frame. The five speeds are 468, 351, 234, 117 and 78 ms per tick (120, 90, 60, 30 and 20 seconds a day; table `0x66de7c`). The Pause key submits OP_SPEED_STEP 4, which `session_drain_ops@0x546870` answers by setting 3,515 ms per tick, 900 seconds a day; a second press restores the old speed. Nothing else stops.

Speed modes: 0 normal; 1 fast forward, 2 ms per tick once a game runs; 2 a sea battle on screen, fixed at 3,375 ms, which makes the calendar run at exactly 100 times real time. One call may catch up 8, 256 or 1 ticks; the rest of a long hang is dropped.

In a hot-seat game (`skip_day`, +0x928) there is no pacing: when all players have had their turn, one operation runs a whole day.

> 📍 `session_pace_world@0x546620`, `session_drain_ops@0x546870` (0xc9), `event_window_next@0x549040`

## 59. The cap of 999,999,999 gold is applied only when an advance reaches its target tick
**Class:** oddity · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

At the end of `game_world_advance@0x530e80` every merchant's gold is cut to 999,999,999. The loop has a second exit: it stops at once when the operation asks for a speed mode that is no longer set, and that exit skips the cap. Only the hot-seat day asks for a mode (1). Normal play and fast forward pass 0, so they always reach the target. A hot-seat day interrupted by an event can leave a merchant above the cap until the next advance completes.

`session_pace_world@0x546620` also submits the automatic save: OP_SAVE_GAME (`0xc2`) with the file name `AUTO`, when its own timer has run out and no sea battle is on screen. The queue block holds 52 operations; world advances and saves wait when it is full.

> 📍 `game_world_advance@0x530e80` (exit `0x530ea3`, cap `0x53107e`), `session_pace_world@0x546620`

## 60. A new game has already been running for 10 weeks or more when you take over
**Class:** oddity · **Status:** amended 2026-12-23 (assembly) · **In play:** you start on 12 July 1345, in a world that has already traded for 133 days

The start year comes from the settings screen (`STARTJAHR` in `P2.cfg`, default 1345, steps of 5). `ui_new_game_load@0x497130` accepts 1300..1400 and replaces anything else by 1350.

The day follows from `new_game_submit_ops@0x544e50`. The world is created on 1 March of that year. The last operation then advances it by 17,920 + 1,792 * ((year - 1300) / 5) ticks: 10 weeks, plus one week for every five years after 1300. For 1345 that is 19 weeks, which leads to 12 July; a game in 1300 begins on 10 May, one in 1400 on 27 September. All towns and AI merchants act during that time, so later starts meet a more settled economy.

The clock counts ticks from year 0, 365 * 256 a year, hence start values such as 125,725,952.

> 📍 `new_game_submit_ops@0x544e50` (`0x545574`..`0x5455c1`), `ui_new_game_load@0x497130`

## 61. World +0x0a is the merchant count, +0x78 the merchant array
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

`merchant_at@0x5303c0` returns `*(world + 0x78) + index * 0x650`, without a bounds check. The u16 at +0x0a is the count. The first dword of a merchant record is his gold. `stats_daily@0x54de90` uses both to give every merchant whose AI flags lack bit 2 (value 4) an 8,976-byte statistics record.

> 📍 `merchant_at@0x5303c0`, `stats_daily@0x54de90`, `kb/types.h` (`merchant_t`)

## 62. The Hanse calendar has no leap years
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** 29 February never comes, whatever the year

`calendar_update_date@0x5310d0` derives the date from the tick: year = tick / 93,440, day of the year = (tick / 256) mod 365. The month comes from a table of first days, 0, 31, 59, 90 .. 334, 365, with no case for leap years. 93,440 is exactly 365 * 256. The month is stored counting from 0 and is searched from its last value, not from January. The top bar prints the result as `%u.%s %u`: `12.Jul 1345`.

> 📍 `calendar_update_date@0x5310d0`, `k_month_first_day@0x672d78`

## 63. Offices settle every day and week; the head tax counts a rich citizen as three poor ones
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

`game_world_daily_economy@0x5315c0` runs once a day. On the first of the month every town closes its month. Every day each office pays its wages; every seventh day it also rolls over its weekly figures. Offices form a chain per town (town +0x784, office +0x2ca, end marker = world +0x08).

Once a week each town takes its head tax: `(3 * rich + 2 * wealthy + poor) * rate * 10 / 100`, with the rate in town +0x6f8, booked as coffer line 1. An earlier version of this entry took 3 : 2 : 1 for a moving average over time; it is a weight per class of citizen.

> 📍 `game_world_daily_economy@0x5315c0`, `town_ledger_add@0x529f90`, `office_daily_property_tax@0x500820`, `office_weekly@0x5006f0`

## 64. News travels: the sea map shows a distant town as it was up to 15 days ago
**Class:** oddity · **Status:** retracted and rewritten 2026-12-23 (assembly) · **In play:** a famine far away appears on the map days late, but a relieved one vanishes at once

Each day `presence_daily@0x535450` stores the state flags of every town in a ring of 16 days. For each human player (at most 8, the seats of a network game; AI merchants get none) it also keeps the age of his news from every town. Ages grow by one a day, are 0 where he has an office or a ship in port, and stop at 15, which is also the value a new player starts with.

`presence_town_flags@0x535300` gives the sea map the flags from as many days ago as the news is old. It then masks them with the flags of today, except bits 17 to 22, which hold the good a town asks for. So a new famine shows late, an ended famine disappears immediately, and the wish for a good can be stale both ways.

Paying the informer in a tavern sets the age to 0 for all towns in the region of the town he talks about.

> 📍 `presence_daily@0x535450`, `presence_town_flags@0x535300`, `presence_mark@0x535400`, `op_informer_pay@0x53b4d0`, `ui_nav_map_draw_town_icons@0x453ee0`

## 65. An office brings news from its surroundings: one day old, plus one per 16 distance units
**Class:** oddity · **Status:** amended 2026-12-23 (assembly) · **In play:** towns near your offices and docked ships are up to date on the sea map

`presence_decay_town@0x535630` runs over the news ages of quirk #64. For every town A with age 0 it limits the age of every other town B to `distance(A, B) / 16 + 1` days; ages above 15 are cut to 15. The distance is a byte from the matrix at world +0x6c, which `town_distance_compute@0x531bd0` fills with the length of the sea route between the towns. A pair outside the table has distance 255, which gives 16 and so changes nothing.

> 📍 `presence_decay_town@0x535630`, `town_distance@0x531b70`, `town_distance_compute@0x531bd0`

## 66. The 6.7 KB routine that runs for every town on every tick is the siege
**Class:** fact · **Status:** retracted and rewritten 2026-12-23 (assembly) · **In play:** nothing visible

The second array of town records (`g_town_sides@0x6df270`, 0x1024 bytes each) holds what concerns the Prince and the defence: the figures of the town watch, the Prince's wishes and mood, agreements, and at +8 a pointer to a siege, usually null. `town_side_tick@0x633a90` does nothing without a siege. With one it runs `siege_tick@0x6281f0` (6,713 bytes) and frees the record when `siege_is_active@0x629c30` says it is over and the closing countdown (+0x3a) is 0. There is no trading AI in it, as an earlier version guessed.

> 📍 `town_side_tick@0x633a90`, `siege_tick@0x6281f0`, `siege_is_active@0x629c30`, `siege_dtor@0x6278e0`

## 67. The game notes which ships have just fought each other, and never looks at the list
**Class:** bug · **Status:** retracted and rewritten 2026-12-23 (assembly) · **In play:** nothing visible

When a sea battle ends and both convoys still exist, `battle_mgr_note_convoy_pair@0x612bd0` notes every ship of one side against every ship of the other, both ways, for 255 ticks: one day. `battle_mgr_tick@0x6127c0` counts the entries down and drops them, and the table is written to saved games and read back. But no code ever asks it anything. It looks like the base of a rule that ships which have just fought leave each other alone; the rule itself is missing.

When all entries have expired, the tick frees the outer table but not the small arrays inside it, so each round leaks them. `battle_mgr_reset@0x611840` does free them.

An earlier version called this function a readiness check for dialogs. The rest of it only closes or answers the pending message box about a battle.

> 📍 `battle_mgr_tick@0x6127c0`, `battle_mgr_note_pair@0x612a20`, `battle_dtor@0x603bc0`

## 68. Goods in Mediterranean towns are restocked by the size of the whole Hanse
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** the more people live in the Hanse, the faster distant towns restock and buy again

`expedition_town_daily@0x52d7d0` serves one of 15 Mediterranean towns every 8 ticks in the first half of a day. It adds up the citizens of all Hanse towns, P, and computes `floor(sqrt(P) / d)` with d = 30, 40 or 50 by kind of town. That number * 200 units is added to the stock of both goods the town sells, up to 100,000 (kind 0) or 200,000 (kind 1); kind 2 sells nothing. The same amount is taken off what it has already bought, down to 0. With 40,000 citizens a town of kind 0 gains 6 steps, 1,200 units, a day. Contracts that are fulfilled or overdue are deleted.

The records (0x2c bytes) are embedded in the world object at +0xb10.

> 📍 `expedition_town_daily@0x52d7d0`, tables `0x673990`, `0x6739c0`

## 69. The Prince's daily routine serves only the first 32 of 40 possible towns
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible: a game does not reach 33 towns

World and saves have room for 40 towns. `game_world_advance@0x530e80` calls `town_daily_update@0x51ba10` from two places, tick 8k + 7 for towns 0 to 31 and tick 8k + 3 for towns from 32 on, so that every town gets its day. `prince_daily_tick@0x6349f0` (his wishes, agreements, overland deliveries, his mood and the siege he starts when it reaches 0) is called from the first place only. A town with index 32 or more would never hear from the Prince. The standard maps have up to 24 towns, and the mission to found a town is offered only below 26, so no normal game gets there.

> 📍 `game_world_advance@0x530e80` (`0x530f51`, `0x530fcc`), `prince_daily_tick@0x6349f0`

## 70. In December, January and February citizens use 20 % more timber and skins
**Class:** fact · **Status:** retracted and rewritten 2026-12-23 (assembly) · **In play:** timber and skins sell better in winter

`town_daily_update@0x51ba10` sets the flag `0x2` in a town's state flags when the month is below 2 or above 10. Months count from 0, so these are January, February and December. The only reader found in the simulation is `town_consume_goods@0x527d40`, which raises the daily need for timber and skins by a fifth.

An earlier version read the months as November to January and took the flag for frozen harbours. Ice is separate: it has its own amount per town, its own days of the year and its own flag (`0x4000000`).

> 📍 `town_daily_update@0x51ba10`, `town_consume_goods@0x527d40`; ice: `findings/weather-season.md`

## 71. Offices and merchants have separate accessors; only the office one checks its index
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

`office_at@0x530400` returns `*(world + 0x74) + index * 0x44c`, or null when the index is not below the office count at +0x08. `merchant_at@0x5303c0` returns `*(world + 0x78) + index * 0x650` and `business_at@0x5303b0` returns `*(world + 0x70) + index * 20`, both without a check. An early table in these notes had merged the first two.

> 📍 `office_at@0x530400`, `merchant_at@0x5303c0`, `business_at@0x5303b0`

## 72. Ships gliding in and out of the harbour are smoothed between ticks
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

A ship entering or leaving port has a progress that changes once per tick (ship +0x138, or convoy +0x16). For ships shown in the harbour, `ship_view_tick@0x613da0` keeps its own value in 1/32 steps: it adds the real time since the last tick, `ms * 32 / ms per tick`, and compares the result with the true progress * 32. Up to one step (32) apart it stores `(7 * own + true) / 8`; further apart it jumps to the true value. `ship_view_frame@0x614080` does the same addition on every frame to draw the ship.

In fast forward both use the fixed 3,375 ms of the battle mode (quirk #58), because the code only asks whether the speed mode is 0. The interpolation then adds almost nothing, and ships move in whole steps.

> 📍 `ship_view_tick@0x613da0`, `ship_view_frame@0x614080`; `findings/ships-convoys.md`

## 73. Everything that happens "at a date" runs through one sorted list with 58 event types
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

`sched_run_due@0x4d85c0` runs once per tick on the scheduler `g_sched@0x6dd73c` (`sched_t`): record array `+0x0`, running flag `+0x4`, head of the due list `+0x8`, head of the free list `+0xa`, array size `+0xc`. A record has 0x18 bytes: due tick `+0x0`, next index `+0x4`, type `+0x6`, 16 bytes of data. An index at or past the array size ends a list.

The due list is sorted by tick. The pump handles the head while `due <= now`. If the handler returns nonzero it has set a new due tick, and `sched_resort_head@0x4d8dd0` moves the record down the list, behind records with the same tick. Otherwise the record goes to the free list with type 0xffff. Type 27 (mission script) first frees a heap block at `+0xc`; no other type does.

The jump table covers types 0..57 with 55 different handlers (10 and 54 share one, so do 35, 36 and 52). A few periods are added by the pump itself: type 3 `+0xa00` (10 days), type 6 `+0x700` (a week), type 26 `(due + 0x40) & ~0xf`, type 44 its own period at `+0xc`.

> 📍 `sched_run_due@0x4d85c0`, `sched_resort_head@0x4d8dd0`, `sched_add@0x4d8cf0`; types in `kb/types.h` (`sched_type_t`); `findings/game-world-tick.md`

## 74. Winter is a fixed set of day numbers: ice from 30 November to 28 February
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** harbours can freeze only in these weeks, and the ice always starts to melt on 2 February

`sched_run_season@0x4e4984` (scheduler type 13) runs once a day and compares `g_game_world.day_of_year` (`0x6de4a4`, 0 = 1 January) with constants:

- day <= 58 or >= 333 (30 November to 28 February): `sched_freeze_step@0x4e45c4`; else `season_thaw_step@0x4f34a4`.
- Inside the freeze step, ice grows on days >= 333 and <= 31, shrinks on days 32..57 (2 to 27 February) and is set to 0 on day 58.
- every 4th day (`day & 3 == 0`): `season_rotate_town@0x4f3354`.
- storms, only on the machine in slot 0 (`g_session.player_slot == 0`: single game or server): days 90..333 (1 April to 30 November), when `day % 3 == 0`, `sched_spawn_summer_storm@0x4e3f44`; else, when `(day + 2) % 3 == 0`, `sched_spawn_winter_storm@0x4e43e4`.
- every day: `season_update_storm_flags@0x4f3264`.

Then the record moves on by 0x100 ticks (one day). Despite its name, `season_thaw_step` acts on three days only: on 1 March, 1 May and 1 October it writes 6, 0 and 1 into `town.ice_level_last` (`+0x9bc`) of every town, and on 1 March also 1 (open water) into `ice_level`.

> 📍 `sched_run_season@0x4e4984`, `sched_freeze_step@0x4e45c4`; `findings/weather-season.md`

## 75. The winter storm table is read 2 bytes at a time instead of 14, so five of its six storms never exist
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** winter storms appear in odd places and not where the designers put them

`sched_spawn_winter_storm@0x4e43e4` walks a table at `0x6727d0` with six records of seven 16-bit values: probability (of 1024), last and first day, x, y, jitter x, jitter y. Read properly they are plausible storms, two of them in the far east. But the loop adds 2 to the pointer, not 14 (`add ebp, 2` at `0x4e45a5`, end `0x6727e0`). It makes six rounds, each one value further into the first record and a half.

| round | chance per call | x, y | jitter |
|---|---|---|---|
| 0 | 2.9 % | 0, 0 | 152, 36 |
| 1 | 8.8 % | 0, 152 | 36, 36 |
| 2 | 32 % | 152, 36 | 36, 90 |
| 3, 4 | 1 in 32768 | 36, 36 and 36, 90 | |
| 5 | 14.8 % | 90, 364 | 69, 37 |

Only round 0 is a real record. In round 2 the "probability" 330 is a day number. Positions and jitter are multiplied by 3, then 68 is added. A round that finds no open water in 24 tries, or fails its day check, returns from the function and so also cancels the rounds after it. Records 1 to 5 are never read as records. The caller runs every third day from 1 December to 31 March.

> 📍 `sched_spawn_winter_storm@0x4e43e4`, table `0x6727d0`; `findings/weather-season.md`

## 76. Harbour ice rolls its dice with a private generator, seeded from the state of a few towns
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible; the same saved day always freezes the same way

`sched_freeze_step@0x4e45c4` and `season_rotate_town@0x4f3354` do not use `rand()`. Each builds a small generator on its own stack, seeds it, rolls, and drops it. The step is `state = ror1(state * 0xBB40E64D + 0xA205B063)`, a roll is `state % n`; the destructor is a single `ret`.

The seed is game state. Freeze step: `(i16)town[9]+0x304 + town[7]+0x31c + town[3]+0x2e0 + town[0]+0x14`. Rotation: `town[0]+0x124`. All machines of a network game hold the same state, so they compute the same weather without sending anything. The storm spawners use plain `rand()`, but they run on one machine only and hand the result to the others as an operation (0x78).

When a harbour freezes, the step adds a "port reopens" event while the scheduler is running. It clears the scheduler's running flag (`+0x4`) before `sched_add@0x4d8cf0` and sets it again after.

> 📍 `rng_ctor@0x46c320`, `0x46c340` (seed), `rng_next@0x46c350`, `rng_rand@0x46c380`; `findings/weather-season.md`

## 77. Storms never move, and the code that should hold ships in them hardly ever works
**Class:** bug · **Status:** amended 2026-12-23 (assembly) · **In play:** a storm stays where it appeared for 10 to 15 days; it damages ships but does not slow them noticeably

`ships_storm_tick@0x5053c0` runs every 8th tick. A storm has no velocity: only its remaining time falls, by 8 per run. A ship nearer than 28 units (distance² < 0x310) loses `max_health >> 6` (type 0) or `>> 5` (type 2, winter); type 1 does no damage. In a convoy every member is hit, but none falls below 1. A lone ship has no such floor and can be sunk. Normally only the convoy's leader is in the list the storm searches, so a convoy is hit once per run.

Types 0 and 1 then try to stall the ship: they subtract its velocity from its position again and again, as long as neither coordinate leaves its whole map unit. But a ship normally sails about 0.7 to 1.35 units per tick (speed / 128). The first subtraction usually leaves the unit, and nothing is undone. What is lost is a few percent of the way at most, mostly by slow, damaged or full ships. Winter storms skip this step.

Ships with a captain (`ship+0x42` valid) within 36 units on both axes plan a detour (`storm_avoid@0x505290`), and no second one while the last detour point is near the storm.

> 📍 `ships_storm_tick@0x5053c0`, `storm_avoid@0x505290`, velocity `0x517410`; `findings/ships-convoys.md`

## 78. Ships wear out by the clock, and the computer's convoys wear ten times slower
**Class:** oddity · **Status:** amended 2026-12-23 (assembly) · **In play:** a ship at sea loses 64 hull points a day; a human's shipwreck stays in the ship list

A lone ship of any merchant loses 1 hull point every 4th tick at sea (`ship_move_step@0x516cc0`), 64 a day. In a convoy (`convoy_move_step@0x502110`) a human's ships pay the same, but ships of AI merchants and pirates lose only 3 points in 128 ticks, 6 a day. A lone pirate ship pays nothing. At 0 the ship is a wreck. The wear is small: a small snaikka has about 42,000 points.

`ship.idle_age` (`+0x3e`) grows by 1 per tick in port, once a day has passed since the last departure, and stops at 0x700 (seven days). At sea it falls by 1 every 32 ticks. Dismissing sailors or the captain lowers it.

An AI ship at sea without a route orders itself on: every 64 ticks, spread by ship number, it submits a move operation to its destination, or to its owner's home town. Only the machine in slot 0 does this.

A sunk AI ship is freed. A human's wreck (status 0x11) keeps its record: it is taken off the sea list and, in the port list, placed on the harbour point of its town with no crew.

> 📍 `ship_move_step@0x516cc0`, `convoy_move_step@0x502110`, `ships_tick@0x506720`, `ship_wreck_snap@0x517170`; `findings/ships-convoys.md`

## 79. A price is the exact area under a bent curve, and only its top end depends on the difficulty
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** the more you trade at once, the worse the average price

`price_sell@0x52e1d0` and `price_buy@0x52e430` do not multiply a unit price by an amount. They integrate a multiplier over the stock range the trade moves (selling: stock to stock + amount; buying: stock down to stock - amount) and multiply by the base price of the good (`0x673a18`). The multiplier is linear between four stock levels per town and good, `T0..T3 = town+0x4f0 + good*16`; each piece is width times the value at its middle, which is exact.

| | stock 0 | T0 | T1 | T2 | T3 and more |
|---|---|---|---|---|---|
| town buys from you | 2.2 / 2.0 / 1.8 | 1.4 | 1.0 | 0.7 | 0.5 |
| town sells to you | 4.0 | 1.5 | 1.0 | 0.8 | 0.6 |

The tables are at `0x673a08` and `0x6739e8`. The one value that varies is the top of the selling curve, `g_prices.scarcity` (`0x6de43c`), set by `0x52e1a0` from the game settings: level 0 gives 2.2, level 1 gives 2.0, higher levels 1.8. Everything else, including what you pay, is the same at every difficulty. Both functions return 0 if the town does not trade (`town+0x76c` bit 0x100).

> 📍 `price_sell@0x52e1d0`, `price_buy@0x52e430`, `price_init_tables@0x52e060`; `findings/trade-window.md`

## 80. "Not for sale" is a price of 0, and AI ships that empty a town pay it
**Class:** bug · **Status:** amended 2026-12-23 (assembly) · **In play:** AI traders can get the last goods of a town for nothing; the window quotes four times the base price for goods that are not there

`price_buy@0x52e430` has three rules beside the curve:

1. If the stock is below one whole unit (200 = a barrel, 2000 = a load, by `k_good_in_barrels@0x672c14`), it returns 0. This is not a reserve: a town with exactly one barrel sells it.
2. The part of an amount beyond the stock costs a flat 4.0 times the base price. The trade handlers cut the amount to the stock first, so a player meets this only in quotes: the window with 5 or 50 chosen, building costs, shipyard offers.
3. The town's special good (`town+0x6f0`) costs 1.15 times as much.

A player cannot use rule 1, because an amount below one unit is rounded to nothing. But `ship_ai_buy_cargo@0x519920` takes the goods out of the stock *before* it asks for the price. If less than a unit remains, the price is 0 and the cargo is free. Otherwise it is priced from the lower stock, which is dearer, but the ship's owner is charged only 5/6 of it. `town_build_tower@0x523830` also takes first and asks later.

> 📍 `price_buy@0x52e430`, `ship_ai_buy_cargo@0x519920` (stock written `0x519ad5`, price asked `0x519ade`); `findings/trade-window.md`; fix `ai_pays` in `mods/fixes` (the ships; not the tower)

## 81. A ship's stored load is rounded up to whole barrels, its free hold is not
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

`ship_reweigh@0x5182b0` first cuts every cargo entry down to whole units (200, 2000, or 10 for the hand weapons 20..23) and writes it back. The sum, plus 2000 per mission package (`ship+0x156`), is used twice:

- stored in `ship.load` (`+0x118`), rounded **up** to a multiple of 200. The speed formula reads this.
- returned as free hold: `capacity (+0x10) - hold_used (+0x11c) - sum`, not rounded.

All other goods are multiples of 200, so the two differ only with hand weapons aboard, by at most 190 units.

`hold_used` is 400 per sailor above the ship type's base crew (`0x673664` = 10, 16, 30, 24), plus the weight of every mounted weapon (`0x672cb4` = 1000, 1000, 2000, 2000, 2000, 1000), plus 10 per cutlass (`+0x154`). It lowers the free hold but not the speed. In the 24 weapon slots (`+0x13c`) every value from 6 up means "no weapon starts here"; a zeroed slot would be a weapon of type 0.

> 📍 `ship_reweigh@0x5182b0`, `ship_speed@0x5170f0`; `findings/ships-convoys.md`

## 82. Asking for too much can buy nothing, although one barrel was affordable
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nearly broke, a click on 50 or Max may do nothing where a click on 1 would buy a barrel

If a ship or office order costs more than the merchant has, `price_buy_affordable@0x52f3e0` looks for an amount that fits. It scales in proportion, `amount = amount * gold / first_cost`, rounds down to a whole barrel or load, prices it, and repeats while it is too dear. Then it adds one unit at a time while the price stays below the gold.

If the scaled amount rounds to 0, it returns 0 at once and never tries a single unit. Large orders have a worse average price than small ones (quirk #79), so this happens when the gold covers one unit alone but not one unit at the average price of the large order.

Two details: the divisor stays the cost of the *original* order in every round, and the growing loop wants the price strictly below the gold (`jl` at `0x52f507`), so it never spends exactly everything. The arithmetic is 64-bit; the convoy's copy is not (quirk #83). That copy also drops an order that scales to 0, and has no growing loop at all.

> 📍 `price_buy_affordable@0x52f3e0`; callers `op_ship_buy_goods@0x537450`, `op_office_buy_goods@0x53d3c0`; fix `buy_max` in `mods/fixes` (not for convoys)

## 83. A convoy's purchase can overflow 32 bits and then buys too little or nothing
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** a big order by a convoy that you cannot fully pay may do nothing, although you could pay for most of it

Convoys do not use the solver of quirk #82. The buying branch of `op_convoy_trade@0x539300` has its own loop: while the cost is above the gold, `amount = gold * amount / cost`, rounded down to whole units, then a new price. The multiplication is a 32-bit `imul` (`0x539584`), so it wraps when gold times amount reaches 2^31.

Amounts are in 1/200 barrel, so this is within reach. One ship with room for 700 barrels (140,000 units), a town that has them, and 20,000 gold give 2.8 billion. The product becomes negative, so does the amount, the price of a negative amount is below the gold, the loop ends, and the test for `amount > 0` drops the purchase. With other numbers the wrapped product is only too small and the ship buys less than it could. It never costs too much.

The loop runs per ship, in list order, against the gold that is left. After the first ship that could not pay in full, the rest of the convoy is skipped.

> 📍 `op_convoy_trade@0x539300` (`0x539584..0x5395ec`); `findings/trade-window.md`

## 84. The trade window sends two kinds of orders with the same fields in different places
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

`ui_trade_window_handle_input@0x4a8cf0` chooses by the window's type (`+0xf0`):

| type | between | operation |
|---|---|---|
| 1, 4, 2 | ship, convoy, office and the town market | sell 1, 0x19, 0x58; buy 2, 0x1a, 0x59 |
| 0, 3 | ship, convoy and the own office | 8, 0x1b |
| 5 | ship and office, weapons view | 8 (hand weapons), 9 (ship weapons) |

Market orders carry the amount at `+0x4`, good `+0x8`, partner `+0xa`, merchant `+0xc`, town `+0xe`. Operations 8 and 0x1b carry the amount at `+0x4`, **ship or convoy `+0x8`, good `+0xa`**, merchant `+0xc` and a direction byte at `+0xe` (nonzero = from the office to the ship). You must know the opcode before you can read a record.

Transfers cost nothing and use no price curve. `op_ship_transfer_goods@0x538100` finds the owner's office in the ship's town, limits the amount to the free hold and the stock, and moves the average purchase price along. `op_convoy_transfer_goods@0x5396b0` does the same over the member ships of that merchant, in list order.

> 📍 `ui_trade_window_handle_input@0x4a8cf0`, `op_dispatch@0x535760`; `findings/trade-window.md`

## 85. Operation 9 moves ship weapons and hides its direction in the top bit of the town
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

`op_ship_transfer_weapons@0x538210` looks like a sibling of the goods transfer 8 but has a record of its own: kind at `+0x4`, town in the low byte of `+0x8`, ship at `+0xc`, count at `+0x10`. Bit 31 of `+0x8` is the direction: set = from the ship to the office.

Kinds 0..5 are the ship weapons. They go into the 24 slots at `ship+0x13c`. A light one (weight below 2000) takes one slot, a heavy one takes an even slot and writes 6 into the odd slot after it. Any kind from 6 up, compared unsigned, means cutlasses (`ship+0x154`, office `+0x2bc`); the window sends -1 for them.

Removing is refused for the leading ship of a convoy unless flag 2 in the convoy's `+0x14` is set. Mounting has no such test.

> 📍 `op_ship_transfer_weapons@0x538210`; `findings/trade-window.md`

## 86. An overloaded ship can still take on every ship weapon in the office
**Class:** bug · **Status:** amended 2026-12-23 (assembly) · **In play:** with a hold overfull by a weapon's weight or more, the limit on weapons and cutlasses is gone

When weapons are mounted, `op_ship_transfer_weapons@0x538210` limits the count to `free hold / weight`. The division is signed, the comparison after it is unsigned (`jbe` at `0x53853f`). A free hold of -1000 or less (-2000 for heavy weapons) gives a negative quotient, which counts as a huge number, so the limit does nothing. Only the office's stock and the free slots still count. A hold that is overfull by less than one weapon gives 0 and refuses. Cutlasses have the same fault with a divisor of 10 (`jnb` at `0x5384ca`). The window does not help: its Max for this view is the office's stock, without the hold.

Two harmless details. The office stores ship weapons by weight, not by number (`office+0x124 + kind*4`): three light ones are 3000. And taking off light weapons scans the slots twice with the same code; the second scan can never remove anything.

> 📍 `op_ship_transfer_weapons@0x538210`, `ui_trade_window_handle_input@0x4a8cf0`, `0x4a89b0` (Max values)

## 87. Goods 20 to 23 are swords, bows, crossbows and carbines, and count in tens
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** the first four rows of the weapons view

Ships, offices and towns have 24 entries per goods array, but only 20 goods are traded on the market. The last four are the hand weapons (`GOOD_SWORDS` .. `GOOD_CARBINES`), not provisions. One piece is 10 units, without the barrel or load factor.

The window's weapons view (type 5) lists 11 rows. Rows 0..3 take their good from the table `0x69854c` = {20, 21, 22, 23} and send operation 8 with `count * 10`. Rows 4..10 send operation 9 with kind `row - 5`, that is -1 (cutlasses) and then the six ship weapons. The goods transfer handler accepts every good below 24, so the first four need no code of their own.

> 📍 `ui_trade_window_handle_input@0x4a8cf0` (`0x4a8f04`), table `0x69854c`, `op_ship_transfer_goods@0x538100`; quirks #84, #85

## 88. Buying scarce goods costs reputation, but a convoy is judged before the goods are gone
**Class:** bug · **Status:** amended 2026-12-23 (assembly) · **In play:** the same purchase hurts your name less with a convoy than with a single ship

`merchant_book_sale@0x4f8690` and `merchant_book_purchase@0x4f8840` add the gold to a total that stops at 2^31 - 1 (`merchant+0x49c` / `+0x4a0`, or `+0x4b0` / `+0x4b4` for administrators, routes and AI ships). Then they change the trade part of the reputation in that town (`merchant+0x124 + town*12`). A sale raises it, a purchase lowers it, by

`min(amount, room) / limit / town.population * merchant.reputation_factor * weight`

`limit` is the price level T1 for a sale and T1 / 2 for a purchase; `room = limit - stock`. With no room nothing changes. `weight` sums the three citizen classes times the table `0x672e10`. It doubles in a famine for grain (sale) or for grain, meat and fish (purchase), and grows by half under plague, siege, blockade, pirates or fire.

Sales are always booked before the stock rises. Ship and office purchases are booked *after* the stock fell. `op_convoy_trade@0x539300` books each ship's purchase *before* it lowers the stock (`0x539649` against `0x539667`). If the stock was above T1 / 2, a single ship that drains it is punished; the first ship of a convoy is not.

> 📍 `merchant_book_sale@0x4f8690`, `merchant_book_purchase@0x4f8840`; `findings/trade-window.md`; fix `convoy_repute` in `mods/fixes`

## 89. A trading office belongs to two chains at once, one per town and one per merchant
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

`g_game_world@0x6de4a0` points to one array per kind of record: towns `+0x68` (0x9f8 bytes each), offices `+0x74` (0x44c), merchants `+0x78` (0x650), with the counts at `+0x10`, `+0x8` and `+0xa`. `0x6de508`, seen all over the code, is the towns pointer.

An office has an index like the others (`office_at@0x530400`), but the index says nothing about its place. It hangs in two linked lists: the offices of a town (`town+0x784`, then `office+0x2ca`) and the offices of a merchant (`merchant+0xc`, then `office+0x2c8`; free offices use the same link). An index at or past the office count ends a chain.

`office_find@0x5308a0(town, merchant, create)` walks the town's chain, so a merchant has at most one office per town. With `create` set it takes a free record or enlarges the array (64 at first, then 32 more), links it into both chains and also posts the letter and draws the office in the open town view. Trade always passes 0.

> 📍 `office_find@0x5308a0`, `office_at@0x530400`, `merchant_at@0x5303c0`; `findings/economy-records.md`

## 90. Saves and trade routes share one LZSS packer that looks back at most 510 bytes
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

`lzss_decompress@0x6387e0` unpacks `.pat`, `.pst` and `.rou` files. The first dword is a signed length: positive = packed, the value is the unpacked size; negative = that many plain bytes follow; 0 = empty. `save_game_load@0x5476e0` also reads it, masked with 0x3fffffff, for its `malloc`.

The rest is a bit stream, lowest bit first. A 0 bit is followed by a literal byte. A 1 bit is followed by 3 bits `t`, then `t + 1` bits; the distance is their value + 2^(t+1) - 1, so 1 to 510. The length starts at 2 and adds groups of 2, 3, 4 .. bits for as long as a group is all ones. Bytes are copied one at a time, so a match may overlap itself.

The length loop masks a group and tests it for "all ones" with the same table (`0x6c7bcc`, 2^n - 1). An implementation that uses two tables must keep them equal.

> 📍 `lzss_decompress@0x6387e0`, tables `0x6c7b68`, `0x6c7ba8`, `0x6c7bcc`; `findings/save-game-format.md`

## 91. The price levels in a save are thrown away and computed again
**Class:** oddity · **Status:** amended 2026-12-23 (assembly) · **In play:** editing them in a save has no effect; from September to December towns want more grain and wine

`town_economy_read@0x527ac0` copies the four price levels of every good (`town+0x4f0`, 0x180 bytes) and at once calls `town_update_price_thresholds@0x528070`, which overwrites them. All that survives is one test: a saved grain T0 of 1 or less marks a town that does not trade, and its first 19 goods get the levels 1, 2, 3, 4.

For goods 0..18 the levels come from daily use (businesses + citizens + 1): T0 is 7 days of it, T1 14 days more (grain 28), T2 is T1 + 10 days of production, T3 is T0 + T2. Under siege, blockade, pirates or ice T1 lies 28 days above T0 (grain 56), and T0 of goods 0..7 and timber is 14 days. Fire, famine and plague raise T0 for part of these goods. Fixed amounts for building materials follow, then minimum steps of 1000 units (barrel goods) or 10000 (load goods).

In September, October, November and December T1 of grain and wine is raised by 15, 30, 20 and 10 %. The same function runs in every town's daily step.

Reading a town also rewrites the world's tables of town sites (`0x6de4b8`) and kinds (`0x6de4e0`), which the header has just loaded.

> 📍 `town_economy_read@0x527ac0`, `town_update_price_thresholds@0x528070`; `findings/save-game-format.md`

## 92. The merchant record skips four bytes in a save, and the blocks are separated by a monkey
**Class:** fact · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

Three things to know when reading a `.pat`:

- `merchant_core_read@0x4f6fa0` reads 0x6c bytes in a row into `merchant+0x468`, but skips `+0x47c`: four dwords, two 16-bit values, then 22 dwords from `+0x480`. The missing field is the number of ships. `ships_read@0x504230` counts it again from the merchant's ship list.
- `save_state_read@0x549f40` skips a dword before every block. The writer puts 0xAFFE there, German for monkey ("Affe"). It is a marker, not a length, and nobody checks it.
- `g_game_world` contains two more saved objects: the news tracker at `+0xe8` (quirk #97) and 16 Mediterranean towns of 0x2c bytes at `+0xb10`, of which newer saves hold 15.

A leftover for old saves: before version 0x7b the reader copies each of a merchant's ten ship groups in full but advances by only 4 bytes.

> 📍 `merchant_core_read@0x4f6fa0`, `merchant_read@0x4f4100`, `save_state_read@0x549f40`, `ships_read@0x504230`; `findings/save-game-format.md`

## 93. A save can hold battles in progress, and some missions start in the middle of one
**Class:** fact · **Status:** corrected 2026-12-23 (assembly): not a pirate AI · **In play:** in a few missions a sea battle is already running on the first day

The sixth block of a `.pat` was long described here as "AI players" or a "pirate controller". It is the battle manager `g_battle_mgr@0x6e55d0` (`battle_mgr_t`) with its running battles.

`battle_mgr_save_read@0x611ae0` reads a count and, from version 0x46 on, one byte per battle: 0 creates a battle at sea (0x1e98 bytes, vtable `0x67ad44`), anything else a battle at a town or pirate nest (0x2f24 bytes, vtable `0x67aaa0`). The object then reads itself through its virtual table. The two chains of units are the attacker's and the defender's ships, a unit's second dword is the ship index, and the optional records are shots in flight.

After the battles comes the table at `+0xc30`: per ship, the ships noted against it, each with a counter that the manager ages every tick. It is not copied as a block but put in entry by entry with `battle_mgr_note_pair@0x612a20`.

> 📍 `battle_mgr_save_read@0x611ae0`, `battle_ctor@0x603a70`, `battle_mgr_note_pair@0x612a20`; `findings/save-game-format.md`

## 94. The save's town names are ignored, and shipped missions rename German ships
**Class:** oddity · **Status:** amended 2026-12-23 (assembly) · **In play:** a ship with an unknown name in a shipped mission gets the name of its ship type

`names_read@0x511e30` reads the last block of a `.pat`:

- 40 strings for the town names. They are skipped; the names come from the game's own files, by each town's site number.
- three lists of custom names, each ended by `#`. The 20 entries of a list are cleared first. A name keeps at most 22 characters: from the 23rd on, all are written to the same place, the final zero last.
- the scenario's own ship names. Only the bytes are saved; the offsets are found again by counting zeros.

`names_extra_read@0x5131b0` then matches every ship's name with its name number. For files from `MISSAV\` only, it first looks at numbers outside the standard list. Eleven comparisons with German names ("Sturmwind", "Seepott", "Klabauter" .. under the numbers 300 to 303) map them to standard names, one of them twice. Any other unknown number becomes the default name of the ship's type, and the saved name is overwritten.

The marker 0xAFFE after this block is the last dword of the file.

> 📍 `names_read@0x511e30`, `names_extra_read@0x5131b0`, `save_game_load@0x5476e0`; `findings/save-game-format.md`

## 95. The statistics of the shipped tutorials are never loaded: wrong version
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** tutorials start with empty statistics

The `.pst` file next to a save holds the statistics. `stats_read@0x54da60` adds 0x50020000 to the first dword and wants 11, so a valid file starts with 0xAFFE000B: the marker 0xAFFE over the version 11. For any other version it calls `stats_reset@0x54ddf0`, which frees and clears all statistics, and ignores the rest of the file. There is no conversion. The `.pst` files shipped with the tutorials are version 8, about a megabyte each once unpacked, and all of it is discarded.

A version 11 file goes on with six 16-bit values (the last is the number of merchant records), four optional lists, and the records of 0x2310 bytes plus their extra entries. The dword after each list is skipped; the writer puts 0xAFFEAFFE there.

> 📍 `stats_read@0x54da60`, `stats_reset@0x54ddf0`, `stats_write@0x54d870`; `findings/save-game-format.md`

## 96. Half of your property tax never reaches the town, and a mayor pays for what he takes
**Class:** oddity · **Status:** amended 2026-12-23 (assembly): a tax, not an income · **In play:** property tax is taken weekly; a mayor who empties the coffers loses reputation

`game_world_daily_economy@0x5315c0` books `(businesses + houses + 1) * town+0x2c6` for every office, every day (`office_daily_property_tax@0x500820`). It is property tax: `merchant_daily@0x4f7bb0` subtracts the merchant's sum (`+0x4a8`) from his gold once a week. The office keeps the same sum at `+0x438`, and `office_weekly@0x5006f0` pays only half of it into the town's coffers. The other half disappears.

On the 1st of a month `town_monthly_update@0x52a020` looks at a mayor who is a merchant: gold taken from the coffers minus gold donated, this month and last month together, halved. If that is positive, he loses 1 point of reputation in the town per 10,000 gold, at most 10. Each withdrawal is seen by two of these reviews.

`town_ledger_add@0x529f90` keeps a running sum of special taxes at `town+0x6f4` that starts again when none was booked for 84 days. The date is in the upper three bytes of `+0x6f8`; the low byte is the head tax in percent. The comparison uses all four bytes, so a higher head tax makes the 84 days a few ticks longer.

> 📍 `game_world_daily_economy@0x5315c0`, `office_daily_property_tax@0x500820`, `office_weekly@0x5006f0`, `town_monthly_update@0x52a020`, `merchant_decay_mayor_standing@0x4f9220`; `findings/game-world-tick.md`

## 97. Bad news travels by distance, good news arrives at once
**Class:** oddity · **Status:** amended 2026-12-23 (assembly) · **In play:** you learn of a famine or siege days after it began, but its end shows immediately

The object at `g_game_world+0xe8` is a news tracker. `presence_daily@0x535450` stores the state flags of every town in a ring of 16 days. For each human player (up to 8) it keeps the age of his news per town, in days. Every day all ages grow by 1. A town where he has an office is set to 0, and so is a town where his ship docks (`0x535400`). From each such town, news of any other town is at most `distance / 16 + 1` days old (`presence_decay_town@0x535630`). Ages stop at 15 because the ring has 16 days.

`presence_town_flags@0x535300` combines today's flags with those of that many days ago by AND. A new trouble is not in the old snapshot, so it stays hidden; one that has ended is missing today, so it vanishes at once. Only the good a town asks for (bits 17..22) comes from the old snapshot alone.

Two details for save files: the age tables are heap blocks, saved after the tracker as 40 bytes per used slot. A slot counts as free if its merchant number is not below the merchant count, of which 0xff is just one case.

> 📍 `presence_daily@0x535450`, `presence_decay_town@0x535630`, `presence_town_flags@0x535300`, `presence_read@0x5351d0`; `findings/game-world-tick.md`

## 98. Every string of the ini cache carries one random byte
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

The game caches its `scripts/*.ini` files (`ini_parse_file@0x4be680`) in a `std::map` of string pairs. In the C++ library of Visual C++ 6 a `std::string` starts with an empty allocator object: one byte that nobody ever sets, then padding, pointer, length and capacity. The copy constructor of a pair, `std_pair_string_ctor@0x4c0640`, copies that byte faithfully (`mov al, [edi]` at `0x4c0678`, and again for the second string at `0x4c068c`). The source is a temporary on the stack, so each map node keeps whatever an earlier call left there.

The byte is never used. It matters only to someone who compares two runs of the game byte by byte: if the earlier call was into Windows or DirectDraw, about 150 heap records differ from run to run.

> 📍 `std_pair_string_ctor@0x4c0640`, `ini_parse_file@0x4be680`; `findings/in-process-retail-host.md`

## 99. MFC's handle maps hash the handle value itself, so their layout changes with every run
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

`CMapPtrToPtr`, linked statically into `Patrician3.exe`, picks a bucket with `(key >> 4) % table_size` in three places: the search at 0x64ee68, the lookup at 0x64eea2 and the removal at 0x64ef25. MFC keys its window, menu and device-context maps (`afxMapHWND` 0x650519 and its siblings) by the handle. Windows hands out different handle numbers in every session, so the buckets, the order of the chains and the heap around them differ from run to run. Lookups are always right, because the chain compares the full key. Only someone who compares two memory dumps of the game will meet this.

> 📍 0x64ee5f, 0x64ee91, 0x64ef14 (MFC library code)

## 100. GOG's DirectDraw wrapper rewrites the game's window and mouse imports when it loads
**Class:** tool · **Status:** confirmed 2026-12-23 (imports, patcher and stack frame in the assembly; mouse fit measured earlier) · **In play:** nothing visible; it matters to modders who hook the same calls

This is about the `ddraw.dll` that GOG ships, not about the engine. From `DllMain` it calls its patcher (0x18046a70), which replaces imports of the main program and of the renderer `ddraw_dll.dll` by its own handlers: `SetWindowPos`, `SetCursorPos`, `GetCursorPos`, `ClientToScreen`, `PeekMessageA`, `ClipCursor` and others. Its `PeekMessageA` rescales mouse messages from the window to the game's resolution. For an 800x600 menu on a 1280x1024 desktop, game x = x / 1.6 and game y = (y - 31) / 1.6.

`DllMain` also reserves 0x94 bytes of stack for a `DEVMODEA` and passes it to `EnumDisplaySettingsA` without setting `dmSize`. A replacement of that function which writes the full 156 bytes regardless overwrites the return address.

> 📍 wrapper 0x18040440, 0x18046a70, 0x18045ff0; `findings/gog-ddraw-wrapper.md`

## 101. The game starts its renderer once as a test, unloads it, and starts it again
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible

`app_init_instance@0x463240` first calls `sgl_load_settings@0x4bc010`. That function reads `gl.cfg` and the ini, boots the renderer through `sgl_boot_hardware@0x4bc680`, and then calls `sgl_unload@0x4bae80`, which runs the renderer's own shutdown entry and `FreeLibrary`. Afterwards `app_init_instance` calls `sgl_boot_hardware` a second time.

On Windows the second load is a fresh copy of `ddraw_Dll.dll`, with its static constructors run again. A loader or wrapper that keeps the library mapped across the `FreeLibrary` hands the second start data that the first shutdown has already torn down, and the renderer crashes in one of its lists.

> 📍 `sgl_load@0x4bad00`, `sgl_unload@0x4bae80`, `sgl_load_settings@0x4bc010`, `sgl_boot_hardware@0x4bc680`

## 102. The game never runs faster than 50 frames per second, and it always sleeps at least 1 ms per frame
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** a cap of 50 fps on any computer

`frame_limiter@0x4bd180` measures the time since the last frame. Below 20 ms it calls `Sleep(20 - elapsed)`, otherwise `Sleep(1)`. `app_init_instance@0x463240` calls `timeBeginPeriod(1)`, so the sleeps are accurate to about a millisecond. A frame that is already late is therefore made one millisecond later.

One worker thread runs in a single-player game: `sound_mgr_fade_thread@0x442090`, started by `sound_mgr_start_fade@0x4429d0` when a game is started or loaded. It lowers the music volume to zero over 5,000 ms. It never sleeps: it asks `timeGetTime` in a loop for the whole five seconds, so it keeps one processor core busy. Then it closes the stream and clears the stream (+0x08) and thread (+0x120) fields of the music object. The network threads run only in multiplayer.

> 📍 `frame_limiter@0x4bd180`, `sound_mgr_fade_thread@0x442090`

## 103. The two price functions round to 32-bit floats at every step they store
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** at most a coin's difference against an exact calculation

`price_sell@0x52e1d0` and `price_buy@0x52e430` add up the area under the price curve band by band. Slope, intercept, multiplier at the middle of the segment and running area are each stored as a 32-bit float; the arithmetic between two stores runs at 53 bits. The final `area * base_price[good]` goes to `__ftol` without another store.

Two more details. `price_sell` takes the end of the range from the stock before it raises a negative stock to 0, and returns 0 for amounts below 1. `price_buy` has no such test of the amount, but returns 0 when the town holds less than one barrel (200 units) or one load (2,000). Units bought beyond the stock cost 4.0 times the base price. In a town whose +0x6f0 names the good, the price is multiplied by 1.15.

> 📍 band factors 0x6739e8 (buy: 4.0, 1.5, 1.0, 0.8, 0.6) and 0x673a08 (sell: 1.4, 1.0, 0.7, 0.5), base prices 0x673a18; `findings/x87-float-semantics.md`

## 104. Four functions that average a purchase price round in three different ways
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible (the last digit of an average)

Goods added to a store merge their price into a running average. The formula is the same everywhere, but the compiler stored the intermediate results at different widths:

- `ship_add_cargo@0x517fe0` and `office_add_cargo@0x5007a0`: every intermediate is a 64-bit store, only the final average is 32-bit.
- `ship_stow_cargo@0x5180c0`: both amounts are 32-bit, and the weighted sum is written into the record's 32-bit average before the division, so it is rounded twice.
- `office_stow_cargo@0x4ff6f0`: a 32-bit amount for the new goods, 64-bit partial sums.

`merchant_decay_mayor_standing@0x4f9220` stores its amount as 32-bit and multiplies by the 32-bit constant 0.0001. A reimplementation that writes all of them as one C expression is off by one unit in the last place on some inputs.

> 📍 `findings/x87-float-semantics.md`

## 105. The church window reads a page number that nobody has set
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly; the crash was reproduced in our test host) · **In play:** normally nothing; with unlucky memory, a crash on the first visit to a church

The church window keeps its page in +0x1d30. Its constructor (`ui_church_ctor@0x5c88e0`) does not set it. Only four places write it: `ui_church_set_page@0x5c9d90`, two page switches (0x5cb08c, 0x5cb7a3) and the close path, which sets -1 (0x5c94ac). So on the first visit `ui_church_tick@0x5c94f0` reads whatever the memory block held before. If the value is positive and animations are on, it calls `building_anim_load_frames@0x46b110` directly. That function expects the frame list that `building_anim_start@0x46b710` allocates; the list is still null, and the store at 0x46b49d crashes. Usually the leftover is 0 or negative and nothing happens.

There is a second way to the same fault: `building_anim_free@0x46b0c0` frees the list but keeps the animation's kind (+0x38). `building_anim_start` skips the allocation when the kind has not changed. One caller resets the kind afterwards (0x5cd503).

> 📍 `ui_church_tick@0x5c94f0`, `building_animation_ctor@0x46afb0`

## 106. Converting a float to an integer wraps around instead of saturating
**Class:** fact · **Status:** confirmed 2026-12-23 (assembly) · **In play:** nothing visible at normal amounts

Every `(int)` cast of a float goes through the compiler's `__ftol` (0x639c28). It truncates to a 64-bit integer and returns it in `edx:eax`; callers that want 32 bits use only `eax`. A value beyond the 32-bit range therefore loses its upper half: 2^32 + 5 becomes 5, and -2^31 - 1 becomes 0x7fffffff. Beyond the 64-bit range, and for NaN, the result is 0. A modern compiler's direct conversion gives 0x80000000 in all these cases.

An example is `ship_reweigh@0x5182b0`, which adds up `amount * average price` over 24 goods. It matters to a reimplementation and to mods that raise amounts or prices far beyond the original's.

> 📍 `__ftol` 0x639c28, `ship_reweigh@0x5182b0`

## 107. A ship without a merchant is not removed from the yards of the first five towns
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly; no game seen in which it happens) · **In play:** nothing seen

`ships_free@0x507fb0` takes a dying ship out of the list it is in: the port list, the sea list, or else the shipyard lists of the towns (+0x81c under construction, +0x81e in repair), town by town. The town counter is a local variable that starts at 0. For a ship whose owner is no merchant (a pirate fleet, or 0xff) the code first walks the five pirate fleets, and sets that same variable to 5 (0x508183). The search then begins at town 5. If such a ship stood in a yard of towns 0..4, its record would go to the free list while the yard still points at it.

Two smaller gaps in the same function: the test against freeing a ship twice looks only at the main free list (+0xe2), not at the second one (+0xe6), and the ship's convoy index (+8) is not cleared.

> 📍 `ships_free@0x507fb0`, `pirate_fleet_remove_ship@0x515f00`

## 108. A ship held off a closed port moves twice in that tick
**Class:** bug · **Status:** amended 2026-12-23 (assembly) · **In play:** one extra step at sea, too small to notice

`ships_tick@0x506720` walks the list of ships at sea with a pointer to the current link. A ship that sails on advances the pointer (0x506cc3, the only place in this loop). Most other cases take the ship out of the list, so the pointer already names the next one. Two cases do neither, and the same ship is processed again at once:

- A ship arrives at a port that is frozen or blockaded (town flags 0x4000200), or, on an automatic route, at a boycotted one (0x400). It loses its route, returns to status "sailing" with no town, and goes through `ship_move_step@0x516cc0` a second time. Attack mode (+0x15c) avoids this, except at a frozen port.
- A ship in status 10, 11 or 22 (sinking) becomes a wreck with 0 hull points and is then handled as a wreck in the same tick instead of the next.

> 📍 0x506cc3, 0x506e85..0x506ef4, 0x5070cf; `findings/ships-convoys.md`

## 109. Retracted: the statistics do not average raw float bits
**Class:** fact · **Status:** wrong, retracted 2026-12-23 (assembly) · **In play:** nothing visible; the weekly, monthly and yearly figures are sound

This entry said that three merchant figures were floats, summed as integers by mistake, and that two sums were never divided. Both claims were wrong.

The three fields are integers. Merchant +0x470 is the hold capacity of his ships and +0x474 their crew, added up with integer `add` at 0x4f7e05 and 0x4f7e27; +0x484 collects wages the same way (0x4d3622, 0x500111). Copying, adding and dividing them as integers is right.

`stats_entry_average@0x54c940` divides only figures that describe a state: company value, cash, debt, goods in store, crew, reputation. Figures that describe a flow (sales +0x14, purchases +0x18, wages, repairs, other income and spending) are left as the total of the week, month or year. The same split explains why +0x498 is not cleared after the daily capture: it is the merchant's open debt, rebuilt each day by 0x4d9080.

> 📍 `stats_entry_capture@0x54c520`, `stats_entry_add@0x54c810`, `stats_entry_average@0x54c940`

## 110. Saving and loading does not give back exactly the same game
**Class:** oddity · **Status:** amended 2026-12-23 (assembly) · **In play:** practically nothing; part of a barrel can vanish from a ship

The save holds the records as they are in memory, but the loader recomputes or resets some fields:

- **Ship cargo:** `ship_read@0x517990` ends with `ship_reweigh@0x5182b0`, which rounds every amount down to whole loads (2,000 units), barrels (200) or tens of hand weapons. This is not special to loading: buying, selling and many other steps call the same function, so the part would soon be lost anyway.
- **Price thresholds** (town +0x4f0..+0x66f) are computed again by `town_update_price_thresholds@0x528070`.
- **Free building entries:** `town_buildings_read@0x51ec10` sets their two coordinates to 0xff.
- **Storms:** `ships_read@0x504230` clears the fade value (+0xa) of all 16 storms.
- **Production modifiers** (list at town +0x9b4) are read back in front of each other, so their order reverses at every load.

Some pointers are also written to the file as they are; the loader ignores them.

> 📍 `findings/save-game-format.md`

## 111. A merchant's standing in the whole Hanse takes one part from town 0, not from his home town
**Class:** oddity · **Status:** amended 2026-12-23 (assembly) · **In play:** businesses in the map's first town count double for the Alderman's office

`merchant_hanse_score@0x4f73d0` decides who is a candidate for Alderman. `merchant_review_rank@0x4f75f0` repeats the formula, and needs 120 points before a mayor hears from the League:

S = 2 * (reputation[0] - stable[0] - favour[0] - social[0]) + the sum of favour over all towns + the sum of stable and social over the Hanse towns.

The index 0 is fixed. This is less wrong than it looks, and may be deliberate. What remains in the bracket is not the opinion of town 0: the three personal parts are subtracted. It is the part that `merchant_daily@0x4f7bb0` gives equally to every town, up to 5 points for company value and 5 for ship capacity, times the difficulty factor. Only a local bonus differs by town: the workers in his businesses there, a spouse from there, a patrol ship. So this bonus counts twice for town 0 and not at all for his home or any other town.

> 📍 `merchant_hanse_score@0x4f73d0`, `merchant_review_rank@0x4f75f0`; `findings/economy-records.md`

## 112. The list of candidates for Alderman computes the rank of a mayor from a leftover register
**Class:** bug · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible: no caller reads the wrong byte

`diet_candidates@0x529700` returns four candidates with town, title, rank, two name numbers and merchant index. For a town whose mayor is an ordinary citizen, the rank should be 7 if he is the Alderman and 6 otherwise. The code compares the Alderman's town with `edi` (0x5299ab). At that point `edi` no longer belongs to the candidate: it holds the home town of the last merchant the loop above looked at. So all citizen candidates get the same rank.

The three users of the list (`sched_run_diet@0x4dbbd0` and the two town hall pages 0x5e39f0 and 0x5e4160) never read the rank bytes (+8..+0xb), which is probably why nobody noticed.

A second slip: with fewer than four candidates an empty slot has town 0xff and is still treated as a town. The code reads 255 records into the town array, far past its end. That needs a map with very few Hanse towns.

> 📍 0x5299a3..0x5299b3

## 113. A citizen who is Alderman keeps the rank of a mere mayor
**Class:** bug · **Status:** amended 2026-12-23 (assembly) · **In play:** small: a text that prints his rank says "Lord Mayor", not "Alderman"

A town without a merchant as mayor has one of its four notables in the office, in slot 3 - (mayor & 3). `town_reset_citizen_ranks@0x529f20` gives him rank 6, or 7 if he is also the Alderman. To find out, it compares the slot number, 0..3, with the raw Alderman byte (0x529f72). For a citizen that byte is 0xfc..0xff, so the two are never equal. The byte should have been converted in the same way as the mayor's. `town_mayor_election@0x528e60` contains the same mistake.

The test can even hit the wrong man. If the Alderman is merchant 0..3 and his home town has a citizen as mayor in the slot of the same number, that mayor gets rank 7.

The rank selects the word in texts such as the recommendation in the Alderman's office (word table 0x6a0608). Nothing else reads a citizen's rank: the votes of the council (0x53b138) count merchants only.

> 📍 `town_reset_citizen_ranks@0x529f20`, 0x529f6a..0x529f7f; 0x529133..0x529151; fix `alderman_rank` in `mods/fixes`

## 114. The barns of a finished overland route are placed from a random starting point
**Class:** bug · **Status:** amended 2026-12-24 (assembly, and the search run for every town of the standard map) · **In play:** nothing on the standard map: each town has one place for a barn at most

When the last delivery of the Alderman's overland route arrives, `sched_run_alderman_mission@0x4eafe4` builds a barn (type 0x27) in both towns. It asks `town_map_find_site@0x4f9c80` for a free tile. That function uses its two output variables as input too: the search spirals outward from the tile they name. A coordinate beyond the map is replaced by the town's default (+0x5c, +0x5d of the map).

The caller never fills the two variables ([esp+0x1c] and [esp+0x20], passed at 0x4eb536 and 0x4eb54d). For the first town the search starts from whatever earlier functions left on the stack. For the second town it starts from the first town's result, which means nothing on another map. Only the low bytes matter to the search. A barn needs a tile marked for it (kind 24), and the search returned the same tile from every starting point tried: 22 of the 24 towns have one, Hamburg and Luebeck none. Without one the leftovers stay in the variables, but `town_build` refuses the place and no barn is built. Only a map of one's own with two marked tiles in a town would show the mistake.

> 📍 0x4eb52d..0x4eb5bc, `town_build@0x521900`

## 115. Rival merchants never marry, because the code tests a function instead of calling it
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** computer merchants never get a wedding; only human players hear from the marriage broker

`sched_run_broker@0x4e8234` goes through all merchants and judges their money, standing and reputation. For a human it writes the letter with an offer. For a computer merchant there is a complete second branch: a random roll, a random name, age and portrait for the partner, and operation 0x60, which schedules a wedding (scheduler type 21).

That branch can never run. In front of it stands `mov edx, offset 0x4f3690; test edx, edx; jnz skip`. The address of a function is never 0, so the code always skips. The source most likely lacked a pair of brackets: a condition such as `!object.IsSomething` instead of `!object.IsSomething()`, which the compiler of the time accepted for member functions. The original condition is unknown, because the linker merged the function with others that have the same four bytes of code.

> 📍 0x4e8339..0x4e8340, `mission_op_stub@0x4f3690`; `findings/economy-records.md`

## 116. The League thanks the wrong merchant for fighting off a town's pirates
**Class:** bug · **Status:** amended 2026-12-23 (assembly) · **In play:** the letter and the 4,000 gold for beating a town's pirates almost never reach the player

Scheduler type 30 (`sched_run_town_offence@0x4dfd44`) runs the offence of a foreign town against the League. In the kind where the town sends out pirates, stage 2 waits for a human's ship to pass, puts a pirate next to it and stores **the ship's number**, cut to one byte, in +0x16 (0x4dff97). Stage 3 reads +0x16 as **a merchant's number** (0x4dffed). The letter about the attack (65), promising a bonus for each pirate, the thank-you letter with 4,000 gold after four captured ships (66), and further pirates then go to the merchant who happens to have that number. If no merchant has it, the event ends after the first pirate. The player is served only when the low byte of the ship's number equals his own.

Stage 4 belongs to boycotts: a mob empties the player's trading office in the town. The letter about it (67) should follow if any good was worth mentioning, but the flag is overwritten for each of the 24 goods and tested after the loop (0x4e0243, 0x4e0274). Only the last good counts: the office must have held 200 units of carbines. Otherwise the goods vanish without a word. As a rule the event ends with this stage, so the letter changes nothing else.

> 📍 `sched_run_town_offence@0x4dfd44`, `ships_spawn_town_pirate@0x5063c0` (creates the pirate); fixes `town_pirates` and `seized` in `mods/fixes`

## 117. A foreign town's export tax is decided by comparing it with one other town, not with all
**Class:** bug · **Status:** amended 2026-12-23 (assembly) · **In play:** which town taxes which good is close to arbitrary

`sched_run_town_offence_start@0x4e0334` (type 31) picks an offence for a foreign town. For the export tax it tries seven goods: meat, honey, wine, skins, iron goods, wool and pottery. The town must make more than 1/20 of the whole Hanse's daily output (+0xc4), and its average daily outflow (+0x430) must exceed 1/20 of the whole Hanse's use. In other words, it must be an important source.

The loop that adds up the Hanse runs once per town, but its town pointer is built from the position of the good in the list (0..6) and never moves (0x4e0606..0x4e06aa). So it adds the same town N times: town 0 for meat, town 1 for honey, up to town 6 for pottery, each with its offices. With 24 towns, "more than 1/20 of all" becomes "more than 1.2 times that one town". If that town makes and uses none of the good, any producer qualifies.

The winner gets the good in town +0x6f0, and `price_buy@0x52e430` then charges 15 % more for it there. For offence kind 1 (the special tax) +0x6f0 is set to 25, which is no good.

> 📍 `sched_run_town_offence_start@0x4e0334`; `findings/economy-records.md`; fix `export_tax` in `mods/fixes`

## 118. Fast forward after a won siege can crash the game
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly; the crash was reproduced in retail) · **In play:** win a siege, press F12 while the enemy is still leaving, stop some weeks later in the same town: crash

After a siege ends, its record counts down in +0x3a and is freed at 0. The countdown is twice +0x6a, which lies between 2,304 and 4,864 ticks, so it takes 18 to 38 days. The retreating soldiers are figures of the town view, and figures are not updated during fast forward. If the countdown runs out in that time, the soldiers outlive the record.

At the first normal frame `creature_soldier_update_with@0x55e8c0` fetches the town's siege pointer (0x55ec72), now null. For a figure in state 0xb1 it passes the pointer to `siege_influence_sub@0x630d40` without a test (0x55ed04), which reads +0x3a: access violation. Other branches of the same function do test the pointer (0x55edf9, 0x55ee7e, 0x55eef9), so this one was simply forgotten. A patch needs a null test there.

> 📍 0x55ed04, 0x55ed21, `siege_influence_sub@0x630d40`

## 119. Darkened rectangles swap the two middle pixels of every four
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** a fine horizontal jitter in the picture under darkened areas

The renderer (`ddraw_Dll.dll`) darkens a rectangle by multiplying each pixel with a colour. Its MMX loop (0x509298e) loads four pixels into mm0..mm3, multiplies them, and packs them back in pairs. It pairs the first with the third and the second with the fourth (`packuswb mm0, mm2` and `packuswb mm1, mm3` at 0x5092a2e), then writes the pairs in order. The pixels land as 0, 2, 1, 3. The second version of the loop (0x5092a71, for another processor type) does the same at 0x5092b15.

The groups of four start at the first address divisible by 8. Rows with four or fewer pixels left are finished one by one and come out right. The brightness is correct everywhere, only the two neighbours change places. On flat ground nothing shows; on fine detail it looks like slight noise.

> 📍 renderer 0x509298e, 0x5092a2e..0x5092a38

## 120. For a wish the Prince does not have, a byte of leftover memory goes into the save
**Class:** bug · **Status:** amended 2026-12-23 (assembly) · **In play:** nothing visible

Each month `prince_choose_goods@0x635220` picks up to four goods the Prince wants (town side record +0x1010, 0xff for none) and a state from 1 to 3 for each (+0x1014). It prepares the states in a local array of four bytes and fills an entry only when there is a good (0x6353c2), but copies all four into the record (0x635409). The first byte of the array doubles as the loop counter over the goods, so an unused first state is always 24. The other three are whatever the stack held.

The record goes into the save as it is. The states are compared only for goods that exist (0x6353d7), so nothing follows from it, except that two identical games can produce saves that differ in these bytes.

> 📍 `prince_choose_goods@0x635220`

## 121. Colliding ships sometimes turn according to leftover memory
**Class:** bug · **Status:** confirmed 2026-12-23 (missing store and its use in the assembly; the sources of the leftovers were traced earlier) · **In play:** now and then two ships bounce off each other in an odd direction

When two ships touch in a battle, `battle_collide_ships@0x608f70` asks `battle_hull_nearest_edge@0x60adbf`, once for each ship, which of the five edges of the outline was hit. That function writes the edge only if the line from the other ship to the point of contact crosses one. If it finds none, it hands back a point but leaves the edge variable alone, and does not report the failure. The caller never set the variable, and uses its low byte as an index into a table of turns (0x609864..0x609878) and again at 0x609aca. The push and the new headings then depend on whatever an earlier function left at that depth of the stack.

Usually that is a byte of `battle_unit_avoid_box@0x60bcda`, taken from a pointer or a radius, so it can depend on where a ship lies in memory. In one recorded battle, the first of the two edges was missing in about 1 contact of 73. For a reimplementation this is the hardest kind of quirk: to match the original, it has to track what every function called before leaves on the stack.

> 📍 `battle_collide_ships@0x608f70`, `battle_hull_nearest_edge@0x60adbf`

## 122. The sea map never notices that a port is frozen, because it tests a 16-bit value for bit 26
**Class:** bug · **Status:** amended 2026-12-24 (assembly, and both seen in the game with the right flags) · **In play:** the map accepts orders to frozen ports, and three ice floes are never shown

Bit 26 (0x4000000) of a town's state flags means "port closed by ice". Three places of the sea map test this bit, but not in the town's flags. They load a 16-bit word from the table of map sites (+0x2c, 0x6ddbbc) into a cleared register, and such a value has no bit 26. The test is always false.

- `ui_nav_map_tick_storms@0x459380` (0x45959e) skips three pictures of ice floes (`EisbergID`), each meant for a fixed area with such a port in it. On the standard map the areas hold Cologne, Novgorod and Torun, all up a river.
- `ui_nav_map_harbour_open@0x45bdc0` (0x45be25 and 0x45beba) should refuse a click on such a port, or into one of those three areas. It always answers yes. Five functions for routes and clicks rely on it.

The floes were placed for another state of the map: that of Torun lies on the mark of Gdansk, that of Cologne in the bay north of the Rhine's mouth.

The ice itself works: the ship sails there and is held off the port by `ships_tick@0x506720`, which reads the right flags (see 108).

> 📍 0x45959e, 0x45be25, 0x45beba; areas 0x66d76c, places 0x69852c; `findings/weather-season.md`; fixes `frozen_ports` and `icebergs` in `mods/fixes`

## 123. A councillor who refuses your bribe is recorded as bought by trader number 1
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** after a bribe that was too small, the man says he has just spoken to a competitor; his seat is lost at the next council vote

Each town keeps four bytes at `+0x6dc`: who has bribed each councillor, 0xff for nobody. The handler of a refused bribe should put 0xff there. It writes 1 (`0x53ad85`: `mov byte ptr [ecx], 1`), and 1 is a valid index: the second trader in the list, counted from 0. It does so when the seat was free, and also when it was already yours: offering too little to a man you own gives him away. Only a seat held by a third trader stays as it is.

The rest of the game believes the byte. The bath house shows the "competitor" line instead of the annoyed one. The council takes one vote away for every bribed seat and gives it back only when the briber votes, which a computer trader never does. If trader 1 is on the list for mayor, the seat brings him three votes.

> 📍 `op_councillor_bribe_refused@0x53ad10`, `sched_run_council_vote@0x4e9a94`, `op_council_vote@0x53b0d0`, `town_mayor_election@0x528e60`. First described by the [P3Modding wiki](https://github.com/P3Modding/p3modding.github.io/blob/master/src/bugs/bath-house-bribes-blunders.md).

## 124. The limit of two bribed councillors per town counts the same man four times
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** you can buy all four councillors of a town

The handler of an accepted bribe first counts how many of the four seats the trader already owns, and enters the new one only when the count is below 2 (`0x53acda`). The count is broken: the seat's owner is loaded once, before the loop (`0x53ac92`), and the loop then compares that one value four times (`0x53ac9e`..`0x53aca4`).

The result is 4 when the man in question is already yours, else 0. In the first case nothing would change anyway, so the limit never stops anything. The money and the gain in standing are booked before the test: had the limit worked, the third bribe would have been paid for nothing.

> 📍 `op_councillor_bribe@0x53ac50`. First described by the [P3Modding wiki](https://github.com/P3Modding/p3modding.github.io/blob/master/src/bugs/bath-house-bribes-blunders.md).

## 125. Annoy a councillor in one town and his counterpart in every town stops talking
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** after a refused bribe, the councillor with the same number in other towns wants to be left alone

The bath house window remembers refusals in four bytes, one per councillor (`+0x62f`). The town is not part of the key, and there is only one window object for all towns. A refusal in Lübeck therefore silences councillor 2 of Hamburg too.

The four bytes are cleared only when the window opens more than 256 ticks (one day) after it last opened, in any town (`0x5b17b2`). Visiting bath houses daily keeps the grudge alive. In the town where it happened the "leave me in peace" line cannot appear, because quirk #123 has marked the man as bought by somebody else.

> 📍 `ui_bath_open@0x5b1680`, the refusal at `0x5b2678`, the lines in `ui_bath_draw_bribe@0x5b2050`. First described by the [P3Modding wiki](https://github.com/P3Modding/p3modding.github.io/blob/master/src/bugs/bath-house-bribes-blunders.md).

## 126. The mood of beggars never changes, except that a repelled siege raises it for good
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** every siege a town beats off makes it draw more beggars, for the rest of the game

A town has four mood values (`+0x300`: rich, wealthy, poor, beggars). The daily update recomputes the first three and stops (`town_update_mood@0x51c830`, a loop to 0x48 in steps of 24). In a town of a new game the fourth keeps its starting value of 50.

One other place writes it: when the besiegers are beaten, the town gets +20 in a loop over all four (`0x629a32`: `mov edx, 4`). For the first three the daily update pulls the gift back within weeks. Nothing does this for the beggars, so their value goes 50, 70, 90 and so on.

It is not idle: the number of beggars a town aims for is 8 + sqrt(population x mood / 2) / 3. A town of 4,000 aims for 113 at mood 50 and 149 after two won sieges. Beggars become sailors and workers, so the bug is a small present.

> 📍 `siege_tick@0x6281f0`, `town_limit_immigration@0x51c0e0`, start value in `town_new_economy_defaults@0x545b20`. First described by the [P3Modding wiki](https://github.com/P3Modding/p3modding.github.io/blob/master/src/bugs/siege-beggar-satisfaction-bonus.md).

## 127. A town founded for the Hanse makes the wrong goods: the list is off by one
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** the League lacks skins, and the new town gets fishermen

For the Alderman's mission "found a town" the game looks for the three goods the League lacks most and sets one bit for the business that makes each: `1 << (business - 3)` (`0x532ff1`). The code that sets up the town gives bit 0 to business 4, the hunting lodge (`0x5458d0`, first record at town `+0x888`). Every wish therefore lands on the next business in the list:

- skins: fisherman; fish: brewery; beer: workshop; iron goods: apiary; honey: grain farm; grain: cattle farm; meat and leather: sawmill; timber: weaving mill; cloth: saltworks; salt: iron smelter; pig iron: sheep farm; wool: vineyard; wine: pottery; pottery: brickworks; bricks: pitch maker; pitch: hemp farm; hemp: whale oil.

A lack of whale oil has a rule of its own, `or 40020h` (`0x533011`). It switches on the grain farm and a production modifier for the hunting lodge, not the fisherman. The right bit is 0x20000, again one place lower than 0x40000: `town_new_setup` answers it with the fisherman (`+0x898`) and the output of whale oil (`+0x2cc`, which `0x50e6e5` multiplies by the workers). A lack of spices sets nothing. The site is still chosen for the good that was really missing. Changing the 3 at `0x532ff3` to 4 repairs the list, `or 20000h` the whale oil.

> 📍 `alderman_new_town_businesses@0x532e30`, table `0x672c88`, `town_new_setup@0x5458d0`. The shift was first described by the [P3Modding wiki](https://github.com/P3Modding/p3modding.github.io/blob/master/src/bugs/new-settlement-ware-production.md).

## 128. In a sea battle the sides of a ship's hull are mixed up by one corner
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** a hit on one side often destroys a gun on the other

A hull is five points: left shoulder, bow, right shoulder, right stern, left stern. A shot is tested against the five edges, and the edge decides which side loses a gun: edges 0 and 4 left, 1 and 2 right, 3 either. That is right for a list that begins at the bow. The table begins one point earlier, at the left shoulder (`0x67ab30`), so every answer belongs to the neighbouring edge:

- left side: left, correct; left of the bow: **right**; right of the bow: right, correct;
- the whole right side: **left or right by chance**;
- the stern: **left** instead of by chance.

The left side of a ship is therefore worse protected than the right. Only the choice of the gun is affected; hull and crew losses do not depend on the side.

> 📍 `battle_shot_hits_hull@0x60a73c`, jump at `0x60ad72`; used by `battle_unit_damage@0x61f96f`. First described by the [P3Modding wiki](https://github.com/P3Modding/p3modding.github.io/blob/master/src/bugs/damage-to-offside-ship-artillery.md), with a corrected table.

## 129. The first two gun mounts on the left side of a ship cannot be shot away
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** a gun there survives every hit until the ship sinks

A ship has 24 half mounts in six groups of four: two on the left (0, 1, then 4, 5 ..), two on the right (2, 3, then 6, 7 ..). When a hit may destroy a gun, the code turns the side into 1 or 2 and starts at mount `2 * side`. For the right that is 2, as it should be. For the left it is 4 instead of 0. The loop only counts upwards, so mounts 0 and 1 are never considered, for a hit on the left or for one on a random side.

It matters most on small ships. A snaikka at the first refit has four light mounts, 0, 2, 4 and 6: one of its four guns is safe. Several types have no mounts there at the lowest refit level, for instance the cog and the hulk (table `0x672d08`).

> 📍 `battle_unit_damage@0x61f96f`; the sides as the firing code sees them: `battle_unit_fire_broadside@0x61e8ef`; mounts per type: `ship_set_type@0x5181d0`. First described by the [P3Modding wiki](https://github.com/P3Modding/p3modding.github.io/blob/master/src/bugs/invulnerable-ship-artillery-slots.md).

## 130. The page "Weekly production" shows the town's production of one day
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** in the market hall the town's own output looks seven times too small beside the traders'

The page has a column for the town's businesses and one for those of the traders. Both come from daily figures. The traders' are multiplied by 7 while they are added up (`0x5de9db`: `lea edx, [ecx*8]; sub edx, ecx`). The town's go to the screen as they are (`0x5dea3d` for barrels, `0x5dea98` for loads). The page beside it, "Weekly consumption", multiplies both of its columns.

Anyone who compares the two pages to find out what a town lacks is misled by a factor of seven.

> 📍 `ui_market_hall_tick_production@0x5de960`, `ui_market_hall_tick_consumption@0x5deb70`. First described by the [P3Modding wiki](https://github.com/P3Modding/p3modding.github.io/blob/master/src/bugs/market-hall-production-town.md).

## 131. The locks between the game and the network look before they lock
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** a network game can lose an order, and the players' worlds then drift apart

The game thread and the network thread share two queues of orders. Each queue has two flags, "I am in" for either side. The usual order is: raise your own flag, then look at the other. Most places here look first and raise the flag afterwards (`0x5468b3`, `0x54aa91`, `0x54b13f`, `0x54bcc5`), without an atomic instruction. If both threads do this at the same moment, both go in.

The sender of a client is worse. When it finds the queue busy it sleeps for one millisecond, once, and then goes on without looking again (`0x54afb7`..`0x54afcd`). After sending it sets the length of the queue to 0: an order added in between is gone, on this machine and on all others.

A single-player game never comes here; the flags are used only in network mode.

> 📍 `session_drain_ops@0x546870`, `op_submit@0x54aa70`, `net_send_heartbeat@0x54afa0`, `net_client_receive@0x54b080`, `net_server_receive@0x54b670`, `net_server_send@0x54b960`; flags at session `+0x46c`, `+0x470`, `+0x894`, `+0x898`. First described by the [P3Modding wiki](https://github.com/P3Modding/p3modding.github.io/blob/master/src/bugs/multiplayer-locks.md).

## 132. The unpacker accepts trade routes stored without compression, the loader does not
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** a `.rou` file written by a simple tool does not load

A packed block begins with its unpacked size. A negative size means "stored as is", and the unpacker negates it and copies (`0x63880c`). The caller has to reserve the memory first. It does not negate the number but cuts off the top two bits (`0x4d5fd5`: `and eax, 3FFFFFFFh`). For a stored route of n bytes this gives 2^30 - n.

It never gets as far as asking for a gigabyte. A route is a list of stops of 220 bytes, so the loader first checks that the size divides by 220. 2^30 leaves a remainder of 144, so a stored route of any length fails the test. The game's own files are packed; the case concerns tools that write routes.

> 📍 `route_file_load@0x4d5ee0`, `lzss_decompress@0x6387e0`. First described by the [P3Modding wiki](https://github.com/P3Modding/p3modding.github.io/blob/master/src/bugs/uncompressed-trade-route-loading.md).

## 133. In a network game the dice of every trial show the same number
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** a single bribed councillor never saves you in a network game, and each crime has a fixed penalty

At the charge a trial draws two random numbers: one decides whether a single bribed councillor gets you off (up to 20,000 of 32,767, about 61 %), the other sets the penalty. In a network game one machine draws them and sends them to all as an order (code 0x80) with the number of the trial's record. Until they arrive, both fields hold 0xffff.

The handler of the order does not read the number of the record. It looks up record 0x80, the order's own code (`0x536765`: `push 80h`). Unless that record happens to be a trial, nothing is stored. The verdict is then spoken with 65,535 and 65,535. The first is above 20,000, so one councillor is never enough; two still are. The second gives the same penalty every time: weight 45 of 30..50 for breaking a boycott, 18 of 10..20 for criminal plans, 17 weeks for a plundered town.

> 📍 `sched_run_trial@0x4e5b84` (order sent at `0x4e5d8c`), `op_dispatch@0x535760` case 0x80, `sched_at@0x4d8db0`.

## 134. The network ports are the wrong way round
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly, open sockets) · **In play:** a host has to open TCP 36936 and UDP 37704, not the numbers in the program

The game asks its network library for ports 0x4890 and 0x4893 (18576 and 18579). Network addresses hold the high byte first, a PC holds the low byte first, and `htons` exists to convert. `SchnellTransfer.dll` does not import it: the number is copied into the address as it is (`0x5201d10` for UDP). The system reads 0x9048 and 0x9348, that is 36936 and 37704.

All copies of the game make the same mistake, so they find each other. Only the owner of a router notices.

> 📍 The call at `0x54b41f`; `findings/multiplayer.md`.

## 135. A feast is a full success with half of the food the guests eat
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** stock half of what a celebration uses up and it still counts as fantastic

A celebration looks at six goods: grain, meat, fish, beer, honey and wine. A good counts as provided when your office holds `guests x need` of it (`0x4e24a0`; the needs are 3, 2, 2, 2, 1, 2). The number of guests, the quality and the gain in standing follow from how many of the six are provided.

Then the guests eat, and the routine for that takes twice as much, in a famine four times (`0x500522`..`0x500529`), rounded up to whole barrels or loads. If the office has less, it is emptied and nothing else happens: the verdict has already been given. The test and the meal were evidently written with different ideas of a portion.

> 📍 `sched_run_feast@0x4e23a4`, `office_feast_consume@0x5004c0`, needs `0x6734e8`.

## 136. The number of children you can have depends on the length of your first name
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** a Tom may have two children, a Paul three, a Peter four, a Konrad two again

Every ten days the game picks a few merchants and asks whether one of them has a child. He must be married, 279 days must have passed since the wedding and since the last birth, and there is a limit: the letters of his first name, modulo 3, plus 2 (`0x4f6a2b`). Three or six letters allow two children, four or seven three, five or eight four.

It looks like a cheap way to give each family a size of its own without storing one. Children have no effect on standing, so nothing hangs on it.

> 📍 `merchant_try_child@0x4f69b0`; `findings/economy-records.md`.

## 137. A mayor's vote in the council counts two, but three are set aside for him
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** when a Lord Mayor votes, only 21 of the 22 votes are cast

A council meeting has 22 votes. At its start the game sets votes aside for the human traders who may take part: one for a Councillor, two for a Patrician, three for any higher rank (`0x4e9b98`..`0x4e9bac`). When such a trader votes, the weight is worked out again elsewhere: one up to Councillor, two for Patrician **and mayor**, three only for the Alderman (`0x53b141`).

The two rules disagree for rank 6. The mayor's third vote is taken from the citizens and never cast. The same happens to all votes of a trader who does not vote.

> 📍 `sched_run_council_vote@0x4e9a94`, `op_council_vote@0x53b0d0`.

## 138. "An additional unit" of militia means ten
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** one successful motion "Expand military" lets the mayor raise ten more units

After the vote the letter says that the military is granted an additional unit. The code adds 10 to the number of units the town may have (`+0x9a0`), as long as it is below 0x8000. Every town starts with 10, and the arsenal compares the units on duty and in training with this number, so one motion doubles the militia.

The voters do reckon with single units. Their support is `512 - 203 x units + citizens`, cut to between 100 and 920 (out of 1,024): with 10 units allowed a town of 2,400 is almost all in favour, with 20 it takes about 4,400 citizens. So the ten are probably what the rules meant, and the letter is out of date.

> 📍 `sched_run_council_vote@0x4e9a94`, start value in `town_new_setup@0x5458d0`.

## 139. A mayor's election without a merchant always has the same winner
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** the votes of the four citizens change every year, the result does not

Without a merchant on the list, four citizens stand for mayor. Their weights are fixed: 80, 70, 65 and 59. To make the numbers look alive, each gets 0 to 31 added, computed from the day. The first is an exception: for a weight of exactly 80 the code adds the full 31 (`0x528f14`..`0x528f19`).

He therefore always has 111. The others reach at most 101, 96 and 90, so the seat with weight 80 wins every time. As soon as one merchant is on the list nothing is added, and the plain weights stand against the merchant's reputation.

> 📍 `town_mayor_election@0x528e60`, `town_mayor_candidates@0x528cf0`, weights `0x6737b4`.

## 140. Pirates cannot damage an expedition that is too weakly armed
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** a Mediterranean convoy with almost no guns loses no hull to pirates; it can still lose gold

When an expedition meets pirates, each ship loses 30..60 % of its full hull, less a protection that grows with the average weapon strength of the convoy: `sqrt((average - 9) x 54,880,000 / 5) + 2800`. The 9 is the strength of one small catapult.

The subtraction and the multiplication are unsigned (`0x4e6d95`, `mul` at `0x4e6d97`). With an average of 0 to 8 the difference becomes about four billion and the protection about 217 million: more than any hull. An average of exactly 9 gives the least protection, 2,800 points. A few big guns on one escort do not help a long convoy, because the total is divided by the number of ships.

The theft of gold is decided separately and is most likely below 12, so an unarmed convoy is not safe.

> 📍 `sched_run_expedition@0x4e6a54`; formula and timing in `findings/ships-convoys.md`.

## 141. A convoy leader is rewarded only for the ships of the last guest
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** bringing home ships of three owners earns the thanks for one

Other traders may join your convoy. When it arrives and breaks up, each guest pays freight, and you gain standing in every town (0.1 per ship brought in) and reliability (20 per ship). The freight is added up over all guests. The number of ships is not: the counter is set to 0 at the start of each guest's group (`0x50a859`), so at the end it holds the ships of the last one.

If the convoy breaks up before its goal, a different loop counts every foreign ship, and you lose 0.2 of standing and 30 of reliability for each. The penalty is complete, the reward is not.

> 📍 `convoy_disband@0x50a580`, `merchant_captain_repute@0x4f9050`; fix `convoy_thanks` in `mods/fixes`

## 142. The Hanseatic League's own pirate hunt exists but cannot be called
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** a third kind of joint fleet, beside boycott and blockade, that nobody ever sees

A Hanse Day can decide on a measure, and three of them send out ships: a boycott, a blockade and a hunt for the pirate fleets (scheduler type 52, with its own route, search and reports). The hunt is measure 0. A computer Alderman proposes the measure the event suggests; a human one can send measure 0 with a single button, and only when the event names no guilty town (record `+0x12` not below the number of towns).

Neither occurs. All three places that create such an event name a real town, and they suggest 2..5, 6, or 1..5, never 0. The hunt was cut off from its trigger, not removed.

> 📍 `sched_run_hanse_measure@0x4e09d4`, `sched_run_hanse_day@0x4dc1f0`, `sched_run_town_event@0x4ea594`, `ui_town_hall_tick_alderman_office@0x5e87d0`; events from `sched_run_town_offence_start@0x4e0334`, `sched_roll_town_event@0x4dd530`, `sched_run_extra_tax@0x4eab94`.

## 143. The first player is always called up for a Hanse fleet
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** in a game with several players, the first one with enough ships must join a boycott even if another has the larger fleet

A boycott has two places for captains, a blockade eight. The human traders who have at least five suitable ships go on a list with the size of their fleet, a large fleet twice. The list is then sorted so that the largest come first.

The sort is a bubble sort whose passes should end at the first pair. Its counter starts at 1 and also marks the last pair (`0x4e0b3a`), so the pair of entries 0 and 1 is never compared. Entry 0, the first player on the list, stays in front whatever his fleet. For a single player nothing changes: all entries are his.

> 📍 `sched_run_hanse_measure@0x4e09d4`, sort at `0x4e0b24`..`0x4e0b73`.

## 144. A tavern with more than 50 sailors for you shows a random number, often fewer than 50
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** the better the sailors know you, the more the number jumps; close and reopen the tavern for another

Each town keeps a pool of sailors willing to sign on with you, at most 100. The page "Hire sailors" shows the pool as long as it is 50 or less. Above that it shows 10 to 50, from a random number drawn when the tavern window opens (`0x5d4cd4`..`0x5d4cef`).

So a pool of 50 offers 50 sailors, and a pool of 51 offers 30 on average. The cap at 50 looks intended, the missing lower limit less so. Opening the window again draws a new number; the pool itself is unchanged. The order that hires them checks only the pool.

> 📍 `ui_tavern_tick_hire_sailors@0x5d4c10`, `ui_tavern_open@0x5cc120`, `merchant_available_sailors@0x4f6ca0`, `op_ship_hire_crew@0x537c20`. The 50 was first pointed out by the [P3Modding wiki](https://github.com/P3Modding/p3modding.github.io/blob/master/src/patches/tavern-show-all-sailors.md).

## 145. When your gold does not cover a debt, the message names only a part of what was taken
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** 80,000 gold is taken, the message counts 14,464

If a debt falls due and the money is not enough, all gold is taken, then goods from the office or from a ship in port are sold. The message adds up what was collected. The gold enters this sum as a 16-bit number (`0x4f6628`: `mov ax, [edi]`), so only the remainder after division by 65,536 is counted. The account itself is right.

Loans are capped at 65,000 and hardly show it. Fines are not: they grow with the value of the company, up to 32,750,000. If the gold is an exact multiple of 65,536 and nothing else is seized, the sum is 0 and no message is sent.

The same running sum also caps the goods taken from the ships in port: a good is taken only while the sum stays below 65,000 (`0x4f6799`). So the figure is not only shown: with all 32 bits kept (fix `debt`), a debtor whose gold is 65,000 or more loses no goods from ships, which changes the game (and the fix is off in a network game).

> 📍 `merchant_collect_debt@0x4f6570`, `sched_run_debt@0x4db4e0`.

## 146. How far a broadside carries depends on where the bow points, not on where the shot flies
**Class:** oddity · **Status:** confirmed 2026-12-23 (assembly) · **In play:** guns reach as far to windward as to leeward; turning the ship changes the range

The range of a broadside is `480 + 4320 x k / 3200` map units, with k from -64 to 64. One would expect k to compare the wind with the direction of the shot. It compares the wind with the ship's heading (`0x61ecb8`). The shot leaves at a right angle to that, and its direction is not used.

The range is 394 with the heading equal to the wind value, 480 at a right angle to it, and 566 opposite to it: 44 % between worst and best. Both sides of a ship always have the same range, although one of them fires against the wind when the other fires with it.

> 📍 `battle_unit_fire_broadside@0x61e8ef`, wind byte at battle `+0x670`. The formula is also in the [P3Modding wiki](https://github.com/P3Modding/p3modding.github.io/blob/master/src/ships/sea-battles/projectiles/range.md).

## 147. Harmless summer storms were meant for spring; a float compared as bits spreads them over the whole season
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly, and computed for every day) · **In play:** storms can damage ships from 1 April on, not only from late May

There are two kinds of summer storm: type 0 damages ships, type 1 does not (quirk 77). `sched_spawn_summer_storm@0x4e3f44` chooses by the day of the year. It multiplies the day by 1/9, stores the result as a float at 0x4e3f96, and then tests the lowest byte of that memory with 0xF0 (0x4e3f9a), as if it were an integer. On an integer the test would mean "day 144 or later", so the harmless kind belongs to April and most of May.

On a float the lowest byte is the end of the mantissa. It is zero only when the division comes out even. The spawner runs on every third day from day 90 to 333; on the 28 of those that are divisible by 9 the storm is harmless, on the other 54 it is not, in April as in November.

> 📍 `sched_spawn_summer_storm@0x4e3f44`, constant 0x672844; `findings/weather-season.md`; fix `spring_storms` in `mods/fixes`

## 148. A captain who retires after changing ships hangs the game
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly; the loop was run in the game) · **In play:** the game stands still for good on the day the captain leaves

The event of a captain's departure notes the captain and his ship. When he is no longer on that ship, `sched_run_captain_leaves@0x4ddc00` looks for him: it goes through the merchants and compares the captain of the merchant's first ship with the one it wants. If it is another one, the code should go on to the merchant's next ship. Instead the jump at 0x4ddcb2 leads back to the comparison itself (0x4ddcb0), with nothing changed in between.

So the event works only if the captain is still where he was, or if he is on the first ship of the first merchant that has any. The step to the next ship (+4) is missing.

> 📍 0x4ddcb0..0x4ddcb2; fix `captain` in `mods/fixes`

## 149. The letter "Patrol destination" is about a town number that nobody set
**Class:** bug · **Status:** confirmed 2026-12-23 (script and assembly) · **In play:** the job "patrol a route" of the side room can crash the game when the letter is shown

The job is a script, `missions_addon/patrouille.p2m`, with 25 variables. Its letters name the variable that holds their town. Four of the five say 0. The one that tells the next destination (instruction 37 of the script) says 0x83, number 131. The interpreter does not check it: at 0x4ed4e1 it reads one byte 524 bytes into a block of 100 bytes.

Whatever lies there becomes the letter's town (+5). The letter windows use it as an index into the tables of town names without a check, so a number above the last town gives a wrong pointer. With luck it is a small number and only the wrong town is named.

> 📍 `mission_script_run@0x4ecf64`, 0x4ed4ca..0x4ed4e4; fix `patrol` in `mods/fixes`

## 150. A convoy in port keeps the kind of a ship that has left it
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly, and the function run in the game) · **In play:** a convoy on an automatic route to river towns stays in port after its big ship has been taken out

A convoy notes the kinds of its ships in +1. River towns such as Cologne take only small ones, and `route_stop_has_work@0x4d5ab0` skips such a stop when that byte is 2 or more. `convoy_resync@0x501be0` works the byte out, but `convoy_release_member@0x509f80` does not call it. It is called when the convoy casts off (`convoy_depart_gate@0x501eb0`), which is too late: if all stops with work are river towns, the convoy never casts off.

> 📍 `convoy_release_member@0x509f80`; fix `convoy_route` in `mods/fixes`

## 151. After a sea battle a convoy's ships show almost twice their speed
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly) · **In play:** a wrong figure and a faster animation until the next turn of the way; the way itself is not covered faster

The speed a ship shows (+0x30) is `speed x 64 / 115 + 4`. When a battle ends, `ship_sunk@0x50bfd0` writes the convoy's plain speed into its ships (0x50c50c), 1.8 times as much. For a ship sailing alone the same function uses the formula (0x50c72e). The next waypoint puts it right (`convoy_move_step@0x502110`). The movement comes from the velocity (+0x28, +0x2c), which is not touched.

> 📍 0x50c506..0x50c50c; fix `convoy_speed` in `mods/fixes`

## 152. Less than one barrel on board crashes the ship menu
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly; the division was run in the game) · **In play:** crash when the menu adds up the cargo of a ship with a remainder of a good

For the average purchase price of a good, the ship menu divides by the number of whole barrels: `(amount so far + amount) / 200`. A ship with 1 to 199 units makes that 0, and the `div` at 0x4908d5 fails. Amounts are normally whole barrels; what leaves a remainder in play was not looked for.

> 📍 `ui_menu_ship_sum_cargo@0x4906e0`; fix `cargo` in `mods/fixes`

## 153. The election of the Alderman divides by the weight of all candidates, which can be 0
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly; the division was run in the game, no game seen in which it happens) · **In play:** a crash at the start of the election, very rarely

`sched_run_diet@0x4dbbd0` shares the free votes among the four candidates by weight. A citizen's weight comes from his town's population, a trader's from his standing in the Hanse. The sum is the divisor (0x4dbea3) and is not tested. With four traders whose standing is 0 it is 0.

> 📍 0x4dbe9f..0x4dbea5; fix `diet` in `mods/fixes`

## 154. Events that wait behind an open event window damage the memory
**Class:** bug · **Status:** confirmed 2026-12-23 (assembly; seen in two running games with every release of a text checked, one of them without any mod) · **In play:** a crash minutes later, anywhere, often while saving; now and then a wrong text in an event window

While an event window ("Beneke has struck again") is open, further events go into a queue of five lists, two of them lists of texts (`ui_event_window_t` +0x3c4..+0x3d8). For each new event `ui_event_window_start@0x469af0` makes lists one longer, copies the old ones into them as raw memory (0x46a445, 0x46a45c) and destroys the old ones with their texts (0x46a543, 0x46a568). The new lists now hold texts that have been given back. The next event releases them again, and so does `ui_event_window_flush_queue@0x469700`, which takes the first event out in the same way.

A freed text of up to 64 letters is a link in a list of free ones, and the link lies where the count of owners was. Every release too many makes it one smaller. In the crash that led here a link was 21 too low; the game died when the list was followed, in the file name of an autosave.

With the game at a normal speed two events rarely meet. They do at high speed, or when the player leaves the window open. All other lists of texts in the program copy their texts properly.

> 📍 0x46a534, 0x46a559 (all destroyed, none may be), 0x4699c7, 0x4699ec (all, only the first may be); fix `events` in `mods/fixes`; to see it: `[dev] check_strings = on` (`loader/core/strings.c`)

## 155. In the contest for a town's favour the same player always wins, and he pays for both
**Class:** bug · **Status:** confirmed 2026-12-24 (script and interpreter; not played) · **In play:** only with two or more human players: who gained more favour in the town does not matter

The job is the script `missions_addon/WettbewerbAnsehen.p2m`. It picks two human players with an office in the same town, takes a stake from each and compares after 50 days how much their reputation there has grown. Two slips:

- Instruction 116 is "if the first gained more go to 117, else go to 117". The branch for the second player (122..127) is never reached. The first gets "Won" and the prize, worked out from his own gain; the second gets "Lost".
- Instructions 94..103 run once for each player, to send the letter and take the stake. The payments (99, 102) name the first player's variable both times, and both stakes stand in each round. He pays the sum of the two stakes twice, the second player nothing.

> 📍 `mission_script_run@0x4ecf64` (commands 28 and 0xf8); the scripts were read with their jumps for `findings/fixes.md`

## 156. Late news of a siege crashes the game
**Class:** bug · **Status:** confirmed 2026-12-24 (assembly; seen in a running game, `soak.py --card`, after 52 minutes and ten years) · **In play:** a crash at the moment a window is closed, if a siege began and ended while it was open

News waits while one of the parchment windows is open (`ui_event_window_can_start@0x469380` asks `ui_parchment_any_open`), but the time goes on; only the news window itself stops it. When the last window closes, `ui_event_window_flush_queue@0x469700` opens the window for what has waited. For event 21, a siege, `ui_event_window_draw@0x4674e0` reads the kind of the siege from the town's siege record in every picture ("The army of the landlord ..", or "Plundering masses .."). When the siege is over there is no record, and it reads from address 0x61c.

The other events look at traders, towns and dates, which are always there.

> 📍 0x46874b..0x468755; `town_side_t.siege` (+0x8), `siege_t` +0x61c; fix `siege_news` in `mods/fixes`
