# Automatic trade routes: what the orders mean, and the commands that change them

For `mods/routes`. From the disassembly of `Patrician3.exe`; what is marked (seen) was watched in the running game, 2026-12-24. Records: `route_stop_t`, `op_route_*_t` in `kb/types.h`.

## A stop
| field | meaning |
|---|---|
| ring | the stops of a ship are a ring in one pool for all players (`g_routes`, grown by 150 at a time: a pointer into it does not survive a new stop). `ship.route_stop` is the current one; of a convoy, the leader's |
| `flags` | 1 repair here if the ship is below 90 % (only in a town with a yard: `town.build_flags & 0x40`), then trade; 8 passed by; 4 the first stop of the list, and the one that sends the report. The panel's button goes 0 -> 1 -> 9 -> 0, in a town without a yard 0 -> 8 -> 0 (seen) |
| `quantity`, `price_limit` | below; in units, 200 a barrel and 2000 a load; the limit is for one barrel or load. 1,000,000,000 is `Max` |
| `goods` | the order in which goods are dealt with. All sales and unloading come first, then all purchases and loading, each in this order (`route_trade_at_stop@0x4d5200`) |

| order | quantity | limit | rule |
|---|---|---|---|
| buy | > 0 | < 0 | up to the amount, and only as far as the town's price stays at or below the limit (`0x52ec50`), the hold has room and the money lasts |
| sell | > 0 | > 0 | the same with the limit as the least (`0x52ea80`) |
| from the office | > 0 | 0 | what the office may give (`0x500ec0`: its stored minimum stays) |
| into the office | < 0 | 0 | without an office in the town nothing happens |
| nothing | 0 | any | |

The amount is per call, not a level to fill up to; the engine has no such order. A new stop (`route_stop_alloc@0x4d4c90`) has quantity 0 and the usual prices (`0x673a18` x unit) as limits. The first time the
goods window opens in a session it presses its own `Undo` and so sends 20 orders of 0 and 0 for that stop (seen; `0x406d50`); later it does not, but a good that had an order on the page before and has none on the next gets 0 and 0 there too (seen). All of it is "nothing" to the engine.

## The commands
Sent with `op_submit@0x54aa70`; they act at the next drain, in a network game on all computers at the same turn. The numbers in a command are places in the common pool, and the handlers do not ask whose stop it is.

| op | payload | effect |
|---|---|---|
| 0x68 activate `0x53df00` | ship, on | on: from the current stop to the first with something to do (`route_stop_has_work@0x4d5ab0`), and off it sails; without such a stop **nothing happens, and nobody is told**. A single ship needs a captain. A convoy starts, but its route goes off at once if its head is not `ship_is_ready@0x519c40` (captain, 20 sailors, weapon strength 67) (seen) |
| 0x69 set order `0x53e480` | stop, merchant, good, position, quantity, limit | position 0..23: the good moves there; from 24 on it stays. Also stores the limit as the merchant's last price for that good (`merchant +1352` buying, `+1354` selling, 4 bytes a good), which the window proposes next time |
| 0x6a edit stop `0x53e610` | stop, insert, town, ship | insert = 1: a new stop behind it. 0: another town; its marks 1 and 8 go, office orders become 0 where the owner has no office, and a route whose current stop it was stops. Town 0xff: the stop is removed |
| 0x6b move `0x53e7c0` | ship, stop, behind, first | the stop goes behind the other; with first = 1 it is the first of the list too. If it already is behind it, only `first` has an effect: so two stops change places with (second, first, 1) |
| 0x6c create `0x53e890` | ship, town, count | the old route goes; a ring of that many stops, all the same town |
| 0x6d flags `0x53e9c0` | stop, flags | 1 without a yard becomes 8 |

A whole route in a network game (`0x5492d0`, loading a file): stop it, create with the count, wait until it is there, then towns, flags, and 24 orders a stop, as long as fewer than 52 commands wait for the turn. `mods/routes/commands.lua`
does the same in both kinds of game, up to 40.

**Limits of the original's panel, kept:** 20 stops; no route for a ship for sale (12, 13), being built (14) or on an expedition (19), or for a single ship without a captain; towns with `state_flags & 1` (at a river) are not offered to ships of type 2 and 3, or to
a convoy with one; a fixed amount goes up to the hold without weapons and sailors (`0x518460`, a convoy `0x50a2b0`), beyond it is `Max`; prices 1 to 10,000.

## How long a round takes
The game has no figure. `ship_route_eta@0x5169c0(ship, route)` gives ticks (256 a day) for a way of `nav_t.town_routes[from * n + to]`, with the ship's load and condition now. At a stop the ship goes through three
states of 64 ticks each: docking (3), trade (1), leaving (2) (seen), so 0.75 days; longer while the crew is not rested (`idle_age` below 512). A round Luebeck, Gdansk, Visby: 9.4 days by this rule, 9.0 to 9.1 watched.

## A route that pays
Watched with one snaikka, Luebeck - Rostock - Gdansk - Visby, about 125 days each, a new game each time (so a few numbers, not a measurement):

| proposal | profit | at the end |
|---|---|---|
| sells everywhere at the usual price + 25 % | 25,500, 12,200, 9,500, 12,100 | hold full of hemp or grain, in 13 to 21 of 39 to 49 stops any trade |
| the same, and the last town before the good is bought again takes the rest at 80 % | 32,300, 39,700 | trades at nearly every stop |
| the same, buying at most at 90 % | 17,200 | hold full of grain |

The reason: goods that nobody buys at the limit stay aboard, and there is no order "up to N". So the proposal has that last town, and leaves out goods that only few businesses want (hemp, bricks; salt and pig iron go only where they are
worked up). A good with a single buyer on the route is sold at the usual price.

## Tests
`loader/tests/routes/run.py` (same, sail, save, off, fleet, look) and `net.py` (two computers).
