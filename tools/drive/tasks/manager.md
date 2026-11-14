# manager — hire the Kontor administrator in Lübeck and let him trade for a week

start: fresh

New Single Game with the defaults. Open the trading office (350,260; ui-map.md: Total 411 … Trading Office 499).
In "Total", hire the manager (read the wage). In "Trading Office", give him orders: buy a good up to a quantity at a
maximum price (pick one Lübeck has cheap, e.g. beer or fish — read the market first), sell a good the office holds
down to a quantity at a minimum price (buy a few barrels into the office with Space first), and try the "store"
option. Fast-forward (F12) at least 7 game days and read what he did.

steps:
- ticking == 1
forbid:
- money < 0

Name: the manager flag / wage (office record — economy-records.md), the per-good order fields (buy / sell / store,
quantity, price limit: find them with `rd ram mark` / `diff` around each edit), the day he trades (the guide says once
a day) and the goods / money moved. Predicates "manager hired", "the manager bought", "the manager sold" with
frames. Record the tabs' layouts (ui-map style). Save IN GAME at the end, `rd endsave`.
