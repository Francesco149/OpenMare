# alderman-candidate — two more Alderman missions (+0x37 → 4), then the 1348 Diet as a candidate

start: save:a6ddc058987c

The end disk of rd-overland-route (wave 18): a free game, Lübeck (home), **Lord Mayor**, 9 Oct 1347, ~626k gold, 7 ships
parked in Bremen, the overland route Cologne ↔ Bremen COMPLETED (barns built) → merchant `+0x37` = 2. Load row
`overland` (main menu `cg:290,370` → the row → Load `cg:670,542`, DRIVER.md); check the date reads 9.10.1347 first.
Home reputation fell 106 → 24 over 1347 (no favour pumping) — fix that early (PLAYBOOK "Reputation"); the Lord Mayor
election comes up again (rd-mayor: 21 Jan) and losing the office matters for the Diet's town picker (read it).

Read first: economy-records.md "Toward Alderman", "The Diet = the Alderman election" and "Alderman missions" (wave 18:
one mission at a time `0x4ec694`; success `0x4ec354` adds 1 to `+0x37`; the Diet's picker `0x529700` admits merchants at
`+0x37` ≥ 4 whose home town has `+0x2c8 & 0x40`; the pirate hunt was won by CAPTURE with a cog at weapon strength 48 —
at 96 the crayer would not fight and outran the cog; offers appear when the office opens; the pager y is 729 or 736 —
read `rd text`). After the success the office had five new offers (pool indices 64 / 123 / 127 / 146 / 147: kinds 2, 1,
3, 0, 4; kind 1 = Ladoga ↔ Novgorod, 90 rounds).

Plan:
1. Cologne → Alderman's office: take the pirate hunt (kind 2) if open (fastest: ~4 weeks), else the hideout (kind 3,
   ~8 ships + towers: a strong convoy) or the Ladoga–Novgorod route (90 rounds; hemp is the bottleneck — ~10 / town).
   Win it → `+0x37` = 3. Then a fourth mission the same way → 4 (watch the letter flagged 0x80 at 4).
2. Keep the money ≥ 0 (`rd pilot` with the idle ships) and reputation up; keep the mayor's office if the code says it
   matters.
3. `rd wait R --until EXPR` to the **4 Sep 1348 Diet** (the type-32 record at pool index 0, due = 0x0782ea00): read
   Hanseatic info before it (are we listed?), the candidate bytes +8..+11 (merchant | 0x80 = us?), the votes, the
   letter verbatim, `0x6de52c+1` / `+2` after. If elected Alderman: home rank byte 7, what the office offers.

steps:
- ticking == 1
forbid:
- money < 0

Report: each mission (record, how won, letters verbatim, `+0x37` before / after), the Diet (list, votes, outcome), the
fields written, UI coords for ui-map.md. Save IN GAME at the end (name it candidate), `rd endsave` as the LAST command,
give the save SHA.
