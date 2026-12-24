# Which mistakes of the original are fixed, and how

The mod [`mods/fixes`](../../mods/fixes) has one switch per mistake; the numbers are those of [`engine-quirks.md`](engine-quirks.md). *Safe*: a crash, a freeze, a wrong figure, something
that silently stops: on. *Rule*: changes how the game plays: off. *Net*: changes what the game calculates, so it is off in a network game. Off puts the original's bytes back.
Saves: no fix writes anything that the original could not have written itself.

Proof: `loader/tests/fixes/run.py` runs the changed instructions, or the whole function, in the running game without and with each fix (`cases.lua`: the expected pairs);
`check_code.py` assembles our pieces of code again and compares the bytes to be replaced with the exe. A test sets the state up itself; that the situation was met in a played game is said where it is so (118).

## Fixed
| # | what the player sees | class | how | switch |
|---|---|---|---|---|
| 148 | freeze when a captain retires who has changed ships | safe, net | code: on to the merchant's next ship | `captain` |
| 149 | crash with the letter of the patrol job | safe | code: a variable the script does not have is variable 0, the town of the other letters | `patrol` |
| 152 | crash of the ship menu with less than a barrel on board | safe | code: divide by at least 1 | `cargo` |
| 118 | crash after a won siege and fast forward | safe | code: two calls only with a siege | `siege` |
| 156 | crash when a window is closed and news of a siege has waited behind it longer than the siege lasted | safe | code: without a siege, the text about the landlord's army | `siege_news` |
| 154 | crashes much later when events have waited behind an open event window | safe | bytes: the old lists release only the text that has not moved | `events` |
| 105 | crash on the first visit to a church | safe | hook: a new window has page -1. The second way in 105 stays | `church` |
| 153 | crash at the election of the Alderman | safe, net | code: divide by at least 1 | `diet` |
| 150 | a convoy's route to river towns stops for good | safe, net | hook: the kinds of ships are worked out when one leaves in port | `convoy_route` |
| 83 | a convoy's big order buys nothing | safe, net | bytes: 64-bit product | `convoy_buy` |
| 132 | unpacked `.rou` files do not load | safe, net | bytes: the size without its sign | `route_file` |
| 151 | wrong speed shown after a battle | safe, net | code: the formula of the lone ship | `convoy_speed` |
| 130 | "Weekly production" shows a day | safe | code: times 7, for barrels and loads | `weekly` |
| 145 | wrong sum in the debt letter | rule, net | bytes: 32 bits, not 16. The same sum caps what is taken from ships (65,000, `0x4f6799`): with the fix and that much gold, nothing is | `debt` |
| 119 | pixels swapped under darkened areas | safe | bytes in `ddraw_Dll.dll` | `shading` |
| 128 | a hit destroys a gun on the other side | rule, net | table of five jumps | `hull_sides` |
| 129 | two gun places cannot be hit | rule, net | bytes | `gun_mounts` |
| 127 | a founded town makes the wrong goods | rule, net | bytes: 4 for 3; for whale oil the bit that the setup of a town knows | `new_town` |
| 126 | sieges beaten off raise the number of beggars for good | rule, net | bytes: three moods, not four | `beggars` |
| 123 | a refused bribe gives the man to a competitor | rule, net | bytes: 0xff for 1 | `bribe_refused` |
| 124 | all four councillors can be bought | rule, net | hook: the third order is dropped before gold is taken. The window still thanks | `bribe_limit` |
| 125 | a grudge in one town counts in all | rule | hook: the four bytes are kept per town, until the game ends | `grudge` |
| 137 | a mayor casts two of his three votes | rule, net | bytes | `mayor_vote` |
| 135 | a feast eats twice what it asks for | rule, net | bytes | `feast` |
| 140 | pirates cannot hurt an unarmed expedition | rule, net | code: the difference stops at 0 | `expedition` |
| 86 | an overloaded ship takes any number of weapons | rule, net | code: a free hold below 0 is 0 | `weapons` |
| 144 | a random number of sailors above 50 | rule | bytes: 50 | `sailors` |
| 75 | five of six winter storms do not exist | rule, net | bytes: step 14, and a record out of season does not end the loop | `winter_storms` |
| 82 | short of gold, a click on Max buys nothing | safe, net | bytes: from 0 on, barrel by barrel, with the original's own loop. A convoy's order has another loop and still can come to nothing | `buy_max` |
| 116 | the letter about an office emptied by a mob is lost | safe, net | code: one good is enough, not the last of the list | `seized` |
| 113 | a citizen who is Alderman is called Lord Mayor | safe, net | code, twice: the number is turned into the place of the notable first | `alderman_rank` |
| 116 | the League thanks the wrong merchant for a town's pirates | rule, net | code: the merchant's number. He gets both letters, the 4,000 gold, and more pirates | `town_pirates` |
| 141 | a convoy leader is thanked for the last guest only | rule, net | bytes: the count is not set back | `convoy_thanks` |
| 122 | the sea map takes orders to frozen ports | rule | bytes and code: the flags of the town | `frozen_ports` |
| 122 | three ice floes are never shown | off, changes no rule | code: the same. Off because one hides the mark of Gdansk | `icebergs` |
| 147 | the harmless storms of spring are spread over the year | rule, net | bytes: day below 144 | `spring_storms` |
| 117 | the export tax falls on nearly any good | rule, net | bytes and code: the sum runs over all towns | `export_tax` |
| 88 | a convoy buys scarce goods without harm to the name | rule, net | code: booked with the goods gone, like a ship | `convoy_repute` |
| 80 | rivals get a town's last goods for nothing | rule, net | code: the price is asked with the goods still there. The town's towers are left | `ai_pays` |

Seen in a game as well: orders to a frozen Stettin with and without the fix, the ice floes, the three letters of 116 (posted by hand); seven months, a winter among them, at one second a day with every switch on.

## Open
Network games only: 131, 133, 134, 143, 155; they need two machines to prove, and 134 would cut a fixed game off from the others.

## Left alone
17 (a broken installation), 67, 107, 108, 112, 120 (nobody notices), 77 (moving storms would be a new rule), 115 (the condition that was meant is unknown),
114 (no effect on the standard map: a town has one place for a barn or none), 121 (when no edge was hit the original has no answer; which one was meant, or whether the ships should not turn at all, is a guess).

## Reported by others
| report | result |
|---|---|
| patrol mission letter; cargo below one barrel; captain retires; unpacked route files; convoy with the kind of a removed ship | real: 149, 152, 148, 132, 150 |
| double convoy speed after a battle | real as a figure, 151. No faster travel found: the velocity is not touched |
| council election without a weight | real, 153 |
| the merchant's "ship near his town" event and its 4,000 gold; the letter about seized goods | real, 116 |
| leftover memory on the sea map | **not found**: only 121 is known, and it is in battles. `ui_nav_map` was searched for uses of the speed and convoy fields only, not read for this |
| events that freeze, other than the captain's | **none found**; read: below |
| the home town contest | real, but no freeze: 155, the same player always wins. Only with two human players |

**What was read for "events that freeze or divide by zero"**

| what | result |
|---|---|
| all 93 scripts of `missions_addon`, by a small program: every loop without a wait, every division and remainder | sound. Each loop counts up to a limit or comes back to where it began (towns, players). Two of campaign 3 (the kidnapping, Rostock) look for a rival in the player's town without a limit; with none there they end after 65,536 steps, when the number is the player's own again; each divisor is a constant, the number of human players, or never 0 (smuggler's load 4..43, the contest for a map 2,000 and up) |
| the merchant who buys goods, `WarenAufkaeufer.p2m` | sound. The amount he wants (table 0x672660) is 0 only for spices and weapons, which `0x51beb0` never picks |
| command 68, "one of the merchant's offices" (0x4f162b) | divides by the number of his offices without a test. Not reachable as far as seen: a new game begins with an office, and nothing calls `office_remove@0x530d30`. Campaign starts were not checked |
| a merchant buys a ship or a building: the auction (types 10, 54), the bids up to a limit (45) | sound. The loop for the step of the bids (0x4e2cd4, stage 3) would hang from a price of about a million on; prices are kept in 16 bits |
| rivals found an office, order a ship, build (42, 43, 44), the town's monument (56) | sound: every divisor is tested or at least 1, every search ends where it began |
| a town's offence against the League (30) | one way to hang, too unlikely to mend: in its last stage the time does not move on, and the countdown runs only under a boycott or blockade. That would have to end, and the town's mood rise above -30, within the same 5 ticks |
| the other types of the scheduler | not read for this |
