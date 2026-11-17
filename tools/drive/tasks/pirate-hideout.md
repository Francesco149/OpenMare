# pirate-hideout — an Alderman mission of kind 3: destroy a pirate hideout

start: save:a6ddc058987c

The end disk of rd-overland-route (wave 18): a free game, home Lübeck, Lord Mayor, 9 Oct 1347, ~626k gold, 7 ships
parked in Bremen, merchant `+0x37` = 2. The Alderman's office (Cologne town hall, menu x 1150, y 563) had five new offers
at once (pool indices 64 / 123 / 127 / 146 / 147: kinds 2, 1, 3, 0, 4) — the **kind 3 is the pirate hideout**. Load row
`overland` (main menu `cg:290,370` → the row → Load `cg:670,542`, DRIVER.md); check the date reads 9.10.1347 first.

Read first: economy-records.md "Alderman missions" (one at a time `0x4ec694`; Accept `0x53b440`; kind 3: +16 = the
pirate-fleet slot of `0x6dd7ac`, +17 = that fleet's +14; success `0x4ec354`; failure letter 112), "The pirate hunt"
(a capture counts; weapon strength and speed decide whether a pirate engages); game-guide.md "Destroy a pirate hideout
(nest)": ~1-month limit, ~8 mixed ships + 1–3 port towers, sink / capture / drive off all ships AND destroy the towers;
destroyed towers stay destroyed; reward = freed gold + captured ships. `rd sched R --type 50` lists the offers.

Plan:
1. Cologne → the office, page to the kind-3 offer, `rd text` it verbatim, Accept. Record +8 / +12..+23 before / after.
2. Find where the hideout is (the offer text, the tavern informer, the record's fleet slot → `0x6dd7ac`). How does a
   hideout appear on the sea map / in the battle view (towers)? `rd look` it.
3. Build a strong convoy (several well-armed ships with full crews + cutlasses; DRIVER.md convoy notes: lead weapon
   strength ≥ 67) and attack. Checkpoint before every battle (`rd ck`). Report the battle object's fields, tower state,
   what counts as destroyed, the reward (gold, ships), the success / failure letters verbatim, `+0x37` before / after.
4. Keep money ≥ 0.

steps:
- ticking == 1
forbid:
- money < 0

Report: the mission record and the hideout's data (where they live, how validated), each battle, the outcome. Save IN
GAME at the end (name it hideout), `rd endsave` as the LAST command, give the save SHA.
