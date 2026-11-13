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
| Town gate | 790,720 / 50,860 | Town gate | "You must be a councillor…"; Presents 464, Goods for sale 486, Delivery agreements 508, Loan 530 |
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
