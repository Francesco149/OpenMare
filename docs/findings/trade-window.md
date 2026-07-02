# Finding: The trade window (CTradeParchment) + the in-game input dispatch

> Last revised: 2026-07-02 (initial — gameplay-trace campaign inc-1 RE).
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
   `FUN_004c0be0`: `keystate[vk] |= 3`, `0x6dd598 = 1`, then
   `FUN_004b92e0(scene_ctx 0x6da5f0)` → ACTIVE screen subobj
   `vtable[+0x1c]` = OnKeyDown. (`WM_KEYUP` → `FUN_004c0ba0`:
   `keystate[vk] &= ~2`, `FUN_004b9300` → `vtable[+0x20]`.)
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

- Name string `CGameScreen` @ `0x69638c`; ctor `FUN_00422fc0`; vtable
  **`0x66c8a0`**; OnKeyDown = `vtable[+0x1c]` = **`FUN_004247a0`** (1364 B,
  Ghidra-gap; r2 it). First forwards to the focused child
  (`FUN_004b6b80`: child array `+0x94` stride 0x10, focused idx `+0xc4`,
  child vtable `+0xc4` accepts-gate / `+0x1c` OnKeyDown — same container
  protocol as the mouse path), then switches: ESC (options/close),
  Ctrl+digits (ship groups, via `FUN_004885a0` selection → `FUN_004f5500`),
  Enter (0xd), Tab (0x09), Pause (0x13), NumPad +/- (0x6b/0x6d).
- The INGAME scene ctx stays ACTIVE (`0x6da5f0` dispatches into
  CGameScreen); the pm-era screen-input probe's silence at INGAME was a
  de-dup/gate artifact, not an inactive scene list.

### The Space poll (town view)

Inside **CLightningView's** per-frame tick — the town scrollmap view,
singleton `DAT_006e51ac` (see ingame-sim-objects.md), tick =
vtable `0x677998` slot **`+0xf4`** = gap-fn **`0x58b7f0`** (~5.2 KB,
0x58b7f0..0x58cc8x; Ghidra-undefined). At `0x58cc18`:

```
al = keystate[0x20]            ; 0x6dcbe0
consume edge (>>1&0x7e idiom)
if (was pressed
    && !FUN_00462310()         ; == (DAT_006cc3bc != 0) — "a modal parchment is open"
    && this->town (+0xc324) < town_count [0x6de4b0])
        FUN_0059ae40(this)     ; open trade for current town
```

### `FUN_0059ae40` — "open trade here" (the manual's §8.1.4 logic, verbatim)

```
sel_kind = FUN_004885a0(&sel, 0, 0)        ; current selection: 0=none, 1=ship, …
town     = this->+0xc324
if sel_kind == 0:
    office = FUN_005308a0(player=DAT_006dfc14, town, 0)
    if office:  CTradeParchment::Open(2, player, town)      ; office↔town — OUR CAPTURE
    else:       error parchment "In order to trade, you must…" (PTR @ 0x6a1280,
                shown via FUN_005b7390)
elif sel_kind == 1 (ship):
    if ship+0x134 < 4:  CTradeParchment::Open(0/1, ship, town)   ; ship in port
```

Other openers of the same window:
- **`FUN_00492430`** (side-menu family; `this+0x94==3` mode gate): opens
  type **1** (ship) or **4** (convoy from `this+0x5228`), after checking
  `town_array[town].+0x76c != 0` — else the no-trade error. First hard
  sighting of the **town array**: base **`DAT_006de508`**, stride
  **`0x9f8`**, count **`[0x6de4b0]`** (= GAME_WORLD+0x10 area, next to the
  worldtick block).
- **`CSideMenu_Ship::+0x120` = `FUN_00488460`** (vtable `0x66f358`, ctor
  `0x486d20`, name `CSideMenu_Ship` @ `0x6b9e64`): sets mode
  `FUN_0042d6d0(10)`, hides `DAT_006cba98`'s window if visible, updates a
  selection field, then **toggles the parchment via
  `CTradeParchment::vtable[+0x118]` (`FUN_004a9ed0`)** — the show/toggle
  slot.
- Click path: the town-view **command dispatcher `FUN_00594dd0`(cmd, pos…)**
  — a switch over UI command ids; **case `0x16` → `FUN_0059ae40`** (the
  dock-crane click resolves to command 0x16 through the hit-test callers
  at `0x587da7`/`0x58d241`, gap fns using scroll offsets
  `this+0xc650/+0xc654`). Case 0x15 = another player action
  (`FUN_00475e40`), cases 9/0xb toggle `DAT_006e54c8`/`DAT_006e552c`
  windows, case 10/0x37 = error path `FUN_005b7390`.

## CTradeParchment — class map

| item | value |
|------|-------|
| class name | `CTradeParchment` @ `0x6bae94` (base-ctor arg) |
| singleton | **`DAT_006d9584`**, `new`(0x8c0) in the **window factory `FUN_00424d50`** (creates ~dozens of UI singletons w/ sizes: `DAT_006cbb10`(0x5d8, `FUN_0041cdc0`), `DAT_006cbdd8` class37, `DAT_006cba98`(0x1728, `FUN_0040bd20`), …) |
| ctors | `FUN_004a6790` (default) / `FUN_004a6890` (name param); base `FUN_0041c360`; three member-array inits `FUN_00639e9c(+0xfc, 0xe8, 4, …)` = the four qty-button widgets, `(+0x4a0, 0x20, 4)`, `(+0x724, 4, 3)` |
| vtable | **`0x66fea0`** |
| `+0x9c` **Draw** | `FUN_004a7390` (3604 B) — title/columns/rows via `sgl_DrawText` thunk `0x4bb3e0` (text-trace-proven: title `0x4a75a0/ca`, headers `0x4a76a4..0x4a78b5`, good name `0x4a7a0a`, stock qty `0x4a7a6c`) |
| `+0xf4` **Tick** | gap-fn `0x4a81b0` (2034 B; called per-frame from the screen walk, ret `0x4b6ebd`) → key handler + blink timers |
| `+0x118` **Toggle/Show** | `FUN_004a9ed0` |
| Open | **`FUN_004a9690`(partner_type, partner_idx, town_idx)** (2108 B; spans the r2-confusing 0x4a99b0/0x4a9e90 "fragments") |
| key handler | `FUN_004a8cf0` (2457 B, called from Tick): consumes **'1','2','3','4'** keystate edges (`local = 0x34333231` ASCII) to select the 4 qty buttons (member array `+0xfc`, stride 0xe8); more keys via `DAT_00698538` table when partner is ship/convoy |
| layout | loaded from **`./scripts/parchment.ini`** via `vtable[+8]` at factory time (`FUN_00424d50` / `FUN_00425eee`) |

Partner encoding (`+0xf0/+0xf4/+0xf8` = dwords `[0x3c]/[0x3d]/[0x3e]`):

| type | partner | notes |
|------|---------|-------|
| 0, 1 | ship `DAT_006dd7a4[idx]` (stride 0x180) | refuses to open when `ship+0x134 > 3` (must be in port); type 0 reads `ship+0x10` (gold/avg?) into `+0x734` |
| 3, 4 | convoy `DAT_006dd7a8[idx]` (stride 0x3c) → lead ship | same in-port check via lead ship |
| 2, 5 | office (merchant, town) | capacity `+0x738` = `office+0x2ec (u16) * 2000`; office record via **`FUN_005308a0(merchant, town, 0)`** — the merchant×town office lookup, a missing-data-model anchor |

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
   `+0x48`, SetVisible `FUN_004b21a0` semantics — same base the menus
   use), and `sgl_DrawText` column layout from `FUN_004a7390`.
2. **Town goods model**: the 20-good rows read town stock + buy/sell
   price per good. Town array `DAT_006de508` (stride 0x9f8, count
   `0x6de4b0`) + the price formulas inside the draw/click handlers are
   the RE target for inc-2 (buy clicks) — this IS the "missing
   merchant/town data model" STATUS calls out, approached from its
   consumer.
3. Port-side input: SCREEN_INGAME needs the keystate table + Space edge
   poll → trade-window open, replaying `trade_loop.seg.jsonl` end-to-end
   in the drop-in.
