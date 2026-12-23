# Patrician III: what others made, and what players ask for

Web survey of 2026-12-23. Claims are the authors' or players' own; no binary was downloaded or run.
Evidence: **many** = several independent reports or projects, **few** = two or three, **one** = a single post. `q#N` = `findings/engine-quirks.md`.
Unread: patrizierforum.net (certificate error; the German side is therefore thin) and Steam threads marked ~ (search summaries only).
PCGamingWiki has [no page](https://www.pcgamingwiki.com/wiki/Patrician_III).

## The short of it
The field changed in the last weeks: **three projects with releases this month already do widescreen, windowed mode and dozens of fixes**, all under
MIT or Apache-2.0. Our loader cannot win on "widescreen exists". It can win on: any size including above the 2400x1800 sea map, smooth motion,
one install proven identical to retail with everything off, and fixes backed by a reading of the whole program.

## Existing work

| project | what it does | way in | licence, state, exe |
|---|---|---|---|
| [hutzi Enhanced 2027](https://github.com/hutzi/patrician3-enhanced-2027) ([German P2 Gold](https://github.com/hutzi/patrizier2-gold-enhanced-2027)) | sizes up to 4636 wide, real window, WASD, overview lists, route manager, 3 autosaves, letter filters, many fixes; also **new content** (fifth ship, research, canal, town works), all on by default | `version.dll` + [DDrawCompat](https://github.com/narzoul/DDrawCompat) as `ddraw.dll`; memory only | MIT, v2026.12.37 (12-23); no source seen in the repo; Steam English exe only, German CD in the sister repo |
| [bmx666/patrician-mods](https://github.com/bmx666/patrician-mods) | widescreen up to 4096x2400, 10 languages, WASD, `+`/`-` speed, ship speed in knots, ~60 bug fixes; optional rewrites of `AIM`, `archiver`, `VTO`, `SchnellTransfer`, `mss32`, renderer | `winmm.dll` loader (also swaps `Win32\Mp3dec.asi`); Rust | MIT, v0.5.5 (12-23); P2 GOG, P3 GOG and Steam; Wine, ARM |
| [onethree7/patrician-d3d11](https://github.com/onethree7/patrician-d3d11) | **the `sgl` replacement we planned**: all 180 exports on D3D11, 14 sizes to 2560x1600, interface scale to 2.25x, borderless, Alt+Enter, any frame cap, NVIDIA Image Scaling | replaces `ddraw_Dll.dll` | Apache-2.0, v0.7.3-beta (12-18, pushed 12-23); GOG, Steam, P3Modding |
| [P3Modding/p3-lib](https://github.com/P3Modding/p3-lib), [book](https://p3modding.github.io), [modloader](https://p3modding.github.io/modloader.html) | reversing notes; mods: 1920x1080, all ships on the sea map, all tavern sailors, shipyard and town-hall details, [8 bug fixes](https://p3modding.github.io/bugs.html); tools `aimcli`, `cprcli`, `roucli` | patched copy `Patrician3_modloader.exe` imports `p3_modloader.dll`, which loads `mods\*.dll` | Apache-2.0, release 0.1.15 (2025-03), pushed 2026-06; GOG |
| [Real Events](https://github.com/Xapurri/P3---RealEvents) | production booms and crises, tavern rumours | P3Modding mod | Apache-2.0, 2026-09; GOG |
| [onethree7/patrician3-localization](https://github.com/onethree7/patrician3-localization) | more languages; the game font lacks many accented glyphs | P3Modding mod | Apache-2.0, 2026-12 |
| [P3WideScreen](https://github.com/dsedivec/P3WideScreen) | patches another size into the 1280x1024 slot | Java, edits the exe and writes inis | GPL-3.0, 2014; GOG 2.0.0.5 |
| [Priddles resolution patch](https://github.com/Priddles/patrician3-resolution-patch), [Widescreen Fix](https://www.gamepressure.com/download/patrician-iii-rise-of-the-hanse-widescreen-fix-mod/zf14c70), [GOG thread patches](https://gog.com/forum/patrician_series/patches_and_instructions_for_higher_rez_and_widescreen) | ready patched exes or hex and xdelta recipes per size | exe replaced | licences unstated, 2014-2024; patched exes redistribute game code |
| [p3-autoroute](https://github.com/marco-zanella/p3-autoroute) | route (`.rou`) editor with presets, outside the game | standalone (Godot) | GPL-3.0, 2025-08 |
| [PatrizierKartenEditor](https://github.com/Sqoops/PatrizierKartenEditor) | town layouts (`stadtplatz##.tow`); loose files in `iso\towns\` (q#13); used to stop auto-streets | standalone | unstated, 2017; P2 |
| trainers ([+3](https://www.gamepressure.com/download/patrician-iii-rise-of-the-hanse-3-trainer/z53fe7), [PLITCH](https://www.plitch.com/ro/games/patrician-iii-254945076726202368), [Cheat Happens](https://www.cheathappens.com/7993-PC-Patrician_3_cheats)) | money and similar | memory | old (+3: 2007) |

A map editor ships with the game. Ascaron's last patch is said to be **1.1b beta**, newer than what GOG and Steam sell, which
[crashes on patrol missions](https://patrician3.fandom.com/wiki/Patch_v11b_Beta) (one issue on the D3D11 repo; hutzi fixes a crash of that name).

### Facts from these projects that bear on our design
- `version.dll` **is** loaded by the Steam exe (hutzi ships it), but a Windows compatibility mode on the exe makes Windows use its own instead
  ([hutzi, Install](https://github.com/hutzi/patrician3-enhanced-2027#install)). Old advice tells players to set exactly such a mode. bmx666 uses `winmm.dll`.
- Their names are taken: a folder may already hold their `version.dll`, `winmm.dll`, `ddraw.dll`, `ddraw_Dll.dll` or a patched exe. The loader looks for them and says so (`loader/core/others.c`).
- The exe is 32-bit without the large-address flag: after ~1-2 h the D3D11 renderer ran out of 2 GB (NVIDIA driver heap leak with threaded
  optimisation, plus an unchecked `malloc` in AIM), [issue](https://github.com/onethree7/patrician-d3d11/issues). Run our soak test for hours.
- The Steam engine ignores `TextureCacheSize`; its 16 MB cache causes stutter in towns (hutzi: 29 -> 47 fps with 256 MB). Waiting for vblank cost ~15 % in a siege.
- World drawing is limited by the 2400x1800 sea map and a town map width of 4636.

## Trouble on today's Windows

| complaint | how often | what people do |
|---|---|---|
| black bars, 1280x1024 cap, tiny or blurred on 4K | **many** (the most common) | patchers above; [DxWnd at 4K](https://www.gog.com/forum/patrician_series/the_steps_i_used_to_play_patrician_3_in_4k_in_the_year_2024) |
| "800x600x16" error, [will not start](https://steamcommunity.com/app/33570/discussions/0/1736636051406757277/) | **many** ~ | run P3Setup and accept all modes, `/norescheck`, [disable the second monitor](https://steamcommunity.com/app/33570/discussions/0/1744480967031175312/), compatibility XP, 16-bit colour, run as admin ([guide](https://steamcommunity.com/sharedfiles/filedetails/?id=940094024)) |
| crash at the intro, black screen after it | **many** ~ | [delete or move the intro videos](https://steamcommunity.com/app/33570/discussions/0/360672137537304357/); [CrossOver option](https://www.codeweavers.com/compatibility/crossover/forum/patrician-iii-rise-of-the-hanse) |
| `c0000005` at start or in play | **few** | [DEP exception](https://gog.com/forum/patrician_series/patrician_3_crash_xc0000005_on_start) (helped some, not others); one dump there is in Windows' own DirectDraw shim |
| Alt+Tab: crash, black screen, broken graphics | **many** | [dxwrapper](https://steamah.com/patrician-iii-how-to-fix-alttabbing-issues/), [DxWnd](https://steamcommunity.com/app/33570/discussions/0/135511913388335127), wine virtual desktop, [dgVoodoo on Linux](https://www.protondb.com/app/33570) |
| smeared cursor, blinking menus, garbled scrolling | **few** | [Win98/XP mode, hi-res patch](https://gog.com/forum/patrician_series/patrician_iii_screen_tearing) (q#27) |
| stutter, slow scrolling, freeze on music change (ARM) | **few** | bmx666's renderer and decoders; hutzi's cache |
| keys dead on Windows 10, or after Alt+Tab under Proton | **one** each ~ | [speed keys thread](https://steamcommunity.com/app/33570/discussions/0/2568690416478420309/), [ProtonDB](https://www.protondb.com/app/33570) |
| multiplayer: [time freezes](https://steamcommunity.com/app/33570/discussions/0/864958451750696173/), random time-outs | **few** ~ | autosave off, one CPU core; bmx666's `SchnellTransfer` rewrite (q#131, q#134). The game has its own network DLL, so DirectPlay/IPX recipes do not apply |
| crashes in churches under Proton | **one** | [ProtonDB](https://www.protondb.com/app/33570) |

Nothing found on high-DPI cursor offset or laptop scaling specifically for this game.

## What players find tedious or wish for

| wish | strength | evidence; who did it |
|---|---|---|
| route setup: prices are not on one screen, too much clicking, wants a few-click auto route | **many** (some enjoy it) | ~[what have you been missing](https://steamcommunity.com/app/33570/discussions/0/3356799628308572521/), [p3-autoroute](https://github.com/marco-zanella/p3-autoroute); hutzi: route manager, round-trip time, "fill up to N" |
| many ships and late game become work | **few** | [GOG](https://gog.com/forum/patrician_series/proving_trading_strategy_is_rich_or_dull), [GOG](https://www.gog.com/forum/patrician_series/p3_production_woes_how_do_you_handle_it/page1) |
| cannot pause while planning; speed hard to reach | **few** ~ | [speed thread](https://steamcommunity.com/app/33570/discussions/0/2995423424884406428/); "pause" is only the slowest speed (q#58); bmx666: `+`/`-` |
| captains are rare and must be hunted tavern by tavern | **many** ~ | [where are the captains](https://steamcommunity.com/app/33570/discussions/0/154645427521878204/), [need help](https://steamcommunity.com/app/33570/discussions/0/1743358239849665516/), 2003 reviews; hutzi: one in every tavern |
| repairs after storms and fights; ships leave routes for long | **few** | hutzi: repair at every stop or marked stops; ice cancels routes |
| too many letters and pop-ups | project | hutzi: filters, one letter per day for completions |
| the game hides figures: stocks across offices, housing, workers, production, shipyard state, gun power, cut-off large numbers | **many** (all three projects add some) | hutzi overview and formats; P3Modding details windows; the unused statistics pages (`hidden-things.md`) |
| auto-placed streets and reserved plots | **few** | hutzi switches, map editor trick |
| what the office manager does is unclear | **few** ~ | [managers](https://steamcommunity.com/app/33570/discussions/0/620696933991939310/) |
| more autosave slots | **few** ~ | ~[missing](https://steamcommunity.com/app/33570/discussions/0/3356799628308572521/); [autosave guide](https://steamcommunity.com/sharedfiles/filedetails/?id=1956335034); hutzi: 3 |
| pirates never end (a sunk one is replaced) | **one** ~ | same thread |
| no overview for managing route ships, repeated per-office settings | project | hutzi: AdminCopy, route list |
| hutzi's one [user issue](https://github.com/hutzi/patrician3-enhanced-2027/issues): more speed steps; manual "unload N" cannot exceed the ship's size | **one** | |

### Bugs players or modders name

| bug | q# | fixed by |
|---|---|---|
| patrol mission letter crashes | - | hutzi, open PR in p3-lib |
| artillery slots cannot be hit or wrong side | 128, 129 | P3Modding, hutzi |
| new town gets the wrong businesses; "weekly production" shows one day | 127, 130 | P3Modding, hutzi |
| repelled siege raises beggar mood for good | 126 | P3Modding, hutzi |
| bath-house bribes, council bribe counting | 123-125 | P3Modding (bath house), hutzi |
| uncompressed route files do not load | 132 | P3Modding, hutzi |
| multiplayer locks | 131 | P3Modding |
| money turns negative above 2,147,483,647 | 59 | hutzi |
| tavern shows a random sailor count above 50 | 144 | P3Modding |
| convoy keeps the type of a removed ship (Cologne routes never sail); crash adding up cargo below one barrel; double convoy speed after battle | - | hutzi, bmx666 |
| music plays on after a change, stuck building sounds, event and captain freezes, leftover-memory crashes on the sea map | - (q#121 is kin) | bmx666's [list](https://github.com/bmx666/patrician-mods#fixed-known-bugs): check each against our C |

## Comfort that later and similar games added

| game | praised or advertised comfort |
|---|---|
| Patrician IV | agents and automated routes, trainers instead of captain hunting; [review](https://pcgamer.com/patrician-iv-review) still misses an all-routes overview |
| Port Royale 3 / 4 | route tools [liked](https://www.gamewatcher.com/port-royale-3/review), route setup [still tedious](https://primagames.com/gaming/port-royale-4-review); patches added a [condensed trade window](https://blog.kalypsomedia.com/en/?p=702) |
| Anno History Collection | [4K, interface size choice, wheel zoom](https://anno-union.com/devblog-anno-1602-history-edition/), drag to build houses, [all optional](https://www.gamestar.de/artikel/anno-history-collection-verbesserungen,3359045.html) |
| OpenTTD ([JGRPP](https://emperorjake.github.io/JPplusWiki/Game-Tutorials/Recommended-Settings)) | building while paused, every change a setting, reversible order lists |

Feature lists and reviews, not measured player praise: **weak** evidence.

## What would help most

**Picture and technical**
1. Alt+Tab-safe borderless window on any monitor, starting with no setup: removes the biggest cluster (start errors, Alt+Tab, bars).
2. Start cleanly by ourselves: no compatibility mode, P3Setup or `/norescheck`; skippable intro that cannot crash. It is where players give up.
3. Sharp interface scaling on 1440p and 4K, and sizes above the sea map (zoom it): others stop at 2560x1600 or show tiny text.
4. Hours-long stability: large texture cache, address-space watch, crash log: others met stutter and out-of-memory.
5. Smooth motion at the screen's rate: nobody found does it (others only lift the frame cap).

**Interface**
1. Real pause with orders allowed, plus speed keys and more steps: cheap, asked, only half done elsewhere.
2. One overview of offices, stocks, businesses, routes, with prices while editing a route: the most repeated complaint.
3. Letter filters and bundling, autosave slots: small, daily annoyances.
4. Readable numbers and hidden figures (gun power, ship speed, round-trip time, statistics pages): everyone who modded added some.
5. Wheel zoom, edge and WASD scrolling: expected of a remaster.

**Gameplay fixes**
1. Crashes and freezes first (patrol letter, cargo sum, captain retire, long-session ones): safe to have on.
2. Routes that silently stop working (stale convoy type, ice cancelling, repairs): they waste hours unnoticed.
3. The verified rule bugs (q#123-132, q#59) as single switches: others ship them, so their absence would show.
4. Multiplayer network and lock bugs: real, but few players.
5. New content (ships, canal, research): hutzi does it; leave it to mods.
