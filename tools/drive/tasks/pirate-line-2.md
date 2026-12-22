# pirate-line-2 — long game P, leg 2: hired pirates, burglaries, the underworld, a raid that wins

start: save:efb796d383a6

The end disk of rd-pirate-line: home Lübeck, 17 Jan 1350, ~819k. In-game save **`pirate1`** (DRIVER.md "Loading a
save"). Convoy `cog` (cog 55 % hp with captain + crayer Victoria) lies at sea south-east of Visby with the **pirate flag
up**: lower it (no ship in sight) before it goes into any port. A new hulk (no crew, no weapons) lies in Lübeck;
the crayer `crayer` was sunk at Malmö. Trading snaikkas lie in Ripen, Scarborough, Stettin, Gdansk (`rd pilot --ship`).

Read first: PLAYBOOK.md "Piracy"; ui-map.md "Piracy and battle controls"; ships-convoys.md "A hired pirate";
game-guide.md §9; economy-records.md "The town event …, the extra tax … and the trial".

Leg 1 lost every fight because it fought with a damaged cog and two crayers. This leg wins one town raid; everything else comes after it.

Plan, in this order:
1. **Build the fleet first (up to 25,000 frames, trading goes on with `rd pilot`).** ~819k gold: repair the cog, crew and arm the hulk, buy or order more (at least 4 cogs / hulks at full hp,
   highest level the yard gives), the best cannons the weapon smith and dealers have in every slot, full crews with cutlasses, a captain on the lead. Write the convoy's weapon strength and crew into the notes before it sails.
2. **Choose the town by its numbers**, not by its name: towers (list at town +0x75c), watch, soldiers, outriggers of every town in reach; the weakest with coffers worth taking. Not the home town.
3. **Raid it:** checkpoint outside, attack, auto-resolve first (it rolls from the tick: another arrival time is another roll), manual if that loses. A lost raid: back to the checkpoint, change something (more
   crew, another town, another tick), at most 6 tries. A SUCCESSFUL plunder is crime 15.
4. **Stand the trial, no bribes.** After the raid step on with `rd sched RUN --type 5` until it is due; read every letter; a conviction for crime 15 is the jail term (type-55 record) nobody has seen. If the
   roll acquits, go back to a checkpoint before the due tick and shift it.
5. With what is left: capture (Ins) and plunder (Del) with loot: take ships head-on with the undamaged fleet; White flag; a ship lying in a foreign port; hire a pirate, a burglary, the underworld reputation.

steps:
- ticking == 1
forbid:
- money < 0

Should newly reach: `battle_result` 0x6100d9 0x610579 0x610c09 (ops 0x98 0x9a), `pirate_nest` 0x515d30, the type-55
jail record.

Report: each control and its effect, each battle's result, crime words, verdicts. Save IN GAME (`pirate2`), `rd endsave`
last. Run name: `pirate-line-2`.
