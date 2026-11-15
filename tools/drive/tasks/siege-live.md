# siege-live — a land siege while it runs: start, the siege record, the end

start: save:80e4801df1a6

The end save of rd-campaign-blackdeath: "Mission: The Black Death", Gdansk (home), 9 Mar 1349. rd-siege-watch found
(economy-records.md "Town status flags and sieges") that Cologne (town 5) was besieged in this mission and its siege had
ENDED by ~4 Apr 1349 — so it is live somewhere in 9 Mar – 4 Apr. Town flags `u32(town+0x2c8)` bit 0x10 = siege
(town record: `u32(0x6de4a0 + 0x68) + T*0x9f8`); the siege object `*0x6df270 + 4132·T` (+8 the 0x650-byte record;
attacker words 271–279, defender words 281–287, +0x3c / +0x3a countdowns; start = op 0x8E → 0x633af0, end 0x6281f0).
Load the mission save (Load screen, Campaign tab — rd-campaign-blackdeath / rd-plague notes), then step day by day (F12
with `--until` on the bit for every town 0..23) to the siege's start, and follow it to its end: attackers vs defenders
per day, which side wins, what the town loses. Look at it on screen (the sea-map tooltip; the town view of the besieged
town if a ship can reach it — the gate's War page belongs to the mayor). Money drains in this mission (tax bills): stop
before it goes negative.

steps:
- ticking == 1
forbid:
- money < 0

Name: the start date and town (popup / letter verbatim), the record's fields over time (a table: day, attackers,
defenders, countdowns), how it ends (retreat / town falls / bought off) and what that writes (coffers, buildings,
mood). Predicates "siege started", "siege ended". Save IN GAME at the end, `rd endsave` as the LAST command.
