# tutorial-survey — start tutorial parts 2–5 and follow each one's first instructions

start: fresh

rd-missions-start/load covered every campaign entry and Tutorial part 1 (cannot be saved). The tutorials 2–5 are
separate entries in the Tutorial menu (main menu `cg:310,222`; DRIVER.md "Campaign menu"). For each part: start it,
read the bottom strip / letters (verbatim, the first few instructions), follow the first 2–3 instructions it gives
(the tutorial waits for the player's action — which state does it watch?), then quit to the menu (gear → Quit → Yes)
and start the next. Mind the session's limits: chain runs through `rd endsave` if one dies (the headless device leak
is fixed; a run should now survive many screen switches — report if not).

steps:
- ticking == 1
forbid:

Name, per part: the title, start town / date / money / ships, the instructions verbatim, the state each instruction
waits for (a tutorial step counter: find it — `rd ram mark` before an instruction's action, `diff` after), whether
the part can be saved. Predicates "tutorial N started", "step advanced". `rd endsave` is optional (tutorials cannot be
saved); a valid check + verify is the result.
