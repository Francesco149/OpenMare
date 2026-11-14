# winter-ice — a winter: which ports freeze, what a frozen port does to a ship, when the ice goes

start: save:5631f3e42752

The end save of rd-grant-loan (Lübeck, Sep 1346). Nothing in the corpus has lived through a Baltic winter: the
manual says northern ports freeze (game-guide.md: weather — rain, snow, frozen port). Fast-forward (F12, resume after
popups) into December–February with a ship in hand, watching the sea map for ice and the town tooltips / news for
"frozen" messages. Then send a ship toward a frozen (or freezing) port — Novgorod, Riga, Reval, Stockholm, Visby,
whichever shows ice — and record what the game does (refuses the order? the ship waits off the port? a slower speed in
ice?). Stop when the first port thaws, or by ~15 March. Keep money above 0 (no buying needed).

steps:
- ticking == 1
forbid:
- money < 0

Name: the ice state per town (a town flag bit — town +0x2c8 has the flag table from rd-siege-watch, economy-records.md;
or a separate field), the date each port froze / thawed (messages verbatim), the effect on a ship ordered there (its
status / speed `+0x?` / position while blocked — ships-convoys.md has the ship record), whether the sea map draws ice as
a region (and what decides it: a temperature / day-of-year function — find it from the flag's writer). Predicates
"a port is frozen", "the ship is held by ice", "the port thawed". Save IN GAME at the end, `rd endsave`.
