# builder-tycoon — long game T, leg 1: build every kind of building, run a trading empire

start: save:a6ddc058987c

A free game, Lübeck (home), Lord Mayor, 9 Oct 1347, ~626k, 7 ships in Bremen, barns Cologne ↔ Bremen. Load row
`overland` (main menu `cg:290,370` → Load `cg:670,542`); check the date reads 9.10.1347. Play to 1350.

Read first: game-guide.md §4 "Who produces what" and the production table, §9 "Long-game technique"; PLAYBOOK.md;
economy-records.md "Production"; DRIVER.md construction notes (anchor ~40 px below the green tile).

Plan:
1. Offices in 5+ towns (Lübeck, Cologne, Bremen, Stockholm, one river town); warehouses; a manager in each.
2. **Every production type once** (where each is possible: iron works, fishery fish and whaling, grain, hemp, apiary,
   sawmill, sheep, cattle, winery, brewery, hunting lodge, pitch, salt, pottery, weaving, workshop, brickworks) and
   watch each produce its good into the office. Three of one type in a town for the bonus.
3. **Every municipal building** (road by click AND by drag, well, mint, school, hospital and chapel outside the old wall,
   the three house classes). Try a red placement and a build without materials.
4. Automatic routes / route convoys between the hubs; save one route to a file and load it on another; the barn for
   Cologne ↔ Bremen goods.
5. Buy cogs and order hulks (order repeatedly: the yard levels); upgrade to level 2.
6. Demolish one business; auction one; bid on an AI property at an auction.
7. Keep reputation for the January elections.

steps:
- ticking == 1
- year >= 1350
forbid:
- money < 0

Should newly reach: `town_buildings` 0x5226c0 0x523d70 0x5241e0 0x5244f0 (op 0x25), `ui_loading_shed` 0x5eb3c0 (op 0x3a),
`ui_building_info`, scheduler types 45 (our auction) and 11.

Report: a table of building → town → first output; money and company value per half year. Save IN GAME (`builder1`),
`rd endsave` last (leg T2 starts from it). Run name: `builder-tycoon`.
