# route-months — let the automatic route run across the 1st of August and several round trips

start: end:rd-auto-route

The end of rd-auto-route: the player's ship has a captain and an automatic route Lübeck (buy beer) → Rostock (sell),
already running (`ship_autotrade`, `route_stop`, `route_town`: vars.json / ui-map.md). Do not touch the route. Raise
the speed (F12 fast-forward; popups end it — close them and resume) and let the ship complete at least three round
trips and the date pass 1 August. Look at the news (F7) once after the 1st.

steps:
- ticking == 1
- month == 7
forbid:
- money < 0

Record per round trip: the frame / date the ship left each stop, money before / after, what was bought / sold
(cargo and office stock), the captain's wages / the weekly bill. Name what a route ship adds to the monthly tick
(captain salary? experience? `ship_captain` record fields). Add predicates "round trip N completed" (route_stop
wrapping, or the ship's town) with frames. If a popup (pirates, events) interrupts, record it — that is content.
