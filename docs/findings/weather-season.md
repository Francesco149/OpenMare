# Weather & season system — harbor ice, storms, the deterministic weather RNG

> Binary: `Patrician3.exe`. Shaped pm94 (2026-07-02), chasing pm93's deferred
> step-function bodies. Everything below hangs off the **daily weather/season
> driver** `sched_run_season@0x4e4984` (timer-wheel opcode `0xd`, quirk #74) — see
> `game-world-tick.md` §opcode-0xd for the dispatch shell. **Nothing here is
> ported yet** (needs the town model + scheduled tasks + the operation queue);
> this doc is the port plan.

## The cast (all six pm93-deferred bodies now read)

| fn | size | role |
|----|-----:|------|
| `sched_freeze_step@0x4e45c4` | 954B | **freeze step** — daily per-town harbor-ice update (runs day-of-year >332 or <59) |
| `season_thaw_step@0x4f34a4` | 192B | **thaw/normal step** — calendar-edge writers on the 1st of months 2/4/9 (runs day 59–332) |
| `season_rotate_town@0x4f3354` | 330B | **every-4th-day rotation** — moves a 1-town "chosen town" flag (bit0 of `town+0x9c4`) |
| `season_update_storm_flags@0x4f3264` | 233B | **daily storm-proximity scan** — sets/clears bit1 of `town+0x9c4` per town |
| `sched_spawn_winter_storm@0x4e43e4` | 476B | **winter storm spawner** (every 3rd day in winter) — contains an original-engine bug, quirk #75 |
| `sched_spawn_summer_storm@0x4e3f44` | 708B | **summer storm spawner** (every 3rd day, Apr–Nov) |

Plus the support cast resolved along the way: the `0x46c320` RNG family, the
port-reopen task handler `sched_run_port_reopen@0x4e94a4` (wheel opcode `0x35`), the open-water
test `nav_is_open_water@0x4474d0`, and `0x639f78` (= plain `abs(int)`, byte-read).

## The weather RNG — a *stack-local*, deterministically-seeded LCG (quirk #76)

`rng_ctor@0x46c320/330/340/350/380` are `__thiscall` methods on a tiny 8-byte RNG
object (Ghidra elides `ecx` — the quirk #63 pattern; receivers byte-verified
`lea ecx, [esp+X]` at every weather call site, i.e. **a local**, never a
global):

```
0x46c320  init:      state = 1234567890 (0x499602d2); this[1] = 0
0x46c340  seed(s):   state = s
0x46c350  next:      state = ror1(state * 0xBB40E64D + 0xA205B063)
0x46c380  rand(n):   next; return state % n
0x46c330  "dtor":    1 byte, pure ret (nop)
```

Both weather users construct the RNG on the stack and **seed it from game
state**, so every peer computes identical weather from identical state — the
same multiplayer-sync discipline as the operation queue:

- freeze step seed: `(s16)town[9]+0x304 + town[7]+0x31c + town[3]+0x2e0 +
  town[0]+0x14` (four arbitrary town fields summed — a cheap state hash;
  raw offsets `0x5cbc/0x48e4/0x20c8/0x14` off the towns base `[0x6de508]`,
  stride `0x9f8`).
- rotation step seed: `town[0]+0x124`.
- the storm *spawners* instead use CRT `_rand()` (`0x639c03`) — they don't
  mutate shared state directly; their output goes through the pending-
  operations queue (`op_submit@0x54aa70`, opcode `0x78`) which is the sync point.

## The harbor-ice model (per-town fields)

The freeze step (`sched_freeze_step@0x4e45c4`, SEH-wrapped, `__thiscall` — entry `ecx` is
the **timer-wheel object** `0x6dd73c` passed down from the opcode-0xd
handler) walks all towns (`GAME_WORLD+0x68` array / `+0x10` count) once per
day in the freeze window. Fields:

| field | meaning |
|-------|---------|
| `town+0x9b8` (u32) | **ice amount** |
| `town+0x9bd` (u8) | **ice level**: `1` = open water; else `(amount>>9)+2` (so 2–5); `\|0x80` when the raw level exceeds 5 = **frozen solid** |
| `town+0x9bc` (u8) | yesterday's level (copied from `+0x9bd` at the top of each step; a stored `0x80`-flagged value collapses to `5`); doubles as a **season marker** outside the freeze window (see thaw step) |
| `town+0x9c0` (u32) | ice-warning countdown, in ticks (−`0x100`/day; bit2 of `+0x9c4` mirrors "counting") |
| `town+0x9c4` (u8) | flag byte: bit0 = rotating chosen-town event (see rotation step), bit1 = storm near town (see proximity scan), bit2 = ice warning active; bit0 is force-cleared while the town has any ice |
| `town+0x2c8` (u32) | town flags; bit `0x4000000` = **port closed by ice** |

Daily ice update, keyed on absolute day-of-year `GAME_WORLD+0x4` (the freeze
step re-checks the calendar even though its caller already gated on it):

```
rate = (x - 2*y + 3600) / 50            // per-town climate rate, see coord table below
if day >= 333 || day < 32:  amount += (rand(60) + rate) / 3          // accumulate
elif 32 <= day < 58:        amount -= (rate - rand(rate)) / 3, clamp ≥0   // spring melt
else (58 <= day <= 332):    amount = 0; countdown = 0; clear bit2    // hard reset
```

`x`/`y` come from a **per-town-id static coordinate table at `0x6ddbb0`**,
stride `0x34` (13 dwords), `+0x0` = x, `+0x4` = y, indexed by the `TownId`
byte from `GAME_WORLD+0x18`; zero in the on-disk image (`.data`), so it's
populated at world-load — producer untraced. Northern (small y) and eastern
(large x) towns get a larger `rate`: Baltic ports freeze harder. The same
table row feeds the storm-proximity scan, so `+0x0/+0x4` being *map
coordinates* is double-confirmed.

Level bookkeeping (freeze window, or leftover ice outside it): level =
`(amount>>9)+2`, `|0x80` if >5. If the level **rose** vs yesterday: start the
warning countdown = `rand(100) + 0x100 + rate*4` ticks, and if the speed-mode
selector (`[0x6cc3e8]+4`, the still-unidentified singleton) is 3 or 4,
rescale: `ceil(days) * 60 / {…,30,20}[mode] << 8` (speed-scale table at
`0x66de7c` = `{120, 90, 60, 30, 20, 900}`; modes 3/4 stretch the warning 2–3×
in game-days so it lasts comparably in real time).

**Port closure:** while frozen solid (`0x80` set) and the port isn't already
closed: 1.5% daily chance (`rand(0x6400) < 0x180`) to set `town+0x2c8 |=
0x4000000`, post **"The port of %s is frozen!"** (format string `0x6b05b8`,
town name from the global name-pointer table `0x6dda00[idx]`, posted through
the default view `[0x6cbb40]` via `ui_game_screen_add_message@0x42b4c0`), and schedule wheel task
opcode `0x35` due `tick + (level+1) * 0x100` (= level+1 days out). To insert
mid-pump it **drops the wheel's reentrancy guard** (`wheel+0x4 = 0`) around
`sched_add@0x4d8cf0` and restores it to 1 after — byte-verified; this is why the
guard exists as a field and not a stack bool.

**Reopen:** opcode `0x35` (`sched_run_port_reopen@0x4e94a4`) reads the town index from task
payload `+0x8`, clears the `0x4000000` bit, posts **"The port of %s is open
again!"** (`0x6b05bc`).

## Thaw step (`season_thaw_step@0x4f34a4`) — three calendar-edge writes

Runs daily for day 59–332; only acts when day-of-month (`GAME_WORLD+0x0`
packed clock, low byte, quirk #62) is 1:

- month index 2: all towns `+0x9bc = 6`, `+0x9bd = 1` (ice level wiped, the
  "yesterday" slot left at the frozen-solid cap — a season edge marker)
- month index 4: all towns `+0x9bc = 0`
- month index 9: all towns `+0x9bc = 1`

So outside the freeze window `+0x9bc` is repurposed as a coarse season code
(6 → 0 → 1 through the year). Consumers untraced.

## Rotation step (`season_rotate_town@0x4f3354`) — every 4th day, one town gets bit0

In the sailing season (58 < day < 334): seed the stack RNG from
`town[0]+0x124`, clear bit0 on the previously chosen town (index cached in
**`GAME_WORLD+0x8f`**, a previously-unmapped byte; `0xff` = none), re-roll
`rand(town_count)` until ≠ previous, store, set bit0 of the new town's
`+0x9c4`. In winter: clear the flag and reset `+0x8f = 0xff`. What bit0
*means* to the consumer side is untraced (some rotating per-town event —
gameplay-wise, candidates are things like the traveling merchant/snake
charmer-style visitors).

## Storm registry + daily proximity scan (`season_update_storm_flags@0x4f3264`)

Live storms are tracked in a **16-entry registry embedded in the SHIPS
singleton**: base `0x6dd7c0` = `SHIPS+0x20`, stride 12 (layout byte-proven by
the creator, next section):

```
+0x0  u16  entity index into the scrollmap-entity array [0x6dd7a4] = SHIPS+0x4
           (stride 0x180, quirk #72 — storms are scrollmap entities like
           ships; live coords at entity+0x1e/+0x22); 0xffff / >= count = free
+0x2  u16  duration (ticks; 0xa00–0xf00 at spawn)
+0x4  s16  x   (spawn position, cached)
+0x6  s16  y
+0x8  u16  storm type (0/1 summer, 2 winter)
+0xa  u16  zeroed at spawn; the storm tick decays it by 4 per run and
           dirties the sea-map view when it crosses to 0 (pm95; its
           producer is still unseen — render fade/flash intensity?)
```

Daily, for each town: if any registry entry is valid, **its type is 0** (the
late-summer storm kind — the scan ignores types 1/2), and its *cached* coords
are within a 151-unit box (`abs(x_town − x_storm) < 0x97 && abs(y_town −
y_storm) < 0x97`) → set bit1 of `town+0x9c4`, else clear it. Cached-vs-live
coords differ: the proximity scan uses the registry's stored position, the
spawners' min-distance check uses the entity's live position.

## Storm spawners — every 3rd day, seasonal

Both run off the daily driver's every-3rd-day gates (quirk #74) **plus** the
`0x6df31c == 0` sim-live gate, both spawn by enqueuing **Operation opcode
`0x78`** = `{0x78, type, duration, x, y}` via `op_submit@0x54aa70`
(`this=STATIC_OPERATIONS@0x6df2f0` — `p3-lib`'s
`INSERT_INTO_PENDING_OPERATIONS_WRAPPER`), duration = `0xa00 + rand·0x500/0x7fff`
ticks (10–15 days). The op handler (read this session — see "Storm creation"
below) is what actually creates the entity + registry entry.

Common spawn mechanics:
- candidate position from a template `{x, y}` plus per-axis jitter
  `rand·dx/0x7fff`, then scaled to world coords and offset `+0x44` on both
  axes (map border margin);
- must pass `nav_is_open_water@0x4474d0(&pos)` — an **open-water test**: `__thiscall` on
  the singleton at `[0x6cbdc8]` (unidentified; byte grid at `this+0x14`,
  dims `+0x18/+0x1a`), world→cell = `(v*1000 + 0x6e8) / 0xdd0` (cell = 3.536
  world units), cell byte must be 0. Up to 24 (winter) / 5 (summer) retries;
- must be ≥ ~70.7 units (`dist² > 4999`) from every live storm in the
  registry, else re-roll.

**Summer** (`sched_spawn_summer_storm@0x4e3f44`): gate `0x34 - [0x6df346] > 4` — `[0x6df346]` =
`STATIC_OPERATIONS+0x56`, the pending-op count, `0x34` the queue capacity:
needs >4 free slots. `day/9 < 16` (≈ before day 144 / late May) → **type 1**,
template table `0x672758`; after → **type 0**, table `0x6726e0`. Both tables:
14 records × 8 bytes `{s16 x, y, dx, dy}` (world = template·0xdd0/1000).
Template index = `rand·14/0x7fff`; per-index spawn probability bands: type 1
→ idx<2: ⅓, 2–9: ½, ≥10: 1; type 0 → idx<5: ⅓, 5–12: ½, ≥13: 1. (There's an
orphan 15th record at `0x6727c8` — a copy of type 0's record 4 — that no
index can reach.) Spawns at most one storm per invocation.

**Winter** (`sched_spawn_winter_storm@0x4e43e4`, type 2): iterates the template table at
`0x6727d0` — 6 records × 14 bytes `{s16 prob, day_lo, day_hi, x, y, dx, dy}`
(spawn probability `prob/1024`; `day_lo < day < day_hi` is an *abort* window
≈ the sailing season, belt-and-suspenders vs the caller's winter gate;
position = template·3 + jitter·3). The intended records are coherent — e.g.
record 0 `{30, 90, 330, (0,0), jitter (152,36)}` = a 3% daily northern-strip
storm; records 4/5 are far-eastern (x·3 ≈ 1173/1269). **But the loop is
buggy** — it advances the record pointer by 2 bytes with bound `0x6727e0`,
so it evaluates 6 *misaligned sliding windows* instead of the 6 records:
only window 0 reads record 0 aligned; two windows read garbage overlays with
inflated probabilities (32%/15%) and coordinates that are actually
day-window values; two have prob 0; records 1–5 are never read as intended.
Full derivation: **quirk #75**. A faithful port must reproduce the sliding
windows, not the intended table.

## Storm creation — Operation `0x78` lands in `storm_create@0x5051e0` (chaser, pm94b)

Chasing the enqueue closed the loop, and identified a *second* opcode
treasure map on the way: inside the Operation pump `session_drain_ops@0x546870`, opcodes
`< 0xc1` route to **`op_dispatch@0x535760` (6349B) — the low-opcode Operation
dispatcher**, a flat `switch` over op record `[0]` with cases `0x0`–`0xc0`
(the multiplayer-synced gameplay-action table; previously unidentified, one
incidental citation in six weeks). Its case `0x78` calls
`storm_create@0x5051e0(&op[1])`.

`storm_create@0x5051e0` (170B, `__thiscall` on `SHIPS@0x6dd7a0`): scan the 16 registry
slots for a free one (`entry+0x0 >= SHIPS+0xf4`); write `type` (`+0x8`),
`duration` low-word (`+0x2`), zero `+0xa`; call
**`ships_alloc@0x507d60(&entry->entity_index, slot, 4)`** — the scrollmap-entity
allocator (570B, surface-read: grows the `SHIPS+0x4` array by `0x40` records
of `0x180` via malloc/memcpy/free when full, free-list-links new records;
arg 3 = `4` is the entity *class*, i.e. storm) — then store `x/y` into both
the registry (`+0x4/+0x6`) and the live entity (`+0x1e/+0x22`), and call
`ships_order_splice@0x50ce50(entity_index, 0xffff)` (352B, read: entities carry an
intrusive doubly-linked **order list** in `entity+0xa` (prev) / `+0xc`
(next), u16 indices, `0xffff` = none — distinct from the merchant-chain at
`+0x4` and the allocator's free-list at `+0x6`; this call unlinks the entity
and splices it in after arg 2, where an out-of-range arg 2 clamps to the
anchor index at `SHIPS+0xea` — i.e. "append new storm at the list anchor";
it tail-calls `ships_order_resort@0x50d0c0(id)`, unread). Finally, if the singleton `[0x6cbdd8]` exists, set its byte `+0x2b22`
= 1 (a "map contents changed" dirty flag; note `0x6cbdd8` sits right next to
the open-water grid pointer `0x6cbdc8`). If all 16 slots are occupied the
operation is silently dropped — the registry, not the op queue, is the real
storm cap.

## Observed: a winter (probe wave 11, 2026-11-14: rd-winter-ice, Jan–Mar 1347)

- On 11 Jan every one of the 24 towns carried ice (level 3–5); frozen solid (`+0x9bd` | 0x80): Ladoga + Novgorod by
  doy 18, then Bergen, Oslo, Stockholm, Visby, Riga, Reval (doy 29); the melt released them one a day (Oslo / Visby doy
  34 … Ladoga 41); every town back to level 1 / amount 0 by doy 59.
- **Only Ladoga closed** (`town+0x2c8` bit 0x4000000), doy 18 → 25 = (level & 0x7f) + 1 days, as the model says;
  ticker lines (top-left, no popup, no letter): "The port of Ladoga is frozen." / "The port of Ladoga is open again.";
  the sea map draws only a **snowflake icon** next to the town — no ice region.
- A ship ordered to the closed port is not refused and does not slow down in ice (movement never reads `+0x9bd`). On
  arrival the sea walk 0x506720 frees its route, `+0x37` := the town, `+0x39` := 0xff, status 0xf: it **parks on the
  approach point** (with AI ships), loses the selection, and — quirk #108 — the walk steps it a second time that tick.
  **After the thaw it stays there** (status 0xf until re-ordered; a right-click on the town docked it at once).
- `doy` = u16 GAME_WORLD+4 (0-based).

## Open trails

- ~~**Storm drift/expiry**~~ **CLOSED (pm95)** — the SHIPS tick's
  every-8th-tick tail `ships_storm_tick@0x5053c0` is the storm tick: storms **never
  move** (no drift exists); duration `−= 8` per run, freed when `< 8`.
  Damage 1/64 (type 0) / 1/32 (type 2) max-health min 1, fractional-
  movement stall for types 0/1, side-record-gated auto-avoidance.
  Full mechanics: quirk #77 + `findings/ships-convoys.md`.
- **`op_dispatch@0x535760`'s full opcode table** (`0x0`–`0xc0`) — the
  multiplayer-synced action set; a pm92-style mapping session of its own.
- Consumers of `town+0x9c4` bit0 (rotating event) and bit1 (storm at town),
  and of the `+0x9bc` season code (6/0/1).
- ~~`[0x6cbdc8]` identity~~ **CLOSED (pm95, by p3-lib cross-ref)** — it's
  `p3-lib` **class35, the navigation singleton**: byte nav-matrix `+0x14`
  (dims `+0x18/+0x1a` — this doc's "open-water grid"), nav-vector `+0xc`
  (count `+0x1c`), route solver `0x445010`. See ships-convoys.md.
- ~~`0x6ddbb0` identity/producer~~ **CLOSED (pm95, by p3-lib cross-ref)**
  — it's static town data `+0x20`, the **"Anfahrt" harbor-approach
  coordinates** (`TOWN_DATA 0x6ddb90`, stride 0x34, static asset data —
  hence zeros in the on-disk exe section, filled at load). The freeze
  rate's "latitude" is the approach point's `(x−2y)`.
- Relation of quirk #70's Nov–Jan bit `0x2` (set by `town_daily_update@0x51ba10` on a
  *different* per-town flags field) to this model — two independent
  winter flags, consumer comparison pending.
- `GAME_WORLD+0x8f` (chosen-town cache) — `p3-lib` has no field there.

> 📍 `docs/decompiled/by-address/4e45c4.c`, `4f34a4.c`, `4f3354.c`,
> `4f3264.c`, `4e43e4.c`, `4e3f44.c`, `4e94a4.c`, `46c320.c`–`46c380.c`,
> `4474d0.c`, `42b4c0.c`; chaser: `535760.c` (op dispatcher), `5051e0.c`
> (storm creator), `507d60.c` (entity allocator, surface), `50ce50.c`
> (unread). r2 byte-checks this session: full `pdf` of
> `0x4e45c4` (entry-`ecx` spill at `0x4e45df`, guard drop `0x4e48d4`/
> `0x4e48e5`, stack-local RNG receivers), `0x4e43e4` (`add ebp, 2` at
> `0x4e45a5`, bound `0x6727e0`), `0x4f3354` (seed + `0x6de52f`),
> `0x639f78` (= abs); data dumps `px @ 0x6726e0/0x6727d0` (template
> tables), `0x66de7c` (speed table), `0x6ddbb0` (zeros on disk).
> Quirks #74 (daily driver), #75 (winter spawner bug), #76 (weather RNG),
> #73 (wheel), #72 (SHIPS/entity array), #70 (Nov–Jan flag), #62 (clock).
