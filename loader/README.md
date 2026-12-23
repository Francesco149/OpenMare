# The mod loader: Patrician III on a modern machine

`winmm.dll`, dropped into the folder of the player's own `Patrician3.exe`. The game starts as always (GOG, Steam, a shortcut); the picture, the window, the mouse and
the comfort are ours. Deleting `winmm.dll` and the folder `openmare\` removes it. No file of the game is changed, and the saves stay the original's.

State: the way in and the mod host work for both editions (2026-12-23); the picture is being built. Plan and order of work: [`docs/plans/mod-loader.md`](../docs/plans/mod-loader.md).

## Rules
1. **Off means original.** With every feature switched off the game plays as without the loader: same random numbers, same saves, same picture. The recorded games prove it.
2. **Only hand-written code** goes into the DLL, plus permissive libraries (`third_party/`). Never the generated C of the port, never a byte of the game.
3. **The game's state belongs to the game's thread**, between two frames (`frame.c`). Other threads get copies.
4. **A bug fix is a switch** with the number of its quirk ([`engine-quirks.md`](../docs/findings/engine-quirks.md)), and says what it changes. Saves stay readable by the original in every case.
5. **A bad mod does not take the game down**: its errors are caught, it is switched off, the log names it.

## How it hangs together
```
winmm.dll ── the game imports it, and Windows looks in the game's folder first
 ├─ core/     pace.c  turns per second ([display] fps = 50 | 60 .. 360 | auto); findings/frame-rate.md
 │            winmm.c  passes the 193 real functions on        loader.c  start-up at the game's first GetCommandLineA (Steam's wrapper has
 │            edition.c  which build; Steam's = GOG's            decrypted the code by then, and nothing of the game has run)
 │            imports.c hook.c  import tables, function hooks   frame.c  the place between two frames     log.c crash.c settings.c
 ├─ display/  the renderer library (ddraw_Dll.dll, "SGL") keeps drawing on the CPU, as in 2003, but the DirectDraw below it is ours: plain memory.
 │            Finished pictures go to a Direct3D 11 swap chain on a thread of its own: borderless, any size, Alt+Tab, sharp scaling, no wrapper
 ├─ host/     the mods: Lua (LuaJIT without the JIT, with the FFI) and native DLLs, the `mod.*` API of the sibling loaders ([docs/mods.md](docs/mods.md)).  host.c start,
 │            frames, errors   lua/api.lua the `mod` table, mod.toml, order   hooks.c callsite.c   mem.c   sym.c names of kb/   fs.c   native.c   dev.c console
 ├─ ui/       pages of settings in the game's own options screen (button "Enhancements"), made of copies of its buttons and sliders; how to add one: ui/ui.h
 └─ ../mods/  what is built with it: each a folder with `mod.toml` and `init.lua`
```

**Why the original renderer stays.** It is exact, fast enough at 1080p, and everything that reads pixels back (the water, screenshots) keeps working. A GPU renderer is a second
listener on the same stream of blits: at scale 1 its picture must equal the CPU's, which is a test for every frame of the 123 recorded games; at scale 2 and more it can draw better pictures
of the same sprites. Until it exists, and wherever it fails, the CPU picture is there.

**One build of the game.** Both editions are the same program ([`editions.md`](../docs/findings/editions.md)), so every address in here is one of `kb/`, written as a number. On an unknown build the loader
stays out of the way and says so in the log.

**Hosts.** `OpenMareAttach` (ordinal 1000) starts the loader in a process that has the game's code at its addresses: `tools/rhost` for the recorded games, later `openmare-standalone.exe`.

## Files of the player
| file | what |
|---|---|
| `openmare\openmare.log`, `openmare.previous.log` | one start each; no names of folders or people in it |
| `openmare\settings.ini` | `[section]`, `key = value`; the options screens write it, remarks in it survive |
| `openmare\mods\NAME\` | a mod; what it writes is in `openmare\data\NAME\` |
| `openmare\start.state` | only there while a start with mods has not come to its end; after two such starts the next one asks |

If the folder cannot be written, all of it goes to `%LOCALAPPDATA%\OpenMare\`. The environment variable `OPENMARE_OFF` makes the DLL a plain `winmm.dll`.

Parts: [the display](docs/display.md) (picture, window, mouse, films, their settings).

## Working on it
```
nix develop --command make -C loader          # build/loader/winmm.dll; python3 loader/tools/ml.py build does the same
python3 loader/tools/ml.py start gog          # or steam: a copy of the game, under wine, on a hidden display, muted
python3 loader/tools/ml.py do 'wait 5; shot menu; click 400 300'
python3 loader/tools/ml.py start gog --ini 'dev.server=on' --mods 'loader/examples/almanac'
python3 loader/tools/ml.py lua 'mod.sym.get("g_frame_count")'
python3 loader/tools/ml.py log                # stop when done
nix develop --command python3 loader/tests/run.py      # the mod host without the game (tests/README.md)
python3 loader/tests/off.py                            # rule 1: the recorded games with the loader inside, against pure retail
```
`off.py` (on bunker, `--target wine` here; `--cases`, `--only RE`) runs every recorded game pure and with `winmm.dll` attached in rhost, and compares. (a) nothing switched on: status, random numbers,
state, every picture and every file written are equal (a state hash that alone differs passes only if the end dumps differ in nothing but addresses of the host's memory). (b) with the example mods: the same, and the mods ran in every turn. (c) with the settings pages (`[dev] host-ui = on`): random numbers equal;
saves equal but for the heap addresses the game writes into them (the pages' buttons are objects on the game's heap, so later objects lie elsewhere); pictures equal but for "OpenMare x.y" and the two
buttons. (d) ten games at 200 turns a second end without a crash, with the files they write without the loader at that pace. A new feature of the loader that is on by default belongs in here. **What it does not cover:** the way in (`DllMain`, the Steam
edition, the forwarded `winmm` functions), the display, mouse and window parts and the real clock, which a host does not use.
From the siblings (`sotes-mod-loader`, `recettear-mod-loader`, ours, MIT): MinHook, the mod host and its API, the launcher later. Written anew: the way in, the picture, the settings.
