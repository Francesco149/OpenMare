# first-voyage — load the starting ship, sail to another town, arrive

start: fresh

New Single Game with the defaults. The player starts with a ship in Lübeck's harbour (game guide §3: ships, the sea
map). Select it, move goods from the Office or the town onto it (the trade window with the ship selected), send it to
another Hanse town via the sea map, let time pass until it arrives (raise the game speed if you can find how — record
the control), and sell something there.

steps:
- ticking == 1
- money < 30000            # something was bought
forbid:
- money < 0

Find and name: the ship records (findings: docs/findings/ships-convoys.md; GAME SHIPS singleton 0x6dd7a0), the
player's ship's position / destination / cargo fields, the "current town" the view shows, the game-speed state.
Write a step predicate for "the ship is in the destination port" once you have the names, and report it. Record the
sea-map UI (coordinates) and the travel time in ticks and game days.
