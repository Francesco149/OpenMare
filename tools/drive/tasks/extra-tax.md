# extra-tax — a council motion "Levy extra tax" passed and collected (scheduler type 49)

start: save:91d506b30781

The end disk of rd-hideout-won (wave 21): a free game, home Lübeck, 25 Oct 1349, ~820k gold, `+0x37` = 5 (not
Alderman: Kinski of Cologne is). In-game save **`hideout2`** (DRIVER.md "Loading a save"); check the date reads
25.10.1349, then our rank in Lübeck (merchant +0x39c[town], Lord Mayor = 6+; a Councillor, rank ≥ 4, may propose) and
money first.

Why: the extra-tax collector `0x4eab94` (scheduler type 49) has just been ported and has never run in the corpus. A
motion of kind 0 ("Levy extra tax") that passes the council meeting `0x4e9a94` writes a type-49 record; in a town
WITHOUT a council (town +0x2c8 & 0xE0 == 0) the proposal becomes the type-49 record at once. The collector then
splits the tax over every office in that town: half evenly, half by office weight (office +0x2d2 + +0x2d4 + 1); each
owner pays from money, and **a payer who can't pay gets forced loans** (type-1 records of ≤ 250,000); the chronicle 108
reaches each payer. If a payer is an OUTSIDER (home elsewhere, not the mayor) and the town has +0x76c & 0x100 and is
NOT a Hanse town (+0x2c8 & 0x40 clear), a type-48 town event follows (kind 1, advice 5 − T/50,000, floored at 1).

Read first: economy-records.md "Council motions and the meeting" (Town hall 870,360 → Town info 1150,453 → Make offer
497,729 → Levy extra tax y 691: a gold amount; the meeting's vote split for kind 0 is by population + amount; the
council chamber vote on the meeting day: Accept 335,594, Cast vote 497,736; bribes in the bath house, 60,000) and
"The town event `0x4ea594`, the extra tax `0x4eab94` and the trial `0x4e5b84` ported"; ui-map.md for the town hall.

Plan:
1. Load; read rank / money; `rd sched R --type 46` and `--type 49` (any pending?).
2. Pick a town where you can propose (Lübeck as Councillor+). Prefer an amount that the council will pass (smaller
   amounts pass more easily: try ~20,000–50,000 first; `rd ck` before proposing so you can retry other amounts). Bribe
   councillors if needed. Vote yes on the meeting day.
3. When it passes: `rd sched R --type 49` right after the meeting (the record: +8 the tax, +12 the town), then follow
   to the day it is collected (it runs on its due tick): money of every office owner in that town before / after
   (`rd market R me` for ours; merchants' +0 money and +0x4bc), any new type-1 records (forced loans), the letters
   (F7) verbatim, the town's coffers line "extra taxes".
4. Bonus (only if cheap): an outsider's office in a non-Hanse town that has +0x76c & 0x100 (a founded town reaching 1000
   citizens sets it, e.g. Windau if it exists in this game) — a passed extra tax there raises a type-48 event: report
   it (`rd sched R --type 48`: +12 advice, +13..+17 the advisor).
5. Keep money ≥ 0. Stop after the collection (+ the bonus) or ~4 game months.

steps:
- ticking == 1
forbid:
- money < 0

Host: run on **bunker** (`RD_HOST=bunker`).

Report: the motion (amount, vote counts), the type-49 record, the collection per payer (shares, loans), letters
verbatim, any type-48 event. Save IN GAME at the end (name it extratax), `rd endsave` as the LAST command, give the save
SHA. Run name: `extra-tax`.
