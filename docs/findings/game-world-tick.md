# The game-world tick: records, accessors, the tick in order, formulas

How the simulation of `Patrician3.exe` (ImageBase `0x00400000`) advances: from real time to ticks, what runs on each
tick, and the clocks and random numbers behind it. Established from the disassembly; the pacing constants and the start
date were also read from the running game.

See also [`economy-records.md`](economy-records.md) (the records and game rules), [`weather-season.md`](weather-season.md)
(ice and storms), [`ships-convoys.md`](ships-convoys.md) (the ship tick), [`x87-float-semantics.md`](x87-float-semantics.md).

## Records

`g_game_world` (`0x6de4a0`) and `g_session` (`0x6df2f0`, the operation queue) are fixed-address structs, not heap
objects. Full layouts: `kb/types.h` (`game_world_t`, `session_t`).

### `game_world_t`: the fields the tick uses

| off | type | meaning |
|---|---|---|
| `+0x00` / `+0x01` / `+0x02` | u8 / u8 / u16 | day of month (1-based) / month (0 = January) / year. Derived from the tick |
| `+0x04` | u16 | day of the year, 0-based. Derived from the tick |
| `+0x08` | u16 | allocated offices, the end marker of every office chain |
| `+0x0a` | u16 | merchant count |
| `+0x10` | u32 | town count (at most 40) |
| `+0x14` | u32 | **tick**, 256 per day (`0x6de4b4`) |
| `+0x18` | u8[40] | map site of every town |
| `+0x68` | `town_t *` | towns, stride `0x9f8` (this is the global `0x6de508`) |
| `+0x6c` | u8 * | town-distance matrix, `town_count` x `town_count` |
| `+0x74` | `office_t *` | offices, stride `0x44c` |
| `+0x78` | `merchant_t *` | merchants, stride `0x650` |
| `+0x8a` | u8 | `one_player`: when set, the Prince tick, the town council and town construction are skipped |
| `+0x8b` | u8 | a counter decremented once a day (meaning open) |
| `+0x8f` | u8 | the town chosen by the weather rotation, `0xff` none |
| `+0xe8` | `presence_t` | news delay per human player |
| `+0xb10` | `expedition_town_t[16]` | Mediterranean towns, stride `0x2c`; 15 are used |

### `g_session`: the fields that pace the game

| off | meaning |
|---|---|
| `+0x2c` (`0x6df31c`) | connection slot of this machine: 0 server or single game. Code that must run on one machine only tests `== 0` |
| `+0x56` | operations waiting (the queue holds 52) |
| `+0x8d4` / `+0x8d8` | milliseconds per tick, normal / fast forward |
| `+0x914` | 1 while the world simulates |
| `+0x924` (`0x6dfc14`) | merchant of the local player |
| `+0x928` | 1 = hot-seat day mode: one operation advances a whole day |
| `+0x92c` (`0x6dfc1c`) | speed mode: 0 normal, 1 fast forward, 2 sea battle in view |
| `+0x938` | time up to which ticks have been issued (ms) |
| `+0x93c` | a world-advance operation is in flight |
| `+0x940` / `+0x944` | next autosave time / autosave interval (ms) |

### Other records

- **Town side records**, `*0x6df270 + 4132 * town` (`town_side_t`): `+0` tick of the last plunder or fall, `+4` town,
  `+8` the running siege (`siege_t *`, 0 none), `+0x1018` the Prince's mood countdown (u16).
- **Presence**, `game_world + 0xe8` (`presence_t`): `+0` `u32 town_flags[40][16]`, the last 16 days of every town's
  `state_flags`; `+0xa00` eight slots of merchant indices (`0xff` free); `+0xa08` per slot a 40-byte "days since I had
  an office near this town" counter.
- **Statistics**, `0x6dfc90`: day / week / month / year counters and four lists of town snapshots and merchant records
  (see `stats_daily` below).
- **Scheduler**, `g_sched` (`0x6dd73c`): see below.

## Accessors

| function | does |
|---|---|
| `merchant_at@0x5303c0(i)` | `merchants + i*0x650`, no bounds check |
| `office_at@0x530400(i)` | `offices + i*0x44c`, NULL when `i >= office_count` |
| `office_find@0x5308a0(town, merchant, create)` | the office of a merchant in a town ([economy-records.md](economy-records.md)) |
| `town_distance@0x531b70(a, b)` | one byte of the matrix at `+0x6c` |
| `presence_town_flags@0x535300(town)` | the town's flags as the local player has heard of them |
| `sched_add@0x4d8cf0(due)` / `sched_at@0x4d8db0(i)` | insert a scheduler record / get one by index |
| `op_init@0x535740` / `op_submit@0x54aa70` | blank an operation record / queue it |

`town[i]` has no accessor: the code computes `towns + i*0x9f8` inline.

## The tick, in order

### Path from the main loop

Once a frame `ui_player_list_tick@0x402390` calls a per-frame method of the ship object (`0x504900`) and then
`session_drain_ops@0x546870`, the operation pump. It is also called from many other places.

On the authoritative machine the pump first calls `session_pace_world@0x546620`, then executes the queued operations.
Codes `0xc1` and up are session and engine operations handled by the pump itself (`0xc4` = advance the world, `0xc2` =
save, `0xc8` / `0xc9` = set / step the speed). Lower codes are game actions, dispatched by `op_dispatch@0x535760`.

### The real-time→tick conversion

`session_pace_world` is a fixed-timestep accumulator. It does nothing while `ticking` is 0.

```
if skip_day:        if nothing in flight: submit ADVANCE(target = tick + 256, gate = 1)
else if nothing in flight:
    elapsed = max(0, g_frame_total_ms - session+0x938)
    mode 0:  step = ms_per_tick (+0x8d4)      cap 8
    mode 1:  step = ff_ms_per_tick (+0x8d8)   cap 256
    mode 2:  step = 3375                      cap 1
    n = min(elapsed / step, cap)
    session+0x938 = g_frame_total_ms - elapsed % step      // the remainder is carried
    if n: submit ADVANCE(target = tick + n, gate = 0)
```

It also calls `battle_mgr_frame@0x612db0`, and submits the autosave operation `0xc2` when its time has come (not in a
battle). The advance operation runs in the same pump call that submitted it.

`ms_per_tick` is `1000 * seconds_per_day / 256`, with seconds per day from the game-speed table `0x66de7c` =
{120, 90, 60, 30, 20, 900}. The value read from a running game was 468 (120 s per day); fast forward read 25 in the
menus and 2 in game.

### `game_world_advance@0x530e80`

```
while tick < target:
    if gate != 0 and speed_mode != gate: break        // skip-a-day stops when fast forward ends
    tick++
    b = tick & 0xff
    switch b & 7:
        0: if b == 0: day start (below)
        1: merchant_daily(b >> 3)                      // merchants 0..31
        3: town_daily_update((b + 255) >> 3, day)      // towns 32..63
        4: expedition_town_daily(b >> 3)               // if b >> 3 < 15
        6: merchant_daily((b + 256) >> 3)              // merchants 32..63
        7: town_daily_update(b >> 3, day)              // towns 0..31
           prince_daily_tick(b >> 3)
    // every tick:
    ships_tick(tick)          0x506720
    sched_run_due(tick)       0x4d85c0
    ship_view_tick()          0x613da0
    battle_mgr_tick(1)        0x6127c0
    town_side_tick(town)      0x633a90, for every town
```

Each call happens only if the index is below the merchant or town count. So the work of a day is spread over its 256
ticks: merchant N runs at `tick % 256 == 8N + 1` (N < 32), town N at `8N + 7` (N < 32).

When the loop reaches its target (not when the gate breaks it), every merchant's gold is capped at 999,999,999.

### Day start (`b == 0`)

In this order:

1. `calendar_update_date@0x5310d0`: date from the tick (see Formulas).
2. `game_world_daily_economy@0x5315c0(tick % 1792 == 0)`: offices and town accounts.
3. `stats_daily@0x54de90`: statistics.
4. `presence_daily@0x535450(tick)`: news delay.
5. Decrement `+0x8b`.

### `game_world_daily_economy@0x5315c0`: offices and town accounts

1. On the 1st of the month, `town_monthly_update@0x52a020` for every town.
2. For every town, walk its office chain (`town+0x784`, then `office+0x2ca`): `office_daily_property_tax@0x500820` for each
   office, and at the start of a week `office_weekly@0x5006f0`.
3. At the start of a week, book the town's head tax (see Formulas) with `town_ledger_add@0x529f90(amount, 1)`.

- **`office_daily_property_tax`** (property tax, quirk #96; no gold moves here): `c = town.u16[+0x2c6] * (office.building_count + office.house_count + 1)`. `c` is added to
  the owner's `merchant+0x4a4` and `+0x4a8` and to `office+0x438`; `town.u16[+0x2c6] * house_count` is added to
  `merchant+0x4d4`.
- **`office_weekly`**: copies each this-week slot into its last-week twin (`office +0x418/0x41c`, `0x420/0x424`,
  `0x428/0x42c`, `0x430/0x434`, `0x438/0x43c`, `0x440/0x444`, and u16 `0x0/0x2`), books half of `+0x438` (if positive)
  into the coffers of the office's town as category 0, and zeroes the this-week slots.
- **`town_ledger_add(amount, cat)`** (`cat < 11`): adds `amount` to the month line `town+0x704 + 4*cat`; categories
  0..4 add it to the coffers `town+0x700`, 5..10 subtract it. Category 2 also keeps a running sum at `+0x6f4` that
  restarts after 84 days without an entry (day stamp in the upper three bytes of `+0x6f8`).
- **`town_monthly_update`**: if the mayor (`town+0x6f1`) is a merchant and the gold taken from the coffers beyond
  donations (lines `cur[9] + last[9] - cur[3] - last[3]`) is positive, `merchant_decay_mayor_standing@0x4f9220`. Then the
  11 month lines move to "last month" (`+0x730`) and are zeroed.

### `stats_daily@0x54de90`: statistics

Object `0x6dfc90`: `+0` day counter (12 bits), `+2` / `+4` week / month counts (capped at 24), `+8` year count,
`+0xc` / `+0x10` / `+0x14` / `+0x18` the daily, weekly, monthly and yearly town-snapshot lists, `+0x1c` the merchant
records, `+0x20..+0x23` "changed" flags.

- **Town snapshot**, a node `{u32 n_towns, u8 *data (516 bytes per town), node *next}`. Daily (`0x54d1d0`): office stock
  and production sums, several per-good town arrays, arrivals (`town+0x996`, then zeroed), town flags, the four citizen
  classes, the mood words. The list is cut to 31. Weekly (day-of-week 6), monthly (the 1st) and yearly (1 January)
  nodes are averages of the daily or monthly ones (`0x54d390`), lists cut to 24.
- **Merchant record**, `0x2310` bytes per merchant with `ai_flags & 4 == 0`: three rings of 112-byte entries (32 daily,
  24 weekly, 24 monthly) and a list of yearly ones. `0x54ce20` captures a day (`0x54c520`): company value, cash, the
  merchant's money accumulators (zeroed after copying), office production and its value, office, ship and manager
  counts, reputation and the Hanse score. All float operations spill to m32.

### `presence_daily@0x535450`: news travels

1. Copy every town's `state_flags` (`+0x2c8`) into `town_flags[town][(tick >> 8) & 15]`. If bits 18..22 (the good the
   town asks for) read 24 or more, bit 17 is cleared in the copy.
2. For each of the eight slots: if the merchant is still a human (`merchant+8 == 0`), add 1 to all 40 of his counters,
   zero the counter of every town where he has an office (chain `merchant+0xc`, `office+0x2c8`), and run
   `presence_decay_town@0x535630`. Otherwise free the slot.
3. Give every human merchant without a slot a free one, with all counters 15.

**`presence_decay_town@0x535630`**: for every town A with counter 0, and every town B, lower B's counter to
`(distance(A, B) >> 4) + 1` if that is smaller. Counters of towns without an office are capped at 15.

`presence_town_flags` uses the counter as an age: it returns the live flags masked by the history entry of that many
days ago. So the sea-map icons of a distant town show old news. A player with no slot gets the oldest entry.

### `merchant_daily@0x4f7bb0` (ticks `b & 7 == 1` and `6`)

The daily step of one merchant: weekly account roll and its messages; ship upkeep and company value; reliability drift;
the daily rebuild of his reputation in every town (the two decaying parts are multiplied by 0.99); on the 1st of the
month the rank review `merchant_review_rank@0x4f75f0`; children, titles and event windows. The formulas are in
[`economy-records.md`](economy-records.md).

### `town_daily_update@0x51ba10` (ticks `b & 7 == 3` and `7`)

In order:

1. In months 0, 1 and 11 (December to February) set bit 1 of `state_flags`, else clear it.
2. Once a week, pay the patrol ship (`town+0x994`): `+0x990` gold from the coffers to its owner (ledger category 7); if
   the coffers cannot, the ship is sent away (status 3).
3. Zero the per-good consumption, production and citizen demand; clamp stocks at 0.
4. Count jobs; remember yesterday's citizen classes; smooth consumption (`0x527cd0`); the citizens consume
   (`0x527d40`); the 21 businesses produce (`town_business_daily@0x5101d0`); `0x527d20`.
5. For every office: `office_update_businesses@0x4ffd40`; then random building damage, and on one day in 16 the site
   map step.
6. Siege and plague effects; free jobs are filled.
7. For every office: `office_daily@0x4fff20` (production, administrator, automatic trade). The town's office chain is
   rotated by one, so another office goes first next day.
8. If not besieged: production modifiers. Population classes; building recount; if not besieged: the immigration limit.
9. Price thresholds; the "good asked for" bits 17..22; the church; shortage counters; surplus spoils (not under siege,
   and only with town buildings beyond `0x200`).
10. With a citizen mayor the coffers are kept within limits (`0x52a170`). A town with a human mayor stops here.
11. If not `one_player` and this machine is authoritative: the council's own motions (`0x51e070`) and the town's
    construction (`0x51d870`).

### `expedition_town_daily@0x52d7d0` (ticks `b & 7 == 4`)

One Mediterranean town (`game_world + 0xb10 + 0x2c*n`). With `kind` (`+5`) 0, 1 or 2 the step is
`d = (int)(sqrt(total population) / {30, 40, 50}[kind])`, else 0. Then for both goods: `offered_stock += 200*d`, capped
at `0x673990[kind]`; `demand_filled -= 200*d`, floored at 0. Delivery contracts that are expired (`node+0x14 < tick`)
or empty (`node+0xc == 0`) are removed, and the guild window is refreshed if open.

### `prince_daily_tick@0x6349f0` (after towns 0..31 only)

`this` is the town's side record. Towns 32 and up never get it. Nothing happens when `one_player` is set.

1. On the 1st: choose the four goods the Prince wants (`0x635220`). On the 8th and 22nd: run the delivery agreements
   (`0x635440`).
2. Settle overland deliveries that are due (`0x636230`).
3. Once a week, if no siege is active, the Prince buys surplus (`0x635740`), which raises his mood.
4. The mood countdown `+0x1018` falls (see Formulas). When it would run out: if the town has a siege, or was plundered
   less than `0x1c00` ticks ago, it is set to 1 and tried again. Otherwise it becomes 0 and, on the authoritative
   machine, operation `0x8e` starts a siege.

The code of step 4 loops over towns and compares map regions, but it tests only its own town's siege and plunder time
each pass, so the loop cannot change the result.

### `ships_tick@0x506720`

Every ship and convoy, one step; every eighth tick the storm tick `ships_storm_tick@0x5053c0`. See
[`ships-convoys.md`](ships-convoys.md).

### `sched_run_due@0x4d85c0`: the scheduler

A list of records sorted by due tick. It runs everything that happens "later".

`sched_t`: `+0` records, `+4` running flag, `+8` head of the due list, `+0xa` head of the free list, `+0xc` size.
`sched_rec_t` (24 bytes): `+0` due (absolute tick), `+4` next, `+6` type (`0xffff` free), `+8` 16 bytes of payload
(structs `sched_*_t` in `kb/types.h`).

While the head is due, its handler runs. A non-zero result means "keep": the handler has set a new due tick and
`sched_resort_head@0x4d8dd0` moves the record into place. Zero frees it. Type 4 clears the running flag around its
handler; handlers that insert records do the same around `sched_add`. Freeing a type-27 record frees its heap block at
`+0xc`.

| type | handler | what (re-arm) |
|---:|---|---|
| 0 | `0x4db330` | immigrants |
| 1 | `0x4db4e0` | a debt falls due |
| 2 | `0x4dbb00` | a town's election (yearly) |
| 3 | `0x4dda40` | the 10-day world step (`+0xa00`) |
| 4 | `0x4dfc94` | an AI merchant's turn |
| 5 | `0x4e5b84` | a trial |
| 6 | `0x4e2144` | shipyard experience (`+0x700`, weekly) |
| 7 | `0x4e23a4` | a feast (once) |
| 8 | `0x4e2634` | pirate spawner |
| 9 | `0x4e2824` | harvest |
| 10, 54 | `0x4e2cd4` | ship / building auction |
| 11 | `0x4e37f4` | AI orders a ship |
| 12 | `0x4e38b4` | land transport |
| 13 | `0x4e4984` | daily weather and season (`+0x100`), [weather-season.md](weather-season.md) |
| 14 | `0x4e4a44` | game goal check |
| 15 | `0x4e5664` | raid on an office (once) |
| 16 | `0x4e63e4` | a traveller's passage |
| 17 | `0x4e6744` | town-hall contract |
| 18 | `0x4e6a54` | expedition |
| 19 | `0x4e7a14` | pending agreement between merchants |
| 20 | `0x4e7bb4` | reminder (kept only while `session+0x928` is set) |
| 21, 22, 23 | `0x4e7c74`, `0x4e8234`, `0x4e8684` | wedding, marriage broker, candidate letter (23 gets the payload) |
| 24 | `0x4e8804` | dividend of a company share |
| 25 | `0x4e8e24` | loan offers |
| 26 | `0x4f6c10` | refill town sailors, for every merchant (`(due + 64) & ~15`) |
| 27 | `0x4ecf64` | mission script |
| 28, 29 | `0x4e9094`, `0x4e9564` | plague, fire |
| 30, 31 | `0x4dfd44`, `0x4e0334` | offence of a foreign town against the League (pirates, boycott, export tax), and its starter |
| 32, 33 | `0x4dbbd0`, `0x4dc1f0` | Alderman election (Diet), Hanse Day |
| 34 | `0x4db7c0` | shortages |
| 35, 36, 52 | `0x4e09d4` | boycott, blockade, pirate fleet of the Hanse |
| 37, 38 | `0x4e1b84`, `0x4e1e54` | a tower, a building burns in a siege |
| 39, 40, 41 | `0x4ddc00`, `0x4ddf40`, `0x4dde70` | captain leaves, demands, is in the tavern |
| 42, 43 | `0x4de4f0`, `0x4de790` | AI founds an office, orders ships |
| 44 | `0x4dea20` + `0x4deba0` | AI building: the period is rescaled after `0x5d00` ticks, the build runs when authoritative |
| 45 | `0x4e2bc4` | auction bids up to a merchant's limit |
| 46 | `0x4e9a94` | council vote |
| 47 | `0x4ea0d4` | town growth milestone |
| 48, 49 | `0x4ea594`, `0x4eab94` | town event, extra tax (once) |
| 50 | `0x4eafe4` | Alderman mission |
| 51 | `0x4ec934` | burglary of an office (once) |
| 53 | `0x4e94a4` | the port thaws (once) |
| 55 | inline | end of a jail term: clear bit (payload `+0`) of `merchant(payload +4)+0x608` |
| 56 | `0x4ecb14` | the mayor's monument |
| 57 | `0x4ecdf4` | wall extension of a founded town |

### `ship_view_tick@0x613da0`

The object `0x6e6220` keeps a view record for each ship shown in the current town (list head `+0x10`, records `+4`,
ship id at record `+4`). For each, an `i16` at `+0x13a` eases towards the simulation value `ship+0x138` (or the convoy's
`+0x16`), one unit of `0x20` per tick-time of real time:

```
rate = elapsed_ms * 32 / (speed_mode == 0 ? ms_per_tick : 3375)
new  = smoothed + rate;  t = target * 32
smoothed = |new - t| > 32 ? t : (7*new + t) >> 3
```

The status (of the convoy, else of the ship) picks the view state: 2 and 11 leave, 3 docks, 8 and 9 leave and mark all
ships in status 8/9, 14 and up remove the record. The list is rebuilt by `ship_view_set_town@0x6141d0`.

### `battle_mgr_tick@0x6127c0`

`this` is the battle manager (`0x6e55d0`). It counts down the byte timer of every entry of the ship-pair lists
(`+0xc30`, length `+0xc34`), drops expired entries, and frees the table when all are empty. Then, if the battle
information box is pending (`+0x42c`), it closes the box or calls the battle's method `0x24`, depending on the state of
the parchment window `0x6cbb10`.

### `town_side_tick@0x633a90`

If the town has a siege: `siege_tick@0x6281f0`, then free the record when `siege_is_active@0x629c30` is false and its
countdown `+0x3a` is 0.

## Formulas

### Calendar

No leap years. `TICKS_PER_DAY = 256`, `TICKS_PER_YEAR = 93440`.

```
year        = tick / 93440
day_of_year = (tick >> 8) % 365
month       = the month whose first day (k_month_first_day@0x672d78: 0, 31, 59 .. 334, 365) spans day_of_year
day         = day_of_year - first_day[month] + 1
```

### The new-game epoch

The tick is absolute: `year * 93440 + day_of_year * 256`. A new game reads the start year `STARTJAHR` from `P2.cfg`
(default 1345; outside 1300..1400 it becomes 1350; rounded down to a multiple of 5). With the defaults a game starts at
tick **125,725,958** = 1345 * 93440 + 192 * 256 + 6, which is 12 July 1345. Day 192 comes from
`new_game_submit_ops@0x544e50`: 1 March (day 59), plus 10 weeks, plus one week for every 5 years after 1300.

### Weekly head tax of a town

`(3*rich + 2*wealthy + poor) * head_tax / 10` (`town+0x2d8 / +0x2dc / +0x2e0`, `head_tax` = u8 `+0x6f8`).

### Mayor standing decay

With `n` = the net gold taken (see `town_monthly_update`), the mayor's social reputation `merchant + 0x120 + 12*town`
falls by `(n >> 1) * 0.0001` (an m32 constant and spill), or by 10.0 when `n >> 1 >= 1,000,000`.

### The Prince's mood

Per day: `41` if `side+0x101b == 0xff` or the population is at most 800, else `(4121 - 1638400 / population) / 50`.
Difficulty byte `g_game_options+0x16`: 0 gives `(7v + 5) / 10`, 2 gives `(3v + 1) >> 1`.

## Clocks and randomness

- **Clocks.** `frame_limiter@0x4bd180` reads `timeGetTime` and keeps `g_frame_total_ms` (`0x6dccf8`), a running sum of
  frame durations; `0x6dccf0` / `0x6dccf4` are the frame's time and duration.
- **CRT `rand`** (`0x639c03`: `seed = seed*214013 + 2531011`, result `seed >> 16 & 0x7fff`) is the main generator, with
  hundreds of call sites. `srand(timeGetTime())` runs at engine start and in the new-game setup `0x547f10`.
- **Local generators** seeded from game state give the same result on every machine: the weather LCG
  ([weather-season.md](weather-season.md), quirk #76) and tick-seeded ones such as the office raid's.

## Open

- What `game_world+0x8b` counts, and what `0x527d20` does.
- The source of the new-game start day.
