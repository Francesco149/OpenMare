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

A save/scenario is loaded by one orchestrator, `FUN_004335b0` (the
`FUN_00498760` new-game path's twin — [`save-load.md`](save-load.md) §Orchestration).
It reads a **descriptor header** then the **game state**, both out of the CPR
container (`DAT_006dccc8`) via `arc_CreateMemMapped`:

```
FUN_004335b0  (load orchestrator; post-load sim-state bring-up)
  ├─ FUN_00547be0(name, dst, type)   header/descriptor reader  (.pat, member 1)
  └─ FUN_005476e0(name, …, type)     the STATE loader:
       ├─ member <prefix>\<name>.pat  → FUN_00549f40(buf, type)   main state
       └─ member <prefix>\<name>.pst  → FUN_0054da60(buf)         second half
```

Every one of those members is a **codec stream** — `FUN_00547be0`/`FUN_005476e0`
`arc_CreateMemMapped` the member, read its 4-byte length header, and (if
compressed) `malloc(len & 0x3fffffff)` + `FUN_0054c480` → **`FUN_006387e0`**
(the codec, ported here) before handing the decompressed buffer to the
deserializer. `FUN_0054c480` is a thin wrapper (sets `[0x6c7b20]=src`,
`[0x6c7b24]=dst`, calls `FUN_006387e0`).

### Member naming (the `<prefix>\<name>.<ext>` scheme)

Both readers build the member name from a **save-class prefix**, the base name
(≤ 0xc chars), and a **suffix** — retail string globals:

| `type & 0xff` | prefix (`FUN_00547be0`/`FUN_005476e0`) | class |
|---|---|---|
| 0/1/2 | `Save_Mehr\` | multiplayer |
| 3 | `Save_Ein\` | single-player (*Einzelspieler*) |
| 4 | `MISSAV\` | mission / scenario |
| 5 | `Save_Kam\` | campaign (*Kampagne*) |

Suffixes: header read `.pat` (`DAT_006c38fc`); state loader member 1 `.pat`
(`DAT_006c38c0`), member 2 `.pst` (`DAT_006c38c8`). So a mission slot `tut1` is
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

## The container codec — `FUN_006387e0` (PORTED)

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

(The state loader `FUN_005476e0` reads the header a second time for its own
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

## The two record deserializers — scoped for next session (NOT yet ported)

With decompression solved, the decompressed `.pat`/`.pst` buffers are readable
ground truth. The two deserializers are a **sequential walk of length-prefixed
sub-blocks**, each `FUN_0063a790(dst, cursor, n)` = a memcpy that advances the
cursor; a sub-decoder then consumes its block and returns the next cursor. This
is a multi-session tree — port one sub-decoder at a time, each over
[`economy-records.md`](economy-records.md)'s field maps, validated against the
decompressed fixture.

**`FUN_00549f40(buf, type)` — the `.pat` main state** (975 B). Order:

1. version `u16` (`buf[2..3]` via a 4-byte read `>> 0x10`); a version-gated
   global-state header into the game-state singleton `DAT_006cc3e8`
   (`< 0x76` → 0x28 B, `< 0x7a` → 0x3c, else 0x4c — the same ladder as the
   descriptor `FUN_00547be0`, cf. the `.tow` version ladder quirk #38);
2. a chain of length-prefixed sub-blocks (each `FUN_0063a790(&len,cur,4)` then a
   decoder returning the advanced cursor): **`FUN_0052fb60(cur, ver)`** (the
   first + version-gated — the likely **towns/economy** array, stride `0x9f8`),
   then `FUN_00504230`, `FUN_004d6350`, `FUN_004d4bc0`, `FUN_004d81e0(·,ver)`,
   `FUN_00611ae0(·,ver)`, `FUN_00511e30(·,ver)`;
3. a per-merchant walk (`FUN_005303c0`) over each merchant's ship list in the
   **SHIPS** array (`DAT_006dd7a4`, stride `0x180` — [`ships-convoys.md`](ships-convoys.md))
   calling `FUN_005131b0` (ship post-load fixup).

**`FUN_0054da60(buf)` — the `.pst` second half** (911 B) — same length-prefixed
shape (`FUN_0054ca20` merchant-record ctor + a `0x50020000` length bias on the
first block); the `.pst` is pure binary (no ASCII), i.e. the record arrays. Read
it when its first sub-block is picked up.

The natural first chip is **`FUN_0052fb60`** (the towns/economy block): decode it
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

> 📍 Codec `FUN_006387e0` @ 0x6387e0 (wrapper `FUN_0054c480` @ 0x54c480; tables
> `0x6c7b68`/`0x6c7bcc`). Chain: `FUN_004335b0` @ 0x4335b0 → header `FUN_00547be0`
> @ 0x547be0 + loader `FUN_005476e0` @ 0x5476e0 → deserializers `FUN_00549f40`
> @ 0x549f40 (`.pat`) / `FUN_0054da60` @ 0x54da60 (`.pst`). Port: `src/savegame.{c,h}`,
> `tests/test_savegame.c`. Quirk #90. Refs: `p3-lib/p3-rou` (codec cross-check),
> `p3modding.github.io/.../rou.md`.
