# production-chain — production in two towns feeding each other, moved by the fleet (auto routes)

start: save:aa825ce43624

A free game, Lübeck, Patrician, 1 Feb 1346, ~920k gold, 7 ships, offices (rd-patrician-free; `rd market R me`).
rd-production (wave 3) built one Brickworks producing into the Office. Here: a real chain — e.g. hemp / timber / iron
where they are cheap to produce, pitch, beer or cloth where the inputs arrive — with production buildings in two towns
(an Office in each; build one if needed), a **manager** (Kontor administrator, rd-manager) setting buy/sell limits, and
at least one ship on an **automatic route** (rd-auto-route / rd-route-steady) carrying the goods between them. The
load: main menu `cg:290,370` → the row → Load `cg:670,542`. Long waits: `rd wait R --until EXPR`.

steps:
- ticking == 1
forbid:
- money < 0

Find in state: the building records (type, owner, town, workers, the input goods consumed per day — production-related
findings: grep "production" in docs/findings), what limits output (workers / the town's labour pool / inputs / the
office's space), the route's stops reading and writing the office stock; the profit per month of the chain (money and
stock deltas, `rd market R me`), and the reputation effect of the buildings / workforce terms (rep_home and the
producing town's float). Run it ≥ 3 months. Save IN GAME at the end (name it production-chain), `rd endsave` as the
LAST command, give the save SHA.
