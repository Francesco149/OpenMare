# Plan: exercise every part of Patrician III

State 2026-12-22: 94 short probes; the corpus reaches 4,399 of 5,971 engine functions (84.7 % of code bytes). About 120 KB
of the 359 KB unreached is dead in the shipped game (coverage-matrix.md, last section), so the live target is ~240 KB.
Matrix: `docs/game/coverage-matrix.md`. Tasks: `tools/drive/tasks/`.

## Rules for every run

- One run per task, `DRIVER.md` + `PLAYBOOK.md` + the task. Save IN GAME, then `rd endsave` last.
- A **long game** is a chain of legs: each leg is one scenario from the previous leg's `save:SHA`, 1-3 game years.
  Long waits with `rd wait`; keep movies short by ending a leg early rather than replaying years.
- A sweep files what it reached even if some items failed; each failed item is reported with the reason.
- Acceptance (orchestrator): `rd check` + `rd verify`, then `rd file`, `det`, and
  `rhost.py coverage NAME --target bunker` against the task's "Should newly reach" list; update the matrix rows.
- Run at most as many drivers as the hosts admit; bunker is the first choice for batches while its ssh is open.

## Ranking

Unreached live bytes the run is likely to reach (estimates from `coverage_modules.tsv` and the unreached functions'
callers; not measured).

| # | task | kind | est. KB | risk |
|---|---|---|---|---|
| 1 | `sweep-multiplayer` | sweep | 35-55 | hot seat may not work headless (sockets): a tool job then |
| 2 | `war-mayor` | long, leg W1 | 20-30 | a siege of Lübeck has to be provoked |
| 3 | `sweep-town-windows` | sweep | 20-28 | low |
| 4 | `sweep-menus` | sweep | 14-20 | a resolution change may break the headless device |
| 5 | `pirate-line` | long, leg P1 | 12-18 | battles lost; trials |
| 6 | `builder-tycoon` | long, leg T1 | 10-16 | low |
| 7 | `sweep-ships-map` | sweep | 9-13 | low |
| 8 | `flying-trader` | long, leg F1 | 6-12 (mission script arms, not visible as functions) | story timing |

## (a) Long games

### W — the mayor at war (from `save:1126afef9bfb`, Lübeck, Lord Mayor, Mar 1347)
- **W1** (`war-mayor`): Lübeck besieged while we are mayor; all three war options; defences, troops, outrigger. To 1350.
- **W2**: after the war: walls to the next size, every tower type, pitch shoot, monument (second term), coffers into the
  red and back; Alderman again (`+0x37`), the missions left (kind 4 prosperity; a failed founding). 1350-1353.
- **W3**: Alderman years: every Hanse Day measure against every event kind that appears; the Prince's loan of goods;
  end of the game as far as it goes (1360+).
- Good player: keeps the home market supplied (favour pump before each January election), coffers positive, weapons
  stocked in the mayor's office, a Prince present before a siege he does not want.

### T — the builder tycoon (from `save:a6ddc058987c`, Oct 1347, ~626k, barns Cologne-Bremen)
- **T1** (`builder-tycoon`): all 17 production types and all municipal buildings across 5+ towns; barns; offices,
  managers, warehouses, routes with file save / load. To 1350.
- **T2**: hulks (the yard levels with orders), 20+ ships in route convoys, houses and rent levels, 3 / 6 / 9 bonus,
  auctions of AI property, the AI merchants' reactions (types 11, 45). 1350-1353.
- **T3**: a matured Hanse: fires, plagues, famines in big towns, AI bankruptcies, population high. 1353-1357.
- Good player: hub and transport routes (guide §9), inputs locked in the manager's stock, houses at 90 % fill, loans at
  low interest.

### P — pirate and warlord (from `save:91d506b30781` `hideout2`, Oct 1349, ~820k, a veteran convoy, `+0x37` 5)
- **P1** (`pirate-line`): every battle control; AI merchants plundered and captured; a town raided for its coffers;
  jail; white flag. 1349-1351.
- **P2**: underworld reputation, hired pirates over the whole Hanse, burglaries, blockade broken with a pirate fleet,
  port battles, getting caught with outlaws. 1351-1354.
- Good player: attacks out of sight (rivers), keeps a clean trading fleet, bribes two judges before each trial.

### Campaigns — each to its victory (and one loss on purpose)
| task (to write when its turn comes) | legs | note |
|---|---|---|
| `flying-trader` (written: F1) | 3 | F1 to the confiscation, F2 Stettin to 3,500 and the ghost ship, F3 mayor of Bremen |
| `advancement-1..3` | 3 | Trader, Merchant, Travelling merchant, Councillor, Patrician / Mayor; four years |
| `fire-win` | 1 | rebuild the population in 6 months (`save:d5ccb360e8f2`, `fire0`) |
| `black-death-win` | 1 | food into every plagued town, hospitals / chapels (4 months) |
| `poor-harvest` (won: rd-poor-harvest) | 1 | fish and meat to every town, ration grain and beer; to March |
| `rise-1..2` | 2 | Rostock, then double the Hanse in 15 months |
| `reorganisation` | 1 | 3 million company value: long loans count in full (guide); reported bugged, so verify the check |

### Goal games
`goal-mayor` (Patrician difficulty, another home town, start 1355, objective Lord Mayor: won), `goal-alderman-lost` (a
short limit, lost), `goal-wealth`, `goal-population`: each ends in `ui_game_over` and the goal checker `0x4e4a44`.

### M — multiplayer
After `sweep-multiplayer` proves hot seat: a two-human game of a year with offers, shares, both players in one auction
and one election; save / load. LAN (two processes over TCP, the `/server`, `/ip` flags) needs rhost support: tool job.

## (b) Sweeps (order)

1. `sweep-multiplayer` 2. `sweep-town-windows` 3. `sweep-menus` 4. `sweep-ships-map`. Then, to write:
5. `sweep-tavern-sideroom`: tour taverns over months: treasure map, bounty, escort, transport, patrol (save first),
   storage rental, burglary bought.
6. `sweep-new-game`: every difficulty detail, start years, gender, names, home towns; each objective's intro.
7. `sweep-events`: famine provoked, rank-1 refusals, debts unpaid until our goods are impounded, bankruptcy.
8. `sweep-yard`: hulk, cancel an order (op 0x2f), trading-station repair dock, river yard, repair list.

## Tool gaps that block rows

LAN multiplayer (two processes); a custom map (`Mapeditor.exe` output on the game disk); typing digits with Ctrl /
Shift held (`kd:17 k:49 ku:17`: check `rd` accepts the VK numbers).
