# tavern-people — who the two unidentified tavern slots are: informer, traveller, smuggler, treasure map

start: save:5631f3e42752

The end save of rd-grant-loan (Lübeck, Sep 1346, ~110k). rd-weapons-trader named two tavern bytes on the town record
(economy-records.md "Weapons, tavern people"): +0x83e the trader, +0x83d the weapons dealer; +0x83c and +0x83f (readers
0x526120 / 0x5261a0) are unidentified. The guide's tavern lists the informer (paid news: famine, shortages, pirates,
sieges), the traveller (paid passage to a town with a deadline), thieves, and the side room (treasure maps, bounties,
escorts, transport, smuggling, storage rental) — game-guide.md §3 "Tavern" and line ~356. Visit taverns (Lübeck 790,270 and
the towns a ship reaches cheaply; ui-map.md for each town's tavern) and talk to everyone present, reading each offer
verbatim; let a few days pass (F12) and look again where nobody is. Buy the informer's tip and take the
traveller aboard if they appear (deliver them if the town is near) (and the treasure map if offered — follow it only if cheap: say where it points).

steps:
- ticking == 1
forbid:
- money < 0

Name: which person kind each of +0x83c / +0x83f is (watch the byte while the person is on screen and after the deal:
0xff present / merchant id while talking / 0 after, as for +0x83e), what each sells and for how much, what a bought
tip changes in state (a revealed pirate on the map, a price table, a treasure location record). Predicates "informer
present", "traveller present", "a tip bought". Save IN GAME at the end, `rd endsave`.
