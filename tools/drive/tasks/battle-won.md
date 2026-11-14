# battle-won — win a sea battle with a strong fleet (capture or sink a pirate)

start: save:d5ccb360e8f2

The missions-survey disk: load **reorg** (Campaign tab of the Load screen — DRIVER.md "Campaign menu"; Mission:
Reorganisation, Lübeck 6 Jul 1358, 472,242 gold, rank 2, 23 ships; pirates = ships 96–104). rd-battle-manual lost
with an unstrengthened two-ship convoy and never landed a shot (ships-convoys.md "A manual sea battle": Space /
keypad-0 did nothing visible). Here: form a strong convoy from the fleet (the best-armed ships; a lead needs crew ≥ 20,
a captain, weapon strength ≥ 67 — DRIVER.md "Convoys"), top up sailors (tavern) and weapons (smith) if needed, find a
pirate (owner 0xff status 0x12; the sea map shows them within ~50 units; read their x/y with `rd eval` to intercept),
attack, and take the battle MANUALLY. Work out how firing works (the guide: right-click an enemy = sail into firing
position; the ship label's reload balls; maybe a ship must be selected and broadside-on) — a picture before / after
each try. Win = the pirate captured (Capture / Ins, boarding with more crew) or sunk; a loss after real hits is still a
valid result if firing is understood.

steps:
- ticking == 1
forbid:
- money < 0

Name: how a shot is fired (which input, which state changes: reload counters, a projectile list), hits (pirate hp
`s32(ship+0x18)` dropping), the capture / sink outcome (owner byte of the pirate ship → the player? the prize's
status), reputation / money after (letters verbatim). Predicates "in manual battle" (`in_battle`), "pirate hit",
"battle won". Save IN GAME after, then `rd endsave`.
