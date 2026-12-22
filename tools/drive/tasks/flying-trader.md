# flying-trader — campaign "The flying trader", leg 1: to the confiscation

start: fresh

Main menu → Campaign (`cg:310,250`) → row 2 (y = 169 + 24·k) → Start `cg:686,534`. 29 Apr 1305, 30,000, its own 21-town
map; a snaikka, a crayer and an office arrive by letter (game-guide.md "Winning the campaigns"). The chapters are
letters: read EVERY one verbatim (F7 → Official / Personal) before acting.

Chapters of this leg: Merchant → Travelling merchant (guild) → dock in Riga → Councillor, with reputation in Riga →
dock in Edinburgh → underworld reputation (talk to tavern pirates, hire one, or plunder) → dock in Stettin and carry
Jacob Blank to Lübeck → the confiscation (10,000 gold, 2 ships, the Lübeck office remain).

Play: PLAYBOOK.md (a new game reached Councillor in under 6 months with `rd pilot`). Kobold / ghost-ship letters cut
morale: give shore leave, note mutinies and desertions (they are wanted here). Marry if the broker writes.

steps:
- ticking == 1
- rank_home >= 3
- rank_home >= 4
- money <= 20000
forbid:
- money < 0

Should newly reach: the mission script 0x4ecf64 arms (not visible as functions), mutiny and morale paths, `ships`
0x508ea0, scheduler types 9 / 39 if they fire, `ui_event_window` pages.

Report: each chapter's letter, date and trigger; every kobold event. Save IN GAME (`flying1`), `rd endsave` last (leg F2
starts from it). Stop at the confiscation or after 4 game years. Run name: `flying-trader`.
