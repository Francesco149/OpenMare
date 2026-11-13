# convoy — form a private convoy of the player's two ships and sail it to another town

start: save:8ef081239342

The end save of rd-shipyard: two player ships in Lübeck (the old cog + a new snaikka, both crewed). Load it (DRIVER.md:
Load). The guide (§ Sea map / convoys) says a convoy needs a LEAD ship with damage < 50 %, weapon strength >= 10,
crew >= 20 and a captain. Select a ship, use the ship menu's "Create convoy" (ui-map.md: ship menu row y 318, 1168),
read what the game answers. If it refuses, satisfy its conditions in the cheapest way (ship weapons at the weapon
smith 690,310; sailors at the tavern 1150,464; a captain is in Torun — ui-map.md) and try again. Then add the second
ship (right-click the convoy with a ship selected, guide §7), send the convoy to Rostock (F8, right-click the town)
and let it arrive.

steps:
- ticking == 1
forbid:
- money < 0

Name: the convoy record (where it lives, its ship list / lead index / count — ships-convoys.md, ship+0x15c), the
ship's convoy link, the "convoy in port / at sea" counters. Predicates "a convoy exists", "ship 2 is in the convoy",
"the convoy reached Rostock" with frames. Record every refusal message verbatim and the convoy dialogs' layout
(ui-map style). If the conditions cannot be met in reasonable time, stop and report exactly which and why — a valid
result. `rd endsave` at the end (a convoy save is the start for convoy trading).
