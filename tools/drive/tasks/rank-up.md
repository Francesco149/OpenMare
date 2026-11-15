# rank-up — a monthly rank review that promotes the player; then the Prince at the town gate

start: save:2b19be944117

The end disk of rd-fire: Mission "The Fire", Lübeck (home), late Apr 1358, rank 3 at the mission start (game-guide.md
§2 row 6: 392,113 gold, 28 buildings in Lübeck; the fire destroyed 71 of 264 town buildings). game-guide.md "Ranks":
rank is reviewed at the start of each month, never lost; Councillor = wealth (company value) > 500,000 + known to the
poor / influential with the rich. The home rank is a byte per (merchant, town) — economy-records.md near "20 × home-town
rank (merchant +0x39c + home +0x19)" — read it for `me` first and name it. Fast-forward (F12) through month starts; if
the rank does not rise in 2–3 months, find out why (the review function: who writes that byte — `rd ram mark` / `diff`
across a 1st, then `python3 tools/ida/show.py VA --xrefs`), and raise what it gates (company value: buy goods / a
building; reputation: a feast, a church donation — rd-social, economy-records.md) within the money. Once Councillor:
open Lübeck's **town gate** (find it on the town map; ui-map.md lists what is known) and do one trade with the Prince
(Sell goods), reading every page verbatim.

steps:
- ticking == 1
forbid:
- money < 0

Name: the rank byte (address, values seen, the letter / popup on promotion verbatim), the review function and its
terms (company value, reputation fields), the gate window (pages, prices, the Prince's mood / satisfaction field).
Predicates "rank raised", "gate trade done". Save IN GAME at the end, `rd endsave` as the LAST command.
