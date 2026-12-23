# Finding: The trade window (CTradeParchment) + the in-game input dispatch

> Last revised: 2026-07-10 (pm117 — the trade TRANSACTION is now LIVE-VALIDATED:
> the `submit_op`-based `trade` wrapper (findings/engine-actions.md) submitted
> office buy/sell trades to the live engine and their `(Δgold, Δtown_stock,
> Δoffice_stock)` matched `src/trade_op.c` byte-for-byte, 5/5 — incl. a
> threshold-crossing price integral and the affordability inverse-solver. The
> six handlers' op-record layout was re-confirmed by decompile (ship is
> `partner@+0xa`, town `@+0xe` — correcting the "op.ship = op[+0xe]" note in
> §"Op-2 handler" below). Prior:
> 2026-07-03 (pm106 — the TOWN-SIDE BOOKKEEPING ported, closing
> the trade transaction's last two seams: `src/trade_book.{c,h}` =
> `merchant_book_sale@0x4f8690` (sale) + `merchant_book_purchase@0x4f8840` (purchase), the accumulators EVERY
> trade Op runs after goods+gold move — a saturating merchant "turnover" total
> plus a per-(merchant,town) FAVOUR float (a sale RAISES it, a purchase LOWERS
> it), weighted by three town demand fields + a 20×3 per-good weight table
> `0x672e10` and a headroom fraction. Wired through trade_op.c's now-owner-
> carrying `record_sale`/`record_purchase` callbacks (all six ops book flag 0);
> host-tested (trade_book 40, full suite green). Quirk #88. See §"The town-side
> bookkeeping". Prior:
> pm105 — block A of `ui_trade_window_handle_input@0x4a8cf0` ported, COMPLETING
> the parchment's op-derivation for all three blocks. Block A (partner type 5,
> the office/OUTFIT view for one ship) has two builders in `src/trade_window.c`:
> `trade_window_build_office_goods_op` (opcode 8 — a 4-good PROVISION transfer;
> the goods are a fixed table `0x69854c` = {0x14,0x15,0x16,0x17} = ids 20..23,
> the non-trade supply slots, moved in a flat ×10 unit) and
> `trade_window_build_outfit_op` (opcode 9 — the fittings/aux transfer; fitting
> type = `ebp-5`, so the first row is the AUX row at type −1, install=buy col /
> remove=sell col with dir in the town field's bit 31). Block A also DISPROVED
> pm102's premise that supply goods 20..23 are never window-built, so
> `warehouse.c`'s good gate is restored to retail's `< 0x18` (+ `wh_unit`'s ×10
> supply branch) — the provision transfer now round-trips. Host-tested
> (trade_window 125). Quirk #87. See §"The op-builder". Prior:
> pm104 — the WAREHOUSE-transfer OP-BUILDER ported:
> `src/trade_window.c trade_window_build_transfer_op` = block B of
> `ui_trade_window_handle_input@0x4a8cf0`, the ship(0)/convoy(3) warehouse mode → the moneyless goods
> transfer op (opcode 8 ship / 0x1b convoy). Turns a resolved (good, column)
> click into the exact op `warehouse.c` consumes: `(type==0)?8:0x1b` opcode, two
> directions (WITHDRAW office→ship dir 1 + free-hold clamp reading sell_max;
> DEPOSIT ship→office dir 0 reading buy_max, no clamp), shared ×200/×2000 unit
> math, field packing partner@8/good@0xa/owner@0xc/dir@0xe. Host-tested by
> round-tripping build→submit→drain→dispatch→`warehouse_transfer_ship` (NO gold
> moves). Block A (office mode 5 — the ×10-unit goods loop + the opcode-9
> fittings loop) stays a seam (its units + shared-index fittings loop need the
> Tick's field layout). See §"The op-builder". Prior:
> pm103 — the ship OUTFITTING transfer ported:
> `src/outfitting.{c,h}` = the warehouse family's THIRD op (opcode 9,
> `op_ship_transfer_weapons@0x538210`), installing/removing FITTINGS + AUXILIARY units against the
> office's fitting inventory — a fourth `op_make_outfit` record layout,
> `op_dispatch` routes `OP_XFER_FIT`; host-tested; quirk #86. The second op
> family (quirk #84) is now COMPLETE (8 + 9 + 0x1b all ported). Prior:
> pm102 — the WAREHOUSE GOODS transfer ported:
> `src/warehouse.{c,h}` = the second op family's opcodes 8 (ship↔office) + 0x1b
> (convoy↔office), the moneyless in-Kontor cargo move; `op_dispatch` routes both
> with the re-purposed field layout; host-tested. Same session: opcode 9 decoded
> and found to be the ship OUTFITTING transfer, NOT a goods/convoy variant —
> quirk #85 (corrects pm101). See §"Two op families". Prior:
> pm101 — the OP-BUILDER ported: `src/trade_window.{c,h}`
> = block C of `ui_trade_window_handle_input@0x4a8cf0`, the primary buy/sell click → the exact synced
> op the window submits (opcode select + qty→units + packing), host-tested by
> round-tripping through `op_dispatch`. Same session: `op_dispatch`'s six
> opcodes VERIFIED against the dispatcher jump table `0x537030`, and the
> parchment's SECOND op family discovered — see §"Two op families". Quirk #84.
> pm100 — the OP-QUEUE transport ported:
> `src/op_queue.{c,h}` (submit `op_submit@0x54aa70`/`op_block_append@0x543f10` + the trade
> slice of dispatch `op_dispatch@0x535760`) carries the six trade ops from submit to
> the ported handlers; the whole window→submit→dispatch→transaction path is
> now reachable in the drop-in. pm99 — the CONVOY + OFFICE trade variants
> ported, completing the trade-transaction family in `src/trade_op.{c,h}`;
> quirk #83.
> pm98 — the ship buy/sell TRANSACTION ported + the cargo/load &
> affordability-solver slices; pm97 — price model FULLY RESOLVED + ported
> `src/economy.c`; initial: gameplay-trace campaign inc-1 RE).
> Binary: `Patrician3.exe`. Method: authored-segtrace replay
> (`traces/trade_loop.seg.jsonl`, Space @ INGAME+200) + `--call-trace` /
> `--text-trace` around the keypress frame (539) + static reads.
> Companion: `gameplay-trading-loop.md` (what the player does),
> `ships-convoys.md` (the SHIPS array the window reads),
> `ingame-sim-objects.md` (CLightningView, the town scrollmap view).

## Headline

Pressing **Space** in the town view opens the **"Trading goods"** window —
verified live: the retail replay opens it deterministically at the injected
frame (`runs/tradeloop-inc1{,-b}`, 2/2). The window is **`CTradeParchment`**
(Ascaron's own class name, in-binary), a pre-allocated singleton created at
game-window-factory time, *shown* (not constructed) on demand. The full
open path, the window's class map, and two new runtime data-model anchors
(the town array; the office lookup) are below.

## In-game input dispatch — how keys actually flow (M3-critical)

Two *coexisting* mechanisms; both matter for the port:

1. **Message-map edge**: `WM_KEYDOWN` → MFC map entry `0x670fb0` →
   `0x4c0be0`: `keystate[vk] |= 3`, `0x6dd598 = 1`, then
   `ui_screen_list_on_key_down@0x4b92e0(scene_ctx 0x6da5f0)` → ACTIVE screen subobj
   `vtable[+0x1c]` = OnKeyDown. (`WM_KEYUP` → `0x4c0ba0`:
   `keystate[vk] &= ~2`, `ui_screen_list_on_key_up@0x4b9300` → `vtable[+0x20]`.)
   - **The keystate table `0x6dcbc0`** is indexed by VK code, one byte
     each: **bit0 = pressed-edge** (consumed by pollers), **bit1 =
     currently-down** (cleared on keyup). The mouse buttons live in the
     same table (`+1`/`+2` = VK_LBUTTON/RBUTTON — the "button bits"
     `0x6dcbc1/2` documented in input-trace.md are keystate entries).
   - Pollers consume the edge with the idiom
     `b = (b>>1 & 0x7e) | (b & 0xfe)` — keeps bit1, clears bit0 (and
     shifts down-state into nothing harmful). Grep-signature:
     `>> 1 & 0x7e`.
2. **Per-frame keystate polls**: subsystems read `keystate[vk]` edges in
   their own ticks, *independent* of OnKeyDown. **Space is one of
   these** — CGameScreen::OnKeyDown does NOT handle 0x20.

### CGameScreen (the INGAME screen)

- Name string `CGameScreen` @ `0x69638c`; ctor `ui_game_screen_ctor@0x422fc0`; vtable
  **`0x66c8a0`**; OnKeyDown = `vtable[+0x1c]` = **`ui_game_screen_on_key_down@0x4247a0`** (1364 B,
  Ghidra-gap; r2 it). First forwards to the focused child
  (`ui_screen_on_key_down@0x4b6b80`: child array `+0x94` stride 0x10, focused idx `+0xc4`,
  child vtable `+0xc4` accepts-gate / `+0x1c` OnKeyDown — same container
  protocol as the mouse path), then switches: ESC (options/close),
  Ctrl+digits (ship groups, via `ui_menu_ship_get_selection@0x4885a0` selection → `merchant_set_ship_group@0x4f5500`),
  Enter (0xd), Tab (0x09), Pause (0x13), NumPad +/- (0x6b/0x6d).
- The INGAME scene ctx stays ACTIVE (`0x6da5f0` dispatches into
  CGameScreen); the pm-era screen-input probe's silence at INGAME was a
  de-dup/gate artifact, not an inactive scene list.

### The Space poll (town view)

Inside **CLightningView's** per-frame tick — the town scrollmap view,
singleton `g_town_view@0x6e51ac` (see ingame-sim-objects.md), tick =
vtable `0x677998` slot **`+0xf4`** = gap-fn **`0x58b7f0`** (~5.2 KB,
0x58b7f0..0x58cc8x; Ghidra-undefined). At `0x58cc18`:

```
al = keystate[0x20]            ; 0x6dcbe0
consume edge (>>1&0x7e idiom)
if (was pressed
    && !ui_parchment_any_open@0x462310()         ; == (g_parchments_tail@0x6cc3bc != 0) — "a modal parchment is open"
    && this->town (+0xc324) < town_count [0x6de4b0])
        town_view_open_trade@0x59ae40(this)     ; open trade for current town
```

### `town_view_open_trade@0x59ae40` — "open trade here" (the manual's §8.1.4 logic, verbatim)

```
sel_kind = ui_menu_ship_get_selection@0x4885a0(&sel, 0, 0)        ; current selection: 0=none, 1=ship, …
town     = this->+0xc324
if sel_kind == 0:
    office = office_find@0x5308a0(player=0x6dfc14, town, 0)
    if office:  CTradeParchment::Open(2, player, town)      ; office↔town — OUR CAPTURE
    else:       error parchment "In order to trade, you must…" (PTR @ 0x6a1280,
                shown via ui_town_info_open_for@0x5b7390)
elif sel_kind == 1 (ship):
    if ship+0x134 < 4:  CTradeParchment::Open(0/1, ship, town)   ; ship in port
```

Other openers of the same window:
- **`ui_menu_ship_open_trade@0x492430`** (side-menu family; `this+0x94==3` mode gate): opens
  type **1** (ship) or **4** (convoy from `this+0x5228`), after checking
  `town_array[town].+0x76c != 0` — else the no-trade error. First hard
  sighting of the **town array**: base **`0x6de508`**, stride
  **`0x9f8`**, count **`[0x6de4b0]`** (= GAME_WORLD+0x10 area, next to the
  worldtick block).
- **`CSideMenu_Ship::+0x120` = `ui_menu_ship_roll_close@0x488460`** (vtable `0x66f358`, ctor
  `0x486d20`, name `CSideMenu_Ship` @ `0x6b9e64`): sets mode
  `ui_game_screen_open_ship_trade@0x42d6d0(10)`, hides `g_ui_convoy_create@0x6cba98`'s window if visible, updates a
  selection field, then **toggles the parchment via
  `CTradeParchment::vtable[+0x118]` (`ui_trade_window_close@0x4a9ed0`)** — the show/toggle
  slot.
- Click path: the town-view **command dispatcher `town_view_command@0x594dd0`(cmd, pos…)**
  — a switch over UI command ids; **case `0x16` → `town_view_open_trade@0x59ae40`** (the
  dock-crane click resolves to command 0x16 through the hit-test callers
  at `0x587da7`/`0x58d241`, gap fns using scroll offsets
  `this+0xc650/+0xc654`). Case 0x15 = another player action
  (`ui_ship_list_open@0x475e40`), cases 9/0xb toggle `g_ui_menu_bath@0x6e54c8`/`g_ui_arsenal@0x6e552c`
  windows, case 10/0x37 = error path `ui_town_info_open_for@0x5b7390`.

## CTradeParchment — class map

| item | value |
|------|-------|
| class name | `CTradeParchment` @ `0x6bae94` (base-ctor arg) |
| singleton | **`g_ui_trade_window@0x6d9584`**, `new`(0x8c0) in the **window factory `ui_game_screen_create_windows@0x424d50`** (creates ~dozens of UI singletons w/ sizes: `g_ui_dialog_parchment@0x6cbb10`(0x5d8, `ui_dialog_parchment_ctor@0x41cdc0`), `g_ui_nav_map@0x6cbdd8` class37, `g_ui_convoy_create@0x6cba98`(0x1728, `ui_convoy_create_ctor@0x40bd20`), …) |
| ctors | `ui_trade_window_ctor@0x4a6790` (default) / `ui_trade_window_ctor_2@0x4a6890` (name param); base `ui_dialog_bg_ctor_2@0x41c360`; three member-array inits `0x639e9c(+0xfc, 0xe8, 4, …)` = the four qty-button widgets, `(+0x4a0, 0x20, 4)`, `(+0x724, 4, 3)` |
| vtable | **`0x66fea0`** |
| `+0x9c` **Draw** | `ui_trade_window_draw@0x4a7390` (3604 B) — title/columns/rows via `sgl_DrawText` thunk `0x4bb3e0` (text-trace-proven: title `0x4a75a0/ca`, headers `0x4a76a4..0x4a78b5`, good name `0x4a7a0a`, stock qty `0x4a7a6c`) |
| `+0xf4` **Tick** | gap-fn `0x4a81b0` (2034 B; called per-frame from the screen walk, ret `0x4b6ebd`) → key handler + blink timers |
| `+0x118` **Toggle/Show** | `ui_trade_window_close@0x4a9ed0` |
| Open | **`ui_trade_window_open@0x4a9690`(partner_type, partner_idx, town_idx)** (2108 B; spans the r2-confusing 0x4a99b0/0x4a9e90 "fragments") |
| key handler | `ui_trade_window_handle_input@0x4a8cf0` (2457 B, called from Tick): consumes **'1','2','3','4'** keystate edges (`local = 0x34333231` ASCII) to select the 4 qty buttons (member array `+0xfc`, stride 0xe8); more keys via `0x698538` table when partner is ship/convoy |
| layout | loaded from **`./scripts/parchment.ini`** via `vtable[+8]` at factory time (`ui_game_screen_create_windows@0x424d50` / `0x425eee`) |

Partner encoding (`+0xf0/+0xf4/+0xf8` = dwords `[0x3c]/[0x3d]/[0x3e]`):

| type | partner | notes |
|------|---------|-------|
| 0, 1 | ship `0x6dd7a4[idx]` (stride 0x180) | refuses to open when `ship+0x134 > 3` (must be in port); type 0 reads `ship+0x10` (gold/avg?) into `+0x734` |
| 3, 4 | convoy `0x6dd7a8[idx]` (stride 0x3c) → lead ship | same in-port check via lead ship |
| 2, 5 | office (merchant, town) | capacity `+0x738` = `office+0x2ec (u16) * 2000`; office record via **`office_find@0x5308a0(merchant, town, 0)`** — the merchant×town office lookup, a missing-data-model anchor |

## The transaction path — buy/sell are synced Operations (inc-2 head start)

The buy/sell click (per-good price-button rows, widget arrays at
`in_ECX[0xe8]` buy / `[0xec]` sell, checked via the repeat-click helper
`ui_viper_button_poll@0x4c78b0`) does NOT mutate state locally. `ui_trade_window_handle_input@0x4a8cf0` builds the
op record (0x14 bytes — layout in §"The op-queue transport"; NOT the 16-byte
payload the pm96 guess named) and submits via **`op_submit@0x54aa70`** (the
op-queue submit; ops `<0xc1` land in the pm94b dispatcher **`op_dispatch@0x535760`**).
This build step — block C, the primary buy/sell — is now PORTED
(`src/trade_window.{c,h}`, pm101; see §"The op-builder — PORTED"). The six
opcodes it emits and their dispatcher handlers:

| opcode | meaning | handler |
|--------|---------|---------|
| 1 | ship sells to town | `op_ship_sell_goods@0x537340` |
| 2 | ship buys from town | `op_ship_buy_goods@0x537450` |
| 0x19 / 0x1a | convoy sell / buy | `op_convoy_trade@0x539300(1/0)` |
| 0x58 / 0x59 | office sell / buy | `op_office_sell_goods@0x53d2b0` / `op_office_buy_goods@0x53d3c0` |

Amounts are in the **internal stock unit = barrel/200**: qty × 200 for
barrel-goods (`k_good_in_barrels@0x672c14[good] != 0`), qty × 2000 for load-goods
(1 load = 10 barrels ✓). Qty-per-click from the selected button
(`in_ECX[0x148]`: 0→1, 1→5, 2→0x32, 3→Max=clamped to stock). Because amounts
are always a whole barrel/load multiple, the convoy distribution never
strands a sub-unit remainder in a member (which `ship_reweigh`'s whole-unit
floor would silently discard — a testing caveat, not a play-reachable one).

### The op-queue transport — PORTED (`src/op_queue.{c,h}`, pm100)

The record the window submits is **0x14 bytes / 5 dwords** (not 16 — the
insert copies `0x14`; `session_drain_ops@0x546870` walks it at `in_ECX + i*5`), packed at
fixed offsets the handlers read straight off ECX:

| off | field | read as |
|-----|-------|---------|
| `+0x00` dword | opcode | `*in_ECX` (switch selector) |
| `+0x04` dword | amount | `*(int*)(in_ECX+4)` |
| `+0x08` u16 | good | `*(u16*)(in_ECX+8)` (`< 0x18`) |
| `+0x0a` u16 | partner | `*(u16*)(in_ECX+0xa)` — ship / convoy / office-merchant id |
| `+0x0c` u16 | owner | `*(u16*)(in_ECX+0xc)` — acting merchant (convoy ops) |
| `+0x0e` u16 | town | `*(u16*)(in_ECX+0xe)` (`< town_count`) |
| `+0x10` dword | aux | opcode-specific (unused by the trade family) |

**Submit** (`op_submit@0x54aa70`): a thin MP-lockstep wrapper — `container[0] & 0xc`
("networked game") spins on a sync flag, but single-player is a **lock-free
append** into the queue sub-object at `container+0x48` via the real insert
`op_block_append@0x543f10` (a block list: `0x34` records/block, count at `+0xe`, records
at `+0x10`, next block at `+0x420`). Submit is the universal "do a synced
action" API — ~170 call sites (the trade window's `ui_trade_window_handle_input@0x4a8cf0` among them).

**Drain** (`session_drain_ops@0x546870`, the Operations manager, once per world step):
swaps the submit buffer to a drain buffer (`op_block_advance@0x544040`) and walks it — for
each record, **opcode `< 0xc1` → `op_dispatch@0x535760`** (the gameplay-action
dispatcher, a 0x0..0xc0 switch); opcodes `0xc1..0xd4` are **engine/network
control** handled inline by the manager, NOT the dispatcher (the world **tick
is opcode 0xc4** → `game_world_advance@0x530e80`; see game-world-tick.md). `op_dispatch@0x535760`
routes the six trade cases straight to their handlers with no pre-check (the
handlers self-validate); ~40 other cases are ship/convoy/town/office
notifications left as seams.

Ported into **`src/op_queue.{c,h}`** (73 host checks): the `op_t` record +
typed accessors (the window↔handler ABI), a FIFO transport (`opq_submit` /
`opq_drain`, drain snapshots the count so a handler's re-entrant submit
defers to the next drain — the retail submit/drain-buffer split), and
`op_dispatch` wiring the six trade opcodes into `trade_op.c` (office ops
resolve their record through the new `trade_world_t.resolve_office` seam =
`office_find@0x5308a0`; every other opcode no-ops, `op_is_ported` reports coverage).
The whole **window→submit→dispatch→transaction** path is now reachable in the
drop-in; what remains upstream is only the window's own submit call site and
the real runtime records the views read (below).

### The op-builder — PORTED (`src/trade_window.{c,h}`, pm101)

`ui_trade_window_handle_input@0x4a8cf0` (the parchment key/click handler, per-frame from the Tick)
turns a resolved buy/sell click into the op the window submits. It fans out
on the partner-type field `window+0xf0` into **three routing blocks that
build TWO op families**:

| block | partner types | at | op family | ported |
|-------|---------------|----|-----------|--------|
| **C** | 1 ship · 2 office · 4 convoy | `0x4a9427` | the six trade ops (below) | pm101 |
| **B** | 0 ship · 3 convoy | `0x4a91e1` | second family (opcode 8 / 0x1b) | pm104 |
| **A** | 5 office | `0x4a8f04` | second family (opcode 8 goods ×10 + opcode 9 fittings) | **pm105** |

**Block C is the primary manual buy/sell** — the first ported. Per good row it
hit-tests the buy column (`window+0xe8`) and sell column (`window+0xec`) via
the repeat-click helper `ui_viper_button_poll@0x4c78b0`; on a hit it builds the op and submits
to queue `0x6df2f0` via `op_submit@0x54aa70`.

- **opcode** = f(partner_type, column), computed ARITHMETICALLY (not a
  constant): office special-cased to `0x58` sell / `0x59` buy; ship/convoy is
  `base + ((type!=1) ? 0x18 : 0)` with base `1` sell / `2` buy — so ship(1)→
  1/2, convoy(4)→0x19/0x1a. Exactly the six op_dispatch handles.
- **amount** (internal units): qty from the selected qty-button
  (`window+0x520`: 0→1, 1→5, 2→50, 3→per-good Max), clamped to the per-good
  Max (buy `window+0x524+good*4`, sell `window+0x588+good*4`), then —
  - BUY: load-goods ×10 (loads→barrels); non-office clamp to remaining hold
    `window+0x738/200 − window+0x5e8` (barrels); ×200 (→units); load-goods
    floor to a whole load (`/2000*2000`).
  - SELL: ×200 (barrel-good) or ×2000 (load-good); no capacity clamp/floor.
  - amount `== 0` ⇒ no submit (`test edi,edi; je`).
- **fields** — resolved through the push-adjusted esp (a `push` between the
  stores shifts the frame; this CONFIRMS the op_queue.h layout):
  `amount@+4`, `good@+8`, `partner = window+0xf4 @+0xa`, `owner = the acting
  merchant 0x6dfc14 @+0xc`, `town = window+0xf8 @+0xe`.

Ported as `trade_window_build_op(view, good, buy, &op)` over a minimal
`trade_parchment_t` selection view; host-tested (30 checks) incl. a full
round-trip build → `opq_submit` → `opq_drain` → `op_dispatch` → `trade_op`.
The widget layer that DETECTS the click (the `ui_viper_button_poll@0x4c78b0` button arrays,
the '1'..'4' qty-button key selection, the Tick's per-good Max/price refresh)
stays a seam — the caller supplies (good, column) + the view's Max/capacity.

#### Block B — the ship/convoy WAREHOUSE-transfer builder — PORTED (pm104)

Block B (`0x4a91e1`, partner types **0 ship / 3 convoy**) is the op-BUILDER
counterpart to `warehouse.c`'s handlers: the free "load/unload my own Kontor"
move. It loops the 20 goods (`goodsmgr` count `0x40a8f0`, display order
`0x698538`), hit-tests two columns via `ui_viper_button_poll@0x4c78b0`, and on a hit builds the
moneyless transfer op and submits to `0x6df2f0`. The derivation:

- **opcode** = `(partner_type == 0) ? 0x08 : 0x1b` — retail computes it with the
  branchless `neg edx; sbb edx,edx; and edx,0x13; add edx,8` idiom off
  `window+0xf0` (type 0 → 8, any nonzero → 0x1b), matching `warehouse.c`'s
  `warehouse_transfer_ship` (8) / `warehouse_transfer_convoy` (0x1b).
- **two columns = two directions** (this is the load-bearing subtlety a naive
  port gets wrong):
  - col **`window+0xe8`** → **WITHDRAW office → ship** (dir byte **1**). qty
    capped by **`sell_max` (`window+0x588+good*4`)** AND the free-hold clamp
    `window+0x734/200 − window+0x584` (barrels) — you can only pull in what fits.
  - col **`window+0xec`** → **DEPOSIT ship → office** (dir byte **0**). qty
    capped by **`buy_max` (`window+0x524+good*4`)** only, no hold clamp (emptying
    the ship never overflows the office).
  - So the **`sell_max`/`buy_max` arrays keep their block-C offsets but flip
    meaning** in warehouse mode (the Tick fills `+0x588` with "max withdrawable
    from office", `+0x524` with "max depositable from ship"). Do not assume the
    visually-left "buy" column reads `buy_max` — it reads `sell_max`.
- **amount** — the SAME unit math as block C's buy path: load-goods pre-scaled
  ×10 (loads→barrels), then ×200 (→units), then floor-to-×2000 (whole loads);
  `amount == 0` ⇒ no submit. (Faithful edge: an over-capacity ship makes the
  withdraw's free-hold `rem` negative, so a NEGATIVE amount is submitted and the
  handler's `abs()` turns it back into a withdraw — retail's `test edi,edi; je`
  skips only an exactly-zero amount; block C's buy builder shares this.)
- **fields** — `amount@+4`, `partner = window+0xf4 @+8`, `good@+0xa`,
  `owner = 0x6dfc14 @+0xc`, `dir@+0xe` — the `op_xfer_*` layout, packed via
  `op_make_transfer`.

Ported as `trade_window_build_transfer_op(view, good, to_ship, &op)` over the
same `trade_parchment_t` view (reused — the fields align; provenance for
`hold_capacity`/`hold_current` differs: `window+0x734`/`+0x584` here vs
`+0x738`/`+0x5e8` for block C). Host-tested (26 checks) incl. a round-trip
build → dispatch → `warehouse_transfer_ship` proving the office↔ship move
touches **no gold**. **Block A** (office mode 5) is ported too — see below.

#### Block A — the office/OUTFIT view for one ship — PORTED (pm105)

Block A (`0x4a8f04`, partner type **5**) is the "manage / provision / outfit
THIS ship from my Kontor" view. Unlike blocks B/C it opens on an OFFICE but its
ops target a SHIP: `window+0xf4` is the ship id, `window+0xf8` the town. Two
sub-loops share the `ebp` row counter (retail threads `ebp` from the goods loop
straight into the fittings loop — the "fragile shared index"; the port sidesteps
it by taking the resolved row/type as a parameter, as B/C take the good):

- **Goods sub-loop → opcode 8 (`ebp` 0..3), `trade_window_build_office_goods_op`.**
  The good is NOT the row — it is `byte [0x69854c + ebp]`, a fixed 4-entry
  table **{0x14, 0x15, 0x16, 0x17} = ids 20..23**, the non-trade SUPPLY slots at
  the tail of the 24-wide ware arrays (matching `ships.c ship_ware_unit`, which
  returns unit 10 for `good >= ECON_NGOODS`). The quantity is a **flat ×10**:
  `amount = qty × 10` — no barrel-flag, no ×200/×2000, no load floor. Otherwise
  it is block B: WITHDRAW (buy col `+0xe8`, dir 1) reads `sell_max[good]` + the
  free-hold clamp (worked in INTERNAL units here: `free = hold_capacity −
  hold_current×200; if qty×10 > free, qty = free/10`); DEPOSIT (sell col `+0xec`,
  dir 0) reads `buy_max[good]`, no clamp. Opcode is ALWAYS 8 (office mode targets
  a ship, never a convoy 0x1b). Same `op_make_transfer` packing (partner@+8,
  good@+0xa, owner@+0xc, dir@+0xe).
- **Fittings sub-loop → opcode 9 (`ebp` 4..10), `trade_window_build_outfit_op`.**
  The fitting TYPE is `ebx = ebp − 5`, so the SEVEN rows are types **−1..5**: the
  first (`ebp=4`) is the AUX row at type **−1** — which the outfitting handler
  routes to aux mode because its fitting-vs-aux test is an UNSIGNED `>= 6`
  compare (quirk #86), and `0xffffffff >= 6`. INSTALL = buy col (op's town|dir
  dword left clear); REMOVE = sell col (`or edx, 0x80000000` → direction in
  **bit 31** of `window+0xf8`, quirk #85). The count Max is a per-row widget
  `esi + ebp*4 + 0x6dc`: `[+0x1c]` installable / `[+0]` removable. Packed via
  `op_make_outfit` (type@+4, town|dir@+8, ship=`window+0xf4`@+0xc, count@+0x10).

**Correction to pm102:** `warehouse.c` had narrowed the opcode-8/0x1b handler's
good gate from retail's `good < 0x18` to `< ECON_NGOODS` (20), assuming the
supply slots 20..23 "are never window-built for a warehouse op." Block A does
exactly that, so the gate is restored to `< TRADE_NWARES` and `wh_unit` grows
the `>= ECON_NGOODS → 10` supply branch — the provision transfer now moves
end-to-end (quirk #87). Host-tested (69 new checks, trade_window 125): the goods
build (opcode/×10 unit/fields/Max-array cross-wiring/hold clamp/no-ops), the
fittings build (opcode 9/aux −1/install-remove dir/count/fields/no-op), a goods
round-trip (office supply → ship, NO gold), and an outfit round-trip (a fitting
INSTALL + an AUX install proving the −1 → unsigned-`>=6` route through
`outfit_transfer`). The click-DETECTION layer (the `ui_viper_button_poll@0x4c78b0` scan, the
`ebp` threading, the Tick's per-row Max/count refresh) stays a seam, as for B/C.

### op_dispatch VERIFIED against the dispatcher (`op_dispatch@0x535760`)

The dispatcher switches on the record's first dword (`[esi]` = opcode) through
a 193-entry jump table at **`0x537030`** (cases 0..0xc0). The six trade cases
resolve to EXACTLY the ported handlers — op_dispatch's opcode constants are
confirmed correct, not guessed:

| opcode | case → handler | trade_op.c |
|--------|----------------|------------|
| 1 | `0x537340` | `trade_op_sell` |
| 2 | `0x537450` | `trade_op_buy` |
| 0x19 / 0x1a | `0x539300` (both; direction by arg) | `trade_op_convoy` |
| 0x58 | `0x53d2b0` | `trade_op_office_sell` |
| 0x59 | `0x53d3c0` | `trade_op_office_buy` |

### Two op families (quirk #84)

The parchment builds two DISTINCT synced-op families, chosen by the
partner-type PAIR — the two "modes" a partner can open the window in:

| partner | block-C type → six trade ops | block-A/B type → second family |
|---------|------------------------------|--------------------------------|
| ship | 1 | 0 |
| convoy | 4 | 3 |
| office | 2 | 5 |

The second family is opcodes **8** (case → `0x538100`), **9** (`0x538210`),
**0x1b** (`0x5396b0`). Opcodes **8 and 0x1b are the WAREHOUSE GOODS TRANSFER** —
moving cargo between a ship (8) or a convoy (0x1b) and its own office (Kontor)
with no gold and no price curve — which is why it only shows for the "you have
an office here" modes (ship 0 / convoy 3 / office 5), the counterpart to block
C's market trade. **Opcode 9 is a THIRD thing — the ship OUTFITTING transfer
(fittings + aux), NOT a goods move** (quirk #85; corrects the pm101 guess that
9/0x1b were "the convoy/multi variants" — only 0x1b is).

`op_ship_transfer_goods@0x538100` (opcode 8): resolve the ship's own office at its current town
(`0x5308a0(ship.owner, ship.town)`); then op+0xe `!= 0` moves office → ship
(clamp to free hold + office stock, ship stow `0x5180c0` with the office avg
price), `== 0` moves ship → office (clamp to the ship's hold, office stow
`0x4ff6f0` with the ship avg price); reweigh after (`0x5182b0`+`0x517770`).
`op_convoy_transfer_goods@0x5396b0` (opcode 0x1b) is the convoy variant — the same move DISTRIBUTED
across the convoy's owner-filtered members (deposit dumps each member's whole
hold in list order until the amount is met, the last member giving the
remainder; withdraw fills each member to a whole-unit multiple of its free hold,
skipping a member that can't fit even one unit). No merchant gold, no
`econ_price_*`; the two per-unit stow helpers (`0x5180c0` ship / `0x4ff6f0`
office) carry the running-average valuation across, distinct from the market
buy's total-cost `ship_add_cargo`/`office_add_cargo` (`0x517fe0`/`0x5007a0`).

**The second family also re-purposes the op-record fields**: opcodes 8/0x1b read
**partner@+8** (ship 8 / convoy 0x1b, `< 0x6dd894`/`0x6dd896` count),
**good@+0xa** (`< 0x18`), **owner@+0xc** (0x1b), **direction@+0xe**, amount@+4 —
NOT good@+8 / partner@+0xa / town@+0xe. (Opcode 9 re-purposes them AGAIN — a
town byte @+8 with the direction in its high bit — see quirk #85.) So a record
can only be decoded once you know which family its opcode belongs to.

**PORTED (pm102): the warehouse GOODS transfer (opcodes 8 + 0x1b) is
`src/warehouse.{c,h}`** — `warehouse_transfer_ship` / `warehouse_transfer_convoy`
over the `trade_world_t` view + the `resolve_office` seam, composing the ported
ship reweigh/mark-dirty + the new per-unit `ship_stow_cargo` (`ships.c`) +
`office_stow_cargo` (static). `op_dispatch` now routes opcodes 8/0x1b too, with
second-family accessors (`op_xfer_partner/good/owner/dir`) + `op_make_transfer`;
host-tested (`tests/test_warehouse.c`, +70).

**PORTED (pm103): opcode 9, the ship OUTFITTING transfer, is
`src/outfitting.{c,h}`** — `outfit_transfer` (`op_ship_transfer_weapons@0x538210`) installs
(`office → ship`) / removes (`ship → office`) fittings + auxiliary units over
the `trade_world_t` view + `resolve_office`, reusing the exposed
`ship_fitting_weight` table (quirk #81) + `ship_reweigh`. It reads two new
`trade_office_t` VIEW fields — `fitting_stock[6]` (`office+0x124`,
weight-denominated) + `aux_pool` (`office+0x2bc`). `op_dispatch` routes
`OP_XFER_FIT` with a FOURTH record layout (`op_make_outfit` + `op_outfit_*`:
town|dir@+8 bit31, ship@+0xc, count@+0x10, type/aux@+4); host-tested
(`tests/test_outfitting.c`, +78). The direction / clamp / inventory oddities are
quirk #86. **The trade window's second op family (quirk #84) is now COMPLETE:
all three opcodes (8, 9, 0x1b) are ported.** The window BUILDER that originates
the GOODS transfer (opcodes 8/0x1b) is now ported too — **block B** of
`ui_trade_window_handle_input@0x4a8cf0` (`trade_window_build_transfer_op`, pm104; see §"The op-builder").
**Block A** (office mode 5: the ×10-unit provision goods + the opcode-9
fittings/aux builder) is ported too (pm105 — `trade_window_build_office_goods_op`
+ `trade_window_build_outfit_op`), COMPLETING `ui_trade_window_handle_input@0x4a8cf0`'s op-derivation for
all three blocks. What stays a seam across all blocks is only the widget layer
that DETECTS the click (the `ui_viper_button_poll@0x4c78b0` scan + the Tick's per-row refresh).

**The outfitting record + fitting model (opcode 9):**

| field | off | meaning |
|-------|-----|---------|
| amount | `+0x04` | fitting TYPE 0..5, or `≥ 6` selects AUXILIARY mode |
| town\|dir | `+0x08` | town in the low byte; **bit 31 = direction** (set = remove ship→office, clear = install office→ship) |
| ship | `+0x0c` | entity index (dword) |
| count | `+0x10` | number of fittings / aux units to move |

- **fitting slots** `ship+0x13c` (24 bytes): a TYPE `0..5`, or a sentinel
  `≥ 6` = "no fitting": **6** = the paired-occupied odd half of a HEAVY mount
  (weight ≥ 2000 claims an even+odd PAIR — type in the even, 6 in the odd),
  **7** = a light-mount marker (an empty odd half flagging its even neighbour as
  a preferred LIGHT slot), **0xff** = generic empty. LIGHT install fills any
  even slot whose odd partner is 7 first, then any empty slot; the office
  inventory is **weight-denominated** (count = `fitting_stock[type] /
  weight[type]`). Gates: in-port + town-match + office-resolve, plus a
  **convoy-leader remove gate** (a valid convoy's leader can't be stripped
  unless `convoy.flags & 2` = all-same-owner).

### Op-1 handler = the economy model's Rosetta stone (`op_ship_sell_goods@0x537340`)

```
ship  = 0x6dd7a4[op.partner*0x180]
cargo = ship + 0x54 + good*4          ; per-good ship cargo array (dword)
clamp amount to cargo; cargo -= amount
ship_reweigh@0x5182b0(ship); ship_mark_dirty@0x517770(ship, 4)     ; reweigh/refresh (speed model)
gold  = price_sell@0x52e1d0(good, town, amount)      ; PRICE function (sell side)
merchant[player].gold (+0x0) += gold          ; via merchant_at@0x5303c0 lookup
merchant_book_sale@0x4f8690(town, good, gold, amount, 0)     ; town-side bookkeeping, this=merchant (trade_book.c)
town_stock += amount                          ; 0x6de508 + town*0x9f8 + 4 + good*4
                                              ; NB bookkeeping runs BEFORE this += (reads pre-sale stock)
```

Embargo gate: `merchant+0x608` (per-town bitmask, via `merchant_at@0x5303c0`).

### Op-2 handler (buy) + the execution seams (`op_ship_buy_goods@0x537450`, pm97)

The buy handler is the sell mirror plus the two clamps a purchase needs
(a sale always fits and always pays; a buy can run out of hold or money):

```
ship = 0x6dd7a4[op.ship*0x180]              ; op.ship = op[+0xe] (word)
if ship+0x39 != op.town: return                 ; ship must be docked at this town
if merchant[ship+0].embargo(+0x608) & (1<<town): return
amount = op.amount                              ; op[+0x4]
amount = min(amount, ship_reweigh@0x5182b0(ship))        ; (1) HOLD-SPACE clamp — free capacity
amount = round_down_to_unit(amount)             ; (2) whole barrels(÷200)/loads(÷2000)
                                                ;     reciprocals 0x51eb851f / 0x10624dd3
cost = price_buy@0x52e430(good, town, amount)         ; the ported BUY price
merch = merchant[ship+0]                         ; merchant_at@0x5303c0
if cost > merch.gold(+0):                        ; (3) AFFORDABILITY clamp
    price_buy_affordable@0x52f3e0(this=0x6de3d8, good, town, &amount, &cost)  ; inverse-solver (below)
if amount > 0:
    merch.gold -= cost
    ship_add_cargo@0x517fe0(ship, amount, good)             ; add to ship cargo (+0x54)
    ship_reweigh@0x5182b0(ship)                           ; reweigh
    town_stock -= amount                         ; 0x6de508 + town*0x9f8 + 4 + good*4
    merchant_book_purchase@0x4f8840(town, good, cost, amount, 0)    ; town-side bookkeeping, this=merch (trade_book.c)
                                                 ; NB runs AFTER town_stock -= (reads post-buy stock);
                                                 ; arg order is (town,good,money,amount,flag) — the
                                                 ; earlier "(merch,good,town,amount,cost)" was scrambled
```

- **`price_buy_affordable@0x52f3e0`** — the **affordability inverse-solver**: given a gold
  budget it finds the largest whole-unit `amount` whose `price_buy@0x52e430`
  cost fits, and returns that `(amount, cost)`. 64-bit iterative
  (`__allmul`/`__alldiv` `0x63a6a0`/`0x63a6e0`), same ÷200/÷2000 unit
  rounding. It's the price-curve inverse — the "buy Max within my money"
  path. Unread in detail (deferred with the port).
- **Merchant model anchor** (`merchant_at@0x5303c0`): `merchant[id] =
  *(GAME_WORLD+0x78) + id*0x650` — array pointer at `0x6de4a0+0x78`,
  **stride 0x650**; `merchant+0` = gold, `merchant+0x608` = per-town
  embargo bitmask. Cross-confirms quirk #61's `GAME_WORLD+0x78` =
  merchants.
- **Convoy / office variants** (PORTED pm99 — `src/trade_op.c
  trade_op_convoy` / `trade_op_office_sell` / `trade_op_office_buy`, 40 new
  host checks): `0x19/0x1a` → `op_convoy_trade@0x539300(sell)` is NOT a "lead ship"
  wrapper — it **distributes** the trade across the convoy's member ships
  (walking `convoy+0xa` via `ship+0x6`, owner-filtered by the op's `+0xc`).
  SELL dumps `amount` member-by-member then prices the TOTAL through the curve
  ONCE (credit once, raise town stock once); BUY caps to
  min(amount, Σ free hold, town stock) then buys **per member**, each chunk a
  separate `econ_price_buy` with its own inline **32-bit** affordability
  shrink (quirk #83 — NOT the 64-bit `0x52f3e0` solver). `0x58/0x59` →
  `op_office_sell_goods@0x53d2b0`/`op_office_buy_goods@0x53d3c0` (office↔town, no ship): the office (Kontor)
  record is the cargo holder — stock `office+0x4+good*4`, running avg
  `office+0x3b8+good*4` (maintained by **`office_add_cargo@0x5007a0`** = the office's
  add-cargo, simpler than the ship's: no unit re-round), owner `office+0x2c4`,
  town `office+0x2c6`. Office buy has **no hold clamp** (retail gates
  warehouse capacity `office+0x2ec` at the window, not the op) and **no
  embargo gate**; office sell moves stock even for a fleet-owned office (just
  skips the gold credit). Port takes a minimal `trade_office_t` view (like
  `trade_merchant_t`). All route the same two ported price fns.

**PORTED — `src/trade_op.{c,h}` (pm98)**, host-tested (39 checks). The
transaction now composes the slices landed alongside it:

- the **price oracle** — `econ_price_sell`/`econ_price_buy` (already ported)
  plus **`econ_solve_affordable`** (the `0x52f3e0` inverse-solver, now ported
  into `src/economy.c`; quirk #82);
- the **ship** cargo/load — `0x5182b0`/`0x517fe0`/`0x517770` ported into
  `src/ships.c` as `ship_reweigh`/`ship_add_cargo`/`ship_mark_dirty` (the
  x87 cargo-value was r2-recovered; quirk #81);
- a **minimal merchant VIEW** (`gold +0` / `embargo +0x608`) and the
  `econ_town_t` stock record (mutated in place);
- the **town-side reputation/turnover bookkeeping** (`0x4f8690` sell /
  `0x4f8840` buy) — **now PORTED (pm106)** as `src/trade_book.{c,h}`, reached
  through the `record_sale`/`record_purchase` callbacks (see §"The town-side
  bookkeeping"). Their opaque slab of the 0x9f8 town + 0x650 merchant records
  is mapped onto minimal views pending the world-load deserializer.

The operation ORDER is preserved exactly (pricing + bookkeeping read
PRE-trade stock; the town-stock move happens last). Faithful edges kept:
the embargo gate applies only to merchant owners (`owner < merchant_count`;
fleets bypass); the trade-partner flag is NOT re-gated in the handler
(retail gates the *window* upstream — a non-partner op still dumps cargo for
0 gold); fleet-owned trades return 0 (retail would credit `merchant[owner]`
OOB, unreachable via the window). The **convoy and office variants are ported
too (pm99)** — the whole six-opcode trade-transaction family now lives in
`src/trade_op.c`. The **op-queue transport is ported too (pm100)** —
`src/op_queue.{c,h}` (submit + the trade slice of dispatch `op_dispatch@0x535760`)
carries these ops from a window submit to the handlers (see §"The op-queue
transport" above). The **town-side bookkeeping bodies are ported too (pm106,
`src/trade_book.c`)** — see the dedicated section below. What's still NOT
ported: the FULL 0x9f8 town / 0x650 merchant / 0x44c office records + the
world-load deserializer that will populate the views these ports read; and the
window's own submit call site (`ui_trade_window_handle_input@0x4a8cf0` packs the record + calls
`op_submit@0x54aa70`) plus the CTradeParchment widget/draw layer that turns a click
into that submit.

### The town-side bookkeeping — PORTED (`src/trade_book.{c,h}`, pm106)

`merchant_book_sale@0x4f8690` (post-SALE) and `merchant_book_purchase@0x4f8840` (post-BUY) are the last two seams
inside the trade transaction — the accumulators EVERY one of the six trade
Operations runs after the goods + gold have moved (verified by xref: ship
sell/buy `0x537420`/`0x5375f7`, convoy `0x539458`+`0x539649`, office sell/buy
`0x53d36e`/`0x53d525`; all five sites push `flag = 0`). Both are `__thiscall`
on `this` = merchant[owner], stack args `(int town, int good, int money, int
amount, int flag)`. They do two things (quirk #88):

1. **A saturating lifetime "turnover" total** — `money` (gold received / cost
   paid) added to a merchant accumulator that (re)inits from `money` when `<= 0`
   and otherwise saturating-adds at `INT32_MAX`. Sale/buy each have a PAIR
   (`+0x49c`/`+0x4b0` sale, `+0x4a0`/`+0x4b4` buy) selected by `flag`; the trade
   path is always `flag 0`, so the `+0x4b0`/`+0x4b4` bucket belongs to some
   non-trade caller.

2. **A per-(merchant,town) FAVOUR float** (`merchant + town*12 + 0x124`,
   dword[0]) — a **sale RAISES** it (`fadd`), a **purchase LOWERS** it
   (`fsubr`):

   ```
   thr  = *(i32)(town + good*16 + 0x4f4)          ; T1 price breakpoint (BUY: >> 1)
   diff = thr - town.stock[good]                  ; headroom; <= 0 ⇒ favour unchanged
   frac = min(amount, diff) / thr / town[+0x2d4] * merchant[+0x464]
   if (town[+0x2c8] & 0x1000) && good <= HI: frac *= 2   ; HI = 0 sale / 2 buy
   if (town[+0x2c8] & 0x8a18):               frac *= 1.5
   favour ±= (town[+0x2e0]*W[good][2] + town[+0x2dc]*W[good][1] + town[+0x2d8]*W[good][0]) * frac
   ```

   `W` = the per-good weight table `0x672e10` (20 goods × 3 float32, mostly
   small multiples of ⅓), dumped verbatim into `trade_book_weight`. The town
   fields `+0x2c8` (flags), `+0x2d4` (divisor), `+0x2d8/+0x2dc/+0x2e0` (three
   "demand" ints) and merchant `+0x464` (scale) are opaque without the full
   records; the arithmetic is transcribed exactly (see quirk #88 for the two
   load-bearing subtleties: the `×2` gate fires when bit `0x1000` is SET with
   the good range differing sale-vs-buy, and the two functions read town stock
   at opposite points around the stock move — the port fires `record_sale`
   BEFORE / `record_purchase` AFTER the `town->stock` mutation to match).

**Ported over minimal VIEWS** — `trade_book_merchant_t` (the turnover pair +
scale + a caller-owned `favour[town]` array — retail packs a 3-dword-per-town
record there, only [0] is touched) and `trade_book_town_t` (the `+0x2c8`/
`+0x2d4`/`+0x2d8..` fields; stock + T1 come from the shared `econ_town_t`).
**Wired into the transaction**: `trade_op.h`'s `record_sale`/`record_purchase`
callbacks now carry the acting merchant `owner` (retail's `this`), and
`trade_book_on_sale`/`trade_book_on_purchase` are ready adapters that snap onto
them via a `trade_book_ctx_t`. Host-tested (`tests/test_trade_book.c`, 40
checks): the saturating turnover (init / accumulate / saturate / bucket / the
distinct sale/buy pairs), the favour delta matched EXACTLY against an
independent reference (sale adds / buy subtracts, the min-headroom clamp, the
halved buy threshold, the ×2 good-gate range difference, the ×1.5 mask, both
gates compounding to ×3), the edge no-ops (no headroom / good-OOB still books
turnover / town-OOB / NULL favour), and a full round-trip driving a real
`trade_op_sell`/`trade_op_buy` through the wired adapters (turnover == the
credited gold / paid cost, favour moved the right way for the acting merchant
only). The float chain is kept in double with a float32 favour store (economy.c
precision stance; byte-exact x87 replication deferred, untestable live per
determinism.md #4).

### Town record (`0x6de508 + town*0x9f8`) — first field map

| offset | meaning |
|--------|---------|
| `+0x4 + good*4` | per-good stock (internal units), goods 0..~0x1f |
| `+0x4f0 + good*0x10` | per-good **price-curve threshold table**, 4 dwords (stock breakpoints) |
| `+0x6f0` | byte, town **specialty good** id — buying it costs 1.15x (quirk #80) |
| `+0x6f1` | byte, merchant id with special standing (office-owner check in the button gate) |
| `+0x76c` | flags dword: bit `0x100` = **town is a trade partner** — the SINGLE gate for BOTH price fns (sell reads it as `byte 0x76d & 1`, buy as `dword 0x76c & 0x100` — same physical bit); whole dword `!=0` also checked before opening trade at all |

### Price functions — FULLY RESOLVED (pm97, x87 read)

Both are **`__thiscall`**: `this` = the fixed **economy singleton `0x6de3d8`**
(NOT a stack arg — the pm96 pseudocode `price_sell@0x52e1d0(good, town, amount)`
missed it), stack args `(int good, int town, int amount)`. Caller sets
`ecx = 0x6de3d8` (e.g. op-1 handler `0x5373f9`).

Both compute the **exact area under a piecewise-linear price-multiplier
curve `M(s)`** over the stock range the transaction moves through, scaled
by a per-good base price, truncated to int:

```
gold = ftol( base_price[good] * ∫ M(s) ds )      ; ftol = 0x639c28 (truncate toward 0)
```

`M(s)` is continuous piecewise-linear with breakpoints at the 4 per-good
stock thresholds `T[0..3] = *(i32*)(town + 0x4f0 + good*0x10)`
(ascending). Because each segment is linear, the engine integrates it
**trapezoidally** — per band it accumulates `width * M(midpoint)` (the
`fmul 0.5` at `0x66bc58` is the ½ of the trapezoid; loop tail
`0x52e3b6` sell / `0x52e671` buy). The multiplier *level sets* differ
sell vs buy and are the two float tables at `0x673a08` / `0x6739e8`:

| curve point | s=0 | s=T0 | s=T1 | s=T2 | s=T3 | s>T3 |
|-------------|-----|------|------|------|------|------|
| **SELL** `M_sell` | `E64` | 1.4 | 1.0 | 0.7 | 0.5 | 0.5 |
| **BUY** `M_buy`   | 4.0 | 1.5 | 1.0 | 0.8 | 0.6 | 0.6 |

- **`E64` = the sell zero-stock (scarcity) multiplier** is NOT a
  constant: it's `*(float*)(this+0x64)` = `*(float*)0x6de43c`, set by the
  difficulty init at `0x52e0ce..0x52e1c3` — default **2.0** (`0x673a00`),
  alternates **2.2** (`0x6739fc`, level 0) / **1.8** (`0x673a04`,
  level ≥2). The buy side has no equivalent — its zero-stock level is the
  hardcoded **4.0** (`0x6739e8`). See quirk #79.
- SELL constants `0x673a08/0c/10/14` = **1.4 / 1.0 / 0.7 / 0.5**;
  BUY constants `0x6739e8/ec/f0/f4/f8` = **4.0 / 1.5 / 1.0 / 0.8 / 0.6**.

Both gates test **the same physical bit**: sell's `byte(town+0x76d) & 1`
is byte 0x76d bit 0 = the dword `(town+0x76c)` bit 8 = `0x100` = buy's
`dword(town+0x76c) & 0x100`. So one flag — "this town is an active trade
partner" — gates buy and sell alike (corrects the pm96 field map's two
separate rows).

**SELL** (`price_sell@0x52e1d0`) — gold *received* selling `amount` to town:
```
if !(town+0x76c & 0x100): return 0     ; town-is-a-trade-partner gate (byte 0x76d bit0)
if amount < 1:         return 0
stock = max(0, town.stock[good])       ; town+4+good*4
gold  = base_price[good] * area_M_sell(stock, stock+amount)   ; stock RISES
return ftol(gold)
```
(Fast path `0x52e255`: when `stock ≥ T3` the whole range is in the flat
0.5 tail → `gold = amount * base_price * 0.5`.)

**BUY** (`price_buy@0x52e430`) — cost *paid* buying `amount` from town:
```
if !(town+0x76c & 0x100): return 0     ; same trade-partner gate as sell
stock = town.stock[good]
reserve = barrel_flag[good] ? 200 : 2000
if stock < reserve: return 0           ; won't trade below 1 barrel / 1 load — manual's silent no-op
post = stock - amount                  ; stock FALLS
overshoot = (post < 0) ? (amount-stock)*4.0 : 0   ; buying past stock is charged flat 4.0× (quirk #80)
cost = base_price[good] * (overshoot + area_M_buy(max(0,post), stock))
if town.specialty (byte town[0x6f0]) == good: cost *= 1.15   ; 0x673a7c — specialty surcharge (quirk #80)
return ftol(cost)
```

- **base_price[good]** = `*(float*)(0x673a18 + good*4)` — the 20-entry
  per-good factor table, dumped in full below. This is the "base per-good
  price factor" pm96 said was still to be located.
- **barrel_flag[good]** = `*(u8*)(0x672c14 + good)` (0 = load-good,
  reserve 2000 = 1 load; 1 = barrel-good, reserve 200 = 1 barrel).
- The economy singleton `0x6de3d8` also holds two per-good **inverse-price
  tables** (`this[good]` and `this[0x68+good*4]`, both = `1.0/base_price`,
  `0x66bc80`=1.0 numerator) built by the same init — used elsewhere (avg-
  price / units-per-gold display), not by the two price fns.

### The goods table (20 goods) — names ↔ base prices ↔ unit

Names from `0x6c0bb0[good]→str`; base price `0x673a18[good]`; barrel flag
`0x672c14[good]`. Display order (`0x698538`) is identity 0..19. Goods
count `ui_table_get_rows@0x40a8f0()` = `goodsmgr->[0x14]`. Internal stock unit =
barrel/200 (1 load = 2000 units = 10 barrels).

| id | good | base_price | unit | id | good | base_price | unit |
|---:|------|-----------:|------|---:|------|-----------:|------|
| 0 | grain      | 0.0550 | load   | 10 | whale oil  | 0.4125 | barrel |
| 1 | meat       | 0.4786 | load   | 11 | timber     | 0.0275 | load   |
| 2 | fish       | 0.2201 | load   | 12 | iron goods | 1.2780 | barrel |
| 3 | beer       | 0.1740 | barrel | 13 | leather    | 1.1200 | barrel |
| 4 | salt       | 0.1425 | barrel | 14 | wool       | 0.4400 | load   |
| 5 | honey      | 0.5500 | barrel | 15 | pitch      | 0.2780 | barrel |
| 6 | spices     | 1.4000 | barrel | 16 | pig iron   | 0.4400 | load   |
| 7 | wine       | 1.1000 | barrel | 17 | hemp       | 0.2200 | load   |
| 8 | cloth      | 1.0340 | barrel | 18 | pottery    | 0.8550 | barrel |
| 9 | skins      | 3.3825 | barrel | 19 | bricks     | 0.0399 | load   |

The premium goods (skins 3.38, spices 1.4, iron goods 1.28, leather 1.12,
wine 1.1, cloth 1.03) are exactly the strategy guides' high-profit list;
bulk goods (grain 0.055, timber 0.0275, bricks 0.04) are cheap — the base
table IS the economy's value backbone. Ported: `src/economy.{c,h}`
(host-tested, 20-good table + both curves).

**Display cross-check (pm97): the window shows exactly these two fns.**
The refresh site is read — CTradeParchment::Tick (`ui_trade_window_tick@0x4a81b0`) prices
each good row live: `0x4a8480` = `price_buy@0x52e430(good, town, qty)` (buy),
`0x4a850e` = the sell mirror, each formatted `"%u"` (`0x6bb000`) into a
per-row buffer (`window+0x72c`, via sprintf `0x64df80`). `qty` is the
selected qty-per-click (`window+0x520`: 1 / 5 / 0x32 / per-good Max
`window+good*4+0x588`) converted to internal units (×200 / ×2000). So the
**displayed unit price = econ_price_buy/sell(good, town, qty) / qty** —
the port's numbers ARE the retail display, no separate display model.

These two fns are the engine's **universal price oracle**: 25 sell + 39
buy call sites — the trade window, the op handlers (`0x537xxx`), the
office/convoy handlers, and the whole merchant-AI / auto-trade / world-
init economy (`0x41xxxx`, `0x519xxx`, `0x522-524xxx`, `0x52bxxx`, …). The
`src/economy.c` port is a high-leverage central piece.

## Determinism note (matters for port testing)

The window *structure* is run-stable; the **digits are not** — two
identical replays differ in town stocks/prices/top-bar gold
(`runs/tradeloop-inc1` vs `-b`). This is determinism.md issue #4 (the
per-launch rand-consumption/heap variance) reaching the world-gen economy,
not new nondeterminism. Port comparisons must gate on structure/layout and
use baked fixtures for values (worldsim-snapshot pattern), until #4 falls.

## Port plan sketch (next increments)

1. `src/` needs a **parchment window layer**: parchment backdrop frame
   (parchment.ini geometry), the shared widget base (visible flag
   `+0x48`, SetVisible `ui_view_set_visible@0x4b21a0` semantics — same base the menus
   use), and `sgl_DrawText` column layout from `ui_trade_window_draw@0x4a7390`.
2. **Town goods model**: the 20-good rows read town stock + buy/sell
   price per good. Town array `0x6de508` (stride 0x9f8, count
   `0x6de4b0`) + the price formulas inside the draw/click handlers are
   the RE target for inc-2 (buy clicks) — this IS the "missing
   merchant/town data model" STATUS calls out, approached from its
   consumer.
3. Port-side input: SCREEN_INGAME needs the keystate table + Space edge
   poll → trade-window open, replaying `trade_loop.seg.jsonl` end-to-end
   in the drop-in.
