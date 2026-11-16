# patrician-free — a free game's Councillor promoted to Patrician (home rank 4 → 5), the base for the mayor chain

start: save:e921011bae07

The end disk of rd-fleet-build: a free game (objective None), Lübeck (home), **Councillor**, 1 Jan 1346, ~642k gold,
company value 1.04M, 7 ships, guild member, ~150k lent at very low interest. The review `0x4f75f0` (economy-records.md
"The monthly rank review") promotes 4 → 5 at reputation `rep_home` ≥ 60, `company_value` ≥ 900,000 and the guild bit.
Value and the guild are there; **reputation (~41) is the gate**. Read `tools/drive/PLAYBOOK.md` and game-guide.md
"Scaling up" first; the reputation terms (stable / social / favour floats, fleet / workforce / buildings) are in
economy-records.md near "the daily reputation rebuild". Raise it with what pays most per gold, measuring `rep_home` after
each lever: granting more loans in Lübeck (money lender), church donations, feeding the poor, a feast, bath bribes,
production buildings / houses in Lübeck (workforce + buildings terms), selling Lübeck's shortages (`rd market R prices
--town Luebeck`). Keep `rd pilot` trading the fleet between levers; money ≥ 0. F12 through month starts.

Goal: **home rank 5 (Patrician)** at a monthly review. If it does not come by 1 Jul 1346, the result is the gate: which
term, how far, and what each lever bought per 10k gold.

steps:
- ticking == 1
- rank_home >= 5
forbid:
- money < 0

Report: rep_home / company_value / money on each 1st, each lever's measured effect (gold → reputation), the promotion
popup verbatim, the next mayor-election date in Lübeck (Town hall → Town info: candidates, date) and whether we are a
candidate. Save IN GAME at the end (name it patrician-free), `rd endsave` as the LAST command, give the save SHA.
