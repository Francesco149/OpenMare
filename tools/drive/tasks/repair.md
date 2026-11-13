# repair — damage is rare at the start: find out what the shipyard's Repair and Improve do to the player's ship

start: fresh

New Single Game with the defaults. Open the shipyard (east view: minimap c:1180,105 first; shipyard 700,510; ui-map.md:
Repair ship 481, List of repairs 541, Improve ship 561, Ship's name 581). For the starting ship: open "Repair ship"
(record what it offers for an undamaged ship — the price, the days, or the refusal), "Improve ship" (the upgrade:
price, what changes — capacity / hp / weapon slots — and whether it needs a level or a yard skill), and rename it
("Ship's name": click the field first, `t:` loses capitals). If Improve is affordable, order it and fast-forward
until it is done; read which ship fields changed (`rd ram mark` before / `diff` after, SHIPS stride 0x180).

steps:
- ticking == 1
forbid:
- money < 0

Name: the ship's hp / hpmax / level / capacity fields that Improve touches, the repair-order record (a ship record
status like the build order's 0xe? a list at the yard town?), the name field. Predicates "the ship is in the yard",
"the improvement is done". Record the dialogs' layout (ui-map style) and every message verbatim. If the ship is
undamaged and Repair refuses, that is a result; damage needs a storm or a fight — do not chase one.
