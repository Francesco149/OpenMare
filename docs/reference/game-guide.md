# Patrician III — game knowledge base for UI-driving agents

> Purpose: what an autonomous agent needs to know to play retail Patrician III
> (GOG release, `Patrician3.exe`) through the mouse UI, exercise every feature,
> and progress through a full career (Shopkeeper to Alderman).
> Compiled 2026-11-13 from the shipped manual, the game's own data files, and
> community guides. Summaries in our own words; numbers are quoted from sources.

## 0. Sources and confidence conventions

| tag | source | notes |
|---|---|---|
| **[M p.N]** | GOG `manual.pdf` (in the install dir, 64 pp., English, "Rise of the Hanse" edition), printed page N | primary authority for UI, buildings, ranks, controls |
| **[MAP]** | GOG `map.pdf` (quick-reference card: controls + goods legend) | disagrees with the manual on the Pause key (see §7) |
| **[DATA]** | game data read locally: `scripts\missions_eng.ini` (inside `p2arch0_eng.cpr`), `Maps\Standard24.kef`, `strings.dat` | exact. Never copy these files into the repo |
| **[RE]** | this repo's findings (`docs/findings/*.md`) | verified against the retail binary |
| **[S-OLD]** | Steam guide "Old man's guide to Patrician III" (Oakshield), https://steamcommunity.com/sharedfiles/filedetails/?id=1956335034 (now delisted on Steam; fetch still worked) | long, detailed, some errors |
| **[S-PROD]** | Steam guide "List: Effective production towns by good", https://steamcommunity.com/sharedfiles/filedetails/?id=567242601 | matches [DATA] exactly |
| **[TIPS]** | gameplay.tips "Patrician III starter tips", https://gameplay.tips/guides/patrician-iii-starter-tips.html (same text mirrored at https://www.cheatbook.de/files/patrician3.htm) | concrete early-game recipe |
| **[F-RANK]** | Steam thread on ranks, https://steamcommunity.com/app/33570/discussions/0/361798516962161969 | player anecdotes |
| **[F-ALD]** | Steam thread on Alderman, https://steamcommunity.com/app/33570/discussions/0/1700541698703531534 | player anecdotes |
| **[S-ADV]** | Steam guide "Compilation of advanced tips" (TheMaster1), https://steamcommunity.com/sharedfiles/filedetails/?id=1817022479 | detailed, one experienced player |
| **[F-GOG]** | GOG forum: https://www.gog.com/forum/patrician_series/need_help_with_mission_reorganisation and .../three_tips_you_may_find_useful | player anecdotes |
| **[FANDOM]** | https://patrician3.fandom.com/wiki/ (pages Pirate_Hideout, Piracy, The_flying_trader) | wiki, unverified |
| **[F-MAYOR]** | GOG forum, https://www.gog.com/forum/patrician_series/questions_about_becoming_mayor_finding_captains | player anecdotes |
| **[F-TIPS]** | GOG forum, https://www.gog.com/forum/patrician_series/three_tips_you_may_find_useful | bugs and workarounds |
| **[BLOG]** | http://patrician3tipsandtricks.blogspot.com/ (2008) | route price limits |
| **[P3M]** | p3modding "Patrician 3 Insights", https://p3modding.github.io/print.html — reverse engineering of the same `Patrician3.exe` with VAs | formulas; one source, but checkable in our IDA export (2026-11-16) |
| **[GS]** | GameStar Patrizier 2 tips 02/2001 and 12/2001 (download.gamestar.de PDFs); Gameswelt P2 beginner / expert tips and walkthrough | German P2-era; numbers may differ |
| **[F-PROD]** | GOG forum "P3 production woes", https://www.gog.com/forum/patrician_series/p3_production_woes_how_do_you_handle_it ; Steam threads 1780513643845057494, 350540974012876691, 2632849318062566281 (app 33570) | player experience |
| **[WIKI]** | https://en.wikipedia.org/wiki/Patrician_II:_Quest_for_Power ; add-on features: https://www.gameswelt.de/patrizier-ii/news/die-features-der-erweiterung-im-detail-63211 | lineage |

Marks: **(1 src)** = found in only one source; **(conflict)** = sources disagree;
**(est.)** = our own estimate, not from a source.

### Lineage: Patrician II vs Patrician III

- *Patrizier 2: Geld und Macht* (DE 2000) = English *Patrician II: Quest for Power* (2001).
- *Patrizier 2: Aufschwung der Hanse* (DE add-on, 2001). *Patrizier 2 Gold* (DE 2002) = base + add-on.
- **Patrician III: Rise of the Hanse** (EN, Oct 2003) = the international release of the Gold edition. Same engine; internal file names still say `p2arch*.cpr`, `.p2m`. [WIKI]
- Features that came with the **add-on** and are therefore **absent from English Patrician II** (so P2 guides do not cover them): map editor (up to 25 of 40 towns), founding towns, pirate nests you can raid, expedition orders/contracts, seasons and weather (ice-bound ports), warehouses as separate buildings, barns and overland trade, school, saving/loading trade routes, a trading-office manager who can also sell, a richer town defence (tower upgrades, pitch shoots, sortie/buy-off), town coffers and taxes set by the mayor, town council, monuments, harder Alderman missions. [WIKI gameswelt]
- Rule of thumb: German "Patrizier 2" guides (2000–2001) predate the add-on; "Patrizier 2 Gold" and P3 guides match this game. Prices quoted in P2 guides may differ.

---

## 1. Game modes and starts

### Main menu (8 slanted items, top to bottom) [RE `main-menu.md`, M p.15–17]
Tutorial, Campaign, Single Game, Multiplayer, Load Game, Options, Credits, Exit.
Exit quits immediately with no confirmation [RE]. The intro movies can be skipped with ESC; `/nointro` on the command line skips them entirely (readme).

### Tutorial (5 parts) [M p.11; DATA]
1. Operating the game interface (views, switching, main controls)
2. Ships (ship info, sailing, repair, building, hiring crew and captains)
3. Trading (buy/sell/transport, supply and demand, information)
4. Building towns (municipal buildings, houses, production)
5. Sea battles (manoeuvre, shoot, board)

A narrator guides each step; any part can be stopped. Best viewed at 1024x768 [M].
The tutorials are scripted saves (`missav\tut0..4.pat/.pst`) [RE].

### Campaigns and scenarios (the "Campaign" menu; 7 entries + tutorial) [DATA `missions_eng.ini`]

| # | name | goal / setup | time limit |
|---|---|---|---|
| 1 | The advancement | Start as Shopkeeper in Lübeck; reach **Patrician** in Lübeck. Hints arrive as personal news. Manual's recommended first game ("Rise"). | 4 years |
| 2 | The flying trader | Shopkeeper from a rich Lübeck family; story campaign with superstition events (ship's kobold scaring crews; first goal: reach Trader). Ghost-ship/kobold events cut crew morale, and crews may desert. | not stated |
| 3 | Rise of the Hanseatic League | Returning council member in **Rostock** (town run down). Rebuild Rostock, then the Hanse: **double the Hanse's total population**. Sub-missions (from file names): Rostock/Stettin/Stockholm population targets, rebuild London, businesses, sabotage in Rostock, a kidnapping, a pirate at Stettin. | 15 months |
| 4 | Mission: Reorganisation | Business wrecked by a cousin; restore your fortune to **3 million**. | 3 months |
| 5 | Mission: Poor Harvest | Starts Nov 1357; grain shortage Hanse-wide. You own fisheries in Lübeck and cattle farms in Aalborg. Total Hanse population must not drop by more than **4,000** by end of March. | to end of March |
| 6 | Mission: The Fire | Rich merchant in Lübeck, a week before a big fire. Rebuild population to its pre-fire level. | 6 months |
| 7 | Mission: The Black Death | Travelling merchant in Gdansk, 1349; plague spreads from London to Cologne, Hamburg, Bremen, Lübeck, Rostock, Gdansk. Supply the towns, boost healthcare (hospitals/chapels). Restore the original Hanse population. | 4 months |

Retail starts (rd-missions-start-1..3, 2026-11-14): advancement — Lübeck 13 May 1300, 30,000, 1 ship; flying trader —
29 Apr 1305, 30,000, its own 21-town map, a Snaikka + Crayer + office arrive by letter; Reorganisation — 6 Jul 1358,
472,242, rank 2, 23 ships; Poor Harvest — 5 Nov 1357, 80,000 (a tax bill takes ~40k on day 1), rank 2, 11 ships;
The Fire — 15 Apr 1358, 392,113, rank 3, 28 buildings in Lübeck (the top-bar number, rd-fire); Tutorial 1 — 17 Sep 1345, 187,008, 7 ships, cannot be saved.
Tutorials 2–5 (rd-tutorials): Ships — Lübeck 5 Oct 1345, 175,377, Viking + Lydia, 43 pages; Trading — 10 Jul 1345,
109,712, Viking, 37 pages; Building towns — 11 Oct 1345, 159,102, 34 pages; Sea battles — 3 Jan 1346, 84,815, starts
IN a manual battle (three empty ships), 17 pages. None can be saved; the pages advance only by the strip's arrows (the
tutorial object 0x6ee120 watches no game state), Quit returns to the Tutorial list.

The manual says "seven scenarios" and that difficulty is chosen under **Details** before **Start** [M p.15].

### Winning the campaigns (2026-12-22)

- **The advancement** is a chain of staged goals, each with its own letters [DATA `missions\0100xx..0104xx_k.p2m`]:
  Trader within a year (supply Lübeck: grain, beer, then what the rich want; stock for winter), Merchant within six
  months (one production building of each Lübeck speciality, houses, a second ship), Travelling Merchant (+ guild),
  Councillor within a year (double or triple Lübeck production, house the workers), then Patrician within a year;
  the last hint points on to Lord Mayor (the candidates list).
- **The flying trader** [DATA `020xxx_k.p2m`; FANDOM The_flying_trader]: Merchant -> Travelling Merchant -> dock in Riga
  -> Councillor (+ reputation in Riga) -> dock in Edinburgh -> gain underworld reputation (hire a pirate or plunder) ->
  dock in Stettin, carry Jacob Blank to Luebeck (all property is then confiscated: 10,000 gold, 2 ships, the Lübeck
  office remain) -> carry him back -> own a convoy-leader-capable warship -> raise Stettin to 3,500 inhabitants -> send
  the warship to the marked position -> move home to Bremen -> Lord Mayor of Bremen. Crew superstition events
  (kobold, ghost ship) run ten times as often in the first chapters [DATA].
- **Rise of the Hanseatic League:** script parts for Rostock / Stettin / Stockholm population, Hanse growth, rebuilding
  London, businesses, sabotage in Rostock, a kidnapping, a pirate at Stettin [DATA `missions_eng.ini` 300-309].
- **The Fire** [RE `Szenario_Feuer.p2m`, measured rd-fire-win]: Lübeck's population (beggars included) back to the
  5,878 of the start, checked daily, 183 days. Feeding the poor wins it: one gift a day brings ~60-70 beggars if its
  sell value is at least 50 × (√(population × poor mood / 18) + 8) gold (400 when the poor are unhappy); a smaller one
  is taken for nothing. Beggars above ~140 drift away (~9 a day).
- **Poor Harvest** [RE `Szenario_Missernte.p2m`]: the sum of all town populations, checked once at tick 126914560
  (1 April 1358), may be at most 4,000 below the sum at the start (62,813). Every town starts at mood -10. Won in
  rd-poor-harvest with 59,355; idle from December the Hanse ends near 56,100.
- **Town moods and the poor** [RE `0x51c650`, `0x51c830`, measured rd-poor-harvest]: each class mood moves daily
  towards twice (difficulty base + amenities + the goods' weighted stock), up by 2, down by 1. A good counts from
  -weight (stock 0) to +weight (twice the town's first price threshold). Poor weights: grain 8; fish, beer, timber 6;
  meat, salt, whale oil, leather, wool, pottery 4. While the poor mood is below 0, about 1 % of the poor leave a day.
- A lender's loan that is not repaid within 10 days of its date is taken from the goods in the office of that town.
- **Reorganisation:** the goal is **company value** 3 million, not cash (the start is about 2 million) [F-GOG]. Players
  report it as apparently unwinnable even with the value reached (1 thread). Company value counts goods at base price
  and a granted loan at its repayment sum; a taken loan subtracts it at once [F-GOG; RE economy-records.md].
- Side-room and random missions [DATA `missions\Beschreibung.txt`]: drunken crew (wine aboard in port: 10 barrels, the
  ship stays some days), taxi (3+ towns in order, faster pays more), treasure map (up to 1,000 gold), destroy a pirate
  (3-10k; a full map; be at the place within 15 days), sieges 2-3 a year that an office holder can avert by meeting the
  Prince's demand, plundering hordes at the home town, kobold (all but 3 sailors can desert).

### Single Game: "Game settings" screen [M p.15–16; RE `subscreen-newgame.md`]
Fields (defaults captured from retail in brackets):
- First name, surname (free text)
- Gender [male] — decides the gender of prospective spouses
- World map [Standard Map] — or a custom map from the map editor (`Mapeditor.exe`)
- Home town [Luebeck] — any **Hanse town** on the map (12 on the standard map: Hamburg, Bremen, Rostock, Lübeck, Cologne, Stettin, Gdansk, Visby, Riga, Reval, Torun, Stockholm). Kontor towns (London, Bruges, Bergen, Novgorod) cannot be home towns [M p.14; MAP]. (conflict: [S-OLD] lists only six start towns; trust the manual + in-game list.)
- Starting year [1345] — later years mean bigger towns and more pre-built businesses; from **1350** the Hulk is available at the start. [M p.15]
- Level of difficulty [Shopkeeper] — five presets: Shopkeeper (very easy), Trader, Merchant, Councillor, Patrician (very hard). **Details** opens the per-aspect settings, each low/normal/high:
  - Trade: each step lowers sell prices about 10% and raises buy prices about 10%.
  - Reputation: how much effort raises standing.
  - Citizens' needs: how many different goods citizens need to be satisfied (and how fast towns grow).
  - Sea battles: ship manoeuvrability and cannon accuracy.
  - Pirate activity: number of pirates and how fast new ones appear.
  - Activities of the Prince: how often princes make demands; army size in sieges.
  - Start-up capital: 1,000 / 10,000 / 30,000 gold.
  - Number of ships: a snaikka, or a snaikka plus a crayer. (conflict: [S-OLD] says "high = two snaikkas"; trust the manual.)
- Objective [none] — None; Lord Mayor (within a time limit); Alderman (within a time limit); Balance of points (after a set time, highest score wins); Balance of wealth (after a set time, richest wins); Hanse population (ends when the world reaches a population). The first trader (human or AI) to meet the goal wins; you are then asked whether to continue. [M p.16]
- Game speed [very slow] — the only setting changeable later (in Options) [M p.15].
- Buttons: Back, Start.

### Multiplayer [M p.56–59]
Up to 8 players: hot seat (turn-based, "End Turn" replaces fast forward), LAN (TCP/IP), Internet (direct IP or the Ascman lobby tool, now defunct). Fast forward is disabled in multiplayer. Player-to-player offers and buying shares in other human players' companies only exist here. *(Measured, rd-sweep-multiplayer(-shares): all players' turns of a round are one day; offers need the other human to have an office in the town; a company sells at most 5-25 % at a time, and the shares reach "Buy shares" about five weeks later: `findings/multiplayer.md`.)*

### Victory, end and time limits
- Free game with objective "None": open-ended; the natural career end is being elected **Alderman**, after which there are Alderman-only actions (§2). There is no forced end date in that mode (no source mentions one).
- Objectives other than None and all campaigns have time limits, as above.

---

## 2. Career and politics

### Ranks [M p.43–44; WIKI]
Social rank is reviewed **at the start of each month**; a rank once gained is **never lost** (political offices can be lost at re-election). Ranks cannot be skipped [F-RANK].

| rank | manual requirement | notes |
|---|---|---|
| Shopkeeper | start | may join the home-town guild, take town-hall contracts — **retail correction (rd-town-notices):** Accept (0x5e7730) refuses while reliability merchant+0x22 < 20, which the daily pass 0x4f7bb0 steers toward 20 × home rank: a Shopkeeper never qualifies, contracts need Trader+ |
| Trader | wealth > 100,000 and "some citizens have heard of you" | |
| Merchant | wealth > 200,000, rising reputation | |
| Travelling Merchant | wealth > 300,000 **and member of the home-town guild** | |
| Councillor | wealth > 500,000, known to the poor and influential with the rich | votes in council, can propose motions, may trade with the Prince at the town gate |
| Patrician | wealth > 900,000, good reputation with **all** classes in the home town | Prince may ask you for goods on credit |
| Lord Mayor | elected (annually) by reputation in the home town | office, not a wealth rank |
| Candidate for Alderman | mayor + completed 2–3 Alderman missions | |
| Alderman | elected at the Hanseatic Diet (yearly) | highest office |

Caveats from players (conflict):
- "Wealth" is effectively **company value** (cash + ships + buildings + stock − debts) as shown in the statistics; one player was stuck at Travelling Merchant with a company value over 1.6 million because home-town reputation was too low [F-RANK].
- One player gives smaller, incremental thresholds (Trader 50k, then +100k, +200k, +400k, +800k–1M) **(1 src)** [F-RANK]. Trust the manual's absolute numbers, but expect reputation to be the real gate.
- What raises home-town reputation: selling goods the town lacks (most effective and profitable), employing workers, renting houses, feasts, church donations, guild membership (rich), fleet size, pirate hunting, outrigger duty. What hurts: buying up scarce goods, demolishing businesses, failed feasts, high loan interest, unpaid fines, a fleeing outrigger, being convicted. [M p.44]
- Reputation types: per class (poor / well-off / rich); local (deliveries, buildings) vs global (discoveries, pirate fights, fleet size); stable (discoveries, donated buildings, sunk pirates) vs transient (deliveries, feasts, employer/landlord/outrigger status). Also "reliability" (finish accepted missions) and an underworld reputation. [M p.44–45]
- Check reputation: left-click any citizen in town, or the trading office's **Personal** tab [M p.44].

### Family [M p.45; S-OLD]
After first successes, a marriage broker letter offers to find a spouse for a small fee. Accept → a letter with a candidate picture; **5 days** to agree. The wedding date follows; stock the feast goods in your trading office before the wedding day (market square rules). The dowry arrives the day after the wedding (can be large; [S-OLD]: one or two ships with goods **(1 src)**). Children raise standing. *(Measured, rd-marriage / rd-child: 14 days to agree, the dowry comes ON the wedding day; a child ≥ 279 days after the wedding, a 10-day lottery; this build's reputation rebuild has no child term.)*

### Councillor [M p.45]
Vote in council meetings (enter the council chamber in the town hall **only on the meeting day**). Propose a motion via Town hall > Town Info > Make offer/Propose motion. Contact the regional Prince at the home-town **gate**: sell him goods (bulk, low prices, raises his satisfaction), delivery agreements (never break them), see his mood under Gifts. An unhappy prince besieges the town.

### Lord Mayor [M p.46–47]
- Elected **annually**; the town hall's Town Info shows the current mayor, next election date, candidates with rank and reputation; you can decline candidature (upsets some people).
- Voting happens in the council chamber; the mayor has 2 votes, the Alderman 3.
- Mayor powers: town coffers (Donate Gold / Take Gold; view line items this/last month), build defence towers, hand weapons from the weapon smith, armoury troops, town walls. Four council motions: enlarge town walls, expand military (N units), change per-head tax, levy an extra tax on rich merchants. Motions need a council majority at the next meeting.
- Coffers in the red: no new defences, guards go unpaid and quit. Fix with Donate Gold or an extra tax.
- Armoury: create unit (needs workers like a business, 1 week training, one unit at a time, **5 weapons per unit**, bought from the coffers), dismiss unit (no confirmation).
- Monument: the town may erect one for a good mayor in at least the 2nd term.
- Player tips **(1 src each)**: have the biggest business in town and sell what it lacks; time church donations, a feast and bribes just before the election [F-MAYOR]; one player won 42 vs 28 votes mainly via trade [F-RANK]; vote a wall expansion about a year before your election so the old mayor pays for most of it [F-TIPS].

### Candidate for Alderman, Alderman missions [M p.47–48; S-OLD; F-ALD]
- As an established mayor you get a letter from the Hanse council. Visit the **Alderman's office** in the town hall of the current Alderman's home town. Complete **2–3 missions** (by difficulty) to be listed as a candidate.
- Mission types (manual: "new Hanse sites, rebuilding towns, pirates and overland routes"; [S-OLD] lists five):
  1. **Bring a town to prosperity**: grow a given town's population within about a year.
  2. **Found a new town**: about a year, reach **1,000** inhabitants. [S-OLD] estimate: about 1,200 bricks, 400 timber, 400 iron goods, 50 hemp, 200,000 gold; build order market hall, trading office, town hall, weapon smith, armoury, wall, then repair dock, roads, wells, tavern, church **(1 src)**. The town passes to the Hanse at the target size; you remain its manager (mayor-like rights) [M p.14].
  3. **Build an overland route**: deliver materials to a Prince at a town gate over 5–7 months; all four materials must keep flowing. Totals **(1 src)** [S-OLD]: Ladoga–Novgorod: timber 270, bricks 360, iron goods 90, hemp 180; Cologne–Bremen: 390/520/130/260; Stettin–Torun: 360/480/120/240. Afterwards both towns get a **barn**.
  4. **Hunt a notorious pirate**: tavern informers give the last location; black dots on the map; attack with an armed convoy leader.
  5. **Destroy a pirate hideout (nest)**: 1-month limit; about 8 mixed ships and 1–3 port towers; sink/capture/drive off all ships **and** destroy the towers; destroyed towers stay destroyed on re-entry. Reward: freed gold (about 100k to over 1M) plus captured ships **(1 src)**.
  Failing marks you unreliable. Players say missions only nudge you up the list; Hanse-wide reputation (supplying many towns better than rivals) decides [F-ALD].
- **Alderman** [M p.48]: re-elected yearly at the **Hanseatic Diet** (date/place in Town hall > Hanseatic Info; up to 4 candidates listed). Bribes count across all towns at the Diet.
  - Alderman can buy weapons in any town; can call an **extraordinary Diet** only after a reported town event (export taxes, extra taxes, warehouse looting, a town sending pirates). Measures: fine (paid by that town's mayor to the other towns' coffers), boycott (2 guard ships; no docking), blockade (no ship in or out), pirate-hunt convoy (1 warship + 4 escorts from traders). You may be asked to provide ships; refusing hurts reputation.

### Bribery and trials [M p.49; TIPS]
- Bath house: bribe influential citizens; each bribe holds for **the next vote only**. Council/mayor votes need bribed people from the home town; at a Diet bribes from all towns count. Bribed members wait for your vote and copy it; you have about **5 seconds** to vote *(measured, rd-council-meeting: no timer — the human votes any time on the meeting day; the AI votes trickle in over the day)*. In a mayoral election each bribe = **20% of the rich citizens' votes**.
- Trials: two bribes (the two judges) make you safe; the verdict weighs plaintiff, evidence and the two judges. [TIPS]: 35–40k per councillor, one bribe covers one charge **(1 src)**.

---

## 3. Core-loop UI

### Screen layout [M p.12, 19–20]
Main view (town view / sea map / sea-battle view) plus a right-hand panel: icon menu and title bar, **mini-map** (toggle town/sea), upper and lower toolbar (button bar), **selection window** (context menu of the selected object or entered building). Tooltips on hover. Right-click closes any open window (not movies).

- Title bar: cash (click the coin pile = **statistics**: Business overview, Competition, Town data, Town comparison), Chronicle (official news). Town view adds: population (click = per-class counts, beggars, satisfaction), town name, building count (click = **Own buildings** filter showing only yours). Sea view adds 4 buttons: ships in port, ships at sea, convoys in port, convoys at sea (each click cycles to the next one).
- Button bar: Ship overview (F6; arrow = jump, name = select; toggle weapons/trade info), **Fast forward** (F12; shows the map, runs until an event; any left click stops it), News menu (F7: official / personal / trade-offers filters; Del deletes the selected message), **Build menu** (town only), **Town gate / Leave town** (F8; town only), Options (in game: Save, Load, Exit plus display/volume).
- Mini-map icons: squares = ships/convoys (blue own, white AI, red other player, black pirates); red diamond = town without your office, blue diamond = with your office, diamond with blue dot = your ship in port, white frame = current town, blinking black diamond = storm *(not seen in rd-storm: the storm was a white cloud sprite on the sea map near an own ship, nothing on the minimap)*. Slow blink = selected ship; fast blink = event (docking, storm).
- Sea-map town icons (hover for text): famine, epidemic, fire, a missing good (e.g. beer), siege (port may be closed), convoy waiting to leave (blue own / red player / white AI), pirate outside the port or in it. Red dot = town, blue dot = home town, red with blue centre = you have an office there.
- Enter a town from the sea map: click the town's red button; works only with your ship docked or your office there, otherwise it only shows town info.

### Town view: action buildings [M ch.10; TIPS; S-OLD]

| building | what it offers | access |
|---|---|---|
| **Trading office (Kontor)** | tabs: Total (P&L, hire/fire **manager**), Stock of goods (stock, last week's production/consumption; "0" = your business produced nothing), Stock of weapons, Warehouse (required vs actual space; hire guards), Trading office (manager orders: buy up to qty at max price / sell down to qty at min price / **store** = protect from your own route ships), Personal (reputation, trend, children), Move (relocate home town here, costs money) | your own; needs reputation in that town to build |
| **Dock crane** | opens the **trade window** (also Space bar) for the selected ship/convoy, or for the office if nothing is selected; "Weapons" tab moves weapons office<->ship | ship in port or own office |
| **Market hall** | stock and prices, weekly production (incl. yours), weekly consumption (citizens + town businesses) | anyone |
| **Town gate** | the Prince: Presents (mayor, from coffers), Sell goods, Delivery agreements, Loans (credit on goods, Patrician+), Overland route (Alderman mission deliveries), War (mayor: attack, surrender, buy freedom) | Councillor+ for trade |
| **Barn** | overland transport between two of your offices: 10 carts x 1 load each per delivery, unlimited deliveries, pay for guards | towns with an overland route |
| **Tavern** | sailors (hire N; morale), captains (rare; hire onto a captainless ship in port), contract brokers (named traders from town-hall orders), ordinary trader (sells oversupplied goods, wants to rent storage), weapons dealer (illegal), pirates (hire), thieves (sabotage a competitor's office), informers (paid news: famine, shortages, pirates, sieges; arrives as personal news), travellers (paid passage with a deadline), **side room** (treasure maps, pirate bounties, escorts, transport, smuggling, storage rental) | ship docked in town; being seen with outlaws can get you charged |
| **Shipyard / repair dock** | repair (choose ships), build (snaikka/crayer/cog/hulk; materials from your ships/office else bought; red = town short), order list (cancel before start = 90% refund), repair list, **upgrade** (up to 2 levels: more weapon slots, less hold), rename | trading stations have repair docks only; river towns build only snaikka/crayer |
| **Weapon smith** | ship weapons (6 types: small/large trebuchet ("catapult"), small/large ballista, bombard, cannon), cutlasses; hand weapons (swords, bows, crossbows, muskets) for the mayor; priority column | needs your office in town; Alderman any town |
| **Money lender** | Take loan (up to 3 offers), Repay, Grant loan (up to 3 applicants; you set interest), Granted loans, Buy shares, Sell shares (multiplayer humans) | office or ship in town |
| **Guild** | Join (fee; cheapest in home town; rises with wealth up to about 75k [TIPS]), Auctions (ships/buildings; guild members only), Auction room (opens 1 day before; "Bid more"), public Convoys, Members, Goods trading centres (Mediterranean expedition map) | Hanse towns and Kontors |
| **Town hall** | Public notices (up to 5 accepted orders, Forward/Back, Accept order), Outrigger (who guards the port; pay offered), Town info (mayor, election date, candidates, accept candidature yes/no, propose motion), Hanseatic info (Alderman, next Diet), Council chamber (meeting days only), Cellar (flavour), Town coffers (mayor), Alderman's office | — |
| **Bath house** | bribes | — |
| **Church** | Pray; Feed the poor (deliver food from office/ship, then Donate: attracts beggars = workers); Donation for interior (reputation; fades if donations stop); Extend church (3 levels, shared donations) | — |
| **Market square** | organise a **feast**: grain, beer, wine, honey, fish, meat in your office the day before; about 1 load per 1,000 guests. [S-OLD] per 1,000 people: beer 50, wine 30, grain 10, fish/honey/meat/spices 5 each (barrels) **(1 src)** | — |
| **Competitors' trading offices** | list of rivals with offices in town; Make offer (multiplayer only) | — |
| **Harbour master** | all ships at anchor in town | — |
| **Arsenal / armoury** | train town guards (mayor) | — |

Citizens: click to hear their opinion of you and their needs. Travellers on roads say why they come or leave.

### Trade window [M p.12–13, 22; RE `trade-window.md`]
- Open: dock crane or Space (town view), or right-click a town on the sea map / mini-map with a docked ship selected. With an office in town a selection first asks town-trade vs office transfer (and Weapons).
- Shows parties and free capacity in barrels at the top; each good with town stock and **buy / sell price buttons**; right column: your goods with **average purchase price**. Bottom row: quantity per click (keys 1, 2, 3, 4; [MAP]: 1, 5, max); "Max" = everything. Each click on a price button executes one transaction of that size.
- Units: 1 load = 10 barrels. Bulk goods trade per load, valuable ones per barrel.
- Price moves with every unit: buying raises, selling lowers. Larger click quantity = averaged price shown.
- Nothing happens on click: no capacity or not enough cash. Goods vanished: you traded with the office, not the ship.

### Sea map, ships, convoys [M ch.7, 9]
- Select own ship: left-click (Ctrl for several, drag a box). Right-click water = sail there and wait; Ctrl+right-click = waypoint (up to 8); right-click a town = sail and dock (or open trade if already docked); drag the route line to bend it (e.g. around a storm). TAB cycles and centres own ships.
- Ship menu (when a ship is selected): goods overview, crew/captain view (crew, cutlasses, captain skills; **Pirate** button raises the Jolly Roger), deck view (weapons), convoy create/dissolve, **automatic trade**.
- Transfer between two own ships in the same port: select one, right-click the other (town view) → "Move crew" (sailors, captain, cutlasses).
- Blocked from sailing when: too few crew, overloaded, too damaged, morale too low, under repair, reserved for blockade/outrigger.
- Morale 0–4; restore by shore leave (do repairs at the same time). Ignored morale → **mutiny**: ship heads to nearest port, crew and much cargo lost.
- Convoy: needs a lead ship with damage < 50%, weapon strength ≥ 10 (display scale; retail field ship+0x120 ≥ 67 — probe-convoy 2026-11-14), crew ≥ 20 and a captain. Private or **public** (guild member; destination published 5 days; joiners pay you on arrival; dissolving with joiners hurts reputation). Join a rival's public convoy via the convoy button; leave any time.
- Expeditions (§5) need a convoy.

### Ship types [M p.27, 63]

| type | hold (loads) | weapon slots | crew | speed (kn) | manoeuvre | build cost incl. materials |
|---|---|---|---|---|---|---|
| Snaikka | 15–25 | 0–6 | 5–23 | 6 | 100% | 11,500–12,800 |
| Crayer | 28–35 | 0–10 | 8–31 | 6 | 90% | 24,400–26,000 |
| Cog | 45–55 | 8–18 | 10–55 | 5 | 100% | 22,300–23,500 |
| Hulk | 55–70 | 12–24 | 12–70 | 5 | 80% | 34,500–36,600 |

Full ships are about 15% slower. Snaikka and crayer can use rivers (Cologne, Torun, Novgorod are river towns). Materials: snaikka 7–11 timber, 3 cloth, 3 iron goods, 3 hemp, 20 pitch; crayer 12–16/5/5/5/30; cog 18–22/3/4/4/40; hulk 30–36/10/10/8/50. Upgrade per level: about 1,300 / 2,000 / 3,000 / 4,000 gold. Hold capacity grows with the shipyard's experience. ([S-OLD] gives crayer speed 7 **(conflict)**.)
Captain skills (0–5): sailing (up to +10% speed, +30% manoeuvrability), trading (up to about 10% better auto-trade prices), fighting (up to +30% damage). Needed for: auto-trade, convoy lead, outrigger; pirate captains. Captains are rare, most often in river towns [TIPS; F-MAYOR].

### Automatic trade route editor [M p.24–26; S-OLD; F-TIPS]
- Needs a captain on board. Ship menu > automatic trade. Add up to **10 towns** (drag to reorder). Per town a **Goods** button: per good choose buy from town / sell to town / load from office / unload to office, quantity (**-1 or Max** = all) and price limit (min sell, max buy). Goods order = priority (sell/unload top to bottom first, then load/buy top to bottom). Goods-window buttons: previous town, next town, set action for all, all max, all zero, undo, close.
- Per-town toggle: dock normally (default) / only dock for repairs (< 90%) or shore leave / skip town.
- **Activate** the route. It loops. File > Save / Load routes (they can be reused across games; missing towns/offices are dropped or substituted).
- Remembered last price per good (buy and sell separately).
- Quirks **(1 src each)**: a route with only one town (two stops in it) often fails to start [S-OLD]; add a skipped town as stop 1 to silence per-loop messages [F-TIPS]; the manager trades once a day [S-OLD].

### Warehouse, manager, production [M p.22–24, 37–42]
- Office holds **50 loads**; each **warehouse** +200 loads (land tax 280/week); overflow storage is rented expensively ([S-OLD]: 1 gold/load/day **(1 src)**). With 2+ warehouses hire guards against thieves.
- Build menu (button bar): Trading office (office, warehouse, 3 house classes), City buildings (road, well, mint, school, hospital, chapel; hospital and chapel only after the first wall expansion), Raw materials, Finishing, Fortification (mayor only). Materials come from your office/ships else the market. Building sites are highlighted; Back cancels.
- Each town has up to 5 builders, +1 per 5,000 inhabitants; jobs queue. Houses and public buildings only inside the wall; nothing outside the wall during a siege.
- Click your business: employees (current/max), weekly production/consumption, capacity, costs; **+ / −** change capacity; demolish or auction. 3 / 6 / 9 businesses of one type in a town give production bonuses ([S-OLD]: +5/10/15% **(1 src)**). Businesses draw inputs from your office; idle ones still cost wages and tax.
- Workers come from beggars; need housing. Houses: half-timbered (poor), gabled (well-off), merchant's (rich); rent level settable per class (3 levels).
- Winter (Dec–Feb): grain farm 2/3, hemp, winery, apiary 50% output; frozen ports in hard winters (mostly east).

Production buildings (per week at full capacity) [M p.40–42, 63]:

| business | output | input | wages/op. cost | workers | build gold + bricks/timber/iron goods(/hemp) | time |
|---|---|---|---|---|---|---|
| Iron smelting | 3.5 pig iron | — | 3,360 | 30 | 10,000 + 0/10/10 | 10 d |
| Fishery (whaling) | 5.2 fish + 28 whale oil | 10.5 salt, 0.5 hemp | 4,200 | 30 | 5,000 + 40/5/5/20 hemp | 3 w |
| Fishery (fish) | 7 fish | 14 salt, 0.7 hemp | 2,520 | 30 | as above | 3 w |
| Grain farm | 7 grain | — | 770 | 30 | 3,000 + 25/2/2 | 10 d |
| Hemp farm | 1.75 hemp | — | 770 | 30 | 3,000 + 25/2/2 | 10 d |
| Apiary | 14 honey | — | 1,470 | 30 | 3,000 + 40/10/5 | 3 w |
| Sawmill | 14 timber | — | 840 | 30 | 3,000 + 25/2/2 | 10 d |
| Sheep farm | 3.5 wool | — | 3,360 | 30 | 8,000 + 50/20/20 | 6 w |
| Cattle farm | 1.75 meat + 7 leather | 5 salt, 0.1 timber | 3,430 | 30 | 5,000 + 50/20/20 | 6 w |
| Winery | 14 wine | — | 2,940 | 30 | 8,000 + 50/20/20 | 6 w |
| Brewery | 49 beer | 0.5 timber, 1.2 grain | 1,820 | 30 | 5,000 + 40/5/5 | 3 w |
| Hunting lodge | 7 furs | 1/28 hemp, 0.3 iron goods | 5,040 | 30 | 8,000 + 40/10/10/10 hemp | 3 w |
| Pitch maker | 7 pitch | 0.7 timber | 385 | 15 | 1,000 + 10/1/1 | 5 d |
| Salt works | 35 salt | 3.5 timber | 910 | 30 | 3,000 + 25/2/2 | 10 d |
| Pottery | 14 pottery | 0.7 timber | 2,520 | 30 | 5,000 + 40/10/10 | 3 w |
| Weaving mill | 21 cloth | 2.1 wool | 3,080 | 30 | 8,000 + 50/20/20 | 8 w (table: 6 w) |
| Workshop | 21 iron goods | 2.1 timber, 2.1 pig iron | 3,640 | 30 | 8,000 + 50/20/20 | 6 w |
| Brickworks | 7 bricks | 3.5 timber | 385 | 30 | 1,000 + 10/1/1 | 5 d |

(The manual's §11.4 "building costs" include average material costs, the appendix lists gold + materials; numbers above use the appendix for gold.) Units mix loads and barrels in the manual; [S-OLD] says the production page actually shows **per-day** figures **(1 src)**.

Other buildings (gold + bricks/timber/iron goods, time): trading office 13,000 + 50/20/20, 6 w; warehouse 10,000 + 40/20/20, 3 w; half-timbered house 5,000 + 25/2/2, 10 d; gabled 8,000 + 40/10/10, 3 w; merchant's 8,000 + 50/20/20, 6 w; road 200 + 10/1/1; well 2,000 + 10/1/1; mint 25,000 + 80/50/50, 8 w (+50% rich); school 15,000 + 80/40/40, 6 w (+30% immigration); hospital 7,000 + 80/30/30; chapel 2,000 + 80/30/30; port/gate bombard 2,500 + 20/20/20, 6 w; cannon upgrade 4,000 + 50/20/20; pitch shoot 2,000 + 25/5/5; wall 200 + 10/1/1 per section. [M p.63]

---

## 4. Economy

### The 20 goods [M p.64; DATA strings.dat]
Beer, bricks, cloth, fish, furs/skins, grain, hemp, honey, iron goods (ironware/hardware), leather, meat, pig iron (iron ore), pitch, pottery, salt, spices, whale oil (train oil), wine, timber (wood), wool.
Meat and leather come from one business (cattle farm); fish and whale oil from fisheries. Spices are only imported (Mediterranean) and found in expeditions.

Demand by class [M p.14, 21]: poor — grain, beer, fish, timber, then pottery, oil, leather, wool. Well-off — beer, fish, wool, then meat, grain, timber, oil, cloth. Rich — meat, wine, cloth, then timber, furs, pottery, oil. Building materials: bricks, timber, iron goods, hemp; pitch for ships. Food shortage lasting long → **famine** (citizens die or leave).

### Price behaviour [M p.13, 21]
- Price = f(stock vs expected demand); each unit traded moves it. Balanced price (same in all settings) when stock covers demand for a few weeks; then buy ≈ sell price. Small buy/sell spread (< 10%) means plenty; avoid goods with a big spread.
- Market hall consumption is weekly; it counts citizens + town-owned businesses, **not** traders' businesses.
- Regular imports: salt, furs, wine from the hinterland to three towns each, spices to six towns [M p.26]; see the table.
- Town-owned (hidden) businesses have limited capacity; only traders add more.

### Who produces what (standard 24-town map) [DATA `Maps\Standard24.kef`, cross-checked: identical to S-PROD]
"Efficient" = cheap, high output (double icon on the map card); "inefficient" = possible but costly (single icon). Imports arrive periodically from outside.

| town | type | efficient | inefficient | periodic imports |
|---|---|---|---|---|
| Edinburgh | trading station | fish, iron goods, cloth | meat/leather, timber, pig iron, wool | — |
| Scarborough | trading station | beer, iron goods, timber, cloth, wool | meat/leather, bricks | — |
| London | Kontor | beer, meat/leather, cloth, pig iron, wool | grain | wine, spices |
| Bruges | Kontor | salt, wool, pottery, hemp | honey, grain, bricks | wine, spices |
| Groningen | trading station | grain, timber, bricks, hemp | wine, pottery | salt, spices |
| Cologne | Hanse town (river) | honey, wine, pottery | grain, meat/leather, timber, wool | spices |
| Bremen | Hanse town | beer, iron goods, cloth, bricks | grain, pig iron, wool | spices |
| Ripen | trading station | salt, pig iron, pottery, bricks, whale oil | grain, meat/leather, timber | — |
| Hamburg | Hanse town | fish, beer, grain, hemp | timber, pottery | salt, spices |
| Lübeck | Hanse town | fish, iron goods, bricks, pitch | grain, timber, hemp | wine, salt |
| Rostock | Hanse town | honey, grain, salt, pottery, hemp | meat/leather, bricks | — |
| Bergen | Kontor | iron goods, meat/leather, pitch, whale oil | timber, pig iron | furs |
| Oslo | trading station | timber, pig iron, bricks, pitch, whale oil | skins | furs |
| Aalborg | trading station | meat/leather, timber, pig iron, whale oil | pottery, bricks | — |
| Malmö | trading station | meat/leather, cloth, wool | honey, timber, pig iron, bricks | furs |
| Stockholm | Hanse town | iron goods, timber, pig iron, whale oil | meat/leather, pottery | — |
| Visby | Hanse town | honey, cloth, wool, pottery | grain, bricks, hemp | — |
| Stettin | Hanse town | fish, beer, grain, salt, hemp | timber | — |
| Gdansk | Hanse town | beer, grain, meat/leather, pitch, hemp | wool | — |
| Torun | Hanse town (river) | honey, meat/leather, timber, wool, pottery | skins, grain | — |
| Riga | Hanse town | skins, fish, honey, salt, pitch | timber | — |
| Reval | Hanse town | skins, iron goods, grain, salt | meat/leather | — |
| Ladoga | trading station | skins, fish, grain, pig iron, hemp | honey, timber, wool | — |
| Novgorod | Kontor (river) | skins, beer, meat/leather, timber, pitch | honey, pig iron, bricks | — |

Notes: the standard map file names 40 candidate sites; 16 are unused on the 24-town map (Newcastle, Boston, Haarlem, Harlingen, Flensburg, Stavanger, Tönsberg, Göteborg, Naestved, Ahus, Helsinki, Rügenwald, Königsberg, Memel, Windau, Pernau). Some of these are probably the sites offered for **founding towns** (one player founded Windau [F-ALD]). A custom map or a campaign can differ. In game: click a town on the sea map or the statue on the market square to see its goods.

### Price reference points (player-reported; vary with difficulty and season)
- Iron goods: buy ≤ 300–330, sell ≥ 375–400 [TIPS; BLOG]. Skins: buy ≤ 800 (Riga/Reval/Novgorod), sell about 1,250 [BLOG]. Beer: buy ≤ 40, sell 46–60. Cloth: buy 220–250, sell 275–350. Pig iron: buy ≤ 900–950, sell ≥ 1,100–1,200. Fish: buy ≤ 550, sell 600–650. Meat: buy ≤ 950, sell 1,200–1,400. Leather: buy ≤ 270, sell ≥ 345. Whale oil: buy ≤ 90, sell 110–120. Wine: buy ≤ 260, sell 290–350. Spices: sometimes 168 in Bruges/London/Cologne/Scarborough, low demand. Timber about 65–75, grain 100–155, honey about 150, pottery about 250 [TIPS; BLOG]. All **(player-reported)**.

### Early-game money recipe (Lübeck start) [TIPS, mostly 1 src]
1. Start in Lübeck (iron goods + pitch + bricks + fish; central). Day 1: with the ship selected, buy 20–30 iron goods (≤ 330) and 5–10 wine (≤ 260).
2. Hire a manager in the Lübeck office: buy iron goods up to 60 at ≤ 300.
3. Build one pitch maker (outside the wall; keep inside space for workshops) and set the manager to buy 10 timber at ≤ 65. (Optional; the manual advises against early production in general.)
4. Sail to **Stettin**: sell iron goods (≥ 400), buy 30–50 beer (≤ 40). Then **Malmö**: sell remaining iron goods, buy cloth (≤ 220) and pig iron (≤ 900). If < 5 loads of pig iron, continue to **Aalborg** (pig iron, about 10 leather ≤ 270, 2–3 meat ≤ 950, 5–10 whale oil ≤ 90). Return to Lübeck, unload into the office; manager sells pig iron ≥ 1,100, beer ≥ 46, leather ≥ 350, meat ≥ 1,200, whale oil ≥ 120 (this also feeds Lübeck and your reputation there).
5. Example: a full snaikka of iron goods (150 barrels) costs about 45k and sells for about 60k across Rostock/Stettin/Gdansk/Torun (+15k per run).
6. At 50–60k cash join the Lübeck guild (fee rises with wealth). Build/buy a 2nd snaikka (needs iron goods, cloth, timber, hemp, pitch). Look for captains in every tavern, especially Torun, Novgorod, Cologne.
7. Expand: northern circuit Stockholm (buy iron goods) → Visby → Riga → Reval → Ladoga → Novgorod (sell iron goods; buy skins in Riga/Reval/Novgorod); automate it once you have a captain and an office in Stockholm.
- Other cheap reputation and cash: sell spices/bulk goods to the Prince at the gate once Councillor; town-hall contracts for wine, wool, cloth pay well [TIPS].
- Supply sizing formula **(1 src)** [S-OLD]: barrels to ship = ((weekly need − weekly production)/7) × (2 × travel days + 2).

### Scaling up: what the 2026-11-16 research added (see also `tools/drive/PLAYBOOK.md`)
- **Measured with rd pilot [RE]:** one crayer trading the western Baltic (Lübeck, Rostock, Stettin, Gdansk, Torun, Malmö,
  later Hamburg / Bremen / Cologne) took 30k (12 Jul 1345) → 370k cash (3 Nov 1345), company value 406k, promoted
  Trader on the way; reputation 9.85 then gated Merchant (needs 12). Company value grows far faster than reputation.
- **Reputation terms [P3M, 0x4F7BB0]:** company value and fleet capacity add at most 5 each (÷ 100,000); tenants: count ×
  rent factor (none 1.0 / low 0.62 / normal 0.42 / high 0.23 / very high 0) × 0.003; church donation 0.0003 per gold
  (≤ 12,000 a fill); feeding the poor: the goods' value × 0.0003; **granting a loan: amount / 80,000 × {very low 4, low 3,
  normal 2, high 1, very high 0}**; a successful bribe amount × 0.0001 (≤ 3), failed −2; guild +1; crimes −1..−8.
  The tenant / church / bribe numbers match our measurements (economy-records.md).
- **Loans granted [P3M]:** the borrower's safe repayment sum by rank 5k (Shopkeeper) .. 30k (Patrician) in 5k steps; above
  it the default chance ≈ 75 × ((repayment − safe + 1250) / 1250) / 1024; repayment capped at 65,000.
- **Ships [P3M 0x52B2C0]:** price = base + structure markup (900 small .. 600 hulk) + a yard utilization markup + the
  materials. Base by quality 0/1/2: snaikka 7,650 / 8,200 / 8,800, crayer 18,260 / 18,720 / 19,890, cog 16,560 /
  16,500 / 17,490, hulk 22,968 / 23,040 / 24,840. Hold (loads) by level 0–3: snaikka 15/19/23/25, crayer 28/31/34/35, cog
  45/48/52/55, hulk 55/59/65/70. The cog is cheaper than the crayer for ~1.6× the hold. A hulk is offered after ~2 cogs
  were ordered [GS, 2 src]; orders level the yard (build time snaikka 98 → 45 days, hulk 224 → 77 at the top) (1 src).
- **Captains [P3M; F-MAYOR]:** ~2 in a tavern at a time; trade skill discount 2 × (xp // 43) %, capped 10 % at xp 215.
  **Dismissing a captain sets your sailor reputation to 0 — below 4 no sailors can be hired** (recovers +1 per tick to
  20). Auto-trade captains buy one unit at a time (their average price exceeds the limit).
- **Production [GS; F-PROD, 2–3 src]:** pays less than trading until many ships move its goods; worth it for iron goods
  (Lübeck: unit cost < 260–270 with cheap pig iron + timber from Aalborg / Oslo, sells 400+), wine, skins, beer, pig iron;
  rarely bricks / pitch / hemp / salt / pottery. Build only what you cannot buy at your limit. ~4 beggars per worker;
  land tax is paid on idle buildings; build the next house at 80–90 % occupancy.
- **Automation [F-PROD, 3 src]:** a stationary route (one town twice with a skipped town between) is the strongest
  automatic trader; a manager: reserve a week of inputs, lock it from routes, buy quantity = the stock cap. Hubs: a Malmö
  warehouse served six Baltic towns with 15–18 ships (1 src).
- **Bribes [P3M 0x529E20]:** the expected bribe = 500 × (rand % 11 + 4 × factor[rank] + 16), doubled if the councillor is
  already bribed: ~8–13k for a Shopkeeper .. 38–43k for an Alderman. Each councillor is at the bath 7 % of the time.
- **Storage beyond the office (conflict):** 1 gold per load per day [S-OLD] vs per barrel per week [GS]: leave surplus
  aboard an idle ship.
- **Pace data [forum, 1 src]:** trade only, 5–6 ships growing to 11: 1.5M company value by month 10, ~2.0M at 12 months.
  Start supplying the home town ≥ 8 months before a mayor election.


---

## 5. Events and other systems

### Pirates and sea battles [M ch.13; TIPS; S-OLD]
- Ships have a view radius and a smaller attack radius. Right-click an enemy (with a ship selected) to approach and attack.
- At battle start a popup asks whether to fight **manually**; a few seconds, else **auto-resolve** (result message; battle icon on the map). Battles in a port are always manual.
- Manual battle view: select ships; right-click an enemy = sail into firing position automatically; right-click water = steer there; rope notches in the deck view = sail 0, 1/4, 1/2, 3/4, full (PgUp/PgDn). Buttons: Select all ships, **Capture** (board to take the ship; Ins), **Plunder** (board to take the most valuable goods; Del), **Flee** (Home/Pos1), **Quit** (when all enemies flee) or **White flag** (End).
- Weapons: trebuchets are better at long range (less than half damage close), bombards/cannons best up close; balance types. Weapons can be destroyed. Above 20% damage a ship loses speed, manoeuvrability and hold. No goods are lost in battle. Crew below minimum → limp to port. Boarding is decided by crew size, cutlasses, morale. After capture, split crew via right-click on the captured ship.
- White flag: only if you have not fired yet; you lose cargo but keep the ships. You cannot take it back.
- Convoy attacked: only attackers and the lead's armed ships fight; lead sunk = convoy dissolved.
- Pirate hunting needs no captain; pirates flee when outgunned. Named pirates (e.g. Habakuk Beneke) roam; informers give their position. [TIPS] loadout for an upgraded (level 3) crayer: 2 small + 4 large catapults, 28 cutlasses, 28 sailors, empty hold **(1 src)**. Tactics: keep the wind behind, hit and turn, kill enemy crayers first, board when you outnumber them, with several enemies sink all but one then capture it.
- Hire a pirate (tavern): give him one of your ships with crew but **no captain**; 50%+ of the booty is yours; area: near the town or the whole Hanse. If caught you pay.
- Be a pirate: armed ship + captain, out of sight of towns and ships, crew menu > Pirate. Illegal; witnesses or escaped victims lead to charges; capturing is punished more than plundering; when caught you lose ship, goods, booty, reputation and the captain is jailed for months.

### Town attacks [M p.53–55]
- **Land siege** (unhappy Prince or mercenaries): town cut off from the hinterland; businesses outside the wall stop; deliveries during a siege give big reputation. Mayor at the gate: Attack (sortie), Surrender (looted, defences intact, cowardly), Buy freedom (amount unknown, depends on town size; a derisory offer ends talks). Attack sequence: ram vs gate, trebuchets vs towers, archers, swordsmen. Town loses → coffers looted, traders asked for extra tax. Town wins → mood jumps.
- **Sea attack**: only attackers, the town's outriggers and the 3 port tower slots fight; no ship can leave; 30-day immunity after a plunder. An outrigger (an armed ship + captain posted via the town hall) is paid daily by the coffers; a fleeing outrigger costs reputation.

### Other events [M p.15, 18; DATA]
Famine, epidemic/plague (hospitals, chapels, wells, roads lower the risk), fire (wells help), sieges, frozen ports, storms (stationary, damage ships; captains avoid them), drunken crew (wine on board drunk, morale −5 for days), "plundering hordes" at the home town, kobold scares (morale/desertion), sieges 2–3 times a year in random towns that an office holder can avert by meeting the Prince's demand. Event videos can be toggled in Options.

### Missions and contracts [M p.33, 35; DATA; S-OLD]
- Town hall **public notices**: timed delivery orders (wine, wool, cloth, beer, grain, timber are typical [TIPS]); up to 5 at once; some involve meeting a named broker in the tavern. Failure lowers reliability.
- Tavern side room / letters (internal mission list): drunken crew, rotten ship, plundering hordes, hide goods, wedding, storage tenant, goods buyer, donations, smuggler, transport order, competition fight (sink a rival's ship), destroy a pirate (3–10k bounty; reach the place within 15 days), treasure map (pieces, up to 1,000 gold), traveller ("taxi": several towns, faster = more pay), kobold, escort, patrol (paid per attack), accusations, burglar, pirate, plus historical events by year (1305–1669) and multiplayer contests (reputation race, sailing race, goods swap, map).

### Loans [M p.26, 34; S-OLD]
Up to 3 loans; repay fully or partly in any town where you have a ship/office. Lending: you set interest; defaulting borrowers can be impounded (hurts reputation). [S-OLD] **(1 src)**: interest compounds weekly; missed payment → 10 days notice; the lender seizes gold then office goods (goods on ships are safe).

### Expeditions [M ch.14; S-OLD]
Select a **convoy**, click the sea arm at the south-west of the big sea map → expedition map. Up to 4 destinations (known town or coast to search); goods to sell, gold to take; per-good on/off for buying; order: **Explore** (longer, finds more), **Trade** (better prices), **Contracts** (seeks a trade contract; one per expedition). 12 Mediterranean towns per game, placed randomly (trading posts trade more than harbour towns). Risks: wear, storms, pirates taking the gold. A letter reports the result. Discoveries give lasting Hanse-wide reputation. [S-OLD] **(1 src)**: exploring takes about 3 months; explorer captain sailing ≥ 4; load ≤ 75%; a "secret location" (the Americas) is reachable with a level-3 hulk and a sailing-5 captain at the far west of the expedition map.

### Military and guards
Mayor-only: armoury units (needs 5 hand weapons per unit in stock, workers from beggars, 1 week training; cap tied to the wall level per [S-OLD]); towers (bombard → cannon), pitch shoots, wall.

---

## 6. Full-playthrough plan (free game, objective None)

Durations are **(est.)** from the sources' hints: game speed normal = 60 s per day, very fast about 20 s per day [M p.17]; rank checks on the 1st of each month; mayor elected yearly; the intro campaign expects Patrician within 4 years.

Recommended settings for an agent: Lübeck, start year ≥ 1350 (hulks), difficulty Shopkeeper or custom low, capital 30,000, two ships, objective None (or Alderman with a long limit). Save often (Options > Save) before battles, elections and missions.

| # | milestone | what to do (UI) | rough time |
|---|---|---|---|
| 0 | New game | Main menu > Single Game, set fields, Start. Pause, inspect the town (click market hall, statue, citizens). | day 0 |
| 1 | First profitable runs | Recipe §4: crane/Space trade, F8, right-click towns, sell, buy. Hire the Lübeck manager. Keep Lübeck supplied with beer/fish/grain. | months 0–3 |
| 2 | Guild + 2nd/3rd ship | Join the Lübeck guild at about 50k. Order snaikkas at the shipyard; hire sailors in the tavern; look for captains everywhere. | months 2–6 |
| 3 | Trader (100k) | Automatic route with the first captain; open offices where reputation allows (sell scarce goods there first). | months 3–9 |
| 4 | Warehouses, offices in 3–5 towns | Hubs Lübeck / Stockholm / a North-Sea town; managers buy/sell; town-hall contracts. | year 1 |
| 5 | Merchant (200k), Travelling Merchant (300k + guild) | Upgrade a crayer, arm it, hunt a pirate; donate to church; first feast. | year 1–2 |
| 6 | Production | Workshops (iron goods), breweries, pitch/brickworks in the home town; build houses for workers; schools/wells. | year 1–3 |
| 7 | Councillor (500k) | Trade with the Prince at the gate; vote in council; marry when offered. | year 2–3 |
| 8 | Patrician (900k) | Keep all three classes supplied; employ many; donate. | year 2–4 |
| 9 | Lord Mayor | Before the election: feast, church donation, bath-house bribes, sell shortage goods; vote in the council chamber on election day. Then coffers, walls, towers, troops, taxes. | year 3–5 |
| 10 | Alderman candidate | Wait for the Hanse letter; visit the Alderman's office; do 2–3 missions (pirate hunt, overland route, found a town, prosperity, pirate nest). Supply many Hanse towns. | year 4–7 |
| 11 | Alderman | Win the Hanseatic Diet (bribes from all towns count); then call extraordinary Diets, impose fines/boycotts/blockades, run pirate-hunt convoys. | year 5–8 |
| 12 | Endgame | Expeditions, Mediterranean contracts, monuments, keep re-election. | open |

### Feature checklist (exercise each at least once)
Menus: Tutorial parts 1–5 · every campaign/scenario (7) · Single Game with Details changed · each objective type · Load Game (single and campaign tabs; Delete Game) · Options (resolution, colour depth, details, weather, volumes, game speed, event videos, tooltips, convoy display, autosave) · Credits · Exit · in-game Save/Load.
Views: town view · sea map · mini-map toggle (F5) · ship list (F6) · news (F7; three filters; Del) · leave town (F8) · fast forward (F12) · statistics (4 tabs) · chronicle · own-buildings filter · inhabitants panel · weather (rain, snow, frozen port).
Buildings: trading office (all 7 tabs incl. Move) · dock crane trade (ship, office, office-ship transfer, weapons) · market hall (3 tabs) · town gate (presents, sell, delivery agreement, credit, overland route, war options) · barn · tavern (every character type + side room) · shipyard (repair, build each of 4 types, order list, repair list, upgrade ×2, rename) · weapon smith (ship weapons, cutlasses, hand weapons) · money lender (6 functions) · guild (join, auction a ship, bid in the auction room, convoys, members, trading centres) · town hall (notices, outrigger, town info + candidature + motion, Hanse info, council chamber vote, coffers, Alderman's office) · bath house (bribe) · church (pray, feed poor, interior, extend) · market square feast · competitors' offices · harbour master · arsenal/armoury · build menu (each category incl. fortifications) · demolish / auction a business · house rent levels.
Ships: select/multi-select · waypoints · route drag · crew transfer · convoy (private, public, join, leave, dissolve) · automatic route (all 4 actions, max, priorities, skip/repair-only flags, save/load) · mutiny avoidance · repair.
Combat: auto battle · manual battle (sail notches, capture, plunder, flee, quit, white flag) · pirate hunt · hire a pirate · raise the Jolly Roger · port defence/outrigger · sea attack on a town · land siege as mayor (attack, surrender, buy freedom) · pirate nest.
Politics/social: each rank 1–9 · marriage and children · trial with bribes · mayor election · council motions (4 kinds) · coffers donate/take · Alderman missions (each type) · Hanseatic Diet · extraordinary Diet measures (fine, boycott, blockade, pirate-hunt convoy).
Economy/events: town-hall contract · tavern trader offer · informer · traveller · treasure map · smuggling · storage rental · loan taken/repaid/granted · expedition (explore, trade, contract) · famine, epidemic, fire, siege relief deliveries · school, mint, hospital, chapel, well, road, monument.

---

## 7. Controls, hotkeys, hidden UI facts [M p.11, 17–18, 62; MAP]

| input | action |
|---|---|
| Left-click own ship / building | select; shows its menu in the selection window |
| Left-click action building | enter it |
| Left-click foreign object / citizen | info / opinion |
| Left-click mini-map | jump view |
| Left-click water | deselect |
| Drag box / Ctrl+click | multi-select ships (also Ctrl+click names in lists) |
| Right-click water (ship selected) | sail there and wait |
| Ctrl+right-click water | add a waypoint (max 8) |
| Right-click town on sea map/mini-map | sail and dock; if already docked: open trade; with no ship selected and your office there: trade window |
| Right-click own ship (another selected, town view) | crew/captain/cutlass transfer |
| Right-click convoy (ship selected, town view) | add ship to convoy — **not in retail** (probe-convoy: it opens "Move sailors"; join via Create convoy → "Join convoy X") |
| Right-click enemy ship | attack |
| Right-click any window | close it (not movies) |
| ESC | close window / options menu (skip intro) |
| Arrow keys, screen edge | scroll |
| `+` / `-` | faster / slower game speed |
| Pause | manual: stop/resume time; [MAP]: "extremely slow motion" (conflict; test it) |
| F5 / F6 / F7 / F8 / F12 | mini-map toggle / ship list / news / leave town / fast forward |
| Space | open trade window |
| 1, 2, 3, (4) | trade quantity per click ([MAP]: 1, 5, max) |
| TAB | next own ship, centre on it |
| Del | delete selected message |
| Enter | multiplayer chat |
| Battle: Space or Num-0 | fire |
| Battle: PgUp / PgDn | more / less sail |
| Battle: Ins / Del | capture (seize) / plunder (loot) |
| Battle: Home (Pos1) | flee |
| Battle: End | white flag / quit ([MAP]: "board") |

- Fast forward runs until the next event; any left-click stops it. Pausing still lets you give orders [M p.11].
- Game speed: Options or the new-game screen; normal = 60 s per game day, very fast about 20 s [M p.17]. Internals: three speed modes, fixed tick accumulator [RE `game-world-tick.md`].
- Popups (event letters, battle prompt) pause or interrupt play and must be dismissed [RE `live-probe-harness.md`].
- Resolutions 800x600, 1024x768, 1280x1024; 16/32-bit [M p.17]. Coordinates in our rhost scenarios use the 1280x1024 client.
- Save/Load: list on the right, single vs campaign toggle on the left, short description, Load / Delete Game [M p.16]. Autosave every N minutes up to 30 (Options). Single-player saves live under `save\Ein\` in the install dir; save members are named `Save_Ein\` / `Kam\` / `Mehr\` (single / campaign / multiplayer) [RE `save-game-format.md`].

---

## 8. Known bugs and quirks (GOG / late patch)

- Message-queue crash: opening Messages and switching message type can crash and corrupt queues; workaround: set that type to "always delete" for a few minutes [F-TIPS] **(1 src)**.
- The tavern "patrol a route" side-room job triggers that crash about half the time [F-TIPS] **(1 src)**.
- Escort missions out of Gdansk crashed one player's game [TIPS] **(1 src)**.
- One-town automatic routes often do not start [S-OLD] **(1 src)**.
- Production page shows per-day values despite the label; stock is tracked in fractions [S-OLD] **(1 src)**.
- Black screen at start (Binkplay intro): add `/nointro` (readme). Win10 "resolution 800x600x16 could not be initialised": run `P3Setup.exe`/`P3HardwareSettings.exe`, GOG registry fix, compatibility mode (GOG/Steam forums). The GOG build ships a DirectDraw→D3D9 wrapper (`ddraw.dll` + `dxcfg.exe`/`dxcfg.ini`) that takes over the window [RE `gog-ddraw-wrapper.md`].
- Version numbering differs between retail, Steam and GOG (Steam forum). Our save-format work cross-validated against a retail 1.51 autosave [RE `save-game-format.md`]; which patch level the GOG exe corresponds to is not documented in any source we found.
- Manual vs map card disagreements: Pause key behaviour; trade-quantity keys (1–4 vs 1/5/max); End key (white flag vs board).
- Manual typo: weaving mill build time 8 weeks in §11.4 vs 6 weeks in the appendix.

## 9. Long-game technique (2026-12-22)

- **Routes:** several consecutive stops in the same town let one visit sell, then unload, then load; order stops
  sell -> deposit -> buy; goods are drag-sortable. A skipped (-) town as a stop silences the per-round message; R =
  repair below 92 % [S-ADV]. A ship can sit and fill up with: skipped town, buy town, skipped town, buy town [F-GOG].
- **Managers:** a minimum "stored" quantity protects inputs from route ships; the manager trades once a day, so put the
  route's sell before its deposit [S-ADV].
- **Hub layout:** a central warehouse town; transport routes (office <-> office, no trading) apart from trading routes
  [S-ADV].
- **Housing:** the AI builds a house when a class is about 95 % full; build at 90-93 %. Rent level trades money for
  reputation [S-ADV].
- **Feast goods per 1,000 guests** (conflict with [S-OLD]): beer 20, wine 20, honey 10, grain 3, fish 2, meat 2 barrels
  [S-ADV].
- **Ship weapons:** small catapult against hulls / long range, small ballista against sailors / short range, large ones
  against towers; only cutlasses help boarding (about 1 per sailor or more; 20 weigh one unit) [S-ADV]. Cannon and
  bombard appear after the yard has had many orders or repairs [S-ADV].
- **Pirate hunting:** a pirate that outruns the hunter can be slowed by letting it plunder a loaded bait ship, then
  catching it [F-GOG]. A ship "sees" only 2 others, so own ships close together can hide a pirate; spread the hunters
  [S-ADV].
- **Being a pirate:** attack only with no other ship in view; an escaped victim reports you on docking [S-ADV]. Good
  grounds: the Novgorod and Torun rivers, the islands between Lübeck and Aalborg [S-ADV].
- **Town raids:** like a sea battle against the port tower(s) and outriggers; an undefended town is taken at once; the
  loot is the town coffers and barrel goods; recognised raiders are banned from trading with the town for weeks (the
  office still works, the manager cannot trade) [FANDOM Piracy]. Two level-3 cogs + a crayer are about the minimum
  against one bombard; an outnumbering unarmed hull fleet drawing fire also works (1 src each).
- **Pirate hideout:** a black dot appears near the marked place; about 8 ships and 1-3 towers, ships first; leaving and
  re-entering keeps the ships' damage, damaged towers are repaired, destroyed ones stay down [FANDOM Pirate_Hideout].
- **Lord Mayor timing:** vote a wall expansion about a year before your election so the old mayor's coffers pay most of
  it; a finished wall can bill 150k+. "Expand military" passes more easily while the town is under attack [F-GOG].
- **Marriage:** the broker asks 3,000; candidates differ in how much citizens and councillors respect them; declining
  brings another broker months later [S-ADV].
- **Buying an AI merchant's house (bug):** as a guild member, click an own house, then double-click the AI's house:
  the Auction button appears [S-ADV] (1 src).
- **Tavern "patrol a route" jobs** can crash the game through the message queue: save first [F-GOG] (2 players).

## Gaps (not found in any source)
- Exact rank formula (how company value and per-class reputation combine); exact vote counting for mayor elections.
- English in-game names of the Alderman missions and their exact parameters; the full list of town-founding sites.
- Exact Pause-key behaviour in the GOG build (test in rhost).
- Score formula for the "Balance of points" objective.
