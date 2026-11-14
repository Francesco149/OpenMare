# battle-manual — fight a sea battle in the manual battle view

start: save:d3f695679db1

The end save of rd-convoy: the player's private convoy (crayer lead, weapons, a captain + the snaikka) in Rostock.
rd-sea-battle (ships-convoys.md "A sea battle") hunted the pirate crayer "Stoneheart" (Habakuk Beneke, ship 96,
hideout world (1079,701) east of Aalborg) by parking on its path and right-clicking it; the battle starts at ~18
units with a "Steer manually" popup that auto-closes after ~492 ticks into auto-resolve — that run let it close and
lost. This time ACCEPT the manual battle. The guide (game-guide.md §5 "Pirates and sea battles"; controls table):
select ships, right-click an enemy = sail into firing position, right-click water = steer, PgUp / PgDn sail, Space /
Num-0 fire, Ins capture, Del plunder, Home flee, End white flag / quit. Strengthen first if cheap (more sailors in
the tavern, the weapon smith — DRIVER.md facts). Fight: get into range, fire, and either board (capture / plunder) or
flee when losing. Win, lose or flee are all valid results; the point is the manual battle code path.

steps:
- ticking == 1
forbid:
- money < 0

Name: the battle-view state (which globals mark "in the manual battle view" — the screen / parch values, the 0x6e55d0
battle object that lived ~5 ticks under auto-resolve: does it live through a manual battle?), per-ship battle fields
(position / heading / sail level / a reload timer — `rd ram mark` / `diff` around PgUp and a shot), hits and damage
(hp before / after), the outcome letter verbatim. Predicates "in manual battle", "battle over". Take pictures of the
battle view (`rd look`) at the start, a broadside, and the end. Save IN GAME after the battle, then `rd endsave`.
