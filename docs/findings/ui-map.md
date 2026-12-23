# Retail UI map: what is where on screen

Click positions in retail `Patrician3.exe`, measured in the in-process host for driving the game (`rd`,
`tools/drive/`). Coordinates are game coordinates (what `rd look` and `rd text` show; click with `cg:X,Y`). The menus
draw 800x600 (the desktop shows them x1.6 with 32 px bars), the game 1280x1024 (game = client). At 1024x768 the right
column moves left by 256 px.

General:
- **Right-click closes** any open window with its sub-dialogs. Building windows also have an X at 689,775 (trade window
  649,772).
- A building's menu is in the right panel, buttons centred at x 1150, click about 7 px below the text's y. Panels
  **slide in**: wait about 60 ticks, or the first click is lost. Menu rows shift when an entry is missing: read
  `rd text` first.
- `parch_open` = 1 while a window is open; `parch_vt` says which (`tools/drive/vars.json`).
- Banners at the top right do not open letters: use News (F7).

## Start-up screens (800x600)

| screen | controls |
|---|---|
| Main menu | Tutorial 310,222 · Campaign 310,250 · Single Game 330,288 · Multiplayer 295,323 · Load Game 290,370 · Options 185,391 · Credits 170,424 (Esc leaves) |
| Game settings | names 624,117 / 624,143 · gender 625,177 (− 523 / + 726) · map 625,225 · home town 625,263 · year 625,297 (523 / 727, ±5) · difficulty 625,363 · objective 625,435 (523 / 727; limit row y 465) · speed 625,501 (y 511) · Details 625,405 · Back 527,561 · Start 687,561 |
| Details | 8 rows at y 132 + 51k, − 531 / + 683; Cancel 527,561, OK 688,561. A change can rename the preset |
| Start-town map | left-click a town dot (Visby 501,229); hovering shows its production |
| Load (menu or in game) | Single player 205,481 · Campaign 205,521 · rows from 450,146, 20 apart, newest first · Load 670,542 (grey until a row is picked) · Back 499,542 · Delete savegame 207,402 (Yes 303,353 / No 500,353) |
| Save | name field focused, pre-filled with the last name (`k:end`, backspaces; names cap at 12 characters, `rd type` drops '-') · Save 670,542 · Back 499,542 · an existing name asks before overwriting |
| Options (menu or gear) | − 524 / + 730 at y 122 resolution, 154 depth, 186 details, 218 weather, 346 invert, 378 speed, 410 videos, 442 tooltips, 474 convoys, 506 autosave; volume sliders y 255 / 285 / 315 are **dragged**; Cancel 527,561 · OK 688,561; in game also Load 209,561 · Save 368,561 · Quit 209,505 |

The simulation pauses while Options is open. Click Save game only once the screen is fully up (about 60 ticks after the
gear; a second click is sometimes needed). After Load the world swaps in 2 frames and the town view is drawn about 15
frames later.

## In game: bars and panels (1280x1024)

| element | game coords |
|---|---|
| town name / money / date | 498,3 · 1056,3 · 1250,3 |
| population and face (inhabitants panel) · own-buildings filter · coins (Statistics) · hourglass (Chronicle) | 55,14 · 960,12 · 1040,10 · 1270,12 |
| sea view counters (select next: ships in port, at sea, convoys in port, at sea) | x 166 / 367 / 568 / 779, y 12 |
| bar icons y 285 | ship overview 1045 · fast forward 1085 · News 1125 · leave town 1205 · Options (gear) 1245 |
| construction menu (hammer) | 1165,285 |
| "Game speed: X" notice | 8,53 |

## Keys (town view)

Space trade window (needs about 2 s after selecting a ship; earlier it opens Town ↔ Office and deselects) · Tab,
Shift+Tab, CapsLock+Tab cycle own ships in the town (nothing on the sea map) · keypad +/− speed (very slow to very
fast) · `k:19` Pause (3,515 ms a tick at any speed) · F5 minimap town / sea · F6 ship overview · F7 news · F8 sea map · F12 fast
forward · ESC deselects, or opens Options · Enter chat line · 1–4 quantity 1 / 5 / 50 / Max in the trade window ·
F1–F4, F9–F11 nothing seen.

## Town view: buildings (Lübeck)

Move the view by clicking the minimap: **centre** `cg:1145,118` (market square), **east** `cg:1180,105` (harbour).
Hover shows a building's name tag; click a citizen for his opinion.

Centre view:

| building | click | menu (right panel) |
|---|---|---|
| Market hall | 500,310 | Stock of goods 411, Production 438, Consumption 465 |
| Church | 345,450 | Pray 411, Feeding the poor 438, Donation 465, Extension 492 |
| Town hall | 870,360 | Notices 409, Outrigger 431, Town info 453, Hanseatic info 475, Council Chamber 497, Cellar 519, Town Coffers 541, Alderman's office 563 |
| Guild | 830,520 | Join 411, Auctions 434, Auction hall 456, Convoys 478, Members 500, Goods trading centres 522, Trade Contracts 544 |
| Bath house | 710,550 | Have a bath 1150,461; citizens from y 488 |
| Trading office | 350,260 | Total 411, Stock of goods 433, Stock of weapons 455, Warehouse 477, Trading Office 499, Personal 521, Move 543 |
| Competition | 270,305 | dialog "Traders in this town"; Send offer 498,590 (multiplayer) |
| Barn | 340,700 | Land trade 1150,484 |
| Market square | 480,420 | "Announce celebration": Announce 498,605 (right-click cancels, free) |
| Town information | 690,480 | population, Lord Mayor, production |
| Town gate | 790,720 or 50,860 | see "Town gate" |
| Harbourmaster | 60,120 | Ship overview; Sort by 386,186; X 728,186 |
| Dock crane | 530,240 | trade window |
| Houses | 200,430 … | right panel only |

East view:

| building | click | menu |
|---|---|---|
| Tavern | 790,270 | see "Tavern" |
| Money lender | 470,450 | Take out loan 411, Repay 438, Grant 465, Granted loans 492, Buy shares 526, Sell shares 553 |
| Arsenal | 555,390 | refusal parchment unless Lord Mayor (X 667,690) |
| Weapon smith | 690,310 | Ship's weapons 468 (the entry appears at y 397 and slides down), Hand weapons 495 |
| Shipyard | 700,510 (clickable in the east view) | Repair ship 481, Building contract 501, List of contracts 521, List of repairs 541, Improve ship 561, Ship's name 581 |
| Harbourmaster (lighthouse) | 765,215 | Ship overview |
| Trade cranes | 590,465 · 395,610 · 190,510 | trade window |

**Own house** (right panel): rent − 1047,420 / + 1252,420 · demolish 1045,318 (Yes 425,576) · auction 1083,318 (reserve
price; the house appears in Guild → Auctions, the hall opens the day before).

## Other towns

A town view entered from the sea map starts at these positions.

| town | buildings |
|---|---|
| Torun | tavern 270,470 · Competition 190,610 · town hall 580,370 · market hall 740,470 |
| Rostock | tavern 270,560 |
| Aalborg | office 280,495 · smelter 120,290 · tavern 474,801 |
| Visby | tavern 290,880 |
| Cologne | tavern 800,250 · town hall 600,330 · gate 240,790 (200,430 after Tab) · barn 465,745 (also seen 460,700) |
| Bremen | gate 600,990 · Competition 300,900 · barn 465,750 (or minimap 1145,130 then 870,655) |
| Gdansk | tavern 320,760 (also seen 70,340) |
| Stettin | tavern 700,460 |
| Hamburg | weapon smith 640,630 (greyed without an office) |
| Edinburgh | tavern 585,650 |

## Trade window

Header: the town and the number of barrels in its stock (it falls as you buy), then load / capacity of the other
party.

Columns: goods x 380 · town stock 422 · buy price 476 · sell price 532 · your stock 598 (ship, office or convoy) ·
average price 694. Rows from y 352 (beer), 20 apart, alphabetical in English to 712 (wine), 732 (wool); click about
text y + 7. Quantity buttons 1 / 5 / 50 / Max at x 444 / 478 / 512 / 553, y 772; close 649,772. The hand-and-coins total
(364,763) shows the sum for the hovered button.

- With no ship selected the window is Town ↔ Office. With a ship selected it has four mode buttons at x 1150:
  Town ↔ Ship 457 · Ship ↔ Office 480 · Town ↔ Office 503 · Weapons 530. Switching mode resets the quantity to 1. No
  office in the town: no mode buttons.
- **Ship ↔ Office:** `<` x 476 office → ship, `>` x 532 ship → office; no money moves.
- Clicking buy moves the quantity at once; Max is clamped to what you can pay; a buy you cannot afford does nothing.
- The money in the top bar counts up over about 20 frames: read `money`, not the picture.
- A new game's ship shows "20/180" with an empty cargo list.

### Trade window, Weapons mode

Ship x 422 · `<` 476 (office → ship) / `>` 532 · office 598 · average price 694. Rows: bow ~355, carbine 375, crossbow
395, sword 415, cutlass 435, small catapult 455, small ballista 475, large catapult 495, large ballista 515, bombard 535,
cannon 555. Quantity 1 / 5 / 50 / Max at 444 / 478 / 512 / 554, y 772. Grey for a convoy.

### Convoy selected

Select by clicking the convoy's ship in the harbour (Rostock 285,390); then Space (sometimes twice) or right-click the
docked town. Header: town stock in barrels 468,307, load / capacity and lead 528,307. The "Convoy" column (x 598) sums
the members. Modes: Town ↔ Convoy 457 · Convoy ↔ Office 480 · Town ↔ Office 503.

## Ships, convoys, sea map

**Ship panel** (right): name 1028,359; town, capacity, load, free at x 1246; cargo from y 443.

**Ship menu** (row y 318): Goods 1042 · Crew 1080 · Deck 1127 · Create convoy 1168 · Auto trade 1250 (grey without a
captain; a star by the crew count = captain aboard).
- Crew page: − 1047 / + 1127 (y 449), dismiss sailors 1193,449, dismiss captain 1150,557, Pirate / Civil 1150,579.
- Deck: crew and cutlass icons y 415; deck plan 1030–1270 x 480–580.
- **Move sailors** (right-click another own ship's hull in port): captain row y 517, crew 555, cutlasses 593; arrows
  468 / 530; X 683,607.
- Sailing while under repair asks: Sail 425,576 / Repair 527,576.
- A ship with no crew: "not enough crew members" (X 632,577).

**Convoys.** Create convoy → "Chooses an action": private 380,536 / public 390,544 (or "Join convoy NAME") → OK 498,579
→ town list. Refusal "Convoy cannot be formed": X 567,640.
- Panel: name 1054,359; capacity 1246,359; goods 1246,383; weapons 1246,408; members (Ship 1028, Type 1134) from y 467,
  one flag = lead. Icons y 318: goods 1043, crew 1083, weapons 1125, convoy view 1167, disband 1210, auto trade 1250.
- A member row (y 478 + 17k) selects that ship; ordering a non-lead, or "disband" on a member, asks to leave the convoy
  (Yes 425,576).
- On the sea map a left click on your convoy opens "Ship overview TOWN" (rows from y 153, 20 apart); the arrow at x 247
  selects that ship alone.

**Sea map.** Enter with F8 from a town. In the western Baltic view: Lübeck 494,546 · Rostock 587,521 · Hamburg 416,588 ·
Stettin 759,590 · Malmö 694,255 · Bremen 327,636 · Groningen 175,588 · Ripen 308,283 · Cologne 171,905.
- Right-click a town = send the selected ship ("0 days → Rostock"); right-click its docked town = trade window;
  left-click a town = enter it (ship or office needed). Right-click water = sail there; Ctrl+right-click = waypoint;
  drag the dotted route line to move a point.
- Drag a box = select (ships of others open "Ship overview"); click water = deselect.
- Right-click an enemy sprite = chase (`ship_follow`); left-click a foreign ship = spyglass panel.
- Flags: blue own, white foreign merchant, black with a number = pirate convoy.
- A ship Lübeck → Rostock (crayer) takes about 200 ticks, 0.8 game day. Lübeck → Torun about 2 days.

### Sea map geometry

- **Town dots** = the first coordinate pair of the static town record `0x6ddb90 + 0x34·row`, row = `u8 0x6de4b8[town]`
  (pairs at +0x00, +0x08, +0x10, +0x18; +0x20 = the harbour approach). **Screen = dot − S**, S = the map scroll (1 px
  per world unit). The view is x 0..996, y 41..~1000. S is not a plain pair in RAM; `rd` derives it from the labels.
- **Town name labels** are drawn every frame for all towns, also off screen (5 shadow copies): copy 2 = dot − S + a
  per-town offset (`LABEL_OFF` in `tools/drive/pilot.py`).
- **Minimap** (x 1032..1268, y 50..255): a left click at m scrolls to S = (690, 706) + (9.233, 7.92)·(m − (1150, 200)),
  clamped at the edges. A click on a town's dot enters that town.
- **Names** `[0x6dda00 + 4·town]`. **Sea distances:** a towns x towns byte matrix at `[GAME_WORLD+0x6c]` (Lübeck:
  Rostock 1, Malmö / Stettin 2, Gdansk 3, Stockholm 5, Hamburg 6, Novgorod 9). Crayer days per port call, docking and
  trading included, are about 0.3 + 0.75·d.
- **Selection** `[0x6ce6d0]` (`ui_menu_ship_get_selection@0x4885a0`): +0xac kind (0 none, 1 ship, 3 several), +0xa0 → a
  record whose u16 is the ship id.
- Minimap dots and town dots used in runs: Aalborg 1116,142 · Ripen 1104,174 · Stockholm 1184,97 · Lübeck 1124,208 ·
  Cologne dot 502,905 · Bremen dot 505,636 · Torun 231,658 after minimap 1215,215 · Edinburgh 99,422 after minimap
  1075,147. After `rd pilot` the view is often another town: F8 and the minimap first.

## Ship overview, news, statistics, chronicle

| screen | controls |
|---|---|
| Ship overview (F6, vt 0x66ecf8) | rows y 153 + 20k; arrow x 247 jumps; name selects, Ctrl+click names = several; Sort 386,315 cycles; toggle goods / weapons 668,315 (y moves with the row count); X 728,315 |
| News (F7) | tabs y 317: Official 1048, Personal 1092, Trading information 1140 (a second click closes), Configure 1185; rows from y 391 (some panels 398 + 16k), date 1023, subject 1091, town 1245; click = letter. Letter X 616,705 or 583,657. Del deletes the open letter. Rows u16 0x6cca2c, selection u16 0x6cca32. A letter's body may not show in `rd text`: use `rd look` |
| Letter settings (Configure) | per class − 398 / + 583 (delete after N days) at y 356 / 482 / 608; show / play-sound boxes x 398 at y 397, 418 / 523, 545 / 649, 670; event sound 398,733; X 637,776 |
| Event popup | stops the world and ends fast forward; X 680,724 |
| Statistics tabs (y 318) | company 1055 · competition 1105 · town data 1170 · comparison 1235; each tab's menu x 1150 from y 421, 27 apart; X 723,763 |
| company overview | periods at y 741: 4 weeks 328, 3 / 6 / 12 months 449 / 570 / 691; graphs periods y 608, legend x 344 y 638–704 |
| goods supply | Office 486 · Market hall 555 · buy price 655; → 295, < 418, Choose town 510, > 603 (y 763) |
| Chronicle | scroll 830,105 / 830,917, X 817,961 |

The tax bill (office tax and sailors' wages) is weekly. Statistics come from the history `[0x6dfcac]` (a daily ring of
32 entries of 112 bytes); company value is merchant +0x46c.

## Trading office pages

| page | controls |
|---|---|
| Total | balance rows y 408–538, week x 535, forecast x 635. Without a manager: "Employ administrator" 497,766 → Employ 391,766 / Cancel 603,766; then Dismiss 497,766. The shown total omits the manager's line |
| Stock of weapons | Goods 467 · Stock 567, rows from y 528, 20 apart |
| Warehouse | guards − 524,716 / + 577,716 |
| Trading Office (manager orders) | rows beer 356 … wool 736; action 404 (--- → buy → sell); quantity − 439 / value 469 / + 527; store toggle 548; max/min 588; price − 599 / value 629 / + 677 |
| Move | open the office of the **target** town, Move 497,766 |

## Town hall

| screen | controls |
|---|---|
| Town info | candidate rows y 526 / 542 / 558 / 574 at x 335; candidature Yes 580,665 / No 636,665; **Make offer** 497,729 → Enlarge walls y 619, Expand military 643, head tax 667 (+ 460,729, OK 603,729), extra tax 691 → Confirm 497,729 |
| Council chamber (meeting days only) | Accept 380,602, Reject y 618, Abstain y 634 (at a Hanse Day Accept is 380,650); Cast vote 497,737. No time limit |
| Town Coffers (mayor only) | lines y 470..582; Last month 497,697 · Donate 391,729 · Take 603,729; Donate dialog + 460,737, OK 603,737; Take dialog − 340,737 · + 460,737 · OK 603,737 |

The first click after entering the town hall can draw an empty coffers picture: click again.

### Mayor / Alderman screens

- Election result: an Official letter; the winner also gets the popup "You are a Lord Mayor" (parch_vt 0x66e7f0).
- Alderman's office (town hall of the Alderman's town, menu y 563): < 391,736 · Accept order 497,736 · > 603,736.

## Alderman's office, Hanse Day, weapon smith gate

- Main page "Meetings"; **Tasks / Meetings toggle 497,766**.
- With a town event: click the line at 450,521, then the advisor's line (y 650), then a measure: none 359,714 · small
  fine 497,714 · moderate 636,714 · large 359,736 · Boycott 497,736 ("Pirate fleet" when the offender is no town) ·
  Blockade 636,736.
- Weapon smith in a town without an office: both tabs greyed.

## Church and bath

| screen | controls |
|---|---|
| Donation | + 574,619 (500 a click), Deliver donation 497,729 |
| Extension | + 574,619 (autorepeats), Deliver 497,729 |
| Feeding the poor (vt 0x679a48) | rows y 593 grain, 613 meat, 633 fish, 653 beer (wine below): < 523 / > 555; Deliver 497,736; from the office only |
| Bath bribe | − 439,619 / amount 496,619 / + 574,619 (1,000 a click), Bribe 497,729 |

## Town gate

Menu: Presents 464 (mayor) · Goods for sale 486 · Delivery agreements 508 · Loan 530 (after the Prince's loan letter;
"Good delivered" 497,736) · Overland route 552 (only with that mission). Below Councillor: a refusal.
- Presents: + 578,697 (1,000 a click), − 439,697, Give 497,737.
- Overland route: rows y 619 / 639 / 659 / 679 (timber, bricks, iron goods, hemp), arrow x 550; amounts 1 = 525,
  5 = 560, 50 = 594, Max = 636 at y 736.
- **During a siege:** Attack 1150,484 · Surrender 506 · Buy freedom 528. Attack → "Order an attack" 497,736. Buy freedom:
  + 578,697 (1,000 a click), confirm 497,737. Click the gatehouse itself (390,420 after minimap 1170,150; 390,540 when
  soldiers stand before it).

## Guild and auctions

Members and trading centres page with < 431,739 / > 563,739. Trading-centre chart: click a red dot (Pisa 499,400 ·
Neapolis 589,461 · Izmir 620,447 · Beirut 690,487).

## Money lender

| dialog | controls |
|---|---|
| Take out loan | offers at y 513 / 533 / 553 (~420,535); Take out 497,736 |
| Pay off loan | debt rows from y 533 (450,540); Pay off 497,736 |
| Grant | applicant rows y 543 / 593 / 643; Offer loan 497,736; interest − 431,534 / + 563,534; Confirm 497,736 |
| Default letter | impound 424,752 · release 549,752 · X 647,752 (arrives as a banner: F7 → Personal) |
| Shares | rows 400,544 / 596; button 494,738 |

A new game's lender often has no offer on day 1 (the 3 offer slots are empty, `lub_offers`); a few ticks of fast forward
fill one. Refusals (`town_bank_loan_check@0x51ce80`): bad payment history, too much debt; more than 3 loans: "pay off a
loan first".

## Shipyard, sailors

| dialog | controls |
|---|---|
| Building contract | type name 595,343, previous / next 318,440 / 668,440; stat row y 506; materials from y 553, 20 apart; **Execute 497,736** (paid in full at once) |
| List of contracts | rows from y 390; Cancel contract 497,736 |
| Naming popup at delivery | field 497,525 (click first), Name 498,576 |
| Repair | arrows 318 / 668 at y 440; name 605,440; days 615,506; cost 667,506; **Repair 497,736** |
| Improve | level − 451,541 / + 543,541; materials from y 583; **Upgrade ship 497,736** |
| Change name | field 523,592 (click, 20 backspaces, type); Change name 497,736 |
| Hire sailors (tavern) | < 481,576 / > 523,576 (one per click); ship arrows 371 / 623 at y 666; Hire 497,736 |

Repair and Improve are greyed, without a message, when no ship qualifies. A ship in repair has no ship modes in the
trade window.

## Weapon smith

Ship's weapons: columns Smithy 504 · Buy 538 · Sell 595 · Office 635; rows small catapult ~390, small ballista ~445,
large catapult ~497, large ballista ~550, bombard ~601, cannon ~655, cutlass ~702. **Click the price to buy one**; it
goes to the office. Hand weapons (mayor): Buy 537, priority column 595, rows 552 / 604 / 656 / 708.

## Arsenal

Select a row (town watch 340,452; rows 20 apart), Form unit 429,669 · Dismiss 567,669 (takes a unit in training first) ·
X 667,690.

## Tavern

Menu rows from y 437, 22 apart, in this order when present: Trader or broker, Sailors, Captain, Informer, Traveller,
Weapons dealer, Burglar, Pirate, Side room. X 689,775.

| dialog | controls |
|---|---|
| Trader | Accept offer 497,736 → delivery `<` 371,666 · Office 497,658 · `>` 623,666 → Load goods 497,736. The price is for the whole lot |
| Weapons dealer | ship `<` 371,587 / `>` 623,587; columns Type 401 · Trader 439 · Buy 501 · Sell 561 · Ship 623; rows sword 656, bow 676, crossbow 696, carbine 716 (one onto the ship per click) |
| Captain | daily wage at 355,543; Hire 497,736; ship arrows 371 / 623 at y 666 (chooser also at y 638) |
| Informer, traveller, side room | action button 497,736; traveller ship `<` 371 / `>` 623 at y 666 |
| Burglar | rival's name 497,602, Distribute order 497,732 |
| Pirate | needs a docked ship, not in a convoy, without a captain; ship `<` 371,666 / `>` 623,666 (name 497,638); "all the Hanse" 391,736 · "before TOWN" 603,736 |

Captains at the start of a new game are in Torun, Cologne and Novgorod (`town_tavern_head`, `persons`).

## Construction and businesses

| element | game coords |
|---|---|
| category icons y 318 | trading office 1048 · municipal 1097 · raw material 1146 · finishing 1195 · fortification 1243 |
| list | x 1150 from y 408, 22 apart. Trading office: warehouse, three house classes. Municipal: road 415, well 437, mint 459, school 481, hospital 503, chapel 525 (a built mint leaves the list). Fortification: port bombard 415, port cannon 437, gate bombard 459, gate cannon 481, pitch shoot 503 |
| "build X" panel | cost, time, materials; back 1150,572; green tiles = allowed. Road and well have a button (`build …` 1150,550) instead of placing a tile |
| placing | a building ghost's anchor tile is about 40 px **below** the drawn tile; a tower site is clicked on the tile itself; the pitch shoot about 40 px below the green strip. Ghost tint `u32(u32(0x6e51ac)+50892)`: 0xB4FFFFFF valid, 0xFF808080 not |
| business panel | click the building; "Businesses of this type" 1079,400, status 1067,427, workers 1066,454, capacity − 1168 / + 1239 at y 454, cost 1040,481; demolish tab 1043, auction tab 1082 |

Hospital and chapel cannot be built inside the first town walls.

## Barn (parch_vt 0x67a1a0)

Land trade: this office → the other town; goods rows y 353 + 19k, `>` 555 / `<` 524; quantity 1 / 5 / 50 / Max at
438 / 470 / 505 / 547, y 742; Continue 497,766; guards − 461 / + 533 (y 718); Back 423,766; Despatch 571,766; X 690,775.
A cart takes 100 barrels; about 5 days.

## Automatic trade route

| element | game coords |
|---|---|
| route panel | File 1160,451 · **active** box 1240,451 (ticking sends the ship to stop 1 at once) · stops from y 471, 20 apart: town 1088, Goods 1184, button x 1238 cycles X (dock) → R (repair only) → − (skip) · "Select town" below the last stop · current stop's number red · scroll 1262,482 / 563 |
| town list | alphabetical at x 880, rows y 345 + 17k, "none" last (removes the stop); X 1030,783 |
| goods editor "Automatic maritime trading in TOWN" | rows beer 331 … wool 711, 20 apart; action 426 (cycles --- → buy (blue) → sell (orange) → from office → to office); amount − 462 / value 493 / + 556; price − 614 / value 645 / + 682 (+/− autorepeat) |
| editor bottom | < 328,771 · > 371,771 (previous / next town) · set all 426 · Max 488 · **0 531 zeroes all goods of the stop** · Undo 614 · X 665,771. Max acts on the row clicked last (a click on the name does not select) |
| File | name list y ~528, Load 872,575 · Save 921,575 · Delete 972,575 (Yes 435,560) · X 1030,575. Save + Load copies a route to another ship |

The panel accepted 11 stops.

## Expedition dialog (parch_vt 0x679458)

Select the convoy, F8, scroll the sea map south-west (minimap 1040,250), **right-click** the brown arrow at 93,850.
- Chart 298–698 x 330–480 (lit = known coasts, red dot = known town, else "coast"); chart X 684,471.
- Chosen location / demand / offer lines y 530 / 554 / 578; buy checkmarks 431,587 and 581,587 (only for named towns).
- Click the chart, then a slot: 333,623 · 533,623 · 333,647 · 533,647; each slot's Goods button (463 / 663 x 623 / 647).
- Gold − 340,731 / + 460,731 (500 a click); order button 573,731 cycles Trade → Contracts → Explore; "let's go" 498,755;
  X 678,767. The result: F7 → Trading information → "Expedition".
- Chart pixel of chart coords (`known_towns_draw@0x534a40`): px = 298 + 1.8868·x − 350.9, py = 330 + 1.8868·y − 30.2.
  Targets: Pisa 500,351 · Nizza 475,351 · Palermo 523,404 · Neapolis 590,415 · Izmir 623,398.

## Piracy and battle controls

- **Flag:** select a captained, armed ship at sea, crew icon 1080,318 → Pirate 1150,579. Greyed, or without effect,
  while the ship sees another ship or is near a town (ship +0x50 and +0x52 must be 0xffff). For a convoy: select its
  sprite, click the lead's row first. Fast forward closes the panel.
- **Battle popup:** Steer manually 477,593 · X 626,592 = auto-resolve. It closes by itself after about 490 ticks. Town
  attack popup: the same.
- **Battle top row** (y 285): Select all 1042 · Capture 1085 (Ins) · Plunder 1127 (Del) · Flee 1165 (Home; red dot while
  on) · White flag / Quit 1210 · Options 1245. Quit needs a hover first and often two clicks. Fleeing alone does not end
  a battle.
- Capture mode and full sail board on contact (popup "Boarding battle", X 626,594). Saving and loading work inside a
  battle.
- **Town battle:** harbour view; the ships start far out (find them on the minimap, right-click water near a pier).
  Right-click a tower building = attack order; water clicks only steer. The battle struct has tower x at +7838, y
  +7846, hp +7876 (four each); a unit's order target is at +32. A hideout: right-click inside its box on the sea map
  sends the convoy to the exact site.

## Multiplayer screens (800x600)

| screen | controls |
|---|---|
| Multiplayer mode | Hotseat 198,446 · Network 198,488 · Internet 198,530; Create 575,135 · Join 575,185 · Load 575,235; Back 572,561 |
| Create | names 625,126 / 152; world map 625,233 (rows 450,147 + 20k, Load 670,543); home town 625,263; Details 625,405; OK 688,561 |
| Lobby | slots 381,113 + 28k; first name 215,406; name 214,433 (`t:` loses capitals: `kd:shift k:x ku:shift`); gender 130 / 250,474; home town 190,511; Use 190,561; Delete 575,388 (Yes 302,353); Start 656,561; chat 570,520 |
| Lobby from a save | "Trader list" where Use is (rows 250,189 + 20k, scroll 649,197 / 401, OK 568,469) |

In game: **End turn** = toolbar 1085,285; the "next player" card's X 583,593; Enter opens the chat line, Enter sends;
Load game is greyed. Offers: Competition → Send offer 498,590, Offer 398,511, picker rows x 875 (y 496 gold), price +
492,571, amount + 630,511; letter Accept 465,705 · Reject 562,705 · Take back 518,688.

## Open
- Del on an open letter deleted it in one run and left it in another.
