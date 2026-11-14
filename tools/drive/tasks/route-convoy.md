# route-convoy — a convoy on an automatic trade route

start: save:d3f695679db1

The end save of rd-convoy: the player's private convoy (crayer lead with a captain + the snaikka) docked in Rostock.
The ship tick walk `0x506720` calls `0x503230` only for a route ship that leads (or rides in) a convoy — the corpus
has never reached it (`python3 tools/ida/show.py 0x503230`: it reads the route-stop records 0x6dd72c, calls the
repair request 0x52acd0, the office trade 0x5308a0, `ship_can_sail` 0x519ba0, the lap 0x4d5ab0 / 0x5172a0 — the
convoy twin of the autotrade executor 0x518860, ships-convoys.md "The autotrade executor"). Give the CONVOY an
automatic route (select the convoy — click its sprite in the harbour, DRIVER.md "Convoy trade" — then the route
panel, ui-map.md; rd-auto-route / rd-route-steady notes in DRIVER.md say how a single ship's route is set up: a stop
whose market is empty halts it, the limit's sign is the action). Two stops (Rostock ↔ Lübeck), goods that both
markets have (beer one way, something the other way); start it and fast-forward (F12) until the convoy completes at
least one full lap (both stops traded), then a second.

steps:
- ticking == 1
forbid:
- money < 0

Name: where the route lives for a convoy (the lead's ship +0x136 bit0 / route-stop head as for a single ship, or
the convoy record?), the per-member trade order at a stop (does each member trade, or the convoy as one — compare
rd-convoy-trade: buys fill in member-list order), the convoy's status values while on route. Predicates "convoy on
route", "lap done". If the route panel refuses a convoy, record it verbatim (and whether a route set on the lead
before forming survives the join) — a valid result. Save IN GAME after the second lap, then `rd endsave`.
