# Plan: exercise every part of Patrician III

What to play next in retail `Patrician3.exe` so that the recorded games reach code and features they have not. The
runs are played through the `rd` driver (`tools/drive/`), one task file per run in `tools/drive/tasks/`; what is
covered is in [the coverage matrix](../game/coverage-matrix.md). The corpus holds 123 recorded games and reaches about
83 % of the engine's code bytes ([STATUS.md](../STATUS.md)); part of the rest is dead in the shipped game.

## Rules for every run

- One run per task: `DRIVER.md`, `PLAYBOOK.md`, the task. Save in the game, then `rd endsave` last.
- A **long game** is a chain of legs: each leg is one scenario started from the previous leg's save, 1 to 3 game years.
  Wait with `rd wait`; end a leg early rather than replaying years.
- A sweep files what it reached even if some items failed, and reports each failure with its reason.
- Acceptance: `rd check` and `rd verify`, then `rd file`, `det`, `rhost.py coverage NAME --target bunker` against the
  task's "Should newly reach" list, then the matrix rows.
- `save:SHA` in a task names a save in the local save store, which is not part of the repository.

## Done

The sweeps (town windows, menus, ships and map, multiplayer hot seat, an interface and fighting round) and the first
legs of the long games: mayor at war (siege: sortie, surrender, buy freedom, re-election), builder tycoon (three legs:
most production types, barns, routes), pirate (town raids won and lost, boarding, jail), and wins of The Fire and Poor
Harvest.

## Open runs

### Long games
| line | next legs |
|---|---|
| Builder | fishery (fish, whaling), hospital and chapel (need the first wall), hulk, 3 / 6 / 9 bonus; then a mature Hanse: fires, plagues, famines, AI bankruptcies |
| Mayor and Alderman | walls to the next size, port cannon, monument (second term), coffers in the red, the kind 4 mission (prosperity), a failed town founding, every Hanse Day measure |
| Pirate | hired pirate caught, blockade broken with a pirate fleet, port battles, white flag both ways |

### Campaigns, each to victory (and one loss on purpose)
| task | legs | note |
|---|---|---|
| `flying-trader` | 2 more | to the confiscation; Stettin to 3,500 and the ghost ship; mayor of Bremen |
| `advancement` | 3 | Trader to Patrician in four years |
| `black-death-win` | 1 | food into every plague town, hospitals and chapels |
| `rise` | 2 | Rostock, then double the Hanse in 15 months |
| `reorganisation` | 1 | 3 million company value: long loans count in full; players report it unwinnable, so check the test |

### Goal games
Lord Mayor won (another home town), Alderman lost on a short limit, balance of wealth, Hanse population: each ends in
the goal check `sched_run_game_goal@0x4e4a44`.

### Sweeps
1. Tavern side rooms over months: treasure map, bounty, transport, patrol (save first), storage rental.
2. New game: each difficulty detail and objective.
3. Events: a famine provoked, debts unpaid until goods are seized, bankruptcy.
4. Auctions and captains: bid as a buyer, join a rival's public convoy, change a waiting convoy's destination, captain
   demands.
5. Multiplayer: a year with two humans, both in one auction and one election.

## Tool gaps

Replayable LAN multiplayer (two processes); a custom map from `Mapeditor.exe` on the game disk.
