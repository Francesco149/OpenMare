# poor-harvest-win — win Mission: Poor Harvest: the Hanse loses at most 4,000 people by 31 March

start: save:ed57a07f8ede

Campaign list, row 5 (Mission: Poor Harvest; 5 Nov 1357). The mission script (Szenario_Missernte.p2m, scheduler type
0x1B: var2 = the sum of the 24 town populations at the start, **62,813**; var5 = the deadline tick **126914560**) looks
once, on the deadline: the sum may be at most 4,000 lower. Every town starts at mood -10; idle, the Hanse ends near
56,100.

How it is won:
- A town's poor leave (about 1 % of them a day) only while their mood is below 0; the mood climbs 2 a day towards its
  target and falls 1 a day, and the target follows the stock of grain, fish, beer, timber, meat, salt, oil, leather,
  wool and pottery against each town's first price threshold. So early full deliveries buy weeks, late ones too.
- Grain is worth most; keep part of the office's 215 loads for February. Sell the Aalborg meat round the towns, bring
  the Aalborg salt to Luebeck (the fisheries stop without it), guard the Luebeck office (thefts).
- Money cannot be made positive (weekly wages ~40,000): a lender's 7-week loan runs out on 22 Jan and the office
  goods are seized ten days later.

steps:
- ticking == 1
- u32(town_base+0*0x9f8+0x2d4) + u32(town_base+1*0x9f8+0x2d4) + u32(town_base+2*0x9f8+0x2d4) + u32(town_base+3*0x9f8+0x2d4) + u32(town_base+4*0x9f8+0x2d4) + u32(town_base+5*0x9f8+0x2d4) + u32(town_base+6*0x9f8+0x2d4) + u32(town_base+7*0x9f8+0x2d4) + u32(town_base+8*0x9f8+0x2d4) + u32(town_base+9*0x9f8+0x2d4) + u32(town_base+10*0x9f8+0x2d4) + u32(town_base+11*0x9f8+0x2d4) + u32(town_base+12*0x9f8+0x2d4) + u32(town_base+13*0x9f8+0x2d4) + u32(town_base+14*0x9f8+0x2d4) + u32(town_base+15*0x9f8+0x2d4) + u32(town_base+16*0x9f8+0x2d4) + u32(town_base+17*0x9f8+0x2d4) + u32(town_base+18*0x9f8+0x2d4) + u32(town_base+19*0x9f8+0x2d4) + u32(town_base+20*0x9f8+0x2d4) + u32(town_base+21*0x9f8+0x2d4) + u32(town_base+22*0x9f8+0x2d4) + u32(town_base+23*0x9f8+0x2d4) < 59000
- u32(0x6de4b4) >= 126914560 and parch_vt == 0x66e7f0 and u32(town_base+0*0x9f8+0x2d4) + u32(town_base+1*0x9f8+0x2d4) + u32(town_base+2*0x9f8+0x2d4) + u32(town_base+3*0x9f8+0x2d4) + u32(town_base+4*0x9f8+0x2d4) + u32(town_base+5*0x9f8+0x2d4) + u32(town_base+6*0x9f8+0x2d4) + u32(town_base+7*0x9f8+0x2d4) + u32(town_base+8*0x9f8+0x2d4) + u32(town_base+9*0x9f8+0x2d4) + u32(town_base+10*0x9f8+0x2d4) + u32(town_base+11*0x9f8+0x2d4) + u32(town_base+12*0x9f8+0x2d4) + u32(town_base+13*0x9f8+0x2d4) + u32(town_base+14*0x9f8+0x2d4) + u32(town_base+15*0x9f8+0x2d4) + u32(town_base+16*0x9f8+0x2d4) + u32(town_base+17*0x9f8+0x2d4) + u32(town_base+18*0x9f8+0x2d4) + u32(town_base+19*0x9f8+0x2d4) + u32(town_base+20*0x9f8+0x2d4) + u32(town_base+21*0x9f8+0x2d4) + u32(town_base+22*0x9f8+0x2d4) + u32(town_base+23*0x9f8+0x2d4) >= 58813
forbid:

Name the win popup verbatim, take "continue playing", save IN GAME, `rd endsave`.
