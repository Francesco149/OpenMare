# The GAME_WORLD economic-record model (M3)

Covers `Patrician3.exe` (ImageBase `0x00400000`). Resolves the standing M3
blocker's *first half* — **what the runtime town / merchant / office records
are, where they hang off `GAME_WORLD`, and how they are addressed** — the data
model the whole ported trade loop (`src/economy.c`, `trade_op.c`, `trade_book.c`,
`warehouse.c`, `outfitting.c`) reads through minimal VIEWS but nothing yet
populates. The *second half* (the deserializer / initializer that fills these
arrays) is scoped at the foot of this doc; it is a separate, larger hunt.

> This is the consumer-anchored companion to
> [`trade-window.md`](trade-window.md) (the transaction) and
> [`game-world-tick.md`](game-world-tick.md) (the tick). Where those name the
> records in passing (`0x6de508`, `merchant_at@0x5303c0`, `office_find@0x5308a0`), this doc
> decodes the container + accessors byte-for-byte.

## `GAME_WORLD` (`0x006DE4A0`) is a container of three parallel entity arrays

`GAME_WORLD` is the fixed-address struct at `0x6de4a0`
([`game-world-tick.md`](game-world-tick.md), quirk #57). Beyond the tick
counter (`+0x14`) it is, among other things, the **owner of the three
economic-entity arrays** — towns, merchants, and offices (Kontors) — each a
heap block of fixed-stride records, addressed as `*(GAME_WORLD + ptr_off) +
id*stride`. Confirmed from the two accessors below (both take `this = ecx =
GAME_WORLD`):

| GAME_WORLD off | field | type | meaning |
|----------------|-------|------|---------|
| `+0x08` | `office_sentinel` | u16 | the office directory's "null index" terminator (see below); inits to `0x40` |
| `+0x0a` | `merchant_count` | u16 | live merchant count (`0x6de4aa`); `id >= this` = fleet/neutral |
| `+0x10` | `town_count` | u32 | live town count (`0x6de4b0`) |
| `+0x68` | **`towns`** | ptr | → town array, **stride `0x9f8`** (this IS `0x6de508`) |
| `+0x74` | **`offices`** | ptr | → office array, **stride `0x44c`** (lazily grown, see below) |
| `+0x78` | **`merchants`** | ptr | → merchant array, **stride `0x650`** |
| `+0x7e` | `office_freelist` | u16 | head of the office array's free-slot list (alloc bookkeeping) |
| `+0x8a` | (flag) | u8 | gates one branch of the office allocator |

**`0x6de508` is `*(GAME_WORLD+0x68)`, not a separate global.** Every doc so
far treated `0x6de508` as "the town array base, stride 0x9f8"; it is
literally the `towns` pointer field embedded in `GAME_WORLD` at `+0x68`. This
unifies the three arrays: `towns@+0x68`, `offices@+0x74`, `merchants@+0x78` are
the same three-pointer shape, addressed the same way. (The 1011 absolute refs
to `0x6de508` are all *reads* through the absolute-address form; there is **no**
absolute *store* — the pointer is written `mov [this+0x68], eax` inside the
initializer where `GAME_WORLD` is a register, so the literal `0x6de508` never
appears. Same for the counts: no absolute write to `0x6de4b0`/`0x6de4aa`
exists.)

## Accessors

### Merchant — `merchant_at@0x5303c0` (`merchant[id]`)

24 bytes, `__thiscall (this=GAME_WORLD, int id)`, `ret 4`. Pure index:

```
merchant[id] = *(u8**)(GAME_WORLD + 0x78) + id*0x650
```

The `id*0x650` is a lea-chain (`id*101*16`: `lea ×5; lea ×5` → `×25`, `+id` →
`×101`, `shl 4` → `×1616 = 0x650`), then `+ [ecx+0x78]`. No bounds check — the
caller gates `id < merchant_count`. (Quirk #61 first cited this;
now decoded in full.)

### Town — inline `id*0x9f8` (no standalone accessor fn)

The town record address is computed inline wherever needed (e.g. inside
`office_find@0x5308a0` at `0x5308e5`): `town*0x9f8` via `lea ×5; shl 6` (`×320`), `sub`
(`×319`), `shl 3` (`×2552 = 0x9f8`), then `+ [this+0x68]`:

```
town[id] = *(u8**)(GAME_WORLD + 0x68) + id*0x9f8
```

The `×0x9f8` fingerprint `c1 e0 06  2b c1  c1 e0 03` (`shl eax,6; sub eax,ecx;
shl eax,3`) appears at `0x53afaf`, `0x5a701a`, `0x5e3371` (register-specific —
the real site count is higher; the compiler varies allocation).

### Office (Kontor) — `office_find@0x5308a0` (the directory lookup)

`__thiscall (this=GAME_WORLD, int town, int merchant, int alloc_flag)`,
`ret 0xc`. The office array is **not** a flat `id*stride` array keyed by a
merchant id — it is a pool of `0x44c`-byte records organised as **one singly-
linked chain per town**, so an office is found by `(town, owning-merchant)`.

The **read path** (`alloc_flag == 0` — the form all six trade Operations call,
`office_find@0x5308a0(GAME_WORLD, town, player_merchant, 0)`):

```c
office_find(town, merchant):
    if (u16)town     >= GAME_WORLD.town_count[+0x10]:     return NULL
    if (u16)merchant >= GAME_WORLD.merchant_count[+0xa]:  return NULL
    sentinel = GAME_WORLD.u16[+0x8]                 // "null index" terminator
    idx = town[town].u16[+0x784]                    // this town's chain head
    while idx < sentinel:                           // >= sentinel = end of chain
        off = &offices[idx]                         // stride 0x44c
        if off.u16[+0x2c4] == merchant: return off  // owner match
        idx = off.u16[+0x2ca]                        // next office in this town
    return NULL
```

So the office directory is a per-town linked list threaded through the office
records themselves; at most one office per merchant per town. This is exactly
`trade_op.h`'s `resolve_office` seam (currently NULL) and is ported in
`src/office.{c,h}` (read path; host-tested).

**The write path (`alloc_flag != 0`) is deliberately NOT ported** — it is the
lazy grow-and-insert allocator, and it is UI/state-entangled: it `realloc`s the
office block (`0x64f7b9` + per-slot ctor `0x4febb0` loop, `add 0x44c`), threads
the free list (`+0x7e`, `+0x2c8`), then fires **minimap office-marker draws**
for the local player (`0x590680`/`0x5891c0`, gated on `[0x6dfc14]` local-player
and `[0x6e51ac]` scrollmap), a global side-table poke
(`[0x6cbdd8]+0x28cc`), and list lock/unlock (`0x51a850`/`0x51a880`). New offices
are created when a merchant first trades at / builds in a town — a sim event,
not something the trade Op read path needs.

**Office record layout** (stride `0x44c`; the trade fields are in
[`trade-window.md`](trade-window.md) / `trade_op.h`, the directory fields are
new here):

| office off | type | meaning |
|------------|------|---------|
| `+0x004 + good*4` | i32×24 | per-good warehouse stock (internal units) |
| `+0x124 + type*4` | i32×6 | per fitting-type inventory (weight-denominated) |
| `+0x2bc` | i32 | auxiliary-unit pool |
| `+0x2c0` | u32 | (set from `0x6de4b4` at create — a gen/counter, unident.) |
| `+0x2c4` | u16 | **owner** merchant id (`0xffff` = free slot) |
| `+0x2c6` | u8 | **town** id |
| `+0x2c8` | u16 | free-list next (allocator bookkeeping) |
| `+0x2ca` | u16 | **chain next** — next office index in this town's directory |
| `+0x2ec` | u16 | capacity (× 2000 = hold cap; read at the window, not the op) |
| `+0x3b8 + good*4` | f32×24 | per-good running average purchase price |

Office ctor `office_ctor@0x4febb0` = base ctor `storage_init@0x52de70` + sub-init
`office_reset@0x4febd0(0)`.

## Town record (`towns[id]`, stride `0x9f8`) — consolidated field map

The fields the ported trade loop reads, plus the ones this hunt added
(`+0x784`, `+0x800..`). Semantics are inferred where noted; the offsets/strides
are byte-confirmed.

| town off | type | meaning | source |
|----------|------|---------|--------|
| `+0x004 + good*4` | i32×~24 | per-good **stock** (internal units) | economy.c |
| `+0x2c8` | u32 | town **status flags** (favour book: bit `0x1000` low-good ×2; mask `0x8a18` ×1.5). **Bit `0x8` = plague** (sea-map icon `0x453ee0` via `0x535300`, the knowledge table 0x6de588 delays it a few days; rd-plague); `0x80` = per-town guild membership; `0xC0` = auction-eligible | trade_book.c (quirk #88); rd-plague, rd-guild-wait |
| `+0x2d4` | i32 | **population** (the top-bar figure = +0x2d8 + +0x2dc + +0x2e0 + +0x2e4; rd-plague) — the favour code divides by it | trade_book.c; rd-plague 2026-11-14 |
| `+0x2d8 / +0x2dc / +0x2e0 / +0x2e4` | i32×4 | inhabitants by class: rich / wealthy / poor / beggars (the favour code weighs the first three as demand) | trade_book.c; rd-plague |
| `+0x306` | s16 | 50 → −15 on the tick the plague bit sets (meaning open) | rd-plague |
| `+0x4f0 + good*0x10` | i32×4 | per-good **price-curve thresholds** T[0..3] (ascending stock breakpoints) | economy.c (quirk #79) |
| `+0x6f0` | u8 | **specialty** good id (buy surcharge ×1.15) | economy.c (quirk #80) |
| `+0x6f1` | u8 | **the town's mayor** (merchant id; ≥ merchant count = none). Written by the election `0x528e60` (old mayor → `0x4f75f0`) and op 0x46 (seats a merchant of home rank ≥ 5 only while the post is vacant); `5286e0` clears it to 0xff. Gates the monthly mayor-standing decay `0x4f9220` (game-world-tick.md) | trade-window.md, 2026-11-14 |
| `+0x76c` | u32 | **trade-partner** flags — bit `0x100` gates buy AND sell | economy.c |
| `+0x784` | u16 | **office directory chain head** (first office index in this town, `>= sentinel` = none) | this doc (`office_find@0x5308a0`) |
| `+0x800 / +0x801` | u8×2 | map **centre** — row (`field_a`), col (`field_b`) at load (used by `office_find@0x5308a0`→`town_view_place_building@0x590680` recentre) | save-load.md pm21/worldcam |
| `+0x802..+0x805` | u8×4 | two more (row,col) pairs (alt centres for the recentre call) | this doc |
| `+0x9b8 / +0x9bc / +0x9bd / +0x9c0 / +0x9c4` | mixed | harbor-ice model (freeze/closure) | weather-season.md |

## Merchant record (`merchants[id]`, stride `0x650`) — consolidated field map

| merchant off | type | meaning | source |
|--------------|------|---------|--------|
| `+0x000` | i32 | **gold** (credited on sell, debited on buy) | trade_op.c |
| `+0x124 + town*12` | f32 (dword[0] of a 3-dword/town record) | per-town **favour** (sale raises, purchase lowers) | trade_book.c (quirk #88) |
| `+0x464` | f32 | favour-delta **scale** | trade_book.c |
| `+0x49c / +0x4a0` | i32×2 | lifetime **sale** turnover (bucket by flag; trade always flag 0 → `+0x49c`) | trade_book.c |
| `+0x4b0 / +0x4b4` | i32×2 | lifetime **buy** turnover (flag 0 → `+0x4b0`) | trade_book.c |
| `+0x608` | u32/bitmask | per-town **embargo** (bit `town&0x1f` set = may not trade there) | trade_op.c (quirk #61) |

The favour record at `+0x124` is 3 dwords per town (`town*12`); only dword[0]
(the favour float) is touched by the trade bookkeeping — the other two are
unidentified (likely last-visit tick / a second reputation axis).

## What the port still needs (the deserializer / initializer — pick 1's second half)

The accessors + the office directory lookup are ported; **nothing allocates or
fills the three arrays**. Two population paths exist, driven by the two
orchestrators `save-load.md` already names:

- **New game (`ui_new_game_on_frame@0x498760` subtree).** The town economies are **procedurally
  generated**, and — per [`determinism.md`](determinism.md) issue #4, confirmed
  in `trade-window.md` — the digits (stocks/prices/gold) are **per-launch
  nondeterministic** (world-gen consumes `rand` off a boot-contaminated state).
  So a faithful new-game init port is blocked on determinism #4 and is not
  cleanly host-testable — a poor first target.
- **Load save (`ui_load_start_game@0x4335b0` subtree).** The records are **deserialized from
  the save** — deterministic, and (like the `.town` terrain half already ported)
  host-testable against a real save file. This is the **tractable** path to
  live economy data, and the recommended next chip: find where `ui_load_start_game@0x4335b0`'s
  load burst reads the `0x9f8`/`0x650`/`0x44c` record blocks (the economy analog
  of the terrain readers in `save-load.md`), and port the deserializer over the
  field maps above.

The **allocation** itself (the `malloc` + `mov [GAME_WORLD+0x68/74/78], eax`)
is `this`-relative and invisible to absolute search; it is low-value for the
port anyway (the drop-in allocates its own arrays — what it needs is the
*field data*, not retail's heap layout). Counts land in `GAME_WORLD+0xa/+0x10`
the same `this`-relative way.

> 📍 Accessors: merchant `merchant_at@0x5303c0`; office directory
> `office_find@0x5308a0` (read path `0x5308a0..0x530975`); office ctor
> `office_ctor@0x4febb0`. Container: `GAME_WORLD` @ 0x6de4a0
> (`towns@+0x68`=`0x6de508`, `offices@+0x74`, `merchants@+0x78`). Port:
> `src/office.{c,h}` (directory lookup). Quirk #89.

## Correction (rd probes first-purchase + sell-goods, 2026-11-13) — RESOLVED

Two salt purchases into the player's office moved merchant +0x4a0 by the price each time (22 → 44) while +0x49c and
+0x4b0 stayed 0; this document lists +0x49c/+0x4a0 as SALE turnover and +0x4b0 as buy turnover. The per-town favour
float (+0x124 + town*12) did not move either. To settle: a sale (the same window's sell button) and the code that
writes +0x4a0.

Resolved by probe-sell-goods: **+0x49c = sale turnover** (0 → 38 → 225 → 1794, each step = the money received) and
**+0x4a0 = buy turnover** (each step = the money paid); +0x4b0 / +0x4b4 stayed 0 (the flag≠0 pair). `src/trade_book.h`
(sale +0x49c / +0x4b0, buy +0x4a0 / +0x4b4) was right; the consolidated table above had sale and buy swapped. The
per-town favour float (+0x124 + town*12) does move: buying 50 salt → −0.185, selling 1 / 5 / 50 → −0.170 / −0.095 /
+0.546; buys of 1 and 5 left it at 0. Town sell prices fall with the quantity sold (salt 38 / 37 / 31 per barrel for
1 / 5 / 50) and buy prices rise; the window re-quotes every price as the average for the selected quantity.

## Loans, businesses (agent probes, 2026-11-13 — runtime-observed, `tools/drive/vars.json`)

- **Loan offers**: 3 slots per town at town +0x9c9, stride 6 (+0 term weeks u8, +1 base amount u16), refilled
  town by town by 0x4e8e24 / 0x4e8ca4 (random amount / term); the offer builder 0x51ce80 shows
  50·⌊(base + company_value/500)/50⌋, interest 3000/√(weeks·amount) + 15 − rank/3 ‰ per week, compounded; it
  returns −1 (bad payment history, merchant +30) / −2 (merchant +1132/2 − merchant +1176 < 2000, "mountain of debts").
- **Open loans** live in the scheduler pool `[0x6dd73c]` as 24-byte type-1 records (written by 0x539dc0): +0 due tick
  (taken + 1792·weeks), +6 type u16, +8 repayment u32, +12 taken tick, +16 lender (0xff = the town's lender),
  +17 borrower, +18 interest ‰/week, +19 weeks, +20 town. Repayment sets the borrower to 0xff (type stays 1).
  Merchant +0x498 = total debt, refreshed only now and then.
- **Buildings**: the town's 8-byte building entries at town +0x75c (free-slot head u16 +0x760, count u16 +0x78e):
  +0 row u8, +1 column u8, +2 owner merchant (0xff town-owned), +3 type (0x12 = brickworks), +4 u16 chain link,
  +6 u16 construction remaining (5 per day; the panel's days = value/5 − 1). An office chains its businesses from
  office +0x2ce (+0x2d0 a second chain, probably houses; `sub_500330` walks both). There is no per-business record:
  the office keeps the totals — daily production +0xc4 + 4·good, daily consumption +0x64 + 4·good (input taken
  from the office stock). Site check `sub_47B8C0` → `sub_4FD020`: the site grid town +0x80c (width 226) byte must
  hold (1<<cat)|0x20, cat 4 = business (table 0x672f84).

## Weapons, tavern people, route limits (probe wave 4, 2026-11-14)

- **Office / town weapon stock:** `+0x124 + 4·T` (T = 0 small catapult … 5 cannon) in WEIGHT units (1000 light /
  2000 heavy), cutlasses `+0x2bc` as a count — the same fields on the office record and on the town record (the town's
  = the weapon smith's stock). The smith sells into the Office; the trade window's Weapons mode moves office → ship.
  Matches `src/outfitting.h` (`fitting_stock`, `aux_pool`).
- **Tavern people bytes** on the town record: `+0x83e` trader (0xff present, the merchant id while talking, 0 after
  the deal; reader 0x5265e0), `+0x83d` weapons dealer (0x526280: also needs ≥ 10 units of a ware 20–23 in town),
  `+0x83c` the burglar / `+0x83f` the traveller (wave 11 below). `+0x82c` is the INFORMER (not the sailors). Captains / pirates are
  person records on the town's list (`+0x82e`).
- **Route stop goods** (0x6dd72c pool, stride 0xdc): `+0x1c + 4·good` s32 limit whose SIGN is the action (0 none,
  < 0 buy at most |v|, > 0 sell at least v); `+0x7c + 4·good` s32 amount (200 per barrel); `+4..` priority bytes.
  A route stays up only while every round trades something: an empty market halts it whatever the limit
  ("no destination specified" — Lübeck's beer ran out in 5 days in late July).

## The Kontor administrator (probe-manager, 2026-11-14 — rd-manager)

Office record fields (validated by `rd ram mark` / `diff` around each UI edit, readers 0x4ff780 / 0x4fff20):

| office + | meaning |
|---|---|
| 0x2d6 u16 | automation flags: bit0 = manager orders active (set by the first order edit; 0x4fff20 then runs the manager trade 0x4ff780 daily); bit1 → 0x4ffc20, bit4 → 0x4ffa30 (unread) |
| 0x2f2 u16 | the administrator: person index into the pool `[0x6dd7a0]` (stride 16; person +12 = daily wage 10, +10 = skill); ≥ `u16[0x6dd892]` = none |
| 0x2f4 + 4·G s32 | price limit per unit; the SIGN is the action (0 none, < 0 buy at most \|v\|, > 0 sell at least v) — the same convention as the route stops; default \|v\| = the town's current price |
| 0x354 + 4·G s32 | target stock (200 per barrel): buy UP TO / sell DOWN TO it; the tab's "Stock" column shows this |
| 0x3b4 u32 | store bitmask (bit G): "Lock min. store quantity for auto trade ships" — 0x4ff780 does not read it |
| 0x420 s32 | the manager's balance this week (+ buys, − sales), zeroed at the week roll |

How he trades (0x4ff780, goods 23 → 0), once a day inside the town's daily routine 0x51ba10 (town N's turn at `tick % 256 == 8N + 7`; Lübeck = 79):
- buy: target − stock, clamped by how much the town supplies before its price passes the limit (0x52ec50); price 0x52e430 × the skill factor 2·(50 − b/43)/100; only if he can pay it all;
- sell: stock − target, clamped by how far the town takes it before the price falls to the limit (0x52ea80); price 0x52e1d0, no skill factor;
- booking on the flag-1 path: buys → merchant +0x4b4, sales → +0x4b0 (hand trades use +0x4a0 / +0x49c); each buy updates the office average price +0x3b8.

Observed: 12 Jul (f2125) 19.27 barrels of beer for 873 (limit 46/barrel stopped him short of the 20 target) and 8 barrels of
salt sold for 230 in the same tick; day 15 the last 146 units of beer for 33. Wage 10/day; the week roll took 222.

## Town-hall notices and reliability (probe wave 6, 2026-11-14: rd-town-notices)

- **Notice table `0x6de530`**: 7 records × 12 bytes — +0 town u8 (≥ towns = empty), +1 good, +2 kind (0 price
  guarantee per load, 1 bonus with a fixed total), +3 amount (loads), +4 deadline u32 (day<<8 | 0xff), +8 price per
  load u16. Slot 7 = the Prince's decree from the per-town object `0x6df270 + 4132·town + 4112`. Regenerated over
  time (not a pool). Every field checked against the screen on 2 and 12 Sep 1345.
- **Accept** (`0x5e7730`) refuses any notice while **reliability** s16 merchant +0x22 < 20 ("Order will not be
  granted — You are held to be not reliable enough"). The daily merchant pass `0x4f7bb0` steps reliability ±1 toward
  20 × home-town rank (merchant +0x39c + home +0x19; adjusted above 6) − u8 +0x17: at rank 0 the target is 0 and it
  flips 0 ↔ 1 daily, so **a Shopkeeper never gets a contract** (the game guide said otherwise; corrected). Other
  writers: convoy disband `0x4f9050` (+20·n / −30·n), a failed contract −60 (`0x4f8ca0`).
- A granted Accept (decompile only, unobserved): op 61 → `0x53a620` makes a type-17 record in the scheduler pool
  `0x6dd73c` (the loans' pool) due at the deadline (payload: town, good, broker name, deadline, amount, price, taker,
  kind), stores its index in the town's slot +0x830 (else +0x832; 0xffff = free), letter type 26 to the taker, and
  blanks that town's notices. A contract probe needs a Trader-rank start with reliability ≥ 20.

## The guild and a ship auction (probe wave 7, 2026-11-14: rd-guild-auction)

From `save:8ef081239342` (Lübeck, 13 Aug 1345). The guild is at 820,500 in the centre view; menu x 1150: Join 411,
Auctions 433, Auction hall 455 (greyed until the day before an auction).
- **Join:** fee 21,200 for a merchant worth ~15k ("Are you willing to pay the admission fee of 21200 ?"; Join greyed
  while money < fee; a lender loan of 13,050 covered it). Membership = **merchant +0x468, a bitmask by town** (0 →
  0x200, bit 9 = Lübeck; retail tests `(1<<town) & merchant+0x468`, or any bit when town+0x2c8 lacks 0x80). Also:
  merchant +0x4bc (an expense counter) 0 → 21,200 (back to 0 on the 1st), the Lübeck float merchant +0x18c
  (+0x120 + town·12) +1.0, and a 16-byte record pushed on `[0x6dd730]` (chronicle?).
- **Register a ship:** status `ship+0x134` 0 → **0xc = registered for auction**; the owner keeps it (still in the
  list) until the sale. The auction is a scheduler event in `[0x6dd73c]` (24-byte records, the loan pool's pool):
  +0 due tick, +4 next, **+6 type 10 = ship auction**, +8 ship id, +21 town; first due the day before (the hall
  opens), re-armed to the auction day 00:00. Minimum bid 7,900 for a 15-load snaikka.
- **Sale (1 Sep):** owner 36 → 27 (an AI merchant), status 0xc → 1, the ship pushed on the buyer's list (ship +4
  next); money +7,470 = 8,300 gross − the guild's 10 % fee (830), told by an official letter. `save:ed2ded57581a`.

## Guild auctions: the generator and the state machine (probe wave 7, 2026-11-14: rd-guild-wait)

From the decompile, checked in memory over Sep 1345 – Jan 1346 (no auction reached Lübeck: a valid negative result).
- **Generator `0x4dd400`** (~once a year): op 0x38 requests spaced 31,488 + rand(0..32767) ticks (123–251 days) to a
  random town with a 0xC0 bit in town+0x2c8, until the year ends — ~1–3 town auctions a year Hanse-wide (global
  `rand()`, so the player's inputs move them: Bergen in one branch, Bremen in another). Op 0x38 (`0x535760`) makes an
  opcode-10 task in the scheduler `[0x6dd73c]` (+20 state 0, +21 town, due ≥ 40 days out).
- **State machine `0x4e2cd4`** (opcode 10 = ship, 0x36 = building), byte +20: 0 a new ship allocated in the town
  (+8), wait 14 days → 1 waiting → 2 the hall opens (town+0x9a2 := the task index; a notice to each human merchant
  with its bit in +22) → 3 auction day (start price +14 from `0x4da860`, step +16) → 4–6 AI bids (`0x4f4400`; high bid
  +14, bidder +23) → 7 the sale (`0x509250`; the seller gets 90 %) → 8 clean-up (town+0x9a2 := 0xffff, the task freed).
  The player's own registration `0x4da510` (op 0x36) enters at state 1 with +22 = 0 and sets the ship status 12.

## The Black Death played (probe wave 8, 2026-11-14: rd-plague)

`save:80e4801df1a6` → 13 May 1349 (`save:c03c9d427d0d`). The plague = town+0x2c8 bit 0x8 (no popup or letter; only the
sea-map icon, tooltip "There is an outbreak of the plague in the city"). Riga at load (clear by 30 Mar), London 16–26
Mar, Cologne 14 Apr, Hamburg 23 Apr, Bremen 30 Apr, Lübeck 9 May, Rostock 13 May; Gdansk never (to 13 May). Lübeck lost
~9 % in its first 4 infected days (3068 → 2459 by 13 May). Tax bills drain ~30k each (370k → 117k). A beer + grain
delivery to Hamburg only moved the town's stock (no visible population effect within a week). "Appointed councillor"
(Gdansk) on 1 Apr.

## The Fire: buildings destroyed and rebuilt (probe wave 9, 2026-11-14: rd-fire)

From `fire0` (`save:d5ccb360e8f2`): "Fire in Luebeck" on 22 Apr 1358 (a popup; a minimap fire icon), out by 28 Apr.
- **Town +0x2c8 bit 0x8000 = fire** (0x600e0 → 0x680e0; read at 0x4dc1f0 / 0x4e1e54 / 0x4ecf64 / 0x58b7f0; the setter not
  found). Bits 0x7c0000 of the word change on their own.
- **The building list +0x75c** (8-byte entries {row, col, owner, type, link u16, remaining, flags}): +0x776 = its size
  (384), not a count; a destroyed entry = `ff ff ff ff` + a free-chain link at +4; free head `u16(+0x760)`; the
  construction chain head `u16(+0x762)` (linked by +4, new orders appended at the tail, owners mixed: town, AI, player).
  The fire destroyed 71 of 264 (36 town, 19 the player's, 16 AI). Construction remaining = byte +6 (a 10-day house
  starts at 50, −5 per day — not economy-records' "days = value/5 − 1"). `u8(+0x774)` = open construction orders.
- A Half-timbered House (type 0x1b): 5,079 (25 bricks / 2 timber / 2 iron goods; missing goods bought from the town),
  10 days, on the burnt tiles. Letter: "The construction work on a building in Luebeck was completed on 18.05.1358. A
  new Half-timbered House is ready for use by your trading office."
- Population 6,046 (15 Apr) → 3,209 (19 May), still falling after the houses. The top bar's 944,3 number = the
  player's buildings in the town (28 → 10 after the fire), not ships (game-guide's "28 ships" for the Fire start).
  `save:494c22f5eb02`.

## A town-hall contract fulfilled (probe wave 9, 2026-11-14: rd-contract)

From rd-year-2's end (`save:ccefefafaf76`, a Trader, reliability 21). Notices (verbatim kinds): "Price guarantee for
cloth in Luebeck … at 384 per barrel … delivery of 29 … by 12. Sep.", "Bonus for wool in Rostock … supply us by 10-9 with
7 a fixed price of 12257 equals 1751 per .", "The Prince's Decree …". The wool bonus taken: "Meet Peter Lindström in the
The Stiff Breeze in Rostock by 10. Sep 1346 in order to deliver 7 wool."
- **The accepted contract = a 24-byte scheduler record** (`[0x6dd73c]`, from the free head HIWORD(0x6dd744)), its index
  in the TARGET town's slot `town+0x830` (and +0x832); the notice slot (0x6de530 table) blanked. Fields: +0 due tick
  (the deadline), +6 type 17, +8 town, +9 good, +10/+11 the broker (+11 = name index), +12 deadline, +16 loads left,
  +18 loads total, +20 price per load, +22 taker, +23 kind (1 = bonus; 0 = price guarantee).
- **Delivery:** the broker is the tavern's first menu row only while the town slot holds a record whose taker is the
  player (`0x526880`); "Hand over supplies" queues op 0x51 → `0x53c050`: goods from the player's ships docked there (or
  the office), +16 −= n; kind 0 pays per load at once; +16 == 0 frees the town slot.
- **Payout at the due tick (`0x4e6744`):** full delivery → reliability merchant+0x22 +61 (cap 30000), kind 1 pays +18 ×
  +20 in one sum (+12,257; "Trading information: Fulfilled", letter 90); partial kind 1 → reliability −66, letter 91;
  partial kind 0 → +61 × delivered / total. Then the record re-arms every 256 ticks feeding one load a day of the good
  into the town's market (taker := 0xff). The decompile also adds to merchant +0x4c8, which read 0 — unexplained.
  `save:f32525402ae8`.

## Town status flags and sieges (probe wave 10, 2026-11-14: rd-siege-watch)

**town+0x2c8 bits** (each mapped by the tooltip code 0x4528d0 to its string, read live): 0x8 plague · 0x10 **siege**
("The town is under siege") · 0x200 harbour blockaded · 0x400 boycott · 0x800 pirates · 0x1000 famine · 0x8000 fire
· 0x10000 weapons needed · 0x4000000 frozen · `(flags >> 18) & 0x1f` = the good the town needs ("skins needed"). The
sea-map icons read a delayed copy: `0x6de588 + 4·(16·T + slot)`, 16 old snapshots ANDed with the live word (0x535300).
**Sieges:** a 4132-byte per-town object at `*0x6df270 + 4132·T` (+4 town, +8 the siege record, 0x650 bytes). Start =
op 0x8E → 0x633af0 (needs town+1900 bit 0x100 and ≥ 3 buildings of certain kinds; 0x629c60 sets bit 0x10); 0x6281f0
clears it when the attackers retreat (+0x3c countdown at half) or lose; +0x3a then counts 2 × word 53 down per tick
and 0x633a90 frees the record at 0 (silently — no letter). Attackers words 271–279 (strength weights 120 / 30 / 40 /
45 / 378), defenders 281–287. The prince countdown object+0x1018 (0x6349f0): −41 per day at this setting; at 0 →
op 0x8E unless a siege ran nearby within 0x1BFF ticks; delivering the prince's demanded goods (+4112, 4 slots;
0x635740) raises it. In the Black Death save Cologne's siege had ended by ~4 Apr 1349; Lübeck's and town 22's
leftover records were freed 17–20 May. `save:e8c18e2bcf69`.

**A price guarantee (kind 0) partly delivered (probe wave 10, rd-price-guarantee):** "Price guarantee for meat in
Visby … at 2019 per load … a delivery of 7 … by 21. Sep." Each hand-over pays loads × price at once (also into sale
turnover merchant +0x49c; "I give you 4038 for your current supply. Please remember that 5 meat are still missing …");
+16 counts down, +18 stays. The broker dialog picks the quantity (a partial hand-over is a choice). Settled 3 / 7 at the
deadline: reliability +int(61 × 3 / 7) = +26, no money, **no letter**; the record re-armed (+16 = 0, +18 = 6), the town
slot freed. Reliability drifts −1 a day toward 20 × rank in between (80 → 70). `save:fce4da1efd4e`.

## Granting a loan (probe wave 10, 2026-11-14: rd-grant-loan)

Lübeck's lender → Grant loan: "The shopkeeper Dietbert Müller requests 3605 at a term of 17 weeks" (and two more);
"Offer loan" → "How high should the interest be?" — five levels (for 3605 / 17 weeks: very low 1.9 % → 4964, low 2.1 %
→ 5132, normal 2.4 % → 5395, high 2.6 % → 5577, very high 2.8 % → 5764), Confirm; the borrower accepts at once.
- **A granted loan = a type-1 scheduler record written by the same 0x539dc0 as a taken one**, direction flipped: +16
  lender (the player), +17 borrower 0xff (a citizen); +0 due = taken + 1792 × weeks, +8 the repayment (compounded
  weekly: 3605 × 1.024^17), +12 taken tick, +18 rate ‰/week, +19 weeks, +20 town. Applicant slots: town +0x9ca + 6·slot
  (0–2 offers to the player, 3–5 applicants; from the decompile).
- The money leaves through 0x4f8fe0, which also adds (4 − level) × amount × 1.25e-5 × merchant[+0x464] to the per-town
  float merchant + 4·(3·town + 72) — a lower rate earns more of it (decompile only).
- No weekly booking; the whole sum arrives on the due day ("A loan of 5395 that you gave on 12. Sep 1346 in Luebeck was
  repaid today."), the record freed. The "Loans granted" window shows the 1st of the month, not the real due day.
  `save:5631f3e42752`.

## Church, feast, bath house (probe wave 10, 2026-11-14: rd-social)

All three raise ONE per-town float, **merchant +0x120 + town·12** (dword 0 of the per-town record; dword 1 = the trade
favour) — there is no per-class reputation in the record. It decays slowly (0.75 → 0.713 in 5 days).
- **Church donation** (op 0x32 → 0x4fe2d0; steps of 500): money −n, merchant +0x4bc += n (an expense counter, reset
  weekly), town +0x794 += n (the church pool, cap 12000·(difficulty+1) − 1), the float += n·0.0003 / (difficulty+1) ·
  merchant[+0x464] (0x4f8af0): 2,500 → +0.75.
- **Feast** ("Announce celebration", 1,084 for the musicians): a type-7 scheduler record (+8 merchant, +12 town),
  run by 0x4e23a4 on the day: pct = clamp(int(merchant +0x2fc + town·4) + 39, 0, 99), guests = pct × population / 100
  (844); a good counts when guests × factor ≤ office stock (table 0x6734e8: grain 3, meat 2, fish 2, beer 2, honey 1,
  wine 2) and is consumed at 2 × guests × factor (×4 with town flag 0x1000 — famine), rounded up to a barrel / load;
  the float += (n_goods >> 1) × 0.5, or −1.0 with none; town +0x2d0 := the feast tick when n_goods ≥ 2. Letter
  "Festival": "It was a fantastic celebration with 844 guests …".
- **Bath-house bribe** (op 66; refused = op 67, −2.0): the 4 citizens appear each with a 7 % roll when the panel opens
  (256-tick cooldown after leaving); accepted when amount ≥ 500·(rand%11 + 4k + 16), k from the home rank (doubled if
  another merchant holds the slot); stored per town: the briber's index in town +0x6dc..+0x6df (names +0x6d4 / +0x6d8);
  the float += min(amount·0.0001, 3) (15,000 → +1.5). `save:590a07521f9b`.

## Tavern burglar / traveller / informer, a defaulting borrower (probe wave 11, 2026-11-14: rd-tavern-people, loan-default)

**Tavern bytes** (town record; rd-tavern-people, Lübeck → Aalborg → Rostock → Visby, Jan–Feb 1347):
- `+0x83c` **burglar** (reader 0x526120): 0xff present — listed only when the town's office chain (`+0x784` / office
  `+0x2ca`) holds ≥ 2 offices; the merchant id while talking. The daily routine sets it 0 / 0xff (≥ 3 offices + a
  population formula). Offer: "This burglary will cost you 17000" against a chosen competitor (not bought).
- `+0x83f` **traveller** (reader 0x5261a0): 0xff present, the merchant id while talking, 0 after accepting; dest town
  `+0x834` u8, pay `+0x836` u16, deadline tick `+0x838` u32 — set by message 0x7a from the spawner 0x4dc6b0 (called by
  0x4dda40 with the informer shuffle, message 0x79 from 0x4dc800). About one traveller every 10 days in a random town;
  dest ≥ 3 distance units away (besieged / blockaded towns weighted up); deadline 11–14 days, gone once < 9 remain;
  pay ≈ distance × 256 × (32..46)/40 (Rostock → Visby 1,185). Aboard: ship `+0x157` (passengers) 0 → 1 → 0 on delivery.
- `+0x82c` **informer**: an informer id 0..19 = present (20 informers over 24 towns, reshuffled by message 0x79 about
  every 10 days), 0xff none; it keeps the id while talking and goes 0xff after a tip is bought. A tip (220–230) is
  text built from current state (shortages, a pirate sighting) — no new record; merchant `+0x4bc` (the week's
  miscellaneous spending) takes the price.
- Side rooms seen: Escort (Lübeck → Aalborg 4,800, paid on docking), Smuggler (Rostock; 38 free storage, 10 + 10
  days), a transport order (Visby). An accepted job is a **type-27 scheduler record** running a mission script (wave 12
  below); the 16-byte pool 0x6dd730 (head merchant `+0xa`) is the letters / chronicle pool. No treasure map came.

**A defaulting borrower** (loan-default, Lübeck Jan–Apr 1347; scenario rd-loan-default):
- **The outcome is decided at the grant.** 0x51d270 (the offer, recomputed while the Grant dialog refreshes): for a
  citizen borrower, when repayment R > L = 5000·(class + 1) it rolls `(rand() & 0x3ff) < 75·n`, n = (R − L + 1250) /
  1250; a hit stores `rand() % 78 + 51` in the low byte of the scheduler record's +12 (the taken tick's low byte) —
  nonzero = this loan will default. class = the applicant's byte +0 (record +21; 0x4e8ca4: amount / 5000 + rand%5 − 2,
  clamped 0..7). Rate ‰/week = int((8 + level)·(300/√(weeks·amount) + 1.2)), level 0 very low … 4 very high.
- **Due day** (0x4db4e0, the type-1 case of the scheduler dispatch 0x4d85c0): flag 0 → letter 38 "repaid", money += R,
  record freed; flag ≠ 0 with a human lender → letter 121, the record's rate (+18) := 0 and its due += 2560 (10 days).
  Letter "Repayment": "… that unreliable trader Walpot from Luebeck is not able to repay his debt of 23986 to you. …
  Please decide in the next 10 days whether you wish to go ahead with impounding." Buttons impound / release.
- **Choices** (op 0x77 → 0x53eec0): wait → the record is freed silently at the new due; release → Lübeck reputation
  + R·5e-5, lender := 0xff; **impound** → reputation − R·5e-5, the debt cut to R·(256 − flag)/256 (15,178), > 15,000
  buys a ship (> 20,000 a larger one for 20,000): the snaikka "Satyrn" (hp 30176 / 42000, crew 5) docked in Lübeck,
  the rest as goods aboard (6,000 timber) + 13 gold; letter "Impounding". The record lives on (lender = borrower =
  0xff, repayment 13) until its due.

## A business auctioned (probe wave 12, 2026-11-14: rd-business-auction)

From rd-production's end (Lübeck, Jul 1345, a Brickworks): the building panel's tab bar (y 318) has Demolish (1043:
"Do you really want to demolish this building?") and **Auction** (1082) — the auction does nothing unless the owner is
a member of THAT town's guild (joined: fee 22,700). "…auction this building with a reserve price of 800?":
- a **type-54 scheduler record** (pool `[0x6dd73c]`, 24 bytes): +0 due (20 days out), +8 building id, +14 u16 price /
  high bid, +16 u16 step (100), +20 state (2 registered → 3 → 4 bidding → 5, 6 → 8 sold), +21 town, +23 bidder; the town
  points at it from **+0x9a2** (0xffff when none). Bids step every 10 ticks on the auction day.
- sold to merchant 27 for 900: the building entry (town +0x75c, 8 bytes: row, column, owner, type, link, construction)
  owner 36 → 27, moved from the seller's office chain (+0x2ce) to the buyer's; seller +810 (the guild keeps 10 %),
  letter "Auctioned off"; the office production / consumption totals move with it (the buyer's at 80 % on the first day).

## A smuggling job (probe wave 12, 2026-11-14: rd-smuggler)

Side-room jobs are **type-27 scheduler records** (pool `[0x6dd73c]`) that run a small mission script (interpreter
0x4ecf64; +0x10 script id — 8 = the smuggler, two instances run at once; +0x14 the script pc — 23 offered, 32 waiting
for the pickup, 46 carrying; +12 → the script's variables: 0 offering town, 1 deadline tick, 2 taker (−1 nobody), 3
loads asked, 5 destination). Offers ask 4–43 LOADS (2,000 units each; "32 [barrel]" = 32 loads) — generated from the
clock, not rand(); an offer stays 7 days in a tavern, then moves.
- pickup: every 20 ticks, the taker's ship in the offering town (status < 4, no autoroute) with free loads ≥ the ask (a
  cog / hulk excluded when the dest's town+0x2c8 bit 0 is set) → ship +0x156 = the packages (loads), +0x137 = 1, the
  deadline := now + 10 days. The packages count in the hold (ship +0x118).
- delivery (ship status 0 in the dest): caught with odds max(space − cover, space/5) / (2·space), cover = barrel cargo
  /10 in loads minus the packages (no cover 50 %, ≥ 0.8·space cover → the 10 % floor). Success: 150 per load, merchant
  **+0x16 notoriety +32** (0x4f36e0), letter "Packages collected". Caught (decode only): a type-5 scheduler record (the
  trial handler 0x4e5b84: +8 merchant, +9 town), a letter, the packages removed. A timeout: a letter only.
- this run: Rostock's 32-load ask was beyond the crayer (~16 loads after fittings) and timed out; Ladoga → Rostock, 5
  loads with 5 loads of beer as cover, paid 750.

## Marriage (probe wave 13, 2026-11-15: rd-marriage)

- **The broker** `0x4e8234` = scheduler record type 0x16 (`[0x6dd73c]`, one record; rescheduled +90 days after it fires).
  Per merchant: skip the married (`merchant+0x31` < merchant count) and anyone with now ≥ `+0x28` / `+0x2c` (both
  0xffffffff while single); score = min(company value `+0x46c` / 10000, 30) + min(reputation `0x4f73d0`, 30) ≥ 20,
  adjusted by the s8 `+0x17` (0 here → +10); a human merchant needs score ≥ the sum of four town nibbles (17 here).
  Not within 42 days of an earlier offer, not while a candidate is pending. Fee 1000 × (3..8). **AI merchants: nothing**
  (2026-11-24, from the asm: the society-wedding branch tests the ADDRESS of `0x4f3690` — `mov edx, offset; test; jnz`
  — so it never runs; the single test is +0x31 ≥ the TOWN count). Ported: `career_marriage_broker` (src/career.c). Offer letter type 33 (fee at +12 of the letter record), "Please let me know in the next
  14 days"; Accept 476,720.
- **The candidate** `0x4e8684` (scheduler type 0x17): letter type 34, a name + home town + portrait, **14 days** to
  agree (the guide's 5 is wrong); Accept 476,768 → letter 51 "Congratulations! Your wedding … will take place on <date>",
  the record becomes type 0x15 (the wedding) due that day.
- **The wedding** `0x4e7c74` (type 0x15): writes merchant `+0x31` = the spouse's town (0xff single — the "married"
  predicate; 0x5c59d0 shows "not married" while `+0x31` ≥ the count), `+0x30` spouse name index, `+0x28` her birth
  tick, `+0x2c` the wedding tick, `+0x27` = 8, `+0x32` = 0, `+0x33` = 1; letters 35 (society) + 37 (dowry) **on the
  day**; the dowry = 1–2 ships of class 0–3 with cargo, scaled by Σ ship+0x10 / 40000 (here a snaikka with 29 barrels,
  at the spouse's town); the record becomes a type-7 feast in the home town.
- **The feast** `0x4e23a4`: guests = (reputation + 39) % of the population (1,468 of 3,497); per guest grain 3, meat 2,
  fish 2, beer 2, honey 1, wine 2 (table 0x6734e8), taken from the home Office; letter 36 ("relatively successful …
  not all the 1468 guests were satisfactorily provided for").
- Letters: the player's newest = `merchant+0xa` into the 16-byte pool `[0x6dd730]` (+0 date, month byte | 0x80, +4
  type, +6 u16 next). `save:6373e7a62413` (married, 29 Aug 1358).

## A land siege followed live (probe wave 13, 2026-11-15: rd-siege-live)

Black Death mission, 9 Mar – 24 May 1349: Bergen (11) and Riga (20) besieged at the load (bits cleared 18 / 20 Mar),
Cologne (5) ~10 Mar – ~5 Apr, Ladoga (22) 29 Mar – 24 Apr, **Lübeck (9) 1 – 30 Apr** (2 – 26 Apr in a pass without the
player's voyage: the dates move with the world). The siege object's +8 is a **pointer** to the 0x650-byte record (0 =
none; record +1491 = the town).
- **Silent:** `0x629c60` notifies only the home town's merchant / its mayor — no letter / popup for any of these.
  `0x633af0` sends op 139 to a player of rank ≥ 5 in the same region.
- **Phases (record words, u16 at 2·k):** w33 (+0x42) the approach, −~260 / day (3312 at the start); then fighting
  (byte +0x77 = 1; the army visible at the gate: infantry, 4 catapults, a siege tower). Strengths: attackers 72·w271 +
  18·w273 + 24·w275 + 27·w277 + 280·w279; defenders 72·w281 + 18·w283 + 24·w285 + 27·w287 + 432 / 1080 per defensive
  building. Attackers > 2 × defenders arms w30 (+0x3c) = w52 (2560); at w52/2 the town **falls**: `0x633db0` the loot,
  op 56, `0x634c50(…, 1)`, the bit cleared. 3 × attackers < defenders (or w271 = 0) → the town wins: bit cleared at
  once, +20 to the four mood words town+0x300..+0x306 (never seen). Then w29 (+0x3a) = 2·w53 counts down, the record
  is freed at 0 (~24 days).
- **Lübeck fell** (all three followed to the end fell): attackers 13/6/5/0 + 3 engines vs defenders 10/10 at the start,
  5 + 3 vs 8 at the fall. The fall wrote coffers town+0x700 16,770 → 0 and +0x724 0 → 16,770 (the loot), goods taken
  (good 6 1228 → 28, good 12 21930 → 3130), the per-town object +0 := the end tick (the "siege nearby" gate), +0x1018
  low word := 0x3fdf (the prince countdown reset). Population 2847 → 2576 → 2100 (plague from 7 May).
  `save:e5229cb5d2fe`.

## Town hall: candidature, council chamber (probe wave 13, 2026-11-15: rd-town-hall)

Lübeck in the Fire mission (rank 3, guild member): Town info lists the mayor and **the four placeholder candidates**
(0xff..0xfc shown as named citizens: "The competent Lord Mayor Johann König", …), the next election 22 Nov 1358 (the
type-2 record: Lübeck = town 9 does hold elections on this map); Hanseatic info the Alderman + the Diet 7 Sep 1358 in
Lübeck (type-32 record; the Diet town = byte 2 of `0x6de52c`). Lübeck's town hall has an 8th entry, the Alderman's
office (y 556).
- **Candidature** = `merchant+0x118` (Yes / No at 580,665 / 636,665; `0x4f9360` reads it, overridden while merchant+8
  ≠ 0). No refusal text: the candidate test `0x528cf0` just leaves the player off — home rank 3 fails (≥ 5).
- **Council chamber** (menu gate `0x5a9780` case 4): town+0x2c8 & 0xE0 and home rank ≥ 4, then a type-46 motion record
  due by today (`0x4da060`, voter bitmask +19) or the Diet town with a type-32 / 33 record today and the player's voter
  bit (`0x4d9d40`). `th_page` = `s32(u32(u32(0x6cc3bc)+8)+0x18e4)` while `parch_vt == 0x67a050` (0 notices … 7
  Alderman's office). `save:9af2897dee2e`.

## The monthly rank review; the Prince at the gate (probe wave 13, 2026-11-15: rd-rank-up)

- **Review** `0x4f75f0` (this = merchant, arg = town), from the daily merchant pass `0x4f7bb0` for the home town on the
  1st (GAME_WORLD day byte = 1). Rank byte `merchant+0x39c+town`; one step per review; bytes 6 / 7 special (mayor,
  override). A failed step → `0x4f7510` (notices 94 / 95). Thresholds — reputation `f32 merchant+0x2fc+4·town`,
  company value `+0x46c`, guild bit `+0x468`:
  0→1 ≥ 7 / 100k · 1→2 ≥ 12 / 200k · 2→3 ≥ 20 / 300k + guild · 3→4 ≥ 40 / 500k + guild · 4→5 ≥ 60 / 900k + guild.
  Promotion popup "Appointed councillor — You are now a member of the council in the town of Luebeck."
- **No demotion by reputation / value (rd-demotion, wave 17, 2026-11-16):** the switch on the rank byte has no down
  path for ranks 0–5 (rank 5 = the default case, a no-op: `0x4f7873` `cmp edx,7; ja`). Before the switch: the Alderman
  (`u8 0x6de52c+1` == the merchant's index) → every town's byte := 7; the town's mayor (`town+0x6f1`) → 6. In the
  switch: **6 → 5** (`0x4f7b0e`, the mayor's office lost) and **7 → 5, or → 2 (Merchant) without the town's guild bit**
  (`0x4f7b31`, the Alderman's office lost) — the only writes that lower a rank. Every byte store to `[..+39Ch]` in the
  binary that targets a merchant lies in `0x4f75f0` (0x4f7653 / 7699 / 78b1 / 79b6 / 7a27 / 7a99 / 7ae2 / 7b0e / 7b31).
  Played (`save:aa5b2b63998a` → `save:8f539e59052c`, 1 Aug → 1 Nov 1346, no reputation levers): rank 5 at each 1st,
  rep_home 20.7 → 26.3 → 22.7 → **19.9**, company value 1.25M → 2.18M; no letter.
- **The reputation score** is rebuilt daily by `0x4f7bb0` (old → `+0x3c4`): min(fleet capacity / 100,000, 5) +
  min(company value·1e-5, 5) (× `+0x464`, 1.0) in every town; +1 for the town's outrigger slot (town+0x994) if ours;
  office workforce (office +0x2de..+0x2e2 × 0.003, weights table 0x672df0 {1.0, 0.62, 0.42}); +0.01·u16(building+4)
  per building; `+0x32` for the spouse's town (merchant +0x31, rd-marriage); plus three per-town floats (12-byte
  record): **stable** `+0x11c` (no decay) + **social** `+0x120` × 0.99 + **favour** `+0x124` × 0.99 (both decay 1 %
  a day), clamped ≥ 0.
- **Moving them (measured):** stable — a building order (`0x521900`): Hospital / Chapel +1.0 while
  5000·(town+0x771 + +0x773) < population, School / Mint +1.0, Well +0.1. Favour — selling a good while the town's
  stock is under its 2nd price threshold (10 loads of meat +2.0). Social — a bath bribe min(amount·1e-4, 3), once per
  citizen; a church donation amount·0.0003 (cap: the church pool town+0x794). Bath citizens: `0x5a0830` rolls 7 % each
  of 4 when the panel opens, reused for a day (panel +212 + 4·town). Fire save: 19.1 → 43.07 in six weeks.
- **The town gate** (parch_vt 0x67a668; Lübeck: minimap 1170,150, gate ≈ 955,640): Presents (mayor) / Goods for sale /
  Delivery agreements / Loan (Patrician). "The Prince is interested in the following goods:" four goods with prices
  (spices 314, grain 119, pitch 57, pig iron 922); a delivery agreement = 6 deliveries on the 7th / 21st at a fixed
  price. A sale raises the **prince countdown** `*0x6df270 + 4132·T + 0x1018` (the siege gate, −41 / day): 50 pitch
  +1,024. `save:b9fb6f42e1d9` (Councillor, 1 Jul 1358).

## Council motions and the meeting (probe wave 14, 2026-11-16: rd-council-meeting)

Lübeck, Fire mission, the player a Councillor (rank 4). Town hall (870,360) → Town info (1150,453) → **Make offer**
(497,729): "Choose which proposal is to be voted on at the next council meeting." — Enlarge town walls (y 619), Expand
military (643), Change tax per head (667: "− 10 % +", + 460,729, OK 603,729), Levy extra tax (691: a gold amount).
Free. Op 0x48 → `0x53b010` creates the record (a town without a council, town+0x2c8 & 0xE0 == 0: kind 0 becomes a
type-49 record at once, kind 3 applies directly). "A decision on the proposal to adjust the tax per head to 11% will be
made on 15. Jul."
- **The motion record** (scheduler type 46, 24 bytes): +0 meeting time (day<<8 | tick, +4 per voting step), +4 next,
  +6 type, +8 gold (kind 0), +12 town, +13 kind (0 extra tax, 1 walls, 2 military, 3 per-head tax), +14 / +15 yes / no
  still to cast, +16 / +17 / +18 yes / no / abstain cast, +19 human councillors yet to vote (bitmask), +20 new rate
  (kind 3), +21 flag (kind 1), +22 proposer. One AI-less motion already existed in town 23 (kind 2, proposer 0xff).
- **The meeting** `0x4e9a94` (scheduler case 0x2E). Tick 0: 22 council votes, minus each bribed slot (town+1756..1759)
  and each human councillor's weight (rank 4: 1, 5: 2, ≥ 6: 3; the human's bit into +19, a notice). The rest split by
  kind: 0 by population + amount, 1 by the walls state, 2 by population (×2 under siege) + town+2464, 3 above the
  current rate yes share = 10·(25−r)·(cur−r+50)·1e-4 (0.686 here: 12 yes / 6 no), below it 0.9. One vote moves from
  the pools to the cast counts every 4 ticks (every tick after tick 220). Day end, yes > no: kind 0 → a type-49
  extra-tax record, 1 → `0x522b20` walls, 2 → town+2464 += 10, 3 → `0x52a150` town+1784 := rate (10 if > 20); notice
  107 "Official writing: Council Meeting" to the mayor + the proposer; the record freed.
- **The vote** (council chamber, parch_vt 0x67a050, enabled on the meeting day only): "Accept / Reject the motion /
  Abstain" (x 335, y 594 / 610 / 626), Cast vote 497,736; tallies are stroke marks. **No timer**: the human votes any
  time that day while its +19 bit is set (the guide's "5 seconds" = the AI trickle). Op 0x49 → `0x53b0d0`: +weight to
  yes, the bribed citizens whose slot is the voter move to the voter's side (no pool 12 → yes pool 15), the bit cleared.
  "The proposal was accepted by 16 votes to 6, with 0 abstentions. A new tax rate has been set at 11%."
  `save:e4eb87561094` (16 Jul 1358).

## The Prince's delivery agreements (probe wave 14, 2026-11-16: rd-prince-delivery)

Not a scheduler record: the per-town **Prince record** `[0x6df270] + 4132·T`: +4 town, +8 the siege object pointer,
+0x1010..+0x1013 the four goods he wants (0xff none), +0x1018 u16 the mood countdown (cap 0x4fff), +0x101b a sale
cooldown, **+0x101c the agreement list head**, +0x1020 the overland-route list.
- **Node** (12 bytes, heap): +0 good, +1 deliveries left (6), +2 deliveries made (0xff = skip the first date), +3
  merchant, +4 u16 amount per delivery (loads for load goods, else barrels: table 0x672c14; field max 100 / 500), +6
  u16 price per unit, +8 next. Confirm (`0x5f2550`) → op 138.
- **Delivery** `0x635440`, from the Prince's daily tick `0x6349f0` on day bytes 8 / 22 (= "the 7th and 21st", ~80 ticks
  into the next day). Draws only from the player's **Office in the Prince's town**. Success: money and merchant
  +0x4c8 += amount × price, the goods out, +2 += 1, countdown += (loads·5 | barrels) · 512 / 25. Short: countdown
  −410 (floor 1), nothing else, no letter. +1 decrements on every date; the node is freed at 0.
- Daily decay of the countdown 41 by default (~72 / day for Lübeck here); 0 → op 142, the siege.
- **Mood text** (`0x5f0680`): left == 6 "The Prince is pleased with the contract and is looking forward to a long and
  fruitful trading relationship with you."; 10·(6−left) ≥ 13·done "The Prince is cross about your current attitude to
  delivery."; else "The Prince is pleased with your good trading relationship."
- Measured: pig iron, 1 load per delivery at 1010 (market 2,736: a loss); 8 Jul skipped, 22 Jul / 8 Aug delivered
  (office 4325 → 2325 → 325), a discarded branch's short 22 Aug: −483 = −410 − the day's decay. Gate menu x 1150:
  Presents 457, Goods for sale 479, Delivery agreements 501, Loan 523 (the panel slides ~40 ticks). `save:120c4d3d0473`.

## Children (probe wave 14, 2026-11-16: rd-child)

- **The lottery** `0x4dda40` = scheduler type 3, every 2560 ticks (10 days): a random start merchant, 3–10 tried in a
  row with `0x4f69b0`; the first that qualifies gets a child. **Gate:** married (+0x31 < count), now > +0x28 (spouse's
  birth tick), now − 71,424 ≥ +0x2c (**279 days** after the wedding), +0x36 < strlen(first name +0x1c) % 3 + 2 (the
  cap), no child in the last 279 days. Name: a free slot of the boy (≤ 0x7f) / girl (bit 7) list.
- **The handler** `0x53fea0` (op 0x87 via `0x54aa70`): re-checks, a 16-byte record in the person pool `0x6dd7a0`
  (+0 next, +2 name (bit 7 girl), +3 = merchant+29, +4 birth tick, +8..+11 rand & 0x7f, +0xf 0xff), pushed onto
  merchant +0x34 (u16 head), +0x36 += 1; letter type 122 to a human merchant: "Baby boom" — "Rejoice! Sing and shout
  from the rooftops! Today our darling daughter Adriane was born. …".
- **No reputation term**: `0x4f7bb0` never reads +0x34 / +0x36 (the guide's "children raise standing" is not this
  build's rebuild). The Personal tab shows only "Children 1".
- Measured: wedding 29 Aug 1358, gate open ~4 Jun 1359, born 9 Jul 1359 (3–4 draws). The Fire mission is lost on
  23 Oct 1358 regardless ("continue playing" 428,718, then the Game ends table OK `cg:415,557`; its X quits).
  `save:5796e05b9544`.

## Company value; Councillor → Patrician not reached (probe wave 14, 2026-11-16: rd-patrician)

- **Company value** `merchant+0x46c`, rebuilt daily by `0x4f7bb0`: money + loans (`0x4d9080`, type-1 scheduler records:
  + the repayment sum of loans granted, − of loans taken) + per ship (not status 14 / 17) cargo × base price (table
  `0x673a18`) + `0x52a7d0` (build value × hp / hp max: snaikka 13,208, crayer 26,925, cog 24,298, hulk 37,700) + per
  office `0x500330`: 23,202 away from home + `0x51f220` per building in its two chains (+0x2ce / +0x2d0) + goods × base
  price. Recomputed 666,204 vs the game's 666,192 (float rounding).
- **Levers per gold:** granting a loan at very high interest counts the whole repayment at once (+0.7..+1.07 value per
  gold, borrowed money included); a sale gains price − base; buildings count at cost (no gain); church donations are
  capped by the pool (town+0x794 11,899 / 11,999); a feast +1.5 reputation.
- **Reviews:** 1 Jul rep 43.07 / value 729,670; 1 Aug 41.88 / 691,728; 1 Sep 40.10 / 666,192 (needs 60 / 900k): value
  falls ~10k a week even after cutting the drain from ~20k to ~12k a week (production set to 0 %). Not closable from
  this save without a long trade build-up. Weekly accumulators: merchant +0x480 wages, +0x488 rent income, +0x490 ship
  costs, +0x4a8 the office daily charge (town u16 +0x2c6 × (office +0x2d2 + +0x2d4 + 1)), +0x4d0 storage; +0x498 debt.
  Production records (20 bytes, `[0x6de4a0+0x70]`): +4 workers, +6 type, +8 next. Office managers' buy orders (limit
  9,999) re-buy what the player sells in that town the next day. `save:365d49409b0f`.

## Councillor → Patrician in a free game; the reputation levers measured (probe wave 15, 2026-11-16: rd-patrician-free)

From `save:e921011bae07` (Councillor, 1 Jan 1346): **Patrician at the 1 Feb 1346 review** (rep_home 41.25 → 70.02,
company value 1,040,207 → 1,363,501, money 642k → 921k). Popup: "Rank of Patrician — You now belong to the most
respected citizens of Luebeck." (banner "Increase in social standing"). `save:aa825ce43624` (in-game name
`patrician-fr`: names cap at 12 characters).
- **The rebuild** (`0x4f7bb0`, ~50 ticks into each day; the review on the 1st sees it): reputation = base + stable +
  social × 0.99 + favour × 0.99, the floats at merchant `+0x11c / +0x120 / +0x124 + 12·town` (stable / social /
  favour); base here ~8.18 (value capped at 5, fleet, …).
- **Favour (trade) — the cheapest lever:** a sale raises it while the town's stock is below the good's first price
  threshold T1; a purchase lowers it only while the stock is below T1 / 2. With the stock between, buy 10 + sell 10
  nets +0.43 for ~53 gold (salt, beer, wine in Lübeck: 33.9 → 45.3 for ~1.3k). Buying 40 at once crosses T1 / 2 and
  loses favour (30 beer: −0.80). Selling shortages: +2.76 / +1.56 / +2.46 for three cargoes (paid, not spent).
- **The church record** `town+0x794`: +0 donation pool (cap 12,000, drains 100 / day), +4 Extension funds (cap 20,000
  at level 0), +8 day counter, +15 level. A Donation counts only `12000 − pool` (0.0003 / gold: 2,000 → +0.6; the
  dialog took 45,500 and kept it all); Extension 20,000 → **+6.0** social; the next level needs > 100 days + goods.
- **Granting a loan** (`0x4f8fe0`, at the grant): social += (4 − rate) × amount × 1.25e-5 (19,913 at very low → +0.996;
  three loans 32,309 → +1.62).
- **Feeding the poor:** the goods' Lübeck sale price × 0.0003, from office stock only; below an internal value of 10
  nothing (7 loads fish +0.99, 5 grain +0.20, 49 beer +0.80, 1 load fish 0).
- **Mayor:** "Lord Mayor of Luebeck is the competent Ulrich Albers. The next Lord Mayor's election takes place on 21.
  Jan 1347." Candidates: Albers (mayor), Councillor Thomas von Vogelheide, Patricians Georg Stromberg and Tancred von
  Gotland. **Correction (rd-mayor, 2026-11-16): Patrician Georg Stromberg IS the player** (merchant +0xe8 = the
  first-name pointer, "Georg"): we were already listed (`cand_accept` = 1); rd-patrician-free misread it. `town+0x6f1` reads 0xfc: a value ≥ the merchant count is a placeholder
  CITIZEN mayor, name slot `(−1 − b) & 3` in the town bytes `+0x6d4 / +0x6d8 / +0x6e0 / +0x6e4` (read where AI letters
  name a town's mayor) — so the earlier elections' "0xfc" were real citizen mayors, and favour decay `0x4f9220` waits
  for a MERCHANT mayor.

### The mayor election (rd-mayor, wave 16, 2026-11-16) — the first merchant mayor in the corpus

- **Candidates `0x528cf0`** (this = town): a merchant qualifies when `0x4f9360` ≠ 0 (the player: merchant +0x118),
  its guild bit for the town is set (merchant +0x468), home town (+0x19) = the town and home rank (+0x39c + town) ≥ 5.
  Score = `int(f32 merchant +0x2fc + 4·town)` (= rep_home, truncated by `0x4f9580`), inserted into a descending top-4
  list seeded with the placeholders 0xfc = 80, 0xfd = 70, 0xfe = 65, 0xff = 59 (`0x6737b4[(−1−id) & 3]`); a merchant
  enters only by beating a placeholder STRICTLY (a tie stops the insertion).
- **Election `0x528e60`:** no merchant listed → the placeholders get +0..31 noise and 0xfc always wins (every 1345–46
  election). Otherwise a pool of 120 votes; each bath-bribe slot (town +0x6dc..+0x6df) naming a listed candidate = +3
  to that candidate, −3 from the pool, the slot cleared to 0xff; then each candidate gets `pool·score / Σscores`
  (integer division); the highest total wins, a tie goes to the earlier list position. town +0x6f1 := the winner,
  the rank review `0x4f75f0` runs for the old and the new mayor, +0x6f3 := 0 (new) or +1 (re-elected), popup type 5
  to the winner, a type-56 scheduler record on the first re-election.
- **So:** no bribe needs int(rep_home) ≥ 81; one bribe ≥ 75; two ≥ 70. Measured: rep 88 + one bribe → 3 + ⌊117·88/303⌋
  = 36 vs Albers ⌊117·80/303⌋ = 30, Vogelheide 27, Tancred 25 — the retail letter's exact numbers.
- **What the election wrote:** +0x6dc ff24ffff → ffffffff (the bribe spent), the placeholder ranks +0x6e4 05 05 04 06
  → 05 05 04 04 (Albers 6 → 4), +0x6f1 0xfc → 0x24 (us), merchant +0x3a5 (home rank) 5 → 6 (Lord Mayor).
- **Reputation over the year** (no levers Feb–Dec 1346): rep_home 70.0 → 10.1; social and favour ×0.99 / day, stable
  0 all year; the floor ≈ 8.2 = fleet 3.18 + company value (capped 5). Open: social fell faster than ×0.99 in spring
  (8.81 → 4.08 Apr → May) — another drain. Won on the favour pump (timber in Lübeck, +1.57 / cycle for ~100 gold:
  favour 1.39 → 80.6 in two days), one 30k bath bribe (Vogelheide, +3.0 social, +3 votes) and a 2,000 donation.
- **As mayor:** Town hall → Town Coffers enabled (lines: personal + land taxes, extra taxes, donations / withdrawals,
  guard upkeep, walls / towers, outriggers, sieges, other; Donate / Take gold). The monthly town tick `0x52a020`
  penalises a merchant mayor's social by (cur[9] + last[9] − last[3] − cur[3]) / 2 · 1e-4 when > 0 (coffer lines at
  town +0x704, last month +0x730). That penalty IS favour decay `0x4f9220`: its only caller, the monthly town tick,
  calls it only for a merchant mayor AND a positive (cur[9] + last[9] − last[3] − cur[3]) — gold TAKEN from the coffers
  (line 9) beyond the donations (line 3). rd-mayor never touched the coffers: 0 calls. **rd-mayor-coffers** (from
  `save:fbb3a1d6e85b`): Town hall → Town Coffers → Take gold (the dialog offers the whole 14,371) → OK; money +14,371,
  coffers 0, line 9 = 14,371; at 1 Mar social 2.98 → 1.53 = ×0.99²⁹ (2.23) − 14,371/2 · 1e-4 (0.72). The first
  live call of `0x4f9220`.


## Production: buildings, production records, the daily producers (probe wave 16, 2026-11-16: rd-production-chain)

From `save:aa825ce43624`: an office + iron smelter + sawmill + cattle farm in Aalborg, a workshop + pitchmaker in
Lübeck, managers in both offices, a convoy on an automatic route between them, 1 Feb → 1 Aug 1346
(`save:aa5b2b63998a`). Validated by mark / diff around each placement and against the decompile.
- **Town building entries** (pointer town +0x75c, 8 bytes): +0 row, +1 column, +2 owner, +3 type, +4 u16 link (the
  office's business chain, linked on completion), +6 u8 construction left (−5 / day), +7 u8 (0xff on the cattle farm
  only). Count u16 town +0x78e, next free town +0x760. Types (good table 0x672c2c): 0x7 workshop, 0xa cattle farm,
  0xb sawmill, 0xe iron smelter, 0x12 brickworks, 0x13 pitchmaker.
- **The office is not a building entry:** its record exists from the placement (Aalborg = office 39); capacity u16
  +0x2ec = 0 while building, 50 loads when ready — its businesses already produce into it before. Office +0x2ca next
  office in the town, +0x2cc production-record head, +0x2ce business chain head, +0x2d2 u16 business count, +0 u16 := 1
  when a producer's inputs were clamped.
- **Production records** (pool `[0x6de510]` = GAME_WORLD+0x70, 20 bytes, one per (office, business type), chained
  +8): +0 u32 productivity ×1024 (town u16 +0x848 + 16·type, ×1.03 / 1.06 / 1.10 at 3 / 6 / 9 buildings: 0x4d3490 /
  0x4d36e0), +4 u16 workers, +6 type, +7 town, +0xa u16 cap from finished buildings, +0xc u16 buildings × workers per
  building (0x6729d0: 30; pitchmaker / brickworks 15), +0xe statistics workers, +0x10 f32 capacity (the panel's %).
- **Daily producers `0x4d3780`** (per type): output credited to office +0xc4 + 4g (full potential), demand to +0x64 +
  4g, actual output clamped by the input stock (proportionally, office +0 := 1). At 30 workers, productivity 1024:
  workshop (0x50fbc0) 20·prod·W >> 10 = 600 units / day iron goods from 600 timber + 600 pig iron; smelter 1000 pig
  iron; sawmill 4000 timber; cattle farm (0x50f460) 500 meat + 200 leather from 145 salt (meat/4 + leather/10) + 40
  timber (leather/5); pitchmaker 200 pitch from 200 timber.
- **Costs:** wages / day = W · byte_672a00[type] / 3 (workshop 16 per worker); the panel's "Total cost per week" =
  7 · (buildings · town u16 +0x2c6 + wages) (smelter 3360 = 7 · (40 + 30·44/3)).
- **Limits:** workers (hired gradually: target round(+0xc × capacity + 0.4), capped at +0xa, the shortfall queued in
  0x6dd628 ≤ 12 per request — 16 / 30 → 30 / 30 in ~2 weeks), inputs in the office stock, the capacity %. NOT the
  office space (stock above 50 loads is still produced and kept).
- **Reputation:** buildings and workers added nothing to stable / social in either town (Lübeck stable 0 all along;
  social and favour ×0.99 / day). The producing town's reputation rose only through favour from selling there.
- **Money:** July (the one clean month) +21.5k cash, company value +11.1k; the office Total tab (21–27 Jul): Lübeck
  wages 3465, land tax 840, manager trade +2495, manager 224 → −1810; Aalborg 6790 / 1120 / +3612 / 91 → −4298 (the
  convoy's iron-goods sales are not in either office balance). The tab's second row reads "Costs of loan" but holds the
  business wages. June's company value fell 61k — cause not found.
- **Route ↔ office (`0x4d5200`):** price limit 0 + the amount's sign = an office transfer (< 0 ship → office via
  0x4ff6f0, > 0 office → ship via 0x500ec0 + the free hold), whole barrels / loads only; limit > 0 sell to the town at ≥
  limit, < 0 buy at ≤ |limit|. **0x500ec0 reads the store lock:** available = stock − the manager's target (+0x354) when
  bit +0x3b4 is set and a manager exists (the office table above calls that lock unread — the route reads it). In a
  convoy the lead's route drives it and every member trades (a captainless member borrows the lead's captain:
  0x503230); the stop amounts are one budget across the members. Crew takes hold space.


## Toward Alderman: the Hanse council letter, the Alderman's office, an overland route (probe wave 17, 2026-11-16: rd-alderman)

From rd-mayor's save (`save:fbb3a1d6e85b`, Lord Mayor of Lübeck, 1 Feb 1347) → `save:c050290d1f0c` (9 Mar 1347).
- **The Alderman** `u8 0x6de52c+1` (0xfc = a placeholder citizen, named through the town bytes +0x6d4 / +0x6d8 like a
  citizen mayor), his town `u8 0x6de52c+2` (5 = Cologne, also the Diet's town). The Diet = scheduler type-32 record
  (due 4 Sep 1347, +8 = the town). Town hall → Hanseatic info: "Alderman of the Hanseatic League is the competent Sigmar
  Kinski from Cologne. The following Lord Mayors have been nominated for the next Alderman election on 4. Sep 1347 in
  Cologne: …" (four mayors). rd-demotion saw `0x6de52c+1` go 0xff → 0xfc during Sep 1346: the 1346 Diet (below).
- **The letter's gate** (`0x4f75f0`, the mayor branch, while merchant `+0x37` == 0): S = 2·(rep[0] − stable[0] −
  favour[0] − social[0]) (**town 0, not home: quirk #111**) + Σ_all towns favour[i] + Σ_towns with flags `+0x2c8 & 0xC0` (stable[i] + social[i]); when
  `ftol(S) ≥ u8 0x6737b8` (120): `+0x37` := 1, `0x5326e0` (if `0x6df31c == 0`), and for the human letter type 109 into
  the letters pool `0x6dd730` (`0x4d6530`). Measured: S = 90.7 on 1 Feb (no letter); 36 Lübeck timber pump cycles on 28
  Feb–1 Mar → S = 126.1 → the letter on 1 Mar ("Official writing: Alderman", from Cologne: "…Come to my office in the
  town hall, Cologne…"). So the pump the day before the 1st is enough; favour in every town counts.
- **Offers** exist before the visit as scheduler type-50 records: +12 kind (0 found a town, 1 overland route, 2 pirate,
  3 pirate hideout, 4 not offered), +13 = the taker (0xff = open). Cologne's town hall gains "Alderman's office" (menu x
  1150, y 563); the window pages offers with < 391,736 / Accept order 497,736 / > 603,736.
- **The overland route (kind 1) accepted** (Cologne ↔ Bremen): record +8 deadline tick (5 Oct 1347), +13 := the player,
  +15 := 1, +16 / +17 the two towns, +18 = 130 rounds left, +20..+23 the delivered timber / bricks / iron goods / hemp
  (2 high bits each in +19, so ≤ 1023); both towns' `+0x76c` gain bit 0x8000 (the gate's "Overland route" entry). The
  handler `0x4eafe4` case 1, every 384 ticks: if the stock covers one round (bytes `0x672bf0` = 3 / 4 / 1 / 2) it
  takes it and decrements +18 — 130 rounds = 390 / 520 / 130 / 260 (= the guide's Cologne–Bremen totals), ≥ 195 days of
  a 215-day window; at 0 it places a barn (building type 0x27) in both towns via `0x521900` (success = both barns,
  `0x4ec354`); due ≥ deadline → letter 112 (failure, kind := 5 — read, not played). Delivered at the gates (town gate →
  Overland route, a non-citizen may deliver) 4 + 7 Mar; the first round consumed on 9 Mar (130 → 129).


- **The Diet = the Alderman election** (code read 2026-11-17; answers rd-demotion's 0xff → 0xfc): the type-32
  record's handler `0x4dbbd0` is the ONLY writer of `0x6de52c+1`. State byte 0 (`[rec]` low byte == 0, the setup):
  +23 := the Diet town (`0x6de52c+2`), candidates from `0x529700` into +8..+11 — slot 0 the incumbent's town (score
  200 for a citizen Alderman), then Hanse towns (`+0x2c8 & 0x40`, not the Diet town) whose mayor is a citizen, ranked
  by population `+0x2d4`, then merchants (not the incumbent) whose home town has bit 0x40 and **merchant `+0x37` ≥ 4**,
  by the score `0x4f73d0` (the letter gate's S, quirk #111) — inserted only when it beats a seated candidate, and the
  citizen-mayor towns all score 200, so a merchant needs S > 200 (then slot 0, which also wins ties); a town slot whose mayor byte is ≤ the merchant count is stored as that merchant | 0x80 (`jbe`:
  off by one, harmless), else the town index. +22 = the count of merchant-held town seats (town `+0x6dc..+0x6df`
  bytes below the merchant count), +20 the bitmask of merchants with home rank ≥ 4 (votes: 1, 2 at rank 6, 3 at 7),
  +21 derived from the two against a total of 38; the remaining 38 − votes are pre-split over the candidates by
  population / score into +16..+19 (exact split not re-derived). State ≥ 0xFC
  (the result): +12..+15 += +16..+19; every town's `+0x6dc` dword := −1; the winner = the max vote byte; a town
  candidate makes its CURRENT mayor Alderman (a citizen placeholder byte as is — **so the Sep 1346 0xff → 0xfc was a
  Diet won by a citizen-mayor town**; if that town's mayor has meanwhile become a merchant, the old Alderman stays),
  a merchant candidate makes him Alderman and his home town the Alderman's town; letters 37 (us) / 6 (others); the old
  and new Alderman's ranks re-reviewed (`0x4f75f0`); the record re-armed +93,440 ticks (365 days) with +23 = the new
  town. `+0x37` = the mission counter (next section).

## Alderman missions: one at a time, the pirate hunt, failure, the candidate counter (probe wave 18, 2026-11-17)

rd-mission-lock (`save:c050290d1f0c` → `save:d65b0ff5741c`), rd-pirate-hunt (rd-alderman's run @8755, before its
Accept → `save:4e0bfcd8d6e0`, 9 Mar 1347), rd-overland-fail (`save:c050290d1f0c` → `save:a6f18b24e77a`, 20 Dec 1347).
- **Merchant `+0x37` = the Alderman-candidate counter:** the Hanse letter sets 1 (`0x4f75f0`); each mission success
  `0x4ec354` adds 1 (letter 111 "Contract completed"; the letter flagged 0x80 when it reaches 4) — measured 1 → 2 on
  the pirate hunt; a failure leaves it. The Diet's picker `0x529700` admits merchants at ≥ 4 (above) = 3 missions. No
  money or reputation from the success itself.
- **One mission at a time:** `0x4ec694(merchant)` = the type-50 record whose taker (+13) is the merchant (0xffff if none;
  only while `+0x37` ≠ 0). The Alderman's office `0x5e6730` builds the offer pages + Accept only on 0xffff (else it shows
  the held mission's text); the Accept op 0x4b → `0x53b440` re-checks it (`0x53b4b6`) and refuses silently. Accept
  also needs: type 50, taker ≥ the merchant count, kind < 5, `+0x37` ≠ 0; it writes +13 := merchant, +15 := 1 and the
  deadline +8, then `0x4ebf54`.
- **Offers:** generated by `0x5326e0` (callers: the letter gate `0x4f75f0` and `0x5dfa60`, the office's init — new offers
  appear when the office is opened); op 0x85 `0x53fd10` creates / de-duplicates, op 0x86 withdraws invalid ones (kind
  := 5; validity `0x532c50` per kind). +14 = age (+2 / 512 ticks); at ≥ 63 an AI candidate (merchant `+0x37` 1..3) takes
  it or it is dropped (~63 days). Kind 0 (found a town) only while the town count `g_game_world+0x10` < 26; +20 = the
  site (of 40; the window words the region by thresholds 6 / 13 / 16 / 28 / 33: 34 = "East", 17 = "North"), +21 =
  `byte_672d50[site]`; success = town[+22] `+0x76c & 0x100` (checked every 512 ticks). Kind 3 (hideout): +16 = the
  pirate-fleet slot of `0x6dd7ac`, +17 = that fleet's +14. Pager y = 729 or 736 depending on the text (read `rd text`).
- **The pirate hunt (kind 2):** +16 u16 = the pirate's ship (status 0x12), +18 / +20 = its captain person's bytes +2 /
  +3; deadline ≈ 4 weeks. The tavern informer (720 gold) names the waters ("…doing his worst in the waters of
  Rostock"), built live from the ship's position. A **capture counts like a sinking:** the boarding handler `0x540520`
  and the sinking path `0x50bfd0` both call `0x4ec864` for a status-0x12 ship — victor == taker and the captain still
  matches → +22 := 1; else (taker) +22 := 2 (failure letter); an untaken offer → kind 5. Then `0x4eafe4` case 2: +22 ==
  1 → `0x4ec354`. Played: a cog at weapon strength 96 never got a fight (the crayer outruns it: base speed cog 520,
  crayer 693, u16 `0x67366c`); at 48 the pirate engaged, fled at 71 %, and the second battle boarded him.
- **Failure (kind 1 played to its deadline):** `0x4eafe4` at +8: letter 112 ("Hanseatic League withdraws its contract —
  You were unfortunately not able to fulfill the contract…"), +12 := 5, re-armed +7,168 ticks (28 days), then freed —
  the office stays blocked ~4 weeks after the letter. `+0x37` unchanged. rd-overland-fail also saw home reputation
  106 → 12.7 between Mar and Dec 1347 (a Lübeck siege from 10 Dec; cause not attributed).

- **Ported (2026-11-17, `src/career.c`, rhost shadow 0 divergences):** the score `0x4f73d0` (career_hanse_score, 30k
  calls / 14 scenarios), the held mission `0x4ec694` (career_held_mission, 29k / 10), the pirate-ship callback
  `0x4ec864` (career_pirate_defeated, 5 / 4 — incl. rd-pirate-hunt's capture), the merchant's title byte `0x4f9430`
  (career_merchant_title: a = +0x15 + value/40000, b = +0x1b; the a ladder 0..7 when b/120 ≤ a/200, else the b ladder
  8..14 — 8.8k / 13), the Diet's picker `0x529700` (career_diet_candidates: the 24-byte candidate rows — towns,
  titles, ranks, name bytes, merchants; quirk #112 — 330 / 8), the placeholder ranks `0x529f20`
  (career_town_placeholder_ranks, quirk #113). Not yet: the Diet handler `0x4dbbd0` (needs the rank review `0x4f75f0`,
  `0x5299f0` and the letter / poster seams), Accept `0x53b440` → `0x4ebf54` (the handler `0x4eafe4` +
  the success `0x4ec354`: ported 2026-11-18, below).

## The overland route completed, the 1347 Diet (probe wave 18, 2026-11-17: rd-overland-route)

`save:c050290d1f0c` (9 Mar 1347, 129 rounds left) → `save:a6ddc058987c` (9 Oct 1347, success, `+0x37` = 2).
- **The record** (pool index 63 in this save): +0 next round tick, +8 deadline, +18 rounds left, +19..+23 the stocks;
  the gate panel's "x / total" column = the stocks. **The gate draws from every own ship docked in that town** (also
  ships still docking: "your warehoused goods").
- **`0x4eafe4` case 1, refined:** a round the stock can't cover consumes nothing but still moves the due tick +384;
  after a consumed round, if due ≥ deadline and the stock covers every remaining round, the deadline := due + 512 — so
  only having the TOTAL in stock by the deadline matters, not the pace. At 0 rounds the deadline is pushed every pass
  (it can no longer fail); success waits for both barns (type 0x27, owner 0xff; +6 = 100 when placed, linked into town
  +0x764 at 0): round 0 on 18 Sep, success on 9 Oct, after the original 5 Oct deadline. Then the record is freed.
- **Supply:** everything in stock by 1 May (~290k in materials at rising marginal prices; cargo on the way back +87k).
  Hemp is the bottleneck: ~10 per town Hanse-wide, +1–4 per town per week.
- **Success:** popup "Contract completed — You have completed the overland trade route between Cologne and Bremen…",
  letter 111 "Reputation" signed by the Alderman; `+0x37` 1 → 2 (`0x4ec354`, the only merchant byte besides money and
  the daily floats); reliability / reputation unchanged. Five new offers at once (kinds 2, 1, 3, 0, 4; kind 1 Ladoga ↔
  Novgorod, 90 rounds = the guide's 270 / 360 / 90 / 180). Home reputation fell 106.5 → 24.2 over the seven months
  without pumping (rank stays 6).
- **The 4 Sep 1347 Diet** (type-32, pool index 0): candidates +8..+11 = towns 05 15 06 10 (Cologne, Reval, Bremen,
  Visby: four citizen mayors; we, at `+0x37` = 1, not listed); pre-split votes 0e 07 07 07 → the result 0e 09 06 06 in
  +12..+15; re-armed exactly +93,440. "The Lord Mayors standing for election got the following number of votes: Sigmar
  Kinski from Cologne: 14 votes / Niels Wallenstein from Reval: 9 votes / Tancred Kubatzki from Bremen: 6 votes / Erik
  Malberg from Visby: 6 votes / Therefore Sigmar Kinski has been elected." `0x6de52c+1/+2` stayed 0xfc / 5.

## Alderman elected: two pirate hunts, the 1348 Diet (probe wave 18, 2026-11-17: rd-alderman-elected)

`save:a6ddc058987c` (9 Oct 1347, `+0x37` = 2) → `save:649e03d79d3f` (Sep 1348, **Alderman**, home rank 7).
- **Missions 3 + 4 = two pirate hunts** (Walpot again in a new offer, then Harkon's "Soltwedel"): a crayer with 28 crew +
  cutlasses captures in one auto battle; a weaker prize crew (19 / 13 cutlasses) was boarded and lost — the outcome is
  deterministic (the popup's X after 7 / 23 / 61 ticks: the same loss). `+0x37` 2 → 3 → 4; the 4th letter (flagged
  0x80) adds "You will be added to the list of candidates standing for the next Alderman elections". No money or
  reputation from a success. In `0x4ec354` a kind-0 (found a town) success adds 1 to `+0x37` TWICE.
- **Hanseatic info `0x5e39f0`** lists the picker's four, then the player as a 5th line when `+0x37` ≥ 4 but not picked
  (S = 63); at S = 309 we were first: "The well-mannered Georg Stromberg from Luebeck".
- **Only human merchants vote** (merchant `+8 == 0`); `0x548ca0` is the event poster (type 0xd). No vote dialog; our 2
  rank votes don't show in the totals.
- **The pump** (Lübeck, 30 Aug 1348, per 10 units bought / sold back): fish −0.40 / +1.92, grain 0 / +0.77, cloth
  −0.32 / +0.37, pottery −0.88 / +0.63, whale oil −1.03 / +0.52; best: the cog buying grain 25 + fish 14 and selling
  them back, +2.18 / cycle for ~400 gold, ~8 ticks of game time. Favour has no cap. 114 cycles: Lübeck favour 17 →
  290, S 37 → 309. **January trap:** rep_home is rebuilt once a day (~tick 50), the mayor election runs at tick 250 of
  21 Jan — pump on the 19th or earlier (re-elected with rep_home 88.55; re-election count `+0x6f3` = 1).
- **The 4 Sep 1348 Diet:** candidates a4 05 15 0f (us | 0x80, Cologne, Reval, Stockholm), +20 = 01 (us, rank ≥ 4),
  votes 0f 09 06 04 → `0x6de52c+1` 0xfc → 0x24 (us), `+2` 5 → 9 (Lübeck), home rank 6 → 7, re-armed +93,440 with +23 =
  9 (the next Diet in Lübeck). "Georg Stromberg from Luebeck: 15 votes / Sigmar Kinski from Cologne: 9 votes / Niels
  Wallenstein from Reval: 6 votes / Anton van Berge from Stockholm: 4 votes / Therefore Georg Stromberg has been
  elected." Lübeck's town hall gains the Alderman's office (1150,563): "Nothing special has been happening of late."
- Social stood at 1.86–1.87 in EVERY town in Oct 1347 (Lübeck 2.07), ×0.99 / day — source unknown (not `0x4ec354`).

## The Alderman's powers: the office, Hanse Days, weapons (probe wave 19, 2026-11-17: rd-alderman-powers)

`save:649e03d79d3f` (in-game save **`candidate`**, 5 Sep 1348: the Alderman save; `alderman` / `AUTO` are older) →
`save:7fc0d774734d` (`alderman2`, 16 Mar 1349). Ui: ui-map.md "Alderman's office".
- **The office as Alderman** (Lübeck town hall): "Meetings" ("Nothing special has been happening of late.") / Tasks
  (497,766 toggles). Tasks offers all five kinds to the Alderman too (found a town W, overland route E, pirate hunt,
  hideout, prosperity of a North town). Opening it ages offers (+14 += 2), withdraws / re-creates a kind-4 record.
- **Town events = scheduler type-48 records:** +8 the event tick (0 once a Hanse Day is called on it), +12 the
  recommendation (0 pirate fleet, 1 blockade, 2 boycott, 3 large fine, 4 moderate, 5 small, 6 no action), +18 the
  offending town, +19 the kind (0 export tax, 1 extra tax, 2 / 5 pirates despatched, 4 Hanse coffers plundered, 6
  trading offices plundered). Writers: the extra-tax path `0x4eab94` and `0x53fca0` (from the op dispatcher). The
  office lists those with +8 ≠ 0 due within 29 days (`0x4d9ea0`): "A Hanse Day could be called due to the following
  events: …", then the advisor's recommendation ("The competent Lord Mayor … recommends no action against …").
- **Calling a Hanse Day (op 74)** → a type-33 record due +14 days: +8 the Diet town, +9 offender, +10 kind, +11
  recommendation, +14 the measure (6 no action … 1 blockade), +15 bribed seats, +16 / +17 pending yes / no, +18 / +19
  cast, +22 the human-voter mask. **The vote `0x4dc1f0`:** AI votes = 38 − merchant-held seats − human rank votes, the
  "no" share = (2·recommendation − 2·measure + 7 + (Σ town+4) mod 5) / 16 (cap 16/16); our 3 rank votes (rank 7) go to
  yes, each bribed seat moves to yes. A moderate fine against a "no action" advice: 11 / 24; a small fine 16 / 19 (a
  tie fails); with two Lübeck councillors bribed at 60,000 each (35,000 refused) **15 / 18 → carried 20 to 18**.
- **A fine** (80k small / 120k moderate / 160k large, capped at the offender's coffers): Novgorod coffers `+0x700`
  −80,000 (line [10] `+0x72c` += 80,000); every other town's line [4] `+0x714` += 80,000 / 23 = 3,478. No `+0x2c8` bit.
  Boycott = a type-35 record, blockade type 36, the pirate-hunt fleet type 52 (from code; the status bits 0x400 / 0x200
  not seen: a boycott of Oslo against a "no action" advice was rejected 35–3). Bribed seats (town `+0x6dc`, 0x24 =
  us) outlived the Hanse Day, back to −1 by 1 Mar 1349 (cause not found).
- **Weapons (`0x5aaa30` / `0x5aada0`):** ship weapons need your own office in the town (`0x5308a0`); hand weapons need
  the town's mayor OR (an office there AND `0x6de52c+1` == you). So the Alderman only extends HAND weapons to towns with
  an office — the guide's "weapons in any town" is wrong for this build (Hamburg, no office: both greyed).

## The Diet `0x4dbbd0` and the Hanse Day `0x4dc1f0` ported (2026-11-18, `src/career.c`)

Both scheduler handlers keep their phase in the **low byte of the record's due tick** (+0): each call bumps the due tick
(+10 after the set-up, +1 per casting step), so the phase walks 0 → 10 → … one tick at a time.
- **The Diet (type 32)**, phase 0: the picker's four (a merchant slot = merchant | 0x80 when the merchant ≤ the count —
  retail's `jbe`), +22 = merchant-held council seats, +20 the human mask (bit n = the n-th HUMAN, voter or not), the
  AI votes 38 − (seats + rank votes), shared by weight: a merchant = (int16) score, a merchant-mayor town = 200 >> 2, a
  citizen-mayor town = (pop − base)·200 / (max − base) (max ≥ 64; base from the citizen towns' min). Phases 1..0xbf:
  slot `phase & 3` casts one vote only while no other slot has more pending; 0xc0..0xfb cast regardless. ≥ 0xfc:
  every town's seats := 0xff ×4, the winner (first with the most), the notice 0x11 + letter 37 (the local player, then
  `0x5499f0`) or 6, the rank reviews (`0x4f75f0`: the old Alderman per town, the new one for town 0), the placeholder
  ranks, the text `0x5299f0`; re-armed +0x16d00 (a year) at phase 0.
- **The Hanse Day (type 33)**, phase 0: a Hanse offender drops the record; the human mask counts only voters (rank ≥
  4: the n-th voter). Phases 10..0xe7 alternate yes / no (`phase & 1`): a pending vote is cast when it exceeds town 0's
  dword +4[phase & 15] masked by 232 − phase; the human votes (+21) one per tick. 0xe8 tallies the rest; ≥ 0xe9 the
  chronicle (kind 11, to all) and the measure: a fine (to the offender's coffers, shared out cat 4 with rounding
  (rest + left/2) / left), or the record rewritten in place as the follow-up (type 52 pirate fleet with the Alderman's
  town / 36 / 35 with the offender, +0x100 ticks).
- Evidence: shadow Diet 732 calls / 3 scenarios (rd-demotion, rd-overland-route, rd-alderman-elected), Hanse Day 1,350 /
  3 (rd-alderman-powers, rd-overland-route, rd-alderman-elected), 0 divergences — after the shadow learned to rewind
  the host-side handle / fiber sequences (in-process-retail-host.md §9). Hybrid PASS on the four.

## The Alderman-mission handler `0x4eafe4` + the success `0x4ec354` ported (2026-11-18, `src/career.c`)

`career_alderman_mission` (spec in career.h). Read from the code, beyond the sections above:
- **An open offer** ages +2 per 512 ticks to 63; then the LOWEST-indexed AI merchant with 0 < `+0x37` < 4 and a
  positive (int16) score takes it, due += (clockword & 0xffff) + 0x300; with none it is freed.
- **The deadline** (any kind): the taker loses 1.0 stable reputation in every town with `+0x2c8 & 0xC0` (`0x4f9170`,
  AI takers too); a human gets chronicle 112, notice 0x1e, letter 36. **A failed overland route is re-offered:** a new
  type-50 record (kind 1, deadline +0xBA00 = 186 days, +13 := the first town's index, +19 0xff, +20 dword −1).
- **Kind 4 (prosperity):** success when town +18's population ≥ +16 (u16), checked every 0x700 ticks, the last check
  pinned to deadline − 1.
- **Kind 3, searching:** the poll step shrinks with the nearest taker ship's distance² (< 4096: 22, ≤ 1024: 12, ≤ 512:
  6, ≤ 256: 2; else 64); every ship within < 200 re-runs the discovery. Found: the step is 31, & 7 / & 3 / 1 closer in.
  At distance 0 a convoyed ship takes its whole convoy (flags 0x20, status 0x14), a lone ship is wrapped in a new
  convoy; the battle joins an open battle of that fleet (`0x6130b0`) when the fleet is ready (`0x515d00`), else a new
  one (`0x611d80` / `0x5fbfe0`, +20 := the ship).
- **The success** (all kinds): chronicle 111 to all (−2), and for a human to him + notice 0x1f; the local player's
  letter is 31 + kind with the two kind bytes, then the office window refresh.
- The barns' tile search starts from uninitialized stack (quirk #114).
- Evidence: shadow 1,945 calls / 10 scenarios (rd-alderman 82, -elected 137, -powers 202, rd-found-town 626,
  rd-mission-lock 10, rd-missions-start-1 4, rd-overland-fail 283, rd-overland-route 291 incl. the barn round,
  rd-pirate-hideout 230, rd-pirate-hunt 80), 0 divergences, 2 skipped (arena commit moved mid-call).

## The Accept set-up `0x4ebf54` and the offer validity `0x532c50` ported (2026-11-18, `src/career.c`)

`career_accept_setup` / `career_offer_valid` (specs in career.h). Read from the code:
- **Accept runs once** (+15 := 1), for an AI taker from `0x4eafe4` and for a human from the Accept op `0x53b440`.
- **Deadlines:** kind 1 = now + ((d >> 1) + d + 20) days, d from the route table `0x672bf8` (seven pairs of static town
  rows `GAME_WORLD+0x18[town]`: 3–4 80, 9–10 130, 11–13 30, 12–14 40, 28–31 120, 36–37 60, 38–39 90; any other pair 155
  days); kinds 2 / 3 = the end of the day 30 days on ((now + 0x1e00) | 0xff); kind 4 = a year (| 0xff), the target
  rewritten to (population + 2000) rounded down to hundreds (u16). Kind 0 has no new deadline: it wakes the town
  (`0x531d50`), sets the town's founder `+0x6f1` := the taker and allocates a type-57 record (+8 = the town) a day on.
- **Kind 1 flags both towns' `+0x76c` bit 0x8000** (the route); `0x532c50` refuses a route offer while either town has
  it. The chronicle 0x80 carries the deadline as day + (month + 12·year − 1).
- **The Alderman's name** (`0x5333c0`): a citizen Alderman's comes from the placeholder slot 3 − (byte & 3) only while
  his town's founder byte is no merchant; a founded town's (founder = a merchant) uses slot 0. The mission handler's
  own inline copy (`chron_head`) skips that check, as retail's does.
- **Validity of an open offer:** kind 0 the site row is no town's and no pirate fleet sits on it; kind 2 the ship is
  still status 0x12 with the same side bytes; kind 3 the fleet slot still holds a fleet at the site; kind 4 the town is
  still under HALF the target (signed). Taken records and other types are always "valid".
- Evidence: shadow career_accept_setup 9 calls / 5 scenarios (rd-alderman, -elected, rd-found-town, rd-pirate-hideout,
  rd-pirate-hunt: kinds 0–3; kind 4 not reached by the corpus), career_offer_valid 1,127 calls / 10 scenarios, 0
  divergences.

## The rank review `0x4f75f0` ported (2026-11-18, `src/career.c`)

`career_rank_review` (+ the rank letter `0x4f7510` and the letter lookup `0x4d7ac0`; spec in career.h). Read from the
code, adding to "The monthly rank review" above:
- **Who "self" is:** the review compares the Alderman byte and the town's mayor `+0x6f1` with the OWNER byte
  (`office+0x2c4`) of the office at the merchant's office head `+0xc`, not with the merchant's index — the same thing
  while he owns an office; with no office (head ≥ the office count) it is 0, i.e. merchant 0's identity.
- **The Hanse letter (the mayor branch)** needs `(int16) S ≥ 120` (the .rdata byte `0x6737b8`), S = `0x4f73d0`'s
  score (quirk #111). It sets `+0x37` := 1, calls the offer generator `0x5326e0` while `0x6df31c` == 0, and for a
  human sends chronicle 109 to him: +5 the Alderman's town, +8 = 4 with the town's placeholder name bytes for a
  citizen Alderman (+8..+10 stay 0 for a merchant Alderman), +11 his title, +12 / +13 his name bytes.
- **Rank 0 → 1 away from home** (a human): `+0x24` += 1 and chronicle 0x82 (w8 title, w10 the HOME rank, the name
  bytes). At home nothing is sent.
- **The rank letter** (`0x4f7510`, value short of the step's threshold) goes only for the home town and a human, and
  only once per level: it walks his letters (pool `0x6dd730` from merchant `+0xa`) for a kind-95 record with w10 == the
  level; none → chronicles 94 then 95 (one record, the kind byte rewritten between).
- The rep tests are `fcomp` m32 against .rdata floats 7 / 12 / 20 / 40 / 60 (C0 → skip, so NaN skips); the value
  tests are signed.
- Evidence: rhost shadow 515,138 calls / 87 scenarios, 0 divergences (the new-game burst at frame 311 shadowed 64 per
  frame, the rest run as retail); hybrid PASS 88/88.

## A boycott passed and run to its end (probe wave 20, 2026-11-19: rd-hanse-measure)

`save:7fc0d774734d` (`alderman2`) → `save:7a8902d33741` (in-game save **`measure`**, 3 Jun 1349, ~275k gold).
- **The event:** a type-48 record by 1 Apr 1349: offender Bergen (0x0b, not a Hanse town: +0x2c8 0x40 clear), kind 0
  (export tax), advice 2 (boycott). The office: "On 30. Mar, Bergen revoked an export tax on iron goods." / "The
  competent Lord Mayor Anton van Berge from Stockholm recommends a boycott of Bergen." (The Hanse Day letter later
  says "import tax": the texts disagree.)
- **The vote:** measure = advice → k = 7 (Σ mod 5 = 0): 20 pending yes / 15 no, our 3 rank votes → **carried 23–15**,
  no bribe. The type-33 record was rewritten in place to **type 35** (16 Apr, +20 = Bergen, +22 0xffff).
- **The record (`0x4e09d4`):** phase 0 + 1 in one stride (we were the only participant: slot +8 = 0x24; Bergen +0x2c8
  |= 0x400; a convoy 29 built by `0x50ac40`, lead an AI ship in Bergen, status 9); phase 2 on 26 Apr (the slots
  cleared: our ship had joined, so no penalty `0x4f8ca0`), 3 → 6 on 6 May (+16 := due + 0x1c00), 6 → 5 → freed 3 Jun
  (the +16 window ran out; +0x304 went 17 → 33 → 28 → 18 → 8, never < −10): +0x2c8 &= ~0x600, +0x6f0 := 0xff, the
  convoy's ships to the port list (our cog: status 0 in Bergen, +0x138 = 32).
- **Letters:** "Boycott of Bergen … You have been chosen to guard the port of Bergen … Ensure your ship joins the
  boycott convoy by 26. 4. 1349 at the latest." (joined in Bergen via Create convoy 1168,318 → "Join convoy …");
  "Boycott ended … We return it herewith unscathed into your care."
- **Breaking it on purpose:** our snaikka docking (status 3) in Bergen → phase 3's op **129 (0x81)** → `0x53fa80` → a
  type-5 "smuggler caught" record (the indictment letter 1 May), the verdict 9 May: a **fine of 24,500** as a type-1
  loan record (lender 0xff = the town, 20 days), unpaid → seized 29 May. The boycott's due jumped to the next day
  boundary (the `| 0xff` + 1 of phase 3).

## A blockade forced through and run to its end (probe wave 20, 2026-11-19: rd-hanse-blockade)

`save:7a8902d33741` (`measure`) → `save:f94ff247334a` (in-game save **`measure2`**, 9 Sep 1349). **No longer
Alderman** at the end: the 4 Sep 1349 Diet elected Sigmar Kinski of Cologne (13 / 8 / 5 / 4), `0x6de52c+1` = 0xfc.
- **No event ever advises a pirate fleet (0), and a blockade (1) only after an extra tax ≥ 200,000** in a non-Hanse
  town (`0x4eab94`) — a council vote that size cannot pass (the 10 % yes floor of `0x4e9a94` kind 0). The other
  writers: `0x4dd530` advises 6 only, the event roll in `0x4e0334` (rand & 3) + 2. **So types 36 / 52 need bribes**
  (and 52 also a non-town offender).
- **The vote:** London "despatched pirates" (kind 2, advice 2 boycott); the measure blockade against it. The mod-5
  term depends on the Hanse Day's date: called 27 / 28 / 29 Jun → k = 11 / 12 / 9; 29 Jun + 3 bribed seats (60,000
  each; Lübeck 3, Cologne 0 / 3) → carried 20–18 on 13 Jul.
- **The type-36 record:** no participant (no human with ≥ 5 ready ships); phase 1 (15 Jul): London +0x2c8 |= 0x400, a
  convoy of two AI ships (status 9, +0x39 = London), notice "Ships of the Hanseatic League are blockading the harbour
  of London.", letter "Blockade in London … no ship will be permitted to either leave or enter the port."; phase 2 →
  4 (24 Jul): |= 0x200; phase 4 daily while +0x304 ≥ −20 (it fell ~1.3 / day: 31 → −21 by 8 Sep); 9 Sep → 5 → freed:
  +0x2c8 &= ~0x600, the ships to port (status 0, +0x3c 0x60, +0x138 32), letter "Boycott ended" ("… the Blockade of
  London has ended today, as the Town could see its dependancy on the Hanse.").
- Bath-house bribes: the 7 % citizen roll is reused for 256 ticks after leaving; 30,000 refused, 60,000 taken.

## The Hanse Day follow-ups `0x4e09d4` ported (2026-11-19, `src/career.c`)

`career_hanse_followup` (types 35 boycott / 36 blockade / 52 pirate fleet; spec in career.h) + `0x4f8ca0` (the
participant penalty: 3.0 off standing +0x120[town] in every Hanse town, +0x22 −= 60, +0x1e −−) and `0x4f92b0` (a
merchant's ready ships / 5) inline. Read from the code:
- **Participants (phase 0):** humans only; a merchant with > 1 ready-ship unit and fleet size +0x478 > 10 takes TWO
  entries (n and +0x478 / 2). The bubble sort never moves entry 0 (its passes stop at the pair (i, i+1), i ≥ 1). A
  boycott takes 2 slots and one per merchant, the others 8. Each gets chronicle 72; at phase 2 every slot still held
  (a merchant who did not join) costs `0x4f8ca0` once per slot + chronicle 76.
- **Blockade (36):** +0x2c8 |= 0x400 (phase 1) and 0x200 (phase 2), the notice 0x2a + letter 23; it holds while the
  town's +0x304 ≥ −20 (daily), then +0x6f0 := 0xff and phase 5 ends it when the convoy is on the convoy list: the
  chronicle 92 (+12 = town | 0x100 when blockaded, w14 = his ships in the convoy) and the ships go to port.
- **Boycott (35):** +16 = now + 10 days, re-armed once + 28 days; ends early when +0x304 < −10.
- **Pirate fleet (52):** the convoy goes status 11 (assembling, 64 steps), then 22 at the Alderman's town's site
  (`0x6ddbb0`), chases the first pirate-fleet convoy lead (status 18) until +16 = due + 0x1f00 + 75·convoy, returns,
  and within distance 10 reports to every human (`0x4f3af0`) and goes status 15.
- Evidence: shadow 145 calls on rd-hanse-measure (35) + 42 on rd-hanse-blockade (36) + 146 on rd-mayor, 0 divergences; 52 is host-tested
  only — **and unreachable in play in this build** (2026-11-24, read): a Hanse Day becomes type 52 only on measure 0.
  The human's office sends measure 0 only from the boycott button when the event's offender (+18) ≥ the town count
  (`0x5e87d0`: `+18 < count ? 2 : 0`), and an AI / citizen Alderman calls measure = the advice with offender := 0xff
  when the advice is 0 (`0x4ea594`). But every type-48 writer names a real town and never advises 0: `0x4e0334` (a
  non-Hanse town, advice (rand & 3) + 2), `0x4dd530` (a town, advice 6), `0x4eab94` (advice 1 on an extra tax ≥
  200,000). So 52 stays host-tested (an oracle could still drive it).

## The town event `0x4ea594`, the extra tax `0x4eab94` and the trial `0x4e5b84` ported (2026-11-24, `src/career.c`)

Scheduler types 48 / 49 / 5 (the dispatcher `0x4d85c0` cases 0x30 / 0x31 / 5; specs in career.h). Read from the code:
- **Town event (48)** with a **human Alderman**: day 0..10 after the event tick +8, the chronicle 119 (to all; kinds 5 /
  6 only to him, no notice) + the notice 0x21; day 10..20 a reminder (+14 = 1); after day 20 the last one (+14 = 2) and
  **his standing −1.5 in every town with +0x2c8 & 0xC0** (`0x4f91c0`) for an event left uncalled — unless the advice is
  "no action" (6) or the kind is 5 / 6. An **AI / citizen Alderman** calls the Hanse Day himself one day after the
  event: a type-33 record due on a free day (`0x4d9fc0`: ≥ 512 ticks from any Diet / Hanse Day / meeting of that town
  within ±256), the measure = the advice, offender 0xff when the advice is 0; the chronicle 120 names him and the date.
- **Extra tax (49):** the tax T goes to the town's ledger cat 2; each office owner pays (T/2)/n + (T/2)·w/W (w =
  office +0x2d2 + +0x2d4 + 1), money first, the rest as **forced loans** (type-1 records of ≤ 250,000, due a week on);
  the chronicle 108 to each. An outside payer (not the mayor, home elsewhere) in a town with +0x76c & 0x100 that is not
  Hanse raises a type-48 event: kind 1, advice 5 − T/50,000 (≥ 200,000 → 1 blockade), the advisor = the first Hanse
  town whose mayor is not human (+13..+17: name, town, title, rank).
- **Trial (5):** stage 0 announces (chronicle 25 / 10, notice 0x1b), rolls +18 / +20 (rand; 0xffff + op 128 in a
  network game), due += 8..15 days. Then the accused loses his council seats in the court town (and the crime's town
  unless he held 2): **2 seats acquit, 1 seat acquits unless +18 > 20,000**, none convicts. Conviction: a term t by
  crime (10–20, 30–50, 2–8, 60–80, 15: (+20 & 7) + 10 → jail), standing −1 / −2 / −4 / −6 / −8 in one or two towns, a
  **fine 500·(max(value +0x46c, 5000)·t / 500,000 + 1)** (≤ 32.75M) as a type-1 debt (the 24,500 of rd-hanse-measure);
  if his home town has +0x2c8 & 0x20000 the fine is taken in good (flags >> 18) & 31 from his court-town office instead
  when its stock covers ftol(f32(F) / base price), rounded to whole units; crime 15 = jail: +0x608 bit town, a type-55
  record for 7·t days.
- Evidence: rhost shadow on Windows career_trial 260 calls / 42 scenarios, career_town_event 37 / 27, career_extra_tax 1 / 1
  (rd-extra-tax), 0 divergences. Unexercised: forced loans and the type-48 raise of the extra tax; the goods fine; jail
  (crime 15) -- since reached by rd-pirate-line-2 (conviction with no seats, type-55 record, expiry), not yet shadow-checked; the
  trial in a network game.

## Loans and debts: the type-1 handler `0x4db4e0` + the collection `0x4f6570` ported (2026-11-24, `src/career.c`)

Every loan, fine and forced loan is a type-1 record (spec in career.h): +8 amount, +16 lender (≥ the merchant count =
the town), +17 borrower (≥ the count = a citizen borrowing from us), +18 a reminder flag, +20 the town. Due: the
**collection** — money first; short of it, his office in the town is **emptied**: every good sold to the town at the
current sell price (0x52e1d0), the stock moved into the town's, an overpayment refunded; no office → the cargo of his
first ship docked there (only while the seized total stays < 65,000); then, if ≥ 90 % is still owed and the town is not
his home, the same in his home town. A lender merchant gets the amount and returns the rest; the rest is re-armed 10
days later (a human or a merchant lender) or dropped (an AI owing the town). Quirk: a partial money payment reports
only the LOW WORD of the money in the chronicle 19. Evidence: rhost shadow on bunker 47 calls / 5 scenarios (rd-loan,
rd-loan-default, rd-grant-loan, rd-hanse-measure, rd-trial-acquit), 0 divergences.

## Immigrants: the type-0 handler `0x4db330` ported (2026-11-24, `src/career.c`)

One standing record brings people: on its due tick +12 people join town +16 (+0x1c += +12, the arrivals counter
+0x996 += 1); the next wave is 40·Σ town+0x328 − Σ town+0x1c people (0 when not positive), due 10 days + rand & 0x3ff
ticks on, to one of the 4 towns whose site lies nearest the map point (0, 1500) (rand & 3). A network game sends op
131 instead. Evidence: rhost shadow on bunker 68 calls / 5 scenarios, 0 divergences.

## Four small scheduler cases ported (2026-11-24, `src/career.c`): types 2, 4, 11, 20

- **Type 2 = a town's election date** (`0x4dbb00`): +8 the day of the year (re-derived from the due when ≥ 365, with
  +15 / +16 day / month), +14 the town; on that day the election `0x528e60` runs, then the record re-arms for the same
  day next year at tick 0xfa. Shadow 25 calls / 5 scenarios, 0 divergences.
- **Type 4 = an AI merchant's turn** (`0x4dfc94`): the AI's think `0x4f4940` (after `0x4f42b0` when its flags have 8)
  returns the delay to its next turn; a human's record just waits 31 days. Shadow 16,387 calls / 6 scenarios, 0
  divergences (the hook now shadows 8 turns a frame: the think runs twice per shadow).
- **Type 11** (`0x4e37f4`): an AI merchant with ≥ 33,000 tries `0x52a360` in the towns of a mask, from his home round;
  a success or the tries running out frees it. **Type 20** (`0x4e7bb4`): a reminder notice (code 2) to a human
  merchant every day (kept only in a network game). Both host-tested only (no corpus call).
- **Type 3 = the 10-day world tick** (`0x4dda40`): the chronicle trim, the ships' 10-day pass `0x504970`, `0x4dcea0`,
  and (while merchants outnumber towns, not in the one-player mode GAME_WORLD+0x8a == 1) the traveller / informer steps
  `0x4dc800` / `0x4dc6b0` / `0x4dcd90` / `0x5316e0`, a 3-phase counter (+8: 0 → `0x4dca90`, 1 → `0x4dcbf0`),
  `0x4dd400` in the first 10 days of a year, `0x4dd530` / `0x4dd790`, then the child lottery (3–10 merchants from a
  random one, `0x4f69b0`). Shadow 111 calls / 7 scenarios, 0 divergences.
- **Type 7 = a feast** (`0x4e23a4`; the guests / goods rule above): an AI host only stamps town +0x2d0; the eaten amount
  is clamp(pct·served/6, 2, 99) % of the population (≥ 5), and the reputation gain `0x4f8eb0` gets served / 2. Shadow 4
  calls / 3 scenarios (rd-social, rd-marriage, rd-patrician-free), 0 divergences, 1 not compared (the letter grew the
  heap arena mid-call).
- **Type 19 = a pending agreement between two merchants** (`0x4e7a14`): kept (+64 ticks) while A's chronicle entry 30,
  B's entry 31 and the deal in the list `[0x6de584]` all exist; else what is left of the three is removed. No corpus
  call (9 trade / contract scenarios): likely player-to-player (network) only; host-tested.
- **Type 45 = an AI bidder at an auction** (`0x4e2bc4`; auctions are types 10 / 54): waits while the auction's phase ≤
  3, then raises by the auction's step (+16) while that stays within its limit (+8), taking the lead (+23, phase 4).
  No corpus call (rd-guild-auction / rd-business-auction / rd-guild-wait had no AI bidder); host-tested.
- **Type 13 = the daily weather / season step** (`0x4e4984`): 0x4f34a4 (days 59..332) or 0x4e45c4 (winter), every 4th
  day 0x4f3354, every 3rd day 0x4e3f44 (days 90..333) or 0x4e43e4 (otherwise), then 0x4f3264. Shadow 903 calls / 7
  scenarios, 0 divergences.
- **Type 6 = the shipyards' monthly experience** (`0x4e2144`): per town +0x810 += +0x814 (then 0), a running average
  +0x818 = f32(Σ yard ships +0x10 / 2000 + +0x814 / 19,600) / 26 + old · 0.96153843 (x87 per the asm), the 4 skill
  levels +0x824[k] stepping at 2,800 × word_673818[4k + level + 1]; the first level of k = 3 posts the chronicle 0x81
  (non-Hanse, +0x76c & 0x20000). Shadow 128 calls / 7 scenarios, 0 divergences.
- **Type 8 = the pirate spawner** (`0x4e2634`, + the ship census `0x509930` inline): per town two captain tests
  (`0x5269a0` / `0x5261d0` vs the side count); fewer than 3 towns with the second → `0x526a50(town, 1)` at a cursor
  stepping (step % 23 + 1) mod 37; fewer than 8 with the first and few enough sailing captains (n_AI/5 + (n_human+1)/2
  − captained ships) → `0x526a50(town, 0)` at a cursor stepping mod 29 / 37, due + 0x200; else + 0x400 / + 0x700.
  Shadow 258 calls / 7 scenarios, 0 divergences; replace-only on rd-fleet-build = the pure end (sem b8b0c8b1). **But
  the shadow run of rd-fleet-build ended at sem d22ad4f0**: the shadow leaves residue outside its compared ranges on
  some spawn (open, in-process-retail-host.md); every other scenario's shadow end equals its pure end.
- **Type 44 = the pacing record** (the dispatcher: every 0x5d00 ticks `0x4dea20`, then `0x4deba0`, then due += +12):
  `0x4dea20` sets the period +12 = 110,592,000 / (1 + total population), shortened by v = (w << 10) / (old w + 1) +
  102·level (w = the richest human's +0x474 + his offices' item counts) when v > 1024 (÷ v/1024, capped at ÷ 1.5).
  Shadow 12 calls / 4 scenarios, 0 divergences.

## Eleven more scheduler cases ported (2026-11-24, `src/career.c`): the AI's growth, loans, sieges, plague, votes

Specs in `src/career.h`; each shadowed on bunker with 0 divergences.
- **Type 43** `0x4de790` (`career_ai_fleet`): when 400 × all ships < the Hanse population, the AI merchant with the
  fewest ships orders one (op 44, kind 1 / 3 by money ≥ 40,000 and the home's yard) at the first yard from his home
  that takes it (`0x52b2c0`). 24 calls / 6 scenarios.
- **Type 42** `0x4de4f0` (`career_ai_office`): the AI merchant with the most money per office (≥ 40,000, < 6 offices)
  founds one (`0x5308a0(.., 1)`) in the Hanse town with the most wares over 1000 per office, when the AI offices there
  are not oversupplied. 20 / 7.
- **Type 25** `0x4e8e24` (`career_loan_offers`): fills the loan desks' 3 offer + 3 applicant slots (town +0x9ca / +0x9dc)
  with op 123 rolls (`0x4e8ca4`: name, amount by kind, weeks), paced by the op queue's room. 1189 / 8.
- **Type 16** `0x4e63e4` (`career_delivery`): a ship's delivery job: paid on arrival (full / (5 − days late)/5 within 4
  days / nothing), chronicle 24, the ship's +0x157 job count down. 17 / 1 (only rd-tavern-people reaches it).
- **Type 34** `0x4db7c0` (`career_shortages`): refills the 7 shortage entries at GAME_WORLD+0x90 (town, ware, price,
  amount, due) from towns out of a ware in {0, 3, 2, 11, 14, 1, 7, 8}; rebuilds every town's out-of-stock mask +0x2c4.
  x87 per the asm. 125 / 6.
- **Type 22** `0x4e8234` (`career_marriage_broker`): see "Marriage" (the AI branch is dead, quirk #115). 20 / 8.
- **Type 30** `0x4dfd44` (`career_siege`) and **type 31** `0x4e0334` (`career_siege_start`): the siege starter picks a
  candidate town and a cause (4 the mood, 2 a pirate fleet > 500, 1 the cloth trade, 0 a ware hoard — quirk #117) and
  creates the type-30 siege; the siege runs stage 2 (a human ship near the town joins, `0x5063c0`), 3 (letters 65 / 66
  and a 4,000 reward to the ship-indexed "merchant", quirk #116), 4 (the human offices' goods handed to the town,
  letter 67). 279 / 5 and 11 / 6.
- **Type 46** `0x4e9a94` (`career_council_vote`): a council's vote on a measure; the day's setup counts the 22 seats
  minus the taken ones and the human councillors (notice 0x20), the measure sets the yes share (0: the extra tax by
  sqrt(population), 1: the walls, 2: +0x9a0, 3: a level), then 1–4 ticks per vote; letter 107 with the result; a passed
  0 → the type-49 extra tax, 1 → `0x522b20`, 2 → +0x9a0 += 10, 3 → `0x52a150`. 1729 / 7.
- **Type 15** `0x4e5664` (`career_office_raid`): a hired raid on a rival's office (strength vs the office's guards
  +0x2ec / +0x2c7): caught → a crime-3 trial (type 5) + letter 116; failed → letter 22; success → up to 8 % of the
  target's money (≤ 50,000, half to the client) and goods (a tick-seeded LCG), letters 32 / 21. 3 / 2.
- **Type 28** `0x4e9094` (`career_plague`): a plague's daily deaths (quota pop / 200, from office items, town wares and
  +0x2e4), the population re-summed, chronicle 88 and the local player's popup on the first day; ends at +12. 1213 / 6.

- **Type 37** `0x4e1b84` (`career_demolish`) and **type 38** `0x4e1e54` (`career_teardown`): a building's tear-down
  countdown (+10 from 100, −1 a step below 50 else −51, every 5 ticks; damage starts it lower by 50 · hp lost / the
  type's hp `0x672bb4`); 37 also serves a pirate fleet's tile (`0x515c00`), 38 first unlinks the building from the
  town's / owner's office lists (`0x4db100` drops the records that point at it). At 0 the building is freed
  (`0x521240`) or, for types 50 / 51, turned into type 54 (a ruin). 408 / 3 and 306 / 2.
- **Types 10 / 54** `0x4e2cd4` (`career_auction`): a ship (10) or building (54) auction — phase 0 makes a ship lot,
  2 invites the humans of the +22 mask (a notice in a network game, else "An auction begins in %s tomorrow.") unless
  the town (+0x9a2) is busy with another auction, 3 prices the lot (`0x4da860` / `0x4daf10`; the step grows ×2, ×2.5,
  ×2 … to ≥ price / 25), 4–6 the AI bidding rounds (`0x4f4400` / `0x4f4550` valuations ≥ price + step take the lead),
  7 the sale (letters 44 / 45 / 46 / 93, 118 / 125 / 126 / 127; `0x509250` / `0x5256f0` pay 9/10), then the next lot or
  phase 8 (the town freed). 348 / 5.

## A pirate hideout attacked and lost (Alderman mission kind 3; probe wave 19, 2026-11-17: rd-pirate-hideout)

`save:a6ddc058987c` (9 Oct 1347, `+0x37` = 2) → `save:dbc28cae2241` (`hideout`, 13 Nov 1347, failed; `+0x37` 2).
- **The record** (type 50, kind 3): offer +16 = the pirate-fleet slot `[0x6dd7ac]`, +17 = the hideout site; the offer's
  deadline = the start of the month 7 months on (`0x5326e0` case 3). **Accept** (`0x4ebf54` case 3): +8 := now + 7,680
  (30 days), +13 := taker, +15 := 1, +20 u16 := 0xffff; letter 110 with a map ("…Find the exact location of the
  hideaway… Whatever you plunder… is yours to keep.").
- **The site table `0x6ddb90`** (52-byte entries: +0 / +4 the 22×22 icon box, +0x20 / +0x24 the position; site 1 =
  192,860, off the English coast). **The fleet object `[0x6dd7ac]`:** +0 the battle scene, +4 8-byte entries (x, y, +3
  type, +4 next, +6 hp, +7 heading; count +8 — types 48 / 49 = towers; this site had none: one 0x24 + fourteen 0x1b),
  +12 every fleet ship (linked by ship +4), +18 the reserve list (ship +6), +16 the battle convoy, +20 level, +21 dying.
- **`0x4eafe4` case 3:** a taker's ship within distance² < 200 → **discovered**: +18 0 → 1, merchant `+0xe1` := the
  site, `0x5144a0` tops each fleet's reserve up to `byte_673658[difficulty]`. A sailing (status 0xf) taker ship at
  distance EXACTLY 0 (right-click inside the icon box sends it there, `0x446e80`) → the battle: status 0x14, +20 := the
  ship; the reserve becomes a defending convoy, each refit by `0x51a4e0` to weapon strength 20·type·(lvl+1)+50.
  Success (code): +18 := 2 only when no fleet ship survived and no tower entry has hp +6 < 200 (`0x514920` returns
  survivors to the reserve), so fleeing pirates keep it open. Failure at the deadline: +12 := 5, re-armed +28 days,
  `+0xe1` := 0xff, `+0x37` unchanged; "Hanseatic League withdraws its contract", letter "Unsuccessful".
- **Played:** 7 ships in one convoy (a captain is required for the lead: the only ones were in Gdansk / Torun) vs 6
  defenders (2 cogs at 132 → 176 after the refit, 4 crayers): firepower ~200 vs ~780, every ship of ours fled
  (auto-resolve; deterministic). Accept only once an armed, captained convoy is near the site: the 30 days start at
  Accept.

## A pirate hideout destroyed (Alderman mission kind 3 won; probe wave 21, 2026-11-24: rd-hideout-won)

`save:f94ff247334a` (`measure2`, 9 Sep 1349, no longer Alderman: Kinski of Cologne) → `save:91d506b30781` (`hideout2`,
25 Oct 1349, success; `+0x37` 4 → 5, +530,250 gold).
- **Prepared before Accept:** 3 crayers + a cog Improved to level 2 (Lübeck's yard repairs 3,100 hp/day, others
  1,000), 4 bombards + 2 small ballistas per crayer, the cog 1 bombard + 7 large + 2 small ballistas: convoy firepower
  778 (crew 157, 84 cutlasses), a captain from Stettin's tavern. Defenders (site 1 "Newcastle", level 2, **no towers**):
  6 ships, the refit took the cogs to 144 / 180, the crayer 96 to 110; level-1 crayers stay at 40 (no heavy mounts).
- **The record:** Accept (18 Oct) +8 = 17 Nov, +13 = us, +15 = 1, +20 = 0xffff; discovered 19 Oct (+18 = 1, `+0xe1` =
  1); in each battle +20 = the attacking ship; after the win +18 = 2 and the fleet object's +21 (dying) = 1, reserve and
  battle convoy 0xffff; the next handler run: `+0x37` 4 → 5, `+0xe1` = 0xff, the record freed. Letters "Contract
  completed", "You have removed the pirate hideout in Newcastle …".
- **Won by attrition, three attacks:** a manual battle (20 Oct; no letter after a steered battle), an auto-resolve lost
  (22 Oct, "abject failure"), an auto-resolve won (25 Oct: "… reduced the hideaway … to wreck and ruin and have
  liberated 530250"). **The reserve keeps its hp and crew between battles** (hull heals ~1,000/day, crew never), only
  weapons are refit. **Fled pirates do not block the success** (they leave the fleet list).
- Boarding strength per ship = crew + min(crew, cutlasses) (the battle code near all_ida.c:363868): pirates carry
  cutlasses = crew, so boarding them before their crew is shot down fails.

## Founding a town: Windau (Alderman mission kind 0; probe wave 18, 2026-11-17: rd-found-town)

`save:a6f18b24e77a` (20 Dec 1347, the office open after the failed route) → `save:b9096ca98815` (18 Nov 1348, success;
`+0x37` 1 → 3: a kind-0 success counts twice in `0x4ec354`).
- **The offer** (`0x5326e0` case 0, only while the town count < 26): deadline +8 = this month + 25 months; **+16..+19 a
  business bitmask** from `0x532e30` — the 3 goods with the lowest Hanse-wide supply / demand, bit `1 << (byte_672c88[good]
  − 3)` (0x92 = fisherman / apiary / sawmill: exactly the raw-material tab the new town offered); +20 the site = a free
  entry of the 40-site table `0x6ddbb0` (52 bytes: x +0, y +4, region +16), the free site of the preferred region
  farthest from the towns (Σ of the 5 nearest squared distances); +21 = `byte_672d50[site]` (copied at Accept to
  `0x6de4e0[town]`, likely the name index); +22 0xff → the new town's index.
- **Accept wakes the town at once:** count `0x6de4b0` 24 → 25, `0x6de4b8[24]` := the site, the town array `0x6de508`
  reallocated; town 24 exists with 38 people ("The town will be called Windau. The port has already been constructed. …
  attract at least 1000 citizens by 1. Jan 1350. and construct the town wall."). In the same window offer 145 (kind 4)
  went kind 5 and a new kind-4 record appeared (unexplained).
- **Success:** `0x4ea0d4` (a founded-town milestone record) sets town `+0x76c |= 0x100` when population ≥ 1000 and
  `0x5252f0` gives 1 / 2 (or no town building of type ≥ 0x36); `0x4eafe4` checks town[+22] `& 0x100` every 512 ticks.
  0x100 is also what lets the market trade: before it every price is 0 (goods moved to the town are given away).
- **Population** (+0x2d4 total, +0x2d8 / +0x2dc / +0x2e0 / +0x2e4 rich / wealthy / poor / beggars; housing caps u16
  +0x2f8 / +0x2fa / +0x2fc): hard cap `0x51c0e0` = 400, 500 with the town hall (`+0x76c` bit 2), 1000 with the wall
  (bit 0x10; +250 for 0x20, +250 for 0x80), unlimited with 0x200. `0x51bf90` rescales the population to 4 × workers
  (town +0x844 per business + office staff); beggars fill jobs (`0x51cbe0`). Measured: 397 (cap 400, famine), 500 after
  sawmills (town-hall cap), 940 / 1000 within a month of the wall.
- **`+0x76c` building bits** (`0x521900`): 0x1 market hall (type 0x23), 0x2 town hall (0x20, needs 0x1), 0x4 weapon
  smith (type 3, needs 0x2), 0x8 armoury (0x21, needs 0x4), 0x10 the wall complete (`0x522c70`); +0x766 = wall pieces
  left (90 → 255 when complete). Wall pieces are paid from the town coffers (+0x784; stat line +0x7a0) — the player was
  paid for the materials. No Hanse bit 0x40 at the end (`+0x2c8` = 0x21000).
- **Costs** (gold / time / bricks-timber-iron): market hall 4,000 / 6 wk / 50-20-20; trading office 13,000 / 6 wk /
  50-20-20; town hall 8,000 / 8 wk / 80-50-50; weapon smith + armoury 4,000 / 6 wk / 50-20-20 each; half-timbered house
  5,000 / 10 d / 25-2-2; sawmill 3,000 / 10 d / 25-2-2; wall piece ~750–1,300 / 5 d / 10-1-1. Materials come from docked
  ships until the office exists. ~1,300 loads of bricks in all (7 ships, ~10-day rounds).

## A term as Lord Mayor: a tower, a troop unit, a motion, a present (probe wave 17, 2026-11-16: rd-mayor-term)

From rd-mayor's save (`save:fbb3a1d6e85b`) → `save:1126afef9bfb` (14 Mar 1347; Lübeck = town 9).
- **Coffer lines** (town +0x704, eleven dwords; last month +0x730): [0] + [1] personal + land taxes, [3] donations,
  [5] guard upkeep, [6] walls / towers, [9] withdrawals, [10] other. A 100,000 donation → line [3], no social change.
- **A tower** (Construction → Fortification, not the town hall): the order `0x523830` charges stat line [6] through
  `0x529f90` at the market's MARGINAL buy prices of its materials (quote 11,283, paid 12,401 — the bricks / timber /
  iron goods leave the market; the player's office stock goes in too and is paid for). A town building entry (+0x75c):
  owner 0xff (the town), type 0x30 port bombard (0x30–0x33 the four tower types, counted in u8 town +0x788 by
  `0x524b70` / `0x524c30`), construction 200 − 5 / day (= 6 weeks), linked on completion.
- **Troops:** u8 town +0x9a0 = units the council authorised (10 at start); +0x998 / +0x99c 4 bytes each (watch,
  archers, crossbow, musket) on duty / in training. Form unit `0x5b0930`: needs ≥ 50 weapon units (5 swords) **in the
  mayor's own office** ("The weapons needed by this unit are not available in your trading office."), ≥ 20 beggars
  (s32 +0x2e4; they become poor: +0x2e0 += 20), duty + training < authorised; then op 0x41. One week's training; +231 /
  week upkeep per watch unit. Town +0x844 +5 too (unknown).
- **A motion as mayor** (Expand military, decided at the next meeting): the type-46 record as in rd-council-meeting.
  **Votes:** casting `0x53b0d0` gives 1 vote at rank ≤ 4, 2 at rank 5–6, 3 at rank 7; the meeting `0x4e9a94` reserves
  1 seat at rank 4, 2 at rank 5, 3 at rank ≥ 6 — so a mayor (rank 6) reserves 3 and casts 2: one of the 22 is lost
  (21 cast: yes 12, no 9). Passed: **authorised units += 10** (`0x4e9a94`) although the letter and the chamber say "an
  additional unit" ("Luebeck, 15. 2. 1347 / Today the council reached a decision that the military is to be granted an
  additional unit."). Quirk candidate.
- **A present to the Prince** (gate → Presents, mayor only): op 0x88 caps the amount at the coffers, books it on line
  [10], then `0x6348e0`: mood (u16 `[0x6df270] + 4132·town + 0x1018`) += amount·256/3125, capped 0x4fff; ≥ 250,000
  sets the cap; exactly 1 → (mood & 0xf000) − 1. 5,000 → +409. The mood then falls ~45 / day.
- The election moved on: next 21 Jan 1348, Albers listed as a Councillor.
