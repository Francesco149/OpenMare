# hideout-won — an Alderman mission of kind 3 (pirate hideout) WON

start: save:f94ff247334a

The end disk of rd-hanse-blockade (wave 20): a free game, home Lübeck, 9 Sep 1349. The 4 Sep 1349 Diet elected
Sigmar Kinski of Cologne, so we are **no longer Alderman** (`0x6de52c+1` = 0xfc → Kinski) and can TAKE Alderman
missions again: the Alderman's office is in the Alderman's town's town hall (Cologne; town-hall menu x 1150, y 563 —
ui-map.md). In-game save **`measure2`** (DRIVER.md "Loading a save"); check the date reads 9.9.1349 and read money and
the fleet first (`rd market R me`, `rd status`).

Why: rd-pirate-hideout (wave 19) accepted a kind-3 offer and LOST (every ship fled). Nobody has seen a hideout cleared:
the success path of `0x4eafe4` case 3 (+18 := 2), the success handler `0x4ec354` for kind 3, the reward (freed gold,
captured ships), the towers (fleet-object entries of type 48 / 49, hp +6 < 200 = destroyed) are all unexercised.

Read first: economy-records.md "A pirate hideout attacked and lost" (the record, the site table `0x6ddb90`, the fleet
object `[0x6dd7ac]`, discovery at distance² < 200, the battle only at distance EXACTLY 0 — a right-click INSIDE the
hideout icon box; the defenders refit to weapon strength 20·type·(lvl+1)+50), "Alderman missions" (one mission at a
time `0x4ec694`; the offers; Accept `0x53b440`), "The pirate hunt" (capture counts); ui-map.md "Alderman's office,
Hanse Day, weapon smith gate" (battle popup → Steer manually 477,593, Select all 1042,285, Ins = capture); game-guide.md
"Destroy a pirate hideout (nest)"; PLAYBOOK.md for making money if needed. `rd sched R --type 50` lists the offers.

The lesson of the lost run: firepower ~200 vs ~780 defending → everything fled. **Prepare BEFORE accepting** (the 30
days start at Accept): build the strongest convoy you can — the biggest hulls you have (holks / cogs), each with full
crew, ship weapons from the weapon smith (bombards / cannons need your own office in the town; the shipyard's
outfitting) and hand weapons (cutlasses) for boarding; a captain for the lead (tavern lists; captains were found in
Gdansk / Torun before). Aim for convoy firepower clearly above the defenders' (read the site's fleet object first if
the offer is already open: each entry's +3 type → the refit formula). Money: use `rd pilot` with the spare ships to
earn first if the treasury is thin; sell goods from ships you arm.

Plan:
1. Load; `rd sched R --type 50`: is a kind-3 offer open (Cologne office)? If not, wait (`rd wait R --date …` in
   2-week strides, ships piloting meanwhile) until one is. Note the site (+17) and that fleet's composition from
   `[0x6dd7ac]` (its towers: types 48 / 49).
2. Build + arm the convoy (above), sail it near the site (out of discovery range), `rd ck`, THEN Accept (`rd text` the
   offer verbatim; record +8 / +12..+23 before / after).
3. Discover (distance² < 200), `rd ck`, then right-click INSIDE the icon box to start the battle. Prefer the manual
   battle view (Steer manually) if auto-resolve loses; capture with Ins when boarding wins. Checkpoint before every
   battle; if a battle is clearly lost, `rd undo` to the checkpoint and strengthen the convoy instead.
4. Fight until no fleet ship is left and every tower entry is destroyed (hp +6 < 200); repeat attacks within the 30
   days if pirates flee. Report the battle object's fields, tower hp per battle, what counted as destroyed, the success
   letter verbatim, the reward (gold delta, captured ships), merchant `+0x37` before / after, the record's last state.
5. Keep money ≥ 0. Stop at success, at the mission's failure, or after ~4 game months.

steps:
- ticking == 1
forbid:
- money < 0

Host: run on **bunker** (`RD_HOST=bunker`) — the orchestrator uses the Windows box for verification tonight.

Report: preparation (ships, weapons, firepower vs the defenders'), the mission record through every state, each battle,
the outcome. Save IN GAME at the end (name it hideout2), `rd endsave` as the LAST command, give the save SHA. Run name:
`hideout-won`.
