# hire-pirate — hand a ship to a pirate in the tavern and see what he does with it

start: save:8ef081239342

The end save of rd-shipyard: two player ships in Lübeck (the cog + a new snaikka, both crewed, no captain). Lübeck's
tavern lists a Pirate (ui-map.md: tavern 790,270; menu Pirate ~510; "Talk to pirate": ship chooser y 666, area
"all the Hanse" 391,736 · "before Luebeck" 603,736). The guide: give him one of your ships with crew but NO captain;
he takes it out, half the booty or more is yours, and you pay if he is caught. Hire him with the snaikka ("before
Luebeck" first — the cheaper / nearer option, read both), then fast-forward (F12, close popups and resume) up to 30
game days, following the ship.

steps:
- ticking == 1
forbid:
- money < 0

Name: what happens to the ship record when the pirate takes it (owner byte, status — ships-convoys.md: 0x12 is the
pirate cruise; ship+0x136 flags; does it leave the player's list?), the pirate controller (the AI-player singleton
0x6e55d0, engine-quirks.md #93 — does it get a unit for this ship?), every booty / news letter verbatim with its
date and the money it brings, whether the ship comes back. Predicates "the ship is the pirate's", "booty paid".
Save IN GAME while the ship is out pirating (a save with a pirate unit is the first the corpus has), then
`rd endsave`. If the pirate refuses (fee, conditions), record it verbatim and stop — a valid result.
