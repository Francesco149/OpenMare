# marriage — the marriage broker's offer, a candidate, the wedding and the dowry

start: save:2b19be944117

The end disk of rd-fire: Mission "The Fire", Lübeck (home), late Apr 1358, rich (rank 3, ~390k at the mission start).
game-guide.md "Ranks" (marriage paragraph): after first successes a marriage-broker letter offers to find a spouse for a
small fee; accept → a letter with a candidate picture, **5 days** to agree; then a wedding date — stock the feast goods
in your Office before the day (market-square feast rules, rd-social); the dowry arrives the day after. Fast-forward
(F12) and read every letter / popup (the X at 680,724 ends F12; letters are in the chronicle pool 0x6dd730, rd-views-survey).
If no broker letter comes in ~2 game months, find what gates it before waiting longer: the string (search the game's
text tables / `rd text` of a letter list) → the code that posts it (`tools/ida/show.py VA --xrefs`), its conditions
read against the player's state (marital-status byte, rank, age, reputation). Accept and go as far as the wedding
and the dowry if the dates allow.

steps:
- ticking == 1
forbid:
- money < 0

Name: the broker offer (date, letter verbatim, fee), the marital state field(s) in the merchant record and their values
per stage, the wedding date / feast requirement, the dowry (money / ships / goods), any child later. Predicates
"broker offer", "engaged", "married". If the offer never comes, the gate you found (function, terms, which one fails)
is the result. Save IN GAME at the end, `rd endsave` as the LAST command.
