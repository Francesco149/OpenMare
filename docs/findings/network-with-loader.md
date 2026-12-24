# Network games with the mod loader

2026-12-23, under wine, two copies on one machine joined by 127.0.0.1. **Network games work with the loader** in every case tried: the two computers calculated the same world. The game's
clock was "very fast" (20 seconds a day, the lobby's highest; F12 does nothing in a network game), about three weeks of game time a case, with trade, a ship sent off and houses ordered on both sides (that a house really
went up was checked in "join" and "mixed", by the gold; not in the other runs).

## Setting such a test up
`python3 loader/tools/ml.py build`, then `python3 loader/tests/network.py control | join | mixed | nofix | editions | zoom` and `.. load CASE` (two games, own folders and displays). By hand:
1. Host: Multiplayer, Network, Create game, settings, OK. Guest: Multiplayer, **Internet**, Join game, **click the address field**, 127.0.0.1, OK. (Two copies on one machine cannot search by LAN while hosting.)
2. Guest: name, home town, Use, Ready. Host: every open seat to "not available" (else Start stays grey), Start.
3. A save on the host (Options, Save game) is written on **both** computers at the same moment, `save\Mehr\NAME.pat` and `.pst`; so is the original's own `AUTO`, every few minutes.
4. To go on: host Multiplayer, Network, Load game, pick it, Load, and **confirm the trader list first**: only then does the host listen. A guest that tries earlier holds the port, and the host says
   "The network could not be initialised!" (seen once). Then the guest joins, picks his trader, Ready; the host closes the seats and starts.

## When two saves are "the same"
Two games **without** the loader never write equal `.pat` files (the `.pst` are equal). Unpacked (about 960,000 bytes) 600 to 1,000 bytes differ, all of them these; the block of towns, offices and merchants has no difference:

| where | what |
|---|---|
| settings record | whose seat it is, his home town |
| ship +0x24; mission event (type 27) +8..+15; letters 0x29, 0x47, 0x63, 0x83 +8 | addresses in this program's memory (route, script, text) |
| ship +0x3c, convoy +0x18 | what this computer's view has to draw anew |
| trade route pool | the orders in stops that belong to no route: memory as the program got it (`route_stop_alloc@0x4d4c90` grows the pool by 150 and writes only link, town and marks; the rest when a stop is taken). Read in the code; met with `routes/net.py`, where all stops in use were equal |
| ship +0x50, +0x52 | the two ships in sight of a sailing one: looked for by each computer for its own player's ships only (`0x50dc50`, called with the drain; cleared on loading, quirk #92). Read in the code, met first with `routes/net.py` |
| running battle | what is in the free ones of its two tables of 64 obstacles (4 words each, the first is -1): never read then (`0x604600`). Met with `routes/net.py`: 90 free on both sides, the 38 in use equal |
| storm +0xa | countdown of its symbol: set by the computer that draws it (`ships_draw_sea@0x50d2b0`) |
| free slots of the convoy pool; events of types 3, 4, 25 | leftover bytes; 25 (loan offers) also its cursor |

`network.py compare A.pat B.pat` sorts every differing byte into these or lists it. The letters' and the storm's rows come from reading the code; the control runs had neither.
**It sees a drift:** after 1,000 gold had been written into one computer's memory, the world block and the `.pst` differed.

**The game's own check is coarse.** The host compares sums every 10 days of the game (event type 3, `0x542f10`). A town's stock changed on one side brought "Network failure: A synchronizing
error has occured" and a save `NETZWERK` on both; the changed gold alone had brought nothing in the two weeks of game time before. No case below showed the message or wrote that file.

## Cases
| case | host | guest | result (NET1 and AUTO) |
|---|---|---|---|
| control | original | original | 1,006 and 943 bytes differ, all of the table; `.pst` equal |
| join | original | loader, all mods, every fix on | same (766, 778) |
| mixed | loader, all on, 1920x1080, fps 144, smooth scrolling | loader, everything off, 1280x1024, fps 50, original scrolling | same (833, 859) |
| nofix | loader, all on | loader, `[mods] fixes = off` | same (943, 871) |
| editions | loader, GOG | loader, Steam's code (its wrapper taken off) | same (828, 838) |
| zoom (2026-12-24) | loader, GOG, on the sea map at 0.7, 2 and 3, sending his ship from there | loader, GOG, in the town at 0.5, 1.5 and 0.8 | same (826, 835) |
| routes (2026-12-24, `routes/net.py`) | loader, GOG: a route by the window, taken apart, built again, sailed | the same with a route of his own | same (1,067); 6 stops in use on both, equal byte by byte |
| load mixed | the save of "mixed", loader, both settings as there | | loads on both, same (602) |
| load join | the save of "join", original | loader | loads on both, same (896) |

In the game, read through the dev server from the code (35 places of `mods/fixes/patches.lua` and its two *net* hooks): on every computer with the loader **no *net* fix was in**, while in the menu all of
them were, where switched on. The other fixes stayed in. Logs: the fixes, autosave and time mods say that they step back; no error, no mod switched off.
Pressed in the game without effect on the other side: Pause, + and -, W and S, the overview window, the news list.

## Found
- **The fix `debt` (#145) was not marked *net*** and should have been: its sum also limits what is taken from the ships of a debtor (65,000). Found by reading; mended in `mods/fixes`. No run reached a debt.
- Once, a guest with the loader lost the lobby of an original host ("The server connection has been interrupted"). Cause unknown;
  six further joins of that pairing held.

## Not tried
Two machines, a real network, Windows, Steam's wrapper itself. Sea battles of a player, sieges, offers and shares between players, contracts, hours of play. (Automatic routes: `loader/tests/routes/net.py`, two players, four trades each, a battle of others under way.) The situations the *net*
fixes act in never arose: what is shown is that they are out, not what would happen with them in. A crash fix that only one side has, when its crash comes: that side goes on, the other does what
the original does.
