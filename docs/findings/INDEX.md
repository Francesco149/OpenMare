# Findings index

What is known about the original engine, one file per subject. Each states what the code does, with addresses, and how that was established. Functions are written
`name@0xADDRESS`: the name is ours ([`../../kb/names.tsv`](../../kb/names.tsv)), the address is that of the English GOG build. The renderer `ddraw_Dll.dll` is linked at 0x5000000.
Which source file an address belongs to: [`../../kb/modules.tsv`](../../kb/modules.tsv). Records and their fields: [`../../kb/types.h`](../../kb/types.h).

Elsewhere: the project's state is in [`../STATUS.md`](../STATUS.md), how the port is made in [`../plans/mass-port.md`](../plans/mass-port.md), the rules of the game in
[`../reference/game-guide.md`](../reference/game-guide.md). Older and longer versions of these files: git tag `docs-before-audit-2026-12-23`.

## Start-up, screens and drawing

| file | covers |
|---|---|
| [frame-rate.md](frame-rate.md) | What happens when the main loop makes more than 50 turns a second: what counts turns instead of time, what still moves in steps, how the loader's `pace.c` deals with both |
| [winmain-and-bootstrap.md](winmain-and-bootstrap.md) | Entry chain, InitInstance, frame limiter, the screen list and one frame, C2DAnimation, title screen, texture cache, Miles setup |
| [main-menu.md](main-menu.md) | Title screen: draw, hit-test mask, 500 ms gold fade, click dispatch, network menu, view classes and vtable slots, the frame loop |
| [options-screen.md](options-screen.md) | Options screen: always 800x600, its children and their offsets, fonts and places, what runs when it opens, OK, Cancel, Esc |
| [subscreen-newgame.md](subscreen-newgame.md) | New-game "Game settings" screen: controller, backdrops, text layout |
| [input-trace.md](input-trace.md) | Input path: message map, mouse globals, renderer window hooks, the IME-window trap |
| [ingame-ui-frame.md](ingame-ui-frame.md) | In-game HUD: INI layout, chrome, panel widgets, tool buttons, CAnimButton, top-bar texts |
| [ingame-minimap.md](ingame-minimap.md) | Minimap: build, colours, ground picture .aim, view box, ships, frame |
| [ingame-sim-objects.md](ingame-sim-objects.md) | Town view objects: building tiles vs creatures, drawing, shadows, creature types, placement, .lcr format |
| [ui-map.md](ui-map.md) | What is where on screen: click coordinates of every screen and dialog, keys, sea-map geometry (measured in the original) |
| [ui-targets.md](ui-targets.md) | What can be clicked at a moment: the children of the active screen, windows, scroll bars; what the gamepad's steps and the snapping pointer use |
| [steam-deck.md](steam-deck.md) | The loader on a Steam Deck: the way in under Proton, picture, refresh rates, power, buttons, what was measured and what is open |

## Renderer DLLs

| file | covers |
|---|---|
| [screen-modes.md](screen-modes.md) | How a resolution becomes a layout; the patches for any W x H, what breaks, limits |
| [town-scrolling.md](town-scrolling.md) | Where the town's view stands: cell, origin, the rest between them; every function that reads them and whether it must know that the view can stand between two cells |
| [map-targets.md](map-targets.md) | How the game decides what a click in the town, in a battle and on the sea map means: hit tests, types of buildings, ships, dots and labels |
| [parchment-windows.md](parchment-windows.md) | The game's own windows: class, life, parts to copy |
| [ui-rows.md](ui-rows.md) | Every place in a window that takes a click without being a button: rows, dots, sliders, fields; which class, where its rectangles are kept, what does nothing |
| [overview-data.md](overview-data.md) | What a player may look up about offices, ships and towns, and how each figure is worked out |
| [route-window.md](route-window.md) | Automatic trade routes: what each order and mark of a stop means, the six commands and their traps, how long a round takes, why a hold clogs |
| [letters.md](letters.md) | Letters and the windows with films: their kinds, the game's own settings for them, what stops the game and the fast forward, which letters matter |
| [statistics-pages.md](statistics-pages.md) | The statistics menu: how its tabs find their pages, the nine pages without a button, when one of them would crash |
| [sgl-renderer.md](sgl-renderer.md) | How the exe uses the SGL: import table, bring-up, per-frame path, screenshot, bitmap calls, blend modes, fonts |
| [ddraw-dll.md](ddraw-dll.md) | Inside `ddraw_Dll.dll`: globals, surface classes, sgl_InitScreen and activate, clipping, ClearBuffer, present |
| [sgl-census.md](sgl-census.md) | What the game draws, counted in 20 recorded games: calls and pixels a frame, entries, who touches pixels around them, the order of a picture, the town's view between two cells |
| [larger-pictures.md](larger-pictures.md) | Enlarging the game's pictures on the player's card: methods compared, joins between tiles and pieces, cost, what to build |
| [sgl-asseg.md](sgl-asseg.md) | The SGL's and AIM's hand-written blitters: every entry, which one a blit takes, which are in C |
| [editions.md](editions.md) | GOG's and Steam's files compared byte for byte: the same program, eleven patched bytes, all addresses valid for both |
| [gog-ddraw-wrapper.md](gog-ddraw-wrapper.md) | GOG's `ddraw.dll` wrapper: dxcfg.ini, window takeover, the window layer retail relies on (mouse mapping) |

## Simulation

| file | covers |
|---|---|
| [economy-records.md](economy-records.md) | Town, merchant, office, building and scheduler records; accessors; rules and formulas of trade, reputation, elections, Alderman, Hanse Days, loans, Prince, production, population |
| [game-world-tick.md](game-world-tick.md) | Real time to ticks, what each tick runs and in which order, the scheduler type table, calendar, clocks and RNG |
| [ships-convoys.md](ships-convoys.md) | SHIPS object: ship, convoy and person records, the per-tick state machine, movement, storms, convoys, pirates and battles, shipyard, automatic routes, Mediterranean expeditions |
| [trade-window.md](trade-window.md) | Keys in the game, opening the trade window, the trade and transfer operations and handlers, price formula, goods table, reputation booked per trade |
| [weather-season.md](weather-season.md) | Harbour ice, port closure, town rotation, storms, the weather generator (quirks #74..#76) |
| [engine-actions.md](engine-actions.md) | Operations: the 0x14-byte record, submit / drain / dispatch, code ranges, the trade handlers |
| [multiplayer.md](multiplayer.md) | Network transport, two sessions on one machine, hot seat, player offers, company shares and their dividend |
| [network-with-loader.md](network-with-loader.md) | Network games with the mod loader: how to set two up on one machine, what differs between two computers' saves, the game's own out-of-step check |

## Files and formats

| file | covers |
|---|---|
| [cpr-archives.md](cpr-archives.md) | CPR archive layout and what each extension holds |
| [save-load.md](save-load.md) | Binary world data (`.town`, `.spawn`, `.nodes`, `.tow`, navigation, `.let`) and the town view: loading, camera, terrain drawing, tile blit |
| [save-game-format.md](save-game-format.md) | `.pat` / `.pst`: loader, writer, LZSS codec and compressor, block layout, versions |

## Checking the port against the original

| file | covers |
|---|---|
| [in-process-retail-host.md](in-process-retail-host.md) | rhost: how retail runs hidden and deterministic in our process (module slots, display, determinism, saves, input, hook rules) |
| [standalone-list.md](standalone-list.md) | The sealed run: every retail code section is INT3; what is kept and why; static libraries |
| [x87-float-semantics.md](x87-float-semantics.md) | Retail control word 0x027F and spill widths; compiler flags of the generated C; rules for hand-written float code |
| [exceptions.md](exceptions.md) | Who throws and catches in the exe and DLLs, how the port does it, damaged saves and a full disk |

## Oddities

| file | covers |
|---|---|
| [engine-quirks.md](engine-quirks.md) | The numbered list of mistakes and oddities of the original. The port reproduces them; commits and code cite the numbers |
| [fixes.md](fixes.md) | Which of those mistakes `mods/fixes` repairs, how, and what is left. |
| [hidden-things.md](hidden-things.md) | Cut content, leftovers and undocumented rules, each with its proof: the debug window, unused pages, pictures and scripts, how elections, dowries, pirates and the Prince really work |

## Community references

- [P3Modding wiki](https://p3modding.github.io/): file formats, routes, the scheduled-task bytecode, town and sea-battle sums, known bugs and patches.
- [P3Modding/p3-lib](https://github.com/P3Modding/p3-lib): mod loader, archive tool, engine addresses and record offsets. Starting points: check before use, never copy.

A new file gets a row here. A surprise goes into `engine-quirks.md`, a fact about one function into its line in `kb/names.tsv`.
