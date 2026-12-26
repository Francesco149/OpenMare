# Tests of the mod host

**Without the game**: `nix develop --command python3 loader/tests/run.py` (under wine, about a minute; `--keep` prints the log). `host_test.c` stands for the game; `mods/checks` calls everything a mod can call and
compares the records with `kb/layout.tsv`; the other mods are the bad ones: syntax error, error in every frame, loop without an end, wrong manifest, missing dependency, hooks on nonsense. `native.c` is a mod in C.

**In the game**: `game/in-game` hooks functions of the start and the main menu.
```
make -C loader examples
python3 loader/tools/ml.py start gog --ini 'dev.server=on' --mods 'loader/tests/game/* loader/examples/almanac build/loader/native-hello loader/tests/mods/syntax loader/tests/mods/every-frame loader/tests/mods/nonsense'
python3 loader/tools/ml.py log
```
The log must have: `default 7 argument 1234 result 14` (a typed hook changes an argument, another the result), `coroutine 10` (a coroutine that sleeps between calls across that hook), `same result true`
(an entry hook, a typed hook and a hook on the call, all on `frame_limiter`), the three bad mods named, and after Exit in the main menu `the game ends, code 0`.
**The fixes** (`mods/fixes`): `fixes/run.py`, each without and with it in a running game (how to start one: its help); `fixes/check_code.py [Patrician3.exe]` the bytes, without a game.
**Network games**: `network.py` plays a host and a guest and compares the two saves (its help; `docs/findings/network-with-loader.md`).

Safe start: `ml.py start` three times within 5 seconds each; the third shows the question.

**What can be clicked**: `targets.py look NAME` draws on a picture of the running game every rectangle that `host/lua/rows.lua` and the buttons report; `targets.py click r0 NAME` clicks the first that is no button and looks again. Which windows have been looked at: [`ui-rows.md`](../../docs/findings/ui-rows.md).

**Zoom and windows**: `zoom.py` under wine, `zoom.py --card` on the Windows machine: the overview (a mod) and the list of ships (the game) are opened and closed while the zoom begins, glides and ends, in the town and on the sea map, also two things in one turn, the other view,
the options in between and the mouse at the edge (`zoom_windows.lua`), with every picture of the card at zoom 1 compared with the CPU's. Exit 1 = a difference, named with its step, or a step that did not do what it should.

**What can be clicked** (`mod.game.places`): `places.py town|sea|battle [--zoom 50] [--click]` marks the points on a picture of the running game, moves the real mouse to each and compares what the game finds there.

**Trade routes** (`mods/routes`): `routes/run.py same sail save off fleet look`, each in a game of its own: a route built in the original's panel and in ours, byte by byte; two rounds sailed; loaded without mods. `routes/net.py`: a network game with it.

**For hours**: `soak.py --hours 1 [--edition steam]` under wine, `soak.py --card ..` on the Windows machine with its graphics card, never shown: there the game plays itself (`soak_card.lua`) at one second a day, zooms, scrolls, opens windows, goes to
the sea map and through the options (another size of the screen each time). `--sizes`: nearly only that, while the card has no time for the finer pictures (`[dev] busy-card = N`: in N of 16 pictures); it brought the crash of 0.1.0 (2026-12-26) within 25 seconds. A line a minute in `$OM_LOADER_WORK/soak-card-EDITION.tsv`; exit 1 if it is gone, stands still or releases a text twice.

**The pad**: `monkey.py --minutes 15` presses the Deck's buttons at random in a running game and watches the log; by hand, `loader/tools/pad.py` makes a virtual Xbox pad.
