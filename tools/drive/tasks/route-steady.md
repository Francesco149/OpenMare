# route-steady — an automatic route whose every round trades, left to run for a month

start: end:rd-auto-route

The end of rd-auto-route: a captained ship on an automatic route Lübeck (buy beer) → Rostock (sell). rd-route-months
showed the route turns itself OFF when a round trades nothing (the buy price limit was exceeded). Here: open the
route editor (ui-map.md: the route panel, Auto trade 1250,318) and set the limits so every stop always trades (a
buy limit well above the town's price, a sell limit at or below it, or the editor's "max" / no-limit choice — read
what the editor offers), restart the route if it stopped, then fast-forward (F12, close popups and resume) for at
least 30 game days.

steps:
- ticking == 1
forbid:
- money < 0
- ship_autotrade == 0 and frame > 3000     # the route must not halt itself (adjust the frame to after your edit)

Record: the editor's limit fields (where they are stored in the route stop records 0x6dd72c, stride 0xdc: buy / sell
limit, amount, action per good), the round trips completed with dates and money, the captain's wage per week. Add
predicates "round trip N completed". If the route still halts, report the message and the limit / price at that
moment. `rd endsave` at the end.
