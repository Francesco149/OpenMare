# sink-ship — sink (not capture) a ship in a manual sea battle; what a sunk ship leaves behind

start: save:ed57a07f8ede

The start disk of rd-battle-won / rd-fire: the Reorganisation mission (five crayers, weapon strength 432, crew 155;
missions save "reorg" in the Kam profile — load it in game). rd-battle-won captured Beneke's cog (capture mode per ship,
firing automatic); rd-battle-manual lost. This time SINK an enemy: in the manual battle view keep firing without capture
mode (ships-convoys.md "battle-won" notes: capture mode toggle, the battle object +0x658 / +0x65a counts) until an
enemy ship goes down. If the pirates are hard to find, game-guide.md § Pirates and sea battles; an informer sells their
position.

steps:
- ticking == 1
forbid:
- money < 0

Name: the sinking — the enemy ship record's status path (0xa / 0xb / 0x16 → 0x11 wreck, quirk #108: the sea walk
re-runs it at once), hp, what the battle object counts, whether a derelict / wreck record is spawned (convoy_move_step's
derelict spawn: a type-18 scheduler task, ships-convoys.md), messages verbatim, loot (none for a sinking?). Predicates
"an enemy ship sunk", "battle over". Save IN GAME after the battle, `rd endsave` as the LAST command.
