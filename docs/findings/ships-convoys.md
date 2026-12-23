# Ships and convoys

The SHIPS object (`g_ships`, `0x6dd7a0`): ship, convoy, person and storm records, their per-tick step, movement, shipyard, pirates and
Mediterranean expeditions. `Patrician3.exe`; from disassembly and pseudocode, with values measured in the running game.
Record layouts are in `kb/types.h` (`ships_t`, `ship_t`, `convoy_t`, `captain_t`, `storm_t`, `route_stop_t`); field names here follow it.

## The container (`ships_t`)

| offset | what |
|---|---|
| `+0x00` | persons (captains, pirates, administrators), stride 0x10, count `+0xf2`, free head `+0xe0` |
| `+0x04` | ship array, stride 0x180; holds storms too (status 0x15); count `+0xf4` |
| `+0x08` | convoy array, stride 0x3c; count `+0xf6` |
| `+0x0c` | five pirate-fleet objects (`fleet_t*`), for owner bytes past the merchants |
| `+0x20` | 16 storms, 12 bytes each |
| `+0xe0..+0xe6` | free heads: persons, ships, convoys, ships with `+0x137 != 0` (reused last) |
| `+0xe8` / `+0xea` / `+0xec` | list heads: ships in port, ships at sea, active convoys |
| `+0xf8..+0xfe` | pirate limits: convoy count for crowding, scan radius (two, squared) and x window ? |
| `+0x100..+0x106` | the local player's ships in port / at sea, convoys in port / at sea; recounted every tick (convoy members are not counted as ships) |

Ship lists (free, port, sea, convoy members, yard) all link through `ship+0x06`; any index `>= count` ends a list (usually 0xffff).
The merchant's own ship list starts at `merchant+0x0e` and links through `ship+0x04`. Ships at sea are also in a doubly-linked list
sorted by x (`+0x0a`/`+0x0c`, `ships_order_splice@0x50ce50`, `ships_order_resort@0x50d0c0`), used to find neighbours.

**Persons** (`captain_t`): `+0` next, `+2/+3` first name / surname index, `+4` birth tick, `+8` kind (`<= 0x20` captain, above pirate,
`captain_is_pirate@0x4fe150`), `+9..+0xb` skills, `+0xc` daily wage, `+0xf` owner merchant (0xff free). A town's tavern lists them from
`town+0x82e`. Hiring sets `ship+0x42` and the owner and unlinks the person (`captain_roll@0x4fdf50`, `captain_set_wage@0x4fe190`). A
captain's wage rises with experience on the weekly tick.

## Ship record (0x180 bytes)

`types.h` has every field. The points that matter:

| offset | field | note |
|---|---|---|
| `+0x00` | owner | 0xff none; `>= merchant count` pirate fleet or neutral; `0x6dfc14` holds the local player's index |
| `+0x01` | heading | 0..15, rewritten by `ship_aim@0x517410` on each new waypoint |
| `+0x02` | storm detour latch | waypoint where a detour was added; cleared once more than 72 units away |
| `+0x0e` / `+0x0f` | type, improvement level | 0 snaikka, 1 crayer, 2 cog, 3 hulk |
| `+0x10..+0x18` | capacity, max hull, hull | capacity in units (200 per barrel) |
| `+0x1c` / `+0x20` | x, y | 16.16 |
| `+0x24` | route | `{i16 points[][2], len}`, waypoint `+0x34`, `+0x36` = owned and freed with the ship |
| `+0x28..+0x30` | velocity, speed | speed doubles as animation rate |
| `+0x37..+0x39` | previous, destination, current town | current 0xff at sea |
| `+0x3a` | follow / chase target | |
| `+0x3c` | view dirty bits | `SHIP_DIRTY_*` |
| `+0x3e` | idle age (i16) | see below |
| `+0x40` / `+0x42` | crew, captain index | captain 0xffff = none |
| `+0x44` / `+0x48` | departure tick, arrival tick | under construction: order tick / price paid |
| `+0x50` | attack target | |
| `+0x54` / `+0xb4` | cargo[24], average purchase price[24] (float) | |
| `+0x114..+0x120` | cargo value, load, hold used by weapons, cutlasses and surplus crew, weapon strength | `ship_reweigh@0x5182b0` |
| `+0x12c` / `+0x130` | sum of load factors, departures | the merchant has the same at `+0x540/+0x544` |
| `+0x132` | current stop of the automatic route | index into `g_routes`, 0xffff none |
| `+0x134` | status | `ship_status_t`, below |
| `+0x136` | bit0 automatic route on | |
| `+0x138` | countdown of the current status | |
| `+0x13b` | destination chosen by AI or route | |
| `+0x13c` / `+0x154` | 24 weapon mounts, cutlasses | mounts: 0..5 weapon, 6 second half of a heavy one, 7 no mount, 0xff empty |
| `+0x156` / `+0x157` | packages, passengers | |
| `+0x158` | pirate fleet index | |
| `+0x15c` | attack mode | set by op 0x0d (`0x5386c0`): on arrival the ship or convoy fights at the town instead of docking |
| `+0x15e` / `+0x160` | name number (pool `0x6ddaa0`), shown name | rename: `op_ship_rename@0x53cce0` |

**Idle age** `+0x3e`: in port, once a day has passed since `+0x44`, it grows by 1 per tick and stops at 0x700 (high byte = idle days
0..7). At sea it falls by 1 every 32 ticks, to about -0x100. `ship_can_sail@0x519ba0` wants the high byte above 0. Crossing a 0x100
step sets `SHIP_DIRTY_AGED`.

**Weapon strength** `+0x120` = sum over mounts of the u8 table `0x672cc8` = {9, 10, 22, 24, 30, 18} (small catapult, small ballista,
large catapult, large ballista, bombard, cannon). Mount weights `k_ship_weapon_weight@0x672cb4` = {1000, 1000, 2000, 2000, 2000, 1000}
add to `+0x11c`, as do 10 units per cutlass. Hand weapons (goods 20..23, 10 units each) are ordinary cargo. Minimum crew by type:
`k_ship_min_crew@0x673660` = {5, 8, 10, 12}; further per-type tables at `0x673664` {10, 16, 30, 24} and `0x673668` {6, 6, 5, 5}.

**Speed** (`ship_speed@0x5170f0`):

```
load_factor = 4096 - 614 * load(+0x118) / capacity(+0x10)
base        = u16 table 0x67366c [type & 3]
health_f    = clamp(130 * health / max_health + 165, 204, 256)
speed       = ((base * load_factor) >> 12) * health_f >> 10
```

Travel time of a route: `ship_route_eta@0x5169c0`.

## Convoy record (0x3c bytes)

| offset | field |
|---|---|
| `+0x00` / `+0x01` | owner, OR of member types |
| `+0x02` | scheduler index of the event the convoy belongs to (`sched_at@0x4d8db0`), 0xffff none |
| `+0x04` | capacity, sum over the owner's members |
| `+0x08` / `+0x0a` / `+0x10` | next convoy, member list head, leader |
| `+0x0c` | speed = slowest member |
| `+0x12` | status (`ship_status_t`) |
| `+0x14` | flags: 2 all ships of one owner, 0x10 disband at next port, 0x40 looks for a fight. A new private convoy has 3, a public one 0 |
| `+0x16` / `+0x18` | countdown, view bits (0x100 storm hit; 0x4000 member change) |
| `+0x1c..+0x1f` | current town, previous, destination |
| `+0x20` | gold on board on an expedition, paid to the owner on docking |
| `+0x24` / `+0x34` / `+0x38` | four expedition targets (u16 x, y; 0xffff unused), a flag byte each, the order |

`convoy_resync@0x501be0` rederives a convoy from its members: speed, status from the leader (a leader in status 7, 8, 0xc, 0xd or 0xe is
dropped; 0x10 becomes 0xf), then status, towns and countdown copied to every member, capacity summed.

## The tick (`ships_tick@0x506720`)

Called every tick. In order:

1. Zero the four player counters.
2. At `(u8)tick == 0x6f`: `pirate_fleet_daily@0x514000` for each of the five fleets (dissolve a flagged fleet and its ships, else
   `ship_set_pirate_fleet@0x51a4c0`).
3. Walk the ships in port, then the ships at sea, then the convoys.
4. Every 8th tick: `ships_storm_tick@0x5053c0`.

### Ships in port

| status | what happens |
|---|---|
| 0, 0xa | Idle (0xa becomes 0). Ages. Human owner: with `+0x136` bit0, `ship_autotrade_step@0x518860`; else on a town change or once a day `presence_mark@0x535400(town, owner)` (at `g_game_world+0xe8`; recomputed by `presence_decay_town@0x535630`, quirk #65). AI owner: `ship_ai_think@0x518b80`; if it chose to leave, `ship_ai_depart_veto@0x519eb0` (join or form a public convoy) |
| 1 | Waits `+0x138` ticks, then 0 |
| 2 | Casts off, 64 ticks. If the destination is closed (`town+0x2c8 & 0x4000200`: frozen or blockaded) back to 1 with `+0x139 = 1` and a counter of 0x100. At 64: `ship_launch@0x5090e0`, onto the sea list |
| 3 | Docks, 64 ticks, then `ship_finish_dock@0x519c90` |
| 4 | To the yard: appended to `town+0x81e` (`shipyard_enqueue_ship@0x52ac80`), status 6; `+0x136` 1 becomes 2 (route suspended) |
| 5 | View releases it, then 0 |
| 8, 9 | Battle: counts 32 ticks, casts off and stops |
| 0xc | Up for auction, nothing to do |
| 0x11 | Wreck: AI and fleet ships are destroyed. A player's is kept, moved to a town's harbour (`ship_wreck_snap@0x517170`: current, else previous, else destination town), hull and crew 0 |
| other | `ships_free@0x507fb0` |

### Ships at sea

| status | what happens |
|---|---|
| 0xa, 0xb, 0x16 | Sinking: becomes 0x11, hull 0 |
| 0xf | `ship_move_step@0x516cc0`. Arrival: see "Movement". Hull gone: route freed, unlinked, 0x11, map redrawn; a player gets message 0x16 (`ship_report_loss@0x519d90` writes the letter) |
| 0x11 | Unlinked; AI and fleet ships destroyed (open ship windows drop the id), player wrecks stay |
| 0x12 | A lone cruiser: wrapped into a new convoy (`convoy_wrap@0x5062f0`); destroyed if the hull is gone |
| other | destroyed |

On arrival a ship docks (status 3, port list). With attack mode (`+0x15c`, the move step leaves status 0x14) it is wrapped into a
convoy of status 0x12 and joins the battle at that town (`battle_mgr_find_town_battle@0x6130b0`, `battle_town_add_convoy@0x60234c`) or
starts one (`battle_mgr_new_town_battle@0x611d80`, `battle_town_start@0x5fbfe0`). If the port is closed, a ship without attack mode
stays at sea (0xf, town 0xff; a human on a route gets `route_notify_blocked@0x4d5900`, AI ships `ship_flee_to_town@0x51a2c0`); in attack
mode it first runs `convoy_check_ambush@0x50ba80`.

### Convoy pump

A convoy with no members is freed (`convoy_free@0x50a3d0`); one with no leader is disbanded (`convoy_disband@0x50a580`).

| status | what happens |
|---|---|
| 0 | In port. Flag 0x10: disband. Human owner with the leader on a route: if ready and able to sail, `convoy_route_continue@0x503230`, else route off and message 0x22. AI: `ship_ai_think`, leader counter at least 0x200. If the leader has another destination: status 1, per member presence mark (human) or `ship_ai_retarget@0x519b50` / release (AI) |
| 1 | Waits for the longest member countdown, then 2 (another town) or 0 |
| 2 | Casting off. At countdown 0 `convoy_depart_gate@0x501eb0`; on success members at half speed. At 64: to sea, status 0xf, `ship_reweigh`; a one-owner AI convoy may get a patrol (`convoy_ai_patrol@0x503b50`) |
| 3 | Docking, 64 ticks; `ship_finish_dock` per member; pays `+0x20` to the owner; re-elects the leader; disbands unless all one owner without flag 0x10. A convoy with foreign ships always settles and disbands |
| 4 | To the yard: status 6, onto `town+0x820` |
| 9 | Waiting for a battle: members slow to a stop. This is what the ambush check looks for |
| 0xa | counts down, then idle |
| 0xb, 0x13 | idle (0x13 = away on an expedition) |
| 0xf, 0x16 | At sea: `convoy_move_step@0x502110`. On arrival in attack mode (0x14): ambush check, else join or start the town battle |
| 0x12 | Pirate or escort cruise, below |
| other | release all members, free |

**Departure gate** (`0x501eb0`). Refused (status 0) if the leader is not ready (`ship_is_ready@0x519c40`) or cannot sail
(`ship_can_sail@0x519ba0`). A closed destination: status 1, counter 0x100, route freed (the retry loop). Else `ship_depart_prep@0x516bc0`
for the leader; members that cannot sail are released; each departing member's cargo is added to `town[dest]+0x670[24]` and
`town[here]+0x370[24]`; members get status 2.

**AI patrol** (`0x503b50`): with no battle pending, every member at hull >= max - max/16 and load <= 5000: op 0x1e (expedition start),
then four op 0x1f with random targets (`convoy_patrol_submit@0x534f10`).

## Movement, wear, arrival

**Single ship** (`ship_move_step@0x516cc0`):

- A merchant's ship (human or AI) loses 1 hull every 4th tick (quirk #78). At 0 the caller wrecks it.
- No route: an AI ship enqueues a move to its destination or the owner's home town (`merchant+0x19`) every 64 ticks.
- Else position += velocity. A waypoint is reached only when the integer cell equals it; then the fraction is reset to 0x7fff and the
  ship is aimed at the next.
- End of route: `nav_pos_to_town@0x446d50`. A town: snap to its harbour point and dock, or status 0x14 in attack mode. Open sea: drop
  the route; a human owner gets message 8.

**Convoy** (`convoy_move_step@0x502110`):

1. If the leader's hull is gone, re-elect (`convoy_reelect_leader@0x5017f0`). Move the leader, copy the position to the members.
2. Wear: human members lose 1 hull when `tick & 3 == 0`, AI members when `tick & 0x7f` is 0x28, 0x50 or 0x78. A member at 0 leaves the
   convoy (`convoy_wreck_to_sea@0x505c30`). Every 32 ticks idle age falls.
3. Next waypoint: `convoy_resync`, `ship_aim`, `convoy_set_anim@0x50a240`. No route at all: velocity 0, the owner is told.
4. Last waypoint: a fleet or neutral convoy goes to 0x12 or on to a neighbouring town. Open sea: inside `x < 0x82, 0x578 < y < 0x708`
   with a target set, `convoy_expedition_depart@0x5029f0`; else "stranded". A town: attack mode and not frozen gives 0x14; else dock
   (3, `convoy_dock_prep@0x501e10`) if the port is open or the leader is a human not on a route; else stay at sea and notify.

The step from tick T to T+1 runs with the game tick `0x6de4b4 == T+1`.

`ship_launch@0x5090e0` stamps `+0x44`, reweighs, runs `ship_depart_prep` (park on the town's harbour point; plot a route with
`nav_find_route@0x445010` if none; arrival tick), sets 0xf and adds the ship to the x list. Cargo goes to both `town+0x370` and `+0x670`
of the destination; load statistics go to ship and merchant. Ships of non-merchants launch as 0x12.

`ships_free@0x507fb0` frees the route, returns the person record, leaves the x list, releases the route stops (`0x4d4dd0`; the stops of a
route are a ring in `g_routes` `0x6dd728`, `route_pool_t`), unlinks from the owner, the port/sea/yard list and the convoy, and pushes the
record on a free list.

## The storm tick (`ships_storm_tick@0x5053c0`)

Storms do not move (quirk #77). A storm is `{u16 ship, duration, i16 x, y, u16 type, fade}` at `0x6dd7c0`; its entity in the ship array has
status 0x15. Types: 0 summer, 1 summer and harmless (quirk #147), 2 winter. Spawning: `weather-season.md`.

- Neighbours come from the x list, a box of 36 units each way.
- A ship in the box with a captain avoids it (`storm_avoid@0x505290`): it takes the first waypoint more than 36 units from the storm,
  splices a detour (`nav_detour_storm@0x447580`) and latches `+0x02`. No detour if the destination itself is in the box.
- A ship within distance squared < 784 (28 units):

| type | hull | movement |
|---|---|---|
| 0 | -max/64 | stall attempted |
| 1 | none | stall attempted |
| 2 | -max/32 | free |

- Damage to a convoy member hits every member, each kept at 1 hull or more. Normally only the leader is in the x list, so a
  convoy is hit once per run. A lone ship is not clamped, so storms sink it.
- Stall: velocity is subtracted from the position while the integer cell stays the same, then convoy members are moved to match.
  A ship sails about 0.7 to 1.35 units a tick, so the first subtraction usually leaves the cell and nothing is held (quirk #77).
- `fade` falls by 4 a step; `duration` by 8, and below 8 the storm is removed.

Seen live: a winter storm took 1,312 hull per step from a 42,000-hull snaikka (plus wear) and sank a parked one with the letter "Sank". A
captain's detour grew the route from 4 to 9 points. There is no message for damage or avoidance.

## Convoys: forming, joining, leaving

**Who may lead** (`ship_is_ready@0x519c40`): crew >= 20; hull at least half if not yet in a convoy; weapon strength >= 67; a captain; not
in attack mode.

**Form** (`convoy_form@0x509b90`, op 0x15; record from the free list, grown 32 at a time by `convoy_alloc@0x509ae0`, set up by
`convoy_init@0x501680`): flags 3 for a private convoy or a destination equal to the current town, 0 for public. A public one waits
`days << 8` ticks in status 1 (the player's UI says 5 days). `convoy_wrap@0x5062f0` is the one-ship form used by the tick.

**Join** (`ship_ai_depart_veto@0x519eb0`, for an AI ship that wants to leave): it joins the first open convoy (flag 2 clear, status 1) with
its town and destination, at the member head. If there is none and at most 10 open convoys wait, it forms one; else it sails alone. Escort
strength and owner play no part. A joiner needs no captain or weapons. `convoy_attach_ship@0x509d10` is op 0x18.

**Leave and disband.** Op 0x17 {ship} (`op_convoy_leave@0x539270`): for the leader it disbands, for a member it releases
(`convoy_release_member@0x509f80`). Op 0x16 disbands by convoy id. After a release the convoy is not resynced (capacity, speed, type mask
stay). A freed record gets status 0xff, is unlinked from the active list and put on the free head; the next form reuses it.
Release by convoy status: 0/1/4 the ship takes that status in the port list; 2/3 a member docks (status 3), and releasing the leader
releases all; 0xf the ship goes on the sea list behind the leader; 0x12 only re-elect.

**Re-election** (`0x5017f0`): a ready member, else any member with a captain, else a new captain (`captain_alloc@0x5097c0`); the route slot
moves to it.

**Trading** (`op_convoy_trade@0x539300`, ops 0x19 sell, 0x1a buy): the whole convoy trades as one. Members are filled and drained in
member-list order (head first, not the leader), each up to its free space, in whole barrels or loads (`k_good_in_barrels@0x672c14`).
Choosing one member in the window uses the single-ship op instead.

### Settlement of a public convoy

When a convoy with foreign ships docks at its destination after a leg (`0x50a580`):

```
X      = isqrt(20 * distance(prev_town, town))        distance = mtrack_dist@0x531b70
value  = sum over one foreign merchant's ships of max(cargo_value, 100)
charge = 10 * ((X * isqrt(value) + 99) / 100)
```

The joiner pays `charge` (ledger `+0x4bc`) and gets chronicle message 50; the owner receives the sum (ledger `+0x4c8`), message 49.
The owner's reliability changes through `merchant_captain_repute@0x4f9050` (foreign ships carried: `+0x22` += 20 and `+0x20` += 1 each,
and each town's float at `+0x120 + 12t` += 0.1; an unfinished leg -30 and -0.2). AI ships keep cargo value 0 and pay the minimum (10 at
distance 4); a loaded cog paid 210 (distance 8, value 28,387).

## Pirates and battles

Pirates are owner 0xff (or a fleet) convoys in status 0x12. Every tick:

- With flag 0x40: check the marked target and engage.
- Else every 4th tick `pirate_scan_target@0x50d9e0` (keep the target while it sails within range, else search along the x list, skipping
  storms and safe zones) and `pirate_decide_attack@0x515360`.
- With no route, `pirate_cruise@0x505c90`: a worn convoy (crew under the minimum, hull under 80 %, morale low) sails to its fleet's
  hideout and is absorbed (`pirate_fleet_absorb@0x514b80`); when there are more than `ships+0xf8` convoys it picks one of the first 16
  towns with flag 0x40 (`TOWN_F_HOME_ALLOWED`); else it shadows the marked target or alternates between two anchor points (978, 791)
  and (544, 872).
- `pirate_engage@0x50bc40`: status 0x14, the target wrapped into a convoy if alone, a new battle (`battle_mgr_new_battle@0x611cd0`,
  `battle_start@0x605420`).

**When a human is attacked** (`0x515360`): difficulty byte `[0x6cc3e8]+0x13` plus the player's rank in the home town
(`merchant+0x39c+home`) must be >= 2; the target must be sailing with cargo, the pirate need >= 2000 free hold, the target must not be
faster, `7 * (crew + max(crew, weapon strength))` of the target at most 10 times the pirate's, outside the safe rectangles
(`ships_near_safe_zone@0x50e340`, tables `0x673568..0x673580`). Empty ships are never attacked. AI targets need merchant flag 4 clear.

**Ambush** (`convoy_check_ambush@0x50ba80`): on arrival, if a scheduler record of type 0x24 names this town, the status-9 convoy waiting
there starts a sea battle with the arriving one.

**The battle object** lives in the battle manager (`0x6e55d0`; vtable 0x67ad44, 0x1e98 bytes, at sea) only while the battle lasts:
about 5 ticks when auto-resolved, the whole fight under manual control. `+4` participant pointers (`+4` of each = ship id, the player's
first), `u16 +0x658` / `+0x65a` ship counts of the two sides. A manual battle nearly stops the game clock; `speed_mode` `0x6dfc1c` is 2;
ships are in status 0x14. Positions in battle are in sprite objects, not the ship records. The popup to steer closes itself after about
492 ticks.

Seen in play:

- Firing is automatic. Right-click an enemy to close; "Capture" boards once the enemy crew is low. A prize joins the convoy without a
  captain, crew split.
- A lost ship becomes owner 0xff in a pirate convoy (0x12). Auto-resolve sends a letter; a manual battle only popups. No money, rank or
  reputation changes.
- A ship sunk in a manual battle does not become a wreck: when the battle object is destroyed it goes straight to 0xff on the
  `+0xe6` free list, its captain record is returned.

**Hired pirate** (tavern): the ship leaves the player (owner 0xff, captain = the pirate), sails as 0x12 in its own new convoy, hides at
x = y = 0x7fff between sorties and returns refitted (level 2, more hull, new weapons). Booty is credited at once by letter. The sea map
does not draw it. A visible pirate leaves its hideout only now and then.

## Shipyard

**Building.** An order is a ship record at once: status 0xe, hull 0, head of the owner's list, on `town+0x81c`. Hull climbs daily by a
rate from `town+0x854`; done at full hull. Cancel (`shipyard_cancel_order@0x52b110`) refunds 90 % while the hull is 0.

**Repair** (`shipyard_repair_ship@0x52acd0`): charged at once (merchant `+0x4ac`, reliability via `merchant_book_repair@0x4f9120`), status
4, then 6 in `town+0x81e`.

```
dmg  = max(hpmax - hp, hpmax / 100)
cost = ((16 * capacity * dmg * rate / (2000 * hpmax)) >> 4) + 1     (shipyard_repair_cost@0x52a9e0)
days = ceil(dmg / (100 * w))       w = u16 town+0x854, at least 6   (shipyard_repair_days@0x52aad0)
```

`rate` depends on the town float `+0x818`: below 3 it is 330, then 315, 300 and 285 / 270 (the upper bounds are not checked).
`yard_daily_work@0x508aa0` (at `tick % 256 == 8 * town + 7`) adds 100 * w hull to each listed ship and to `town+0x814`; a full ship leaves,
status 5, message 10 (7 for an upgrade). Repair takes no materials.

**Improve** (max level 2; needs status <= 1 and no route): per level capacity x0.8 and max hull x1.2 at the order, status 7. Level 1 opens
the four small mounts, level 2 the two large. Materials come from the town's stock (timber 2000, iron goods 200, pitch 200 units per unit
of need). `shipyard_repair_quote@0x52b670` prices both.

**Outfitting** (op 9, `op_ship_transfer_weapons@0x538210`, quirks #85/#86): a weapon takes the lowest free mount (a heavy one a 6/7 pair),
removal clears from the highest. Cutlasses only change counts. No money moves.

## Automatic routes

A stop (`route_stop_t`, 0xdc bytes): next (ring), town, flags (1 repair here, 4 report), 24 goods in handling order, price limit per good
(< 0 buy at most, > 0 sell at least), quantity per good. `ship+0x132` is the current stop, `+0x136` bit0 "active". For a convoy the route is
on the leader.

`ship_autotrade_step@0x518860`: stops of vanished towns are removed (`ships_route_rename@0x509030`, `route_stop_free@0x4d4e80`); no stop
left ends the route. A stop elsewhere: status 2. At the stop: the repair flag sends a ship under 90 % to a yard town
(`town+0x76c & 0x40`); else trade (`route_trade_at_stop@0x4d5200`), status 1, counter 0x40, or longer if the idle age is short. A ship
that cannot sail stops the route with message 0x23 (hull below 1/10) or 0x28 (crew); a whole lap with nothing to do
(`route_stop_has_work@0x4d5ab0`) stops it with 0x24. A convoy (`0x503230`) goes 3, 1, 2, 0xf per stop and trades head first.

## Mediterranean expeditions

**Start.** Op 0x1e (`op_expedition_start@0x539b50`: gold, convoy, order) moves the gold to convoy `+0x20` and sends the leader to the exit
point (118, 1600); one op 0x1f (`op_expedition_set_target@0x539c60`) per destination. Orders: 0 explore, 1 trade, 2 contracts (0xffff after
the return).

**Away** (`convoy_expedition_depart@0x5029f0`): status 0x13, members at (30000, 30000), off the sea lists; a scheduler event of type 18
(`sched_run_expedition@0x4e6a54`) returns it. An AI owner gives it a quarter of his gold, clamped to 10,000..100,000. Duration = sum of
leg distances << 7 / convoy speed, x1.5 when exploring. Each ship loses 640 hull a day. A rand(11) == 9 is a storm, 10 pirates; with
pirates or a poorly armed convoy and more than 5,000 gold aboard the captain loses (20..49) * sqrt(gold). In the pirate damage formula
`(average weapon strength - 9)` is unsigned, so below 9 it wraps to full protection (read, not seen). It returns at (118, 1600); the
purse is paid to the merchant on that tick.

**Town table** `0x6defb0`, 13 records of 44 bytes: `+0/+1` goods offered, `+2/+3` wanted, `+4` chart slot, `+5` kind, `+6` discoverer
(0xff unknown), `+8` discovery tick, `+0xc/+0x10` stock offered, `+0x14/+0x18` demand filled, `+0x1c` contract count, `+0x24` contract list.

| record | wanted / offered |
|---|---|
| 0 | skins+pitch / wine+pottery |
| 1 Santander | pitch+skins / wine+pottery |
| 2, 3 Nizza | beer+skins / wine+cloth |
| 4 Pisa | skins+honey / cloth+pottery |
| 5 | pitch+honey / cloth+pottery |
| 6 | iron goods+honey / wine+pottery |
| 7 Palermo | iron goods+pitch / wine+pottery |
| 8 Neapolis, 9 Izmir | pitch+iron goods / spices+pottery |
| 10, 11 | pitch+iron goods / spices+cloth |

**Per destination:** `0x52be90` matches the target to a record: a discovered town needs its exact chart point (`0x673858`), an unknown one
a grid point (list `0x6df2e0`, 339 points) within 5 units (7 when exploring). `0x4f9400` marks it known (merchant `+0x538`; shared with the
guild mask `0x6df2d8` when `+0x468` != 0). Discovery (`0x52d0b0`) needs a captain; `merchant_reward_discovery@0x4f8bd0` adds 0.5 * f32
`+0x464` to all 40 town floats `+0x11c + 12t` and 384 to `+0x14`, and every discoverer, AI too, gets the popup.

**Trade** (`0x52bfe0`):

- Sell (`0x52d4f0`): every live member sells the two wanted goods, up to cap - filled (`0x673984[kind]` = 100,000 / 200,000).
  Unit price = base * (H - (H - L) * (filled + n/2) / cap), base = f32 table `0x673a18`. H/L = 1.6/1.3 when trading, 1.5/1.2 otherwise,
  2.0/1.5 for kind 2. Money to the purse and merchant `+0x4b0`.
- Buy (`0x52d6b0`): free hold in whole barrels, first offered good (half the hold if both buy flags), then the second, then the first
  again; limited by stock and gold. Price = base * (H - (H - L) * (stock - n/2) / cap2), `cap2` = `0x673990[kind]`, H/L = 1.2/0.9 when
  trading, else 1.3/1.0. Money from the purse, merchant `+0x4b4`.

**Contracts** (`0x52c6c0`; node: `+8` merchant, `+0xa` slot, `+0xb` kind 1 = town buys, `+0xc` quantity left in loads, `+0x10` price,
`+0x14` deadline tick):

- Signing: order 2, record kind < 2, no contract of this merchant there, first stop. Deadline = now + 46,080 ticks (180 days). Kind 1
  price (160,000 + rand 20,000)/100,000 * base * 200, kind 0 (80,000 + rand 30,000)/100,000; quantity (0.5..1.0) * town population / 50
  + 500.
- Delivery happens on any visit, whatever the order, with no deadline check: up to 200 * quantity left per member; paid at the contract
  price; the node is freed at 0. No reputation change.
- Expiry (`0x52d7d0`, at `tick % 256 == 8 * record + 4`, which also refills stock by 200 * 25 * int(sqrt(population) / 30, 40 or 50) and
  lowers the filled demand): nodes past the deadline or empty are erased, silently.

## Open

- `ships+0xf8..+0xfe`: exact roles of the pirate limits.
- What destroys the ships sunk in a battle (the battle object's teardown).
- `convoy+0x02` is read when a member dies (a scheduler record is swapped); effect not traced.
