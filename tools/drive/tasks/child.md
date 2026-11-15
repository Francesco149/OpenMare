# child — the first child of a married player

start: save:6373e7a62413

The end disk of rd-marriage: Mission "The Fire", Lübeck (home), married on 29 Aug 1358 (merchant `+0x31` = the
spouse's town, `+0x28` her birth tick, `+0x2c` the wedding tick, `+0x27` = 8, `+0x32` = 0, `+0x33` = 1 —
economy-records.md "Marriage"). game-guide.md: children raise standing; the Office's Personal tab shows children. Find
the birth code before waiting blindly: the wedding handler `0x4e7c74` and whatever reads `+0x2c` / `+0x32` / `+0x33`
(`python3 tools/ida/show.py VA --xrefs`, the daily merchant pass `0x4f7bb0`), a letter type for a birth (the letter
types near 33..37, 51), a scheduler record type. Then F12 (watch `money`: the mission drains; popups end F12) until the
child comes — cap ~15 game months; if nothing by then, the result is the gate you found (terms read against the state).
Read the birth letter verbatim, the Personal tab (child's name, age), and what changed (merchant fields, reputation
term — economy-records.md's reputation rebuild lists `+0x32`).

steps:
- ticking == 1
forbid:
- money < 0

Name: the birth function, the state fields (children count, names, birth dates), the letter, the reputation effect.
Predicate "child born". Save IN GAME at the end, `rd endsave` as the LAST command.
