# weapons-trader — buy ship weapons at the weapon smith, load them onto the ship, and deal with the tavern trader

start: fresh

New Single Game with the defaults. Part 1: the weapon smith (690,310; ui-map.md: Ship's weapons 468, Hand weapons 495).
Buy the cheapest ship weapon (and a few cutlasses / hand weapons), note prices; they go to the Office's weapon stock
(Trading office "Stock of weapons" 455). Move them onto the ship through the trade window's Weapons mode (Tab, Space,
mode button y 530 — ui-map.md) and look at the ship's deck view (ship menu row y 318, Deck 1127). Part 2: the tavern
(790,270): whoever is present (Trader, Weapons dealer, informer, traveller…) — talk to each, record their offers;
accept the tavern trader's offer if one is affordable. If nobody is there, let a few days pass (F12) and look again.

steps:
- ticking == 1
- money < 30000
forbid:
- money < 0

Name: the office weapon stock (where, per weapon type), the ship's weapon slots / counts / cutlasses (SHIPS stride
0x180), the weapon smith's stock, the tavern's people (`persons`, `town_tavern_head`: kind byte +8 — which kinds
these are). Predicates "the office holds N weapons", "the ship carries a weapon", "the trader's deal is done".
Record all the dialogs' layout (ui-map style) and offers verbatim.
