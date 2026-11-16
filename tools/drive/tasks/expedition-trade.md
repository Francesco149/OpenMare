# expedition-trade — a Mediterranean expedition with the Trade (or Contracts) order, and what it brings back

start: save:aa825ce43624

A free game, Lübeck, Patrician, 1 Feb 1346, ~920k gold, 7 ships (rd-patrician-free). rd-expedition (wave 15) sent an
**Explore** convoy: ops 0x1e / 0x1f, the departure `0x5029f0` (`convoy_expedition_depart` in the port), a type-18
return record (~75 days), the Mediterranean town table `0x6defb0`; Santander + Izmir were discovered. Read
ships-convoys.md / the expedition notes in findings (grep "expedition") and ui-map.md for the expedition map's layout
first. The load: main menu `cg:290,370` → the row → Load `cg:670,542`.

This time: a convoy (lead weapon strength ≥ 67) loaded with goods the Mediterranean buys (the map lists them), the
**Trade** order (and, if the dialog offers it with a known town, a second expedition with **Contracts**), gold taken
along, per-good buying on for what the North lacks (spices, wine?). Keep the rest of the fleet on `rd pilot`; long
waits with `rd wait R --until EXPR` (F12 kept armed, popups logged).

steps:
- ticking == 1
forbid:
- money < 0

Find in state: where the order kind, the goods / gold sent and the buy flags land (mark / diff around the send — the
convoy's +0x20..+0x38 "mission block" from rd-convoy-joiner may be it); the result: the letter verbatim, the gold /
goods that came back (cargo per good, money delta), reputation changes (rep_home and the other towns'). Read the code
that settles a Trade expedition (from the type-18 record's handler: `python3 tools/ida/show.py VA --xrefs`) and say how
the proceeds are computed. Save IN GAME at the end (name it expedition-trade), `rd endsave` as the LAST command, give
the save SHA.
