# fire-win — win Mission: The Fire: Luebeck back to its pre-fire population within 6 months

start: save:ed57a07f8ede

Load **fire0** (Load screen, Campaign tab; 15 Apr 1358). The mission script (Szenario_Feuer.p2m, scheduler type 0x1B:
var1 = the population before the fire, **5878**; var2 = the deadline tick, about 22 Oct 1358) checks every day whether
town 9's population (`+0x2d4`, beggars included) is back. The fire comes on 22 Apr and leaves ~3,300.

How it is won:
- **Feed the poor** every day or two (church → Feeding the poor, from the Office): ~60-70 beggars a gift, if its sell
  value is at least `50 * (sqrt(pop * poor_mood / 18) + 8)` gold (400 when the poor mood `+0x304` is 0 or less). A
  smaller gift is taken and does nothing. Fish from your own fisheries (supply them salt from Aalborg).
- Order half-timbered houses (+280 poor each) and jobs (brickworks, sawmills) early so the beggars settle.
- Money: Aalborg's meat, leather and iron goods sold in Luebeck. Expect to end deep in debt; nothing can be bought with
  a negative balance, so keep a stock of fish.

Beside the goal, exercise on the way: a well, a road, a school (refused: not enough materials), the low rent level, a
citizen's opinion, Pray, the town hall cellar, the office Warehouse tab (guards).

steps:
- ticking == 1
- u32(luebeck+0x2d4) < 3500
- u32(luebeck+0x2d4) >= 5878 and parch_vt == 0x66e7f0
forbid:

Name the win popup verbatim, take "continue playing", save IN GAME, `rd endsave`.
