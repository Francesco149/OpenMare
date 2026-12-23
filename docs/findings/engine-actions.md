# Operations: how the game changes its world

The operation queue of `Patrician3.exe` (GOG release): every change a player makes, and the world clock, passes through it.
Established from the disassembly; the trade operations were also checked live against retail.

## The record

An operation (`op_t`, `kb/types.h`) is 0x14 bytes: `u32 code` and 16 bytes of payload. `op_code_t` names the codes and there is
one payload struct per code (`op_<name>_t`). Read them there; this page gives the mechanism.

## Submit and execute

| function | what |
|---|---|
| `op_submit@0x54aa70(g_session, &op)` | `thiscall` on `g_session` (0x6df2f0). Copies the record into the submit block at +0x48 (`op_block_append@0x543f10`). In a network game (`flags & 0xc`) it first waits for the drain |
| `session_drain_ops@0x546870` | moves the submitted block into the drain block at +0x474 and executes it. Called from the game loop and from modal screens |
| `op_dispatch@0x535760(&op)` | `thiscall` with the record in ecx: the switch over codes 0x00..0xc0 |

A block (`op_block_t`) holds 52 operations and chains overflow blocks of 0x424 bytes. Codes from 0xc1 up belong to the session
and are executed by the drain itself: start, save, lobby, speed, chat, sync check, and 0xc4 `OP_WORLD_ADVANCE`
(`worldtick_advance@0x530e80`). Codes without a case (0x14, 0x73, 0x9c..0x9e, 0xa1, 0xb9..0xbc, 0xbe) do nothing.

## Code ranges

| codes | what |
|---|---|
| 0x00..0x13 | ships: move, sell, buy, repair, crew, captain, transfers, path, upgrade, attack |
| 0x15..0x20 | convoys and expeditions: form, disband, leave, join, sell, buy, transfer, move, repair, depart |
| 0x21..0x28 | building, walls, demolish, building goods |
| 0x29..0x57 | loans, ship orders, church, auctions, council, missions, tavern, bribes, town armoury |
| 0x58..0x67 | offices: sell, buy, business load, manager, agreements, feast |
| 0x68..0x6d | automatic trade routes |
| 0x6e..0x90 | letters, missions, scheduler records, diet, pirates, prince, town requests, siege |
| 0x91..0xa0 | battles |
| 0xa2..0xc0 | lobby, new game and world set-up, sync |

Notes where the code says more than the name:
- **0x15 forms a convoy** (`convoy_form@0x509b90(g_ships, ship, mode, arg, town)`), it is not a "sail to town" order. The ship
  must pass `ship_is_ready@0x519c40`: crew (+0x40) at least 20; a captain (+0x42 below ships+0xf2); weapon strength (+0x120)
  at least 67; not flying the pirate flag (+0x15c); and, outside a convoy, at least half its hit points.
- **0x18** joins a ship to a convoy (`convoy_attach_ship@0x509d10`). **0x0c** (`0x508660`) puts a ship into the yard's queue
  with a number of upgrade levels (ship status 7), taking the material from the town, the owner's office and his ships there.
- **0x27** adds building material to a town: the low byte of the first word is the town, its sign bit adds 100,000 of good 17,
  and the three other words add to goods 19, 11 and 12.
- **0x80** looks up scheduler record 0x80 (its own code) instead of the record in the payload: a retail bug, so in a network
  game every trial's dice stay at 0xffff (quirk #133).

## Trade

| codes | holder | handler |
|---|---|---|
| 0x01 sell / 0x02 buy | ship | `op_ship_sell_goods@0x537340`, `op_ship_buy_goods@0x537450` |
| 0x19 / 0x1a | convoy | `op_convoy_trade@0x539300` (second argument 1 = sell) |
| 0x58 / 0x59 | office | `op_office_sell_goods@0x53d2b0`, `op_office_buy_goods@0x53d3c0` |

Payload: `i32 amount; u16 good, holder (ship, convoy or merchant of the office), merchant, town`. The merchant word is read by the
convoy handler only; a convoy trade needs the convoy to lie in that town (convoy +0x1c).

- The office is `office_find@0x5308a0(g_game_world, merchant, town, 0)`: the town's chain from town +0x784, linked by
  office +0x2ca. An office buy prices with the operation's town and takes the stock from the office's town (office +0x2c6), so
  the two must be equal.
- Prices: `price_sell@0x52e1d0` and `price_buy@0x52e430`, `thiscall` on `g_prices` (0x6de3d8) with `(good, town, amount)`.
- A ship or office buy beyond the merchant's money is cut by `price_buy_affordable@0x52f3e0`. A convoy buy has its own 32-bit
  shrink loop, which can overflow ([engine-quirks.md](engine-quirks.md) #83).

## Records used above

`g_game_world` (0x6de4a0): towns at +0x68 (stride 0x9f8), offices +0x74 (0x44c), merchants +0x78 (0x650, gold at +0), tick +0x14
(256 a day). The local player's merchant index is the byte at 0x6dfc14, set at session start to the merchant whose u16 at +8 is
0 (the others are AI). `g_ships` (0x6dd7a0): ships at +4 (stride 0x180), convoys at +8 (0x3c).

See also [trade-window.md](trade-window.md) (which clicks submit which operation) and
[ships-convoys.md](ships-convoys.md).
