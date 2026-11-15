# patrician — the monthly review promotes Councillor → Patrician (home rank 4 → 5)

start: save:b9fb6f42e1d9

The end disk of rd-rank-up: Mission "The Fire", Lübeck (home), **Councillor** (home rank byte `merchant+0x39c+9` = 4),
1 Jul 1358, ~87k gold; money drains ~25k / week (the mission's bills: watch `money`). The review `0x4f75f0`
(economy-records.md "The monthly rank review"): 4 → 5 needs reputation `f32 merchant+0x2fc+4·town` ≥ 60, company
value `merchant+0x46c` ≥ 900,000 and the guild bit. Read all three for `me` at the start and name them (`rank_home`,
`rep_home` exists in vars.json, `company_value`). How company value is computed is open: find the writer of `+0x46c`
(`rd ram mark` / `diff` across a day, `python3 tools/ida/show.py VA --xrefs`) and which assets count (money, ships,
goods, buildings, loans). Then raise what fails within the money: reputation (stable: Hospital / Chapel / School / Mint
orders; social: church donation, bath bribes; favour: sell goods the town is short of — all measured in
economy-records.md), company value (whatever its formula rewards: production buildings, goods in the Office, ships —
the stop-the-drain levers too: fire unprofitable workers, sell loss-making ships, stop the bills you find). F12 through
month starts; if after ~4 months the step does not come, the result is the gate: which term fails, by how much, and
what moves it per gold spent.

steps:
- ticking == 1
forbid:
- money < 0

Name: the company-value formula (function, terms, verified against the state), the review result each month (rep /
value / guild), the promotion popup verbatim if it comes. Predicate "rank 5". Save IN GAME at the end, `rd endsave` as
the LAST command.
