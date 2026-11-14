# repair-damage — repair the snaikka battered in rd-sea-battle at a shipyard

start: save:34defd1f5237

The end save of rd-sea-battle: the convoy lost to Beneke, the crayer was captured, the snaikka fled damaged
(hp < max). Bring the snaikka to a town with a shipyard (Lübeck, or wherever it is if that town has one: ui-map.md
Shipyard row), open the Shipyard → "Repair ship" (481), read the offer (cost, days), accept it, and let the repair
finish (F12 fast-forward; status 7 = in the yard per rd-repair). rd-repair saw Repair greyed on an undamaged ship;
this is the first real repair.

steps:
- ticking == 1
forbid:
- money < 0

Name: the repair offer's cost / days and the formula if visible (`python3 tools/ida/show.py` on the shipyard repair
handler: find it from the yard's repair list, town +0x81c is the build list per rd-shipyard), the ship's hp / hpmax
before, during, after, the repair-list record (where it lives, its fields), money charged when (up front or on
completion), materials taken from the town. Predicates "repair ordered", "repair done". Save IN GAME after the
repair finished, `rd endsave`.
