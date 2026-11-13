# buildings-tour — open every building's window in Lübeck and map the town view

start: fresh

New Single Game with the defaults. In the town view, find and open the window of every building you can (the guide
lists them: docs/reference/game-guide.md §3 — marketplace / Kontor (office), shipyard, harbour, tavern, town hall,
guild, church, money lender, weapons smith, bath house, mayor's office...), then close it again. Use `rd look`
pictures and hover (`m:X,Y` then `rd text`) to find them; scroll / move the view if needed (find out how).
Finally save the game from the in-game menu under the name "tour" and `rd endsave` it.

steps:
- ticking == 1
forbid:
- money < 0

The deliverable is the map: for each building, its click position in the town view (game coordinates at the view
you used), the window's title and what it offers (buttons + coordinates, text rows), and how to close it. Name any
state that tells which window is open (a "current screen / dialog" variable would be very valuable: mark → open →
diff). Report the save's `save:SHA`.
