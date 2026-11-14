# siege-watch — a town under siege: what marks it, how it ends, what it does to trade

start: save:c03c9d427d0d

The end save of rd-plague: the Black Death mission, 13 May 1349; the sea-map tooltip on Cologne read "The town is
under siege" (rd-plague notes). game-guide.md: the town gate's war options belong to the mayor; nothing outside the
wall is built during a siege. Find the siege state (town 5 = Cologne on this map: the town flags +0x2c8 — compare
Cologne's with a free town's; the sea-map icon code 0x453ee0 shows which bits it draws as icons), watch it with F12
until it ends (or ~6 weeks), and look at Cologne's market / production while besieged (the trade window there if a
ship can reach it; Cologne is up the Rhine — the sea map shows whether ships dock there).

steps:
- ticking == 1
forbid:
- money < 0

Name: the siege bit / record (and the besieger, if it is a record), its start / end dates (popups / letters verbatim),
the effect on the town (production, stock, population). Predicates "Cologne besieged", "siege lifted". Save IN GAME
at the end, `rd endsave`. Money drains in this mission (tax bills ~30k): stop before it goes negative.
