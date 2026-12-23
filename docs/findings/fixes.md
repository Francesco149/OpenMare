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
| 127 | a founded town makes the wrong goods | rule, net | bytes: 4 for 3. The rule for whale oil stays wrong | `new_town` |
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

## Open, in this order
116 (the League thanks the wrong merchant; the lost letter about seized goods), 141 (reward for the last guest only), 82 (a click on Max buys nothing), 122 (the map does not know frozen ports),
121 (collisions turn by leftover memory), 147 (harmless storms in spring), 117 (export tax), 127 for whale oil, 114, 113, 88, 80.
Network games only: 131, 133, 134, 143; they need two machines to prove, and 134 would cut a fixed game off from the others.

## Left alone
17 (a broken installation), 67, 107, 108, 112, 120 (nobody notices), 77 (moving storms would be a new rule), 115 (the condition that was meant is unknown).

## Reported by others
| report | result |
|---|---|
| patrol mission letter; cargo below one barrel; captain retires; unpacked route files; convoy with the kind of a removed ship | real: 149, 152, 148, 132, 150 |
| double convoy speed after a battle | real as a figure, 151. No faster travel found: the velocity is not touched |
| council election without a weight | real, 153 |
| the merchant's "ship near his town" event and its 4,000 gold; the letter about seized goods | real, 116, open |
| leftover memory on the sea map | **not found**: only 121 is known, and it is in battles. `ui_nav_map` was searched for uses of the speed and convoy fields only, not read for this |
| events that freeze, other than the captain's | **not looked at** beyond `mission_script_run@0x4ecf64`: an unknown command ends the script and does not hang. Unread: the event in which a merchant buys an object, the home town contest, divisions by zero in scripts |
