# guild-auction — join the Lübeck guild and put a ship up for auction (a ship sold)

start: save:8ef081239342

The end save of rd-shipyard: two player ships in Lübeck (the cog + a new snaikka). No corpus run has entered the
guild or sold a ship. The guide (game-guide.md §3 buildings table "Guild"; §6 checklist "guild (join, auction a
ship, …)"): join for a fee (cheapest in the home town, rising with wealth up to ~75k); members may auction ships and
buildings; the auction room opens a day before. Find the guild in Lübeck (ui-map.md lists the mapped buildings — if
the guild is not there, find it: hover / `rd text` in the views), read the join offer verbatim (fee), join, then
auction one ship (the cog or the snaikka — the one that is free), fast-forward (F12) until the auction runs and the
ship is sold (or nobody bids — a valid result: record it). If the fee is more than the money, take a loan at the
lender (DRIVER.md facts) or stop and report the fee — both valid.

steps:
- ticking == 1
forbid:
- money < 0

Name: the guild membership flag (find the byte that changes on Join: `rd ram mark` / `diff` around the click; the
merchant record or the town's guild record), the fee taken, the auction's record (where the ship goes: owner byte,
status — ships-convoys.md lists the known statuses; does the ship leave the player's list at once or on sale?), the
date the auction runs, the price and who buys (owner index after the sale), every letter verbatim. Predicates
"guild member", "ship auctioned", "ship sold". Save IN GAME after the sale (or at the end), then `rd endsave`.
