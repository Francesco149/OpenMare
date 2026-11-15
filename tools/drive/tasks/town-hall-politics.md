# town-hall-politics — Town info, candidature, the council chamber, the Hanseatic info

start: save:2b19be944117

The end disk of rd-fire: Mission "The Fire", Lübeck (home), late Apr 1358, rich (rank 3 at the start). game-guide.md
"Lord Mayor" / "Councillor" and the Town hall row: Town info (mayor, next election date, candidates with rank and
reputation, accept candidature yes / no, propose motion), Hanseatic info (Alderman, next Diet), Council chamber (only on
a meeting day). game-world-tick.md "A year of elections": candidates need home town = the town, guild membership
(merchant+0x468 bit) and home rank ≥ 5 (`0x528cf0`); only 12 towns hold elections (6, 20, 19, 17, 8, 10, 21, 16, 15,
5, 9, 18) — check whether Lübeck is one on this map and who its mayor is (`town+0x6f1`). Open each Town hall page in
Lübeck and read it verbatim; join Lübeck's guild if needed (rd-guild-auction); try candidature (record a refusal
verbatim); find the next council meeting date and enter the chamber on that day (F12 with `--until` on the date) to see
the vote (a motion, the vote buttons, ~5 s to vote — the guide).

steps:
- ticking == 1
forbid:
- money < 0

Name: every page's text, the fields behind them (election date = the type-2 timer record in `0x6dd73c`, the mayor
byte, the candidates list, the meeting date), the candidature gate and which term fails, the council vote's state if
reached. Predicates "town info read", "council chamber entered". Save IN GAME at the end, `rd endsave` as the LAST
command.
