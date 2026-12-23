# Save games

The `.pat` / `.pst` files of saves, missions and campaigns: loader, writer, compression and the block layout. `Patrician3.exe`; from
disassembly, checked against retail's loader and writer in the in-process host and against shipped and retail-written files.
The terrain and map files a new game reads are in `save-load.md`; record layouts in `kb/types.h` and `economy-records.md`.

## Files and names

| `type & 0xff` | directory | class |
|---|---|---|
| 0, 1, 2 | `Save_Mehr\` | multiplayer |
| 3 | `Save_Ein\` | single player |
| 4 | `MISSAV\` | mission, tutorial, scenario |
| 5 | `Save_Kam\` | campaign |

The writer's disk directories are `save\Mehr`, `save\Ein`, `save\Kam` (settings `+0xd`: below 3, 3, 5). A name has at most 12
characters. `.pat` holds the game state, `.pst` the statistics. The missions are archive members of `p2arch0_eng.cpr`:
`missav\1..7.pat` (the campaigns), `tut0..tut4.pat` with `Tut0..Tut4.pst`. Tutorial worlds cannot be saved.
`missav\0100..0104.pat` and `0200..0204.pat` are leftovers of Patrizier II (campaign chapters) that nothing loads.

## Loading

`ui_load_start_game@0x4335b0`:

1. `save_game_read_header@0x547be0` opens the `.pat` and copies the settings record that follows the version (0x28, 0x3c or 0x4c bytes by
   version): the entry of the load list.
2. `save_game_load@0x5476e0` loads `.pat` through `save_state_read@0x549f40` and `.pst` through `stats_read@0x54da60`.

Both members are decompressed with `archive_decompress@0x54c480`. `game_state_reset@0x54a310` empties the world first (battles,
statistics, `g_game_world`, ships, letters, routes, scheduler, names).

## Compression

One LZSS codec serves `.pat`, `.pst` and the `.rou` route files (quirk #90; the same as in `p3-lib`'s `p3-rou`, whose mask table has a
typo at index 13).

**Envelope:** an i32 header. Above 0: the unpacked length, a bit stream follows. Below 0: `-header` raw bytes follow. 0: empty. The loader
takes the allocation size from `header & 0x3fffffff`.

**Bit stream:** 32-bit little-endian words, read from the lowest bit.

- `0`: an 8-bit literal.
- `1`: a copy. 3 bits give the type t; then t+1 bits `raw`. Distance back = `(2^(t+1) - 2) + raw + 1`. Length = 2 + a chain of groups:
  read e bits (e starts at 2), add them, and while all e bits were ones increase e and read again. Bytes are copied one at a time, so
  overlapping copies repeat.

Tables: `0x6c7b68` (`{bits, base}` per type), `0x6c7bcc` (`2^e - 1`). The decompressor (`lzss_decompress@0x6387e0`) does not check bounds.

**Compressor** (`archive_compress@0x54c410` -> `lzss_compress@0x6381e0`, hand-written asm). To produce the same bytes:

- Hash chains keyed by the two bytes `in[i] | in[i+1] << 8`, window of 510 positions (distances up to 509). Every position is inserted at
  its chain's head; after 510 inserts the oldest is removed first.
- At i: if `in[i] == in[i+1]` and at least 3 more equal bytes follow, emit a literal and a distance-0 copy of the run. Else walk the chain:
  the first longest match wins; one reaching the end of input is taken at once. No match: literal. Length is not capped.
- Stored form if the input is under 16 bytes or the output would reach the input length. The last partial word is always written (a zero
  word on a boundary).

## Writing

`save_game_write@0x5472f0` (from the operation queue) sizes (`save_state_size@0x549c60`), serialises (`save_state_write@0x549cc0`),
compresses and writes the `.pat`, then the `.pst` (`stats_save_size@0x54d7f0`, `stats_write@0x54d870`).

`.pat` stream: u32 `0x0085AFFE` (version 0x85); the 0x4c settings record; three dwords of the request (`+0x8d4..+0x8dc`); `0xAFFE`; then the
seven blocks below, each followed by `0xAFFE`.

The settings record is refreshed first: `+0x1a..+0x1c` date; `+0x1e` the player's home town slot; `+0x27` its name (`strcpy`, can run
past 0x14 bytes; cut at `+0x3b`); `+0x3b` `merchant+0x1a << 7 | home rank`; `+0x3c` 16 zeros.

The sizers and writers change state: free office tags, NULs in the name pools, blobs of departed merchants are freed, ship `+0x36`,
`.pst` counts. What a save-and-load cycle changes: quirk #110.

## The `.pat` blocks

`save_state_read` reads the version (high u16 of the first dword), the settings into `g_game_options` (`0x6cc3e8`), then:

| # | reader / writer | content |
|---|---|---|
| 1 | `game_world_read@0x52fb60` / `game_world_write@0x52f870` | world, towns, offices, merchants |
| 2 | `ships_read@0x504230` / `ships_write@0x504010` | ships, convoys, persons, storms, pirate fleets |
| 3 | `chron_read@0x4d6350` / `chron_write@0x4d62b0` | letters and chronicle entries (`g_chronicle` `0x6dd730`) |
| 4 | `route_pool_read@0x4d4bc0` / `route_pool_write@0x4d4b60` | stops of automatic routes |
| 5 | `sched_read@0x4d81e0` / `sched_write@0x4d80f0` | scheduler |
| 6 | `battle_mgr_save_read@0x611ae0` / `battle_mgr_save_write@0x611950` | running battles |
| 7 | `names_read@0x511e30` / `names_write@0x511c60` | names |

After block 7: `names_extra_read@0x5131b0` over every merchant's ships and the five fleets, `ships_after_load@0x5048c0`,
`route_pool_relink_ships@0x4d60b0`, and one last marker dword. The dwords between blocks are read into unused locals: they are sentinels
(`0xAFFE`, "Affe" = monkey), not lengths; version 0x4d files have 0 there. A correct parse lands on each.

### Block 1: the world

Order (offsets of the block stream; `gw` = `game_world_t`):

1. Header, 0x10 bytes: `gw+0`, `+1`, `+2`, `+4`, town count (`+0x10`), business count (`+6`), office capacity (`+8`), merchant count (`+0xa`).
   Below version 0x5e 4 more bytes are skipped.
2. 0xb6 bytes: flags `+0x89`, `+0x8c`, `+0x8a` (byte == 0x7f), `+0x8b`; `+0xc`; tick `+0x14` (year = start + tick/93440; missions start in
   1300); `+0x7c`, `+0x7e`; town site table `+0x18` and class table `+0x40` (40 bytes each); `+0x8d`, `+0x8e`; seven 12-byte notices `+0x90`.
3. Town records, variable size (about 32 KB).
4. Town distance matrix (town count squared) to `+0x6c`; above 0x59, 4 bytes skipped.
5. Per town, the side record (`g_town_sides` `0x6df270`, 0x1024 bytes, `town_side_save_read@0x633730`): tick stamp, slot, a few fields,
   two counted chains (`+0x101c` 8-byte, `+0x1020` 16-byte payloads), and a flag byte for an embedded 0x650-byte **siege**
   (`siege_save_read@0x627ad0`, which finds the gates and wall towers among the town's buildings again).
6. Businesses, 0x14 bytes each (`business_read@0x4d32f0`).
7. Offices, capacity times (`office_read@0x4feff0`): owner u16; 0xffff = free slot (4 more bytes: the free and chain links); else the
   storage struct also used by towns and the trade fields up to `+0x44a`.
8. Merchants (`merchant_read@0x4f4100`): a 0x10c-byte base (money `+0`, home `+0x19`, two big-endian u16s), then reputation, rank,
   turnover, known Mediterranean towns, jail mask, and ten ship groups.
9. The presence tracker `gw+0xe8` (`presence_read@0x5351d0`): 0xa00 bytes, 8 slot bytes, 0x28 per used slot.
10. Mediterranean towns `gw+0xb10` (`expedition_town_read@0x52bbe0`): 15 records from version 0x76 (16 before), each 0x1c bytes + a counted
    list of 0x10-byte contracts (an MSVC6 `std::list`).
11. Agreements `gw+0xe4` (`agreement_read@0x533da0`, recursive): 0x11 bytes, a u16-length blob that is skipped, a has-next flag.
12. Above 0x6c, one byte to `gw+0x8f`.

One town (`town_read@0x51b520`, stride 0x9f8). Each part is preceded by a tag byte (0x7f) that is skipped.

| part | reader | town offsets | bytes (ver 0x82) |
|---|---|---|---|
| storage and economy | `town_economy_read@0x527ac0` (`storage_read@0x52df20`) | `+0x000..+0x6d3` | 0x2c0 + 0x414 |
| tavern | `town_tavern_read@0x525e30` | `+0x82c..+0x83f` | 0x14 |
| map and buildings | `town_buildings_read@0x51ec10` (`church_read@0x4fe240`, `town_map_parse@0x4f9770`) | `+0x75c..+0x80b` + heap | 0x34, 0x10, 8 per building, 0x3c, the tile grid |
| shipyard | `shipyard_read@0x52a2b0` | `+0x810..+0x82b` | 0x1a |
| council | `town_council_read@0x528870` | `+0x6d4..+0x75b` | version dependent |
| 21 businesses | `town_business_read@0x510070` | `+0x840 + 0x10*i` | 0x10 each, one tag before the run |
| tail | inline | `+0x990..+0x9e9` | counted 0x14-byte nodes last (`town_wall_node_read@0x50fd40`, partly big-endian) |

Loading quirks (quirk #91): the saved price thresholds are discarded and recomputed (`town_update_price_thresholds@0x528070`); the site and
class tables are derived again per town; the slot byte `+0x2c0` is overwritten with the index; a market building is added at the map centre
when `+0x76c` bit 0 is set and none exists. Fields `+0x75c`, `+0x80c`, `+0x9b4` hold heap pointers.

Not restored from the stream: `gw+0x88` (0xff from the constructor `game_world_init@0x52f550`); the name pointers `merchant+0xe4/+0xe8`
(set from block 7, `merchant_first_name@0x4f6420` also sets `+0x1c` bit 7 iff `+0x1a == 0`).

### Block 2: ships

Its own u16 version; 16 u16 heads and counts in the order `+0xe0 +0xe2 +0xe4 +0xe8 +0xea +0xec +0xee +0xf0 +0xf2 +0xf4 +0xf6 +0xe6 +0xfa
+0xfc +0xfe +0xf8` of `ships_t`; then:

- persons, count `+0xf2`, 16 bytes each (`captain_read@0x4fdeb0`);
- ships, count `+0xf4` (`ship_read@0x517990`): status u16 first; above 0x16 a free slot (4-byte stub; one more byte from 0x83). Else a
  0x54-byte core (`ship_core_read@0x516520`), the route (stored waypoints if the ship owns it, else solved again with
  `nav_find_route@0x445010`), cargo, average prices, the fields up to `+0x15f`, the 32-byte name; then `ship_reweigh@0x5182b0` recomputes
  the derived fields (m32 spill and truncated `__ftol`, quirk #106);
- convoys, count `+0xf6` (`convoy_read@0x5014e0`);
- 16 storms of 12 bytes (fade zeroed);
- five fleets (`pirate_fleet_init@0x513720`, `pirate_fleet_read@0x5138b0`): 0x18 head, an optional site map in `.tow` form, 8-byte entries
  (below 0x7f: `pirate_fleet_read_old@0x513a40`).

Afterwards every merchant's ship count (`+0x47c`) is recounted from his list, and sailing ships' `+0x50/+0x52` are cleared (quirk #92).

### Blocks 3 to 5

- **Letters:** own version dword (5; high half 0xAFFE), head, tail, count, then records of 0x10 bytes (`chronicle_rec_read@0x51a9b0`). By
  letter code at `+4`: codes 0x29, 0x47, 0x63, 0x83 have an 8-byte head and a blob of the size at `+0xc`; 0x3c..0x40 and 0x71 have a
  16-byte head whose first dword sizes a second blob; others 8 inline bytes. 0xff = free.
- **Route stops:** u16, count, `count * 0xdc` bytes verbatim.
- **Scheduler:** due head, u16, count, 0x18-byte records verbatim, then extras by type: type 0x1b a stream of `rec+0x12` dwords
  (relinked to the mission script, `mission_script_relink@0x511690`), type 0x34 (with `rec+0x15 > 6` and `rec+8 != 0`) a chain
  (`sched_chain_read@0x4f3a40`). On load, dated events of one kind (`rec+0 >= 0x42d56000`) are moved to the current date
  (`sched_resort_head@0x4d8dd0`); mission 2 has 12 such records.

### Block 6: battles

A count byte; per battle a class byte (version >= 0x46): 0 = sea battle (0x1e98 bytes, vtable `0x67ad44`), else town or pirate-nest battle
(0x2f24, `0x67aaa0`). Then the virtual load: `battle_save_read@0x604600`, preceded for the town class by a 29-byte prefix
(`battle_town_save_read@0x5fbf30`: site and four harbour towers). The base holds side counts (`+0x658/+0x65a`) and list heads, up to
several convoys, a bit mask of shots in flight, two 64-entry obstacle tables, two unit lists (`battle_unit_save_read@0x61a880` with an
embedded 0x1d-byte mover holding the ship index) and the shots (`battle_shot_save_read@0x602ef0`). The manager tail is a count and a list
of ship pairs with flags (`battle_mgr_note_pair@0x612a20`). Many fields are version gated.

Missions 6 and 7 and tutorial 4 start with a battle of the pirate ships ("Pirat 1..3", owner 0xff, status 0x12) and a captured prize
(mission 7). Other missions have none. A save made during a normal game has one only if a battle is running (quirk #93).

### Block 7: names

40 town-name strings that are read past (town names come from the game data), three lists of 20 custom ship names ('#'-terminated, at most
23 characters kept), then the pool of names given to ships: u16 count, u16 size, the bytes (offsets rebuilt from the NULs). Quirk #94.

## The `.pst` statistics

`stats_read@0x54da60` fills `g_stats` (`0x6dfc90`). The first dword plus `0x50020000` must equal 11, so the file starts `0b 00 fe af`.
Any other version only clears the statistics (`stats_reset@0x54ddf0`); the shipped tutorial files are version 8 and are never read.

- six u16 (record count at `+0xa`);
- four optional lists (flag byte 1: segments `{u32 n; n entries of 0x204 bytes; u8 more}`, `stats_town_list_read@0x54d100`), each followed
  by `0xAFFEAFFE`;
- count records of 0x2310 bytes (`stats_merchant_read@0x54ccc0`: 8-byte head with an extra count, 0x50 sub-records of 0x6c stream bytes in
  0x70-byte slots, then the extra ones chained);
- one last marker. The size routine counts the third list one byte too large, so such a file carries one byte of slack.

`stats_daily@0x54de90` updates these records once a day.

## Versions

| version | files |
|---|---|
| 0x4d | campaign chapters `0100..0204` |
| 0x82 | numbered missions, tutorials |
| 0x85 | saves written by retail 1.51 (with `.pst` 11) |

## Campaign saves

In a campaign, sieges are in the side records from the start in some missions (Reorganisation: Visby; Poor Harvest: Gdansk and Riga). The
flying-trader map has 21 towns and 34 merchants (player = 33) against 24 and 37 elsewhere.

## Open

- The layout of version 0x4d town records.
- Which object holds the 8-slot table (`+0x1d4/+0x204`) from which `ui_menu_tick_items@0x43d030` takes the local player's merchant index.
