# contract-trader — take and fulfil a town-hall contract as a Trader

start: save:ccefefafaf76

The end save of rd-year-2: Lübeck, 3 Sep 1346, ~114k money, the player became **Trader** on 1 Apr 1346 ("You are now
a recognized trader in your hometown."), a route ship trading Lübeck ↔ Rostock. rd-town-notices showed Accept
(`0x5e7730`) refuses while reliability merchant+0x22 < 20, which the daily pass `0x4f7bb0` steers toward 20 × home rank
(economy-records.md "Town-hall notices and reliability"; the vars `reliability`, `rank_home`, `notices`). As a Trader
that should now be reachable. Check `reliability` first; open the Town hall (ui-map.md: Lübeck 870,360) → Notices
(409), read every notice verbatim, accept a delivery you can fulfil cheaply (a free ship, or stop the route; buy the
good where it is cheap), deliver it before the deadline. If reliability is still < 20, fast-forward until it is (it
climbs daily), and say how fast.

steps:
- ticking == 1
forbid:
- money < 0

Name: the accepted contract's record (the notice table 0x6de530 slot → where an accepted order lives: merchant record?
a pool? `rd ram mark` / `diff` around Accept), its fields (good, amount, deadline, reward, town, broker), the delivery
check (when the goods arrive: which tick / function pays), reward + reliability / reputation after. Predicates
"contract taken", "contract fulfilled". Save IN GAME after the delivery, `rd endsave`.
