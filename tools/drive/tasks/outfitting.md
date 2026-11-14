# outfitting — move ship weapons and cutlasses between the Office and a ship, both ways

start: save:5631f3e42752

The end save of rd-grant-loan (Lübeck, Sep 1346, a Trader with an Office in Lübeck). The ship OUTFITTING transfer is
op 9 → `0x538210` (engine-quirks.md #85 / #86, `src/outfitting.c`): fittings (ship weapons, in weight units) and
auxiliaries (cutlasses) between an Office and a docked ship. The whole corpus has never executed it — rd-weapons-trader
bought weapons at the smith but the corpus still shows 0 calls. Put a ship in Lübeck if none is there, open the trade
window on it (Space) and switch to Weapons mode (mode button 1150,530; ui-map.md "Trade window, Weapons mode" has the
rows and the `<` / `>` columns). Move a weapon SHIP → OFFICE (the crayer / any armed ship's catapult) and back OFFICE →
SHIP, then cutlasses both ways, then hand weapons (wares 20–23). If the office holds none, buy one cheap ship weapon and
a few cutlasses at the weapon smith first (690,310). Try one move beyond the limit (more than the ship can mount / the
office holds) and read the clamp.

steps:
- ticking == 1
forbid:
- money < 0

Name: the ship's mount bytes `+0x13c..+0x153` (ships-convoys.md: < 6 weapon type, 6 heavy half, 7 no mount, 0xff
empty) and weapon strength `+0x120`, cutlasses `+0x154`, hold penalty `+0x11c`, the office weapon stock `+0x124 + 4·T`
and cutlasses `+0x2bc` — before / after each move (`rd ram mark` / `diff`). Which moves change mounts and which only
stock; whether a mount is chosen by the game or the player. Predicates "weapon moved to office", "weapon back on the
ship", "cutlasses moved". Save IN GAME at the end, `rd endsave`.
