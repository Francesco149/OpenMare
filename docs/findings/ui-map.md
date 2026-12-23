# Retail UI map — what is where on screen (for rd drivers)

Coordinates are GAME coordinates (what `rd look` PNGs and `rd text` show; click them with `cg:X,Y`). The menus draw
800x600 (the desktop shows them ×1.6 with 32 px bars), the game 1280x1024 (game = client). Each row: the screen, the
element, its position, how it was found (probe run / scenario), and the state that tells the screen is up.

## Main menu (800x600, sprite entries)

| element | game coords | found |
|---|---|---|
| Single Game | 330,288 | rd 2026-11-13 (t1) |
| version text "V1.1" (right-aligned) | 780,570 | rd text |

## Game settings (800x600, labels / values are text)

| element | game coords | found |
|---|---|---|
| Start | 687,561 (text "Start" centred at 689,553) | rd 2026-11-13 |
| Back | ~525,561 (picture) | look |
| values column (centred) | x 625: name 624,117 / surname 624,143 / gender 625,177 / map 625,225 / home town 625,263 / year 625,297 / difficulty 625,363 / objective 625,435 / speed 625,501 | rd text |

## In game (1280x1024)

| element | game coords | found |
|---|---|---|
| top bar: town name (centred) | 498,3 | rd text |
| top bar: money | 1056,3 | rd text |
| top bar: date (right-aligned) | 1250,3 | rd text |
| "Game speed: …" notice | 8,53 | rd text |

## Trade window — "Trading goods" (1280x1024; probe-first-purchase, 2026-11-13)

Opened with **Space** in the town view with no ship selected: the town ↔ the player's Office (Kontor). Header
"Luebeck 3501 [barrel] 0/500 Office" (the number after the town fell by one per barrel bought: meaning unknown).

| element | game coords |
|---|---|
| columns: goods name / town stock / BUY price button / SELL price button / office stock / average price | x 380 / 422 / 476 / 532 / ~598 / ~694 |
| rows: beer first, alphabetical English, 20 px apart | y 352 (beer) … 612 (salt) … 712 (wine), 732 (wool) |
| quantity buttons 1 / 5 / 50 / Max | (444,772) / (~478,772) / (~512,772) / (~553,772) |
| close (X) | 649,772 |
| last transaction total | ~440,764 |

Buying = click a row's buy-price button: the quantity selected moves from the town to the office.
- Rows' click centres are about text y + 7 (salt buy (476,619), sell (532,619)). The selected quantity button is drawn
  blue; the hand-and-coins total (364,763) shows the total for the hovered buy / sell button. The top-bar money counts
  up toward the real value over ~20 frames: read `money`, not the picture. (probe-sell-goods)

## Ships and the sea map (probe-first-voyage, 2026-11-13)

| element | how / game coords |
|---|---|
| select (+ centre on) the player's ship | **Tab** in the town view; the ship panel on the right: name (1028,359), town / capacity / load / free at x 1246, cargo list from y 443 |
| trade window with the ship selected | **Space**: town ↔ ship ("Luebeck 3771 [barrel] 20/180 Hero in the Sun"); ship column x 598, price column x 677 |
| sea map | **F8** from the town view (western Baltic): Lübeck 494,546 · Rostock 587,521 · Hamburg 416,588 · Stettin 759,590 · Malmö 694,255 · Bremen 327,636 · Groningen 175,588 · Ripen 308,283 · Cologne 171,905; top bar: four ship / convoy counters at x 166 / 367 / 568 / 779 |
| send the selected ship | **right-click** a town on the sea map (panel: "0 days → Rostock"); right-click it when docked = its trade window; left-click = enter its town view |
| game speed | **keypad +** (`k:107`) / keypad −: very slow → slow → normal → fast → very fast; notice "Game speed: X" at (8,53) |

Lübeck → Rostock in a crayer: ~201 sim ticks (~64 undocking + 72 at sea + 64 docking), 0.79 game day.

### Sea map geometry (2026-11-16, rd market / rd pilot)

- **Town dots** = the first coordinate pair of the static town record: `0x6ddb90 + 0x34 * row`, row = `u8 0x6de4b8[town]`
  (pairs at +0x00, +0x08, +0x10, +0x18; +0x20 = the harbour approach). **screen = dot − S** (S = the map scroll; 1 px
  per world unit). The view is x 0..996, y 41..~1000. S is not a plain pair in RAM (searched): rd derives it from the
  labels.
- **Town name labels** are drawn every frame for ALL towns, off-screen too (5 shadow copies x±1 / y±1): the 2nd copy =
  dot − S + a per-town offset (`LABEL_OFF` in `tools/drive/pilot.py`, e.g. Lübeck (−15, −8), Malmö (14, −17)). The
  median over towns of `dot − label + offset` = S, robust to a panel or message repeating a town's name.
- **Minimap** (the sea map's, x 1032..1268, y 50..255): a left click at m scrolls to S = (690, 706) + (9.233, 7.92) ·
  (m − (1150, 200)), clamped at the map edges. A click ON a town's minimap dot enters that town's view.
- **Names** `[0x6dda00 + 4·town]` (indexed by town id, not the static row; "Luebeck" spelled so). **Sea distances:**
  a towns × towns byte matrix at `[GAME_WORLD+0x6c]` (Lübeck: Rostock 1, Malmö / Stettin 2, Gdansk 3, Stockholm 5, Hamburg
  6 — around Jutland, Novgorod 9). Crayer days per port call (docking + trading) ≈ 0.3 + 0.75 · d (rd pilot, 50 legs: d1 1.09, d2 1.78,
  d3 2.53, d4 3.43, d5 3.96).
- **Selection:** `[0x6ce6d0]` (ui_menu_ship_get_selection@0x4885a0's object): +0xac kind (0 none, 1 ship), +0xa0 → a record whose u16 +0 = the
  ship id (`sel_kind`, `sel_ship`). Tab cycles the player's ships in the town view (126 → 109 → 126 with two ships in
  Lübeck); on the sea map Tab does nothing. After a ship docks the sea map stays up; right-click the docked town = its
  trade window for the selected ship.

## Lübeck town view: buildings (probe-buildings-tour, 2026-11-13; save:9186aa9b3eef = the tour's in-game save "tour")

Move the view by clicking the minimap: **centre** `cg:1145,118` (market square, old town), **east** `cg:1180,105`
(harbour). **Right-click anywhere closes** the open window (with its sub-dialogs); building windows also have an X at
689,775 (trade 649,772). A building's menu is in the right panel, buttons centred x 1150 at about text y + 7.
`parch_open` = 1 while a window is open; `parch_vt` says which (vars.json).

Centre view:

| building | click | window | offers (right panel, x 1150) |
|---|---|---|---|
| Market hall | 500,310 | Market hall | Stock of goods 411, Production 438, Consumption 465 |
| Church | 345,450 | Church | Pray 411, Feeding the poor 438, Donation 465, Extension 492 |
| Town hall | 870,360 | Town hall | Notices 409, Outrigger 431, Town info 453, Hanseatic info 475, Council Chamber 497, Town hall cellar 519, Town Coffers 541 |
| Guild | 820,500 | St. Jacob's Guild | Join 411, Auctions 433, Auction hall 455, Convoys 477, Members 499, Goods trading centres 521, Trade Contracts 543 |
| Bath house | 710,550 | Bath house | Have a bath 484 |
| Trading office (yours) | 350,260 | Trading office | Total 411, Stock of goods 433, Stock of weapons 455, Warehouse 477, Trading Office 499, Personal 521, Move 543 |
| Competition | 260,310 | dialog "Traders in this town" | Send offer 498,573 |
| Barn | 340,700 | Barn | Land trade 484 |
| Market square | 480,420 | dialog "Announce celebration" (5 Aug 1345, cost 1027) | Announce 498,605 (right-click = cancel, free) |
| Town information | 690,480 | dialog "Information about Luebeck" | population, Lord Mayor, production lists |
| Town gate | 790,720 / 50,860 | Town gate | "You must be a councillor…"; Presents 464, Goods for sale 486, Delivery agreements 508, Loan 530, Overland route 552 (only with an overland mission: rd-alderman). Presents (mayor): + 578,697 (1,000 / click), − 439,697, Give 497,737 |
| Harbourmaster | 60,120 | dialog "Ship overview Luebeck" (top) | Sort by Name 386,186; X 728,186 |
| Trade (dock crane) | 530,240 | Trading goods (= Space) | — |
| Houses | 200,430 … | right panel only, no window | size, owner, dwelling counts |

East view:

| building | click | window | offers |
|---|---|---|---|
| Tavern | 790,270 | Ratskeller | Trader / Sailors (464) / Weapons dealer / Pirate — who is present varies |
| → Sailors | 1150,464 | Hire sailors | < 481,576 > 523,576; ship arrows 371/623,666; Hire 497,736 |
| Money lender | 470,450 | Lender | Take out loan 411, Repay 438, Grant 465, Granted loans 492, Buy shares 519, Sell shares 546 |
| Arsenal | 555,390 | parchment "You have to be Lord Mayor…" | X 667,690 |
| Weapon smith | 690,310 | Weapons smith | Ship's weapons 468, Hand weapons 495 |
| Shipyard | 700,510 | Shipyard | Repair ship 481, Building contract 501, List of contracts 521, List of repairs 541, Improve ship 561, Ship's name 581 |
| Harbourmaster (lighthouse) | 765,215 | Ship overview | — |
| Trade cranes | 590,465 / 395,610 / 190,510 | Trading goods | — |

**Options / saving:** the gear icon at 1245,285 opens the 800x600 Options screen (game speed −/+ at ~520/732,378);
Save game `cg:368,561`; on the Save screen the name field has focus (`rd type`), Save `cg:670,542`; the game returns
to the town view within ~200 ticks.

## Trade window modes with a ship selected (probe-ship-office-transfer, 2026-11-13)

Tab, then **Space**: the window opens in Town ↔ Ship mode. Four mode buttons in the right panel at x 1150: Town ↔ Ship
(y 457) · **Ship ↔ Office (y 480)** · Town ↔ Office (y 503) · Weapons (y 530). Switching mode resets the quantity to 1.

| element | game coords |
|---|---|
| Ship ↔ Office header | "20/180 Taggart [barrel] 5/500 Office" (ship left, office right) |
| columns: Goods / Ship / Loading / Office / Ø-price | ship x ~430 |
| move Office → ship / ship → Office | `<` x 476 / `>` x 532 on the good's row (same rows as the trade window); no money moves |
| quantity 1 / 5 / 50 / Max | (444,772) / (478,772) / (~512,772) / (553,772) |

- **Max buy is clamped to what you can afford** (the 0x52f3e0 solver's case): iron goods, town 111 barrels, Max price
  shown 457 avg → bought 85 barrels at avg 350, money 29,882 → 121. A 1-unit buy you cannot afford (613 > 121) does
  nothing, no message. With Max selected the Buy column shows the average over the whole Max quantity.
- A new game's ship shows "20/180" loaded with an empty cargo list (crew / provisions, not goods).

## Options, Save, Load screens (800x600; probe-save-load, probe-month-boundary, 2026-11-13)

The gear (1245,285) opens Options; the sim pauses while it is open. At very fast speed allow ~100 ticks before the
first click (a click 60 ticks after the gear did nothing).

| screen | element | game coords |
|---|---|---|
| Options | Load game / Save game / Cancel / OK / Quit | 209,561 / 368,561 / 527,561 / 687,561 / 209,505 |
| Save | name field (focused) / Back / Save | ~600,150 / 499,542 / 670,542 |
| Load (in game or main menu `cg:290,370`) | save rows from y ~140, name at x 428, file date+time at 583 | click `cg:450,146` (first row) |
| Load | Single player / Campaign tabs | 207,480 / 206,521 |
| Load | Load (grey until a row is clicked) / Back / Delete savegame | 670,542 / 499,542 / 207,402 |

No confirm dialogs. The world swaps 2 iterations after Load (money, date, tick, stock, game speed all restored; the view
centre is not); the town view is drawn ~15 frames later; the music-fade worker blocks savestates ~250 ticks.

## News (F7) and event popups (probe-month-boundary, 2026-11-13)

| element | game coords |
|---|---|
| filter icons (row y 317) | Official 1045 · Personal 1092 · Trading information 1140 · Help/config ~1187 · X ~1235 |
| list (right panel) | title 1150,359; rows from y 391: date x 1023, subject 1091, town 1245; click a row = the letter |
| event popup close (X) | 680,724 — a popup (e.g. "Beneke has struck again") stops the world (`ticking` 0) and ends fast-forward |

The month change itself produces no letter. The tax bill (office tax + sailors' wages) is weekly.
Speeds: see `ms_per_tick` / `speed_mode` / `ff_ms_per_tick` in vars.json; **F12** = fast-forward (~26 frames/day).

## Ship menu, automatic route, tavern (probe-auto-route, 2026-11-13)

| element | game coords |
|---|---|
| ship menu row (ship selected) | y 318: Goods 1042 · Crew 1080 · Deck 1127 · Create convoy 1168 · (grey) 1210 · **Auto trade 1250** (grey without a captain; a star by the crew count = captain aboard) |
| Auto trade panel | "Trade route" · File 1160,451 · **active** tick box 1240,451 (ticking it sends the ship to stop 1 at once) |
| stop rows | from y 471, 20 apart: town 1088 · Goods 1184 · X 1240; "Select town" on the row below the last stop; the current stop's number is red |
| "choose town" list | names alphabetical at x 860 from y 313, 17 apart (click ~880, y+7); ends Visby, "none"; X 1030,783 |
| goods editor "Automatic maritime trading in TOWN" | rows beer y 331 … wool 711 (20 apart); action 426 (cycles --- → buy → sell); amount − 462 / value 493 / + 556; price − 614 / value 645 / + 682 |
| goods editor bottom | < 328,771 · > 371,771 (prev / next town) · set-all 426 · Max 488 · 0 531 · Undo 614 · X 665,771 |
| tavern menu | centred x 1150 from y ≈ 444, 22 apart; the panel slides in over ~20 ticks (look before clicking) |
| hire captain dialog | Hire 497,736; ship arrows 371 / 623, 666 |
| Torun | tavern 270,470 · Competition 190,610 · Town Hall 580,370 · Market hall 740,470; on the sea map 231,658 after the minimap click 1215,215 |

A new game's ship has no captain; Lübeck's tavern has none. Captains at the start: Torun (19), Cologne (5), Novgorod
(23) (`town_tavern_head`, `persons` in vars.json). Lübeck → Torun ~2 days at very fast.

## Money lender (probe-loan, 2026-11-13)

| element | game coords |
|---|---|
| Lender (east view) | 470,450; menu x 1150: Take out loan 411 · Repay 438 · Grant 465 · Granted loans 492 · Buy shares 519 · Sell shares 546 |
| "Take out loan" | title 506,290; text from 335,483, offers at y 513 / 533 / 553 — click one (~420,535, turns blue); Take out 497,736 (grey until chosen); X 689,775 |
| "Pay off loan" | "You have the following debts outstanding" 335,483; debt rows from y 533 — click (450,540), then Pay off 497,736 |

A new game's lender often has no offer on day 1 ("At present, I cannot offer you a loan." = the 3 offer slots are
empty, `lub_offers`); a few ticks of fast-forward fill one. Offer shown "3550 at 9 weeks period. The repayment amounts to
4672 (weekly interest 3.1%)"; repaying early still costs the full compounded sum. Refusals in 0x51ce80: −1 bad payment
history (merchant +30), −2 "mountain of debts"; > 3 loans: "You should pay off a loan first" (0x5b36e0).

## Shipyard, sailors (probe-shipyard, 2026-11-13)

| element | game coords |
|---|---|
| Shipyard | 700,510, clickable in the EAST view (minimap `c:1180,105` first); panel "The shipyard is free." / "will be free on …"; X 689,775 closes the whole shipyard |
| "Commission building contract" (501) | type name 595,343; prev / next type 318,440 / 668,440; stat row y 506 (capacity 328 · big 381 · small 441 · speed 495 · crew 542 · days 615 · labour 667); materials from y 553 step 20 (required 419 · stock 503 · buy 569 · cost 646); total 305,671; **Execute 497,736** |
| "List of contracts" (521) | Date 335 · Trader 435 · Type 605, rows from y 390; Cancel contract 497,736 (90 % refund only before any hull is built) |
| naming popup at delivery | field 497,525 (click it before typing) · Name 498,576 |
| "Hire sailors" (tavern 1150,464) | tavern count 434,569 · ship count 568,569; < 481,576 / > 523,576 (one sailor per click; no fee); ship 497,638, arrows 371 / 623 at 666; "N (min - max)" y 676; Hire 497,736 |

Lübeck 12 Jul 1345 builds snaikka 12,977 (70 days) / crayer 27,290 / cog 26,485, no hulk; paid in full at Execute
(materials bought from the market raise the next price). Promised 20 Sep, delivered 13 Aug with a popup "Snaikka
finished". 0 sailors: "The ship cannot sail because there are not enough crew members." (X 632,577).

## Construction menu, a business (probe-production, 2026-11-13)

| element | game coords |
|---|---|
| Construction menu (hammer) | 1165,285 (bar: News 1125 · Leave town 1205 · Options 1245) |
| category icons y 318 | trading office 1048 · municipal 1097 · raw material 1146 · finishing 1195 · fortification 1243 (nothing for a new player) |
| list | right panel x 1150 from y 408, 22 apart (click text y + 7); finishing: Workshop 408 · Brickworks 430 · Pitchmaker 452 |
| "build X" panel | total cost, time, per material need / stock / buy; back 1150,572; green tiles = allowed sites |
| placing | the ghost's anchor tile is ~40 px BELOW the drawn tile: the Brickworks went in at 383,770 (green tile drawn ~383,730). Ghost tint `u32(u32(0x6e51ac)+50892)`: 0xB4FFFFFF valid, 0xFF808080 not |
| business panel | click the building (395,700); capacity − / + 1168,460 / 1239,460 (1 % steps) |

Lübeck's lists: trading office (Warehouse, Half-timbered / Gabled / Merchant's House), municipal (Road, Well, Mint,
School, Hospital, Chapel), raw material (Fisherman's house, Grain farm, Sawmill, Hemp farm). Brickworks: 1,000 + 1,043
materials, 5 days, 2,010 bricks/day from 1,005 timber/day taken from the Office; "Total cost per week: 385".

## Weapons, tavern people, convoy, Improve, route goods editor (probe wave 4, 2026-11-14)

| element | game coords |
|---|---|
| Weapon smith "Ship's weapons" (1150,468) | title 506,290; columns Smithy 504 · Buy 538 · Sell 596 · Office 635; rows small catapult ~392 · small ballista ~448 · large catapult ~500 · large ballista ~552 · bombard ~604 · cannon ~656 · Cutlass ~704 (52 apart); **click the Buy price to buy one** — it goes to the OFFICE; X 689,775 |
| Weapon smith "Hand weapons" (495) | greyed for a new player (mayor only) |
| Trade window, Weapons mode (1150,530) | Ship ~422 · `<` 476 (office → ship) / `>` 532 · Office 598 · Ø-price 694; rows bow ~355, carbine 375, crossbow 395, sword 415, Cutlass 435, small catapult 455, small ballista 475, large catapult 495, large ballista 515, bombard 535, cannon 555; quantity 1 / 5 / 50 / Max at 444 / 478 / 512 / 554, y 772 |
| Deck view (ship menu 1127,318) | right panel: crew / cutlass icons y 415; deck diagram 1030–1270 × 480–580 |
| Trading office "Stock of weapons" (462) | Goods 467 · Stock 567; rows from y 528, 20 apart (bow … cannon, Cutlass); zero shows blank |
| Tavern menu (Lübeck, day 1) | Trader 444 · Sailors 466 · Weapons dealer 488 · Pirate 510 (x 1150); entries shift up 2 px once the trader is gone. Torun: Sailors 437 · Captain 459 · Informer 481 · Weapons dealer 503 · Pirate 525 |
| "Talk to trader" | **Accept offer 497,736** → "Where should the goods be delivered?" `<` 371,666 · Office 497,658 · `>` 623,666 → **Load goods 497,736** |
| "Talk to weapons dealer" | ship chooser `<` 371,587 / `>` 623,587; columns Type 401 · Trader 439 · Buy 501 · Sell 561 · Ship 623; rows sword 656, bow 676, crossbow 696, carbine 716 (click Buy: one onto the SHIP's cargo, wares 20–23) |
| "Talk to pirate" | ship chooser y 666; "all the Hanse" 391,736 · "before Luebeck" 603,736 |
| hire captain | "He demands N as daily wage" 355,543; Hire 497,736 |
| "Create convoy" (ship menu 1168,318) → "Chooses an action" | option row ~380,536 ("Form private convoy" / "Join convoy NAME"); OK 500,565 (grey until chosen); X 647,565 |
| refusal "Convoy cannot be formed" | text 419,473…; requirement icons ~430–520,560–580; X 567,640 |
| convoy side panel | "Convoy NAME" 1054,359; members Ship 1028 / Type 1134 from y 467 (lead = one flag, member = two) |
| "Move sailors" (right-click ANOTHER own ship in port, even a convoy) | captain row y 517, crew row y 555, cutlass row y 593, arrows < 468 / > 530; X 683,607 |
| Shipyard "Change ship's name" (581) | name field 523,592 (click, backspace ×20, type); **Change name 497,736** |
| Shipyard "Improve ship" (561) | stats y 506 (capacity 328 · big 381 · small 441 · hp % 490 · crew 532 · days 615 · labour 667); level − 451,541 / + 543,541; materials from y 583; **Upgrade ship 497,736**. Repair / Improve are greyed (silently) when no ship qualifies |
| Route goods editor (route panel Goods 1184,466 / 486) | "Automatic maritime trading in TOWN" 498,273; columns Goods 352 · action 426 · Amount 496 · Price 648; rows beer 331 … 20 apart … wool 711; action cycles `---` → buy (blue ←) → sell (orange →); holding +/− autorepeats (~0.23 per tick) |
| Options → Save | name field pre-filled with the last name (`cg:600,149`: `k:end`, backspaces); the first Save click sometimes does nothing |

Prices, Lübeck 12 Jul 1345: small catapult 329 / sells 164, small ballista 492, large catapult 818, large ballista
1,307, bombard 1,796, cannon 2,285, cutlass 100 flat; dealer sword 296, bow 235 (rise per purchase). The tavern
trader's price is for the whole lot (15 loads timber for 562, from the town's stock into the Office).

## Convoy trade window, Kontor manager (probe wave 5, 2026-11-14)

| element | game coords / notes |
|---|---|
| sea map, left-click own convoy icon | "Ship overview TOWN": rows Ship 267 / Type 380 / Status 440 from y 153, 20 apart; the arrow at 247 selects that ship ALONE (not the convoy); Sort by 386,218; X 727,218 |
| convoy select (town view) | left-click the convoy's ship sprite in the harbour (Rostock 285,390) → panel "Convoy NAME" 1054,359 · capacity 1246,359 · goods load 1246,383 · weapon load 1246,408 · members from y 474 |
| trade window, convoy selected | Space (the first Space after selecting is sometimes ignored: press again), or right-click the docked town on the sea map. Header "TOWN N" 468,307 (N = the town's total stock in barrel-equivalents) · "load/cap LEADNAME" 528,307 (red near full) · columns Goods 380 · Town 422 · Buy 476 · Sell 532 · **Convoy** 598 (sum over members) · Ø-price 677 |
| mode buttons, convoy in a town with your office (x 1150) | Town ↔ Convoy 457 · Convoy ↔ Office 480 · Town ↔ Office 503 · Weapons 530 (grey for a convoy); none without an office |
| Trading office → Total, no manager | "Employ administrator" 497,766 → "… A manager costs 10 per day." → Employ 391,766 · Cancel 603,766; hired: "The trading office administrator receives 10 per day.", Dismiss 497,766 |
| Total tab | balance rows y 408–538 (Rental income, Costs of loan, Land taxes, Trading Office, Manager (Stage N), Other, Total); week x 535, Prognose x 635. The shown Total leaves out the Manager line |
| Trading Office tab (1150,499) | rows beer 356 … wool 736, 20 apart (click text y + 7); action button 404 (--- → buy ← → sell → ---); qty − 439 / value 469 / + 527 (1 barrel per click); store toggle 548; "max"/"min" 588; price − 599 / value 629 / + 677; X 689,775 |
| "Talk to pirate" | ship name 497,638; capacity / hull % / crew 437 / 496 / 555 at y 676; `<` 371,666 · `>` 623,666; "all the Hanse" 391,736 · "before Luebeck" 603,736 · X 690,775 → "The pirates take the Snaikka NAME and set sail." |
| letters | top-right banners do not open them: F7 → Personal 1092,317, rows y 398 / 414 / 430 (x ~1110); letter X 616,705 |
| sea map flags | blue own · white foreign merchant · **black + number = a pirate convoy**; ~1 px per world unit, recentred on the selected ship |
| chase / attack | right-click an enemy sprite (`ship_follow` = its id); right-click water = sail to open sea (dest 0xff); left-click a foreign ship = spyglass panel (name 1028,359, owner 1028,379) |
| "Sea battle" popup | text ~355,512 · Steer manually 476,592 · X 625,592 · auto-closes after ~492 ticks; `parch_vt` 0x66bdd0 |
| bar icons y 285 | Ship overview 1045 · fast-forward 1085 · News 1125; News → Personal rows from y 398, letter X 583,657 |

## Tavern menu, Grant loan, letters (probe wave 11, 2026-11-14)

| what | where |
|---|---|
| tavern menu (x 1150) | rows from y 437, 22 apart, in this order when present: Trader / broker, Sailors, Captain, Informer, Traveller, Weapons dealer, Burglar, Pirate, Side room — click ~7 px below the text y; X 689,775 closes the tavern |
| informer / traveller / burglar / side-room dialog | the action button ("Buy information" / "Accept order" / "Distribute order" / "Escort") at 497,736; traveller ship chooser < 371 / > 623 at y 666 |
| taverns, default town view | Rostock "The Stiff Breeze" 270,560 · Aalborg "Pils Cellar" 474,801 · Visby "Kobold" 290,880 |
| Grant loan (money lender) | applicant rows y 543 / 593 / 643 · Offer loan 497,736 · interest − 431,534 / + 563,534 · Confirm 497,736 |
| the default letter | impound 424,752 · release 549,752 · X 647,752 (the due-day letter arrives as a banner: F7 → Personal) |
| Options → Save game | cg:368,561, only once the Options screen is fully up (~60 ticks after the gear click) |
| weapon smith panel | slides in: "Ship's weapons" at 1150,397 settles at 1150,468 after ~30 ticks |

## Statistics, chronicle, inhabitants, news (probe wave 12, 2026-11-14: rd-views-survey)

| what | where / state |
|---|---|
| top bar | population + face 55,14 → inhabitants panel (vt 0x66aba0) · "Own buildings" 960,12 (u8 0x6c3ffc) · coins 1040,10 → Statistics (vt 0x66fc28) · hourglass 1270,12 → Chronicle (vt 0x66bdd0, shared with the sea-battle popup / letters) |
| Statistics tabs (y 318) | company 1055 · competition 1105 · town data 1170 · town comparison 1235; each tab's menu at x 1150 from y 421, 27 apart; X 723,763 |
| company → overview | periods at y 741: 4 weeks 328, 3 / 6 / 12 months 449 / 570 / 691; graphs: periods at y 608, legend x 344 y 638–704 |
| Goods Supply | Office 486 · Market hall 555 · buy price 655; → 295, < 418, Choose town 510, > 603 (y 763) |
| chronicle | scroll 830,105 / 830,917, X 817,961 |
| News (F7) | Del deletes the OPEN letter; rows u16 0x6cca2c, selection u16 0x6cca32 |
| F6 ship overview | vt 0x66ecf8; column toggle 668,186, X 728,186 |

State behind them: the player's statistics history `[0x6dfcac]` (a 32-entry daily ring of 112-byte entries, index
u16 +2: +8 company value f32, +12 cash, +16/+20 wages, +28/+32 goods sold / bought, +36 trading tax, +40 rent, +44
repairs, +48 building, +52 ship building, +56 bonuses, +60 misc income, +64/+76 misc spending, +68/+72 autotrade; a
24-entry long-term ring at +6280); company value = merchant +0x46c; per-town history records `[[0x6dfca0]+4]` (0x204 bytes;
+0x1e0.. the weekly rich / wealthy / poor / beggars snapshot); the chronicle pool `[0x6dd730]` (600 × 16 bytes: +0 date,
month bit 0x80 = a chronicle entry, +4 link to the previous, +6 town, +7 type — 0x55 election: votes +12 / cast +14, 0x0c
guild join, 0x0d new office, 0x2a pirate plunder), newest = u16 0x6dd738.

## The expedition dialog (probe wave 15, 2026-11-16: rd-expedition)

Select the convoy (click its ship sprite), F8, scroll the sea map south-west (minimap 1040,250), **right-click** the
brown arrow at (93,850) (a left click deselects). Dialog "start expedition" (`parch_vt` 0x679458):
- Chart 298–698 × 330–480 (lit = known coasts; a red dot = a known town; elsewhere = "coast"); chart X 684,471.
- "Chosen location" / "Demand for goods" / "Offer of goods" lines at y 530 / 554 / 578; buy checkmarks for the two
  offered goods 431,587 and 581,587.
- A destination: click the chart, then a slot — 1st 333,623 · 2nd 533,623 · 3rd 333,647 · 4th 533,647; each slot's
  Goods button (463 / 663 × 623 / 647) shows that town again.
- Gold − 340,731 / + 460,731 (500 per click); the order button 573,731 cycles Trade → Contracts → Explore; "let's go"
  498,755 (grey until a destination is set); dialog X 678,767.
- The result letter: F7 → "Trade information" (1140,318) → row "Expedition".


## Town info, bath, coffers, letters (probe wave 16, 2026-11-16: rd-mayor)

- **Town info** candidate list: text rows y 526 / 542 / 558 / 574 at x 335 (the player's own name is listed like the
  placeholders — Georg Stromberg in this world); Candidature Yes 580,665 / No 636,665; Make offer 497,729.
- **Bath house** (710,550 in the centre view): Have a bath 1150,461; citizens listed from 1150,488. Bribe dialog:
  − 439,619 / amount 496,619 / + 574,619 (1,000 per click), Bribe 497,729.
- **Church donation:** + 574,619 (500 per click), Deliver donation 497,729.
- **As mayor, Town hall:** Town Coffers 1150,541 (enabled for the mayor only; the first click after entering the town
  hall drew an empty picture, a second opened the window). Council Chamber stays grey except on meeting days.
- **Coffers** ("Balance from 1st X to date"): rows at x 335, y 470..582 (personal + land taxes, extra taxes, donations
  and withdrawals, guard upkeep, walls / towers, outrigger ships, sieges, other), Total y 614, Available y 646; Last
  month 497,697 · Donate gold 391,729 · Take gold 603,729. Take-gold dialog: − 340,737 · amount 390,737 · + 460,737 ·
  OK 603,737.
- **Letters (F7):** tabs at y 317 — Official 1048, Personal 1092, Trading information 1140, Configure 1185; rows from
  y 391 (x ~1110). The election result is an Official letter (votes per candidate).
- **Election popup:** parch_vt 0x66e7f0, "You are a Lord Mayor", X at 680,724.
- **Save** from Options: "Save game" `cg:368,561` sometimes needs a second click after the Options screen appears.

## Route editor details, business panel, move sailors, repair (probe wave 16, 2026-11-16: rd-production-chain)

- **Route editor:** a stop's action cycles `---` → Buying from town → Selling to the town → Transfer from office →
  Transfer to office. **Trap: the bottom `0` button (531,771) zeroes ALL goods' amounts at that stop** (their actions
  fall back to `---`). `Max` (488,771) acts on the selected row only = the row whose action / + / − was clicked last
  (clicking the good's name does not select it). Price + / − = 1 per click (~0.23 per tick held).
- **Route File** (File 1160,451): name list ~900,528, Load 872,575, Save 921,575, Delete 972,575 — Save + Load copies a
  route to another ship.
- **Move sailors** (right-click another own ship in port): captain arrows 468 / 530 at y 517, crew y 556, cutlasses
  y 594, X 668,606.
- **Shipyard Repair:** red arrows 318 / 668 at y 440 browse ships; name 605,440, days 615,506, cost 667,506, Repair
  497,736. A ship under repair has no ship modes in the trade window.
- **Business panel:** "Businesses of this type" 1079,400, status 1067,427, workers "30 (max. 30)" 1066,454, capacity
  − 1168 / % 1195 / + 1239 at y 454, cost 1040,481, production line y 501.
- **Positions:** sea-map minimap dots Aalborg 1116,142, Ripen 1104,174, Stockholm 1184,97. Aalborg view after a
  minimap entry: office 280,495, smelter 120,290, tavern 474,801; Lübeck: office 170,285. Tavern menu rows shift by a
  row between days (Sailors y 437 vs 457): read `rd text` first.
- In-game save names: `rd type` drops '-' and names cap at 12 characters ("productionch").

## The expedition chart, Edinburgh (probe wave 16, 2026-11-16: rd-expedition-trade)

- **Chart pixel ↔ chart coords** (`0x534a40`): px = 298 + 1.8868·x − 350.9, py = 330 + 1.8868·y − 30.2. Click targets
  (the grid point nearest each town): Pisa 500,351 · Nizza 475,351 · Palermo 523,404 · Neapolis 590,415 · Izmir
  623,398 · record 6 492,388 · 5 513,370 · 2 421,385 · 0 356,373 · 11 440,417 · 10 690,438.
- **Dialog:** gold + held (`ld:460,731 .N lu:`) climbs ~0.24 steps of 500 per tick (100k ≈ 850 ticks); one click on
  the order button = Trade → Contracts; buy checkmarks 431,587 / 581,587 (on by default; only for named towns — a
  "coast" slot's Goods button is grey); "Chosen location" reads "coast" for an undiscovered spot.
- **Edinburgh:** tavern "The Caledonian" 585,650 (menu x 1150: Sailors 417, Captain 439, Informer 461, Weapons dealer
  483, Pirate 505, Side room 527); sea map: minimap 1075,147, then the town dot 99,422. Hire captain: Hire 497,736,
  ship chooser 497,638.
- **Trade window, Weapons mode** (1150,528): rows y 452 + 20·k (small catapult … cannon), `<` office → ship x 476.
  Weapon smith "Ship's weapons": Buy column x 538, rows 389 / 441 / 493 / 545 / 597 / 649 / 701.
- **F7 letters:** rows y 398 + 16·k at x 1110; the body is not in `rd text` (only `rd look` shows it); 1140,318
  closes the panel.

## Mayor / Alderman screens (probe wave 17, 2026-11-16: rd-mayor-term, rd-alderman)

| what | where |
|---|---|
| Town Coffers (mayor) | Donate gold 391,729; + 460,737 (10,000 / click); OK 603,737 |
| Fortification (towers) | Construction (hammer 1165,285) → Fortification 1243,318: Port bombard 415, Port cannon 437, Gate bombard 459, Gate cannon 481, Pitch shoot 503 (x ~1150); click the green site tile ITSELF (no 40 px offset) |
| Arsenal (Lübeck east view 555,390) | select a row first (Town watch 340,452, rows 20 apart), then Form unit 429,669; Dismiss 567,669; X 667,690 |
| Make offer (motion) | Town info 1150,453 → Make offer 497,729 → Expand military 497,643 → Confirm 497,729 |
| Council Chamber vote | "Accept the motion" click spot 380,602 (≈ 8 px below the text origin); Cast vote 497,737 |
| Cologne | sea-map dot 502,905; town hall 600,330 → Alderman's office 1150,563 (below Town Coffers 541); gate 240,790 (200,430 after Tab) |
| Alderman's office | < 391,736 · Accept order 497,736 · > 603,736 · X 689,775 |
| Overland route panel (gate) | rows y 619 / 639 / 659 / 679 (timber / bricks / iron goods / hemp), "->" x 550; amounts 1 = 525, 5 = 560, 50 = 594, Max = 636 (y 736); X 689,775 |
| Bremen | sea-map dot 505,636; gate 600,990 |

After `rd pilot` the view is often another town: F8 → minimap 1124,208 (Lübeck) before town-hall coordinates.

| Town gate during a siege | "The town is being besieged by mercenaries."; Attack 1150,484 · Surrender 506 · Buy freedom 528. Attack → "Order an attack" 497,736. Buy freedom: + 578,697 (1,000 / click), confirm 497,737; accepted from a seeded sum in [10·pop, 15·pop) (33,000 at pop 2,251); under half of it the talks end and the assault goes on |
| Town gate building in a town view | click the gatehouse itself (390,420 in the view after minimap 1170,150; 390,540 when soldiers stand before it) |
| Pitch shoot ("Arm town gate") | the ghost stays dark and sits above-left of the pointer: click about 40 px BELOW the green strip at the gate |

## Alderman's office, Hanse Day, weapon smith gate (probe wave 19, 2026-11-17: rd-alderman-powers, rd-pirate-hideout)

- Town hall (Lübeck view 870,360) → Alderman's office 1150,563. Main page "Meetings" (text 335,474); **Tasks / Meetings
  toggle 497,766**. Tasks: pager < 391,736 / Accept 497,736 / > 603,736 (y 729 on some texts — read `rd text`).
- With a town event: the line at 335,514 (click 450,521) → the advisor's line at 335,650 → measures: no action
  359,714, small fine 497,714, moderate fine 636,714, large fine 359,736, Boycott 497,736 ("Pirate fleet" when the
  offender is not a town), Blockade 636,736.
- Hanse Day: the Council Chamber is enabled that day: Accept 380,650, Cast vote 497,737 (no timer).
- Bath house bribe of a councillor: 35,000 refused ("What am I supposed to do with this pittance?…"), 60,000 taken.
- Hamburg weapon smith (no office) at 640,630 in the view entered from the sea map: both tabs greyed.
- Hideout: after discovery a sea-map right-click INSIDE the hideout icon box sends the selected convoy to the exact
  site (open-sea clicks land a few units off). Tab cannot select a convoy: click the lead's sprite; with a member
  selected a right-click asks "Should the ship X leave the convoy?". Battle popup → Steer manually 477,593, Select all
  1042,285, Ins = capture.

## Multiplayer screens (rd sweep-multiplayer, 2026-12-22; 800x600 menus, `cg:`)

| screen | controls |
|---|---|
| main menu → Multiplayer | 295,323 |
| Multiplayer mode | connection: Hotseat 198,446 · Network 198,488 · Internet 198,530; Create 575,135 · Join 575,185 · Load 575,235 (greyed until a connection is picked; Join not for hot seat); Back 572,561 |
| Game settings (create) | names 625,126 / 625,152; World map 625,233 (list: Standard Map, **Standard24**; row 450,147+20k, Load 670,543); Home town 625,263 (map, left-click a town); Details 625,405; OK 688,561 |
| Lobby | slot markers 381,113+28k (hot seat: selects the slot to edit; net host: open / not available); First name 215,406; Name 214,433 (click, `k:end (k:back .2)x14`; `t:` loses capitals: `kd:shift k:x ku:shift`); gender arrows 130 / 250,474; Home town 190,511; Use 190,561; Delete 575,388 (Yes 302,353); Start 656,561; chat box 570,520 (net) |
| Lobby from a save | "Trader list" at Use's place (rows 250,189+20k, scroll 649,197 / 649,401, OK 568,469) |
| Load game (multiplayer) | rows 450,147+20k, Load 670,543 |

In game (1280x1024): **End turn** = toolbar 1085,285; the "next player" card's X is 583,593; Enter opens the chat line
(bottom left), Enter sends; gear → Load game is greyed. Competition building (Luebeck, centre view) 260,310; "Send
offer" 498,590; Offer 398,511; picker rows x 875, y 496 (Gold), then goods / ships; price + 492,571, amount + 630,511;
letter buttons Accept 465,705 · Reject 562,705 · Take back 518,688. Money lender shares: menu 1150,526 (buy) / 553
(sell), rows 400,544 / 596, button 494,738.

## Barn, construction buttons, route editor, hiring (rd-builder-tycoon)

| what | where |
|---|---|
| Construction > City buildings | rows y 408..518: Road, Well, Mint, School, Hospital, Chapel; a built Mint leaves the list and the rows move up. Road / Well are BUTTONS in their panel ("build street" / "build well" 1150,550), no tile. Hospital / Chapel: "cannot be built inside of the first town walls" |
| Barn (parch_vt 0x67a1a0) | Cologne 465,745 · Bremen 465,750 (the view on entering the town); Land trade 1150,484 |
| Land trade window | this office -> the other town; rows y 353 + 19k (trade order), `>` x 555; quantity 1/5/50/Max 438/470/505/547 at y 742; Continue 497,766; guard level −/+; Despatch 571,766; X 690,775. Carts take 100 barrels; 500 gold, ~5 days |
| Route panel | Select town 1087,471+20k; town list x 880, rows y 345 + 17k (alphabetical, "none" last); Goods 1184,471+20k; editor action x 426 y 331+20k (buy, sell, from office, to office), Max 488,771 (the row clicked last), X 665,771; File 1160,451 -> name field, Save 921,575, X 1030,575 |
| Tavern | Gdansk 320,760 · Stettin 700,460 · Torun 270,470 (views on entering) |

## Start-up screens, options, letter settings (rd-sweep-menus, 2026-12-22; `cg:`, one screen change per `rd play`)

| screen | controls |
|---|---|
| Load game | Single player 205,481 / Campaign 205,521; rows 450,147+20k, **newest first**, then by name; picking a row shows its description and **Delete savegame** 206,403 (Yes 303,353 / No 500,353); Back 498,543 |
| Save game | same list; an existing name asks before overwriting (same Yes / No) |
| Credits | main menu 170,424; Esc leaves |
| Game settings | gender 523 / 726,187; year 523 / 727,307 (±5); difficulty 523 / 727,373 (a change under Details can rename the preset); Details 625,405 (8 rows at y 132+51k, − 531 / + 683; Cancel 527,561, OK 688,561); objective 523 / 727,445, its limit row y 465; speed y 511; Back 527,561; Start 687,561 |
| Start-town map | left-click a town dot (Visby 501,229); hovering shows its production; right-click and the arrow at the bottom left did not leave it |
| Options (menu 185,391, or gear) | − 524 / + 730 at y 122 resolution, 154 depth, 186 details, 218 weather, 346 invert, 378 speed, 410 videos, 442 tooltips, 474 convoys, 506 autosave (off / 3 minutes ..); volume sliders y 255 / 285 / 315 move by **dragging the handle**; in game also Quit 209,505, Load 209,561, Save 368,561; Cancel 527,561, OK 688,561 |
| Letter settings (F7, then 1185,317; in game coords) | per class: − 398 / + 583 (delete after N days) at y 356 / 482 / 608; "show notice" / "play sound" boxes x 398 at y 397, 418 / 523, 545 / 649, 670; event sound 398,733; X 637,776 |

A resolution change (800x600, 1024x768, 1280x1024) works headless; the screen is redrawn on the same view.

## Town and ship sweeps (probe 2026-12-22: sweep-town-windows, sweep-ships-map)

| what | where |
|---|---|
| Right-panel menus slide in | wait ~60 ticks (`.60`) after opening a window, else the first click on an entry is lost (town hall, guild, shipyard, tavern, office) |
| Guild pages | Members / trading centres: < 431,739 · > 563,739; trading-centre chart: click a red dot (Pisa 499,400 · Neapolis 589,461 · Izmir 620,447 · Beirut 690,487) |
| Feeding the poor | < 523 / > 555 per row (y 587 + 20·k: grain, meat, fish, beer, wine), Deliver 497,736; from the Office only |
| Church Extension | + 574,619 (autorepeats: ~+23,000 per 200 ticks held), Deliver 497,729 |
| Warehouse tab | guards − 524,716 / + 577,716 |
| Trading office → Move | open the office of the TARGET town (needs one there); "Move" button 497,766. In the home town: "already your hometown" |
| Move home | fee 76,219 each way; rank and reputation are the new town's (rank 6 → 2 → back 5) |
| Money lender Grant | applicant rows y 543 / 593 / 643, Offer loan 497,736; repayment: debt row then 497,736 |
| Weapon smith as mayor | Hand weapons: Priority column x 595 (rows 552 / 604 / 656 / 708), Buy 537; Ship weapons: Sell 595 |
| Arsenal | select a row, Form unit 429,669 / Dismiss 567,669 (Dismiss takes a unit in training first) |
| Own house | rent − 1047,420 / + 1252,420 (right panel); demolish icon 1045,318 → Yes 425,576; auction 1085,318 |
| Town view objects | click a citizen → speech bubble; a house → right panel. Hover shows a building's name tag |
| Cologne / Bremen / Gdansk / Edinburgh tavern | Cologne 800,250 · Gdansk 70,340 · Edinburgh 585,650 (town view entered from the sea map, first view) · Torun 270,500 |
| Barn (Bremen, Cologne) | Bremen: minimap 1145,130 then 870,655; Cologne 460,700. Land trade 1150,485 → goods > 556 / < 524 (rows y 346 + 19·k, alphabetical), 1/5/50/Max y 742, Continue 497,766 → protection − 461 / + 533 (y 718) · Back 423,766 · Despatch 571,766 |
| Bremen Competition | 300,900 in the view entered from its sea-map dot (505,636) |
| Ship overview F6 | arrow x 247, rows y 153 + 20·k; toggle weapons/trade 668,315 (y moves with the row count: 7 ships 315, 6 ships 306) ; Sort 386,315 cycles; X 728,315. Ctrl+click names = multi-selection (`sel_kind` 3) |
| Sea map | drag a box = select; click water = deselect; Ctrl+right-click = waypoint; drag the dotted route line = move a point. Top-bar counters 166 / 367 / 568 / 779: select the next of that category |
| Route panel | stop button x 1238 cycles X (dock) → R (repair only) → - (skip); a click on the TOWN opens the town list ("none" removes the stop). Scroll 1262,482 / 1262,563. More than 10 stops are accepted (11 entered). Goods editor < 328,771 · > 371,771 · set-all 426 · Max 488 · 0 531 · Undo 613 · X 664 |
| Route File | name list y 528, Load 872,575 · Save 921,575 · Delete 972,575 → Yes 435,560 |
| Ship pages | Goods 1042 · Crew 1080 · Deck 1127 (y 318). Crew: − 1047 / + 1127 (y 449) then dismiss sailors 1193,449; dismiss captain 1150,557 |
| Church → Feeding the poor | window vtable 0x679a48; `>` x 553 rows y 593 grain, 613 meat, 633 fish, 653 beer; Deliver 497,736 |
| City buildings (road, well, …) | pick the row (1150, 415 road · 437 well · 459 mint · 481 school · 503 hospital · 525 chapel), then **build …** 1150,550; houses are placed on the map without that button |
| Convoy | Create convoy 1168,318 → rows 380,536 (private) / 390,544 (public) → OK 498,579 → town list. With a convoy ship selected: Convoy view 1168, Disband 1210 (on a member: "leave the convoy?" Yes 425,576) |
| Sailing while repairing | right-click a town → "Repairs will be discontinued": Sail 425,576 / Repair 527,576 |
| Select a second ship in port | left-click the hull; right-click ANOTHER own ship's hull = Move sailors. Space works ~2 s after a selection; pressed too early it opens the Town ↔ Office window and DESELECTS |

Keys (town view): Tab / Shift+Tab / CapsLock+Tab cycle own ships in the town; `k:19` Pause (ms_per_tick ×10); ESC
deselects, with nothing selected opens Options; F1–F4 nothing, F5 minimap town/sea, F6 ship overview, F7 news, F8 sea
map, F9–F11 nothing seen; Enter opens a chat line (the text is echoed top left, no command answered to `players`);
1–4 in the trade window = quantity 1 / 5 / 50 / Max; Del on an open letter left it in place.

## Piracy and battle controls (pirate-line, 2026-12-22)

- **Pirate / Civil** button (ship → crew icon 1080,318 → 1150,579): acts only while the ship sees NO other ship
  (ship +0x50 and +0x52 both 0xffff); the button does not look greyed otherwise. Convoy at sea: select its sprite, click
  the lead's row (1050,494), then the crew icon. A fast-forward (F12) closes the panel. The flag attacks the next town sailed
  into ("Attack on town": Steer manually 476,592 / X 624,592 = auto-resolve); lower it before going home.
- **Battle top row** (y 285): Select all 1042, Capture 1085 (Ins), Plunder 1127 (Del), Flee 1165 (Home; a red dot while
  on), White flag / Quit 1210, Options 1245. Quit needs a hover first and often two clicks
  (`m:1150,285 .10 cg:1210,285 .200`, then `cg:1210,285 .150`). Fleeing alone does not end the battle: Quit does.
- **Manual town attack:** harbour view; the ships start far out to sea (find them on the minimap, scroll, right-click
  water by a pier); the town's watch shoots once close. Auto-resolve answers with a "Naval battle" personal letter.

- **In a manual battle** the gear (1245,285) opens Options: Save / Load work there (the battle is in the save; loading
  resumes it). Capture mode + full sail boards on contact: popups "Boarding battle" (X 626,594), ships change owner both
  ways. Town battle: right-click a tower building = attack order; the battle struct has tower x +7838, y +7846, hp +7876
  (4 each), a unit's order target at +32 (x, y) shows which click hit.
- **Sea map, convoys:** select by clicking the lead's sprite (`sel_ship` may stay 65535), then right-click the target
  sprite; `ship +0x3a` = target id when the click hit. A convoy whose lead is under 50 % hp cannot sail: disband, repair.
- **Sea arm → "start expedition":** order button Trade → Contracts (one click); a Contracts voyage signs a delivery or
  purchase contract, the next one to that town fulfils it (Guild → Trade Contracts 1150,543 lists them).

## Town attack, outlaws, Prince's loan (rd-war-outlaws, 2026-12-22)
- Pirate flag: select the captained ship at sea, Crew 1082,318 → Pirate 1150,580; greyed while ships are in sight or near
  a town (poll u8 ship+0x15c while it sails to open sea). Then right-click the town: popup "Attack on town", Steer
  manually 477,593 / X 626,592 = auto. Auto: one crayer (weapon strength 104) fled from a single tower (Stettin, Riga).
  Manual: not won; the tower building was not identified on screen.
- Tower list: town+0x75c 8-byte entries (size u16 town+0x776), type 0x30 bombard / 0x31 cannon, owner 0xff. One port
  tower only: Stettin, Oslo (cannon), Riga, town 22 (bombard).
- Weapons: mounts are per ship type; an unarmed crayer takes 4 small catapults + 2 large ballistas + 2 small ballistas
  (strength 104). Buy at the smith (to the office), load in the trade window's Weapons mode.
- Gate → Loan 1150,530 (after the Prince's loan letter, F7 official); "Good delivered" 497,736 once all goods are in the
  office. Burglar: tavern entry, click the rival's name 497,602, "Distribute order" 497,732.

## Town raid, sentence, hired pirate (rd-pirate-line-2, 2026-12-22)
- Town battle (manual): the tower is a town building on its tile; select all, right-click it = attack (op 147). Water
  right-click steers on, it does not stop at the point. Auto-resolve: popup X (626,592).
- Crime 15: official letters "Indictment" (+5 days), "Verdict" (+8..15 days): no entry into the port for t weeks; the
  trade window there opens with every Buy / Sell greyed until the type-55 record expires.
- Hired pirate (tavern -> Pirate 1150,510): needs a docked ship that is NOT in a convoy, no captain; `<` `>` pick the
  ship, "all the Hanse" 390,737 / "before <town>" 602,737. Booty letters: Personal letters "Captured".
- Ship weapons transfer: trade window Weapons mode (1150,530), `>` ship -> office x 532, `<` x 476, rows y 440 (cutlass)
  + 20 per weapon; Max 554,771. A new ship asks for its name (Name 498,583).


## Interface sweep, 2026-12-23 (player A; 1280x1024 unless said)
- Sea map: a box drag over ships at sea opens "Ship overview" (own and foreign) and selects the own ones; top-bar counters 166/367/568/779,12
  cycle ships in port / at sea / convoys in port / at sea. Convoy panel icons y 318: goods 1043, crew 1083, weapons 1125, convoy view
  1167, disband 1210, auto trade 1250. A member row in the panel (y 478 + 17k) selects that ship; ordering a non-lead asks to leave the convoy.
- Town view (Lübeck, centre view): "Competition" 280,300 (traders in this town), dwellings show rent −/+ 1048/1246,409 and an auction icon
  1083,318 (own house: reserve price dialog; the house then appears in Guild → Auctions, the hall opens the day before). Guild 830,520:
  Auctions 434, Auction hall 456, Convoys 478, Members 500, Goods trading centres 522, Trade contracts 544 (x 1150).
- At 1024x768 (Options) the right column moves left by 256 px (menus x 894), the event-video X is at 551,597, game coords pass through `cg:`.
  `rd wait` does not close popups there.
- New game: "World map" offers Standard24; objective "Balance of points, 1 year" ends in a Game ends table (OK cg:415,557), play goes on.
