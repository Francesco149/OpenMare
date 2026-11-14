# price-guarantee — fulfil a price-guarantee contract (paid per load)

start: save:f32525402ae8

The end save of rd-contract: Rostock, 11 Sep 1346, ~108k, a Trader, reliability 81 after a fulfilled bonus contract.
economy-records.md "A town-hall contract fulfilled": an accepted contract is a scheduler record (type 17) indexed from
the target town's +0x830; kind 0 = price guarantee, paid per load at delivery (op 0x51 → 0x53c050), partial delivery
credits reliability +61 × delivered / total at the deadline. Take a PRICE GUARANTEE notice (Town hall → Notices; the
"Price guarantee for X in T … at P per barrel … delivery of N … by D" kind), deliver part of it at once and the rest
later (or leave it partial), and watch both payments and the deadline settlement.

steps:
- ticking == 1
forbid:
- money < 0

Name: the per-load payment (money per hand-over vs price × loads), the record's +16 / +18 across deliveries, the
deadline settlement for a partial delivery (reliability change), letters verbatim. Predicates "guarantee taken",
"part delivered", "settled". Save IN GAME at the end, `rd endsave`.
