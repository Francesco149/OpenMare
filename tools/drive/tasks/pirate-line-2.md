# pirate-line-2 — long game P, leg 2: hired pirates, burglaries, the underworld, a raid that wins

start: save:f946bea22246

The end disk of rd-pirate-line: home Lübeck, 17 Jan 1350, ~819k. In-game save **`pirate1`** (DRIVER.md "Loading a
save"). Convoy `cog` (cog 55 % hp with captain + crayer Victoria) lies at sea south-east of Visby with the **pirate flag
up**: lower it (no ship in sight) before it goes into any port. The new hulk (no crew, no weapons) and two crayers'
worth of losses: `crayer` sunk at Malmö. Trading snaikkas lie in Ripen, Scarborough, Stettin, Gdansk (`rd pilot --ship`).

Read first: PLAYBOOK.md "Piracy"; ui-map.md "Piracy and battle controls"; ships-convoys.md "A hired pirate";
game-guide.md §9; economy-records.md "The town event …, the extra tax … and the trial".

Plan:
1. Repair the war ships in Lübeck; hire a pirate (tavern "Pirate": a crewed ship without a captain) for the whole Hanse.
2. Buy a burglary (tavern "Burglar", not there every week); read the underworld reputation on the Personal tab.
3. White flag (End), ours: attack, Steer manually, press it before firing. Theirs: attack a lone weak merchant with a
   strong convoy. Capture (Ins) and Plunder (Del) with loot: take ships head-on.
4. Attack a foreign ship lying in a port (manual battle in the harbour view).
5. A war fleet strong enough to take a town (far more than cog + 2 crayers): take the coffers (crime 15).
6. Stand the trials, no bribes; jail if it comes. Break a blockade if one appears.

steps:
- ticking == 1
forbid:
- money < 0

Should newly reach: `battle_result` 0x6100d9 0x610579 0x610c09 (ops 0x98 0x9a), `pirate_nest` 0x515d30, the type-55
jail record.

Report: each control and its effect, each battle's result, crime words, verdicts. Save IN GAME (`pirate2`), `rd endsave`
last. Run name: `pirate-line-2`.
