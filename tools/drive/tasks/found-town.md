# found-town — the Alderman's "found a new town" mission (kind 0): accept, site, build, grow

start: save:a6f18b24e77a

The end disk of rd-overland-fail (wave 18): a free game, Lübeck (home), Lord Mayor, **20 Dec 1347**, ~901k gold, the
overland route FAILED (6 Oct) and freed, snaikka 4 docked in Cologne; the Alderman's office was opened that day and
offers a found-a-town order (record 146: +12 kind 0, +20 = site 34 "in the East", +21 0x0d, +16 0x92 unknown). Load
row `found-town`. Known (wave 18): one mission at a time (`0x4EC694`); offers are generated when the office opens
(`0x5326E0`), age +14 (+2 / 512 ticks) → dropped / taken by an AI candidate at ≥ 63; kind-0 success = town[+22]
`+0x76c & 0x100` (checked every 512 ticks; +22 presumably set at Accept); the pager is at y = **729** (< 391, Accept
497, > 603). Home reputation fell 106 → 12.7 Mar → Dec 1347 (failed mission? the Lübeck siege?) — say what you see.
Read first: economy-records.md
"Toward Alderman" (offers = scheduler type-50 records, +12 kind 0 = found a town; the office in Cologne's town hall,
menu x 1150 y 563; offers paged < 391,736 / Accept 497,736 / > 603,736), economy-records.md on town building entries
(+0x75c) and "A term as Lord Mayor" (construction orders, marginal material prices), game-guide §2 mission 2 (about a
year to 1,000 inhabitants; ~1,200 bricks, 400 timber, 400 iron goods, 50 hemp, 200k gold; build order market hall,
trading office, town hall, weapon smith, armoury, wall, then repair dock, roads, wells, tavern, church — 1 source) and
[M p.14] (the town passes to the Hanse at the target size; you stay its manager). The load: main menu `cg:290,370` → the
row `found-town` → Load `cg:670,542` (DRIVER.md); check the date reads 20.12.1347 first.

Plan:
1. Cologne → Alderman's office: page to the found-a-town offer, read it verbatim, Accept (mark / diff around it).
2. The accepted record (mark / diff around Accept): the site (which of the map's unused town slots? the town table's
   25 vs 24 towns: a dormant town record?), the deadline, the target population.
3. Sail there with building materials (the guide's list; rd market for prices) and found it: what the first visit shows,
   which state comes alive (a new town record, its market, its building entries), the first buildings ordered (the
   guide's order), the population curve per fortnight (`rd wait R --until EXPR`, F12 kept armed).
4. As far as the budget allows toward 1,000 inhabitants; at least: the town exists, has a market hall + trading office
   + a few houses, and the population is growing. If it reaches the target: the handover letter, the record's end.

steps:
- ticking == 1
forbid:
- money < 0

Keep the fleet on `rd pilot` between steps (money ≥ 0). Report: the record (every field, +16 / +21 / +22 explained), the new town's record + what woke
it, each build order's cost + time, the population log, merchant `+0x37` (the Diet's candidate gate is ≥ 4) on success, UI coords for ui-map.md (the new town's buildings), letters
verbatim. Save IN GAME at the end (name it found-town), `rd endsave` as the LAST command, give the save SHA.
