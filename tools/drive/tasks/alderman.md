# alderman — from Lord Mayor toward Alderman: the Hanse council letter, the Alderman's office, a mission

start: save:fbb3a1d6e85b

The end disk of rd-mayor: a free game, Lübeck (home), **Lord Mayor** since 21 Jan 1347, 1 Feb 1347, ~930k gold, 7
ships. game-guide §2 "Candidate for Alderman": an established mayor gets a letter from the Hanse council, visits the
**Alderman's office** in the town hall of the current Alderman's home town (Town hall → Hanseatic Info shows the
Alderman, the Diet's date / place), takes 2–3 missions. The load: main menu `cg:290,370` → the row → Load `cg:670,542`
(DRIVER.md); check the date reads 1347 first.

Plan:
1. Town hall → Hanseatic info: the current Alderman, his town, the next Diet. Name where that lives in state (mark /
   diff, or search the town / merchant records for the Alderman's id; home rank byte 7 is "Alderman"?).
2. Find the code that sends the Hanse council letter (grep the findings for the letters pool `0x6dd730` / the popup
   types; `python3 tools/ida/show.py VA --xrefs` from the rank review `0x4f75f0` / the monthly tick) and say its gate
   in state terms BEFORE waiting for it. Then `rd wait R --until EXPR` (F12 kept armed, popups logged) to the letter;
   keep the fleet on `rd pilot` (money ≥ 0) and reputation up (PLAYBOOK "Reputation") if the gate needs it.
3. Sail / go to the Alderman's town, open the Alderman's office, read the offered missions verbatim, accept the
   easiest (pirate hunt / overland route / town prosperity / found a town / pirate nest). mark / diff around Accept:
   the mission record (scheduler type? type-27 mission-script records like rd-smuggler?).
4. If it is short enough, work the mission toward completion; otherwise stop after a clear first step with the state
   named.

steps:
- ticking == 1
- lub_mayor == me
forbid:
- money < 0

Report: the letter's gate (code + evidence), the letter verbatim + date, the Alderman's office layout (coords for
ui-map.md), the missions offered, the accepted mission's record, how far it got. Save IN GAME at the end (name it
alderman), `rd endsave` as the LAST command, give the save SHA.
