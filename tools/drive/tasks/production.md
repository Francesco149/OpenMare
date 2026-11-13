# production — build a production business in Lübeck and see it produce

start: fresh

New Single Game with the defaults. Find the build menu (guide §6 "build menu (each category)", §7 controls; the
town view's own-buildings / construction controls) and build ONE production business that Lübeck can produce
(guide: a town's efficient goods; the build dialog lists what is allowed and the price). Note the price and the
completion date, fast-forward until it stands, then let a few more days pass and watch its output reach the Office
(the office stock of that good rises; `office_good0` + 4·good, 200 units per barrel).

steps:
- ticking == 1
- money < 30000                # the building paid
forbid:
- money < 0

Name: the building record (where the player's businesses live: kind, town, workers, construction progress), the
production per day, the weekly wage bill. Add predicates "construction pending", "the business stands", "the office
gained N units of good G from production" with frames. Record the build-menu layout (ui-map style: categories,
where you clicked on the map to place it). If the game refuses (a permit / rank / no workers), report the exact
message — a valid result.
