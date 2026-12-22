# Coverage matrix: every feature of Patrician III and what the corpus exercises

State 2026-12-22, 97 scenarios. **C** covered by a scenario · **P** partly (what is missing in the note) · **N** never.
Judged from the task files, the probe reports (`docs/PROGRESS.md`, findings) and function coverage
(`/mnt/ephemeral/openmare/coverage_union.json`), not from scenario names. Module byte figures are unreached bytes.
Sources of the feature list: the manual, `docs/reference/game-guide.md`, the mission files, the exe's op / scheduler
dispatchers and key handler. Update a row when a scenario is filed.

**Total: 384 rows — 158 covered, 74 partly, 152 never.**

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

## Single game set-up (11 / 2 / 4)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Defaults and Start | Start cg:687,561 | C | rh-newgame |
| First / last name typed | click the field | C | rd-sweep-menus |
| Gender female | value column | C | rd-sweep-menus |
| World map: Standard | default | C | rh-newgame |
| World map: custom (map editor .gmf) | World map value | P | rd-sweep-multiplayer: the shipped 24-town map Standard24; an editor .gmf never |
| Home town other than Lübeck (12 Hanse towns, start-town map) | click Home town | C | rd-sweep-menus (Visby) |
| Starting year (1350+: hulks at the start) | value column | C | rd-sweep-menus (1355) |
| Difficulty presets (5) | value column | C | rd-sweep-menus |
| Details: trade, reputation, needs, sea battles, pirates, Prince, capital, ships (low / normal / high) | Details button | C | rd-sweep-menus |
| Objective None | default | C | every free game |
| Objective Lord Mayor (time limit), won and lost | Objective value | N | goal checker 0x4e4a44 end arms, ui_game_over |
| Objective Alderman (time limit) | Objective value | P | rd-sweep-menus: chosen and started; never won or lost |
| Objective balance of points | Objective value | N |  |
| Objective balance of wealth | Objective value | N |  |
| Objective Hanse population | Objective value | N |  |
| Initial game speed | value column | C | rd-sweep-menus |
| Back button | ~cg:525,561 | C | rd-sweep-menus |

## Tutorial and campaigns (5 / 7 / 6)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Tutorial 1 (interface), pages | Tutorial list | P | started, not read through (rd-missions-start-*) |
| Tutorials 2-4 pages | Tutorial list | P | rd-tutorials (not all pages) |
| Tutorial 5: sea battles (starts in manual battle) | Tutorial list | P | rd-tutorials; the battle was not fought |
| The advancement: start | Campaign row 1 | C | rd-missions-start-1 |
| The advancement: each stage goal met, won (Trader → Lord Mayor) | play it | N |  |
| The advancement: lost by time | play it | N |  |
| The flying trader: start | row 2 | C | rd-missions-start-1..3 |
| The flying trader: story chain, kobold / ghost ship, confiscation, move to Bremen, win | play it | N |  |
| Rise of the Hanseatic League: start | row 3 | C | rh-campaign-church |
| Rise of the Hanseatic League: sub-missions and win | play it | N |  |
| Reorganisation: start | row 4 | C | rd-missions-start-* |
| Reorganisation: played / won / lost | play it | P | used as a battle sandbox (rd-battle-won, rd-public-convoy); the goal never judged |
| Poor Harvest: start | row 5 | C | rd-missions-start-* |
| Poor Harvest: played to the end of March | play it | C | rd-poor-harvest |
| The Fire: fire and rebuilding | row 6 | P | rd-fire: two houses rebuilt |
| The Fire: won | rebuild population in 6 months | C | rd-fire-win (16 Oct 1358, "Mission won") |
| Black Death: plague weeks | row 7 | P | rd-plague, rd-siege-live: watched, never supplied or healed |
| Black Death: won / lost | play 4 months | N |  |

## Multiplayer (6 / 0 / 2)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Hot seat: set up, lobby, start | Multiplayer | C | rd-sweep-multiplayer |
| Hot seat: End Turn, two humans alternate | in game | C | rd-sweep-multiplayer |
| Hot seat: elections / auctions in turns | in game | N |  |
| Player-to-player offers (Competitors' office > Make offer), accept / counter | building 'Competition' | C | rd-sweep-multiplayer (accept, reject, take back) |
| Buy / sell company shares | Money lender | C | rd-sweep-multiplayer-shares (sell, buy, buy back) |
| Chat (Enter) | in game | C | rd-sweep-multiplayer |
| Save / load a multiplayer game | gear > Save | C | rd-sweep-multiplayer (and Trader list: take over an AI trader) |
| LAN / Internet host and join, /server /ip /name: /players: /password: flags | lobby or command line | N | two `rd` sessions play it (findings/multiplayer.md); not replayable yet |

## Town view and general views (5 / 5 / 3)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Click each action building (Lübeck) | town view | C | rd-buildings-tour |
| Open buildings in every other town type (Kontor town, trading station, river town) | enter from sea map | P | Torun, Cologne, Aalborg, Rostock, Edinburgh partly |
| Town information (statue) / goods of a foreign town from the sea map | statue / left-click town | P | Lübeck only |
| House info, rent levels per class | click own house | P | rd-fire-win: half-timbered set to low rent; other classes never |
| Citizens: click for opinion; travellers on roads | click a person | P | rd-fire-win: a citizen's opinion; travellers never |
| Own-buildings filter | top bar 960,12 | C | rd-views-survey |
| Inhabitants panel | top bar 55,14 | C | rd-views-survey |
| Minimap: move view; toggle town / sea (F5) | minimap | C | rd-views-survey |
| Scroll by arrows / screen edge | arrow keys | C | rh-trade-1 |
| Weather: rain, snow, frost, frozen port | play winters | P | rd-winter-ice, rd-storm |
| Feast day seen in the town view (entertainers) | be in town on the day | N | creatures_j (CJongleur...) |
| Siege seen in the town view (troops, ram, breach) | be in the besieged town | N | creatures_j / creatures_a, town_guard |
| Hover tooltips | hover | P | in passing |

## Trading office (Kontor) (4 / 4 / 3)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Build an office in another town (reputation gate, refusal) | build menu / office | P | rd-production-chain built; refusal text never |
| Total tab (P&L) | office 411 | C | rd-manager |
| Hire / dismiss manager | Total | C | rd-manager |
| Stock of goods tab | 433 | C | rd-buildings-tour |
| Stock of weapons tab | 455 | P | rd-weapons-trader |
| Warehouse tab: required / actual space, hire guards | 477 | C | rd-fire-win (guards lowered and raised) |
| Trading Office tab: manager buy / sell / store orders | 499 | C | rd-manager, rd-production-chain |
| Personal tab: reputation, children | 521 | P | rd-child |
| Move home town | 543 | N | op 0x3e 53a810 |
| Storage overflow rent | fill past capacity | N |  |
| Thieves / office raid on us; our raid on a rival (tavern burglar) | tavern burglar | P | rd-war-outlaws: burglary at a rival bought (45,500); a raid on us never |

## Trade window (5 / 3 / 0)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Town → Office buy / sell, quantities 1/5/50/Max | Space | C | rd-sell-goods |
| Town ↔ ship | Space with ship | C | rd-first-voyage |
| Ship ↔ Office | mode 480 | C | rd-ship-office-transfer |
| Weapons mode Office ↔ ship | mode 530 | C | rd-outfitting |
| Convoy trade window | convoy selected | C | rd-convoy-trade |
| Quantity keys 1-4 | keys | P | used by the digit handler's group recall, not asserted in the window |
| Refusals: no money, no space, nothing in stock | buy too much | P | money clamp only |
| Buy/sell in a town without an office (ship only); boycotted / besieged town | dock there | P |  |

## Market hall, harbour master, competitors (1 / 2 / 0)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Stock of goods / Production / Consumption pages | market hall 411/438/465 | C | rd-buildings-tour |
| Harbourmaster ship list, sort by each column | lighthouse | P | opened; sorting not |
| Competitors list and each rival's office page | Competition | P | opened only |

## Town gate (Prince) (5 / 0 / 5)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Refusal below Councillor | gate | C | rd-buildings-tour |
| Sell goods to the Prince | 486 | C | rd-rank-up |
| Delivery agreement taken and delivered | 508 | C | rd-prince-delivery |
| Delivery agreement broken | miss a date | C | rd-war-mayor |
| Presents (mayor) and mood page | 464 | C | rd-mayor-term |
| Loan of goods to the Prince on credit (Patrician+) | letter, then 530 | C | rd-war-outlaws: letter, gate Loan, repaid (reduced) |
| Overland route deliveries | 552 | C | rd-overland-route |
| War: Attack (sortie) | gate during siege, mayor | N | op 0x90; 5f2f90/30b0/31c0 |
| War: Surrender | same | N |  |
| War: Buy freedom (accepted / too low / derisory) | same | N |  |

## Barn (overland transport) (1 / 0 / 2)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Open the barn | barn | C | rd-buildings-tour (Lübeck, no route) |
| Send carts office → office, choose guards | barn in Cologne/Bremen after the route | N | ui_loading_shed 5eaae0.., 5 KB |
| Robbery of a shipment; cancel | low guards | N | op 0x3a |

## Tavern (8 / 3 / 11)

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
| Side room: escort | Side room | P | seen, not taken |
| Side room: transport order | Side room | P | seen, not taken |
| Side room: treasure map (pieces, dig) | Side room | N |  |
| Side room: destroy-a-pirate bounty | Side room | N |  |
| Side room: patrol a route (known crash) | Side room | N | save first |
| Storage rental / goods buyer / donation requests | letters, side room | N |  |
| Taxi of 3+ towns in order | side room | N |  |
| Town hall cellar (flavour) | town hall | C | rd-fire-win |

## Shipyard (2 / 4 / 3)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Build snaikka / crayer | Building contract | C | rd-shipyard, rd-fleet-build |
| Build cog / hulk | Building contract | P | cog prices read; hulk never (needs yard experience or 1350+) |
| River yard (snaikka / crayer only) | Cologne / Torun yard | N |  |
| Short of materials (red Execute) | order without pitch | P | seen in play |
| Order list, cancel a contract (90 %) | List of contracts | N | op 0x2f 52b110 |
| Repair one ship; repair list; cancel a repair | Repair ship | P | rd-repair-damage; list / cancel never |
| Improve ship level 1 and 2 | Improve | P | level 1 (rd-repair) |
| Rename | Ship's name | C | rd-repair |
| Trading station repair dock | Ripen etc. | N |  |

## Weapon smith, arsenal (4 / 3 / 1)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Buy ship weapons: small catapult | smith | C | rd-weapons-trader |
| Each other type: ballista, large catapult / ballista, bombard, cannon; sell back | smith | P | some bought; bombard / cannon and selling unverified |
| Cutlasses | smith | C | rd-outfitting |
| Hand weapons as mayor, priority column | smith tab 2 | C | rd-war-mayor |
| Alderman buys in a town with an office | smith | C | rd-alderman-powers |
| Form a unit | arsenal | C | rd-mayor-term |
| Dismiss a unit / unit in training | arsenal | P | rd-war-mayor: a town watch dismissed; unit in training never |
| Each troop type (watch, archers, crossbow, musket) | arsenal | P | rd-war-mayor: watch, archers, crossbow; musket refused (no carbines) |

## Money lender (2 / 2 / 3)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Take and repay a loan | 411/438 | C | rd-loan |
| Part repayment; three loans; refusal | Repay | N |  |
| Fail to repay your own loan (your goods impounded) | let it run out | N |  |
| Grant a loan, repaid | 465 | C | rd-grant-loan |
| Borrower defaults, impound / release / wait | due letter | P | impound (rd-loan-default); release, wait never |
| Granted loans list | 492 | P |  |
| Shares | 519/546 | N | multiplayer |

## Guild (5 / 1 / 5)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Join (and refusal when poor) | 411 | C | rd-guild-auction |
| Auction a ship | 433 | C | rd-guild-auction |
| Auction a building | building tab | C | rd-business-auction |
| Bid in the auction hall | 455 | N | ops 0x33/0x34/0x35, ui_guild |
| Public convoys page | 477 | P | rd-public-convoy |
| Members page | 499 | N | ui_guild 5c59d0.. |
| Goods trading centres (Mediterranean map) | 521 | N |  |
| Trade contracts page | 543 | N |  |
| Expedition: Explore | convoy at SW sea arm | C | rd-expedition |
| Expedition: Trade, Contracts; contract fulfilled / expired | same | C | rd-expedition-trade, rd-med-contract |
| Expedition losses: pirates, storm; the far 'America' destination | hulk + sailing-5 captain | N |  |

## Town hall (5 / 1 / 4)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Public notices, accept: bonus / price guarantee | 409 | C | rd-contract, rd-price-guarantee |
| Notice kinds: plain supply, escort, other; five at once; failure | 409 | N |  |
| Outrigger: offer, post a ship, paid, flees | 431 | P | rd-war-mayor: posted and paid; flees never |
| Town info, candidature Yes / No | 453 | P | flag toggled (rd-town-hall) |
| Hanseatic info | 475 | C | rd-town-hall |
| Cellar | 519 | N |  |
| Town coffers: balance, this / last month | 541 | C | rd-mayor-term |
| Donate gold / Take gold | 541 | C | rd-mayor-term, rd-mayor |
| Coffers in the red (guards quit) | spend past zero | N |  |
| Alderman's office: offers, accept | 563 | C | rd-alderman |

## Church, market square, bath (3 / 2 / 3)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Pray | church 411 | C | rd-fire-win |
| Feed the poor | 438 | C | rd-fire-win (fish, grain, meat, beer; too small a gift) |
| Donation | 465 | C | rd-social |
| Extension levels 1-3 | 492 | P | level 1 (rd-patrician-free) |
| Feast | market square | C | rd-social, rd-marriage |
| Feast failed / too few goods / cancel | announce with empty office | N |  |
| Bath bribe accepted / refused | bath | C | rd-social, rd-alderman-powers |
| Have a bath with nobody there | bath | P |  |

## Construction (each type) (4 / 5 / 28)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Trading office | hammer 1165,285 | C | rd-production-chain |
| Warehouse | hammer 1165,285 | N |  |
| Half-timbered house | hammer 1165,285 | C | rd-fire |
| Gabled house | hammer 1165,285 | N |  |
| Merchant's house | hammer 1165,285 | N |  |
| Road (drag / single) | hammer 1165,285 | P | rd-fire-win: "build street" ordered; a dragged stretch not asserted |
| Well | hammer 1165,285 | C | rd-fire-win |
| Mint | hammer 1165,285 | N |  |
| School | hammer 1165,285 | N |  |
| Hospital (after first wall extension) | hammer 1165,285 | N |  |
| Chapel | hammer 1165,285 | N |  |
| Monument (awarded) | hammer 1165,285 | N | needs 2nd mayor term |
| Iron works | hammer 1165,285 | N |  |
| Fishery (fish) | hammer 1165,285 | N |  |
| Fishery (whaling) | hammer 1165,285 | N |  |
| Grain farm | hammer 1165,285 | N |  |
| Hemp farm | hammer 1165,285 | N |  |
| Apiary | hammer 1165,285 | N |  |
| Sawmill | hammer 1165,285 | P | production chain, verify |
| Sheep farm | hammer 1165,285 | N |  |
| Cattle farm | hammer 1165,285 | P | The Fire / Poor Harvest own them; none built |
| Winery | hammer 1165,285 | N |  |
| Brewery | hammer 1165,285 | N |  |
| Hunting lodge | hammer 1165,285 | N |  |
| Pitch maker | hammer 1165,285 | N |  |
| Salt works | hammer 1165,285 | N |  |
| Pottery | hammer 1165,285 | N |  |
| Weaving mill | hammer 1165,285 | N |  |
| Workshop | hammer 1165,285 | P | production chain, verify |
| Brickworks | hammer 1165,285 | C | rd-production |
| Port bombard | hammer 1165,285 | C | rd-mayor-term |
| Gate bombard | hammer 1165,285 | C | rd-war-mayor |
| Port cannon upgrade | hammer 1165,285 | N |  |
| Gate cannon upgrade | hammer 1165,285 | C | rd-war-mayor |
| Pitch shoot | hammer 1165,285 | C | rd-war-mayor |
| Town wall extension | hammer 1165,285 | P | founded town's wall only (rd-found-town) |
| Refused placement (red ghost, no room, no materials, during siege) | hammer 1165,285 | P | rd-war-mayor: "Not enough materials" seen; during siege never |

## Running buildings (2 / 2 / 2)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Business panel: capacity - / + | click business | C | rd-production-chain |
| Demolish | tab 1043 | P | read, The Fire notes; not asserted |
| Auction | tab 1082 | C | rd-business-auction |
| Bonus at 3 / 6 / 9 businesses of one type | build many | N |  |
| Winter output drop, idle for lack of input / workers | winter | P |  |
| Buying an AI merchant's house (bug) | guild member | N |  |

## Goods produced by the player (all 20 are trade goods) (1 / 3 / 16)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| beer | its business, then office stock | N |  |
| bricks | its business, then office stock | C | rd-production |
| cloth | its business, then office stock | N |  |
| fish | its business, then office stock | N |  |
| furs / skins | its business, then office stock | N |  |
| grain | its business, then office stock | N |  |
| hemp | its business, then office stock | N |  |
| honey | its business, then office stock | N |  |
| iron goods | its business, then office stock | P | rd-production-chain |
| leather | its business, then office stock | N |  |
| meat | its business, then office stock | N |  |
| pig iron | its business, then office stock | N |  |
| pitch | its business, then office stock | N |  |
| pottery | its business, then office stock | N |  |
| salt | its business, then office stock | N |  |
| spices (import / Med only) | its business, then office stock | P | rd-expedition-trade |
| whale oil | its business, then office stock | N |  |
| wine | its business, then office stock | N |  |
| timber | its business, then office stock | P | rd-production-chain |
| wool | its business, then office stock | N |  |

## Ships, crew, captains, sea map (4 / 6 / 6)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Select, send to a town, dock | Tab, right-click | C | rd-first-voyage |
| Sail to open water; waypoints (Ctrl+right); drag the route line | sea map | N |  |
| Multi-select (drag box, Ctrl+click) | sea map / lists | N |  |
| Control groups: Ctrl+digit store, digit recall | keys | N | op 0xbf, 0x4247a0 (not in the manual) |
| Ship panel: goods / crew / deck | ship menu | P | crew and deck seen |
| Move crew / captain / cutlasses between ships | right-click other own ship | P | seen (rd-convoy); cutlass move unverified |
| Dismiss captain (sailor reputation 0) | crew panel | N |  |
| Captain skills growing; wage | play | P |  |
| Morale, shore leave | long voyage | N |  |
| Mutiny (ship lost crew and cargo) | ignore morale | P | refusal to sail only (pilot) |
| Blocked: crew, overload, damage, repair, blockade, outrigger (each message) | try to sail | P | crew only |
| Ship overview F6: columns, sort, jump, select | F6 | P | rd-views-survey; ui_ship_list 4779d0 pages never |
| Sea view's four counters (ships / convoys, port / sea) | top bar | N |  |
| Storm damage, avoidance, sinking | winter | C | rd-storm |
| Ice-bound port | winter east | C | rd-winter-ice |
| Wear and tear, slow damaged ship | long run | C | rd-repair-damage |

## Convoys (3 / 0 / 5)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Form private | ship menu 1168 | C | rd-convoy |
| Public: form, sail, AI joins and pays | guild member | C | rd-public-convoy, rd-convoy-joiner |
| Join a rival's public convoy; leave at sea | ship menu | N |  |
| Leave / disband | ship menu | C | rd-convoy-leave |
| Change the convoy's destination while waiting | guild / panel | N | op 0x20 |
| Dissolve with joiners (penalty) | disband | N |  |
| Convoy with a blocked member (remove-and-sail dialog) | damage a member | N |  |
| Convoy display option (all ships / lead) | Options | N |  |

## Automatic trade routes (4 / 1 / 3)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Create, buy / sell, activate (ship) | Auto trade 1250 | C | rd-auto-route, rd-route-steady |
| Convoy route | same | C | rd-route-convoy |
| Office load / unload actions | goods editor | C | rd-production-chain |
| Set-all / Max / zero / undo, goods priority drag | editor bottom | P | zero-all trap seen |
| Town order drag; delete stop; 10 stops | route panel | N |  |
| Skip town / repair-only flags | button right of town | N |  |
| Save / load / delete a route file | File 1160,451 | N | op 0x6b 492ee0, ui_autoroute_file |
| Route halts itself (unprofitable) | bad limits | C | rd-route-months |

## Sea battles and piracy (8 / 6 / 7)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Auto-resolved battle (lost) | attack | C | rd-sea-battle |
| Manual battle, automatic sailing + fire | Steer manually | C | rd-battle-won, rd-battle-manual |
| Sail notches / PgUp PgDn; steer by water click | battle | P | rd-pirate-line (keys and water clicks sent; effect on the notches not measured) |
| Fire button / Space / Num-0 | battle | P | rd-pirate-line (sent; no effect out of range) |
| Capture (Ins) | battle | C | rd-battle-won |
| Plunder (Del) | battle | P | button used (rd-battle-manual), no loot |
| Flee (Home), Quit | battle | C | rd-pirate-line |
| White flag (End), ours and theirs | battle | N | op 0x98/0x9a, 610c09 |
| Sinking a ship | battle | C | rd-sink-ship |
| Multi-ship: select all, per-ship orders | battle | P |  |
| Battle in a port (always manual); attack on a docked foreign ship | right-click in town view | N |  |
| Attacked while a convoy | sail past pirates | P |  |
| Pirate hunt of a notorious pirate | informer / sea map | C | rd-pirate-hunt |
| Raise the Jolly Roger | crew panel | C | rd-piracy-trial |
| Attack an AI merchant as pirate (plunder / capture) | flag up | P | rd-pirate-line: attacked, they fled; no loot, no capture |
| Attack a town from the sea (towers, outriggers) | flag up, sail in | P | rd-piracy-trial, rd-war-outlaws (Riga, auto: failed): crime 13; won in rd-pirate-line-2 (auto) |
| Town plundered → jail (crime 15) | beat the towers | C | rd-pirate-line-2 (Groningen, 475k; 16-week port ban, expired) |
| Break a blockade with a pirate fleet | attack guard ships | N |  |
| Pirate hideout: lost / won | Alderman mission | C | rd-pirate-hideout, rd-hideout-won |
| Trial: convicted / acquitted | crime | C | rd-hanse-measure, rd-trial-acquit |
| Trial: other crimes (piracy, raid, violence), jail term, captain jailed | crimes | P | crimes 8, 13 (rd-war-outlaws: town attack on Riga, verdict grave piracy, fine 30,500); crime 15 jail term: rd-pirate-line-2 |

## Town attacks and events (5 / 2 / 10)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Land siege watched start to fall | Black Death | C | rd-siege-live |
| Siege as lord mayor (defend, repair after) | mayor + Prince angry | N |  |
| Deliver to a besieged town (reputation) | sail in | N |  |
| Avert a siege by meeting the Prince's demand | letter | N | type 9 record 4e2824 never |
| Mercenary siege | random | C | rd-war-mayor (to the arrival of the letter and the siege) |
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

## Career and politics (15 / 1 / 6)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Trader / Merchant / Travelling merchant | monthly review | C | rd-fleet-build, rd-pilot-trade |
| Councillor | review | C | rd-rank-up, rd-fleet-build |
| Patrician | review | C | rd-patrician-free |
| Offices lost, rank kept | lose election | C | rd-demotion |
| Lord Mayor elected | January | C | rd-mayor |
| Lord Mayor lost / re-elected | January | C | rd-alderman-elected |
| Mayor in a town other than Lübeck | move home | N |  |
| Candidate for Alderman | 2-3 missions | C | rd-alderman-elected |
| Alderman elected; lost at the next Diet | September | C | rd-alderman-elected, rd-hanse-blockade |
| Council motion: extra tax | Town info | C | rd-extra-tax |
| Motion: head tax |  | C | rd-council-meeting |
| Motion: expand military |  | C | rd-mayor-term |
| Motion: enlarge walls (and its bill) |  | C | rd-war-mayor |
| Vote in council with bribes | bath + chamber | P |  |
| Hanse Day: extraordinary, fine | Alderman's office | C | rd-alderman-powers |
| Hanse Day: boycott, blockade |  | C | rd-hanse-measure, rd-hanse-blockade |
| Hanse Day: pirate-hunt convoy |  | N | read as unreachable (advice never 0) |
| Marriage: broker, accept, wedding, dowry | letters | C | rd-marriage |
| Marriage: decline broker / candidate | letters | N |  |
| Children | years | C | rd-child |
| Reputation read from a citizen | click | N |  |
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
| Chronicle, scroll | hourglass | C | rd-views-survey |
| News: three filters, open, Del | F7 | C | rd-views-survey |

## Victory, defeat, end (0 / 2 / 3)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Goal reached → ask to continue | objective game | N |  |
| Goal missed by time | objective game | P | The Fire loss popup only |
| Game ends table | end | P | OK seen; its X quits |
| Bankruptcy / lose every ship and office | debts | N |  |
| Another trader wins first | objective game | N |  |

## Save and load (3 / 1 / 1)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Save in game, name typed | gear > Save | C | rd-save-load |
| Overwrite an existing name | Save | P |  |
| Load in game | gear > Load | C | rd-save-load |
| Campaign save / load |  | C | rd-missions-load-* |
| Autosave; delete savegame |  | N |  |

## Hotkeys (manual appendix + 0x4247a0) (12 / 1 / 7)

| feature | how to reach | state | scenario / missing |
|---|---|---|---|
| Space: trade window | key | C |  |
| Tab: next own ship | key | C |  |
| Shift / CapsLock + Tab: previous | key | N |  |
| Tab on the sea map / inside windows | key | N | 4296c0 429490 |
| Keypad + | key | C |  |
| Keypad - | key | N |  |
| Pause | key | N |  |
| ESC: close window / options / skip | key | C | rd-expedition* |
| Arrows | key | C | rh-trade-1 |
| F5 minimap | key | C | rd-views-survey |
| F6 ship list | key | C |  |
| F7 news | key | C |  |
| F8 leave town | key | C |  |
| F12 fast forward | key | C |  |
| F1-F4, F9-F11 (check they do nothing) | key | N |  |
| Del: delete message | key | C | rd-views-survey |
| Enter: chat box; text 'players' is special-cased | key | C | rd-sweep-multiplayer |
| 1-9: ship groups | key | N |  |
| Battle PgUp / PgDn / Space / Num0 | key | N |  |
| Battle Ins / Del / Home / End | key | P | End never |

## Operation opcodes never executed

Dispatcher `0x535760` (0x14-byte records). Handler never reached by any scenario: 36; reached: 135; 11 more are inline cases that function coverage cannot see (0x27, 0x39, 0x46, 0x57, 0x62, 0x63, 0x66, 0x79, 0x7a, 0x7b, 0xa6).
Issuer `!` = the issuing function is itself unreached. Meanings are read from the issuer and the handler head: hints, not verified.

| op | handler | issued by (module) | what |
|---|---|---|---|
| 0x13 | 0x538c40 | 4dcea0 sched_events_town | a ship event queued as scheduler type 39 (10-day town tick) |
| 0x20 | 0x539cf0 | no constant issuer found | change a waiting convoy's destination |
| 0x25 | 0x5244f0 | 479f50 ui_side_menu_build | place from the build menu, second path (likely road / wall drag) |
| 0x2f | 0x52b110 | no constant issuer found | cancel a ship order at the yard |
| 0x33 | 0x53a010 | 5bfd60 ui_guild | guild auction action |
| 0x34 | 0x53a0b0 | 5bfd60 ui_guild | guild auction action |
| 0x35 | 0x53a170 | no constant issuer found | auction bid (queues an AI bidder) |
| 0x3a | 0x53a2c0 | 41b310 debug_window!, 5eb3c0 ui_loading_shed! | cancel a queued job (barn shipment) |
| 0x3e | 0x53a810 | 5dd520 ui_office! | move home town |
| 0x43 | 0x53ad10 | 5b2480 ui_arsenal | arsenal: dismiss unit |
| 0x44 | 0x53ad90 | 5e7ab0 ui_town_hall | town hall: outrigger |
| 0x4f | 0x53ba40 | 5d68e0 ui_tavern | a tavern deal (not yet identified) |
| 0x54 | 0x53ca30 | no constant issuer found | not identified |
| 0x55 | 0x4d74c0 | no constant issuer found | not identified (debits a merchant) |
| 0x5c | 0x53d6d0 | no constant issuer found | not identified (an office's goods) |
| 0x5f | 0x53da30 | no constant issuer found | founding / world edit (0x5338a0) |
| 0x65 | 0x4f5d80 | 4f4e50 merchant | AI merchant bankruptcy / liquidation (loans walked) |
| 0x6b | 0x53e7c0 | 492ee0 ui_side_menu_ship! | load a saved trade route onto a ship |
| 0x6d | 0x53e9c0 | 48b3e0 ui_side_menu_ship, 5492d0 net_queue | ship-menu / multiplayer action |
| 0x74 | 0x53ec30 | 4d6c90 chronicle | chronicle-issued event |
| 0x75 | 0x53ecb0 | 4d6c90 chronicle | chronicle-issued event |
| 0x8c | 0x635cd0 | 4d6c90 chronicle | chronicle-issued event |
| 0x8d | 0x635de0 | 5f2e90 ui_town_gate! | Prince: loan of goods on credit |
| 0x8f | 0x540240 | no constant issuer found | not identified |
| 0x90 | 0x540490 | 5f2f90 ui_town_gate!, 5f30b0 ui_town_gate!, 5f31c0 ui_town_gate! | war order at the gate (attack / surrender / buy freedom) |
| 0x98 | 0x5414e0 | 48d420 ui_side_menu_ship!, 610579 battle_result! | battle: ship menu / result (flee, white flag) |
| 0x9a | 0x5415e0 | 610c09 battle_result! | battle result (white flag side) |
| 0xa2 | 0x541840 | 547fd0 net_queue! | multiplayer |
| 0xa3 | 0x5419c0 | 548160 net_queue! | multiplayer |
| 0xa4 | 0x541ab0 | 43c5f0 ui_menu_screens!, 43fd20 ui_menu_screens!, 43fe60 ui_menu_screens!, 547fd0 net_queue! | multiplayer (lobby / join) |
| 0xa5 | 0x541cc0 | 438680 ui_menu_screens!, 43c090 ui_menu_screens!, 4400e0 ui_menu_screens! | multiplayer (lobby) |
| 0xa9 | 0x542380 | 547f10 net_queue | multiplayer |
| 0xae | 0x5424d0 | no constant issuer found | a per-town object is added (not identified) |
| 0xb2 | 0x542980 | no constant issuer found | not identified |
| 0xb8 | 0x542f10 | 4dd4f0 sched_events_town!, 4dda40 sched_events_town, 544e50 net_queue | ten-day tick / network town event |
| 0xbf | 0x5436d0 | 4f5500 merchant, 4f56c0 merchant!, 4f5880 merchant! | store a ship control group |

## Scheduler types never run

Dispatcher `0x4d85c0` (24-byte records, type at +6); 48 of 58 have run.

| type | handler | what / how to provoke |
|---|---|---|
| 9 | 0x4e2824 | written by the mission script 0x4ecf64 (siege demand / plundering-hordes style job) |
| 11 | 0x4e37f4 | an AI merchant keeps trying 0x52a360 (needs >= 33,000): long games |
| 12 | 0x4e38b4 | 1.6 KB, works on merchants' offices, letter 103: not identified |
| 19 | 0x4e7a14 | pending agreement between two merchants: multiplayer offers |
| 20 | 0x4e7bb4 | reminder notice to a human merchant |
| 39 | 0x4ddc00 | ship event written by op 0x13 / the 10-day tick |
| 40 | 0x4ddf40 | town event with letters 78 / 79, disbands a convoy (ransom-like) |
| 41 | 0x4dde70 | town event, re-queued every 3584 ticks |
| 45 | 0x4e2bc4 | AI bidder at an auction (we must bid) |
| 52 | 0x4e09d4 | pirate-fleet Hanse measure: handler reached via 35 / 36; the type itself is unreachable (economy-records.md) |

## Code the shipped game cannot reach (do not chase)

- `debug_window` (44.6 KB) + `debug_dialogs` (7.0 KB): the developers' `CDebugWnd`. Its only window creator, `0x4105d0`
  (`CFrameWnd::Create`, "Patrizier 2 Debug Window"), has no call and no pointer anywhere in the exe: no hotkey, ini
  switch or command-line flag opens it. The flags WinMain `0x463240` does read are `/server`, `/ip`, `/name:`,
  `/players:`, `/password:` (multiplayer), `/norescheck`, `/nointro`, `/lowintro`.
- Statically dead elsewhere (no caller, no pointer): most of unreached `gfx_font` (5.3 KB), parts of `ui_viper_list`
  (7.6 KB), `ui_side_menu_ship` (3.7 KB), `ui_screen`, `ui_building_info` (2.7 KB), `ui_texture_button`, `engine_boot`.
  About 120 KB of the 359 KB unreached non-library code is dead by this test (heuristic: a vtable slot keeps a
  function "live" even if never invoked).
