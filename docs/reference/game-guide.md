# Patrician III: game guide

The rules of the game, for someone (or an agent) who has to play retail `Patrician3.exe` (GOG release) through its mouse
UI, exercise every feature and climb from Shopkeeper to Alderman. Put together from the shipped manual, the game's data
files, community guides, the disassembly and recorded games. Screen coordinates: [ui-map.md](../findings/ui-map.md).

## 0. Sources

Where the code says otherwise than the manual or a player, only the code's version is given. **Anything tagged only
[M] or with a community tag has not been checked against the code.**

| tag | source |
|---|---|
| **[code]** | the disassembly and `kb/` (addresses given as `name@0xVA`) |
| **[played]** | seen in a recorded game ([economy-records.md](../findings/economy-records.md) and other findings) |
| **[M p.N]** | the GOG `manual.pdf` in the install folder (printed page N), paraphrased |
| **[MAP]** | the GOG quick-reference card `map.pdf` |
| **[DATA]** | game data read locally (`missions_eng.ini`, `Maps\Standard24.kef`, `strings.dat`); never copied into the repo |
| **[S-OLD]** | Steam guide ["Old man's guide"](https://steamcommunity.com/sharedfiles/filedetails/?id=1956335034) (since delisted) |
| **[S-PROD]** | Steam guide ["Effective production towns by good"](https://steamcommunity.com/sharedfiles/filedetails/?id=567242601) |
| **[S-ADV]** | Steam guide ["Compilation of advanced tips"](https://steamcommunity.com/sharedfiles/filedetails/?id=1817022479) |
| **[TIPS]** | [gameplay.tips starter tips](https://gameplay.tips/guides/patrician-iii-starter-tips.html) |
| **[FANDOM]** | [patrician3.fandom.com](https://patrician3.fandom.com/wiki/) |
| **[F]** | GOG and Steam forum threads ([tips](https://www.gog.com/forum/patrician_series/three_tips_you_may_find_useful), [Reorganisation](https://www.gog.com/forum/patrician_series/need_help_with_mission_reorganisation), [mayor](https://www.gog.com/forum/patrician_series/questions_about_becoming_mayor_finding_captains), [production](https://www.gog.com/forum/patrician_series/p3_production_woes_how_do_you_handle_it)) |
| **[BLOG]** | [patrician3tipsandtricks](http://patrician3tipsandtricks.blogspot.com/) |
| **[P3M]** | [p3modding "Patrician 3 Insights"](https://p3modding.github.io/print.html), reverse engineering of the same exe |
| **[GS]** | German *Patrizier 2* tips (GameStar, Gameswelt) |

`(1 src)` = one source only. `(conflict)` = sources disagree.

**Lineage.** *Patrician III: Rise of the Hanse* (2003) is the English release of *Patrizier 2 Gold*: *Patrician II* plus
the add-on. The file names still say `p2arch*.cpr`, `.p2m`. Guides for the English *Patrician II* lack the add-on: map
editor, founding towns, pirate nests, expedition contracts, seasons and frozen ports, warehouses, barns and overland
trade, school, saved trade routes, a manager who sells, tower upgrades and pitch shoots, town coffers, town council,
monuments.

---

## 1. Game modes and starts

### Main menu
Top to bottom: Tutorial, Campaign, Single Game, Multiplayer, Load Game, Options, Credits, Exit (no confirmation). ESC
skips the intro movies; `/nointro` omits them.

### Tutorial (5 parts) [M p.11; played]
Interface, ships, trading, building towns, sea battles. They are scripted saves (`missav\tut0..4.pat/.pst`), cannot be
saved, and their pages advance only by the arrows of the strip at the bottom. Part 5 starts inside a manual battle.

### Campaigns and scenarios (the "Campaign" menu) [DATA; played]

| # | name | goal | time limit | start |
|---|---|---|---|---|
| 1 | The advancement | from Shopkeeper to Patrician in Lübeck | 4 years | 13 May 1300, 30,000 gold, 1 ship |
| 2 | The flying trader | a story chain (below) | none stated | 29 Apr 1305, 30,000, its own 21-town map |
| 3 | Rise of the Hanseatic League | rebuild Rostock, then double the Hanse's population | 15 months | Rostock |
| 4 | Reorganisation | restore a wrecked business to 3 million company value | 3 months | 6 Jul 1358, 472,242, rank Travelling Merchant, 23 ships |
| 5 | Poor Harvest | grain shortage: the Hanse's population may fall by at most 4,000 | to 1 April | 5 Nov 1357, 80,000, 11 ships |
| 6 | The Fire | rebuild Lübeck's population after a fire | 6 months | 15 Apr 1358, 392,113, rank Councillor, 28 buildings |
| 7 | The Black Death | supply and heal the plague towns | 4 months | Gdansk, 1349 |

**Winning them.**
- **The advancement** is a chain of staged goals, each with its own letters: Trader within a year, Merchant within six
  months (one business of each Lübeck speciality, houses, a second ship), Travelling Merchant (and the guild),
  Councillor within a year (double or triple Lübeck's production, house the workers), Patrician within a year. [DATA]
- **The flying trader:** Merchant, Travelling Merchant, dock in Riga, Councillor (and reputation in Riga), dock in
  Edinburgh, gain underworld reputation (hire a pirate or plunder), carry Jacob Blank from Stettin to Lübeck (all
  property is then confiscated but 10,000 gold, 2 ships and the Lübeck office), carry him back, own a warship that can
  lead a convoy, raise Stettin to 3,500 inhabitants, send the warship to the marked spot, move home to Bremen, become
  its Lord Mayor. Crew superstition events are far more frequent in the first chapters. [DATA; FANDOM]
- **The Fire** [DATA `Szenario_Feuer.p2m`; played]: Lübeck's population, beggars included, back to the 5,878 of the
  start, checked daily for 183 days. Feeding the poor wins it: one gift a day draws 60 to 70 beggars if its sell value
  is at least 50 × (√(population × poor mood / 18) + 8) gold; a smaller gift is taken for nothing.
- **Poor Harvest** [DATA `Szenario_Missernte.p2m`; played]: the sum of all town populations is checked once, on 1 April
  1358, against the 62,813 of the start. Every town starts with mood -10.
- **Reorganisation:** company value, not cash (the start is about 2 million). Company value counts goods at base price
  and a granted loan at its repayment sum; a loan taken subtracts at once. Players report it as not winnable even with
  the value reached (1 thread). [F; code `merchant_daily@0x4f7bb0`]
- **Town moods** (matters for 5 to 7) [code `town_daily_update@0x51ba10`; played]: each class's mood moves daily towards
  twice (difficulty base + amenities + weighted stock of goods), up by 2 or down by 1. A good counts from -weight (no
  stock) to +weight (twice the first price threshold). Weights for the poor: grain 8; fish, beer, timber 6; meat, salt,
  whale oil, leather, wool, pottery 4. While the poor's mood is below 0, about 1 % of them leave each day.

### Single Game: "Game settings" [M p.15–16]
- Name; gender (decides the gender of marriage candidates).
- World map: Standard Map, the shipped 24-town map Standard24, or a map from the editor (`Mapeditor.exe`).
- Home town: any Hanse town (12 on the standard map: Hamburg, Bremen, Rostock, Lübeck, Cologne, Stettin, Gdansk, Visby,
  Riga, Reval, Torun, Stockholm). Kontor towns cannot be home.
- Starting year (1345): later years start with bigger towns; from 1350 the hulk is available.
- Difficulty: Shopkeeper (easiest), Trader, Merchant, Councillor, Patrician. **Details** sets each aspect low / normal /
  high: trade margins, reputation effort, citizens' needs, sea battles, pirate activity, the Prince's demands, starting
  capital (1,000 / 10,000 / 30,000), ships (a snaikka, or a snaikka and a crayer).
- Objective: None; Lord Mayor or Alderman within a time limit; balance of points; balance of wealth; Hanse population.
  The first trader, human or AI, to reach it wins; the game then asks whether to go on.
- Game speed: the only setting that can be changed later.

The objective is checked by `sched_run_game_goal@0x4e4a44`. Time limits are 1 to 10, 15, 20 or 30 years, or none
(1 year = 93,440 ticks); the population targets are 70,000, 100,000 and 200,000. [code]

### Multiplayer [M p.56–59; played]
Up to 8 players: hot seat ("End Turn" instead of fast forward), LAN, Internet by IP. No fast forward. Offers between
players and shares in another player's company exist here. All turns of a hot-seat round are one game day; an offer
needs the other player to have an office in that town. Details: [multiplayer.md](../findings/multiplayer.md).

### Victory and end
With objective None the game has no end date; the natural career end is being elected Alderman.

---

## 2. Career and politics

### Ranks [code `merchant_review_rank@0x4f75f0`; played]
Rank is reviewed on the 1st of each month, for the home town, **one step per review**. Both conditions must hold:

| step | reputation at least | company value at least | guild member |
|---|---|---|---|
| Shopkeeper → Trader | 7 | 100,000 | |
| Trader → Merchant | 12 | 200,000 | |
| Merchant → Travelling Merchant | 20 | 300,000 | yes |
| Travelling Merchant → Councillor | 40 | 500,000 | yes |
| Councillor → Patrician | 60 | 900,000 | yes |

- A rank is **not lost** through falling reputation or value. Offices are lost: a mayor who loses the post drops to
  Patrician; a deposed Alderman drops to Patrician, or to Merchant if he is not in that town's guild.
- Short of company value, the game sends a letter saying so (once per level).
- A Shopkeeper cannot take town-hall contracts: Accept needs reliability ≥ 20 (`ui_town_hall_tick_notices@0x5e7730`),
  and reliability drifts towards 20 × home rank.

**Company value** (rebuilt daily by `merchant_daily@0x4f7bb0`) = money + loans granted at their repayment sum − loans
taken + ships (cargo at base price, hull by build value × condition) + offices (a flat value away from home, buildings,
goods at base price).

**Reputation** in a town (same routine): a base (fleet capacity and company value add at most 5 each; an outrigger
posted there +1; tenants; buildings) plus three stores:

| store | decay | fed by |
|---|---|---|
| stable | none | Hospital or Chapel +1, School or Mint +1, Well +0.1 (when built where needed) |
| social | 1 % a day | church donation (0.0003 per gold, only up to the pool's 12,000 × (difficulty level 0–4 + 1)), church extension, feeding the poor (sale value × 0.0003), a bath bribe (0.0001 per gold, at most 3), granting a loan ((4 − interest step) × amount × 1.25e-5) |
| favour | 1 % a day | selling a good while the town's stock is under its second price threshold; buying lowers it only while the stock is under half the first |

The cheapest lever is trade: with a stock between the thresholds, buying 10 and selling them back nets favour for a few
tens of gold. Children do **not** count. A player sees reputation by clicking a citizen or in the office's Personal tab;
[M p.44] also lists what hurts: hoarding scarce goods, demolishing, failed feasts, high interest, unpaid fines, a
fleeing outrigger, convictions.

### Family [M p.45; played]
A marriage broker's letter offers a spouse for a fee (3,000 [S-ADV]). Accept, then answer the candidate letter (14 days
seen; the manual says 5). Stock the feast goods in the office before the wedding day; the dowry arrives on that day.
A child can come from 279 days after the wedding, by a lottery every 10 days (`sched` type 3), at most 2 to 4 children.

### Councillor [M p.45; code; played]
- **Council meetings:** the chamber in the town hall opens only on the meeting day. There is **no time limit** on your
  vote; the AI votes trickle in during the day. Votes: Councillor 1, Patrician 2, Mayor or Alderman 3.
- **Motions** (town hall > Town info > Make offer): extra tax, larger walls, more troops (+10), head tax.
- **The Prince** at the home town's gate buys four goods; delivery agreements are six deliveries on fixed dates, taken
  from your office there. A missed delivery costs only his mood, without a letter. His mood falls every day; at zero he
  besieges the town.

### Lord Mayor [M p.46–47; code]
- Elected yearly per town. Candidates: merchants of that home town, guild members, rank Patrician or higher.
- **The vote** (`town_mayor_election@0x528e60`): four places are first held by citizen candidates with scores 80, 70,
  65, 59; a merchant takes a place only with a strictly higher reputation. Of 120 votes, each bath bribe of a councillor
  gives that candidate 3; the rest is split in proportion to the scores. With no bribes a reputation of 81 or more wins,
  one bribe lowers that to 75, two to 67, three to 60.
- Reputation is rebuilt early in the day and the election runs later that day: raise it the day before at the latest.
- **Powers:** town coffers (donate, take; taking gold costs the mayor reputation), towers and walls, hand weapons at
  the weapon smith, troops at the arsenal (5 weapons per unit, a week of training, one unit at a time), the war options
  at the gate. Coffers in the red: no new defences, guards quit.
- A monument may be offered from the second term. [M]

### Candidate for Alderman and his missions [code; played; M p.47–48]
- A mayor gets the Hanse's letter once a score of his favour and reputation across towns reaches 120
  (`merchant_review_rank`; the score counts the map's first town in an odd way, quirk #111). Then visit the **Alderman's office** in the town hall of the Alderman's town.
- The letter sets a counter to 1; each successful mission adds 1 (founding a town adds 2). At 4 you can stand at the
  Diet. One mission at a time.
- Mission kinds:
  1. **Found a town** (about a year, 1,000 inhabitants; you stay its manager). Estimate [S-OLD]: 1,200 bricks, 400
     timber, 400 iron goods, 50 hemp, 200,000 gold.
  2. **Overland route:** deliver timber, bricks, iron goods and hemp at a town gate over 5 to 7 months, all four
     without a gap; both towns then get a **barn**. Cologne–Bremen: 390 / 520 / 130 / 260 [code]; Ladoga–Novgorod
     270 / 360 / 90 / 180 and Stettin–Torun 360 / 480 / 120 / 240 [S-OLD].
  3. **Hunt a named pirate:** informers in taverns tell where he was; attack with an armed ship.
  4. **Destroy a pirate hideout** (one month): about 8 ships and 1 to 3 towers; destroyed towers stay destroyed, ships
     keep their damage. Reward in gold and captured ships.
  5. **Bring a town to prosperity** (grow it).
- A failed mission costs reputation in every Hanse town.

### The Alderman [code `sched_run_diet@0x4dbbd0`; played; M p.48]
- Elected at the yearly **Hanseatic Diet** (date and town: town hall > Hanseatic info). Candidates are the incumbent's
  town, the biggest Hanse towns with a citizen mayor, and merchants with a counter of 4 and enough score.
- Of 38 votes, merchants of rank Councillor or higher hold 1 (Lord Mayor 2, Alderman 3).
- The Alderman may buy weapons in any town. After a reported town event (export tax, extra tax, warehouse looting, a
  town sending pirates) he may call an extraordinary Diet: fine, boycott, blockade, pirate-hunting convoy. He may be
  asked for ships.

### Bribes and trials
- Bath house. A bribe counts for the **next vote only**. A councillor expects about 500 × (0..10 + 4 × f + 16) gold,
  f = 0, 1, 2, 3, 5, 7, 10, 15 by your rank from Shopkeeper to Alderman, twice that if he is already bribed: 8,000 to
  13,000 for a Shopkeeper, 38,000 to 43,000 for an Alderman (`town_bribe_expected@0x529e20`).
- Trials weigh plaintiff, evidence and two judges; bribing both judges is said to make you safe [TIPS].

---

## 3. The UI

### Screen [M p.12, 19–20]
The main view (town, sea map or battle) and a right panel: title bar, minimap, button bar, selection window. Right-click
closes a window (not a movie).
- Title bar: money (click = statistics), chronicle. In a town: population, town name, own-buildings filter. At sea:
  four counters (ships and convoys, in port and at sea; a click selects the next).
- Button bar: ship overview (F6), fast forward (F12; runs until an event or a left click), news (F7), build menu and
  leave town (F8) in a town, options.
- Minimap: squares = ships (blue own, white AI, red other player, black pirates); diamonds = towns (red: no office of
  yours; blue: office; a dot: your ship in port; white frame: the current town).
- Sea map town icons warn of famine, plague, fire, a missing good, siege, a waiting convoy, pirates.
- A town is entered from the sea map only with your ship docked or your office there.

### Town view: buildings [M ch.10; played]

| building | what it offers |
|---|---|
| **Trading office** | tabs Total (profit and loss, the manager), Stock of goods, Stock of weapons, Warehouse (guards), Trading Office (manager's orders), Personal (reputation, children), Move home town |
| **Dock crane** | the trade window (= Space) |
| **Market hall** | stock and prices, weekly production, weekly consumption (citizens and town businesses, not traders') |
| **Town gate** | the Prince: presents (mayor), goods for sale, delivery agreements, loan of goods (Patrician), overland route, war (mayor, under siege: attack, surrender, buy freedom) |
| **Barn** | carts between two of your offices in towns joined by an overland route; guards cost money |
| **Tavern** | sailors, captains, contract brokers, a trader selling surplus, weapons dealer, pirate, burglar, informer, traveller, side room (escort, transport, smuggling, treasure map, pirate bounty, patrol). Needs a docked ship |
| **Shipyard** | repair, build, order list (cancel before work starts: 90 % back), repair list, improve (2 levels: more weapon slots, less hold), rename. Trading stations only repair; river towns build only snaikka and crayer |
| **Weapon smith** | ship weapons and cutlasses (needs an office; the Alderman buys anywhere with one), hand weapons for the mayor |
| **Money lender** | take, repay, grant loans; shares (multiplayer, and your own company) |
| **Guild** | join, auctions of ships and buildings, the auction hall (opens a day before), public convoys, members, Mediterranean trading centres, trade contracts |
| **Town hall** | notices (contracts), outrigger, town info (mayor, election, candidature, motions), Hanse info, council chamber, cellar, coffers (mayor), Alderman's office |
| **Bath house** | bribes |
| **Church** | pray; feed the poor (from the office; draws beggars); donation; extension (3 levels) |
| **Market square** | a feast: grain, beer, wine, honey, fish, meat in the office the day before. Per 1,000 guests about beer 20, wine 20, honey 10, grain 3, fish 2, meat 2 barrels [S-ADV]; 39 % + your reputation % of the town comes [played] |
| **Competitors** | rivals with offices here; offers (multiplayer) |
| **Harbour master** | the ships in the port |
| **Arsenal** | town troops (mayor) |

Clicking a citizen or a traveller on the road gives his opinion.

### Trade window [M p.12–13, 22; code]
- Open with the dock crane or Space, or right-click a town on the sea map with a docked ship selected. With an office in
  town, four modes: Town ↔ Ship, Ship ↔ Office, Town ↔ Office, Weapons.
- Columns: town stock, buy price, sell price, your stock, your average purchase price. Keys 1 to 4 = quantity 1, 5, 50,
  Max. One click on a price is one transaction.
- 1 load = 10 barrels (snaikka about 15 loads); bulk goods trade per load.
- The price moves with every unit; a larger quantity shows the average. Stock in the town sits on four thresholds that
  drive the price (`town_update_price_thresholds@0x528070`); a small buy / sell spread means plenty.
- A click does nothing when you lack hold space or money (Max buys what you can pay). With no ship selected you trade
  with the office, not the ship.

### Sea map, ships, convoys [M ch.7, 9; played]
- Left-click selects (Ctrl or a drag box for several). Right-click water = sail there; Ctrl+right-click = waypoint;
  drag the route line to move a point; right-click a town = sail and dock. Tab cycles your ships in the town view.
- Ship menu: goods, crew (captain, cutlasses, **Pirate** flag), deck (weapons), convoy, automatic trade.
- Right-click another own ship in port: move sailors, captain, cutlasses.
- A ship will not sail with too few crew, overloaded, too damaged, in low morale, in repair, or as outrigger or blockade
  ship. Ignored morale ends in mutiny: the ship makes for port, crew and much cargo are lost. [M]
- **Convoy leader:** crew ≥ 20, a captain, at least half hull, weapon strength field ≥ 67 (shown as about 10)
  (`ship_is_ready@0x519c40`). Weapon strength = sum per mount of small catapult 9, small ballista 10, large catapult 22,
  large ballista 24, bombard 30, cannon 18.
- A convoy is private or public (guild member; the destination is announced, others pay to join). Join one through
  "Create convoy", not by right-click.

### Ship types [M p.27, 63]

| type | hold (loads) | weapon slots | crew | speed (kn) | manoeuvre | build cost with materials |
|---|---|---|---|---|---|---|
| Snaikka | 15–25 | 0–6 | 5–23 | 6 | 100 % | 11,500–12,800 |
| Crayer | 28–35 | 0–10 | 8–31 | 6 | 90 % | 24,400–26,000 |
| Cog | 45–55 | 8–18 | 10–55 | 5 | 100 % | 22,300–23,500 |
| Hulk | 55–70 | 12–24 | 12–70 | 5 | 80 % | 34,500–36,600 |

Snaikka and crayer go up rivers (Cologne, Torun, Novgorod). Materials (timber / cloth / iron goods / hemp / pitch):
snaikka 7–11 / 3 / 3 / 3 / 20, crayer 12–16 / 5 / 5 / 5 / 30, cog 18–22 / 3 / 4 / 4 / 40, hulk 30–36 / 10 / 10 / 8 / 50.
Holds by level 0–3: snaikka 15 / 19 / 23 / 25, crayer 28 / 31 / 34 / 35, cog 45 / 48 / 52 / 55, hulk 55 / 59 / 65 / 70
[P3M]. Full ships are about 15 % slower. The yard learns from orders: bigger holds, shorter build times, and the hulk
(before 1350) after some cogs [GS]. The base speeds in the exe (table `0x67366c`) are crayer 693, snaikka 635, hulk
578, cog 520: the hulk is the faster of the two big ships. A yard quote: `shipyard_order_quote@0x52b2c0`.

**Captains** have sailing, trading and fighting skills and are needed for automatic trade, convoy lead, outrigger and
piracy. They are rare, most often in river towns. Dismissing one sets sailor reputation to 0, and below 4 no sailors
can be hired [P3M].

### Automatic trade routes [M p.24–26; played]
- Needs a captain. Ship menu > automatic trade; add towns (the manual says up to 10; the panel also took 11). Per town
  and good: buy from town, sell to town, load from office or unload to office, a quantity (Max = all) and a price limit.
  Goods order is priority: sales and unloading first, then purchases and loading. A town can be set to dock, repair only
  or skip. Tick "active" to start. Routes can be saved to files.
- Auto-trade captains buy a unit at a time, so their average exceeds the limit [P3M].
- The route stops itself, with a letter, when it cannot go on.

### Warehouses, manager, production [M p.22–24, 37–42]
- An office holds 50 loads, each warehouse 200 more (land tax 280 a week); overflow is rented dearly. With warehouses,
  hire guards.
- **Manager** (10 gold a day): orders per good (buy up to a target at a maximum price, sell down to it at a minimum) once
  a day; "store" keeps stock away from your route ships, not from him (`office_manager_trade@0x4ff780`).
- Build menu: trading office, warehouse, three house classes; municipal (road, well, mint, school, hospital, chapel; the
  last two only outside the first walls); raw materials; finishing; fortification (mayor). Materials come from your
  office or ships, else the market. Builders are limited; jobs queue. Nothing outside the wall during a siege.
- A business: workers (beggars, who need housing), capacity − / +, demolish or auction. 3, 6 or 9 of one type in a town
  give a bonus. Idle ones still cost wages and tax. In winter grain farms make 2/3, hemp, winery and apiary half.
- Houses: half-timbered (poor), gabled (well-off), merchant's (rich), rent level per class.

Output per week at full capacity; build cost in gold + bricks / timber / iron goods [M p.40–42, 63]. Players say the
production page shows per-day figures.

| business | output | input | cost/week | workers | build | time |
|---|---|---|---|---|---|---|
| Iron smelter | 3.5 pig iron | — | 3,360 | 30 | 10,000 + 0/10/10 | 10 d |
| Fishery (whaling) | 5.2 fish + 28 whale oil | 10.5 salt, 0.5 hemp | 4,200 | 30 | 5,000 + 40/5/5 + 20 hemp | 3 w |
| Fishery (fish) | 7 fish | 14 salt, 0.7 hemp | 2,520 | 30 | as above | 3 w |
| Grain farm | 7 grain | — | 770 | 30 | 3,000 + 25/2/2 | 10 d |
| Hemp farm | 1.75 hemp | — | 770 | 30 | 3,000 + 25/2/2 | 10 d |
| Apiary | 14 honey | — | 1,470 | 30 | 3,000 + 40/10/5 | 3 w |
| Sawmill | 14 timber | — | 840 | 30 | 3,000 + 25/2/2 | 10 d |
| Sheep farm | 3.5 wool | — | 3,360 | 30 | 8,000 + 50/20/20 | 6 w |
| Cattle farm | 1.75 meat + 7 leather | 5 salt, 0.1 timber | 3,430 | 30 | 5,000 + 50/20/20 | 6 w |
| Winery | 14 wine | — | 2,940 | 30 | 8,000 + 50/20/20 | 6 w |
| Brewery | 49 beer | 0.5 timber, 1.2 grain | 1,820 | 30 | 5,000 + 40/5/5 | 3 w |
| Hunting lodge | 7 furs | hemp 1/28, 0.3 iron goods | 5,040 | 30 | 8,000 + 40/10/10 + 10 hemp | 3 w |
| Pitch maker | 7 pitch | 0.7 timber | 385 | 15 | 1,000 + 10/1/1 | 5 d |
| Salt works | 35 salt | 3.5 timber | 910 | 30 | 3,000 + 25/2/2 | 10 d |
| Pottery | 14 pottery | 0.7 timber | 2,520 | 30 | 5,000 + 40/10/10 | 3 w |
| Weaving mill | 21 cloth | 2.1 wool | 3,080 | 30 | 8,000 + 50/20/20 | 6 or 8 w |
| Workshop | 21 iron goods | 2.1 timber, 2.1 pig iron | 3,640 | 30 | 8,000 + 50/20/20 | 6 w |
| Brickworks | 7 bricks | 3.5 timber | 385 | 30 | 1,000 + 10/1/1 | 5 d |

Other buildings: trading office 13,000 + 50/20/20; warehouse 10,000 + 40/20/20; half-timbered house 5,000 + 25/2/2;
gabled 8,000 + 40/10/10; merchant's 8,000 + 50/20/20; road 200 + 10/1/1; well 2,000 + 10/1/1; mint 25,000 + 80/50/50
(attracts the rich); school 15,000 + 80/40/40 (immigration); hospital 7,000 + 80/30/30; chapel 2,000 + 80/30/30; port or
gate bombard 2,500 + 20/20/20; cannon upgrade 4,000 + 50/20/20; pitch shoot 2,000 + 25/5/5; wall 200 + 10/1/1 per section.

---

## 4. Economy

### The 20 goods [M p.64; DATA]
Beer, bricks, cloth, fish, furs, grain, hemp, honey, iron goods, leather, meat, pig iron, pitch, pottery, salt, spices,
whale oil, wine, timber, wool. Meat and leather come from one business, as do fish and whale oil from whaling. Spices
only come from the Mediterranean. [M p.14, 21]: the poor want grain, beer, fish, timber, then pottery, oil, leather,
wool; the well-off beer, fish, wool, then meat, grain, timber, oil, cloth; the rich meat, wine, cloth, then timber,
furs, pottery, oil. A famine is about grain alone: a counter rises on days that end without grain, faster if meat or
fish are short too, and past 80 the famine begins (`town_consume_goods@0x527d40`).

### Who produces what (standard 24-town map) [DATA, identical to S-PROD]
Efficient = cheap and plentiful (double icon on the map); inefficient = possible but costly.

| town | type | efficient | inefficient | periodic imports |
|---|---|---|---|---|
| Edinburgh | trading station | fish, iron goods, cloth | meat/leather, timber, pig iron, wool | — |
| Scarborough | trading station | beer, iron goods, timber, cloth, wool | meat/leather, bricks | — |
| London | Kontor | beer, meat/leather, cloth, pig iron, wool | grain | wine, spices |
| Bruges | Kontor | salt, wool, pottery, hemp | honey, grain, bricks | wine, spices |
| Groningen | trading station | grain, timber, bricks, hemp | wine, pottery | salt, spices |
| Cologne | Hanse (river) | honey, wine, pottery | grain, meat/leather, timber, wool | spices |
| Bremen | Hanse | beer, iron goods, cloth, bricks | grain, pig iron, wool | spices |
| Ripen | trading station | salt, pig iron, pottery, bricks, whale oil | grain, meat/leather, timber | — |
| Hamburg | Hanse | fish, beer, grain, hemp | timber, pottery | salt, spices |
| Lübeck | Hanse | fish, iron goods, bricks, pitch | grain, timber, hemp | wine, salt |
| Rostock | Hanse | honey, grain, salt, pottery, hemp | meat/leather, bricks | — |
| Bergen | Kontor | iron goods, meat/leather, pitch, whale oil | timber, pig iron | furs |
| Oslo | trading station | timber, pig iron, bricks, pitch, whale oil | furs | furs |
| Aalborg | trading station | meat/leather, timber, pig iron, whale oil | pottery, bricks | — |
| Malmö | trading station | meat/leather, cloth, wool | honey, timber, pig iron, bricks | furs |
| Stockholm | Hanse | iron goods, timber, pig iron, whale oil | meat/leather, pottery | — |
| Visby | Hanse | honey, cloth, wool, pottery | grain, bricks, hemp | — |
| Stettin | Hanse | fish, beer, grain, salt, hemp | timber | — |
| Gdansk | Hanse | beer, grain, meat/leather, pitch, hemp | wool | — |
| Torun | Hanse (river) | honey, meat/leather, timber, wool, pottery | furs, grain | — |
| Riga | Hanse | furs, fish, honey, salt, pitch | timber | — |
| Reval | Hanse | furs, iron goods, grain, salt | meat/leather | — |
| Ladoga | trading station | furs, fish, grain, pig iron, hemp | honey, timber, wool | — |
| Novgorod | Kontor (river) | furs, beer, meat/leather, timber, pitch | honey, pig iron, bricks | — |

The map file names 40 sites; 16 are unused on this map (some are offered for founding a town). Other maps differ. In
the game, a town's goods show on the sea map and on the statue in the market square.

### Price reference points [TIPS; BLOG: player-reported, vary with difficulty and season]

| good | buy at or under | sell at or over |
|---|---|---|
| iron goods | 300–330 | 375–400 |
| furs | 800 | 1,250 |
| beer | 40 | 46–60 |
| cloth | 220–250 | 275–350 |
| pig iron | 900–950 | 1,100–1,200 |
| fish | 550 | 600–650 |
| meat | 950 | 1,200–1,400 |
| leather | 270 | 345 |
| whale oil | 90 | 110–120 |
| wine | 260 | 290–350 |

Timber about 65–75, grain 100–155, honey about 150, pottery about 250.

### Early game (Lübeck start) [TIPS; played]
1. Lübeck is central and makes iron goods, pitch, bricks and fish. Stay in one basin: Lübeck, Rostock, Stettin, Gdansk,
   Torun, Malmö.
2. Sell iron goods there, bring back beer, cloth, pig iron, leather, meat, whale oil. A full snaikka of iron goods
   costs about 45,000 and sells for about 60,000.
3. Hire the Lübeck manager to buy your cargo goods at a limit and sell imports.
4. Join the guild at 50–60,000 (the fee grows with wealth). Add ships; look for captains in every tavern.
5. Later, the eastern circuit: Stockholm, Visby, Riga, Reval, Ladoga, Novgorod (iron goods out, furs back).
- Cargo to supply a town [S-OLD]: (weekly need − weekly production) / 7 × (2 × travel days + 2) barrels.
- One crayer trading the western Baltic by the repo's trading script took 30,000 to 370,000 cash in under four months;
  company value grows far faster than reputation, which then gates the ranks [played]. See
  `tools/drive/PLAYBOOK.md`.

---

## 5. Events and other systems

### Pirates and sea battles [M ch.13; played]
- Right-click an enemy with a ship selected to attack. A popup offers to steer manually; unanswered, the battle is
  resolved automatically. Battles in a port are always manual.
- Manual: select ships; right-click an enemy and they manoeuvre and fire on their own; right-click water steers. Sail
  settings in five notches (PgUp / PgDn). Buttons: select all, capture (Ins), plunder (Del), flee (Home), quit (once all
  enemies have fled) or white flag (End, only before you have fired). Capture mode stays on for that ship and boards by
  itself once the enemy crew is low. The gear allows saving and loading inside a battle.
- Trebuchets (catapults) are for range, bombards and cannon for close work; large ones are for towers, ballistae against
  crew. Only cutlasses and crew help boarding. Above 20 % damage a ship slows and loses hold. A sunk convoy leader
  dissolves the convoy.
- **Hire a pirate** (tavern): give him a docked ship with crew, no captain, not in a convoy; choose this town or the
  whole Hanse; you get a share of the booty and pay if he is caught.
- **Be a pirate:** a captain and weapons, no other ship in view, then the flag on the crew page. An escaped victim
  reports you; conviction costs ship, goods, booty, reputation, and jails the captain.
- Pirate hunting tips (1 src each): a ship sees only two others, so spread the hunters; slow a faster pirate by letting
  it plunder a bait ship.

### Town attacks [M p.53–55; played]
- **Land siege** (an unhappy Prince, or mercenaries): the town is cut off and businesses outside the wall stop;
  deliveries raise reputation a lot. The mayor at the gate can attack (sortie), surrender (the coffers are lost) or buy
  freedom: an offer is accepted from a random sum between 10 and 15 gold per inhabitant; under half of it ends the talks.
- **Sea attack:** only the attackers, the town's outrigger and its port towers fight. A won raid takes the coffers and
  barrel goods. Tried and convicted, the raider is shut out of the port for weeks: the trade window opens with every
  button greyed (the office stays).
- An **outrigger** is an armed ship with a captain posted through the town hall, paid daily from the coffers.

### Other events [M p.15, 18; DATA]
Famine, plague (hospitals, chapels and paved streets lower the risk), fire (wells), sieges, frozen ports, storms (they
damage ships), a drunken crew (drinks the wine aboard and stays in port), "plundering hordes" at the home town, kobold
scares (desertion), historical news by year (1305–1669).

### Contracts and side jobs [M p.33, 35; DATA]
- Town hall notices: timed delivery orders, up to 5 at once, some through a broker in the tavern; failure costs
  reliability. A delivery is paid per load.
- Tavern side room and letters: taxi passengers (several towns in order, faster pays more), treasure map (pieces, up to
  1,000 gold), pirate bounty (3–10,000, within 15 days), escort, patrol, smuggling, storage tenant, burglary.

### Loans [M p.26, 34; code; played]
- Up to 3 loans taken, repayable where you have a ship or office; early repayment still costs the full interest.
- Lending: you set the interest. A borrower's safe sum grows with his rank, repayment is capped at 65,000 [P3M]. On
  default choose wait, release or impound.
- Your own loan unpaid 10 days after its date is taken from your goods in that town's office.

### Expeditions [M ch.14; played]
Select a convoy and right-click the sea arm at the south-west of the sea map. Choose up to 4 destinations on the chart,
goods, gold, and Explore (longer, finds more), Trade (better prices) or Contracts (signs a delivery or purchase
contract; a later voyage fulfils it). The result arrives as a letter. Risks: wear, storms, pirates. [S-OLD]: exploring
takes about 3 months, wants a captain with sailing 4 and a load under 75 %; a level-3 hulk and a sailing-5 captain
reach a secret far destination.

---

## 6. A full playthrough

Suggested settings for a long test game: Lübeck, start year 1350 or later (hulks), Shopkeeper, 30,000 gold, two ships,
objective None. Save before battles, elections and missions. Game days at normal speed take 60 s, at very fast 20 s.

| # | milestone | what to do |
|---|---|---|
| 1 | First profitable runs | trade by hand (§4), hire the Lübeck manager, keep Lübeck supplied |
| 2 | Guild, more ships | join, order ships, hire sailors, find captains |
| 3 | Trader, Merchant | automatic routes, offices in towns where you sell well |
| 4 | Travelling Merchant | upgrade and arm a ship, hunt a pirate, church, a feast |
| 5 | Production | workshops, breweries, pitch, bricks; houses, school, wells |
| 6 | Councillor, Patrician | the Prince, council votes, marriage, reputation with all classes |
| 7 | Lord Mayor | pump reputation before the January election, bribe, then coffers and defences |
| 8 | Alderman | the Hanse letter, missions, the Diet |
| 9 | Endgame | Hanse Days, expeditions, monuments |

The checklist of every feature, with what has been exercised, is [the coverage matrix](../game/coverage-matrix.md).

---

## 7. Controls [M p.11, 17–18, 62; code; played]

| input | action |
|---|---|
| Left-click own ship / building | select; enter an action building |
| Left-click other object / citizen | information / opinion |
| Left-click minimap | jump the view |
| Drag box, Ctrl+click | select several ships |
| Right-click water | sail there; with Ctrl, a waypoint |
| Right-click town | sail and dock; if docked, trade |
| Right-click own ship (another selected, in port) | move crew, captain, cutlasses |
| Right-click enemy | attack |
| Right-click a window | close it |
| ESC | close; with nothing open, options |
| Arrows | scroll |
| keypad + / − | game speed |
| Pause | toggles an extremely slow speed, not a full stop: 15 minutes a day at any game speed; single player only |
| F5 / F6 / F7 / F8 / F12 | minimap town or sea / ship overview / news / leave town / fast forward |
| Space | trade window |
| 1 2 3 4 | trade quantity 1 / 5 / 50 / Max |
| Ctrl+digit, digit | store and recall a ship group (not in the manual) |
| Tab, Shift+Tab | next / previous own ship |
| Del | delete the open letter |
| Enter | chat line |
| Battle: PgUp / PgDn, Ins, Del, Home, End | sail, capture, plunder, flee, white flag |

Pausing still allows orders. Game speed is also in Options. Resolutions 800x600, 1024x768, 1280x1024. Single-player
saves are in `save\Ein\`; autosave is every 3 minutes or more (Options).

---

## 8. Known bugs and quirks

- Access violation on leaving fast forward after a siege's record has been freed, or on entering that town's view
  ([engine quirk #118](../findings/engine-quirks.md)).
- Switching message type in the news window can crash [F] (1 src); the tavern's "patrol a route" job can trigger it:
  save first.
- A route with one town (or two stops in it) may not start [S-OLD].
- As a guild member, clicking an own house and then double-clicking an AI merchant's house shows the Auction button for
  it [S-ADV] (1 src).
- Black screen at start: `/nointro`. "800x600x16 could not be initialised": run `P3Setup.exe`, compatibility mode. The
  GOG build ships a DirectDraw wrapper ([gog-ddraw-wrapper.md](../findings/gog-ddraw-wrapper.md)).

## 9. Long-game technique

- **Routes:** several stops in one town let one visit sell, unload, then load; order them sell, deposit, buy. A skipped
  town as a stop silences the per-round message. A ship can sit and collect goods with: skipped town, buy town, skipped
  town, buy town. [S-ADV; F]
- **Managers:** a stored minimum protects a business's inputs from route ships. Reserve a week of inputs.
- **Hubs:** a central warehouse town; keep office-to-office transport routes apart from trading routes.
- **Production** pays less than trading until many ships move its goods. Worth it for iron goods, wine, furs, beer, pig
  iron; rarely bricks, pitch, hemp, salt, pottery. About 4 beggars per worker; tax is due on idle buildings. [GS; F]
- **Housing:** the AI builds when a class is about 95 % full; build at 90–93 %. Higher rent costs reputation. [S-ADV]
- **Mayor:** vote a wall extension a year before your election so the old mayor's coffers pay; "expand military" passes
  more easily during an attack. [F]
- **Town raids:** two level-3 cogs and a crayer are about the minimum against one bombard [FANDOM].

## Open
- The score formula of "balance of points".
- Claims tagged only [M] or with a community source, notably warehouse capacity and rent, production rates, ship speeds,
  captain skill effects and morale.
