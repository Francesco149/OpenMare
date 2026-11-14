# town-contract — take a town-hall notice (a supply contract) and fulfil it

start: save:5234c757f877

The end save of rd-route-steady (money ~35k, a ship on a route + the player's other ships). Open the Town hall
(ui-map.md: 870,360 in Lübeck) → Notices (409); read every notice verbatim (contracts: deliver N of a good by a date
for a price; convoy escorts; pirate hunts). Accept a delivery contract you can fulfil cheaply (stop the route ship or
use a free ship; buy the good elsewhere if needed) and deliver it. If Lübeck has none, check Rostock / another town's
town hall, or wait a few days (notices change).

steps:
- ticking == 1
forbid:
- money < 0

Name: the notice list (where it lives: the town record or a pool; `rd ram diff` before / after accepting), the
contract record's fields (good, amount, deadline, reward, town, taker), the reward booking and any reputation
change, what happens at delivery. Predicates "contract taken", "contract fulfilled". Save IN GAME after the
delivery, `rd endsave`. If no notice offers a doable delivery within 30 game days, report the notices seen.
