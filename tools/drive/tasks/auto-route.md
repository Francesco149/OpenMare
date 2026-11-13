# auto-route — give the ship an automatic trade route and let it run one leg on its own

start: fresh

New Single Game with the defaults. The guide (§3 ships, §6 milestone 3, feature list "automatic route") says a ship
needs a CAPTAIN for an automatic route; captains are hired in the tavern (if one is there) or the ship may come with
one. Find out what the starting ship has, get a captain if needed (tavern), open the ship's route editor, set a route
Lübeck → another town (buy in one, sell in the other; at least one action per stop), start it, and let the game run
(raise the speed) until the ship has sailed on its own and arrived / traded at the next stop.

steps:
- ticking == 1
forbid:
- money < 0

If no captain can be had in reasonable time, stop there and report exactly why (what the tavern offered, the
message the route editor showed) — that is a valid result. Otherwise name the route state (the ship record's route
pointer / index / flags: ships-convoys.md, `docs/findings/*route*`), write the predicate "the ship is under its
automatic route" and "the ship reached stop 2", and record the route editor's layout (ui-map style).
