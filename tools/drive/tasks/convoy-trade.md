# convoy-trade — buy and sell goods as a convoy (the convoy's ships share one trade window)

start: save:d3f695679db1

The end save of rd-convoy: a private two-ship convoy (the armed crayer leads, the snaikka follows) docked in Rostock.
Load it (DRIVER.md: Load). Select the convoy (Tab, or click it in the harbour), press Space: read how the trade window
looks for a convoy (the header, whose hold is shown — one ship, both, the convoy's total — and the mode buttons). Sell
something the convoy carries (or buy first if it is empty), then buy a good in Rostock for more barrels than one ship
holds, and look at how the goods are spread over the two ships (`ship_cargo0` of each ship). Then sail the convoy to
Lübeck (F8, right-click the town) and sell there.

steps:
- ticking == 1
forbid:
- money < 0

Retail's convoy trade op is `0x539300` (`trade_op_convoy_539300`, `python3 tools/ida/show.py 0x539300`): it has never
been reached in the corpus — the run is about reaching it. Name: the convoy's goods view (sum over ships? the lead's
cargo?), how a buy is split between the members (fill the lead first? proportional?), the predicates "a convoy buy
happened" / "a convoy sell happened" with frames. Record the window's layout for a convoy (ui-map style) and every
message verbatim. Save IN GAME, then `rd endsave` at the end.
