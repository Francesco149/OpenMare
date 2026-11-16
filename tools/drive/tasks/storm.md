# storm — a ship caught in a storm: damage, the stall, the captain's avoidance

start: save:e921011bae07

A free game, Lübeck, Councillor, 1 Jan 1346 (winter: storms are seasonal), 7 ships. Storms are stationary records in
the 16-slot registry at `SHIPS (0x6dd7a0) + 0x20`, 12 bytes each (weather-season.md "storm system"; save-game-format.md
"the 16 x 0xc storm registry"), ticked every 8th tick by `0x5053c0` (ships-convoys.md "storm tick": damage 1/64 or
1/32, a fractional-rewind stall, side-record-gated auto-avoidance; quirk #77). The sea map shows a storm as a blinking
black diamond; the minimap too.

Do: name the registry slots (`rd ram R define`, e.g. `storm_n` = live slots, a slot's position / radius / life — read
the layout from the docs, then confirm on live slots), F12 until a storm exists, then sail one own ship (empty or cheap
cargo; checkpoint first) straight through it (a right-click waypoint across the storm; drag the route line if the
captain routes round it). Record the ship's HP (`ship +0x?`, ships-convoys.md) per tick inside the storm, the speed /
stall, whether the route bends round it (a ship with a captain vs without), and any message / letter. Keep the rest on
`rd pilot`. If a ship can sink in a storm, try to see it once (on a checkpoint), else report the HP floor.

steps:
- ticking == 1
forbid:
- money < 0

Name: the storm registry layout, `ship_hp` if not already named, predicate "own ship inside a storm". Save IN GAME at the
end (name it storm), `rd endsave` as the LAST command, give the save SHA.
