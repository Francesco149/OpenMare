# first-purchase — buy goods at Lübeck's marketplace in a new single game

start: fresh

Boot, start a new Single Game with the default settings (Lübeck, 12 Jul 1345, 30,000 gold), then buy goods for the
player through the town's market (the trade window: docs/reference/game-guide.md §3 "trade window"; findings
docs/findings/trade-window.md, docs/findings/gameplay-trading-loop.md). Any good, any amount ≥ 1 — prefer a cheap one.

steps:
- ticking == 1                 # in game
- money < 30000                # the purchase was paid
forbid:
- money < 0

Also find and name (report address + how you validated it):
- the amount of the good you bought now held (in the ship's cargo or the Kontor/office, whichever the game used);
- confirm or correct `money` (vars.json marks it provisional: merchant record +0 of the player, `me` = 0x6dfc14).
Record in your report what is where on screen: how you reached the market / trade window, the buttons you used and
their game coordinates.
