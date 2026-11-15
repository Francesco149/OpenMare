# prince-delivery — a delivery agreement with the Prince at the town gate, delivered at least twice

start: save:b9fb6f42e1d9

The end disk of rd-rank-up: Mission "The Fire", Lübeck (home), **Councillor**, 1 Jul 1358, ~87k (money drains ~25k /
week — watch it). The town gate (economy-records.md "The monthly rank review; the Prince at the gate": parch_vt
0x67a668; Lübeck minimap 1170,150, the gate ≈ 955,640): "Delivery agreements" = 6 deliveries on the 7th / 21st at a
fixed price; game-guide.md: never break them (an unhappy prince besieges the town; the prince countdown
`*0x6df270 + 4132·T + 0x1018`). Open the agreements page, read every page / option verbatim, take one you can supply
(stock the good in the Lübeck Office, or buy it in the market — whatever the agreement draws from: find out), and
F12 through at least two delivery dates. On each date find what moved: the good (office / ship), money, the prince
countdown / mood, where the agreement lives (a scheduler record? a per-town field?). If you can, also let one delivery
fail (stock missing) after two good ones and record the penalty — only if money allows; skip it otherwise.

steps:
- ticking == 1
forbid:
- money < 0

Name: the agreement's record (address / type, fields: good, amount, price, count left, dates), each delivery's writes,
the failure penalty if seen, the Prince's mood display. Predicates "agreement taken", "delivered N". Save IN GAME at
the end, `rd endsave` as the LAST command.
