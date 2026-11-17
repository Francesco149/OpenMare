# overland-route — finish the Alderman's overland route Cologne ↔ Bremen (and watch the 1347 Diet go by)

start: save:c050290d1f0c

The end disk of rd-alderman: a free game, Lübeck (home), **Lord Mayor**, 9 Mar 1347, the Alderman's mission **kind 1
overland route Cologne ↔ Bremen** accepted, round 1 consumed (129 rounds left). Read first: economy-records.md "Toward
Alderman" (the type-50 record layout: +8 deadline tick = 5 Oct 1347, +13 taker, +16 / +17 towns, +18 rounds left,
+19..+23 delivered timber / bricks / iron goods / hemp ≤ 1023 each; the handler `0x4eafe4` case 1 takes 3 / 4 / 1 / 2
every 384 ticks if the stock covers a round; at 0 → barns via `0x521900`, success `0x4ec354`; due ≥ deadline → letter
112, failure), PLAYBOOK.md, game-guide §2 "Candidate for Alderman". The load: main menu `cg:290,370` → the row → Load
`cg:670,542` (DRIVER.md); check the date reads 9.3.1347 first.

What remains: 129 rounds = ~387 timber, 516 bricks, 129 iron goods, 258 hemp (less what is already in +20..+23), ≥ 194
days of rounds — so the stock at the gate must never run dry for long, and the deliveries' 1023 cap per good means
topping up in several lots. Delivery: the town gate of Cologne or Bremen → Overland route (rd-alderman delivered at
both gates).

Plan:
1. Find the type-50 record (rd sched / a scan of the scheduler pool for +12 == 1 and +13 == me) and name it for
   `--watch` (rounds left, the four stocks, deadline). Say the arithmetic: with today's stocks, when does it run dry?
2. A supply plan: where the four goods are cheapest / produced (rd market), which ships carry them (the pilot keeps the
   rest of the fleet earning: money ≥ 0). Deliver in lots ≤ the cap; keep at least ~2 weeks of rounds in stock.
3. `rd wait R --until EXPR` between deliveries (F12 kept armed, popups logged). On the way: the **Alderman Diet of
   4 Sep 1347 in Cologne** (type-32 record): read the letter / chronicle verbatim, `0x6de52c+1` / `+2` before / after,
   who won, whether we were listed (we have < 2 missions done, so probably not: say what the candidate list reads).
4. Run the route to 0 rounds: the barns in both towns (building type 0x27 entries in town +0x75c), the success letter
   verbatim, what changed for us (merchant record: a missions-done counter? reliability `+0x22`? reputation?), the
   type-50 record's end state, any new Alderman's-office offers.

steps:
- ticking == 1
forbid:
- money < 0

Report: the record's address + the named fields, the supply plan and what it cost, the round log (rounds left per
fortnight), the Diet (letter, before / after, candidates), the success (or failure) letter + every field it wrote, the
UI coords for ui-map.md. Save IN GAME at the end (name it overland), `rd endsave` as the LAST command, give the save SHA.
