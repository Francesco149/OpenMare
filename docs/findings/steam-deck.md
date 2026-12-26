# The Steam Deck

The loader and the original on the owner's Deck (LCD, 1280x800, 40 to 60 Hz; SteamOS 3.9.5; Steam app 33570 with Steam running, so also the first run with Steam's real, wrapped `Patrician3.exe`), 2026-12-24.
Everything here was driven over ssh with `tools/deck/deck` (`--help`; how it works and its traps: its docstring, and `docs/STEAMDECK.md` of recettear-mod-loader, where it comes from). **No person has held it yet.**

## The way in
| | |
|---|---|
| Proton | Steam chooses Proton 11.0 (`proton-11.0-3`, DXVK 2.7.1) for this game by itself. The renderer was also checked with Proton Experimental (2026-12-09), the game not |
| `winmm.dll` in the folder alone | not loaded: Wine prefers its own. The launch option `WINEDLLOVERRIDES="winmm=n,b" %command%` was needed until now |
| **`Patrician3.exe.manifest`** beside the exe | sends the name `winmm.dll` to `openmare\openmare.dll`, the same file under a name Wine has none for. **No launch option, no prefix to edit, no script**: unzip and play. `loadFrom` is in the `ntdll.dll` of every Proton from 7 to 11 |
| GOG's edition | its exe has a manifest of its own (GOG's, for high-DPI screens), which counts instead: under plain Wine it still needs the override |
| Windows 11 (tried with a small program of the same name) | takes the manifest too, if the game was never started before: then `openmare.dll` is the loader, which works. But with the manifest left behind and the folder deleted the program does not start (0xc0000135). So on Windows the loader deletes it at the first start (`om_manifest_tidy`), and that acts at once |
| Steam's wrapper | no trouble: the loader begins at the first `GetCommandLineA`, 0.2 s after the start |
| the first start of the game, with or without the loader | Steam's install script runs `P3Setup.exe`: "Test all", then a question and an OK for each screen mode. 1280x1024 is "Not available" (the panel is 800 high). Once only. The loader does not need its result |

## Original against loader
| | original | loader |
|---|---|---|
| menu, films | 800x600, 640x480, enlarged by gamescope, soft | 1067x800, enlarged by us, films too |
| game | 1024x768 at most, stretched to 1066x800, black at the sides | **960x600 enlarged to 1280x800** with sharp letters (0.2.0); 0.1.0 and Interface size 1 x: 1280x800, pixel for pixel |
| zoom, sharp letters where enlarged | no | yes |
| pictures a second | 50 | 60, or what the panel shows |
| the panel at 40 Hz | 40 turns; the game's clock is right, but a core is busy waiting | 80 turns, every second one shown |
| sound, films, focus, pointer | work | work (recorded from the speaker's monitor, not heard) |
| saves | `Save/Ein/` in the game's folder; Steam has no cloud for this game | the same |

**Letters at 7 inches.** At 1280x800 the game's small letters are about 1 mm high (reckoned). So since 0.2.0 (the owner's wish, 2026-12-25) `interface = auto` is as large as fits on the Deck's own screen: 1.33, the game draws 960x600, letters and buttons a third larger,
less of the town in view (the zoom makes up for it). More is not possible: the windows need 600 lines. In a dock the Deck counts as any monitor. Interface size 1 x or 1.25 x under Options, Enhancements.

## Refresh rates
gamescope holds back `Present` until the panel's next picture, and Wine says 60 Hz whatever the panel does. The game's clock does not care (1000 ms a second at every rate), but 60 turns on 40 pictures is an uneven 3:2. So `measure` in `loader/display/display.c`
finds the real rate from pictures that are made and never shown:

| panel | turns | shown |
|---|---|---|
| 60 | 60 | 60 |
| 45 | 90 | 45 |
| 40 | 80 | 40 |
| 60 with Steam's limit of 30 | 60 | 30 |

It takes three to four seconds after a change. The OLED model's 90 Hz should be found at the start by the same means: not tried.

## Power (APU, W, on mains; averages of 12 to 25 s; two runs of the same differ by up to 0.3)
| | 60 Hz | 40 Hz | processor of the game |
|---|---|---|---|
| original, menu | 3.4 | | 14 % |
| original, town | 3.7 | **7.0** | 32 %, at 40 Hz 107 % |
| loader, town | 3.7 | 3.6 to 3.7 | 29 % |
| loader, sea map | 3.7 | | 26 % |
| loader, town at 200 % | 4.3 | | 25 % |
| loader, town at 50 % | 5.3 | 5.2 | 45 % |
| loader, town, power limit 3 W | 3.4, 60 pictures | | |
| loader, town at 50 %, limit 3 W / 4 W | 3.3, **21 pictures** / 4.2, 60 pictures | | |

Near 3.5 W the chip is at its floor, so the menu and an idle town have nothing left to save, and 40 Hz saves only what the panel saves. For the battery: a limit of 4 W, which holds 60 pictures at every zoom. The town at 50 % is the one expensive view; at 40 Hz half of its
pictures are drawn for nobody (idea: leave out `M_WORLD` for a picture that a newer one follows). Not measured: the whole Deck on battery.

## Power with the interface at 1.33 (2026-12-25)
`interface = auto` draws 960 x 600, the mirror 1920 x 1200, the panel has 1280 x 800. APU, W, on mains, 60 Hz, all with 60 pictures a second. Luebeck in a new game, the view it begins with; "3 min" = after three quiet minutes; two times 20 to 25 s (one value: measured once).
The same state differs by up to 1 W from one 25 s to the next, because the chip chooses its clock anew; the milliseconds of the card (`stats = on`) say more.

| | before | after | card, ms a picture, before | after |
|---|---|---|---|---|
| town, 3 min | 6.6 / 6.2, 6.8 / 5.9 | **3.8 / 3.6** | 6.3 | 1.0 |
| .. in fog | | 4.3 / 3.9 | | 1.4 |
| .. the network still at work | 5.7 to 6.8, for four minutes | 5.1 to 5.8, for one minute | | |
| .. when it had finished | 5.2 / 4.8 | as "3 min" | 5.9 | 1.0 |
| trade window | | 3.8 | | |
| town at 65 % | **11.0 / 10.9** for up to two minutes, then 5.5 | 5.8 / 5.1 | 14.7 | 6.3 |
| town at 50 % | 6.8 | 5.5 / 4.3 | | 6.8 |
| town at 200 % | 7.2 (with the first of the changes in already) | 5.8 | 7.9 | 7.6 |
| sea map | 4.7 | 4.0 / 3.6 | | |
| sea map at 68 % | 8.0 | 4.8 / 4.6 | | |

Where it went, the largest first:

| | |
|---|---|
| finer pictures asked for without end | what gets a finer picture is drawn again by the game until it stands on the screen as it should. A house that lies partly below the panel or the bar at the top never did, so it was asked for in every picture, and what was drawn again beside it in strips came into the same list: 830 calls a picture instead of 240 for as long as a town was shown, on every machine (`shown`, `fine_frame` in `fine.cpp`) |
| the view at 2 times its size at 65 % | the scale followed the picture (2 times the game's), not the panel (1.33 times): four times the pixels of the view, more than the panel can show |
| people | nine tenths of the pieces that the network makes, and more than half of its work, are the steps of people, 20 to 40 pixels high. At 1.33 nobody sees the difference to the cubic curve |
| the finished picture | all 2.3 million pixels were copied into the texture for every picture, and 36 places looked at for each pixel of the panel where 9 have something |
| the shader for finer pictures | drew every tile, also those with nothing of the kind |

- Measuring: `power_dpm_force_performance_level` = `manual` with a fixed clock (`pp_od_clk_voltage`, root) makes milliseconds comparable; back to `auto` before reading watts. At 400 MHz the first sheet is "too slow" and `pictures` goes off.
- Every two minutes the loader makes 80 to 120 turns a second for five seconds to find out what the panel shows (`measure` in `display.c`). Left: `M_WORLD` for a picture that a newer one replaces (at 40 Hz every second one; 5.5 W at 50 %).
- `shader_check` with the new code, Proton 11.0: 0 wrong of 3.4 billion. A console program shows nothing of what it says there: run it from a `.bat` that writes into a file.

## The mirror on this card
| | |
|---|---|
| found | with Proton 11.0 a few pixels differed at scale 1 (230 in the top bar, 9 and 14 on the sea map); after the third difference the renderer went off until the next start, and the zoom with it |
| `shader_check.exe` | the same outside the game: 212,000 to 241,000 wrong of 187 million, other ones in each run, only at scale 1, only where a dispatch reads what the one before wrote (`sgl_rect_run`, mixed) |
| ruled out | the shader's arithmetic (scales 2 to 4 are right, and check scale 1 too); DXVK's `relaxedBarriers`, `forceComputeUavBarriers`. `RADV_DEBUG=syncshaders` leaves 15,000 |
| helps, each alone: 0 wrong | a `Flush` after a dispatch; copying a word out of the target; **writing the constant buffer before every dispatch** |
| in the code | the last one, 32 bytes a dispatch (`run` in `mirror_card.cpp`). The old code is right with Proton Experimental's newer DXVK (one run), so the fault is in the build that Proton 11.0 has, the one Steam chooses here |
| since | 0 wrong of 187 million, three runs, Proton 11.0 and Experimental; in the game with `renderer = check` 50,217 frames, town and sea map at 40, 45, 60 and 30 Hz, 0 different |
| time | a town frame 1.0 ms of the card at 1280x1024, scale 1; 3.0 ms at 2048x1152, scale 2 |

**A refresh rate that changes** (Steam's slider) holds the thread that shows pictures for 100 to 250 ms. The mirror took that for a slow card: back to zoom 1 each time, and after eight times within minutes the card would have been remembered as `slow-card`, for good.
Now the time a screen holds is not counted, up to half a second (`fresh` in `mirror.c`, `dp_present_held`): 16 changes in a row, zoom 50 % stays.

## Finer pictures (`pictures = fine`) on this chip
| | before | since the evening of 2026-12-24 |
|---|---|---|
| first sheet, "million pixels a second" | 0.09 at one start, 0.19 at the next, limit 0.1: on or off by luck, because an idle chip runs at 200 MHz | the best of up to four sheets counts: 0.18 |
| zoomed town | fell back to squares after a while: at a low clock the drawing took more than 60 % of a picture's time, "the graphics card is weak" | stays sharp: only pictures that come late count |
| speed at 200 % | 0.2 million pixels in 10 s | 0.5: with nothing late it gets more to do, and the clock rises |
| a new view at 200 % | | ground and houses after 10 to 30 s, awnings and trees after a minute, people after two or more; 60 pictures a second throughout |
| town at 50 % | 8.7 ms a picture, at a limit of 4 W 23 to 27 pictures a second | 5 ms, 60 at 4 W: where nothing is enlarged the plain shader draws |
| APU at 200 % | 4.3 W with squares | 6.4 W in the first half minute of a new view, 5.8 W after a minute |

`renderer = check`, town, scrolling, sea map, zoom and back: 4,233 pictures compared, none different.

## Standing still and going on
| | |
|---|---|
| half an hour | 31 minutes with the default settings, zooming in and out, scrolling, both views, windows: 60 turns throughout, about 1,400 comparisons without a difference, private memory between 150 and 160 MB, address space in use 498 to 507 MB of the 2 GB |
| suspend | 58 s asleep in a running game at zoom 50 %: goes on with picture, zoom, sound and clock; the clock does not jump |

## The buttons
Steam gives this game its layout "Keyboard (WASD) and Mouse", as every old game without a pad, and **sends no gamepad then**: a pad read by XInput alone would never be seen without a visit to Steam's settings. So `mods/gamepad` takes both: the keys of that layout
(only on a Deck: `SteamDeck=1` in the environment), and any XInput pad (`mod.input.gamepad()`), also on Windows. A layout of our own on Steam's workshop would have to be found and chosen by each player, and would not help Windows.

| Deck | Steam sends | the mod makes of it | Xbox pad |
|---|---|---|---|
| right pad, right stick | mouse | pointer | right stick |
| R2, A | left button, Space | click, held as long as the button | right trigger, A |
| L2 | right button | right click | left trigger |
| left stick | W A S D | moves the view (`mods/camera`) | left stick |
| L1, R1 | wheel | zoom, lists | LB, RB |
| press left stick | Shift | short: zoom 100 %; held: the pointer does not snap | left stick; right stick: zoom 100 % |
| X | R | trade window (Space) | X |
| Y | F | sea map (F8) and back to the town, for which the original has no key | Y |
| B | E | closes a window, leaves a menu and the options; from the panel back to the map. Never Esc in the open game: that would open the options. Held on the map: turns the D-pad's meaning round | B |
| Menu | Esc | options, saving | Menu |
| View | Tab | overview (O) | View |
| D-pad, pointer on a map | arrows | up: list of the buttons, down: pause, left and right: speed; with B held (or by the setting) from building to building, from town to town | D-pad |
| D-pad in windows, menus, panel; left stick in windows and menus | arrows, W A S D | from button to button (`mods/gamepad/nav.lua`) | the same |
| left pad | 1 2 3 4 | the trade window's own keys for 1, 5, 50, all | LB, RB while trading; so do L1, R1 |

- The list opens by itself in the first game with a pad, once. In a field for text all keys are letters again: Steam's keyboard (STEAM + X) reaches the fields, tried with letters that are buttons otherwise.
- Films end with any button.
- Tried: on the Deck with a virtual keyboard and mouse that send what Steam sends; the XInput way under wine with a virtual Xbox 360 pad. **Not tried: the real buttons, sticks and pads**, a pad on Windows, a pad with Steam's gamepad layout on the Deck.
- Not reachable without a keyboard: second and further ships by Tab, ship groups (Ctrl + digit), chat.

## Steps and snapping (gamepad 1.1, 2026-12-25)
Both live on `mod.ui.targets` ([ui-targets.md](ui-targets.md), [ui-rows.md](ui-rows.md), [map-targets.md](map-targets.md)). Tried on the Deck with the virtual keyboard and mouse, and with a virtual Xbox pad under wine (`loader/tools/pad.py`).
- A step **moves the pointer**; lighting up, tooltips and clicks are the game's own. Up and down: the next row of the same window, in it what is nearest to the column kept; to the sides what lies ahead; then other windows and the panel.
- A window that the player opens is entered (0.12 s after it is there), at its first button; a building's at the first entry of its menu in the panel, because its window often has only the X. Closing leads back. A letter that comes by itself is not entered: the next A would close it unread.
- Snapping acts on a pointer at rest (70 ms within 1.5 pixels), up to 12 pixels of the game beside a button or 14 beside a thing of the map (strongly: 26, 30), glides 90 ms, gives way to any movement of the hand, and leaves a thing alone until the pointer has been 40 pixels away. Inside a thing it does nothing.
- `SetCursorPos` works inside gamescope; Steam's virtual mouse goes on from there.

## Traps for the next one
- After some minutes without input Steam shows a screensaver of screenshots of other games: a `shot` then shows a game that does not run. Any key ends it.
- `deck awake` presses F24 every two minutes: that ends a film. Off while looking at films.
- An absolute pointer from uinput is ignored by gamescope, and the kernel makes a joystick of it; relative steps of 10 go through one to one. The tool goes to the corner first.
- `gamescopectl screenshot` shows the game's layer only: no pointer, no Steam keyboard. Those: `ffmpeg -f x11grab -draw_mouse 1` on `:1`, or `-window_id` of Steam's window on `:0`.
- A Windows program outside Steam: `proton run` with a `STEAM_COMPAT_DATA_PATH` of its own and `SteamAppId=0`; without the latter nothing starts and nothing is said.

