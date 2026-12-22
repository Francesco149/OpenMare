# sweep-multiplayer — every multiplayer screen, a hot-seat game, player offers and shares

start: fresh

No run has ever opened the Multiplayer menu: it is the largest block of live code the corpus misses
(`docs/game/coverage-matrix.md` "Multiplayer"). Manual chapter 15 (game-guide.md "Multiplayer"): hot seat (turn-based,
"End Turn" replaces fast forward, up to 8), LAN, Internet; player offers in the Competitors' office; company shares at
the money lender; chat on Enter. Nothing is in ui-map yet: you map it.

Plan:
1. `.500`, main menu, Multiplayer (the fourth entry; `rd look`). Open every button and list on every screen (names,
   list boxes, combo boxes, message boxes), Back out of each once.
2. Host a **hot seat** game with two humans (different names, genders, home towns), Start. LAN / Internet screens: open
   them and leave; if one blocks or kills the session, `rd undo`, note it, do not retry.
3. In game: End Turn several times for both players; player 2 buys a ship load; both open their offices.
4. Offers: the "Competition" building → a rival (the other human) → Make offer: gold, goods, a ship; accept one, refuse
   one. Money lender → Sell shares (player 1), Buy shares (player 2).
5. Enter: type a chat line, send; type `players`, send (special-cased in `0x4247a0`).
6. Save the multiplayer game in game, quit to the menu, host again from that save (trader selection screen), one turn.
If hot seat cannot start headless, report where it stops (screen, `rd text`, rhost log) and file what you reached.

steps:
- ticking == 1
forbid:
- money < 0

Should newly reach (orchestrator checks coverage): `ui_menu_screens` 0x438680 0x43a2a0 0x43c5f0 0x43d030 0x43b2d0,
`ui_multiplayer_lobby` 0x42e1d0 0x42e660, `ui_viper_list` / `ui_viper_edit` widgets, `ui_rival_office` 0x5bdade,
`ui_bank` 0x5b4e50 0x5b6400, ops 0xa4 0xa5.

Report: every screen (what is where), how far hot seat got, offer / share flows, what the tool lacked. Save IN GAME, `rd
endsave` last. Run name: `sweep-multiplayer`.
