# save-load — save in game, change the world, load the save back, compare

start: fresh

New Single Game with the defaults. Buy something (so the save is not the start state), note `money`, `date` and the
office stock, save from the in-game menu (DRIVER.md: gear 1245,285 → Save) as "sl1". Then change the state (buy more,
let a day pass), and LOAD "sl1" from the in-game menu (find the Load entry). Confirm the loaded world equals what was
saved.

steps:
- ticking == 1
- money < 30000
forbid:
- money < 0

Add to your report the predicates that prove the load (money / date / office stock equal to the saved values, after a
frame where they differed) with their frames. Record the in-game Load screen layout (coordinates, how a save is
chosen, confirm dialogs) and the number of ticks a load takes. Report the save's `save:SHA` (`rd endsave`).
