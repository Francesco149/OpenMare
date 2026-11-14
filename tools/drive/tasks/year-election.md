# year-election — let a year pass in a running world: the mayor elections and the monthly town tick with a mayor

start: save:5234c757f877

The end save of rd-route-steady (a route trading steadily, Lübeck, Aug 1345). `town+0x6f1` is each town's MAYOR
(game-world-tick.md "Why the corpus never reaches it"): written by the yearly election `0x528e60` (from `0x4dbb00`) and
by op 0x46; every corpus world so far has no mayor that passes the monthly gate, so favour decay `0x4f9220` has 0
calls. Fast-forward (F12, close popups, F12 again — DRIVER.md "Speed for long waits") through at least one election in
some town and then past the next 1st of a month. Watch the mayors: `u8(u32(0x6de4a0 + 0x68) + T*0x9f8 + 0x6f1)` for T
in 0..23 (0xff = none) and the countdown `+0x6f3` (the election runs when it is 1 — read `python3 tools/ida/show.py
0x528e60`). If no election comes within ~14 months, report the countdowns seen.

steps:
- ticking == 1
forbid:
- money < 0

Name: each election (date, town, the mayor's merchant index before / after, any letter / popup verbatim), the
countdown's behaviour (+0x6f3 per day / month), and on the next 1st: the town's balance terms (`+0x754 − +0x73c −
+0x710 + +0x728`) for each town with a mayor. Predicates "a town has a mayor", "a month passed with a mayor". Keep the
route running (money). Save IN GAME at the end, `rd endsave`. A long movie is fine (F12 ~26 frames / day).
