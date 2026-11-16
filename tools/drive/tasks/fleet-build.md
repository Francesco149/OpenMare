# fleet-build — trade a new game up to a fleet, the guild and rank 2+ (a rich save for later probes)

start: rh-newgame@2000

A new single game: Lübeck, 12 Jul 1345, 30,000 gold, one crayer. **Read `tools/drive/PLAYBOOK.md` first** — it is the
point of this task: play it as written, and report where it was wrong, thin, or slow. The money engine is `rd pilot`
(it trades every idle own ship); your job is the decisions it does not make: when to buy ships (Lübeck shipyard,
ui-map.md "Shipyard, sailors"; crew from the tavern), when to join the guild (~21k, Lübeck guild 820,500 centre view),
granting loans (money lender, ui-map.md), home reputation (sell what Lübeck lacks; a church donation; buildings), and
repairs. Watch the monthly reviews (`rank_home`, `rep_home`, `company_value` on the 1st).

Goal by 1 Jan 1346 (≈ 5½ game months; the pilot runs ~2 s per port call): **company value ≥ 300,000, ≥ 4 own ships,
guild member, home rank ≥ 2 (Merchant)**. More is better; if a goal is out of reach, say which and why with numbers.
Checkpoint (`rd ck R save NAME`) before each purchase / risky step; keep money ≥ 0.

steps:
- ticking == 1
- guild_member == 1
- rank_home >= 2
- company_value >= 300000
forbid:
- money < 0

Report: the money / company value curve (at least on each 1st), the fleet over time (type, cost, delivery date), what
each decision earned, every popup the pilot logged that needed you, and **what rd pilot / rd market / the playbook
lacked** (concrete: a command, a field, a wrong number). Save IN GAME at the end (name it fleet-build), `rd endsave` as
the LAST command, and give the save SHA with money, company value, fleet, rank.
