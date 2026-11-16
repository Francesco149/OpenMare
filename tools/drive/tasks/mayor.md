# mayor — the player elected Lord Mayor of Lübeck (the first MERCHANT mayor in the corpus)

start: save:aa825ce43624

The end disk of rd-patrician-free: a free game, Lübeck (home), **Patrician** since 1 Feb 1346, ~920k gold, 7 ships,
guild member, rep_home ~70. Lübeck's mayor is a placeholder citizen (Ulrich Albers, `lub_mayor` = 0xfc); **the next
election is 21 Jan 1347** (economy-records.md "Mayor" + game-world-tick.md "A year of elections": a type-2 timer record,
the candidate test `0x528cf0`, the election `0x528e60`). The load: main menu `cg:290,370` → the row → Load
`cg:670,542` (DRIVER.md); check the date reads 1346 and money ~0.9M before going on.

Plan:
1. Town hall → Town info: are we on the candidate list? Set the candidature to Yes (`cand_accept`, 580,665). Name the
   candidate list's state (`rd ram R mark` / `diff` around Yes; the four candidate slots near town +0x6d4..+0x6e4?).
2. Read `0x528e60` and `0x528cf0` (`python3 tools/ida/show.py VA`) before playing a year: what decides the winner
   (reputation in the town? votes? bribes in the bath?) — say it in state terms, then raise exactly that.
3. Through 1346: `rd pilot` the fleet (money ≥ 0), the favour pump / Church Extension / loans / shortages
   (PLAYBOOK "Reputation"); **`rd wait R --date D.M.YYYY`** for long waits (F12 kept armed, popups logged). Measure the
   winning term monthly. Just before 21 Jan 1347: a feast, bath bribes, a church donation (game-guide "Lord Mayor").
4. Checkpoint on 20 Jan 1347 (`rd ck R save eve`) so a lost vote can be replayed with a different lever.

steps:
- ticking == 1
- cand_accept == 1
- lub_mayor == me
forbid:
- money < 0

Goal: `lub_mayor == me` after the 21 Jan 1347 election. Then, as mayor (one look each, no long play): the town coffers
(Town hall → the mayor's options: balance, Donate / Take gold), and whether favour decay `0x4f9220` now runs (it is
gated on a town with a merchant mayor: `rd play --hit` is not built; instead mark / diff the favour floats across a day).

Report: the winner rule as read in `0x528e60` (with the evidence), rep_home and the rival candidates' standing monthly,
the election popup / letter verbatim, the new state (`lub_mayor`, `town+0x6f3`, anything the election wrote: mark/diff),
the mayor's menu layout (coords) for ui-map.md. If the vote is lost: why, in state terms. Save IN GAME at the end (name
it mayor), `rd endsave` as the LAST command, give the save SHA.
