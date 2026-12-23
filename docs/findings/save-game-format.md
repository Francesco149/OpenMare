# The binary save-game format + its container codec (M3)

Covers `Patrician3.exe` (ImageBase `0x00400000`). Opens the last M2/M3
divergence [`save-load.md`](save-load.md) flagged but did not enter — *"where a
saved game injects live entity/economy state on top of the scenario base"* — and
lands its **keystone**: the container codec every save member is packed with,
now ported and host-tested against real shipped saves.

> This is the sibling of [`save-load.md`](save-load.md) (the **scenario/terrain**
> world-load: `.town`/`.spawn`/`.nodes`/navmap/`.tow`, all ported) and
> [`economy-records.md`](economy-records.md) (the runtime town/merchant/office
> record model the deserializers below fill). save-load covers what a *fresh*
> game reads; this covers what a *saved* game reads on top of it.

## The load-save chain

A save/scenario is loaded by one orchestrator, `ui_load_start_game@0x4335b0` (the
`ui_new_game_on_frame@0x498760` new-game path's twin — [`save-load.md`](save-load.md) §Orchestration).
It reads a **descriptor header** then the **game state**, both out of the CPR
container (`g_archive@0x6dccc8`) via `arc_CreateMemMapped`:

```
ui_load_start_game@0x4335b0  (load orchestrator; post-load sim-state bring-up)
  ├─ save_game_read_header@0x547be0(name, dst, type)   header/descriptor reader  (.pat, member 1)
  └─ save_game_load@0x5476e0(name, …, type)     the STATE loader:
       ├─ member <prefix>\<name>.pat  → save_state_read@0x549f40(buf, type)   main state
       └─ member <prefix>\<name>.pst  → stats_read@0x54da60(buf)         second half
```

### Verified against retail's loader under rhost (pm127)

`tools/rhost/rh_wscheck.c` hooks `save_state_read@0x549f40`, its seven sub-block readers and `stats_read@0x54da60`
(compare-after, shadow only: `rhost.py verify`). Retail loads as always; when each sub-reader returns,
the port's reader parses the same stream bytes and the hook compares (1) the cursor both land on and
(2) every record image against retail's live record byte for byte, with the pointer slots' pointees
compared instead. On the three corpus loads (two streams: the campaign start in rh-campaign-church f332
and rh-trade-1 f161; the owner's own save in rh-voyage-1 f548, v0x82 `.pat` + v0xb `.pst`): **every
cursor lands where retail's does and every image matches**:
GAME_WORLD 1,013,788 record bytes (header image, every town + buildings / tile grids / node lists, the
distance matrix, townext + lists + AI-trader objects, offices, 37 merchants + route arrays, the blob
blocks, the slot lists, the +0xe4 nodes), SHIPS 137 KB (side records, ships + routes, convoys,
fleets; the merchant ship recount), pending ops 12 KB (+ blobs), timers 6 KB, the AI manager, `.pst`
463 KB (header, 4 lists, the record chain).

What is NOT compared, each for a reason established on the way:
- **`gw+0x88`**: `0xff` from the GAME_WORLD ctor `game_world_init@0x52f550` at boot. Neither the pre-load reset
  `game_world_reset@0x530230` nor the walk writes it (`--watch-write 6de528`), so it is not save state.
- **merchant `+0xe4` / `+0xe8`**: two name-pool pointers (the ctor's defaults at the block's end; the
  NAMES block re-derives them, `merchant_surname@0x4f6450` / `merchant_first_name@0x4f6420`, a port seam). `merchant_first_name@0x4f6420` also
  rewrites merchant `+0x1c` bit 7 (set iff `+0x1a == 0`) — a post-load change the port's names
  reader does not make.
- **the slot `std::list`s** (gw+0xb10 + k*0x2c + 0x20: allocator byte, sentinel, size) for all 16
  slots (ver ≥ 0x76 loads 15; the 16th's sentinel exists from the ctor): compared as lists instead.
- **ship `+0x36` for a shared route**: retail re-solves the route (`nav_find_route@0x445010`, a port seam) and
  stores the solver's return there.
- every heap-pointer slot (worldsave.h's convention), whose pointee is compared instead.

Layout facts the check needed (decompile-read, then confirmed by the 0-difference result):
`game_state_reset@0x54a310` is the pre-load **world reset** (AI manager `battle_mgr_reset@0x611840`, logbook `stats_reset@0x54ddf0`,
GAME_WORLD `game_world_reset@0x530230`, SHIPS `ships_reset@0x504750`, pending ops / block 4 / timers, names
`names_load@0x5121c0`); a ship route is `+0x24 → {u32 points*, u32 count}`; a fleet controller is
`{+0x0 map object*, +0x4 entries*, head fields +0x8..+0x17}`; a slot's ring is an MSVC6 `std::list`
(`push_back` nodes `{next, prev, 0x10-byte value}`); a {0x3c..0x40, 0x71} pending op holds `+0x8 →
0x10-byte head` and `+0xc → the blob`; the townext record holds `+0x8 → the 0x650 AI-trader object`
and two tail-appended chains (`+0x101c` 0xc-byte nodes, `+0x1020` 0x14-byte nodes); the `.pst`
singleton holds its lists at `+0xc..+0x18` and its record chain at `+0x1c` (next `+0x230c`).

The ships block's reweigh (`ship_reweigh@0x5182b0` on each loaded ship) was a second transcription with a double
product and saturation; it matched these saves (values in range) but not retail's arithmetic (m32 spill,
`__ftol` low dword, quirk #106: 1M / 1M oracle mismatches). It is now `worldsave_ship_reweigh`, the same
arithmetic as ships.c: oracle `ws_ship_reweigh` 0 / 1M.

Limits: these saves carry no AI players (block 6 = the manager image only) and an empty block 4,
and the NAMES block is checked by its cursor only. A mutation test showed the checker catches value
changes (a gold bit: all 37 merchants; a capacity bit: 127 ships) but NOT a byte-order slip in
fields that read the same either way in every record (merchant +0x33/+0x34, ship +0x3a): the
corpus cannot prove those.

Every one of those members is a **codec stream** — `save_game_read_header@0x547be0`/`save_game_load@0x5476e0`
`arc_CreateMemMapped` the member, read its 4-byte length header, and (if
compressed) `malloc(len & 0x3fffffff)` + `archive_decompress@0x54c480` → **`lzss_decompress@0x6387e0`**
(the codec, ported here) before handing the decompressed buffer to the
deserializer. `archive_decompress@0x54c480` is a thin wrapper (sets `[0x6c7b20]=src`,
`[0x6c7b24]=dst`, calls `lzss_decompress@0x6387e0`).

### Member naming (the `<prefix>\<name>.<ext>` scheme)

Both readers build the member name from a **save-class prefix**, the base name
(≤ 0xc chars), and a **suffix** — retail string globals:

| `type & 0xff` | prefix (`save_game_read_header@0x547be0`/`save_game_load@0x5476e0`) | class |
|---|---|---|
| 0/1/2 | `Save_Mehr\` | multiplayer |
| 3 | `Save_Ein\` | single-player (*Einzelspieler*) |
| 4 | `MISSAV\` | mission / scenario |
| 5 | `Save_Kam\` | campaign (*Kampagne*) |

Suffixes: header read `.pat` (`0x6c38fc`); state loader member 1 `.pat`
(`0x6c38c0`), member 2 `.pst` (`0x6c38c8`). So a mission slot `tut1` is
`MISSAV\tut1.pat` (header + main state) + `MISSAV\Tut1.pst` (second half); the
archive layer normalizes separator + case ([`save-load.md`](save-load.md)).

### The shipped scenarios ARE the fixtures

A *fresh* single game does not deserialize its economy — it **procedurally
generates** it, and the digits are per-launch RNG-nondeterministic
([`determinism.md`](determinism.md) #4), so new-game init is neither cleanly
portable nor host-testable. But the base archive `p2arch0_eng.cpr` ships **26
`MISSAV\` members** — the mission/tutorial/campaign scenarios, each a
deterministic `.pat` (+ `.pst` for the tutorials):

```
missav\1.pat … 7.pat          numbered missions   (146–278 KB compressed)
missav\0100.pat … 0204.pat    campaign chapters
missav\tut0.pat … tut4.pat    tutorials  (+ Tut0.pst … Tut4.pst second halves)
```

These are the **ground-truth save fixtures** — extractable straight from the
CPR by name (`cpr.py extract … --pattern '*missav/…'`), no live game needed.

## The WRITER — `save_game_write@0x5472f0` → `save_state_write@0x549cc0` / `stats_write@0x54d870` (PORTED, `src/worldwrite.{c,h}`)

The save request (`save_game_write@0x5472f0`, from the op-queue drain) sizes the state (`save_state_size@0x549c60` = the seven block sizers +
124), allocates that many bytes, serializes (`save_state_write@0x549cc0`), compresses (`archive_compress@0x54c410` → `lzss_compress@0x6381e0`, the
compressor side of the codec — ported, below) and writes `<dir>\<name>.pat`; then the same for the `.pst`
(`stats_save_size@0x54d7f0` / `stats_write@0x54d870`). The dirs: `save\Kam` (settings +0xd == 5), `save\Ein` (3), `save\Mehr` (< 3).

`.pat` stream: `0x0085AFFE` (version 0x85) · the 0x4c settings record (refreshed first: +0x1a/+0x1b/+0x1c from
GAME_WORLD's date bytes, +0x1e the player's home slot unless the request's flags & 0xc, +0x27 its town name (strcpy,
may run past 0x14 and is cut at +0x3b), +0x3b = merchant +0x1a << 7 | the home-rank byte, +0x3c 16 zero bytes) · the
request object's dwords +0x8d4/+0x8d8/+0x8dc · 0xAFFE · then GAME_WORLD `game_world_write@0x52f870`, SHIPS `ships_write@0x504010` (leads
with u16 0x85), pending ops `chron_write@0x4d62b0` (leads with 0xAFFE0005), the 0xdc ring `route_pool_write@0x4d4b60`, the scheduler
`sched_write@0x4d80f0`, the AI manager `battle_mgr_save_write@0x611950` (the object AT 0x6e55d0 — IDA's pseudo-code shows it as a pointer;
per player a class byte = vtbl+0x28, then vtbl+0xc: `battle_save_write@0x604220` / `battle_town_save_write@0x5fbea0`), names `names_write@0x511c60` (40 ×
"A\0" where the town names were) — each followed by 0xAFFE. Every byte of the output is written (no gaps).
`.pst`: 0xAFFE000B · obj +0x0..+0xc · four lists (flag, segments, 0xAFFEAFFE) · the records (the 0x2310 head + 0x50 ×
0x6c + the chained extras) · 0xAFFEAFFE. Its sizer counts the third list one byte large, so a `.pst` with that list
carries one byte of slack.

Writers and sizers mutate (worldwrite.h lists each: free office tags, the names' NULs, the blob slots of departed
merchants FREED by the sizer, ship +0x36, the .pst counts). What a save → load cycle changes: quirk #110.

Verified: rhost compare-after hooks on all 23 functions (`rh_wwcheck.c`: the port re-runs on the same objects into
scratch, every byte of retail's `[dst, end)` compared) — 57 in-game saves across 41 corpus scenarios, 0 divergences;
host round trip (`tests/test_worldwrite.c`, `make ww-fixtures`): all 167 retail-written `.pat` + `.pst` of the
corpus's save disks parse → rebuild retail memory → write back byte-exact, the quirk-#110 bytes masked.

## The container codec — `lzss_decompress@0x6387e0` (PORTED)

The engine's bitstream **LZSS**, used for **every** `.pat`/`.pst` save member
**and** every `.rou` trade-route file (one routine, many file types; the `.rou`
side is independently reproduced in `p3-lib/p3-rou`, which confirms the
algorithm). Byte-verified from `pdf @ 0x6387e0` + the two lookup tables dumped
from the binary.

**Stream envelope** — first 4 bytes are an `int32` length header:

| header | meaning |
|---|---|
| `> 0` | **compressed**; the value is the exact decompressed byte count. LZSS bitstream follows at byte 4. |
| `< 0` | **stored**; `-header` raw bytes follow at byte 4, copied verbatim. |
| `== 0` | empty (0-byte output). |

(The state loader `save_game_load@0x5476e0` reads the header a second time for its own
`malloc(header & 0x3fffffff)` — the top two bits are codec flags, always clear
in the shipped saves — and only routes `header > 0` through the codec, reading
the stored/empty forms inline. The codec function itself honours all three, so
the port is a faithful drop-in for any caller.)

**Bitstream** (compressed body): 32-bit little-endian words consumed **LSB-first**
— identical to walking the byte stream LSB-first, so the port does the simpler,
over-read-free byte walk. Per token, read 1 bit:

- **`0` → literal**: the next 8 bits are one output byte.
- **`1` → back-reference**:
  - 3 bits = chunk type `t` (0..7);
  - `DEC[t].bits` bits = `raw`; **distance** = `~(DEC[t].base + raw)` as int32,
    i.e. copy source = `out_len − (DEC[t].base + raw) − 1`;
  - **count** = 2 + a run of groups: with `e` starting at 2, read `e` bits `v`,
    add `v` to count, and *while* `v` is the `e`-bit all-ones (`2^e−1`), bump
    `e` and read again;
  - copy `count` bytes from the source **one at a time**, so an overlapping run
    (source inside the copied span) replicates — classic LZ77 (this is how the
    long constant fills — e.g. zero padding — encode compactly).

`DEC` (retail table @ `0x6c7b68`, stride 8 = `{bits, base}`): `bits[t] = t+1`,
`base[t] = 2^(t+1)−2` = `{1,0},{2,2},{3,6},{4,0xe},{5,0x1e},{6,0x3e},{7,0x7e},{8,0xfe}`
— so offsets partition into prefix-free ranges (type 0: dist 1–2, type 1: 3–6, …).
The all-ones masks the count loop compares against (`@ 0x6c7bcc`) are just
`2^e−1`. **The binary uses one mask table for both the AND and the all-ones
test**; `p3-lib/p3-rou`'s transcription splits them into two and has a typo at
index 13 (`0x1ff` for `0xfff`) — avoided here by deriving the masks
arithmetically (quirk #90).

**Ported:** `src/savegame.{c,h}` — `savegame_decompress(src, srclen, &out,
&outlen)` (mallocs `out`, returns 1/0). Faithful to all three envelope forms;
one house-style defensive deviation (retail trusts the archive and never
bounds-checks its input cursor — it word-loads, over-reading up to 3 bytes of
the compressor's word padding): the port returns 0 rather than read past
`srclen`, and rejects a back-reference whose source underflows the output.
Neither fires on well-formed streams. Host-tested (`tests/test_savegame.c`, 39
checks): the real `missav\1.pat` (190 164 → **955 484 B**, `.pat` main state,
starts `fe af 82 00 …` = Lübeck) + `missav\Tut0.pst` (357 988 → **1 099 328 B**),
validated by decompressed length + FNV-1a + spot bytes; plus hand-built
synthetic streams for the forms the real fixtures don't reach (empty,
stored/negative, literal-only, an overlapping back-ref, a varlen count run) and
the defensive error paths. Exact-length match is a strong oracle — any desync
mis-sizes the output.

## The towns/economy block — `game_world_read@0x52fb60` (PORTED, `src/worldsave.{c,h}`)

The first sub-block of the `.pat` main state: GAME_WORLD's world header + the
per-town records. Byte map (offsets are block-relative; `ver` = the `.pat`
header high u16 — the shipped mission/tutorial fixtures are all **0x82**; the
campaign chapters are 0x4d and do NOT parse yet, see the gap note below):

```
+0x00  world header (0x10 B): gw+0(1) gw+1(1) gw+2(2) gw+4(2)
       gw+0x10(4, TOWN COUNT) gw+6(2) gw+8(2, office capacity == the
       office-directory sentinel) gw+0xa(2, MERCHANT COUNT)
       [ver<0x5e: +4 skip]
+0x10  flags+tables (0xb6 B): 4 flag bytes (gw+0x89 = b0!=0, gw+0x8c = b1,
       gw+0x8a = b2==0x7f, gw+0x8b = b3); gw+0xc(4); gw+0x14(4, the SIM
       TICK — missions decode to start year 1300, tick/93440); gw+0x7c(2);
       gw+0x7e(2, office free-list head); gw+0x18(0x28, slot->town-id
       table = 0x6de4b8); gw+0x40(0x28, slot->class = 0x6de4e0);
       gw+0x8d/8e(2 bytes); gw+0x90(7 x 0xc records)
+0xc6  town records x town_count (variable size; ~0x7edd each in 1.pat)
then   the town-distance byte matrix (town_count^2 B) at gw+0x6c
       [ver>0x59: +4 skip]
then   g_town_sides@0x6df270 per-town 0x1024 records x town_count (town_side_save_read@0x633730):
       +0x0(4, a tick-stamp) +0x4(1, slot) +0x1018(2) +0x101a/b(1+1)
       + 4 interleaved byte pairs (+0x1010/+0x1014) + u8 count x 8-B list
       payloads (+0x101c chain) + u8 count x 0x10-B payloads (+0x1020
       chain) + u8 flag -> the embedded 0x650 AI-TRADER object
       (siege_save_read@0x627ad0; present in missions 3/4/5/7): 4 dwords (NB dst
       order +0x4 THEN +0x0), +0x584(4) + 7 u16s + 2 bytes, ver-gated
       +0x5d4/+0x61c/+0x62c bytes, 5 interleaved dword pairs
       (+0x21c/+0x230), and a [lo,hi) span of 8-B entries at +0x254
       (bounds = the +0x6e/+0x6f bytes); its post-load building walk
       (types 52/53/55/56 -> +0x244/+0x248/+0x24c, anchors 0x632780, the +0x250
       near list 0x62b2b0, the pick 0x62e810) is ported (ai_bldwalk; first seen
       non-trivial in the Black Death mission save, rd-campaign-blackdeath), its tail flag
       derivation (+0x78/+0x79/+0x578, gated on townext+0x0 + 0x1e00 vs
       the sim tick 0x6de4b4 == gw+0x14) is ported
then   gw+0x70 records x gw+0x6 u16 (business_read@0x4d32f0, 0x14 B verbatim)
then   OFFICES x gw+0x8 (capacity; office_read@0x4feff0): owner u16 first —
       0xffff = free slot, 4 more bytes (+0x2c8 freelist next, +0x2ca
       chain next) and the office_reset@0x4febd0 ctor defaults stand; else the
       same 0x2c0 storage struct as towns (stocks at office+0x4) + the
       directory/trade fields to +0x44a (capacity +0x2ec, avg purchase
       prices +0x3b8; ver>0x81 adds +0x3b4, ver>=0x78 adds +0x430)
then   MERCHANTS x gw+0xa (merchant_read@0x4f4100 -> merchant_core_read@0x4f6fa0 -> merchant_base_read@0x4f6240):
       base 0x10c contiguous (gold +0x0, home town +0x19, TWO
       big-endian u16s +0x22/+0xe2, the +0x33..+0x37 byte shuffle,
       +0xf0<-src+0x40 / +0x40<-src+0x68 swap), +0x118(4), +0x11c(0x1e0),
       +0x2fc/+0x3c4(0xa0 ea), favour scale +0x464(4), +0x39c(0x28),
       the turnover block (0x6c B: 4 dwords, u16 +0x478, u16 +0x47a —
       the record hole at +0x47c is NEVER written — then 22 dwords
       +0x480..+0x4d4), the +0x4d8 sub-object (known_towns_read@0x534830: +0x60(4),
       +0x0(0x30), ver>=0x74 +0x30(0x30)), +0x53c..+0x547 (0xc B),
       +0x608(4), +0x548/+0x5a8(0x60 ea), then 10 u16 lens (+0x60c,
       & 0x7fff) + len*2-byte route arrays (ptrs +0x624; ver<0x7b
       advances only 4 B per array — bug-compatible legacy);
       afterwards gw+0x80 <- the merchant count
then   the GAME_WORLD +0xe8 blob (presence_read@0x5351d0, this = gw+0xe8): 0xa00 B
       verbatim + 8 slot bytes (+0xae8) + one 0x28 block per non-0xff slot
then   the gw+0xb10 INLINE slot array (expedition_town_read@0x52bbe0 x16, x15 for
       ver>=0x76 [+3 discarded reads for ver<0x81]): 0x2c-B objects =
       0x1c-B head + u16 count + count x 0x10-B ring entries — this is
       the "+0xb10 15-slot array + tick-expiring list" game-world-tick.md
       flagged as expedition_town_daily@0x52d7d0's missing data model (empty in all
       shipped fixtures)
then   the gw+0xe4 node list (flag byte + agreement_read@0x533da0, recursive):
       0x11 B fields + a u16-length blob retail reads PAST but never
       stores + has-next flag, per node
then   [ver>0x6c] one byte -> gw+0x8f — END: the next dword is the next
       block's 0xAFFE marker (see below)
```

## The SHIPS block — `ships_read@0x504230` (PORTED, `worldsave_ships_read`)

`save_state_read@0x549f40`'s second sub-block deserializes the **SHIPS container**
(`0x6dd7a0`, [`ships-convoys.md`](ships-convoys.md)) — the live fleet the
ported at-sea core (`src/ships.c`) needs. It carries its **own leading
version u16** (0x82 in the fixtures; the `.pat` version is not passed in):

```
+0x00  u16 block version, then 16 u16s in retail's NON-monotone write
       order into the container: +0xe0 +0xe2 +0xe4 +0xe8 +0xea +0xec
       +0xee +0xf0 +0xf2(siderec count) +0xf4(SHIP count) +0xf6(convoy
       count) +0xe6(segregated free head) +0xfa +0xfc +0xfe +0xf8
then   side records x +0xf2 (captain_read@0x4fdeb0, 0x10 ea; two 2-byte legacy
       skips for ver<0x78)
then   SHIPS x +0xf4 (ship_read@0x517990, 0x180 records = 0x6dd7a4):
       state u16 (+0x134; legacy id inserts <0x70/<0x71); state>0x16 =
       dead slot (4-B stub + defaults; ver>=0x83 adds a byte); else the
       0x54-B core (ship_core_read@0x516520 — BE u16s at +0x2/+0x3a; the saved
       +0x24 route POINTER selects: needs_free(+0x36) set -> u16 count +
       count x 4-B waypoints; clear -> retail RE-SOLVES the shared town
       route via nav_find_route@0x445010 over the 0x6ddbb0 town-coord table indexed
       through gw+0x18 — port seam `route_shared`), cargo +0x54(0x60),
       avg prices +0xb4(0x60), the +0x114..+0x15f scalars (BE u16 at
       +0x15e), the 0x20-B NAME (+0x160), then ship_reweigh@0x5182b0 ship_reweigh
       recomputes the derived cargo fields (transcribed onto the image;
       tables shared with src/ships.c)
then   convoys x +0xf6 (convoy_read@0x5014e0, 0x3c ea; state remaps as ships)
then   the 16 x 0xc storm registry -> container+0x20 (each +0xa zeroed)
then   the 5 owned-fleet controllers (+0xc ptrs; flag-byte-driven for
       ver>=0x63): pirate_fleet_init@0x513720 ctor + pirate_fleet_read@0x5138b0 = a 0x18 head +
       optional 0x6c map object (SAME town_map_parse@0x4f9770 shape as town+0x7a4,
       with its own W x H grid) + count x 8-B entries (ver<0x7f payload
       = pirate_fleet_read_old@0x513a40, not ported)
then   post-load fixups: every merchant's SHIP COUNT (merchant+0x47c —
       the quirk-#92 "hole", actually THIS derived field) recounted from
       merchant+0xe through ship+0x4 chains; state-0xf ships' dangling
       +0x50/+0x52 companion refs cleared
```

Validated the same way: all 12 v0x82 fixtures land byte-exactly on the next
`0xAFFE` marker; mission 1 = 192 ships / 32 convoys / 64 side records, ship
names decode ("Lupus", "Sigel von Danzig", …), at-sea ships (state 0xf) all
have town 0xff, and every mission-start merchant recounts to exactly 4 ships.
Port: `worldsave_ships_read` / `ws_ships_t` (`src/worldsave.{c,h}`).

## Blocks 3–5 — pending ops, the 0xdc records, the timer wheel (PORTED)

- **`chron_read@0x4d6350` (pending operations, `worldsave_pendops_read`):** its OWN
  version dword (low u16 = 5 in the fixtures; the writer stuffs 0xAFFE into
  the high half), head/tail u16s + count, then count × **0x10 op records**
  (`chronicle_rec_read@0x51a9b0`) whose payload shape is opcode-gated (byte +0x4):
  `{0x29,0x47,0x63,0x83}` = 8-B head + a rec+0xc-sized blob;
  `{0x3c..0x40,0x71}` = a 0x10-B head whose first dword sizes a second blob;
  else 8 inline bytes. Fixtures: 200–1000 slots, live opcodes 0x3/0xc/0xd/
  0xe/0x21/0x2a/0x35/0x53/0x55/0x71/0x73/0x82 (0xff = free); the 0x71 ops
  carry 355–784-byte blobs.
- **`route_pool_read@0x4d4bc0` (block 4, `worldsave_blk4_read`):** a u16 scalar + count
  × 0xdc verbatim records. Empty (count 0) in every shipped fixture.
- **`sched_read@0x4d81e0` (the TIMER WHEEL, `worldsave_timerops_read`):** the
  serialized `sched_run_due@0x4d85c0` run-X-at-tick-T queue
  ([`game-world-tick.md`](game-world-tick.md) pm92, quirk #74): u16
  active-list head + u16 + u16 count, count × **0x18 records verbatim**,
  then per-opcode extras — opcode **0x1b** appends a rec+0x12 × 4-byte
  waypoint stream (retail expands to an n×0x10 heap array + resolves
  rec+0x8 via `mission_script_relink@0x511690`); opcode **0x34** (rec+0x15 > 6, rec+0x8 ≠ 0)
  appends a `sched_chain_read@0x4f3a40` chain (3 head bytes + pad, 0x7f-tagged 4-byte
  links, terminator). Fixtures: 128–256 slots, 49–75 live 0x1b entries.
  **Known post-load-state gap:** retail's opcode-2 date-rebase pass
  (year-anchored events with rec+0x0 ≥ `0x42d56000` rescheduled to the
  current date via `calendar_date_of_tick@0x5311d0`/`sched_resort_head@0x4d8dd0`) is cursor-neutral and not
  transcribed; **mission 2 trips it on 12 records** (all others: zero).

## Block 6 — the AI-PLAYER / PIRATE block (`battle_mgr_save_read@0x611ae0`, PORTED)

The serialized **Class11 manager singleton @ 0x6e55d0** (the every-tick
`battle_mgr_tick@0x6127c0(1)` consumer — [`game-world-tick.md`](game-world-tick.md)
quirk #67; ecx = 0x6e55d0 r2-confirmed at the 0x54a1a3 call site). The
fixtures identify the payload as the **pirate controller**: missions 6/7 +
tutorial 4 carry one player whose chain-1 units control the ownerless
pirate ships ("Pirat 1..3", "Fenrizwulf", "Flotte Minna", "Herr der
Winde"; owner 0xff, state 0x12) and whose chain-2 unit holds a captured
prize (mission 7: ship 137 "Grote Marie", owner merchant 32, state 0x14).
Quirk #93. Port: `worldsave_aiplayers_read` / `ws_aiplayers_t`.

Stream: a count byte, then per player (ver >= 0x46) a **class byte** — 0 =
the 0x1e98 base class (vtable `PTR_FUN_0067ad44`), non-0 = the 0x2f24
extended class (`PTR_LAB_0067aaa0`; every shipped fixture: class 0) —
then the VIRTUAL deserialize (`vtbl+0x10`):

- **extended prefix** (`battle_town_save_read@0x5fbf30`): u8 +0x1e98 + 4 × {u32 +0x1ec4,
  u8 +0x1eae, u8 +0x1eb2, u8 +0x1ebe} (29 B), then the base walk;
- **base walk** (`battle_save_read@0x604600`, ctor `battle_ctor@0x603a70`→`unit_set_ctor@0x618f10`):
  group count u8 +0x558; chain counts u16 +0x658/+0x65a (their sum n_all
  → +0x14) + chain heads u16 +0x10/+0x65c (ver < 0x5c: u8s + one
  discarded byte); u16 ×6 +0x65e/+0x660/+0xad4..+0xada + u32 +0xadc;
  ver-gated scalars (+0x12e8 ≥0x23; +0x130c/+0x130e ≥0x28; the +0x5c
  flag ≥0x2a; +0x670/+0x671 ≥0x31; +0x1e90/+0x1e91 >0x49;
  +0xaca/+0xacb >0x56; +0x1e94/+0xad2 ≥0x5d); per group {convoy u16
  +0x35a, u8 +0x5d, u8 +0x559} with a u32 +0xa84 for groups 0/1 (≥0x21);
  route-word count u16 +0xace (<0x5c: 8) + words × u32 bitmask; the
  chain-NEXT u16[n_all] table + a second u16[n_all] table (<0x5c: 0xff
  u8 slots each); two 0x40 × 8-B slot tables +0x672/+0x872 (only 0x20
  slots read for ver <= 0x46; each live slot triggers two cursor-neutral
  `unit_set_add_box@0x619450` nav-graph registrations — seamed); then the two **unit
  chains** walked head→next, each unit `battle_unit_save_read@0x61a880` (u16 id +0x128 +
  status bytes, ver-gated +0x13e/+0x140 >0x21, +0x142/+0x144 >0x23,
  +0x162 >0x56) + the embedded `battle_mover_save_read@0x6263d0` record (this = unit+0x4,
  0x1d B: the controlled **SHIP index** u32 +0x4 + movement scalars to
  +0x26); per set bitmask bit an auto-route record (`battle_shot_save_read@0x602ef0`,
  0x1d+2 B for v0x82; fixture-unexercised). The unit sub-objects are
  0x164, or 0x1168 when the class predicate `vtbl+0x28` says extended.
- **manager tail**: count → +0x404, then (ver > 0x32) a u32 outer count
  of key → {u32 value, u32 flagword} lists replayed through
  `battle_mgr_note_pair@0x612a20` onto the growable +0xc30 table (dedup: an existing
  value only updates its flag; keys grow in 100-slot granules). Mission
  7: symmetric pirate↔prey ship links 96/98 ↔ 136, flag 0xf5.

Derived-on-load (seamed where noted): unit+0x13c armament class is
recomputed from the live SHIPS array's 0x18 armament slots via the
0x672cd0/"  MM`:"/0x672ce4 weight tables (transcribed — the reader takes
the block-2 `ws_ships_t`); route +0x30 heading (0x67aae0 atan table) and
+0x32 (`_rand()`-scaled, ver >= 0x5c) left zero; the `vtbl+0x18(0)`
post-load notify and mgr+0xc44 = `g_total_ms@0x6dccf8` (var_total_ms) seamed;
the ver <= 0x49 convoy-derived +0x1e90/+0x1e91 legacy fixup seamed.

Validated the usual way (12/12 v0x82 fixtures land on the next 0xAFFE):
empty in 9 fixtures; missions 6/7 + tutorial 4 exercise both chains, and
mission 7 the registration tail (now a shipped test fixture,
`tests/fixtures/savegame/7.pat`).

## Block 7 — the NAMES block (`names_read@0x511e30`, PORTED) — `save_state_read@0x549f40` CLOSED

The custom-ship-name state of the name-table singleton @ 0x6ddaa0 (ecx
r2-confirmed at the 0x54a1c8 call site). Quirk #94. Port:
`worldsave_names_read` / `ws_names_t` (the stream map lives in the
worldsave.h header comment): 0x28 town-name strings read PAST (retail
re-derives the per-town name globals from the ASSET pool), three
'#'-terminated 20-slot custom-name lists (0x17-char write clamp), the
cursor-neutral merchant name-pointer pass (`merchant_first_name@0x4f6420`/`merchant_surname@0x4f6450`,
seamed), then the christened-ship pool (u16 count + u16 size + bytes;
offset table REBUILT by walking NULs). 12/12 fixtures: exactly 20/20/20
list entries; extras 0-4 ("Pirat 1..3", "Seegurke", "Altes Fass", …).

After the block, `save_state_read@0x549f40`'s tail is all cursor-neutral: the
`names_extra_read@0x5131b0` ship-name resolver over every merchant ship chain
(`merchant_at@0x5303c0` + merchant+0xe) and the five fleet controllers
(0x6dd7ac..0x6dd7bc), with the quirk-#94 legacy-id remap — needs the
ASSET name pools, seamed; then the bring-ups `ships_after_load@0x5048c0` /
`route_pool_relink_ships@0x4d60b0`; then ONE final discarded marker dword. That 0xAFFE is
the LAST dword of every decompressed `.pat` (12/12 — the main state
parses with zero trailing slack).

**The `.pst` second half is PORTED too** (`worldsave_pst_read`, quirk
#95, below) — the ENTIRE load-save chain now deserializes.

**The "descriptor" demystified (pm110f):** `save_game_read_header@0x547be0` is not a
separate-member reader — it re-opens `<prefix>\<name>.pat`, decompresses
(or maps, when the leading length dword says stored), and copies the
FIRST 0x28/0x3c/0x4c bytes after the version dword (the same version
ladder) into the caller's buffer: the save-slot "descriptor" IS the
`.pat`'s leading global-state header (the one `save_state_read@0x549f40` loads into
`g_game_options@0x6cc3e8`), peeked standalone for the load-game slot list. Known
contents so far: a start-year u16 at +0x0 (0x514 = 1300 missions, 0x541
= 1345 autosave), assorted mode/difficulty bytes (+0x8 clamps to 0xe
unless +0xf == 6), and the player's home-town STRING near +0x27
("L\xfcbeck", "Danzig"). The local-player MERCHANT ID is *not* here —
`ui_menu_tick_items@0x43d030` (the post-load bring-up) reads it from an 8-slot table at
+0x1d4/+0x204 of a BIGGER setup object (the lobby/new-game settings
record) into `0x6dfc14`; identifying that object is the open thread
for replacing worldstate's merchant-0 player assumption.

**Real-autosave validation:** the live GOG install's retail-1.51 autosave
(`save/Ein/AUTO.pat` + `AUTO.pst`) parses end-to-end — the `.pat` is
version **0x85** (above every shipped mission's 0x82, exercising the
>0x82 side of every version gate) and lands the whole seven-block chain
byte-exactly on the final 0xAFFE with zero slack; the `.pst` is version
**0xb** (the live layout — the shipped tutorial members are legacy v8).
Both are optional, content-agnostic test fixtures (`make -C tests
fixtures` copies them from `$OPENMARE_GAME_DIR`).

**The `0xAFFE` block markers are discarded.** Every length-prefix-looking
dword `save_state_read@0x549f40` reads between sub-blocks goes into a local that is never
used; the shipped v0x82 saves carry `0xAFFE` there (and in the version dword's
low u16) — a writer-side sentinel (`AFFE` = German for monkey), not a length.
The v0x4d campaign chapters carry 0 there. The port validates by LANDING on
it: after the full block walk of each of the 12 v0x82 fixtures the cursor
points byte-exactly at `fe af 00 00`.

**One town record** (`town_read@0x51b520`, this = towns + i*0x9f8; every sub-block
below is preceded by ONE skipped tag byte — 0x7f throughout the fixtures):

| sub-block | fn | record region | save bytes (ver 0x82) |
|---|---|---|---|
| A: storage + economy core | `town_economy_read@0x527ac0` (+`storage_read@0x52df20`) | +0x000..+0x6d3 | 0x2c0 (storage: +0(4), stocks +4(0x60), biz-cons +0x64(0x60), production +0xc4(0x60), weapons +0x124(0x18), +0x13c(0x180), cutlasses +0x2bc(4)) then 0x414 (slot/id/class/+2c3 bytes, +0x2c4..+0x2d7 scalars, +0x2d8/+0x2e8(0x10 ea), +0x2f8/+0x300/+0x308(8 ea), five 0x60 tables +0x310..+0x4ef, thresholds +0x4f0(0x180), +0x670(0x60), +0x6d0(4)) |
| B | `town_tavern_read@0x525e30` | +0x82c..+0x83f | 0x14 |
| map + buildings | `town_buildings_read@0x51ec10` (+`church_read@0x4fe240` this=+0x794, `town_map_parse@0x4f9770` this=+0x7a4) | +0x75c..+0x792, +0x794..+0x80b + heap | 0x34 fields (incl. the office chain head +0x784) + 0x10 map hdr + capacity(+0x776) x 8-B building entries + 0x3c map-obj fields (incl. map centre +0x800/+0x801) + W(+0x7a8) x H(+0x7ac) tile grid (128x226 = the .town dims, every town) |
| shipyard | `shipyard_read@0x52a2b0` | +0x810..+0x82b | 0x1a |
| C: civic | `town_council_read@0x528870` | +0x6d4..+0x75b | 0x20 + 4 + 4 + 4 + 4 + 0x2c + 0x2c (ver-gated) |
| facilities | `town_business_read@0x510070` x21 | +0x840 + i*0x10 | 0x10 each (one extra tag byte before the run) |
| tail | (inline) | +0x990..+0x9e9 | 0x10+4+2+2+8(interleaved pairs +0x998/+0x99c)+2+2 + harbor-ice 10 (+0x9b8..+0x9c3) + 1 (+0x9c4) + 0x12 + 0x12 + u16 count + count x 0x14-B nodes (`town_wall_node_read@0x50fd40`; +0xc..+0x13 payload is BIG-endian) |

Load-bearing behaviours (quirk #91): the saved thresholds are **discarded** —
`town_update_price_thresholds@0x528070` re-derives all four bands from flags/consumption/production/
population; the +0x18/+0x40 GAME_WORLD tables are loaded twice (header verbatim
+ per-town re-derivation — the fixtures agree 1:1, a free cross-check); the
slot byte +0x2c0 is overwritten with the array index; a synthetic market ('-')
building is inserted at the map centre when flag +0x76c bit 0 is set and none
exists. Retail records embed heap pointers at +0x75c/+0x80c/+0x9b4; the port
keeps those slots zero in the byte image and carries native side fields
(64-bit-host safe).

**Validation** (`tests/test_worldsave.c`, 1713 checks): `missav\1.pat` (24
towns, 37 merchants, tick 121506024 = year 1300) + `2.pat` (21 towns — a
different stride) — slot->id table vs per-record ids 1:1, every grid 128x226,
byte-exact cursor landings (block+0xbe852 / +0xa6b34), spot fields vs the raw
stream, threshold band monotonicity for every town x good, and sampled
truncation of every prefix under ASan.

**Known gap:** the ten `missav\01xx/02xx` campaign chapters are version
**0x4d** and do not parse — the failure is at the very first header (the
town count lands mid-record), and a brute-force block-start scan plus a
grid-anchored back-solve both fail to produce a consistent layout, so the
v0x4d divergence is inside the town record itself (an additional legacy gate
the current decompile reads don't show — possibly in `town_buildings_read@0x51ec10`'s many
branches). Retail 1.51 must parse these (same chain, no version branch in
`save_game_load@0x5476e0`); parking until a campaign-load trace can be captured. All
7 numbered missions + 5 tutorials (v0x82, the format retail itself writes)
parse and validate.

## The two record deserializers — the `.pat` chain (towns block PORTED above)

With decompression solved, the decompressed `.pat`/`.pst` buffers are readable
ground truth. The two deserializers are a **sequential walk of length-prefixed
sub-blocks**, each `0x63a790(dst, cursor, n)` = a memcpy that advances the
cursor; a sub-decoder then consumes its block and returns the next cursor. This
is a multi-session tree — port one sub-decoder at a time, each over
[`economy-records.md`](economy-records.md)'s field maps, validated against the
decompressed fixture.

**`save_state_read@0x549f40(buf, type)` — the `.pat` main state** (975 B). Order:

1. version `u16` (`buf[2..3]` via a 4-byte read `>> 0x10`); a version-gated
   global-state header into the game-state singleton `g_game_options@0x6cc3e8`
   (`< 0x76` → 0x28 B, `< 0x7a` → 0x3c, else 0x4c — the same ladder as the
   descriptor `save_game_read_header@0x547be0`, cf. the `.tow` version ladder quirk #38);
2. a chain of length-prefixed sub-blocks (each `0x63a790(&len,cur,4)` then a
   decoder returning the advanced cursor): **`game_world_read@0x52fb60(cur, ver)`** (the
   first + version-gated — the likely **towns/economy** array, stride `0x9f8`),
   then `ships_read@0x504230`, `chron_read@0x4d6350`, `route_pool_read@0x4d4bc0`, `sched_read@0x4d81e0(·,ver)`,
   `battle_mgr_save_read@0x611ae0(·,ver)` (PORTED, block 6 below), `names_read@0x511e30(·,ver)`;
3. a per-merchant walk (`merchant_at@0x5303c0`) over each merchant's ship list in the
   **SHIPS** array (`0x6dd7a4`, stride `0x180` — [`ships-convoys.md`](ships-convoys.md))
   calling `names_extra_read@0x5131b0` (ship post-load fixup).

**`stats_read@0x54da60(buf)` — the `.pst` second half** (911 B, PORTED:
`worldsave_pst_read` / `ws_pst_t`, quirk #95) — the serialized
daily-merchant-walk / logbook singleton @ **0x6dfc90** (ecx r2-confirmed
at the 0x547b27 call site; the quirk-#61 once-per-day consumer is
`stats_daily@0x54de90`, whose 0x2310 records and +0x230c chain match this block
exactly). The `0x50020000` "length bias" is a version check in disguise:
the stream's leading dword + 0x50020000 must equal **0xb**, i.e. the file
starts `0b 00 fe af` — the 0xAFFE sentinel over a u16 version. Layout
(v0xb): six u16 header scalars (record count +0xa); FOUR optional lists
(flag byte == 1 → segments of {u32 n, n × 0x204-byte entries, u8
has-next}; retail chains 0xc-byte nodes {count, blob, next} via
`stats_town_list_read@0x54d100`), each followed by a discarded 0xAFFEAFFE marker dword;
then count × **0x2310 records** (`stats_merchant_read@0x54ccc0`: 8-byte header {u16, u16,
u8, u8, u16 extra-count} + 0x50 sub-records of 0x6c stream bytes into the
record's contiguous 0x70-stride slots at +0x8 — retail groups them
0x20/0x18/0x18 at +0x8/+0xe08/+0x1888 — + extra-count × 0x6c chained
records); one final marker. Versions != 0xb are a RESET (`stats_reset@0x54ddf0`
frees + zeroes, payload ignored) — the tutorials' v8 members land there,
so retail never parses their `.pst` content at all. The real v0xb
autosave: 13 records, three populated lists (segments of 24 entries),
1 byte of trailing slack after the final marker.

The natural first chip is **`game_world_read@0x52fb60`** (the towns/economy block): decode it
over economy-records.md's `0x9f8` town field map, host-tested by decompressing
`1.pat` and asserting the recovered town stocks/prices/gold — the first **live,
deterministic** economy data the ported trade loop can read.

## Reproduce

```
# extract a compressed fixture straight from the base archive
nix develop -c python3 tools/extract/cpr.py extract vendor/original/p2arch0_eng.cpr \
    -o /tmp/sx --pattern '*missav/1.pat'
# the host test does the decompress + validation:
nix develop -c make -C tests fixtures/savegame/1.pat fixtures/savegame/Tut0.pst
nix develop -c make -C tests run          # test_savegame: 39/39
```

Fixtures are gitignored (game bytes; `make -C tests fixtures` regenerates); the
real-fixture block skips when absent.

> 📍 Codec `lzss_decompress@0x6387e0` (wrapper `archive_decompress@0x54c480`; tables
> `0x6c7b68`/`0x6c7bcc`). Chain: `ui_load_start_game@0x4335b0` → header `save_game_read_header@0x547be0`
> @ 0x547be0 + loader `save_game_load@0x5476e0` → deserializers `save_state_read@0x549f40`
> @ 0x549f40 (`.pat`) / `stats_read@0x54da60` (`.pst`). Port: `src/savegame.{c,h}`,
> `tests/test_savegame.c`. Quirk #90. Refs: `p3-lib/p3-rou` (codec cross-check),
> `p3modding.github.io/.../rou.md`.


## The compressor — `archive_compress@0x54c410` → `lzss_compress@0x6381e0` (PORTED, 2026-11-15)

The save writer `save_game_write@0x5472f0` packs its `sizer`-many bytes with `archive_compress@0x54c410(src, dst, len)` into a `len + 4`
buffer and writes the returned count — the file is exactly the compressor's output. `archive_compress@0x54c410` mallocs two work
tables (0x40000 = 0x10000 head dwords, 0x17e8 = 510 nodes × 12) and calls `lzss_compress@0x6381e0`, hand-written asm
(pusha / popa, register arguments, globals 0x6c7b20..0x6c7cb8):

- **Hash chains, a 510-position window.** One chain per u16 key `in[i] | in[i+1] << 8` (exact, no collisions); every
  input position is inserted once, in order, at its chain's head (`0x638434`); after 510 inserts the ring slot's old
  node — the oldest, a chain's tail — is unlinked first. Distances therefore stay ≤ 509 = the type-7 maximum.
- **A token at i** (`0x6384d4`): if `in[i] == in[i+1]` and at least 3 equal bytes follow on, a literal + a
  distance-0 copy of the run (no chain search). Else the chain walk: each candidate already matches 2 bytes; extend;
  a candidate reaching the input's end is taken at once; otherwise the FIRST longest wins (strictly longer replaces).
  No chain → a literal. No length cap. The caller inserts every position the token covers.
- **Encoding** = the decoder's inverse: distance `d = i − src − 1` → type t by ranges 1/5/13/29/61/125/253, value
  `((d − (2^(t+1) − 2)) << 4) | t << 1 | 1` in 5 + t bits; length − 2 as all-ones groups of e = 2, 3, … bits (the mask
  table 0x6c7bcc = 2^e − 1, 32 entries). Bits LSB-first into 32-bit words (`0x638728`).
- **Stored fallback:** `len < 16`, or a word store that brings the output to ≥ `len` bytes — the bit writer then
  rewrites its caller's return address to `0x63826c` (header `−len` + the raw bytes). The final partial word is always
  stored, a zero word when the cursor sits on a boundary. The first word is the header (`len`, 32 bits).

**Verified offline** (`tests/test_savegame.c` `test_recompress`): every in-game save of the scenario corpus
(`make -C tests ww-fixtures`: 167 `.pat` + 167 `.pst`, all compressed, ratios 0.05–0.50) decompressed and re-packed
byte for byte. `tests/test_worldwrite.c` now also packs the port's writer output: all 167 `.pst` FILES equal
retail's (the one slack byte past the stream is retail's uninitialized malloc byte, taken from the file); no `.pat`
can, since each holds bytes the loader re-derives (quirk #110) that the reader's image does not carry. Port:
`savegame_compress` in `src/savegame.{c,h}`.

## Campaign saves in the corpus (probe wave 7, 2026-11-14)

`save:d5ccb360e8f2` (`save/Kam/`): advancement, flying, reorg, harvest, fire, fire0 — loaded back by rd-missions-load-1/2.
- **AI-trader objects** (`u32(u32(0x6df270) + T*0x1024 + 8)`, 0 = none): Reorganisation — Visby (town 16, +0x3a 0,
  +0x21e 10: the `0x627ad0` building walk runs and finds buildings 117 / 138 / 189, types 56 / 56 / 55, owner byte 0xfe);
  Poor Harvest — Gdansk (18; +0x3a 1187; buildings 56 / 20 / 1) and Riga (20; +0x3a 1620; 39 / 20 / 9), owner byte 0xff,
  types 55 / 56. The free games, advancement, flying and Fire have none. Building owner / type: `u8(u32(town+0x75c) + i*8
  + 2)` / `+3`, count `u16(town+0x776)`.
- The flying trader is a different map: 21 towns (Lübeck = 7), 34 merchants, the player = 33. The others: 24 towns, 37.
- Tutorial worlds cannot be saved (Save / Load greyed in Options).
