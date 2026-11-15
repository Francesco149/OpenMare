# council-meeting — propose a motion as a Councillor, then vote on it in the council chamber

start: save:b9fb6f42e1d9

The end disk of rd-rank-up: Mission "The Fire", Lübeck (home), **Councillor** (home rank 4), 1 Jul 1358, ~87k (money
drains ~25k / week — watch it). rd-town-hall (economy-records.md "Town hall: candidature, council chamber") found the
chamber's gate `0x5a9780` case 4: town+0x2c8 & 0xE0 and home rank ≥ 4, then a **type-46 motion record** (scheduler
`[0x6dd73c]`, 24-byte records, type at +6) due by today (`0x4da060`, voter bitmask +19). game-guide.md "Councillor":
propose a motion via Town hall > Town info > Propose motion (four kinds: enlarge walls, expand military, change the
per-head tax, an extra tax on rich merchants); motions are voted at the next meeting; bribed citizens (bath house) copy
your vote; ~5 seconds to vote. Lübeck's town hall: ui-map.md / rd-town-hall's notes (`th_page`). Steps: (1) find
whether any motion record already exists (scan the scheduler by type); (2) propose one yourself (read every page /
option verbatim) and find the record it creates (its fields: kind, amount, due date, voters); (3) F12 to the meeting
day (the record's date; popups end F12), enter the council chamber, vote, and read the outcome (passed / failed; what
it wrote: walls, troops, tax fields of the town record). If the proposal is refused, the gate (string → code → the
failing term) is the result.

steps:
- ticking == 1
forbid:
- money < 0

Name: the motion record (fields per kind), the proposal pages, the vote screen (buttons, the timer, the tallies), the
result's state writes. Predicates "motion proposed", "voted". Save IN GAME at the end, `rd endsave` as the LAST command.
