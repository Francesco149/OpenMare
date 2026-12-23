# Coverage matrix: every feature of Patrician III and what the recorded games exercise

Feature by feature, what the 123 recorded games in `tests/scenarios/` play in retail `Patrician3.exe`. **C** covered ·
**P** partly (the note says what is missing) · **N** never. Judged from the run task files, the players' reports and
function evidence (`docs/port-evidence.tsv`), not from scenario names alone, so a C is not a proof that every branch ran.
Sources of the feature list: the manual, the [game guide](../reference/game-guide.md), the mission files and the exe's
operation, scheduler and key handlers. Update a row when a scenario is filed.

**Total: 384 rows: 240 covered, 82 partly, 62 never.** Section headings give covered / partly / never.

## Start-up, main menu, options (16 / 2 / 1)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Intro videos, skip with ESC | boot | P | boot runs them; ESC skip not asserted |
| Single Game button | menu cg:330,288 | C | rh-newgame |
| Tutorial menu | menu cg:310,222 | C | rd-tutorials, rd-missions-start-* |
| Campaign menu | menu cg:310,250 | C | rd-missions-start-1..3 |
| Multiplayer menu | main menu > Multiplayer | C | rd-sweep-multiplayer |
| Load Game from main menu, single and campaign tabs | menu cg:290,370 | C | rd-missions-load-1/2 |
| Load screen: delete a savegame (+ confirm box) | Load screen > Delete | C | rd-sweep-menus (No, then Yes) |
| Load screen: long list, scroll, description pane | Load screen with > 12 saves | P | rd-sweep-menus: description pane, both tabs, newest first; > 12 saves (scroll) never |
| Options: resolution 800x600 / 1024x768 / 1280x1024 | menu > Options | C | rd-sweep-menus (all three, from gear > Options) |
| Options: colour depth, details level, weather effects | menu > Options | C | rd-sweep-menus |
| Options: music / sound / video volume sliders | menu > Options | C | rd-sweep-menus (handles are dragged) |
| Options: game speed | gear > Options | C | rd-sweep-menus |
| Options: event videos, tooltips, convoy display | menu > Options | C | rd-sweep-menus |
| Options: autosave interval + an autosave written | menu > Options, then play past it | C | rd-sweep-menus (AUTO written at 3 minutes) |
| Options: Cancel vs OK | menu > Options | C | rd-sweep-menus |
| Letter settings (News > configure: which letters show / are deleted) | F7 > 1185,317 | C | rd-sweep-menus |
| Credits | main menu > Credits | C | rd-sweep-menus |
| Exit from the main menu | main menu > Exit | N | ends the process: do last |
| In-game Quit to menu | gear > Quit > Yes | C | rd-tutorials |

## Single game set-up (12 / 2 / 3)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Defaults and Start | Start cg:687,561 | C | rh-newgame |
| First / last name typed | click the field | C | rd-sweep-menus |
| Gender female | value column | C | rd-sweep-menus, rd-riga-courier |
| World map: Standard | default | C | rh-newgame |
| World map: custom (map editor .gmf) | World map value | P | rd-sweep-multiplayer, rd-riga-courier: the shipped 24-town map Standard24; an editor .gmf never |
| Home town other than Lübeck (12 Hanse towns, start-town map) | click Home town | C | rd-sweep-menus (Visby), rd-riga-courier (Riga) |
| Starting year (1350+: hulks at the start) | value column | C | rd-sweep-menus (1355) |
| Difficulty presets (5) | value column | C | rd-sweep-menus |
| Details: trade, reputation, needs, sea battles, pirates, Prince, capital, ships (low / normal / high) | Details button | C | rd-sweep-menus |
| Objective None | default | C | every free game |
| Objective Lord Mayor (time limit), won and lost | Objective value | N | goal checker 0x4e4a44 end arms, ui_game_over |
| Objective Alderman (time limit) | Objective value | P | rd-sweep-menus: chosen and started; never won or lost |
| Objective balance of points | Objective value | C | rd-riga-courier: 1 year, ends in the Game ends table |
| Objective balance of wealth | Objective value | N |  |
| Objective Hanse population | Objective value | N |  |
| Initial game speed | value column | C | rd-sweep-menus |
| Back button | ~cg:525,561 | C | rd-sweep-menus |

## Tutorial and campaigns (7 / 7 / 4)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Tutorial 1 (interface), pages | Tutorial list | P | started, not read through (rd-missions-start-*) |
| Tutorials 2-4 pages | Tutorial list | P | rd-tutorials (not all pages) |
| Tutorial 5: sea battles (starts in manual battle) | Tutorial list | P | rd-tutorials; the battle was not fought |
| The advancement: start | Campaign row 1 | C | rd-missions-start-1 |
| The advancement: each stage goal met, won (Trader → Lord Mayor) | play it | N |  |
| The advancement: lost by time | play it | N |  |
| The flying trader: start | row 2 | C | rd-missions-start-*, rd-flying-trader-1 |
| The flying trader: story chain, kobold / ghost ship, confiscation, move to Bremen, win | play it | P | rd-flying-trader-1: Travelling Merchant, guild, the father's death, letters from Riga; no confiscation or win |
| Rise of the Hanseatic League: start | row 3 | C | rh-campaign-church |
| Rise of the Hanseatic League: sub-missions and win | play it | N |  |
| Reorganisation: start | row 4 | C | rd-missions-start-* |
| Reorganisation: played / won / lost | play it | P | used as a battle sandbox (rd-battle-won, rd-public-convoy); the goal never judged |
| Poor Harvest: start | row 5 | C | rd-missions-start-* |
| Poor Harvest: played to the end of March | play it | C | rd-poor-harvest |
| The Fire: fire and rebuilding | row 6 | P | rd-fire: two houses rebuilt |
| The Fire: won | rebuild population in 6 months | C | rd-fire-win (16 Oct 1358, "Mission won") |
| Black Death: plague weeks | row 7 | P | rd-campaign-blackdeath, rd-plague, rd-siege-live: watched, never supplied or healed |
| Black Death: won / lost | play 4 months | N |  |

## Multiplayer (6 / 0 / 2)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Hot seat: set up, lobby, start | Multiplayer | C | rd-sweep-multiplayer |
| Hot seat: End Turn, two humans alternate | in game | C | rd-sweep-multiplayer |
| Hot seat: elections / auctions in turns | in game | N |  |
| Player-to-player offers (Competitors' office > Make offer), accept / counter | building 'Competition' | C | rd-sweep-multiplayer (accept, reject, take back) |
| Buy / sell company shares | Money lender | C | rd-sweep-multiplayer-shares, rd-war-reelect |
| Chat (Enter) | in game | C | rd-sweep-multiplayer |
| Save / load a multiplayer game | gear > Save | C | rd-sweep-multiplayer (and Trader list: take over an AI trader) |
| LAN / Internet host and join, /server /ip /name: /players: /password: flags | lobby or command line | N | two `rd` sessions play it (findings/multiplayer.md); not replayable yet |

## Town view and general views (5 / 6 / 2)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Click each action building (Lübeck) | town view | C | rd-buildings-tour |
| Open buildings in every other town type (Kontor town, trading station, river town) | enter from sea map | P | Torun, Cologne, Aalborg, Rostock, Edinburgh, Bremen partly (rd-builder-tycoon-2) |
| Town information (statue) / goods of a foreign town from the sea map | statue / left-click town | P | Lübeck only |
| House info, rent levels per class | click own house | P | rd-fire-win, rd-town-tour, rd-sweep-town-windows: rent set; not every class |
| Citizens: click for opinion; travellers on roads | click a person | P | rd-fire-win, rd-sweep-town-windows: citizens; travellers never |
| Own-buildings filter | top bar 960,12 | C | rd-views-survey |
| Inhabitants panel | top bar 55,14 | C | rd-views-survey |
| Minimap: move view; toggle town / sea (F5) | minimap | C | rd-views-survey |
| Scroll by arrows / screen edge | arrow keys | C | rh-trade-1 |
| Weather: rain, snow, frost, frozen port | play winters | P | rd-winter-ice, rd-storm |
| Feast day seen in the town view (entertainers) | be in town on the day | N | creatures_j (CJongleur...) |
| Siege seen in the town view (troops, ram, breach) | be in the besieged town | N | creatures_j / creatures_a, town_guard |
| Hover tooltips | hover | P | rd-sea-orders (towns on the sea map); siege / plague texts not asserted |

## Trading office (Kontor) (6 / 4 / 1)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Build an office in another town (reputation gate, refusal) | build menu / office | P | rd-production-chain, rd-builder-tycoon built; refusal text never |
| Total tab (P&L) | office 411 | C | rd-manager |
| Hire / dismiss manager | Total | C | rd-manager |
| Stock of goods tab | 433 | C | rd-buildings-tour |
| Stock of weapons tab | 455 | P | rd-weapons-trader |
| Warehouse tab: required / actual space, hire guards | 477 | C | rd-fire-win (guards lowered and raised) |
| Trading Office tab: manager buy / sell / store orders | 499 | C | rd-manager, rd-production-chain, rd-builder-tycoon-2 |
| Personal tab: reputation, children | 521 | P | rd-child |
| Move home town | 543 | C | rd-sweep-town-windows (there and back, op 0x3e) |
| Storage overflow rent | fill past capacity | N |  |
| Thieves / office raid on us; our raid on a rival (tavern burglar) | tavern burglar | P | rd-war-outlaws: burglary at a rival bought (45,500); a raid on us never |

## Trade window (6 / 2 / 0)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Town → Office buy / sell, quantities 1/5/50/Max | Space | C | rd-sell-goods |
| Town ↔ ship | Space with ship | C | rd-first-voyage |
| Ship ↔ Office | mode 480 | C | rd-ship-office-transfer |
| Weapons mode Office ↔ ship | mode 530 | C | rd-outfitting |
| Convoy trade window | convoy selected | C | rd-convoy-trade |
| Quantity keys 1-4 | keys | C | rd-sweep-ships-map |
| Refusals: no money, no space, nothing in stock | buy too much | P | money clamp only |
| Buy/sell in a town without an office (ship only); boycotted / besieged town | dock there | P |  |

## Market hall, harbour master, competitors (2 / 1 / 0)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Stock of goods / Production / Consumption pages | market hall 411/438/465 | C | rd-buildings-tour |
| Harbourmaster ship list, sort by each column | lighthouse | P | rd-sweep-town-windows: sort; not every column |
| Competitors list and each rival's office page | Competition | C | rd-sweep-town-windows, rd-town-tour |

## Town gate (Prince) (10 / 0 / 0)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Refusal below Councillor | gate | C | rd-buildings-tour |
| Sell goods to the Prince | 486 | C | rd-rank-up |
| Delivery agreement taken and delivered | 508 | C | rd-prince-delivery, rd-town-tour |
| Delivery agreement broken | miss a date | C | rd-war-mayor |
| Presents (mayor) and mood page | 464 | C | rd-mayor-term |
| Loan of goods to the Prince on credit (Patrician+) | letter, then 530 | C | rd-war-outlaws: letter, gate Loan, repaid (reduced) |
| Overland route deliveries | 552 | C | rd-overland-route |
| War: Attack (sortie) | gate during siege, mayor | C | rd-war-sortie (op 0x90) |
| War: Surrender | same | C | rd-war-surr |
| War: Buy freedom (accepted / too low / derisory) | same | C | rd-war-buy, rd-war-mayor |

## Barn (overland transport) (2 / 0 / 1)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Open the barn | barn | C | rd-buildings-tour (Lübeck, no route) |
| Send carts office → office, choose guards | barn in Cologne/Bremen after the route | C | rd-builder-tycoon-2, rd-sweep-town-windows (min and max guards) |
| Robbery of a shipment; cancel | low guards | N | low guards; cancel never |

## Tavern (11 / 3 / 8)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Hire sailors | Sailors | C | rd-shipyard |
| Refusal: sailor reputation too low | dismiss captains first | N |  |
| Hire a captain | Captain | C | rd-auto-route |
| Ordinary trader: accept offer | Trader | C | rd-weapons-trader |
| Trader asks to rent storage | Trader / side room | N |  |
| Contract broker hand-over | after a town-hall order | C | rd-contract, rd-price-guarantee |
| Weapons dealer | Weapons dealer | C | rd-weapons-trader |
| Caught talking to outlaws (charge) | repeat | N |  |
| Hire a pirate: before the town | Pirate | C | rd-hire-pirate |
| Hire a pirate: whole Hanse; pirate caught, you pay | Pirate | P | rd-war-outlaws: hired for all the Hanse, booty letters; caught never |
| Burglar: buy a burglary | Burglar | C | rd-war-outlaws |
| Informer: buy a tip | Informer | C | rd-tavern-people |
| Traveller accepted and delivered / late | Traveller | P | rd-tavern-people; late never |
| Side room: smuggling | Side room | C | rd-smuggler, rd-trial-acquit |
| Side room: escort | Side room | C | rd-sweep-town-windows |
| Side room: transport order | Side room | P | seen, not taken |
| Side room: treasure map (pieces, dig) | Side room | N |  |
| Side room: destroy-a-pirate bounty | Side room | N |  |
| Side room: patrol a route (known crash) | Side room | N | save first |
| Storage rental / goods buyer / donation requests | letters, side room | N |  |
| Taxi of 3+ towns in order | side room | N |  |
| Town hall cellar (flavour) | town hall | C | rd-fire-win |

## Shipyard (5 / 2 / 2)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Build snaikka / crayer | Building contract | C | rd-shipyard, rd-fleet-build |
| Build cog / hulk | Building contract | P | rd-builder-tycoon (cogs); hulk never (needs yard experience or 1350+) |
| River yard (snaikka / crayer only) | Cologne / Torun yard | N |  |
| Short of materials (red Execute) | order without pitch | P | seen in play |
| Order list, cancel a contract (90 %) | List of contracts | C | rd-sweep-town-windows (op 0x2f) |
| Repair one ship; repair list; cancel a repair | Repair ship | C | rd-repair-damage, rd-sweep-town-windows (cancel) |
| Improve ship level 1 and 2 | Improve | C | rd-repair (level 1), rd-sweep-town-windows, rd-builder-tycoon-3 (level 2) |
| Rename | Ship's name | C | rd-repair, rd-town-tour |
| Trading station repair dock | Ripen etc. | N |  |

## Weapon smith, arsenal (5 / 3 / 0)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Buy ship weapons: small catapult | smith | C | rd-weapons-trader |
| Each other type: ballista, large catapult / ballista, bombard, cannon; sell back | smith | P | some bought, sold back in rd-sweep-town-windows; bombard / cannon unverified |
| Cutlasses | smith | C | rd-outfitting |
| Hand weapons as mayor, priority column | smith tab 2 | C | rd-war-mayor, rd-sweep-town-windows |
| Alderman buys in a town with an office | smith | C | rd-alderman-powers |
| Form a unit | arsenal | C | rd-mayor-term |
| Dismiss a unit / unit in training | arsenal | P | rd-war-mayor: a town watch dismissed; unit in training never |
| Each troop type (watch, archers, crossbow, musket) | arsenal | P | rd-war-mayor: watch, archers, crossbow; musket refused (no carbines) |

## Money lender (4 / 3 / 0)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Take and repay a loan | 411/438 | C | rd-loan |
| Part repayment; three loans; refusal | Repay | P | rd-sweep-town-windows, rd-war-reelect, rd-builder-tycoon-3: three loans and the fourth refused; part repayment never |
| Fail to repay your own loan (your goods impounded) | let it run out | C | rd-sweep-town-windows, rd-builder-tycoon-3 |
| Grant a loan, repaid | 465 | C | rd-grant-loan |
| Borrower defaults, impound / release / wait | due letter | P | impound (rd-loan-default, rd-war-reelect); release, wait never |
| Granted loans list | 492 | P |  |
| Shares | 519/546 | C | rd-sweep-multiplayer-shares, rd-war-reelect (own company, single player) |

## Guild (9 / 1 / 1)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Join (and refusal when poor) | 411 | C | rd-guild-auction |
| Auction a ship | 433 | C | rd-guild-auction |
| Auction a building | building tab | C | rd-business-auction, rd-town-tour |
| Bid in the auction hall | 455 | P | rd-town-tour: our own house auctioned and the hall opened; a bid as buyer never (ops 0x33 / 0x35) |
| Public convoys page | 477 | C | rd-public-convoy, rd-town-tour |
| Members page | 499 | C | rd-sweep-town-windows, rd-town-tour |
| Goods trading centres (Mediterranean map) | 521 | C | rd-sweep-town-windows |
| Trade contracts page | 543 | C | rd-sweep-town-windows |
| Expedition: Explore | convoy at SW sea arm | C | rd-expedition |
| Expedition: Trade, Contracts; contract fulfilled / expired | same | C | rd-expedition-trade, rd-med-contract, rd-expedition-contract |
| Expedition losses: pirates, storm; the far 'America' destination | hulk + sailing-5 captain | N |  |

## Town hall (7 / 2 / 1)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Public notices, accept: bonus / price guarantee | 409 | C | rd-contract, rd-price-guarantee, rd-news-council |
| Notice kinds: plain supply, escort, other; five at once; failure | 409 | P | rd-sweep-town-windows: three accepted and failed |
| Outrigger: offer, post a ship, paid, flees | 431 | P | rd-war-mayor, rd-sweep-town-windows: posted and paid; rd-war-reelect: recalled; flees never |
| Town info, candidature Yes / No | 453 | C | rd-town-hall, rd-sweep-town-windows, rd-news-council |
| Hanseatic info | 475 | C | rd-town-hall |
| Cellar | 519 | C | rd-sweep-town-windows |
| Town coffers: balance, this / last month | 541 | C | rd-mayor-term |
| Donate gold / Take gold | 541 | C | rd-mayor-term, rd-mayor |
| Coffers in the red (guards quit) | spend past zero | N |  |
| Alderman's office: offers, accept | 563 | C | rd-alderman |

## Church, market square, bath (5 / 2 / 1)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Pray | church 411 | C | rd-fire-win |
| Feed the poor | 438 | C | rd-fire-win (fish, grain, meat, beer; too small a gift) |
| Donation | 465 | C | rd-social |
| Extension levels 1-3 | 492 | P | level 1 (rd-patrician-free, rd-sweep-town-windows) |
| Feast | market square | C | rd-social, rd-marriage |
| Feast failed / too few goods / cancel | announce with empty office | N |  |
| Bath bribe accepted / refused | bath | C | rd-social, rd-alderman-powers |
| Have a bath with nobody there | bath | P |  |

## Construction (each type) (28 / 3 / 6)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Trading office | hammer 1165,285 | C | rd-production-chain |
| Warehouse | hammer 1165,285 | C | rd-builder-tycoon |
| Half-timbered house | hammer 1165,285 | C | rd-fire, rd-builder-tycoon-2 |
| Gabled house | hammer 1165,285 | C | rd-builder-tycoon-2 |
| Merchant's house | hammer 1165,285 | C | rd-builder-tycoon-3 |
| Road (drag / single) | hammer 1165,285 | P | rd-fire-win, rd-builder-tycoon: "build street"; a dragged stretch never |
| Well | hammer 1165,285 | C | rd-fire-win, rd-builder-tycoon |
| Mint | hammer 1165,285 | C | rd-builder-tycoon-2 |
| School | hammer 1165,285 | C | rd-builder-tycoon-2 |
| Hospital (after first wall extension) | hammer 1165,285 | N |  |
| Chapel | hammer 1165,285 | N |  |
| Monument (awarded) | hammer 1165,285 | N | needs 2nd mayor term |
| Iron works | hammer 1165,285 | C | rd-builder-tycoon-2 |
| Fishery (fish) | hammer 1165,285 | N |  |
| Fishery (whaling) | hammer 1165,285 | N |  |
| Grain farm | hammer 1165,285 | C | rd-builder-tycoon, -2 |
| Hemp farm | hammer 1165,285 | C | rd-builder-tycoon, -2 |
| Apiary | hammer 1165,285 | C | rd-builder-tycoon-2 |
| Sawmill | hammer 1165,285 | C | rd-builder-tycoon, -2 |
| Sheep farm | hammer 1165,285 | C | rd-builder-tycoon-2 |
| Cattle farm | hammer 1165,285 | C | rd-production-chain |
| Winery | hammer 1165,285 | C | rd-builder-tycoon-3 |
| Brewery | hammer 1165,285 | C | rd-builder-tycoon-2 |
| Hunting lodge | hammer 1165,285 | C | rd-builder-tycoon-2 |
| Pitch maker | hammer 1165,285 | C | rd-builder-tycoon, -2 |
| Salt works | hammer 1165,285 | C | rd-builder-tycoon-2 |
| Pottery | hammer 1165,285 | C | rd-builder-tycoon-2 |
| Weaving mill | hammer 1165,285 | C | rd-builder-tycoon-2 |
| Workshop | hammer 1165,285 | C | rd-builder-tycoon, -2 |
| Brickworks | hammer 1165,285 | C | rd-production, rd-builder-tycoon |
| Port bombard | hammer 1165,285 | C | rd-mayor-term |
| Gate bombard | hammer 1165,285 | C | rd-war-mayor |
| Port cannon upgrade | hammer 1165,285 | N |  |
| Gate cannon upgrade | hammer 1165,285 | C | rd-war-mayor |
| Pitch shoot | hammer 1165,285 | C | rd-war-mayor |
| Town wall extension | hammer 1165,285 | P | founded town's wall only (rd-found-town) |
| Refused placement (red ghost, no room, no materials, during siege) | hammer 1165,285 | P | rd-war-mayor: "Not enough materials" seen; during siege never |

## Running buildings (3 / 1 / 2)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Business panel: capacity - / + | click business | C | rd-production-chain |
| Demolish | tab 1043 | C | rd-builder-tycoon-3, rd-sweep-town-windows |
| Auction | tab 1082 | C | rd-business-auction, rd-builder-tycoon-3 |
| Bonus at 3 / 6 / 9 businesses of one type | build many | N |  |
| Winter output drop, idle for lack of input / workers | winter | P |  |
| Buying an AI merchant's house (bug) | guild member | N |  |

## Goods produced by the player (all 20 are trade goods) (3 / 15 / 2)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| beer | its business, then office stock | P | business run (brewery, rd-builder-tycoon-2); output not asserted |
| bricks | its business, then office stock | C | rd-production |
| cloth | its business, then office stock | P | business run (weaving mill, rd-builder-tycoon-2); output not asserted |
| fish | its business, then office stock | N |  |
| furs / skins | its business, then office stock | P | business run (hunting lodge, rd-builder-tycoon-2); output not asserted |
| grain | its business, then office stock | P | business run (rd-builder-tycoon); output not asserted |
| hemp | its business, then office stock | P | business run (rd-builder-tycoon); output not asserted |
| honey | its business, then office stock | C | rd-builder-tycoon-3 |
| iron goods | its business, then office stock | P | business run (workshops, rd-production-chain); output not asserted |
| leather | its business, then office stock | P | cattle farm, rd-production-chain; output not asserted |
| meat | its business, then office stock | P | cattle farm, rd-production-chain; output not asserted |
| pig iron | its business, then office stock | P | business run (smelters, rd-builder-tycoon-2); output not asserted |
| pitch | its business, then office stock | P | business run (rd-builder-tycoon); output not asserted |
| pottery | its business, then office stock | P | business run (rd-builder-tycoon-2); output not asserted |
| salt | its business, then office stock | P | business run (rd-builder-tycoon-2); output not asserted |
| spices (import / Med only) | its business, then office stock | P | rd-expedition-trade |
| whale oil | its business, then office stock | N |  |
| wine | its business, then office stock | C | rd-builder-tycoon-3 |
| timber | its business, then office stock | P | business run (sawmills, rd-production-chain); output not asserted |
| wool | its business, then office stock | P | business run (sheep farm, rd-builder-tycoon-2); output not asserted |

## Ships, crew, captains, sea map (10 / 4 / 2)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Select, send to a town, dock | Tab, right-click | C | rd-first-voyage |
| Sail to open water; waypoints (Ctrl+right); drag the route line | sea map | C | rd-sweep-ships-map, rd-sea-orders, rd-convoy-orders |
| Multi-select (drag box, Ctrl+click) | sea map / lists | C | rd-sweep-ships-map, rd-sea-orders, rd-convoy-orders |
| Control groups: Ctrl+digit store, digit recall | keys | N | op 0xbf, 0x4247a0 (not in the manual) |
| Ship panel: goods / crew / deck | ship menu | C | rd-sweep-ships-map |
| Move crew / captain / cutlasses between ships | right-click other own ship | P | rd-convoy, rd-sweep-town-windows; cutlass move not asserted |
| Dismiss captain (sailor reputation 0) | crew panel | C | rd-sweep-ships-map |
| Captain skills growing; wage | play | P |  |
| Morale, shore leave | long voyage | N |  |
| Mutiny (ship lost crew and cargo) | ignore morale | P | refusal to sail only (pilot) |
| Blocked: crew, overload, damage, repair, blockade, outrigger (each message) | try to sail | P | crew only |
| Ship overview F6: columns, sort, jump, select | F6 | C | rd-views-survey, rd-sweep-ships-map, rd-sea-orders |
| Sea view's four counters (ships / convoys, port / sea) | top bar | C | rd-sweep-ships-map, rd-sea-orders |
| Storm damage, avoidance, sinking | winter | C | rd-storm |
| Ice-bound port | winter east | C | rd-winter-ice |
| Wear and tear, slow damaged ship | long run | C | rd-repair-damage |

## Convoys (3 / 0 / 5)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Form private | ship menu 1168 | C | rd-convoy |
| Public: form, sail, AI joins and pays | guild member | C | rd-public-convoy, rd-convoy-joiner |
| Join a rival's public convoy; leave at sea | ship menu | N |  |
| Leave / disband | ship menu | C | rd-convoy-leave, rd-convoy-orders, rd-expedition-contract |
| Change the convoy's destination while waiting | guild / panel | N | op 0x20 |
| Dissolve with joiners (penalty) | disband | N |  |
| Convoy with a blocked member (remove-and-sail dialog) | damage a member | N |  |
| Convoy display option (all ships / lead) | Options | N |  |

## Automatic trade routes (6 / 2 / 0)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Create, buy / sell, activate (ship) | Auto trade 1250 | C | rd-auto-route, rd-route-steady |
| Convoy route | same | C | rd-route-convoy |
| Office load / unload actions | goods editor | C | rd-production-chain |
| Set-all / Max / zero / undo, goods priority drag | editor bottom | P | rd-sweep-ships-map: buttons; a priority drag not asserted |
| Town order drag; delete stop; 10 stops | route panel | P | rd-sweep-ships-map: stop removed, 11 entered; order drag not asserted |
| Skip town / repair-only flags | button right of town | C | rd-sweep-ships-map |
| Save / load / delete a route file | File 1160,451 | C | rd-builder-tycoon-2, rd-sweep-ships-map |
| Route halts itself (unprofitable) | bad limits | C | rd-route-months |

## Sea battles and piracy (12 / 6 / 3)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Auto-resolved battle (lost) | attack | C | rd-sea-battle |
| Manual battle, automatic sailing + fire | Steer manually | C | rd-battle-won, rd-battle-manual, rd-boarding-battle |
| Sail notches / PgUp PgDn; steer by water click | battle | P | rd-pirate-line (keys and water clicks sent; effect on the notches not measured) |
| Fire button / Space / Num-0 | battle | P | rd-pirate-line (sent; no effect out of range) |
| Capture (Ins) | battle | C | rd-battle-won, rd-boarding-battle |
| Plunder (Del) | battle | P | button used (rd-battle-manual), no loot |
| Flee (Home), Quit | battle | C | rd-pirate-line |
| White flag (End), ours and theirs | battle | N | op 0x98/0x9a, 610c09 |
| Sinking a ship | battle | C | rd-sink-ship |
| Multi-ship: select all, per-ship orders | battle | C | rd-battle-save-load, rd-town-raid-manual |
| Battle in a port (always manual); attack on a docked foreign ship | right-click in town view | N |  |
| Attacked while a convoy | sail past pirates | P | rd-battle-save-load: we attack a convoy |
| Pirate hunt of a notorious pirate | informer / sea map | C | rd-pirate-hunt |
| Raise the Jolly Roger | crew panel | C | rd-piracy-trial |
| Attack an AI merchant as pirate (plunder / capture) | flag up | P | rd-pirate-line: attacked, they fled; no loot, no capture |
| Attack a town from the sea (towers, outriggers) | flag up, sail in | C | rd-town-raid-manual (manual, won), rd-town-raid-lost, rd-piracy-trial, rd-pirate-line-2 |
| Town plundered → jail (crime 15) | beat the towers | C | rd-pirate-line-2 (16-week port ban), rd-town-raid-manual (loot) |
| Break a blockade with a pirate fleet | attack guard ships | N |  |
| Pirate hideout: lost / won | Alderman mission | C | rd-pirate-hideout, rd-hideout-won |
| Trial: convicted / acquitted | crime | C | rd-hanse-measure, rd-trial-acquit |
| Trial: other crimes (piracy, raid, violence), jail term, captain jailed | crimes | P | crimes 8, 13 (rd-war-outlaws: town attack on Riga, verdict grave piracy, fine 30,500); crime 15 jail term: rd-pirate-line-2 |

## Town attacks and events (9 / 3 / 5)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Land siege watched start to fall | Black Death | C | rd-siege-live, rd-siege-watch |
| Siege as lord mayor (defend, repair after) | mayor + Prince angry | C | rd-war-mayor, rd-war-sortie, rd-war-buy, rd-war-surr |
| Deliver to a besieged town (reputation) | sail in | C | rd-war-reelect |
| Avert a siege by meeting the Prince's demand | letter | N | type 9 record 4e2824 never |
| Mercenary siege | random | C | rd-war-mayor, rd-war-sortie |
| Sea attack on your town while mayor | pirates | N |  |
| Plague | Black Death | C | rd-plague |
| Plague healed by hospitals / chapels / wells | build | N |  |
| Famine | starve a town | N |  |
| Fire | The Fire | C | rd-fire |
| Fire in a free game | play years | N |  |
| Blockade (Hanse) | Diet | C | rd-hanse-blockade |
| Boycott: run out, breached | Diet | C | rd-hanse-measure |
| Town event: export tax / extra tax / warehouse looting / pirates sent | random | P | export tax only |
| Plundering hordes at the home town | random | C | rd-war-outlaws: Luebeck besieged by plundering masses, not mayor |
| Drunken crew, rotten ship, kobold | random missions | P | rd-war-outlaws: drunken crew letter; rotten ship, kobold never |
| Historical yearly news (1305-1669) | play years | P | chronicle |

## Career and politics (17 / 1 / 4)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Trader / Merchant / Travelling merchant | monthly review | C | rd-fleet-build, rd-pilot-trade |
| Councillor | review | C | rd-rank-up, rd-fleet-build |
| Patrician | review | C | rd-patrician-free |
| Offices lost, rank kept | lose election | C | rd-demotion |
| Lord Mayor elected | January | C | rd-mayor |
| Lord Mayor lost / re-elected | January | C | rd-alderman-elected, rd-war-reelect, rd-builder-tycoon-2 |
| Mayor in a town other than Lübeck | move home | N |  |
| Candidate for Alderman | 2-3 missions | C | rd-alderman-elected |
| Alderman elected; lost at the next Diet | September | C | rd-alderman-elected, rd-hanse-blockade |
| Council motion: extra tax | Town info | C | rd-extra-tax |
| Motion: head tax |  | C | rd-council-meeting |
| Motion: expand military |  | C | rd-mayor-term |
| Motion: enlarge walls (and its bill) |  | C | rd-war-mayor |
| Vote in council with bribes | bath + chamber | C | rd-war-mayor, rd-news-council |
| Hanse Day: extraordinary, fine | Alderman's office | C | rd-alderman-powers |
| Hanse Day: boycott, blockade |  | C | rd-hanse-measure, rd-hanse-blockade |
| Hanse Day: pirate-hunt convoy |  | N | read as unreachable (advice never 0) |
| Marriage: broker, accept, wedding, dowry | letters | C | rd-marriage, rd-town-tour, rd-expedition-contract |
| Marriage: decline broker / candidate | letters | N |  |
| Children | years | C | rd-child |
| Reputation read from a citizen | click | P | rd-sweep-town-windows, rd-fire-win: citizens clicked |
| Underworld reputation | Personal tab | N |  |

## Alderman missions (6 / 0 / 2)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Overland route completed |  | C | rd-overland-route |
| Overland route failed |  | C | rd-overland-fail |
| Found a town |  | C | rd-found-town |
| Found a town: failed; a second site |  | N |  |
| Hunt a pirate |  | C | rd-pirate-hunt |
| Pirate hideout |  | C | rd-hideout-won |
| Bring a town to prosperity (kind 4) | accept it | N |  |
| One at a time |  | C | rd-mission-lock |

## Statistics, chronicle, news (3 / 3 / 0)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Company pages (overview, goods supply), each period button | coins 1040,10 | P | rd-views-survey; ui_statistics_chart 49e850 never |
| Competition tab | 1105 | C | rd-views-survey |
| Town data tab: every sub-page | 1170 | P |  |
| Town comparison: every item | 1235 | P |  |
| Chronicle, scroll | hourglass | C | rd-views-survey, rd-sweep-town-windows |
| News: three filters, open, Del | F7 | C | rd-views-survey, rd-news-council |

## Victory, defeat, end (1 / 1 / 3)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Goal reached → ask to continue | objective game | N |  |
| Goal missed by time | objective game | P | The Fire loss popup; rd-riga-courier: time limit reached |
| Game ends table | end | C | rd-riga-courier; its X quits |
| Bankruptcy / lose every ship and office | debts | N |  |
| Another trader wins first | objective game | N |  |

## Save and load (4 / 1 / 0)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Save in game, name typed | gear > Save | C | rd-save-load |
| Overwrite an existing name | Save | P |  |
| Load in game | gear > Load | C | rd-save-load, rd-battle-save-load (inside a battle) |
| Campaign save / load |  | C | rd-missions-load-* |
| Autosave; delete savegame |  | C | rd-sweep-menus |

## Hotkeys (manual appendix + 0x4247a0) (17 / 2 / 1)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Space: trade window | key | C |  |
| Tab: next own ship | key | C |  |
| Shift / CapsLock + Tab: previous | key | C | rd-sweep-ships-map |
| Tab on the sea map / inside windows | key | C | rd-sweep-ships-map |
| Keypad + | key | C |  |
| Keypad - | key | C | rd-sweep-ships-map |
| Pause | key | C | rd-sweep-ships-map |
| ESC: close window / options / skip | key | C | rd-expedition* |
| Arrows | key | C | rh-trade-1 |
| F5 minimap | key | C | rd-views-survey |
| F6 ship list | key | C |  |
| F7 news | key | C |  |
| F8 leave town | key | C |  |
| F12 fast forward | key | C |  |
| F1-F4, F9-F11 (check they do nothing) | key | C | rd-sweep-ships-map |
| Del: delete message | key | C | rd-views-survey |
| Enter: chat box; text 'players' is special-cased | key | C | rd-sweep-multiplayer |
| 1-9: ship groups | key | P | rd-sweep-ships-map (task item); op 0xbf is the other players' variant and never runs |
| Battle PgUp / PgDn / Space / Num0 | key | N |  |
| Battle Ins / Del / Home / End | key | P | End never |

## Operations never executed

Dispatcher `op_dispatch@0x535760` (0x14-byte records, `op_code_t` in `kb/types.h`). Of the operations with a handler
function of their own, these have never run. Cases handled inline in the dispatcher cannot be seen by function evidence.
The 11 newest scenarios are not in the evidence file.

| op | handler | what |
|---|---|---|
| 0x13 | `op_captain_event_39@0x538c40` | marks a captain, schedules a type 39 record |
| 0x20 | `op_convoy_depart@0x539cf0` | a docked convoy casts off for a town after a delay |
| 0x33 | `op_auction_bid@0x53a010` | bid in an open auction |
| 0x35 | `op_auction_set_limit@0x53a170` | auction limit |
| 0x43 | `op_councillor_bribe_refused@0x53ad10` | a councillor refuses further bribes |
| 0x54 | `op_mission_passenger_board@0x53ca30` | a mission's passenger boards |
| 0x5c | `op_arms_trade@0x53d6d0` | ship weapons or cutlasses between an office and the town |
| 0xa2–0xa5, 0xa9 | `op_lobby_*@0x541840`.. | network lobby |
| 0xb2 | `op_merchants_create_ai_town@0x542980` | AI merchants for a town without an office |
| 0xb8 | `op_sync_request_check@0x542f10` | network state check |

## Scheduler types never run

Dispatcher `sched_run_due@0x4d85c0` (24-byte records, type at +6; `sched_type_t`): 52 of 58 types have run.

| type | handler | what / how to provoke |
|---|---|---|
| 9 | `sched_run_harvest@0x4e2824` | an unusual harvest in a town |
| 11 | `sched_run_new_ship@0x4e37f4` | a rich AI merchant repeats an order: long games |
| 39 | `sched_run_captain_leaves@0x4ddc00` | a captain leaves |
| 40 | `sched_run_captain_demand@0x4ddf40` | a captain's demand |
| 41 | `sched_run_captain_tavern@0x4dde70` | a captain waits in a tavern, then goes |
| 45 | `sched_run_auto_bid@0x4e2bc4` | a bid limit left in the guild window: set one and wait |

## Code the shipped game cannot reach (do not chase)

- The developers' `CDebugWnd` (`debug_window`, `debug_dialogs`, about 50 KB): its only window creator `0x4105d0`
  ("Patrizier 2 Debug Window") has no caller and no pointer anywhere in the exe; no hotkey, ini switch or flag opens it.
  It does work when called: `debug_wnd_ctor@0x4103d0`, then `debug_wnd_create@0x4105d0`.
  WinMain `0x463240` reads only `/server`, `/ip`, `/name:`, `/players:`, `/password:`, `/norescheck`, `/nointro`,
  `/lowintro`.
- The statistics window has two tabs without a button, "Debug A" and "Debug B", with nine working pages (`0x13..0x1b` of
  `ui_chart_window_set_page@0x4a5dd0`). The first page of each tab is a byte at `+0xb4..+0xba` of the menu object `0x6ce6d8`.
- Statically dead elsewhere (no caller, no pointer): most of `gfx_font` (about 5 KB), parts of `ui_viper_list`,
  `ui_side_menu_ship`, `ui_screen`, `ui_building_info`, `ui_texture_button`, `engine_boot`. By this test about 120 KB of
  engine code is dead (a heuristic: a vtable slot keeps a function "live" even if never called).
