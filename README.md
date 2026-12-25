# OpenMare

**Patrician III: Rise of the Hanse** (Ascaron, 2003) on a new engine. The game's own program and its five libraries, translated from machine code to C and
compared with the original function by function. You bring your copy of the game; none of its code runs.

**[Web page: status, films, bugs of the original, hidden things](https://francesco149.github.io/OpenMare/)**

[![A town in the port](https://francesco149.github.io/OpenMare/media/readme.jpg)](https://francesco149.github.io/OpenMare/play.html)

## The original on a modern PC: the mod loader

A second program from the same knowledge, for playing the original today: one DLL and a folder that go next to your `Patrician3.exe` (GOG or Steam, English). No file of the game is changed;
deleting the two removes it. **Released:** [download the latest release](https://github.com/Francesco149/OpenMare/releases/latest), and see
[what it does](https://francesco149.github.io/OpenMare/modern.html). Built from source: [how](loader/README.md#working-on-it).

- **Picture:** Direct3D 11 instead of the DirectDraw of 2003. Borderless or in a window, Alt+Tab, widescreen and sizes up to 2684 x 1842 with the frame rebuilt for them, sharp letters on large monitors, the mouse wheel zooms the town and the sea map, as many
  pictures a second as your monitor shows (the original: 50).
- **Comfort:** a pause in which you can still give orders, 14 speeds, W A S D and the middle mouse button, autosaves in turn, one window with all offices, goods, ships, routes and
  towns, trade routes on one page, gamepad and Steam Deck support, news that no longer stops the game, and nine finished statistics pages that no button of the original opens.
- **Mistakes of the original** as 39 single switches ([list](docs/findings/fixes.md)). On are those that crash, hang or show wrong figures; off are those that would change the rules.
- **Mods** in Lua or C, with the names of [`kb/`](kb/README.md) for the whole engine ([manual](loader/docs/mods.md)). Settings of all mods are pages in the game's own options.

Everything can be switched off, and saves stay readable by the original. State and plan: [mod-loader.md](docs/plans/mod-loader.md).

## Status

`openmare-standalone.exe` plays the game: videos, menus, trade, voyages, sea battles, politics, saving and loading, network games. It reads the original
`Patrician3.exe` for tables, texts and pictures only; where its code would be in memory there are stop instructions and jumps into ours, and the program
checks that at every start ([how](docs/standalone.md)). The aim is the same game with the same bugs, so the numbers below are about sameness:

<!-- STATUS:BEGIN (tools/gen_port_ledger.py writes this table) -->
| | |
|---|---|
| engine functions translated to C | 7,224 of 7,232 (99.9 % of the code) |
| run beside the original on the same data in recorded games, always equal | 4,632 of 7,232 (81.6 % of the code); 0 differ |
| equal to the original's machine code in an emulator, on made-up data | 7,209 of 7,222 |
| recorded games used as tests: same frames, random numbers and pixels as the original | 123 |
| functions with a name and an explanation in `kb/` | 5,879 of 7,232 (90.6 % of the code) |
<!-- STATUS:END -->

**Not done yet**

- **Many hours of play by many people.** The first session on Windows 11 found nothing wrong; before that it ran under wine, for half an hour beside the original and in network games against it. A whole campaign has not been played by hand.
- **There is no download.** The C is generated from *your* copy of the game, and it is not published. Building it takes the English GOG version, IDA Pro with its x86
  decompiler, a Windows machine for IDA and a Linux one for the rest ([steps](docs/plans/mass-port.md#commands)). The steps have not been tried on a fresh machine by anybody else.
- **One edition only:** GOG, English. The C still uses the original's addresses, so it is a 32-bit Windows program. 64-bit and Linux versions are later work.
- **The code is readable in places.** Most functions have a name and a line of explanation; the bodies are still generated C.

Details: [STATUS.md](docs/STATUS.md) (all numbers), [FRONT.md](docs/FRONT.md) (what comes next), [PROGRESS.md](docs/PROGRESS.md) (the log since May 2026).

## How it works

1. **Machine code to C.** IDA's decompiler gives a syntax tree for each function. [`tools/port/emit.py`](tools/port/emit.py) turns the trees into C that keeps
   the original's types, stack layout, calling conventions and floating point rounding, so each function can stand in for the original at the same address.
2. **C to readable C.** [`kb/`](kb/README.md) holds names, records, comments and file borders, all written for this project. The generator applies them: to document the engine, edit
   `kb/` and generate again.
3. **The original as a test bench.** [`tools/rhost`](tools/rhost/README.md) runs the original inside our own process, hidden, with its own clock, memory and input, so that two runs end
   in the same state. Each C function runs *beside* the original (memory and results are compared) and *instead* of it (a whole game must end with the same frame count, random numbers and
   pixels). An [emulator](tools/port/README.md) compares what no game reaches.
4. **Games as tests.** A test is a recording of clicks and keys. AI agents played nearly all of them through a [command line driver](tools/drive/README.md): they have been
   mayors, pirates and bankrupts, chosen by which code nobody had run yet. The [coverage matrix](docs/game/coverage-matrix.md) says what is still untried.

## What else is here

- [**Quirks of the engine**](docs/findings/engine-quirks.md): the numbered list of the original's mistakes and oddities, checked in the machine code. The port repeats them.
- [**Findings**](docs/findings/INDEX.md): how the engine works. Economy, ships, scheduler, weather, elections, saves, archives, the renderer, with addresses.
- [**Game guide**](docs/reference/game-guide.md): the rules as the code has them, where they differ from the manual.

```
kb/            names, types, comments: the knowledge about the engine
src/p3/        run-time header and the hand-written functions of the port (the generated C goes here, not into git)
src/*.c        an earlier port by hand: superseded, kept as a reference
tools/ida/     export from IDA           tools/port/     trees to C, emulator, evidence
tools/rhost/   the test bench            tools/product/  the standalone program
tools/drive/   playing by command        tools/site/     the web page
loader/        the mod loader             mods/           its mods
tests/         recorded games, unit tests of the earlier port
docs/          findings, game guide, status; docs/archive/ is history
```

`tools/frida*`, `tools/ghidra*`, `tools/analyze`, `tools/trace_studio*` belong to earlier methods and are not used any more ([list](docs/archive/retired-tools.md)).

## Rules of the project

Nothing of the game is in this repository: no files, no pictures, no decompiled code, no savegames. Please keep it that way in issues and pull requests. This is a project for preservation
and learning, not connected with the owners of Patrician III. If you like the game, [buy it](https://www.gog.com/en/game/patrician_3).

Found a difference from the original? Open an issue with the savegame's description, what you did, and `openmare-standalone\openmare.log`.

## Thanks

To the [P3Modding wiki](https://p3modding.github.io/) and [p3-lib](https://github.com/P3Modding/p3-lib): file formats, the scheduler's records, town and sea-battle sums, known bugs, engine addresses.
They were there years earlier and gave this project its first map. We check against their findings and copy no code.

## License

MIT, see [`LICENSE`](LICENSE). It covers OpenMare's own code and texts, not the game.
