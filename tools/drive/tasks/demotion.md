# demotion — does a Patrician whose home reputation falls lose the rank?

start: save:aa5b2b63998a

The end disk of rd-production-chain: a free game, Lübeck, **Patrician** (home rank byte 5), 1 Aug 1346, rep_home fell to
~20 over the play (Patrician needs ~60 at promotion: economy-records.md "The rank review" / rd-patrician-free). The
game-guide says a rank once gained is never lost; check it in code and in play. The load: main menu `cg:290,370` → the
row → Load `cg:670,542` (DRIVER.md); check date + `rank_home` + `rep_home` first.

Plan:
1. Read the monthly rank review `0x4f75f0` (`python3 tools/ida/show.py VA`): is there any path that LOWERS the home
   rank byte (merchant +0x39c + town)? Which ranks, which condition? Say it before playing.
2. Play through ≥ 2 month boundaries (`rd wait R --date 1.10.1346`, F12 kept armed), the fleet on `rd pilot`, NO
   reputation levers, and if the code shows a demotion path: drive the state into it (e.g. let company value fall, or
   whatever the condition is) and watch the 1st of the month.
3. If the code has no path down: say so with the evidence, and show it in play (rank byte across the reviews at
   rep_home < 20).

steps:
- ticking == 1
forbid:
- money < 0

Report: the review's logic for going DOWN (or its absence) with VAs, rank_home / rep_home / company_value at each 1st,
any letter. Save IN GAME at the end (name it demotion), `rd endsave` as the LAST command, give the save SHA.
