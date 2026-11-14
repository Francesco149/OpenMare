# fire-play — play Mission: The Fire through the fire and the first rebuilding

start: save:d5ccb360e8f2

The missions-survey disk: load **fire0** (Load screen, Campaign tab; the save made at the mission start, 15 Apr 1358,
392,113 gold, rank 3, 28 ships — it still carries the pirate unit). The mission (game-guide.md §2 row 6): a rich
merchant in Lübeck a week before a big fire; rebuild the population to its pre-fire level in 6 months. Play ~3 game
weeks with F12: the fire (when, which buildings — the town's building list `u32(town+0x75c)` 8-byte entries, owner
`+2` / type `+3`, count `u16(town+0x776)`, save-game-format.md "Campaign saves"), the population drop (`lub_pop`), then
start rebuilding: order one or two houses / a building via the construction menu (DRIVER.md "Construction menu").

steps:
- ticking == 1
forbid:
- money < 0

Name: the fire event (date, popup / letter verbatim, the state that marks burning / destroyed buildings: diff the
building list before / after), population before / after, what an order of a house writes (the builder queue — the
guide: up to 5 builders, +1 per 5,000 inhabitants). Predicates "the fire happened", "a building ordered". Save IN GAME
at the end, `rd endsave`.
