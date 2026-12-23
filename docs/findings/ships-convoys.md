# Ships & convoys — the SHIPS class, its per-tick step, and the storm tick

> **Status (2026-07-02, pm95):** `ships_tick@0x506720` — the last untouched
> every-tick dispatcher callee — is fully shaped: it is the **ship/convoy
> state machine** (two intrusive ship lists + one convoy list, a per-status
> switch each). Its every-8th-tick tail `ships_storm_tick@0x5053c0` is the **storm tick**,
> closing pm94's "storm drift/expiry" open trail (spoiler: storms don't
> drift). The read cross-confirms `p3-lib`'s ship model a second time and
> extends it by ~25 fields, completes the `SHIPS` container layout
> (free lists, list heads, the five pirate-fleet slots), and resolves the
> identities of `[0x6cbdc8]` (nav singleton = p3-lib class35) and
> `[0x6cbdd8]` (sea-map view = p3-lib class37) by cross-reference.
> Quirks #77 (storm mechanics), #78 (at-sea wear).
>
> **Ported since (2026-07-02):** the at-sea core (pm95b — alloc/free,
> x-order list, speed, storm system, movement) and the **cargo/load slice**
> (pm98 — `ship_reweigh`/`ship_add_cargo`/`ship_mark_dirty` =
> `ship_reweigh@0x5182b0`/`517fe0`/`517770`; the reweigh's x87 cargo-value was
> r2-recovered — quirk #81), both in `src/ships.{c,h}`, host-tested. The
> cargo/load slice is what `src/trade_op.c` (the buy/sell transaction)
> composes — and pm99's **convoy trade variant** (`trade_op_convoy` =
> `op_convoy_trade@0x539300`) walks the convoy member list specified below (`convoy+0xa`
> via `ship+0x6`, owner-filtered) to distribute a buy/sell across a convoy's
> ships. pm102 added **`ship_stow_cargo` = `ship_stow_cargo@0x5180c0`**, the SIBLING of
> `ship_add_cargo`: it stows cargo at a known per-UNIT average price (vs a total
> cost) and divides the running average by the un-rounded total BEFORE
> re-rounding the hold — used by the moneyless warehouse transfer
> (`src/warehouse.c`, the ship/convoy↔office move that also walks this member
> list) to carry the office's valuation into the ship. pm103 exposed the
> **`ship_fitting_weight[6]` table** (`0x672cb4` = `{1000,1000,2000,2000,2000,
> 1000}`; types 0/1/5 LIGHT, 2/3/4 HEAVY) from `ships.h` so the **ship
> OUTFITTING transfer** (`src/outfitting.c`, opcode 9 `op_ship_transfer_weapons@0x538210`) can size
> installs/removes into the `equipment[24]` slots (`ship+0x13c`) + `aux_hold`
> (`ship+0x154`) against the office's fitting inventory — the same slots +
> weights `ship_reweigh` reads for its hold penalty (quirk #81), now exercised
> end-to-end (the 6/7 slot sentinels, quirk #86).
>
> **CONVOY MOVEMENT PORTED (2026-07-10, pm119):** the whole `convoy_move_step@0x502110`
> at-sea chip now lives in `src/ships.{c,h}` (host-tested, `test_ships` +66):
> `convoy_move_step` (the driver) + `convoy_reelect_leader` (`0x5017f0`),
> `convoy_resync` (`0x501be0`), `convoy_expedition_depart` (`0x5029f0`, once "convoy_spawn_derelict"), the leaf
> prims `convoy_set_anim`/`convoy_wreck_to_sea`/`convoy_dock_prep`
> (`0x50a240`/`0x505c30`/`0x501e10`) and `ship_is_ready` (`0x519c40`). It reaches
> the still-unmodeled side pools (trade-route ring, side-record, wreck) + the
> town-flag word + the UI notices through NULL-able `ships_env_t` seams
> (`town_flags`/`drift_nudge`/`human_notify`/`member_view_detach`/`wreck_alloc`/
> `view_wreck_event`/`merchant_gold[_set]`/`trade_route_release`/
> `side_record_alloc`/`merchant_touch`). Added `convoy_t.word24` (`+0x24`, the
> derelict gate; ctor default 0xffff SUPPRESSES it). Still spec-only: the
> per-tick state-machine walk + the convoy PUMP (the status switch that CALLS the
> step), the in-port AI/autotrade band, the side-record pool payload.

Binary: `Patrician3.exe`. Decompiled sources under
`docs/decompiled/by-address/`: `506720.c` (the tick), `5053c0.c` (storm
tick), `505290.c` (storm avoidance), `516cc0.c` (movement), `507fb0.c`
(destructor), `5090e0.c` (departure), `516bc0.c` (route+ETA), `5062f0.c`
(convoy wrap), `501be0.c` (convoy resync), `50d040.c`/`50d0c0.c` (x-order
list), `516840.c` (route free), `5170f0.c` (speed), `5182b0.c` (load
recompute), `514000.c` (fleet-slot daily), `52ac80.c` (town moor list),
`4d4dd0.c` (trade-route release), `44f940.c`/`453df0.c` (view methods).

## The SHIPS container (`0x6dd7a0`, p3-lib `SHIPS_ADDRESS`)

`p3-lib` knew `+0x4/+0x8/+0xf4/+0xf6`; the rest is new (byte-read from the
tick, the storm tick, and the destructor):

```
+0x00  ptr   side-record array, stride 0x10 (count +0xf2, free head +0xe0;
             rec+0x0 = next link). Ships reference one via ship+0x42.
             Having one gates automatic storm avoidance (see below);
             pirate_fleet_daily@0x514000 counts fleet ships that own one. **= the PERSON
             pool: captains and pirates** (probe-auto-route 2026-11-13,
             captain_roll@0x4fdf50 / captain_set_wage@0x4fe190): +0 next u16, +2/+3 first-name /
             surname index, +4 birth tick, +8 kind (<= 0x20 captain,
             > 0x20 pirate: captain_is_pirate@0x4fe150), +9..+11 skills, +0xc daily wage
             u16, +0xf owner merchant (0xff = free). Towns list the people
             in their tavern from town+0x82e (u16 head, tavern_add_person@0x526a50;
             captains tavern_count_captains@0x5269a0, pirates tavern_count_pirates@0x5261d0). Hiring sets
             ship+0x42 and the owner byte and unlinks from the tavern list.
+0x04  ptr   entity array, stride 0x180 = SHIP_SIZE (= 0x6dd7a4).
             Holds ships AND storms (class-4 entities, quirk #72).
+0x08  ptr   convoy array, stride 0x3c = CONVOY_SIZE (= 0x6dd7a8).
+0x0c  ptr[5] five owned-fleet controller objects (= 0x6dd7ac[5]),
             heap-allocated, self-destructing — the non-merchant fleets
             (owner byte >= merchant count): pirates/special fleets.
             Daily think pirate_fleet_daily@0x514000(slot) at tick-of-day 0x6f; per-ship
             removal callback pirate_fleet_remove_ship@0x515f00(id) from the destructor.
+0x20  storm registry[16], stride 0xc (see weather-season.md + below)
+0xe0  u16   free-list head: side-records (0x10 stride)
+0xe2  u16   free-list head: entities (normal)
+0xe4  u16   free-list head: convoys
+0xe6  u16   free-list head: entities with ship+0x137 != 0 (segregated —
             delayed reuse for named/special ships?)
+0xe8  u16   list head: ships IN PORT (statuses 0..~0xd band)
+0xea  u16   list head: ships AT SEA (statuses 0xf..0x16 band); also the
             splice anchor pm94b saw ships_order_splice@0x50ce50 clamp to
+0xec  u16   list head: active convoys (= 0x6dd88c)
+0xf2  u16   side-record count (= 0x6dd892)
+0xf4  u16   ships size      (= 0x6dd894 lo)
+0xf6  u16   convoys size    (= 0x6dd894 hi)
+0x100 u16   } per-tick player counters, zeroed at tick start, incremented
+0x102 u16   } when entity/convoy owner == 0x6dfc14 (LOCAL PLAYER
+0x104 u16   } merchant index — identity pinned this session):
+0x106 u16   } +0x100 ships in port, +0x102 ships at sea,
             } +0x104 convoys in port, +0x106 convoys at sea
```

All five singly-linked ship lists (+0xe2/+0xe6/+0xe8/+0xea free/port/sea,
per-town `town+0x81c`/`+0x81e`, convoy member lists) link through
**`ship+0x6`** — p3-lib's `get_next_ship_in_convoy` is really the generic
"next in whichever list I'm on" field. `end` = any value `>= count`
(usually `0xffff`).

## Ship record (stride 0x180) — merged field map

p3-lib-confirmed fields marked `(p3)`. New fields from this read:

```
+0x00  u8    owner merchant index (p3 implies; 0xff = none, >= merchant
             count = fleet-slot owner, == 0x6dfc14 = local player)
+0x02  u16   storm-avoid latch: waypoint index where the last storm detour
             was spliced; cleared by movement once >72 units away
+0x04  u16   next ship of same merchant (p3) — head at merchant+0xe (pm90)
+0x06  u16   next in current list (p3 "next in convoy")
+0x08  u16   convoy id (p3)
+0x0a  u16   x-order list: prev  } doubly-linked, sorted ASCENDING by x
+0x0c  u16   x-order list: next  } (+0x1e); only at-sea entities; exists
             to make the storm neighbor scan a local walk (see below)
+0x0e  u8    ship type (p3); low 2 bits index the static tables
+0x10  u32   capacity (p3)
+0x14  u32   max health (p3)
+0x18  u32   current health (p3) — <1 at sea = ship lost
+0x1c  u32   x — 16.16 fixed point (p3 reads the u32; the engine reads
+0x20  u32   y    the integer half as u16 at +0x1e/+0x22)
+0x24  ptr   current route: {i16x2* points, i32 len} — EXACTLY p3-lib's
             ShipRoute struct (class35 route solver output)
+0x28  u32   velocity dx per tick (16.16) }  set by ship_aim@0x517410 toward
+0x2c  u32   velocity dy per tick (16.16) }  the next waypoint
+0x30  u32   current speed / anim rate ((speed<<6)/0x73+4 while sailing;
             speed>>1 when (un)docking; 0 when stopped)
+0x34  u16   current waypoint index into +0x24
+0x36  u8    route-needs-free flag (matches p3-lib ShipRoutePtr.needs_free)
+0x37  u8    previous town (copied from +0x39 on depart)
+0x38  u8    destination town (p3)
+0x39  u8    current/last town (p3), 0xff at sea
+0x3a  u16   != -1 gates convoy_follow_step@0x50b030 tow/follow check (unread)
+0x3c  u16   dirty-flag bitfield for the view (0x8 town-change, 0x20
             status-change, 0x28 depart/arrive, 0x80 speed-change,
             0x100 storm-damage, 0x200 fleet variant, 0x1000 autoroute)
+0x3d  u8    more view flags (bit0 sunk, bit1 aging step, bit3, bit4,
             bit5 moved-a-cell)
+0x3e  s16   idle-age counter — ONE u16 spanning "+0x3e/+0x3f" (retail
             writes its low/high bytes separately; the decompile renders
             byte ops): +1 per tick in port once a day past +0x44,
             SATURATES at 0x700 (low←0, high←7 — high byte ≈ idle days
             0–7); −1 per 32 ticks at sea with a floor around −0x100
             (the sea branch clamps the high byte at (char)−1). Every
             0x100 crossing dirties the view (`dirty │= 0x200`)
+0x40  u16   crew count (vs per-type table 0x673664; cleared on wreck)
+0x42  u16   side-record index (see container +0x00), 0xffff = none
+0x44  u32   tick of last departure (aging base; set on launch)
+0x48  u32   ETA tick (departure tick + ship_route_eta@0x5169c0 travel time)
+0x50  u32   cleared on wreck (unidentified handle)
+0x54  i32[24] wares (p3)
+0x114 u32   cargo value? (float-derived sum, ship_reweigh@0x5182b0)
+0x118 u32   quantized cargo load — the speed formula's load term
+0x11c u32   overload/undercrew penalty (ship_reweigh@0x5182b0 tail)
+0x12c f32   lifetime load-factor accumulator }  per-voyage stats,
+0x130 u16   voyage count                     }  merchant twin at
                                                merchant+0x540/+0x544
+0x132 u16   trade-route (autoroute) record index — pool at 0x6dd728
             (probe-auto-route: head 0x6dd728, count u16 0x6dd72a, array
             ptr 0x6dd72c; stop record stride 0xdc: +0 next u16 (ring),
             +2 town, +3 flags, +4 goods priority[24], +0x1c price limit
             s32[24] (<0 buy at most, >0 sell at least), +0x7c qty s32[24])
+0x134 u16   status (p3) — see the state machine below
+0x136 u8    flags: bit0 = autotrade/AI-trade active (1→2 on transfer)
+0x137 u8    nonzero → freed onto the segregated +0xe6 free list
+0x138 u16   multi-purpose counter: state countdowns (dock/undock/battle),
             remaining-wait in state 1
+0x139 u8    sub-state qualifier (1 = bounced-off-frozen-port, 2 = ...)
+0x13a i16   view: smoothed interpolation value (pm91)
+0x15c u8    on-autoroute flag (nonzero = patrol/trade-route mode)
             (stays 0 for a LONE ship on its automatic route — that is
             +0x136 bit0; probe-auto-route. +0x15c is the convoy-wrapped
             status-0x14 path)
+0x15d u8    guarded merchant? (pirate_fleet_daily@0x514000 counts >= merchant-count)
+0x15e u16   arg passed with op 0x16 on crew death (message payload?)
+0x160 char[16] name (p3)
```

### Building a ship, crew (probe-shipyard, 2026-11-13 — runtime-observed)

- A shipyard order IS a ship record from the start: Execute allocates it (owner = the buyer, status +0x134 = 0xe
  "under construction", hp +0x18 = 0, max hp +0x14 = the type's) and puts it at the HEAD of the owner's ship list
  (merchant +0xe, links ship +4). Ship +0x48 holds the price paid, +0x44 / +0x4c the order tick. The yard's build
  list is town +0x81c (u16 head, linked through ship +6, 0xffff = idle). Progress = hp climbing at a per-day rate
  from town +0x854; delivery = hp == max (13 Aug for a 70-day snaikka ordered 12 Jul). Cancel (`sub_52B110`)
  refunds 90 % of +0x48 only while hp == 0.
- Crew = ship +0x40 u16. Per-type tables: minimum crew u8 `0x673660` {5,8,10,12}, `0x673664` {10,16,30,24},
  `0x673668` {6,6,5,5} (speeds).
- An automatic route halts itself (`ship_autotrade_step@0x518860` → `route_stop_has_work@0x4d5ab0`, op 0x24 "no destination specified") when a
  whole round produces no trade — rd-route-months: beer above the stop's price limit in Lübeck, so nothing to sell
  in Rostock; ops 0x23 / 0x28 are the "condition too poor" / "crew too low" halts. A captain's wage rises with
  experience on the weekly tick (person +0xa / +0xb / +0xc); the monthly tick does not touch a route ship.

## Convoy record (stride 0x3c)

```
+0x00  u8    owner merchant  (copied from founding ship)
+0x01  u8    type mask (OR of member ship types)
+0x04  u32   capacity (sum over same-owner members)
+0x08  u16   next convoy in list (active head SHIPS+0xec, free +0xe4)
+0x0a  u16   member-ship list head (via ship+0x6)
+0x0c  u32   convoy speed = min member speed (convoy_resync@0x501be0)
+0x10  u16   leader ship id
+0x12  u16   status (p3) — same value space as ship status
+0x14  u16   flags (bit1 all-same-owner, bit4 ..., bit6 regroup request)
+0x16  u16   counter (dock/undock countdown; mirrors leader+0x138)
+0x18  u32   flags32 (0x20 leader-found, 0x100 storm-hit, 0x400 wrapped)
+0x1c  u16   current town
+0x1e  u8    previous town
+0x1f  u8    destination town
+0x20  i32   money to credit owner on arrival (paid in dock case 3)
```

`convoy_wrap@0x5062f0(head*, ship)` allocates a convoy wrapping one ship (pops
+0xe4, links into `head`, copies owner/type/towns/capacity, ship+0x8 =
convoy, status = ship status, +0x16 = 0x100, +0x18 |= 0x400).
`convoy_resync@0x501be0` (`this`=convoy) re-derives everything from members: speed =
min(`ship_speed@0x5170f0`), status from the leader (7/8/0xc/0xd/0xe drop the
leader; 0x10 forces leader+convoy to 0xf; a 0x15 member — a storm — is
unlinked), then propagates status/towns/+0x138 to every member and sums
capacity (mixed owner clears +0x14 bit1).

## The per-tick step `ships_tick@0x506720(tick)` (`ecx` = SHIPS)

Called unconditionally from the dispatcher every tick (game-world-tick.md).
Shape:

1. Zero the four player counters (+0x100..+0x106).
2. **Once per day at tick-of-day `0x6f`** (`(u8)tick == 0x6f`): for each
   of the five fleet slots with a live object → `pirate_fleet_daily@0x514000(slot)`
   (`ecx` = the slot object, r2-verified). That function: if the object's
   +0x15 dissolve flag is set, destroy all its ships (`ships_free@0x507fb0`),
   zero orphan members' health, and free itself (slot = NULL); otherwise
   run per-ship AI `ship_set_pirate_fleet@0x51a4c0(slot)` and decay its 8-byte-record list.
3. **Port list walk** (head +0xe8): per-status switch.
4. **Sea list walk** (head +0xea): per-status switch.
5. **Convoy walk** (head +0xec): per-status switch on convoy+0x12.
6. **Every 8th tick** (`tick & 7 == 0`): `ships_storm_tick@0x5053c0()` — the storm tick.

Common in-port bookkeeping ("aging step", states 0/1/10 and convoy case 1):
once `tick > ship+0x44 + 0x100` (a day since departure/arrival), `+0x3e`
increments each tick; every 0x100 it dirties the view (`dirty |= 0x200`),
and it saturates at 0x700 (see the field table — the high byte counts
idle days 0–7).

### Port-list states (walk unlinks/relinks via `ship+0x6`)

| status | meaning | behavior |
|---|---|---|
| 0, 0xa | idle in port | 0xa resets to 0. Aging step. Owner human (merchant+0x8==0, accessor quirk #61): if `+0x136` bit0 (autotrade) → `ship_autotrade_step@0x518860(id)`; else on town change (or daily when `(u8)tick==0`) `presence_mark@0x535400(town, owner)` (`ecx=GAME_WORLD+0xe8`, r2-verified — clears a per-(merchant,town) byte in an 8-slot cache sub-object and recomputes via `presence_decay_town@0x535630`, the quirk-#65 saturation pass). Owner AI: `ship_ai_think@0x518b80(id)` think; if it chose status 2, `ship_ai_depart_veto@0x519eb0` may veto. |
| 1 | waiting (loading?) | player counter; aging; `+0x138` counts down to 0 → status 0, `+0x3c │= 0x20` |
| 2 | undocking | `+0x138` counts 0x40 ticks. At 0: if destination town frozen/blockaded (`town+0x2c8 & 0x4000200`, quirk #70's port closure) → bounce to status 1 with `+0x139=1` and free the route; else `ship_view_depart@0x6135c0` (view, pm91), speed = `ship_speed@0x5170f0()>>1`. At 0x40: **`ship_launch@0x5090e0` launch** (below), move to the sea list. |
| 3 | docking | `+0x138` counts 0x40 ticks. At 0: `ship_view_dock@0x6132c0` (view, pm91), `+0x3d │= 0x10`, `+0x15c = 0`, speed >>1. At 0x40: `ship_finish_dock@0x519c90()` (finish docking, unread). |
| 4 | transfer to town | unlink, status ← 6, `+0x136` 1→2, `shipyard_enqueue_ship@0x52ac80(id)` with `ecx` = town record (r2-verified): append to the **town moored list `town+0x81e`**. |
| 5 | view release | `ship_view_moor@0x613920(id)` (view class), status ← 0 |
| 8, 9 | battle band | `+0x138` counts 0x20 ticks; at 0 `ship_view_depart@0x6135c0(id,0)` + speed>>1; at 0x20 speed = 0. (pm91: the view marks all 8/9 ships with state 0x18.) |
| 0xc | held | no-op |
| 0x11 | wreck (in port list) | unlink, `+0x8 = 0xffff`. AI/fleet owner → destroy (`ships_free@0x507fb0`). Player: `ui_nav_map_drop_route@0x44f940(id)` (`ecx=[0x6cbdd8]`, view route-overlay cache purge), **`ship_wreck_snap@0x517170()` snaps the wreck to its town's harbor coords**, clear `+0x50`, health = 0, crew = 0. Kept (insurance/recovery?). |
| default | | `ships_free@0x507fb0(id)` — destroy (safety net for out-of-band statuses) |

### Sea-list states

| status | meaning | behavior |
|---|---|---|
| 0xa, 0xb, 0x16 | begin sinking | `+0x3d │= 1`, status ← 0x11, health = 0 |
| 0xf | sailing | player counter; every 32 ticks `+0x3e` decays (wear counter recovers at sea — quirk #78 note). **`ship_move_step@0x516cc0(id)` = the movement step** (below). Still moving → maybe re-sort x-order list (`ships_order_resort@0x50d0c0`) unless a follow-target check (`+0x3a`/`convoy_follow_step@0x50b030`) intervenes. Returned false: crew/health dead → wreck path (route free, unlink from both lists, status 0x11, health 0 — **the counter `+0x138` is NOT touched**: a member culled out of a convoy keeps the convoy's countdown, rd-demotion ship 114 kept 0x40; the port once zeroed it —, view invalidate `ui_nav_map_invalidate_area@0x453df0`, player-owned → **Operation `{owner,0,x,y,0x16,+0x15e}`** via `event_window_queue@0x548ca0`). Arrived at open destination: unlink; `+0x15c==0` → status 3, push onto port list (dock); autoroute (`+0x15c`, status 0x14) → wrap into a convoy `convoy_wrap@0x5062f0`, `battle_mgr_find_town_battle@0x6130b0`/`battle_town_add_convoy@0x60234c`/`battle_town_start@0x5fbfe0`/`battle_mgr_new_town_battle@0x611d80` (trade-route UI/exec band, unread). Destination frozen/blockaded → stay at sea (status 0xf, `+0x39=0xff`), human owner notified via `route_notify_blocked@0x4d5900`/`ship_flee_to_town@0x51a2c0`. |
| 0x11 | wreck (at sea) | unlink both lists, clear `+0x50`; AI/fleet → notify the two optional UI observers (`ui_menu_ship_on_ship_gone@0x494990`/`ui_ship_list_on_ship_gone@0x4778a0` with event 0x17, singletons `g_ui_menu_ship@0x6ce6d0`/`g_ui_ship_list@0x6cc950` — open ship-list windows purging the id) then destroy. Player wrecks persist. |
| 0x12 | loner at sea | if health < 1 → destroy; else **wrap into a fresh convoy** linked at SHIPS+0xec (`convoy_wrap@0x5062f0`). Non-merchant launches go straight to 0x12 (see departure), so fleet/neutral ships always sail as convoys. |
| 10 (0xa) | | see sinking row |
| default | | destroy |

### Convoy pump (status values shared with ships) — FULL READ + PORTED (pm121)

pm95's surface table, upgraded to a full read of the walk + every callee
(pm121) and **PORTED the same session**: `src/ships.c ships_convoy_pump`
(+ `ship_can_sail` / `ship_finish_dock` / `convoy_release_member` /
`convoy_free` / `convoy_disband` / `convoy_depart_gate` /
`convoy_member_speeds` / `convoy_battle_walk`), host-tested (`test_ships`
407). The piracy band (0x12's deep handlers) and the trade-route exec
band (`convoy_route_continue@0x503230` + 0x6130b0/0x60234c/0x611d80/0x5fbfe0) remain
characterized-not-ported behind `ships_env_t` seams — each leans on its
own subsystem (see below).

**Walk guards (run BEFORE the status switch, per convoy):** members-head
(`+0xa`) `>= ships_size` (empty) → unlink from the active list +
`convoy_free@0x50a3d0` (free); leader (`+0x10`) `>= ships_size` (no leader) →
`convoy_disband@0x50a580` (disband). Dead convoys are reaped here every tick.

| conv status | behavior |
|---|---|
| 0 | leader in port. `flags & 0x10` (disband requested) → `convoy_disband@0x50a580`. Else: **human owner** + leader autotrade (`+0x136 & 1`): route slot valid (`+0x132 < 0x6dd72a`) && `ship_is_ready@0x519c40` && `ship_can_sail@0x519ba0` → `convoy_route_continue@0x503230` (continue trade route); else leader `+0x3d │= 8`, `+0x136 &= 0xfc`, **Operation `{owner,0,0,cur_town,0x22,leader}`** (autoroute-halted notice). **AI owner**: `ship_ai_think@0x518b80(leader)` think; then leader counter floored to 0x200. Then: leader dest==cur → idle-aging pass over all members (0x200-dirty variant); dest≠cur → leader `prev←cur`, leader status ← 1, per member: human-owned → `presence_mark@0x535400(member.town, owner)` (presence-tracker clear, quirk #97); AI-owned → `dest ← convoy.dest_town`, dest≠cur → `ship_ai_retarget@0x519b50` (AI brain retarget) else `convoy_release_member@0x509f80` (release, already home); then `convoy_resync@0x501be0` resync (propagates the leader's status 1). |
| 1 | waiting-to-depart (also the frozen-port bounce target): members → status 1 + dirty 0x20, member counters decrement, convoy counter = max(member counters); idle-aging per member; at counter 0 → `prev_town ← town`, status = (dest_town ≠ town) ? 2 : 0, propagated to all members. |
| 2 | undocking: at counter 0 → `convoy_depart_gate@0x501eb0` (**departure gate**, full read below); returned 1 → `ship_view_depart@0x6135c0(leader,0)` (view undock) + `convoy_member_speeds@0x503cf0` (member speeds = convoy speed>>1) + **`flags32 = 0x20`** (assignment). Counter ≠ 0 → ++, syncing leader `+0x138`; at 0x40 **disperse to sea**: status 0xf, counter 0, `town = 0xff`, **`flags32 = 0xffffffff`** (r2 @0x507573 — all-ones view-event mask; flags32 is view-consumed, pm120), leader spliced at the `+0xea` anchor (`ships_order_splice@0x50ce50`), `flags │= 2`, members: `ship_reweigh@0x5182b0` reweigh, dirty │= 0x28, status 0xf, cur town 0xff, owner≠convoy-owner clears flag bit1; pure (`flags & 2`) → `convoy_ai_patrol@0x503b50` (AI patrol-op enqueue, below). |
| 3 | docking: counter++ to 0x40 (at old==0: `ship_view_dock@0x6132c0(leader)` view dock, members dirty │= 0x1000 + `+0x15c = 0`; leader `+0x138` syncs); at 0x40: status ← 0, `ship_finish_dock@0x519c90()` per member (finish docking), merchant owner: `payout (+0x20) > 0` → gold += payout (`merchant_at@0x5303c0`), human + leader non-autotrade → **Operation `{owner,0,0,town,3,leader}`**; payout=0, leader+convoy counters 0, `convoy_reelect_leader@0x5017f0` re-elect; **disband unless** (re-elect ok && pure `flags&2` && !`flags&0x10`) → `convoy_disband@0x50a580`. Mixed (captain-service) convoys ALWAYS settle+disband on dock. |
| 4 | moor into town: town invalid (≥ town count) → status 0xf, idle. Else status ← 6, members status 6 + dirty 0x20, unlink from the active convoy list, push onto **`town+0x820`** (the town's moored-convoy list). |
| 9 | battle-wait: `convoy_battle_walk@0x503930()` — members forced to status 9 (dirty 0x20, counter 0), counters ++ to 0x20; at 0x20 dirty │= 0x80 + speed = 0 (decelerate-to-stop while a battle resolves; the counter==0 view branch is dead code — fresh members start at 0). A status-9 convoy is the AMBUSH anchor `convoy_check_ambush@0x50ba80` looks for (below). |
| 0xa | `+0x16` counts down, then as 0xb (idle) |
| 0xb, 0x13 | idle |
| 0xf, 0x16 | at sea: player counter; `convoy_move_step@0x502110(every32)` = **convoy movement** (PORTED pm119 `convoy_move_step`, VALIDATED pm120). ret==0 (arrived/stopped) + leader valid: status==0x14 (autoroute-arrived) → unwrap: unlink convoy, order-unlink leader, `convoy_check_ambush@0x50ba80` **ambush check** (below; battle started → done); else `presence_mark@0x535400(town,owner)` + trade-route attach band (`battle_mgr_find_town_battle@0x6130b0` <0xff → `battle_town_add_convoy@0x60234c`, else `battle_mgr_new_town_battle@0x611d80`+`battle_town_start@0x5fbfe0`). status≠0x14 → order-unlink leader + order-unlink any member with stale x-links. ret==1 (sailing): leader's `+0x8`==cid → follow-target upkeep (`+0x3a`/`convoy_follow_step@0x50b030`; no route or target gone → zero velocity) + `ships_order_resort@0x50d0c0` re-sort; `+0x8`≠cid (inconsistent) → `convoy_reelect_leader@0x5017f0` re-elect. |
| 0x12 | pirate/escort cruise (the PIRACY BAND — deep handlers read pm121, still unported): relink order-entity if unlinked (`ships_order_splice@0x50ce50(x,0xffff)`); counter/leader-`+0x138` sync-decrement; `flags & 0x40` (engage-forced) → validate the marked target (`+0x50` sailing) → **`pirate_engage@0x50bc40` ENGAGE** (below); else every 4th tick `pirate_scan_target@0x50d9e0` (target scan) + `pirate_decide_attack@0x515360` (engage decision) → same engage path. Then: leader has no route → `pirate_cruise@0x505c90` (cruise/retarget, below; returned 1 → convoy absorbed home, done); `convoy_move_step@0x502110(1)` move; ret==0 → unlink + (leader valid → order-unlink, `prev←town`, `battle_mgr_new_town_battle@0x611d80`+`battle_town_start@0x5fbfe0` re-route band; else `convoy_free@0x50a3d0` free); ret==1 → `ships_order_resort@0x50d0c0` re-sort. |
| default | disband: `convoy_release_member@0x509f80(member)` each + `convoy_free@0x50a3d0(convoy)` (free) |

### Convoy pump callees — READ + PORTED (pm121; seam-only where noted)

**`convoy_depart_gate@0x501eb0` (606B) — the departure gate** (convoy case 2 at counter 0;
`ecx` = convoy; returns bool "departing"). Leader invalid → status 0, ret 0.
Leader fails `ship_is_ready@0x519c40` (ready) or `ship_can_sail@0x519ba0` (manned) → convoy
status 0, `flags32 │= 0x20`, leader `dest ← dest? no: +0x38 ← +0x39`
(cur), status 0, **dirty word `= 0xa0`** (assignment, r2 @0x502102), ret 0.
Dest town valid + frozen/blocked (`town+0x2c8 & 0x4000200`) → convoy status
← 1, counter = 0x100, `flags32 │= 0x20`, leader dest ← dest town, status 1,
**dirty `= 0xa0`** (@0x501f56), counter 0x100, `ship_release_route@0x516840` route free,
ret 0 (the case-1 row then counts the 0x100 back down — the frozen-port
retry loop). Else DEPART: `ship_depart_prep@0x516bc0()` (leader departure prep), player
owner → `ui_nav_map_drop_route@0x44f940` view route purge, `flags &= ~0x10`; per member:
unmanned (`ship_can_sail@0x519ba0`) → dirty │= 0x40, dest←cur, convoy `flags32 │=
0x4020`, `convoy_release_member@0x509f80` release, status 0; manned → **cargo-in-transit
accounting**: `dest_town (+0x1f)` valid → `town[dest_town]+0x670[24] +=
member cargo (+0x54, 24 dwords)` and always `town[town(+0x1c)]+0x370[24] +=
same` (the town economy's outbound/expected-goods ledgers,
economy-records.md); owner≠convoy-owner clears flag bit1; member status ←
2, `+0x37 ← convoy.town`, `+0x38 ← dest_town`, dirty │= 0x20, eta (+0x48)
= leader's. Then `prev_town ← town`, `convoy_resync@0x501be0` resync, status ← 2,
counter = 1, ret 1.

**`convoy_member_speeds@0x503cf0` (69B)** — every member `speed (+0x30) = convoy.speed >> 1`.

**`convoy_battle_walk@0x503930` (181B)** — battle-wait member sync (see case-9 row).

**`convoy_release_member@0x509f80(id) (630B) — convoy member release** (the universal "pop a
ship out of its convoy" used everywhere): no-op unless the convoy status ∈
{0,1,2,3,4,5,0xf,0x12}. Unlink from the member chain, ship dirty │=
0x1068, `ship.convoy = 0xffff`, side-record invalid (`+0x42 >= side_count`)
→ `+0x15c = 0` (autoroute off). Re-place by convoy status: 0/1/4 → ship
status = same, counter 0, all three towns ← convoy.town, push port list;
2/3 → leader keeps the convoy's status (+ prev/cur ← town, dest ←
dest_town) and **releases every remaining member recursively**; non-leader
→ status 3 (docking) with counter = (convoy status 3 ? convoy counter :
0x40 − counter clamped ≥ 0), towns ← town, push port list; 5 → status 0,
push port list; 0xf → non-leader order-spliced after the leader
(`ships_order_splice@0x50ce50`) with speed/velocity zeroed, push SEA list, status 0xf, cur
town 0xff, leader again recursive-releases the rest; 0x12 →
`convoy_reelect_leader@0x5017f0` re-elect only. Always `convoy.flags32 │= 0x4000`.

**`convoy_free@0x50a3d0(cid) (267B) — convoy free**: open convoy-list window purge
(`g_ui_menu_ship@0x6ce6d0` → `ui_menu_ship_on_convoy_gone@0x494a80`), **destroy** every remaining member
(`ships_free@0x507fb0` — members must be released BEFORE freeing if they are to
survive), unlink from the active list, push onto the free-convoy list
(`+0xe4`) unless already linked there, status = 0xff.

**`convoy_disband@0x50a580(cid) (1368B) — disband + the convoy-captain freight
settlement** (SEH-guarded view lock `chronicle_rec_init@0x51a850`/`0x51aab0`): status 6
(moored) → unlink from `town+0x820`, relink to the active head, convoy +
members status 0 counter 0. Then, merchant owner + MIXED convoy (`flags &
2` clear — the captain-service case) + completed leg (`town` valid &&
`town == dest_town` && `prev_town != dest_town`):
`X = ⌊√(20·d)⌋`, d = `town_distance@0x531b70(prev_town, town) & 0xff` (the sea
distance); per FOREIGN merchant among the members: freight value =
Σ max(`ship.cargo_value (+0x114)`, 100) over that merchant's members (each
released via `convoy_release_member@0x509f80`), **charge = 10·((X·⌊√value⌋ + 99)/100)**
(corrected 2026-11-16: two square roots, as `src/ships.h` has them; measured
live in rd-convoy-joiner: d 4 → 10, d 8 + value 28,387 → 210),
merchant.gold −= charge, merchant ledger `+0x4bc` += charge, human →
message 0x32 {dest_town, charge, route words} (`chron_post@0x4d6530`); own/fleet
members just released. Owner: `merchant_captain_repute@0x4f9050(n_foreign, 1)` (captain
reputation/XP), gold += Σ charges, ledger `+0x4c8` += Σ, human → message
0x31. No completed leg → release all, `merchant_captain_repute@0x4f9050(n_foreign, 0)`. Fleet
owner or pure convoy → release all. Always `convoy_free@0x50a3d0` free at the end.

**`convoy_ai_patrol@0x503b50` (405B) — the AI patrol-op enqueue** (pure AI convoys after
disperse-to-sea): owner AI + no battle pending (`0x6de52a/2b == 0`) +
sim live (`0x6df31c == 0`) + leader valid → `op_init@0x535740()`; require
EVERY member healthy (`health ≥ max − max/16`) and light (`load (+0x118) ≤
5000`); then enqueue **Operation 0x1e** `{0x1e, 0, convoy, 0, (rand&0x1f)+0x14}`
(via `op_submit@0x54aa70`) and **4× Operation 0x1f** with `convoy_patrol_submit@0x534f10(...)`
randomizing the target words — the AI convoy's synced patrol/escort
mission (adds ops 0x1e/0x1f to the engine-actions.md 0x535760 table).

**`convoy_check_ambush@0x50ba80(id) (436B) — the ambush/rendezvous check on arrival**: walk
the side-record pool (`sched_at@0x4d8db0`, head `0x6dd744`, count
`0x6dd748`) for a **type-0x24 record whose town == the ship's cur
town**; if found, find the active convoy in **status 9** (battle-wait)
anchored at that town and unlink it; `battle_mgr_new_battle@0x611cd0()` ≥ 0xff → relink,
ret 0; else ensure the arriving ship has a convoy (pop free `convoy_alloc@0x509ae0`
+ ctor `convoy_init@0x501680(ship, 0x10)`, status 0x14) and **`battle_start@0x605420(ship,
ambush_leader, 0, 0)` — launch the sea battle**. Ret 1 = boarding started
(the caller skips docking).

**The piracy band** (status 0x12's deep handlers; each seam-worthy, all
lean on the nav singleton / fleet AI / battle screen):
- `pirate_scan_target@0x50d9e0(leader) (613B)` — target acquire: current target (`+0x50`)
  stays only if sailing (0xf/0x10) within radius² `SHIPS+0xfc` and outside
  the three SAFE RECTS (`0x673568..0x673580` — protected sea zones); else
  nearest-neighbor rescan along the x-order list both ways (x-window
  `SHIPS+0xfe`, radius² `SHIPS+0xfa`), skipping storms (0x15) and
  safe-rect ships. Returns "have target".
- `pirate_decide_attack@0x515360(leader) (1008B)` — engage decision: target not own/fleet +
  sailing; human pirate needs war standing (merchant `+0x39c` relation
  table vs `g_game_options@0x6cc3e8+0x13`) and counter < 0x900; AI gated by merchant
  flag bit2 and counter == 0; then a fleet-strength comparison
  (crew/marines/value sums via `battle_ship_speed@0x612930`) decides.
- `pirate_cruise@0x505c90(&cursor) (1522B)` — pirate cruise/retarget: member
  wear check (crew below type minimum `k_ship_min_crew@0x673660[type]`, health <
  max·0.8, morale `+0x120` < 0x12) → worn; default waypoints toggle
  between the two pirate anchors (0x3d2,0x317)/(0x220,0x368); crowded sea
  (> `SHIPS+0xf8` convoys) → a random BLOCKADED town's approach (town
  flag 0x40, coord table `g_map_sites@0x6ddbb0/b4`); worn → sail home to the
  fleet slot (`pirate_fleet_of_ship@0x51a470`); already home → unlink + `pirate_fleet_absorb@0x514b80`
  (fleet absorb) + ret 1 (convoy gone); else shadow the marked target's
  nav cell (class35 `g_nav@0x6cbdc8+0x20/+0x24` tables, the
  `·0xdd0+500 → /1000+0x44` cell→map transform) under the seeded-RNG
  guard (`rng_ctor@0x46c320/30/40/80`). Ends `ship_set_course@0x5172a0(0xff,x,y,leader)`
  (plot route).
- `pirate_engage@0x50bc40(cid) (909B)` — ENGAGE/boarding: convoy → status 0x14,
  anim-kind propagated, target taken from leader `+0x50`; target convoy's
  members → 0x14 (human) / 0x12 (AI) + `ship_battle_snap@0x5176c0` snap, its convoy
  unlinked (status ← 0x14 / `ship_mark_attacked@0x50cfb0`); lone target wrapped into a
  fresh convoy (`convoy_wrap@0x5062f0`, flags 0x12, `flags32 = 0xffffffff`);
  then `battle_mgr_new_battle@0x611cd0` + order-unlink both + **`battle_start@0x605420(attacker,
  defender, 0, 0)` — the sea-battle launch** (unread).

**`ship_ai_retarget@0x519b50` (70B)** — AI ship-brain retarget glue (`+0x13b ← dest`,
plan/replan via `ship_ai_trade_office@0x5193f0`/`ship_ai_sell_cargo@0x5196b0` + `ship_ai_buy_cargo@0x519920`) — the
0x519xx AI band, seam.

**`convoy_route_continue@0x503230` (1725B)** — autoroute continue: executes the leader's
trade-route slot (`+0x132` into the `0x6dd72c` pool, stride 0xdc) —
the trade-route exec band, its own future read.

## Convoy movement `convoy_move_step@0x502110(every32)` (`ecx` = CONVOY) — READ (pm118b)

The status-0xf/0x16 convoy's at-sea step, the `ship_move_step@0x516cc0` (single-ship
`ship_move_step`) counterpart. `param_1` = the every-32-ticks flag (idle-age
decay gate); `ecx` = the convoy record; returns a bool (roughly "still at sea").
`0x6de4b4` is the live game tick (`&3` = the per-4-tick wear phase; `&0x7f ∈
{0x28,0x50,0x78}` = the AI-member wear phase → `local_2c`). Structure:

1. **Leader move.** `leader = ship[convoy+0x10]`. If `leader.health (+0x18) < 1`
   → `convoy_reelect_leader@0x5017f0` (re-leader, below) first. Add leader velocity
   (`+0x28/+0x2c`) into position (`+0x1c/+0x20`); if the integer cell
   (`+0x1e/+0x22`) changed, latch view-dirty `0x2000` (MOVED) for propagation.
2. **Member propagate + at-sea wear (quirk #78).** Walk members (`convoy+0xa` →
   `ship+0x06`): copy the leader's new position to each, OR in the move-dirty,
   and decay health — **human**-owned members (`merchant+0x8 == 0` via the
   `merchant_at@0x5303c0` accessor) lose 1 HP on the `tick&3==0` phase, **AI** members
   lose `local_2c` (1 on the 0x28/0x50/0x78 phase). A member reaching `health<1`
   is **culled**: unlink from the member list, detach its ship-view (the
   `sched_report_ctor@0x4f3980`/`sched_report_init@0x4f3ad0` pair inside the fn's C++ `__try` — a side-record
   swap on `convoy+0x02`'s `sched_at@0x4d8db0` record, see field note below), clear
   `convoy+0x10` if it was the leader, force status `0xf` (unless `0x12`), mark
   wreck-dirty `0x160`, sever `ship+0x08`, then `convoy_wreck_to_sea@0x505c30` (splice the wreck
   onto the sea list at `SHIPS+0xea`, reweigh, town=0xff). A live member on the
   `every32` tick decays `idle_age (+0x3e)` (the recovery-at-sea counter).
3. **Arrival resolution** (only if a leader remains). No route (`leader+0x24 ==
   0`) → human owner gets a "drifting" nudge (`ship_flee_to_town@0x51a2c0`), convoy flags32
   |= 0x80, members' velocity zeroed. Else check the current waypoint
   (`route[+0x34]`) against the leader cell: not reached → return (keep sailing);
   reached → advance `+0x34`, zero the fractional accumulator, and:
   - **more waypoints** → `convoy_resync@0x501be0` (resync) + `nav_aim` (`ship_aim@0x517410`,
     an existing env seam) at the next point + `convoy_set_anim@0x50a240` (anim-rate setter,
     below). Return "sailing".
   - **last waypoint** → resolve position to a town via `ship_town_here@0x517260`
     (= `nav_pos_to_town`/`nav_pos_to_town@0x446d50` clamped to `<0x28`, the existing seam):
     - **fleet/neutral owner** (`owner >= merchant_count`) → free route, status
       `0x12` (loner) or hop to a valid adjacent town.
     - **no town (open sea)** → free the route; a SPECIAL sea rect
       (`x<0x82`, `0x578<y<0x708`) triggers `convoy_expedition_depart@0x5029f0` (**the expedition departure** — once
       read as a "derelict spawn"; rd-expedition 2026-11-16, see wave 15 below); else notify the human owner (`post_event` code 3 = stranded,
       the `event_window_queue@0x548ca0` seam) and reset members.
     - **arrived at town `t`**: autoroute (`leader+0x15c != 0`) and `t` not
       blockaded (`town+0x2c8 & 0x4000000`) → status `0x14` (autoroute-arrived),
       members to `0x14` town-transfer. Normal + docking allowed (`town+0x2c8 &
       0x4000200` clear, or the leader is human/non-autotrade) → status `3`
       (dock), members `3`, `convoy_dock_prep@0x501e10` (dock-prep: touch each distinct
       member-owner's merchant record), flags32 |= 8. Blockaded → notify
       (`event_window_queue@0x548ca0`/`ship_flee_to_town@0x51a2c0`, human also `route_notify_blocked@0x4d5900`), stay at sea.
   - Tail: if the convoy owner is the local player (`0x6dfc14`),
     `view_drop_route` (`ui_nav_map_drop_route@0x44f940`, seam) refreshes the map.

### Sub-callees (all PORTED pm119 — `src/ships.c`)

| fn | size | role | port |
|----|-----:|------|------|
| `convoy_reelect_leader@0x5017f0` | 996 | **re-leader**: leader died → pick a new ready member (`ship_is_ready@0x519c40` readiness gate), hand over the trade-route slot (`+0x132`, releasing the old via `route_free@0x4d4dd0`), re-splice x-order (`ships_order_splice@0x50ce50`); none ready → any member with a side-record (`+0x42<count`), else alloc one (`captain_alloc@0x5097c0`); still none → mark wrap (flags32 |= 0x400). | `convoy_reelect_leader` (readiness pure; route-release + side-alloc seams) |
| `ship_town_here@0x517260` | 50 | pos→town: `nav_pos_to_town` clamped to `<0x28` else −1 | inlined into `convoy_move_step` (the `town > 0x27 → -1` clamp) |
| `convoy_set_anim@0x50a240` | 108 | anim setter: for all members, `+0x30 = anim`, `+0x48 = eta`, `+0x01 = anim_kind` | `convoy_set_anim` (pure) |
| `convoy_wreck_to_sea@0x505c30` | 85 | wreck→sea-list: `ships_order_splice@0x50ce50` splice at `+0xea`, `ship_reweigh`, relink, town=0xff | `convoy_wreck_to_sea` (pure) |
| `convoy_dock_prep@0x501e10` | 152 | dock-prep: touch the owner + each distinct member-owner merchant record (`merchant_at@0x5303c0`) | `convoy_dock_prep` (`merchant_touch` seam) |
| `convoy_expedition_depart@0x5029f0` | 297 | **the expedition departure** (once read as a derelict spawn): the type-18 scheduler record (`sched_add@0x4d8cf0(tick)`) that returns it, status 0x13, unlink leader from x-order, view event if on-screen (`ui_menu_ship_get_selection@0x4885a0`), an AI owner's travel gold from its cash (`gold>>2`, clamp 0x2710..100000, deducted), members → offscreen (30000,30000) status 0x13 | `convoy_expedition_depart` (`expedition_sched_alloc`/`view_expedition_event`/`merchant_gold[_set]` seams; member reposition pure) |

**Field-map refinement:** `convoy_move_step@0x502110` reads **`convoy+0x02`** as a u16 index
(`< 0x6dd748`) into the `sched_at@0x4d8db0` pool — a per-convoy handle used on
member death to detour/notify. `ships.h` still treats `+0x02/+0x03` as padding;
the port folds this whole member-death side-record/view swap (the C++ `__try`)
into ONE opaque `member_view_detach(cid, dead_ship)` seam, so the `+0x02` handle
+ pool gating live behind it (unmodeled). Separately, **`convoy+0x24`** — the
first u16 of the 16-byte 0xff region the convoy ctor `convoy_init@0x501680` memsets — is
now modeled as `convoy_t.exp_dest0_x` (expedition destination 0): the expedition exit fires only when
`< 0x7fff`, so the retail 0xffff default SUPPRESSES it (a calloc'd/deserialized
convoy must set it to 0xffff; the deserializer maps `+0x24`).

### Port plan — EXECUTED (pm119)

The plan below was followed verbatim (the split landed A: prims + resync +
readiness → B: re-leader → C: driver + derelict, each host-tested). All the NEW
seams it anticipated are now `ships_env_t` fields. Kept for the rationale.

Far more portable than 2271B suggests: the external world is reached almost
entirely through **seams that already exist** in `ships_env_t` — `nav_aim`
(0x517410), `nav_pos_to_town` (0x446d50), `view_drop_route` (0x44f940),
`post_event` (0x548ca0), `merchant_is_ai` (0x5303c0+8) — plus ported list
primitives (`ships_order_unlink` 0x50d040, `ships_order_splice` 0x50ce50,
`ship_free_route` 0x516840, `ship_reweigh` 0x5182b0, convoy resync 0x501be0).
NEW seams/helpers the port needs: (a) a **town-record accessor** for the
`+0x2c8` flags (blockade 0x4000000 / dock 0x400 / frozen 0x200 — the same word
`ship_move_step` already consults for the frozen-port bit, so likely one shared
town seam); (b) `ship_is_ready@0x519c40` **ship-readiness** (also wanted by opcode 0x15,
engine-actions.md — port once, share); (c) a **wreck-pool** seam
(`sched_add@0x4d8cf0`, the scheduled-task/entity pool) + the `ui_menu_ship_get_selection@0x4885a0` view
event for `convoy_expedition_depart@0x5029f0`; (d) `route_free@0x4d4dd0`/`captain_alloc@0x5097c0` (trade-route release
/ side-record alloc) for the re-leader. The C++ `__try` is only the member-death
side-record swap — model it as a plain seam call. Recommended split: land
`convoy_set_anim@0x50a240`, `convoy_wreck_to_sea@0x505c30`, `ship_town_here@0x517260`, `convoy_dock_prep@0x501e10` (small,
prim/seam-only) first, then `convoy_reelect_leader@0x5017f0`, then the `convoy_move_step@0x502110` driver, then
`convoy_expedition_depart@0x5029f0` last (its wreck-pool/view deps are the least-specified).

### Live cross-check — VALIDATED tick-by-tick against retail (pm120)

`tools/xcheck/xmove.c` (the host predictor: feeds a live-read pre-tick
snapshot through the REAL `src/ships.c convoy_move_step`) +
`tools/xcheck/xmove_convoy.py` (the driver: slows the sim to ~400ms/tick,
bracket-reads coherent snapshots of an at-sea AI convoy — convoy record +
every member ship record + the leader's route + the game tick `0x6de4b4`,
tick re-read to prove nothing advanced mid-read — and diffs the port's
prediction against retail's own next-tick state, field by field).

**Result: 840/840 consecutive-tick pairs byte-exact** across four runs
(convoy 21 ×2 — 5 AI members, 250+109 pairs; convoy 20, 2 members, 158;
convoy 7, 2 members, 323), covering 28 every32 idle-age decays, ~210
wear-phase ticks and 10 waypoint advances — leader 16.16 movement, member
position propagation, AI wear, idle-age recovery, waypoint advance +
fraction re-centering, resync'd convoy speed and the recomputed anim_rate
all match. **The DOCK arrival was captured live** (convoy 7): on the
transition tick the port predicted `ret=0, status=3`, resolved the route
endpoint to town 18 via the same `nav_pos_to_town` value retail used,
read the same `town_flags` (0x1600e0 → docking allowed), and produced
ZERO field diffs against retail's post-tick state — even with the pump's
same-tick composition on top. Convoys 20/21 also docked exactly when
predicted (transition tick not diffed in those earlier runs).

Two oracle blind spots surfaced (NOT port bugs; both decompile-confirmed):

- **`anim_kind` (+0x01) is the HEADING selector** — retail `nav_aim`
  (`ship_aim@0x517410`) rewrites it on every re-aim (quadrant values 1/5/9/0xd
  ± skew, masked `&0xf`; 517410.c:54-105) BEFORE `convoy_set_anim`
  propagates it, so on aim ticks its value is nav-seam-owned (the port
  propagates whatever the seam leaves). Field identity resolved — ships.h
  updated.
- **`convoy.flags32` is view-consumed** like `ship.dirty`: the resync's
  `|= 0x20` (leader-found; 501be0.c:35) is retail-identical but the view
  clears the aggregate between snapshot reads, so the driver tracks it
  outside the pass/fail set.

The tick-parameter identity also fell out: the step that produces the
T→T+1 transition runs with `0x6de4b4 == T+1` and
`every32 = ((T+1) & 0x1f) == 0` — the tick increments before the SHIPS
pump, and the wear/decay phases align only under that offset (any ±1
shift would have mismatched all 28 every32 events).

## The storm tick `ships_storm_tick@0x5053c0` (every 8th tick) — pm94's open trail CLOSED

Walks all 16 registry slots (`SHIPS+0x20`, stride 0xc). Per live storm:

- **Storms are STATIONARY.** No position update exists — "drift" was the
  wrong guess. The registry's cached x/y stay authoritative.
- Storm entity status is forced to **0x15** every storm tick.
- **Neighbor scan via the x-order list**: from the storm entity, walk
  `+0xa` (prev) while `x >= storm.x − 0x24`, then `+0xc` (next) while
  `x <= storm.x + 0x24`, filtering `|y − storm.y| <= 0x24`. This is what
  the x-sorted doubly-linked list is FOR — O(local ships) instead of
  O(all ships).
- Ships inside the ±36 box with a **side-record** (`ship+0x42 <
  SHIPS+0xf2`) get `storm_avoid@0x505290` — **automatic storm avoidance**: find
  the first route waypoint > 36 units from the storm (dist² > 0x510),
  splice a detour via nav `nav_detour_storm@0x447580`, zero velocity, latch `+0x2` =
  current waypoint (so it won't re-detour until 72 units away — cleared
  by the movement step), and if the ship is the player's, purge the route
  overlay cache (`ui_nav_map_drop_route@0x44f940`). If the ship's own destination waypoint
  is inside the storm box, no detour.
- Ships within **dist² < 0x310 (28 units)** of the core:
  - **type 0** (late-summer): health −= `max_health >> 6`, flag
    `dirty |= 0x100`; if the victim is in a convoy, EVERY member takes
    the hit, each clamped to min 1 HP — but a SOLO ship is **not
    clamped** (storms sink loners outright; convoys only get softened).
    Corollary: when several members of one convoy sit in the core, each
    triggers its own convoy-wide pass — members get damaged once per
    in-core member per storm tick. THEN the stall (below).
  - **type 1** (early-summer): stall only, no damage.
  - **type 2** (winter): health −= `max_health >> 5` (double damage),
    **no stall**.
  - **The stall**: repeatedly subtract the ship's own velocity from its
    16.16 position, committing only while the integer cell doesn't
    change — i.e. rewind the fractional movement without ever crossing a
    cell boundary. A ship in a summer storm core makes zero net progress.
    Convoy members' positions are then synced to the stalled ship.
- Registry `+0xa` (the "zeroed at spawn" field): decays by 4 per storm
  tick; crossing to 0 dirties the sea-map (`[0x6cbdd8]+0x2b22 = 1`).
  Its producer is still unseen (render fade/flash intensity?).
- **Expiry**: registry `+0x2` (duration) −= 8; when `< 8` → unlink the
  entity from the x-order list, status ← 0xff, push onto the entity free
  list (+0xe2), slot ← 0xffff, dirty the sea-map.

Quirk **#77** captures the mechanics a port must reproduce.

## Movement `ship_move_step@0x516cc0(id)` (`this`=ship) → bool "keep sailing"

1. `op_init@0x535740()` (tiny, unread — counter?).
2. **Wear (quirk #78):** real-merchant ships lose **1 health every 4th
   tick** (`tick & 3 == 0`) while in this state. Health < 1 → return 0
   (the caller wrecks the ship — storms usually only soften targets; wear
   applies the coup de grâce).
3. No route: AI merchants (`merchant+0x8 != 0`) with the sim live
   (`0x6df31c == 0`) enqueue — every 64 ticks, staggered by
   `tick ^ id` — a synced **Operation `{0, id, town, x, y}`**
   (`op_submit@0x54aa70`, p3-lib INSERT_INTO_PENDING_OPERATIONS_WRAPPER) with
   town = destination or the merchant's **home town (`merchant+0x19`)**
   and x/y from the static town data — i.e. derelicts sail home.
4. Route: position += velocity (16.16); crossing a cell sets
   `+0x3d |= 0x20`. Storm-avoid latch `+0x2` clears once > 0x48 units
   from its waypoint. Reaching the current waypoint **exactly** (integer
   equality) advances `+0x34`; more waypoints → fraction re-centered to
   0x7fff and velocity re-aimed via `ship_aim@0x517410(speed, wx, wy)` with
   speed re-derived inline (same formula as `ship_speed@0x5170f0`); anim rate
   `+0x30 = (speed<<6)/0x73 + 4` (speed-change ≥16 dirties `+0x3c|0x80`).
5. Route exhausted: `nav_pos_to_town@0x446d50(pos)` resolves the endpoint to a town
   (< 0x28): normal → snap to the town's approach point, `+0x39` = town,
   return 0 (dock); autoroute (`+0x15c`) with a real route → status 0x14,
   return 0; else not-a-town → free the route, clear ETA `+0x48`,
   `+0x3c |= 8`, human owners get **Operation `{owner,0,x,y,8,id}`**
   ("ship reached open-sea destination").

### Speed `ship_speed@0x5170f0()` — byte-exact p3-lib confirmation

```
load_factor  = 0x1000 − load(+0x118)·0x266 / capacity(+0x10)      // /4096
base         = u16[0x67366c + (type&3)·2]                          // p3-lib base_speed_ptr
health_f     = clamp(health·0x82/max_health + 0xa5, 0xcc, 0x100)   // /1024, floor 204/256
speed        = (load_factor·base >> 12) · health_f >> 10
```

Matches p3-lib `calculate_travel_time`'s factors (CAPACITY_FACTOR_MAX
4096, HEALTH_FACTOR_MAX 256) — the fourth byte-exact p3-lib
cross-confirmation in this subsystem.

## The ship walks — PORTED (pm122): `ships_tick` = the COMPLETE `ships_tick@0x506720`

The port-list and sea-list walks (`src/ships.c port_walk`/`sea_walk`) and
the composed step `ships_tick` (counters → tick-of-day-0x6f fleet-daily
seam → port → sea → convoy walks → every-8th-tick storm tick) landed with
their callee layer, all byte-read:

- **`ship_depart_prep@0x516bc0` depart prep — PORTED** (`ship_depart_prep`, replacing
  the short-lived seam): zero velocity, park on the CURRENT town's
  harbor point (the `0x6ddbb0` table = the existing `town_approach`
  seam) with fraction 0, and when `route == NULL` plot one via the new
  `nav_plot` seam (`nav_find_route@0x445010` + eta = tick + `ship_route_eta@0x5169c0`),
  `waypoint = 0`, `avoid_latch = 0`, anim-kind fold (`>7 → 2`, else
  `(k-4)&7`).
- **`ship_launch@0x5090e0` launch — PORTED** (`ship_launch`; see the legacy
  section below for the original read). NB the LONE-ship in-transit adds
  hit BOTH `+0x370`/`+0x670` at the DEST town, while the convoy gate
  (`convoy_depart_gate@0x501eb0`) posts `src+0x370` / `dest+0x670` — and the finish-dock
  reverses both AT the dest. Merchant stats behind `merchant_voyage`.
- **`ship_ai_depart_veto@0x519eb0` AI depart veto — PORTED** (`ship_depart_veto`): scans
  the active convoy list for an OPEN (`flags & 2` clear) status-1 convoy
  with the same town+dest → JOIN (pop off the port list into the member
  list, `flags32 |= 0x4002`, own route freed); else unless > 10 open
  convoys are already waiting, FORM one (`convoy_form@0x509b90(id, 0, 5 days,
  dest)`); else sail alone (status 2).
- **`convoy_form@0x509b90` form / `convoy_wrap@0x5062f0` wrap / `convoy_init@0x501680` ctor /
  `convoy_alloc@0x509ae0` grow — PORTED** (`convoy_form`/`convoy_wrap`/
  `convoy_init`/`convoys_grow`): the convoy allocation band. Grow adds
  0x20 records threading the free list from the (== old size) free head;
  the ctor memsets the `+0x24` region 0xff (word24 + the `+0x02`
  side_handle now modeled) and ORs `flags32 |= 0x4401` into whatever was
  there (uninitialized on a fresh grow — the port zeroes, a deviation);
  the wrap copies owner/type/towns/capacity + `counter = 0x100`, ctor
  flags 2; form uses ctor flags 0 (OPEN, joinable) for a real leg else 3,
  `counter = days<<8`.
- **`ship_wreck_snap@0x517170` wreck snap — PORTED** (`ship_wreck_snap`): harbor
  point of town → prev_town → dest_town → 0.
- **`ship_report_loss@0x519d90`** (the human ship-loss message, 0x1b-coded record from
  ship type/coords/crew/side-record) stays a seam (`loss_notice`), as do
  `ship_autotrade_step@0x518860` (the lone-ship autotrade executor over the trade-route
  pool — `ai_autotrade`) and `pirate_fleet_daily@0x514000` (the fleet-slot daily:
  dissolve-flagged slots destroy their ships, else per-ship AI
  `ship_set_pirate_fleet@0x51a4c0` + 8-byte-record list decay — `fleet_daily`).

Walk rows worth their salt (all in the port): port case 0's human
presence-clear fires on a TOWN CHANGE or once a day (`(u8)tick == 0`);
case-2's cast-off bounces off a frozen port into a one-day wait
(counter 0x100) BEFORE the launch; case 4 suspends autotrade
(`flags136 1→2`) as it moors; the port wreck row destroys AI/fleet hulks
but PERSISTS player wrecks (snapped to the harbor, crew/health zeroed);
the sea 0xf arrival distinguishes dock / frozen-or-blockade bounce
(human autotrade notified via `route_notify_blocked@0x4d5900`, AI nudged via
`ship_flee_to_town@0x51a2c0`) / restricted-dock ambush-check re-splice / autoroute
wrap+band handoff; and sea loners (0x12) wrap into fresh convoys at the
convoy-list head every tick.

## Departure `ship_launch@0x5090e0(ship*, id)` + `ship_depart_prep@0x516bc0` (original read)

Launch (state 2 → sea list): stamp `+0x44` = tick; `ship_reweigh@0x5182b0`
(recompute load `+0x118` — quantizes wares to barrel/load units via the
`0x672c13` flag table, wares 0x14..0x17 mod 10, + crew·2000);
`ship_depart_prep@0x516bc0`: snap to the current town's approach point and, if no
route is set, **solve one via `nav_find_route@0x445010`** (p3-lib class35
`calculate_route`, route_type 2) from the current town's approach point
to the destination's, store needs-free at `+0x36`, and set **ETA
`+0x48` = tick + `ship_route_eta@0x5169c0(route)`**. Status ← 0xf, splice into the
x-order list. Then the stats: each ware count is added to `town+0x370[w]`
and `town+0x670[w]` (departure-cargo ledgers), and for real merchants the
load-factor stats accumulate (`merchant+0x540 += load/capacity`,
`merchant+0x544 += 1`; ship twins `+0x12c`/`+0x130`) — the trader-rank
"average load" inputs. Non-merchant owners launch as status 0x12
(→ auto-wrapped in a convoy next tick).

## Destructor `ships_free@0x507fb0(id)` — release from everything

Free route → return the side-record (+0x42) to its free list → unlink
x-order list → release the autoroute record (`+0x132`, via
`route_free@0x4d4dd0(idx,0)` on the **trade-route pool singleton `0x6dd728`**
{+0x0 free head, +0x2 count = `0x6dd72a`, +0x4 array}, records stride
**0xdc linked in a ring** — a multi-stop trade route, one 0xdc record per
stop; `ships_route_rename@0x509030` detaches ships) → double-free guard (scan free list
+0xe2) → status 0xff → unlink from merchant chain (head `merchant+0xe`,
pm90 confirmed) or notify the five fleet slots (`pirate_fleet_remove_ship@0x515f00`) → unlink
from whichever of {+0xe8, +0xea, every town's +0x81c/+0x81e} list holds
it → unlink from its convoy member list + `convoy_resync@0x501be0` resync → push
onto free list +0xe2, or +0xe6 if `+0x137` set. Optional UI observers
(`g_ui_menu_ship@0x6ce6d0`/`g_ui_ship_list@0x6cc950` — open ship-list windows) get the id
purged with event 0x17 first.

## Identities resolved by cross-reference this session

- **`0x6dfc14` = the local player's merchant index** (drives the four
  SHIPS UI counters, view-cache purges, and player-only notifications).
- **`[0x6cbdc8]` = p3-lib class35 = the NAVIGATION singleton**: nav-vector
  points `+0xc` (count `+0x1c`), the byte navigation matrix `+0x14`
  (dims `+0x18/+0x1a` — pm94's "open-water grid"), route solver
  `nav_find_route@0x445010(args{src,dst},type)` → `ShipRoute{points,len}`.
  `nav_detour_storm@0x447580` (storm detour) and `nav_pos_to_town@0x446d50` (pos→town) are the
  same class's helpers.
- **`[0x6cbdd8]` = p3-lib class37 = the sea-map view**: scroll pos
  `+0x14/+0x18`, viewport size `+0x2c/+0x30` (from `ui_nav_map_invalidate_area@0x453df0`'s
  invalidate-rect via `0x4b9650`), per-ship route-overlay cache `+0xa4`,
  content-dirty byte `+0x2b22` (pm94b).
- **`0x6ddbb0` = static town data `+0x20` = the "Anfahrt" (harbor
  approach) coordinates** — p3-lib `TOWN_DATA_ADDRESS 0x6ddb90`, stride
  0x34 (`get_anfahrt_x/y_pos`). Retro-names pm94's "per-town coordinate
  table"; the freeze-rate latitude read is off the approach point.
  `0x6de4b8` (`GAME_WORLD+0x18`) is the town-id → static-row remap
  used everywhere alongside it.
- **`GAME_WORLD+0xe8`** hosts a sub-object with 8 {merchant, per-town
  byte table} slots at its `+0xa00/+0xa08` (`presence_mark@0x535400` clears
  `table[town]` and reruns the quirk-#65 `presence_decay_town@0x535630` pass) — the
  produce side of the pm82 inter-town matrix family.
- **`town+0x81c` / `+0x81e` / `+0x820`** = per-town ship list (unknown
  split — harbor vs moored?), moored-ship list, convoy list heads.

## Deferred (surface-only or unread)

In-port AI/autotrade think `ship_autotrade_step@0x518860`/`ship_ai_think@0x518b80`/`ship_ai_depart_veto@0x519eb0`;
convoy disband/dock band `convoy_disband@0x50a580`/
`pirate_engage@0x50bc40`/`pirate_cruise@0x505c90`/`convoy_free@0x50a3d0`/`convoy_release_member@0x509f80`; docking
finish `ship_finish_dock@0x519c90`; ship-loss composer `ship_report_loss@0x519d90`; battle checks
`pirate_scan_target@0x50d9e0`/`pirate_decide_attack@0x515360`/`convoy_follow_step@0x50b030`/`convoy_check_ambush@0x50ba80`; trade-route
exec band `convoy_route_continue@0x503230`/`battle_mgr_find_town_battle@0x6130b0`/`battle_town_start@0x5fbfe0`/`battle_town_add_convoy@0x60234c`/
`battle_mgr_new_town_battle@0x611d80`; the fleet-slot internals (`ship_set_pirate_fleet@0x51a4c0`/`pirate_fleet_destroy@0x513ec0`/
`pirate_fleet_remove_ship@0x515f00`); the op/message builder `event_window_queue@0x548ca0` (869B — five
distinct opcodes seen: 0, 3, 8, 0x16, 0x22); nav helpers `nav_detour_storm@0x447580`/
`nav_pos_to_town@0x446d50`/`ship_route_eta@0x5169c0`/`ship_aim@0x517410`; entity link step
`ships_order_splice@0x50ce50`'s tail `ships_order_resort@0x50d0c0` is now read (x-order bubble sort).

## Port plan sketch

The SHIPS model was the **best-specified missing runtime data model**, and
`src/ships.{c,h}` now realizes it (host-tested): the container (free lists,
list heads, storm registry, counters), entity alloc/free, the x-order list,
the byte-exact speed, the storm system, the movement step (pm95b), and the
**cargo/load slice** (pm98), and now the **convoy at-sea step** (pm119 —
`convoy_move_step` + all its callees, the dedicated section above). What's still
spec-only in this doc: the per-tick state-machine WALK itself (the three ship
list loops + the five fleet-slot daily pump — this module's primitives are what
it composes) and the **convoy PUMP** (the status switch that CALLS
`convoy_move_step`, `convoy_resync`, etc.), plus the in-port AI/autotrade band.
The convoy pump WALK and the AI band still lean on the merchant/town arrays +
op-queue — the same standing data-model blocker the trade transaction routes
around with minimal views + seams. The convoy at-sea step routes around it the
same way (NULL-able seams over the unmodeled side pools + town flags).

> 📍 r2 byte-checks this session: `ecx` receivers at `0x50676c`
> (slot object → pirate_fleet_daily@0x514000), `0x50688d`/`0x5068bb`/`0x506f59`/
> `0x507321`/`0x50798b` (`0x6de588` = GAME_WORLD+0xe8 → presence_mark@0x535400),
> `0x506a79` (town record → shipyard_enqueue_ship@0x52ac80), `0x506b2d`/`0x506cfe`
> (`[0x6cbdd8]` → view methods), `0x5079e1` (`edi` = SHIPS →
> ships_storm_tick@0x5053c0), tick test `test byte [esp+0x28], 7` at `0x5079da`.
> Quirks: #77 (storm mechanics), #78 (at-sea wear), #72 (entity array),
> #75/#76 (spawners/RNG), #70 (frozen ports), #65 (GAME_WORLD+0xe8
> consumer), #61 (merchant accessor).

## Agent-probe observations, wave 4 (2026-11-14: rd-convoy, rd-repair, rd-weapons-trader)

- **Convoy lead requirements** (`ship_is_ready` 0x519c40, from `convoy_form` 0x509b90): crew `+0x40` ≥ 20; hp ≥ half
  of hpmax when not yet in a convoy; **weapon strength `+0x120` ≥ 67**; a captain (`+0x42` < the person count
  `u16 0x6dd892`); `+0x15c == 0`. The guide's "weapon strength ≥ 10" is the display scale, not the field. Refusal:
  "Convoy cannot be formed / You have not chosen a suitable convoy leader."
- **Weapon strength** `+0x120` = Σ over the 24 mount bytes `+0x13c` (value < 6 = a weapon type; 6 = second half of a
  heavy mount; 7 = no mount; 0xff = empty mount) of the u8 table 0x672cc8 = {9, 10, 22, 24, 30, 18} (small catapult,
  small ballista, large catapult, large ballista, bombard, cannon). A new game's crayer: 4 small catapults (36).
- **Convoy record, observed** (convoy 1, formed in Torun, joined in Lübeck, sailed to Rostock): owner 36, type mask 1,
  capacity = Σ members (36000 → 66000), member head `+0xa` (the joiner goes to the HEAD; leader stays in `+0x10`),
  speed `+0xc` = the slowest member (173 → 158), status `+0x12` 0 in port / 2 sailing, flags `+0x14` = 3, towns
  `+0x1c/+0x1e/+0x1f`. A player convoy is not dissolved on docking. Active list head SHIPS+0xec, free head +0xe4.
- **Top-bar counters** SHIPS+0x100 / +0x102 / +0x104 / +0x106 = ships in port / at sea / convoys in port / at sea;
  convoy members are not counted as ships.
- **Improve** (shipyard; `sub_504AC0` case 2 gates `+0xf` level < 2, status ≤ 1, `+0x136` bit0 clear): per level
  capacity ×0.8 and hpmax ×1.2 at the ORDER; status := 7 (in the yard for an upgrade, `sub_508660`), the yard repairs
  the hp gap (~1,400 hp/day in Lübeck; town +0x814 accumulates restored hp), status back to 0 when hp = hpmax.
  Level 1 opens the 4 small mounts (`+0x13c..` 07 → ff), level 2 the 2 big ones. The town pays the materials from
  its stock (timber 2,000 / iron goods 200 / pitch 200 units per unit of need). Yard repair/upgrade list head:
  town +0x81e (ships linked through ship +6). Repair (`case 1`) needs hp < hpmax.
- **Names:** `+0x15e` u16 = index into the ship-name pool 0x6ddaa0 (a rename registers the string: 0x53cce0 →
  0x512d40); `+0x160` char[16] = the name.
- **Cutlasses** `+0x154` u16; each adds 10 to the hold penalty `+0x11c` (a light weapon 1000). Hand weapons
  (sword / bow / crossbow / carbine) are cargo wares 20–23, 10 units each.

## Convoy trading observed (probe wave 5, 2026-11-14: rd-convoy-trade)

The convoy trade op `0x539300` (opcodes 0x1a buy / 0x19 sell) reached for the first time, from `save:d3f695679db1`
(lead crayer 109, member snaikka 126; member list head `cv+0xa` = 126):
- the window's "Convoy" column = the SUM over members; the header = convoy load / capacity (`cv+4`, 66000 = 330 barrels,
  weapon weight included) labelled with the lead's name;
- a buy fills members in **member-list order, not the lead first** (here the snaikka, then the crayer): each gets
  min(its free space, what is left), rounded down to whole barrels / loads (table `0x672c14[good]`); Max is clamped to
  the convoy's total free space;
- a sell drains in the same order (list head first);
- selecting one member alone (the "Ship overview" arrow) trades through the single-ship op on that ship (op 2), not 0x539300.

## A hired pirate (probe wave 5, 2026-11-14: rd-hire-pirate)

From `save:8ef081239342`, the Lübeck tavern pirate ("10 henchmen … demands 50% of the loot", no fee) given the snaikka
(ship 126) "before Luebeck":
- the ship leaves the player: owner +0x00 36 → 0xff, out of the player's list (+4 link 0xffff, SHIPS+0x100 drops);
  captain +0x42 = the pirate's person (29; the person's +0xf owner byte = the player; the tavern list town+0x82e
  empties); crew + the henchmen;
- status 2 → **0x12** in a fresh owner-0xff convoy it leads (convoy +0x12 = 0x12, +0x14 = 2); a new convoy each sortie;
- between sorties it parks off-map at x/y 0x7fff (the hideout, convoy 0xffff) and comes back REFITTED: level +0xf
  0 → 2, hpmax ×1.4 and full repair, capacity 30,000 → 18,000, ballistas / catapults in the mounts (`ship_wstr` 84),
  cutlasses +0x154;
- booty letters ("Your share of the goods and gold amounts to N") credit the money at once: 5,603 (27 Aug), 2,346
  (8 Sep). The sea map does not draw the hired ship.
- **The AI-player singleton 0x6e55d0 gets no unit for it**: an object (battle_mgr_new_battle@0x611cd0, 0x1e98 bytes, vtable 0x67ad44)
  lives there only for the ~5 ticks of a sea battle (seen: world pirate ship 96 vs merchant 30's ship 103) — so an
  in-game save carries no quirk-#93 unit; that still needs a mission / scenario start.

## A sea battle (probe wave 5, 2026-11-14: rd-sea-battle)

From `save:d3f695679db1` the convoy hunted the pirate crayer "Stoneheart" (Habakuk Beneke; ship 96, owner 0xff,
status 0x12, wstr 108) around its hideout at world (1079,701) east of Aalborg, by parking on its path and right-
clicking it (lead `+0x3a` = 96; the chase drops at ~112 units — the convoy is slower). The battle started at ~18 units:
**convoy + lead status 0x14** ("Your convoy "Taggart" is attacking the crayer "Stoneheart" of the pirate Habakuk
Beneke."; the "Steer manually" popup auto-closes after ~492 ticks → auto-resolve). Guns (hp 77,299 → 71,522 vs
106,351 → 104,211), boarding (crews 19 vs 20 → 11 vs 16), the crayer CAPTURED (owner → 0xff, into pirate convoy 8,
crew split 7 / 7), our convoy dissolved, the snaikka fled (status 0xf). Letter: "Your attack was a total failure!"
(seekuh 98 % fled, Taggart 91 % captured, Stoneheart 97 %). No money moves. The pirate stays 0x12 throughout;
GAME_WORLD+0x8a/+0x8b ("battle pending") did not change.

**Why pirates never attacked the player on their own:** the attack decision `0x515360` refuses a human target unless
`u8([0x6cc3e8]+0x13) + merchant[+0x39c + merchant[+0x19]] >= 2` (a difficulty-style byte + the player's rank in the
home town, read from the decompile — both 0 here); it also wants the target sailing (0xf/0x10) with cargo, the pirate
≥ 2000 free hold, the target not faster, `7·(crew + max(crew, wstr))` target ≤ 10·(the same) pirate, and no safe zone
(`0x50e340`). Ship names: a string at ship +0x160. Pirates: owner 0xff + status 0x12 (owner-0xff status 0x15 = storms).

**Measured on a route (rd-production-chain, 2026-11-16; Patrician = rank 5 passes the gate):** summed over a convoy,
S = Σcrew + Σmax(crew, wstr); attacked iff 7·S ≤ 10·P and the target carries cargo — **empty ships are never
attacked**. A lone armed crayer was attacked on 3 of 3 loaded trips (captured once); a cog lead at 33 crew dropped to 17
in an attack by 2 pirate crayers, below the convoy-lead minimum 20, and the route stopped; cog 45 crew + 4 large
ballistas (strength 96) + a crayer (28 crew, strength 114) survived and kept sailing. Mounts: a cog takes 4 large
ballistas, a crayer 4 large ballistas + 2 small catapults.

## The autotrade executor `ship_autotrade_step@0x518860` — PORTED (2026-11-14: `ship_autotrade_step`, src/ships.c)

thiscall (ship, u16 id — the walk's cursor). Presence clear (0x535400); dead stops (town ≥ count) unlinked — the ship
takes the stop's next (0xffff for a one-stop ring), every rider follows (0x509030 = `ships_route_rename`), the record
is freed (0x4d4e80); no live stop → route off (flags136 &= 0xfc, dirty |= 0x800, notice 0 via 0x548ca0(owner, 0, 0,
town, code, id)). A stop in another town → status 2 / dest. Here: the stop's repair flag (+3 bit0) sends the ship to a
yard town (+0x76c & 0x40) under 90 % (0x52acd0, early return), else a yard-less town consumes it (byte − 1); trade
(0x5308a0 office + 0x4d5200), status 1, counter 0x40 (idle-age high byte ≥ 2) or += 0x500 − idle_age, that byte ≥ 1;
unfit (`ship_can_sail`) → off with 0x23 (hp < hpmax/10) / 0x28 (crew < minimum) / 0; else the ring lap for a stop
worth it (0x4d5ab0) → 0x5172a0(dest, 0, 0, id), a full lap → off with 0x24 ("no destination specified"). The route-
stop head is `route_stop_t` {next, town, flags}. rhost: shadow 97 calls / 3 scenarios, 0 divergences; replace PASS.

## Leave / dissolve a convoy (probe wave 6, 2026-11-14: rd-convoy-leave)

- No "Leave convoy" button: with a convoy ship selected the ship menu (y 318) shows 1168 "Convoy view" and 1210
  "Disband convoy". Disband on a MEMBER asks "Should the ship X leave the convoy?", on the LEADER "Should the convoy
  X be disbanded?" (Yes 425,569 / No 526,569; dialog vtable 0x66bdd0). Both queue op **0x17 {ship}** → 0x539270:
  leader → disband 0x50a580, else release-member 0x509f80 (op 0x16 {convoy} = disband by id; 0x15 form 0x509b90;
  0x18 → 0x509d10, likely join — read from op_dispatch 0x535760, not caught in RAM).
- **Leave** (one tick after Yes): ship +0x08 → 0xffff, +0x06 → 0 (the port list), +0x37 prev town 9 → 10; pushed on
  the port-list head SHIPS+0xe8. The convoy's member head +0x0a moves to the remaining ship. **Not resynced:**
  capacity +0x04 stays the two-ship sum (66000) 300 ticks later; speed +0x0c, type mask +0x01, flags32 +0x18 unchanged.
- **Dissolve:** the record is freed — status +0x12 → 0xff, members → 0xffff, +0x08 := old free head; SHIPS+0xe4 (free
  head) := the convoy; unlinked from the MIDDLE of the active list (the predecessor's +0x08 re-pointed; head +0xec
  unchanged). Leader +0x10 and capacity are left stale. The lead ship goes to the port list as on leave.
- **Re-form** pops the same record off the free list, capacity fresh (36000 = the lead alone), pushed at the active
  head (+0xec); the join restores 66000 and the member order 126 → 109.

## A repair after damage (probe wave 6, 2026-11-14: rd-repair-damage)

The snaikka damaged in rd-sea-battle (hp 41183/42000; it loses ~2 hp/tick under sail), repaired in Lübeck.
- Order: `0x52acd0` (thiscall town, ship; callers 0x503230, the autotrade executor 0x518860 — the route stop's repair
  bit — and op_dispatch 0x535760). **Charges up front**: money −= cost, merchant +0x4ac (repair expenses) += cost,
  `0x4f9120(merchant, town, hp gap)` (merchant +0x18c float 0.4022 → 0.4195), status := 4, ship +0x138 := 0. An
  undamaged ship or too little money → a refusal notice via 0x4d6530, status stays 0.
- Cost `0x52a9e0`: `((16·capacity·dmg·rate / (2000·hpmax)) >> 4) + 1`, dmg = max(hpmax − hp, hpmax/100), rate from
  the town float +0x818 (< 3 → 330, 3..12 → 315, < 13 → 300, else 285 / 270; bounds from a garbled x87 decompile):
  Lübeck 2.28 → 330, capacity 30000, dmg 969 → 115 = the dialog. Days `0x52aad0`: ceil(dmg / (100·w)), w = u16
  town +0x854 (16 in Lübeck, min 6). The quote routine `0x52b670` also prices Improve (0 levels → no materials).
- The yard: the list head town +0x81e (ships linked through +0x06), status 4 → 6 on insertion (Improve uses 7). The
  daily yard work `0x508aa0` (from `0x50e570` at `tick%256 == 8·town + 7`) adds 100·w hp per listed ship (1,600/day in
  Lübeck) and the restored hp to town +0x814; a full ship leaves the list, status 5 → 0, notice 10 (7 = upgrade).
  The "1 day" repair ended on the first yard tick, 43 ticks after the order. **No materials** are taken (the 102
  units of good 15 `0x50e570` takes daily are production, repair or not).

## A convoy on an automatic route (probe wave 7, 2026-11-14: rd-route-convoy)

From `save:d3f695679db1` (the docked convoy in Rostock): select the convoy (its sprite), **Auto trade (1250,318) works
for a convoy** (captain on the lead). Two stops Rostock ↔ Lübeck (salt one way, timber back — neither market had
beer), "active" ticked, two full laps under F12.
- **The route lives on the LEAD ship**, as for a single ship: `+0x136` bit0 (0 → 1 on "active"; the member's stays 0)
  and the stop head `+0x132` (0xffff → 0 on the first town; the member's stays 0xffff). Stop records in `0x6dd72c`
  (stride 220 for the convoy path read by `0x503230`: `ship[conv+0x10]+0x132`); the pool count `0x6dd72a` went 0 → 150
  when the first stop was made. The stop head advances at each stop's trade tick (0 → 1 at Rostock, 1 → 0 at Lübeck).
- Convoy status per stop: 3 (docking) → 1 (trade tick; 0 never lasts a whole tick) → 2 (undocking) → 15 (at sea, town
  0xff) → 3; all members carry the same status.
- **The convoy trades as one, member-list head first:** every buy went into the snaikka (`cv_head`), the lead's
  cargo stayed 0 (the amounts never exceeded the head's room: the spill into the next member is untested). A price
  limit stopped the Lübeck salt sale at 6 of 10 barrels.
- The convoy route panel sits ~8 px lower than the single ship's (header y 451, stops 471 / 491); the editor rows ~7
  px higher. `save:1f85c53f57c9`. Execution of `0x503230` inferred from the statuses: check with the corpus coverage.

## A manual sea battle (probe wave 7, 2026-11-14: rd-battle-manual)

From `save:d3f695679db1`, unstrengthened: the convoy (Taggart crayer + seekuh snaikka) met Beneke's "Stoneheart" (ship
96) between Malmö and Aalborg (the pirate leaves its hideout ~(1080,713) — x/y 0x7fff while hidden — and runs south,
then north-west; meeting it head-on works, chasing does not). At 19.8 units the "Sea battle" popup: "Steer manually"
(477,593) / X (625,593).
- **In the manual battle view `speed_mode` (0x6dfc1c) = 2** for the whole battle (0 = normal, 1 = F12); `0x541180` and
  op 0x94 in `0x535760` call `0x612d20` when it is 2, else `0x612c90`. `view_town` → 0xff; convoy + ships status 0x14.
  **The 0x6e55d0 battle object (vtable 0x67ad44) lives through the whole manual battle** (~9,400 frames; ~5 ticks
  under auto-resolve), 0 again after. The game clock nearly stops (`tick` +38 over the battle).
- Hull `ship+0x18` (s32) and crew `ship+0x40` (u16) update live; the label shows crew · hp % · reload. Battle
  position / heading are not in the ship record (sprite objects, vtable 0x675948 — unmapped).
- Buttons, top row y 285: Select all 1042 · Capture 1085 (Ins) · Plunder 1130 (Del) · Flee 1165 (Home) · White flag
  1210 · Options 1245. Space / keypad-0 fired nothing visible (the pirate's hp never moved: the firing control is not
  understood yet).
- Outcome: Taggart boarded and lost ("Your ship "Taggart" lost the boarding fight …"; crew 15 → 2) → owner 0xff, into
  pirate convoy 16, status 0x12; seekuh fled ("Using the wind conditions in the best possible way, you brought
  yourself to safety."), alone, status 0xf; the convoy record freed. **No letter** under manual steering (only the
  two popups), unlike auto-resolve's "Your attack was a total failure!". `save:1b9ce04cdfb3`.

## A sea battle won (probe wave 8, 2026-11-14: rd-battle-won)

From the Reorganisation mission (`save:d5ccb360e8f2`, "reorg"): five crayers (weapon strength 432, crew 155, 30
cutlasses) parked on Beneke's route west of Aalborg (waiting works, chasing does not), attacked, steered manually.
- **Firing is automatic:** select ships (Select all 1042,285), right-click an enemy — they manoeuvre and fire when in
  range. Space every 20 ticks for 400 ticks left the enemy's hp identical to no input from the same checkpoint.
- **Capture:** select one ship, Capture (1085,285; a red dot; the mode STAYS on for that ship), right-click the enemy:
  it sails alongside, keeps firing, boards by itself once the enemy crew is low (5 left vs 18 + 30 cutlasses). Ins
  toggles it off; a forgotten mode lost a weak ship to a second boarding in a discarded branch.
- **The battle object** `u32(0x6e55d0)`: +4 → participant pointers (each +4 = ship id; ours first), `u16(+0x658)` our
  count, `u16(+0x65a)` theirs (capture: 5 → 6, 2 → 1). The prize: owner 0xff → the player, joins our convoy (`ship+8`),
  status 0x14 → 0xf at the end, crew split (the boarder 18 → 8, the prize 10), weapon strength 196 → 50, no captain.
  The fled pirate → 0x12. Weapons wear (a load 70 → 39). Once every enemy fled, the white flag becomes Quit (1210,285).
- No money, rank, reputation or letter: only the popups ("Boarding battle / The crew of the "Maria Magdalena" has
  captured the cog "Neptunius" of the pirate Hagen Beneke."). `save:c88972fbeaf5`.

## A public convoy (probe wave 9, 2026-11-14: rd-public-convoy)

From the Reorganisation fleet (`save:c88972fbeaf5`, already a guild member). Create convoy (1168,318) with a ready lone
ship: "Form private convoy" (322,513) / "Form public convoy" (322,529), OK (500,581); public → "choose town" (alphabetical,
x 860, Aalborg y 329, 17 px rows) → "The public convoy Maria Magdalena will be leaving in 5 days with the destination
Rostock."
- `convoy_form` 0x509b90 → `convoy_init` 0x501680 with flags **3 for private** (or a destination = the current town),
  **0 for public**: convoy +0x14 = 3 private / 0 public (the AI public convoys in the array: 0). Destination: convoy
  +0x1f and the lead +0x38. Departure countdown: lead +0x138 = convoy +0x16 = days << 8 (public; 0 = sail now for a
  private one); status 1 while waiting (0 for a private convoy in port), 2 departing.
- The guild's Convoys page ("public convoys", guild menu 1150,472) lists ~15 AI public convoys Hanse-wide ("Convoy NAME
  / FROM -> TO / Sail: D. Mon YYYY" or "at sea"; ships / health % / crew) and ours after forming.
- No AI ship joined during the 5-day wait or the trip; +0x20 (the arrival payment) stayed 0; +0x24..+0x37 stayed 0xff
  (perhaps the joiners' record — unvalidated). The readiness check 0x519c40 also wants ship +0x15c == 0.
  `save:a1f5b1593167` (money ~27k, a day before a ~60k weekly bill: a dead end for chaining).

## A public convoy joined, the arrival payment; storms measured (probe wave 15, 2026-11-16)

From the free game's Councillor save (`save:e921011bae07`).

**rd-convoy-joiner** (`save:16907e73840c`):
- **The AI join** `0x519eb0`: in the port walk, for an AI-owned ship whose think (`0x518b80`) decided to depart. It
  joins the FIRST open convoy in the active list that is still waiting (flags bit1 clear, status 1) with town
  `cv+0x1c` == the ship's town and destination `cv+0x1f` == the ship's destination: the ship goes to the member HEAD
  (`cv+0xa`), ship `+8` = convoy, status 1, `cv+0x18 |= 0x4002` (seen: head 0x6d → 0x40, flags32 0 → 0x4002). No
  match → it forms its own public convoy (≤ 10 waiting) or sails alone. Escort strength and the owner play no part;
  the only gate is an AI departure from the same town to the same destination within the wait (Lübeck: ~1 per 5–7
  days; Hanse-wide ~2.5 / day) — why rd-public-convoy got none. Found by look-ahead (F12 + a convoy dump, reload,
  form two days earlier): Icarus (ship 64, merchant 16) joined Victoria Lübeck → Visby on 11 Jan 1346.
- **The payment** (`0x50a580` above; a public convoy has flags 0, so it always disbands on docking): AI ships keep
  `+0x114` = 0, so an AI joiner pays the minimum (d 4: **+10**, letter "Convoy": "…You have received a bonus of 10 for
  the safe escort."). Our cog in the AI convoy Ruth (d 8, cargo value 28,387) was charged **210** ("The sum of 210 was
  transferred to the convoy leader for it's participation in this convoy."). The escort owner per foreign ship
  (`0x4f9050`): merchant `+0x22` += 20, `+0x20` += 1, and the per-town float `+0x120 + 12·town` += 0.1 in EVERY town
  (an unfinished leg: −30 / −0.2). Merchant `+0x4c8` = escort income (0 → 10). `+0x4bc` read 0 after the charge
  (a weekly reset? unconfirmed).
- **Convoy `+0x20..+0x38` is the mission block, not joiners:** `+0x20` money carried (op 0x1e `0x539b50` takes it
  from the owner; the derelict spawn `0x5029f0` sets the AI owner's gold / 4 clamped 10k..100k; paid to the owner on
  docking, refunded by the move op `0x537670` when `+0x38` < 3); `+0x24..+0x33` four (x, y) u16 waypoints and
  `+0x34..+0x37` a byte each (op 0x1f `0x539c60`); `+0x38` op 0x1e's word ((rand & 0x1f) + 0x14, the AI patrol). Seen
  live: AI convoy 18 (merchant 22, status 0x13) carrying 100,000 with its waypoints set.
- UI: Create convoy lists "Join convoy NAME; DD.MM.YYYY TOWN" for AI public convoys waiting in town; a joiner needs
  no captain or weapons. Two large ballistas (1,316 each) took a crayer's weapon strength 36 → 84.

**rd-storm** (`save:a567b3aee788`) — the storm tick above, measured live:
- Registry at `0x6dd7c0` (SHIPS+0x20), 16 × 12 bytes: entity id u16 (0xffff free), life u16 (ticks), x / y s16 (the
  ships' world coordinates; equal to the entity's +0x1e / +0x22), type u16 (0 late summer, 1 early summer, 2 winter),
  +0xa the fade. A freed slot keeps its x / y / type, life < 8. Slot 0 in January: a type-2 storm at (575,244), 992
  ticks left; reused on 8 Jan at (573,414), 3,609 ticks.
- Winter (type 2): every tick ≡ 0 mod 8 inside dist² < 784, −`hpmax >> 5` (1,312 on a 42,000-HP snaikka) + the wear;
  straight through the centre 6 hits in 46 ticks (38,173 → 30,279); 24 units off centre 3 hits; no stall (~1.2
  units / tick throughout).
- **A lone player ship sinks:** parked in the core, HP fell 1,313 per storm tick to −1,256 (no clamp), then status
  0x11, HP 0; banner "Your ship snaikka 2 has sunk.", letter "Sank": "What a tragic lost: The snaikka snaikka 2 sank in
  the floods today, taking 6 sailors with it." (Convoy members' clamp not measured.)
- **Avoidance needs a captain:** without one the ship holds its straight line through the core; with one, entering
  the ±36 box grew the route 4 → 9 points, latch `+0x2` = 3, a detour north at dist² 1,220–1,600, no storm damage;
  the latch returns to 0 once past. No message or letter for damage or avoidance.
- On screen a storm is a white cloud / whitecap sprite on the sea map, drawn only near an own ship; the minimap
  showed nothing (game-guide's "blinking black diamond" was not seen).

## A Mediterranean expedition (probe wave 15, 2026-11-16: rd-expedition)

`save:9e4718521994`. A one-ship private convoy (crayer Victoria: crew 28, weapon strength 100 after 2 large catapults +
2 small ballistas, captain Lars Küchmeister from Torun) sent out 6 Jan 1346: 1st Pisa, 2nd the Spanish coast, 3rd the
eastern Mediterranean coast, order Explore, 5,000 gold; back 4 Apr, docked in Torun 14 Apr (37 % hull; a pirate attack
on the way home, auto battle survived).
- **"let's go"** queues op **0x1e** (`0x539b50`: the gold from the merchant's money onto convoy `+0x20`, the destination
  slots cleared, the lead sent to the exit point (118,1600)) and one op **0x1f** (`0x539c60`) per destination:
  `+0x24 + 4i` = x | y << 16 (0xffffffff unused), `+0x34 + i` buy toggles (read 0x030303), `+0x38` the order word
  (0 with Explore; 0xffff after the return).
- **Departure** `0x5029f0` (the port's `convoy_expedition_depart`; once misread as a "derelict spawn") at the exit
  rect: status 0x13, members at (30000,30000), off the sea lists, a **type-18 scheduler record** (+8 convoy, +12
  departure tick, +0 due tick, ~75 days on; handler `0x4e6a54`). Return: the convoy reappears at (118,1600), status
  0xf, and sails home.
- **The Mediterranean town table** `0x6defb0`, stride 44: +0 / +1 goods offered, +2 / +3 wanted, +4 chart slot, +6
  discoverer merchant (0xff unknown), +8 discovery tick, +0xc / +0x10 stock of the two offered goods. Before: Pisa
  (record 4) found by merchant 10; after: Santander (1) and Izmir (9) name the player (36). Known-town mask merchant
  `+0x4d8 + 0x60` (0x212), the chart-reveal bits the 24 dwords before it.
- **Reputation per discovery** (`0x4f8bd0`): + 0.5 × f32 merchant `+0x464` to all 40 social floats `+0x11c + 12t`
  (read 1.0 after two), merchant `+0x14` += 384. Popup "New transhipment area" for every discoverer, including AI
  merchants ("The experienced Councillor Georg Stromberg from Luebeck has found new trading possibilities in the
  Mediterranean area.").
- **The letter** (F7 → Trade information 1140,318 → "Expedition"): "The convoy led by the Victoria has successfully
  returned from an expedition / You owe to the trained eyes of your lookout and to your captain's nose that two new,
  profitable trading possibilities, namely Santander and Izmir, could be discovered. / In Pisa the following transaction
  was made: 5 skins sold at 1014 (total: 5068) · 20 honey sold at 164 (total: 3286) · 53 cloth bought at 210 (total:
  11134) · 12 pottery bought at 172 (total: 2059) / Contracts: No new contracts have been signed. / You have given your
  captain Lars Küchmeister 5000 to take with him on his voyage. He returns with 161."
- Open: `rep_home` fell 46.8 → 30.0 between 6 Feb and 4 Apr (the fleet sat idle with mutinies; untraced).
  (rd-mayor measured the same fall with the fleet trading: social and favour decay ×0.99 / day with nothing feeding
  them — economy-records.md "The mayor election".)

### Trade and Contracts expeditions, the settlement read (probe wave 16, 2026-11-16: rd-expedition-trade)

`save:81decd5b3fb9`. A cog lead (4 large ballistas, strength 96, 25 crew, captain hired in Edinburgh) with beer / honey
/ iron goods / pitch: **Trade** to Pisa, Palermo, Nizza, Neapolis with 100,000 gold (10 Feb → 24 Apr), then
**Contracts** to Pisa + Nizza with 20,000 (29 Apr → 26 May).
- **Convoy mission block** (op 0x1e `0x539b50` {+4 gold, +8 convoy, +10 order}: the gold clamped to the money; op 0x1f
  `0x539c60` {+4 convoy, +6 slot, +8 x, +10 y, +12 flags} per destination): `+0x20` gold, `+0x24 + 4i` destinations,
  `+0x34 + i` buy flags (bit 0 the first offered good, bit 1 the second), **`+0x38` order: 0 Explore, 1 Trade,
  2 Contracts** (0xffff after the return).
- **Handler `0x4e6a54`** per destination: `0x52be90` matches it to a table record — a discovered town needs the exact
  chart coordinates (`0x673858[slot]`), an undiscovered one the grid point (list `[0x6df2e0]`, 339 points) within 5
  units (7 with Explore); `0x4f9400` sets the known bit (and the guild-shared mask `0x6df2d8` when merchant +0x468 ≠ 0
  — why a guild member sees towns others found), `0x52d0b0` discovers (only with a captain on the lead), `0x52bfe0`
  trades.
- **Selling `0x52d4f0`:** every member with hull > 0 sells all its cargo of the town's two wanted goods: n = min(cargo,
  cap − filled) (filled = record +0x14 + 4i; cap `0x673984[kind]` = 100,000 / 200,000), unit price = base ×
  (H − (H − L)·(filled + n/2)/cap), base = f32 `0x673a18[good]` per unit; H / L = 1.6 / 1.3 with Trade, 1.5 / 1.2
  otherwise, 2.0 / 1.5 for kind 2. Proceeds → convoy +0x20 and merchant **+0x4b0**.
- **Buying `0x52d6b0`:** the free hold in whole barrels — pass 0 the first offered good (half the hold when both buy
  bits are set, all of it with bit 0 alone), pass 1 the second, pass 2 the first again; each capped by the town stock
  (+0xc + 4k) and scaled by gold / cost when short (the 20k Contracts trip bought only 91 + 3); unit price = base ×
  (H − (H − L)·(stock − n/2)/cap2), cap2 `0x673990[kind]`, H / L = 1.2 / 0.9 with Trade, 1.3 / 1.0 otherwise. Paid from
  +0x20, merchant **+0x4b4**, spread over the members from the list head. Every letter total matched to the gold.
- **Contracts `0x52c6c0`:** only with order 2, record kind < 2, and no earlier trade at that stop — in effect one per
  expedition, at the first stop. A std::list node on record +0x24 (+0x1c counts): merchant u16, slot, kind (1 = they
  buy our wanted good, 0 = we buy theirs), quantity u32, price per barrel u32, deadline = signing + 46,080 ticks (180
  days). Price (160,000 + rand 20,000)/100,000 × base × 200 (kind 1) or (80,000 + rand 30,000)/100,000 × base × 200
  (kind 0); quantity (0.5..1.0) × Σ town population (+0x2d4) / 50 + 500. Signed: "A trader in Pisa has promised to buy
  1088 skins by 22.11.1346 at a price of 1190."
- **Timing and risk:** due tick = Σ leg distances << 7 / convoy speed (+0xc), ×1.5 with Explore (68 days here); −640
  hull per ship per day; rand(11) = 9 a storm (−20..40 % max hull, −10..20 % cogs / hulks); rand(11) = 10 pirates:
  damage = max(0, hpmax × 0.3..0.6 − (√(54,880,000 × (avg wstr − 9)/5) + 2800)) — (avg − 9) is UNSIGNED: below 9 it
  wraps to full protection (a quirk candidate, not yet seen live); then on rand(11) = 10, or 6..9 with avg wstr < 12,
  and > 5,000 gold aboard, the captain loses (20..49)·√gold. Hull 0 → sunk (status 0x11, a type-52 message). The letter
  = chronicle entry 99 (`0x4d6530`).
- **The return:** money += the rest of +0x20 on the return tick itself (+75,351 = 100,000 + 52,288 sold − 76,937
  bought), not at docking; +0x4b0 / +0x4b4 back to 0 by 1 Jun. Palermo / Nizza / Neapolis discovered: merchant
  +0x538 0 → 0x198, the guild mask 0x10 → 0x198, all 40 per-town floats +0x11c + 12t 0 → 1.5, rep_home unmoved. The
  trip LOST money (bought 55.5k in the North, sold 52.3k there; the 76.9k cargo brought 59.6k in Edinburgh).
- **The table, filled in** (13 × 44 B; +5 kind, +0x14 / +0x18 demand filled, +0x1c contract count, +0x24 contracts):
  wants / offers per record — 0 (217,40) skins+pitch / wine+pottery; 1 Santander pitch+skins / wine+pottery; 2
  (249,46) beer+skins / wine+cloth; 3 Nizza beer+skins / wine+cloth; 4 Pisa skins+honey / cloth+pottery; 5 (301,36)
  pitch+honey / cloth+pottery; 6 (287,47) iron goods+honey / wine+pottery; 7 Palermo iron goods+pitch / wine+pottery;
  8 Neapolis pitch+iron goods / spices+pottery; 9 Izmir pitch+iron goods / spices+pottery; 10 (394,74) and 11 (261,64)
  pitch+iron goods / spices+cloth; 12 unused.

## A Mediterranean contract delivered, expired, re-signed (probe wave 17, 2026-11-16: rd-med-contract)

From rd-expedition-trade's save (`save:81decd5b3fb9`, 1 Jun 1346: a signed Pisa contract, 1,088 skins at 1,190 by
22 Nov 1346) → `save:a4fb7eb64430` (2 Dec 1346).
- **The contract node** (Med record 4 = Pisa, `0x6defb0 + 4·44`: +0x24 a std::list head, +0x28 its size, +0x1c a
  count): node +8 u16 merchant, +10 slot, +11 kind (1 = the town buys), +12 qty left (loads), +16 price per load,
  +20 deadline tick.
- **Fulfil** `0x52c6c0` (from `0x52bfe0`, per destination of `0x4e6a54`: first a7 = 1 fulfil, then a7 = 0 sign) runs
  for ANY order: the node with merchant == the convoy owner and kind 1; per member with hp > 0, min(its cargo of the
  good, 200 · qty left); pay = units / 200 · price into the purse (convoy +0x20) and merchant `+0x4b0` (`exp_sold`);
  qty decreases; at 0 the node is freed. **No deadline check here.** Trip 1: 619 × 1,190 = 736,610 = exp_sold; the
  purse then bought cloth + pottery (the buy flags were on); money +592,778 on the return tick. No reputation /
  reliability change.
- **Expiry** `0x52d7d0` (the daily Med record tick, `worldtick_advance 0x530e80` case 4 at tick % 256 == 8·rec + 4):
  refills the offered stock (+0xc / +0x10, by 200 · 25 · int(√population / 30|40|50 by kind), capped at
  `0x673990[kind]`), lowers the demand filled (+0x14 / +0x18) by the same, and erases every node with deadline < now
  or qty == 0. Measured: the node went at the first tick-36 slot after 22 Nov (predicted tick 125853732). **Silent: no
  letter, no money or reputation change** (a town-hall contract costs −66 reliability). Trip 2's 528 skins, arriving
  after the expiry, sold at the market (`0x52d4f0`, Contracts factors 1.5 / 1.2; each member priced from the same
  "filled" level within one visit: 410 → ≈931.5, 118 → ≈990.8 per load, 498,845 in the letter).
- **Signing** (order 2, record kind < 2, no node of this merchant in the town, the first-stop flag): a kind-0 node
  (the town SELLS: 1,230 cloth at 175 by 31 May 1347), deadline = the return tick + 46,080.
- Market fact: 1,088 loads of skins ≈ 2.5 × the whole Hanse's stock (~400, +~10 / town / day) — a big contract is a
  months-long gathering job. Expedition wear: 640 hp / day / ship away; a pirate attack "unsuccessful" still cost the
  cog 126,000 → 82,000.

## Outfitting observed (probe wave 11, 2026-11-14: rd-outfitting)

The ship outfitting transfer (op 9 → `0x538210`, quirks #85 / #86, `src/outfitting.c`) reached for the first time, both
ways, from the trade window's Weapons mode (crayer "Hero in the Sun", Lübeck, Jan 1347):
- only ship weapons touch the mount bytes `+0x13c..+0x153`: an install takes the **lowest** free mount (a heavy weapon
  the pair 6/7: type + the 6 sentinel), a removal clears from the **highest** mount down; weapon strength `+0x120` and
  the hold penalty `+0x11c` (1000 light / 2000 heavy, 10 per cutlass) follow. The player never picks a mount.
- cutlasses change only the counts (ship `+0x154`, office `+0x2bc`) and the penalty; hand weapons (wares 20–23, 10 units
  a piece) are ordinary cargo on the opcode-8 path, no mounts, no penalty, no money.
- clamps: Max installs at most the free mounts (4 of 7 small catapults offered — the hold was not the limit); a move
  asks for more than the source holds → the source's count. Money never moves; weapons do not count toward office space.

## A ship sunk in a manual battle (probe wave 12, 2026-11-14: rd-sink-ship)

The Reorganisation fleet (5 crayers, weapon strength 432) sank Beneke's crayer "Haithabu" (ship 96) in the manual battle
view, then fled. A battle sinking does NOT take the sea walk's 0x11 wreck path:
- during the battle the record barely moves: hull +0x18 = 0, view flag +0x3d bit0 for a tick, crew / weapon strength
  drop; status stays 0x12 and the battle object's counts (+0x658 / +0x65a = 5 / 2) do not count the sunk ship;
- everything happens on the tick the battle object (`u32(0x6e55d0)`) is torn down: the ship goes 0x12 → **0xff**
  (freed onto the alt free list SHIPS+0xe6 — its +0x137 = 0xcd), its side record back to the pool (+0x42 := 0xffff),
  the route pointer cleared; convoy id / crew / x / y left stale; the pirate convoy re-elects (the cog, ship 98);
  `0x6e59d4` (the AI-player count) 1 → 0. No scheduler wreck / derelict task, no money, no letter — two popups only.
- pirates are hidden (x / y 0x7fff) most of the time and show only within ~45 units of the player's ships.
Next: find the teardown that frees the sunk ships (the battle object's dtor path from `0x6e55d0`).
