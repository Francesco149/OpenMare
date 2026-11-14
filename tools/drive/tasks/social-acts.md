# social-acts — a church donation, feeding the poor, a feast, a bath-house bribe: what each moves

start: save:f32525402ae8

The end save of rd-contract (Rostock, 11 Sep 1346, ~108k, a Trader, reliability 81). game-guide.md §2 "reputation"
and §3: the church (Pray; Feed the poor; Donation for interior; Extend church), the market square feast (food in your
office the day before: ~1 load per 1,000 guests), the bath house (bribes for the next vote). None is in the corpus.
In Lübeck (the home town; sail there): donate to the church once, organise a feast (stock the goods in the office
first — read the dialog for what it wants), and bribe one person in the bath house. Read each dialog verbatim.

steps:
- ticking == 1
forbid:
- money < 0

Name, per act: the money taken, the state it writes (reputation per class: find the merchant's per-town reputation
fields — economy-records.md "Merchant record" lists +0x120 + town·12 floats; `rd ram mark` / `diff` around each act),
the feast's outcome letter verbatim (guests, success), whether the bribe is stored (a per-merchant / per-town list).
Predicates "donated", "feast held", "bribed". Save IN GAME at the end, `rd endsave`.
