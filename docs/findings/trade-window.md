# The trade window and the trade transaction

How the "Trading goods" window (`CTradeParchment`) opens, the keys that reach it, the operations it sends, their handlers, the price
formula and the books kept on each trade. `Patrician3.exe`; from disassembly and pseudocode. See also `../reference/game-guide.md` (the player's view) and `ships-convoys.md`.

## Keys in the game

Two mechanisms work side by side.

1. **Messages.** `WM_KEYDOWN` goes through the MFC map entry `0x670fb0` to `0x4c0be0`: `keystate[vk] |= 3`, then
   `ui_screen_list_on_key_down@0x4b92e0` (`g_screen_list`, `0x6da5f0`) calls the active screen's `vtable+0x1c`. Key up (`0x4c0ba0`)
   clears bit1; `ui_screen_list_on_key_up@0x4b9300` only restarts the tooltip delay.
2. **Polling.** Views read the keystate table themselves every frame.

The keystate table `0x6dcbc0` has one byte per virtual-key code, mouse buttons included: bit0 = pressed (consumed by the reader), bit1 =
held. Readers consume bit0 with the idiom `b = (b >> 1 & 0x7e) | (b & 0xfe)`.

The game screen (`CGameScreen`, vtable `0x66c8a0`, `ui_game_screen_on_key_down@0x4247a0`) first offers the key to its focused child,
then handles Esc, Ctrl+digit (ship groups), Enter, Tab, Pause and numpad +/-. **Space is not among them**: the town view's per-frame
update (`town_view_tick@0x58b7f0`, at `0x58cc18`) polls `keystate[0x20]`, and if no parchment is open
(`ui_parchment_any_open@0x462310`) and the view's town (`+0xc324`) is valid, calls `town_view_open_trade@0x59ae40`.

## Opening

`town_view_open_trade` (also command 0x16 of `town_view_command@0x594dd0`, the dock-crane click):

| selection | result |
|---|---|
| nothing | with an office in the town (`office_find@0x5308a0`) open type 2, else an error parchment ("In order to trade, you must ...") |
| own ship, in this town, status < 4 | `ui_menu_ship_open_trade@0x492430`: type 1 (ship), or 4 for a convoy |
| anything else | with an office, open type 2; else an error parchment |

`ui_menu_ship_open_trade` also serves the ship side menu.

`ui_trade_window_open@0x4a9690(.., type, partner, town)` stores type, partner and town at `+0xf0/+0xf4/+0xf8`:

| type | partner | counterpart | ship/convoy must have status < 4 |
|---|---|---|---|
| 0 | ship | own office (transfer) | yes |
| 1 | ship | town market | yes |
| 2 | office (merchant) | town market | |
| 3 | convoy | own office (transfer) | yes |
| 4 | convoy | town market | yes |
| 5 | ship, seen from the office (hand weapons, ship weapons, cutlasses) | own office | |

Storage comes from `office+0x2ec` (loads, x2000 units); a ship's from `ship+0x10`.

## The window class

A singleton at `g_ui_trade_window` `0x6d9584` (0x8c0 bytes), created with the other windows by `ui_game_screen_create_windows@0x424d50`
and only shown on demand. Layout from `./scripts/parchment.ini`. vtable `0x66fea0`:

| slot | function |
|---|---|
| `+0x9c` draw | `ui_trade_window_draw@0x4a7390` |
| `+0xf4` per frame | `ui_trade_window_tick@0x4a81b0` |
| `+0x118` close | `ui_trade_window_close@0x4a9ed0` (`+0x120` of parchments is show) |

Input is `ui_trade_window_handle_input@0x4a8cf0`, called from the tick: keys 1..4 choose the quantity button (1, 5, 50, Max;
`+0x520`), and each good row's buy (`+0xe8`) and sell (`+0xec`) buttons are polled with `ui_viper_button_poll@0x4c78b0`. Per-good Max
values: buy `+0x524`, sell `+0x588`. The tick prices every row with the two price functions (`price_buy@0x52e430`, sell
`price_sell@0x52e1d0`) for the chosen quantity, so the window shows exactly what a click costs.

## The transaction path

A click changes nothing locally. The window builds a 0x14-byte operation and submits it to the queue at `0x6df2f0`.

| offset | field (market trade) |
|---|---|
| `+0x00` | opcode |
| `+0x04` | amount (i32, internal units) |
| `+0x08` | u16 good (< 0x18) |
| `+0x0a` | u16 partner: ship, convoy or office merchant |
| `+0x0c` | u16 acting merchant (convoy operations) |
| `+0x0e` | u16 town |
| `+0x10` | opcode-specific |

`op_submit@0x54aa70` appends to a block list (`op_block_append@0x543f10`: 0x34 records per block, count `+0x0e`, records `+0x10`,
next `+0x420`); in a network game it also synchronises. Once per world step `session_drain_ops@0x546870` swaps buffers
(`op_block_advance@0x544040`) and hands every opcode below 0xc1 to `op_dispatch@0x535760` (jump table `0x537030`); 0xc1..0xd4 are session
control, among them the world tick 0xc4 (`game-world-tick.md`). Handlers validate for themselves.

**Units.** 1 barrel = 200 units, 1 load = 10 barrels = 2000 units. `k_good_in_barrels@0x672c14[good]` is nonzero for barrel goods.

### The op-builder

Partner type decides the block of `ui_trade_window_handle_input` and the operation family:

| block | types | operations |
|---|---|---|
| `0x4a9427` | 1, 2, 4 | market trade: 1/2 ship, 0x19/0x1a convoy, 0x58/0x59 office (sell / buy) |
| `0x4a91e1` | 0, 3 | transfer with own office: 8 (ship), 0x1b (convoy) |
| `0x4a8f04` | 5 | 8 for the four supply goods, 9 for weapons and cutlasses |

**Market trade.** Quantity (1, 5, 50 or the row's Max) is clamped to Max. A buy of a load good is multiplied by 10 to barrels, clamped for
ships and convoys to the free hold (`+0x738 / 200 - +0x5e8` barrels), then x200 and rounded down to whole loads. A sell is x200 or x2000.
Amount 0 submits nothing.

**Transfer (types 0, 3).** The columns mean directions: the buy column withdraws office to ship (direction 1), capped by the *sell* Max
array and the free hold (`+0x734 / 200 - +0x584`); the sell column deposits ship to office (direction 0), capped by the *buy* Max array.
Units as for a buy. An overloaded ship gives a negative free hold and so a negative amount; the handler takes the absolute value.

**Office view of a ship (type 5).** Rows 0..3 are goods `0x69854c` = {20, 21, 22, 23} (hand weapons), moved with opcode 8 in units of
quantity x 10, with the same columns and caps. Rows 4..10 are opcode 9 with type `row - 5`: -1 (cutlasses) and the six ship weapons
0..5. Buy installs, sell removes. The Max counts are per-row widgets.

### Two op families

The second family lays out the same record differently (quirks #84, #85):

| opcode | handler | `+0x04` | `+0x08` | `+0x0a` | `+0x0c` | `+0x0e` |
|---|---|---|---|---|---|---|
| 8, 0x1b | `op_ship_transfer_goods@0x538100`, `op_convoy_transfer_goods@0x5396b0` | amount | partner (ship / convoy) | good | owner (0x1b) | direction |
| 9 | `op_ship_transfer_weapons@0x538210` | weapon type 0..5; unsigned >= 6 means cutlasses | town (low byte), bit 31 = remove | | `+0x0c` dword ship | `+0x10` count |

**Goods transfer** (no money, no price): office to ship clamps to free hold and office stock and stows with the office's average price
(`ship_stow_cargo@0x5180c0`); ship to office clamps to the cargo (`office_stow_cargo@0x4ff6f0`, the ship's average). The convoy variant
walks the owner's members in list order: a deposit takes each whole hold until the amount is met, a withdrawal fills each member to whole
barrels or loads.

**Weapons** (quirk #86): the ship must be in port in that town and an office found. Office stock is `office+0x124[6]` in weight units
(count = stock / weight), cutlasses `office+0x2bc`. Mounts and weights: `ships-convoys.md`. The leader of a convoy cannot have weapons
removed unless all the convoy's ships have one owner.

## The market handlers

Ship sell (`op_ship_sell_goods@0x537340`): clamp to cargo (`ship+0x54`), remove it, reweigh (`ship_reweigh@0x5182b0`), mark dirty
(`ship_mark_dirty@0x517770`), credit `price_sell`, book the sale, raise town stock.

Ship buy (`op_ship_buy_goods@0x537450`):

1. The ship must be in the op's town.
2. A merchant owner with that town's bit in `merchant+0x608` (towns where he may not trade) is refused; same for selling.
3. Clamp to free hold and to town stock; round down to whole barrels or loads.
4. Price it. If it exceeds the money, `price_buy_affordable@0x52f3e0` finds the largest amount that fits (64-bit, quirk #82).
5. Pay, `ship_add_cargo@0x517fe0` (running average price), reweigh, lower town stock, book the purchase.

Convoy (`op_convoy_trade@0x539300`) distributes over the owner's ships in member order. Selling empties members one by one, then prices
the total once. Buying limits to free hold and town stock, then prices each member's share separately, with its own 32-bit affordability
shrink (quirk #83).

Office (`op_office_sell_goods@0x53d2b0`, `op_office_buy_goods@0x53d3c0`): stock `office+0x04 + 4*good`, average `office+0x3b8`
(`office_add_cargo@0x5007a0`), owner `+0x2c4`, town `+0x2c6`. A buy has no capacity check (the window does that) and no banned-town check.
A sale for a non-merchant owner moves the goods and pays nothing.

The merchant array is `*(g_game_world+0x78)`, stride 0x650, money at `+0` (`merchant_at@0x5303c0`). Towns are `0x6de508`, stride 0x9f8,
count `0x6de4b0`.

### Town fields used

| offset | meaning |
|---|---|
| `+0x004 + 4*good` | stock in units |
| `+0x2c8` | state flags (`TOWN_F_*`) |
| `+0x2d4`, `+0x2d8`, `+0x2dc`, `+0x2e0` | all citizens, rich, wealthy, poor |
| `+0x4f0 + 16*good` | four rising stock thresholds of the price curve |
| `+0x6f0` | specialty good (bought at x1.15) |
| `+0x6f1` | mayor (merchant index) |
| `+0x76c` | which buildings exist; bit 0x100 = the town trades |

## Price functions

Both are `__thiscall` on the price object `0x6de3d8` (`g_prices`) with `(good, town, amount)`, and return 0 unless the town has
`+0x76c & 0x100`. The price is the base price times the area under a piecewise-linear multiplier curve over the stock range the trade
moves through, truncated to int:

```
gold = ftol(base_price[good] * integral of M(stock) d stock)
```

`base_price` = `k_good_base_price@0x673a18`. Corners are the four thresholds T0..T3:

| stock | 0 | T0 | T1 | T2 | T3 and above |
|---|---|---|---|---|---|
| sell | scarcity | 1.4 | 1.0 | 0.7 | 0.5 |
| buy | 4.0 | 1.5 | 1.0 | 0.8 | 0.6 |

Constants at `0x673a08` and `0x6739e8`. The sell curve's value at stock 0 is `g_prices+0x64`, set by difficulty: 2.2, 2.0 or 1.8
(quirk #79; `price_init_tables@0x52e060` fills the constants and the reciprocal base prices at `+0` and `+0x68`).

- **Sell** (`price_sell@0x52e1d0`): stock rises from `max(0, stock)`.
- **Buy** (`price_buy@0x52e430`): returns 0 if stock is below 1 barrel / 1 load. Stock falls; anything bought beyond the stock costs a flat
  4.0; the specialty good costs x1.15 (quirk #80).

The same two functions serve the window, the handlers, the merchant AI, automatic routes and world generation.

### Goods

| id | good | base price | unit | id | good | base price | unit |
|---:|---|---:|---|---:|---|---:|---|
| 0 | grain | 0.0550 | load | 10 | whale oil | 0.4125 | barrel |
| 1 | meat | 0.4786 | load | 11 | timber | 0.0275 | load |
| 2 | fish | 0.2201 | load | 12 | iron goods | 1.2780 | barrel |
| 3 | beer | 0.1740 | barrel | 13 | leather | 1.1200 | barrel |
| 4 | salt | 0.1425 | barrel | 14 | wool | 0.4400 | load |
| 5 | honey | 0.5500 | barrel | 15 | pitch | 0.2780 | barrel |
| 6 | spices | 1.4000 | barrel | 16 | pig iron | 0.4400 | load |
| 7 | wine | 1.1000 | barrel | 17 | hemp | 0.2200 | load |
| 8 | cloth | 1.0340 | barrel | 18 | pottery | 0.8550 | barrel |
| 9 | skins | 3.3825 | barrel | 19 | bricks | 0.0399 | load |

The window lists goods in id order (`0x698538`).

## The town-side bookkeeping

Every market trade calls `merchant_book_sale@0x4f8690` or `merchant_book_purchase@0x4f8840` on the merchant, with
`(town, good, money, amount, flag)`. A sale is booked before town stock rises. A ship or office purchase is booked after the
stock falls, a convoy's before (`0x539649` against `0x539667`), so a convoy is judged by the fuller stock (quirk #88).

1. Turnover: `money` is added, saturating at `INT32_MAX`, to `+0x49c` (sales) or `+0x4a0` (purchases); with `flag != 0` to
   `+0x4b0` / `+0x4b4` (trade by administrators, routes and expeditions).
2. Reputation: the float at `merchant + 0x124 + 12*town` rises on a sale and falls on a purchase (goods below 20 only):

```
thr  = town threshold T1 of the good            (halved for a purchase)
diff = thr - stock; nothing if <= 0
frac = min(amount, diff) / thr / citizens * merchant[+0x464]
if (flags & 0x1000 /* famine */) and good <= (sale: 0, purchase: 2): frac *= 2
if (flags & 0x8a18 /* plague, siege, blockade, pirates, fire */):     frac *= 1.5
change = (rich * W[good][0] + wealthy * W[good][1] + poor * W[good][2]) * frac
```

`W` is a 20 x 3 float table at `0x672e10`.
