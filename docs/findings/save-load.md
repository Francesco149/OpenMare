# Binary save / scenario world load (M2)

Covers `Patrician3.exe` (ImageBase `0x00400000`). Resolves the long-open M2
question — *"the binary save deserializer is NOT in the decompiled INI loaders;
locate the town/ship/world binary reader"* (archive/ROADMAP.md M2, PROGRESS 2026-05-26).

The deserializer was located by **live `arc_*` file-trace** (`frida_capture.py
--arc-file-trace`, added this session) replaying `traces/new_game.jsonl`
(`MAIN_MENU@1 → SUBSCREEN@216 → INGAME@339`), then cross-checked against the
static decompile. The world is loaded in a burst at **engine frames 336–337**,
right before the `INGAME` anchor.

> **Method caveat (cite when reading the caller chains):** the open-site
> back-traces come from `Backtracer.FUZZY`, which scans the stack for
> return-address-shaped values and **emits false frames past the first 1–2**.
> The *immediate* caller (the function that calls `arc_file_open@0x402760`) is always
> real — it matches the static decompile exactly. Deeper frames were each
> **re-verified against static callers** (`grep` the decompile) before being
> asserted here. One FUZZY frame (`ui_view_set_visible@0x4b21a0`, actually the view
> visible-flag setter, `findings/main-menu-scene-state.md`) was a false
> positive and is excluded. See engine-quirks #32.

## The read API — a `CArcFile` over `Archiver.dll`

All binary game data is read through one tiny reader class (vtable
`PTR_LAB_0066a7dc`), built on the **`Archiver.dll`** exports (the same DLL the
CPR loader uses — `src/arc.c`, `findings/cpr-archives.md`):

| wrapper (EXE)   | `__thiscall` on `this`=CArcFile | calls (`Archiver.dll`) | role |
|-----------------|----------------------------------|------------------------|------|
| `arc_file_init@0x402740`  | `this->vtbl=0x66a7dc; this[+4]=0`| —                      | ctor |
| `arc_file_open@0x402760(name, mode)` | `this[+4] = arc_CreateFile(g_archive@0x6dccc8, name)` — **`mode` discarded** (quirk #36) | `arc_CreateFile` | open |
| `arc_file_read@0x4027a0(dst, n)`     | `arc_Read(this[+4], dst, n)`     | `arc_Read`    | read `n` bytes |
| `arc_file_length@0x402860()`           | `arc_FileLength(this[+4])`       | `arc_FileLength` | file length |
| `arc_file_close@0x402780()`           | `arc_ReleaseFile(this[+4])`      | `arc_ReleaseFile` | close |
| `arc_file_dtor@0x402750`  | dtor (calls close)               | —                      | dtor |

`this[+4]` is the archive file handle. `g_archive@0x6dccc8` is the active CPR
container (created in `archive_open@0x4bc880`). So **save/scenario files are read out of
the CPR archives via the same container as every other asset** — there is no
separate on-disk `.sav` parser; the "save" *is* a set of binary members in the
archive (plus the live game state serialized to the same town-file shape).

`arc_*` live at thunk VAs `0x6389a0`+ (`jmp [Archiver.dll IAT]`); hook the DLL
exports directly (`--arc-file-trace` does).

**PORTED 2026-06-02** — the wrapper now lives in `src/arc.c`/`arc.h` as
`arc_file` (the `{handle}` object) + `arc_file_init/open/length/read/close`
(1:1 with the table) plus `arc_read_member(container, name, &buf, &len)`, the
whole-file idiom every M2 reader runs (`open → length → malloc → read →
close`). `arc_load` now resolves all **seven** Archiver.dll exports (the three
container ops + these four file ops); the drop-in reads through
`main.c`'s `g_sgl_archive` (its port of `g_archive@0x6dccc8`). Signatures pinned
against the export disasm: `arc_CreateFile(container, name)` is **2-arg** —
the `0x8000` "mode" the engine passes to `CArcFile::Open` is dropped by the
wrapper and never reaches the archive (quirk #36). Distinct from
`cpr_read_whole` (`cpr.h`), which opens one `.cpr` by filesystem path; this
reads by name through the *container*, so patch CPRs overlay base ones.
Binding-only glue (like `cpr.c`), so no host test — validated by the faithful
port + a clean PE build of both targets. The **path build** (`"%s/%u.%s"`,
forward slash — see `.town`/`.spawn` sections) stays with its caller, so it
lands with the `town_view_load_town_map@0x58eb30` orchestrator port, not here.

**Live integration — DONE (2026-06-02 pm20).** `src/worldload.{c,h}` +
`main.c`'s `--load-town N` flag feed all the ported decoders live through
`g_sgl_archive`, proving the read+decode chain against the real CPRs (town 0:
128×226 / spawn [17,15,1,10,18] / nodes [24,3,3,1,29] / navmap 640×472 N=350 /
.tow 128×226 — identical to the fixture ground truth). Still TODO: the
engine-state tail (`0x6de4e0` remap, scroll/camera) and the scrollmap
render.

**Member-name normalization (confirmed live, pm20).** The names below are
written as the trace *rendered* them (`iso\towns/N.town`, `NavData\…`), but the
CPR index actually stores them **all-backslash, lowercase dir**
(`iso\towns\0.town`, `navdata\nav_matrix.dat` — verify with `cpr.py list`).
Retail's loader formats the **forward-slash, dir-as-coded-case** form
(`%s/%u.%s` @ 0x6c4d04 → `iso/towns/0.town`) and reads them fine, and the live
`--load-town 0` run resolved those forward-slash names directly (the backslash
fallback in `worldload.c`'s `read_member` never fired). So `arc_CreateFile`
(Archiver.dll) normalizes **both** `/`↔`\` and case — a useful invariant for
every future member read: build names the natural (forward-slash) way and the
archive layer finds them.

## World-load file set (frames 336–337, immediately before `INGAME`)

Grouped by deserializer (immediate caller of `arc_file_open@0x402760`, **static-verified**):

| file(s)                                   | bytes | deserializer (direct caller)          | what it is |
|-------------------------------------------|------:|----------------------------------------|------------|
| `iso\towns/N.town`                        | 231 KB (1 read) | `town_view_load_town_file@0x58e8c0` ← `town_view_load_town_map@0x58eb30` | **iso terrain grid** (2 tile layers) |
| `iso\towns/N.spawn`                       | 528 B | `town_view_load_town_map@0x58eb30` (+0x26d)                 | zone/spawn record lists |
| `iso\towns/N.nodes`                       | 2.7 KB| `town_view_load_town_map@0x58eb30` (+0x354)                 | path-graph adjacency |
| `NavData\nav_matrix.dat`                  | 302 KB| `nav_load@0x444d30` (+0x9f)                  | sea-nav grid (W×H bytes) |
| `NavData\matrix_int.dat`                  | 735 KB (122 500 reads) | `nav_load@0x444d30` (+0x1df)   | nav-point matrix (W×W ×6-byte, read cell-by-cell) |
| `NavData\nav_vec.dat`                     | 1.4 KB| `nav_load@0x444d30` (+0x140)                 | nav vector |
| `iso/towns/stadtplatzNN.tow` ×24          | 29 KB ea | `town_map_load_tow@0x4f9b40` ← `town_init_map@0x51e8d0`      | per-town square building layout |
| `missions_addon/NNNN.p2m` ×66             | ~700 B ea | `mission_script_load@0x5116f0` ← `mission_groups_start@0x511270`    | mission/event scripts |
| `iso\let\*.let` ×900+, `iso\lcr\*.lcr` ×370+ | tiny | `town_view_load_tiles@0x589360` (generic ISO asset)  | building/sprite cel descriptors |
| `scripts/*.ini` (scrollmaps/iso/screengame/animation/…) | — | `FUN_0063xxxx` INI path | config (already mapped, M-strings) |

`N` is the town/scenario index (`0` for the single-game default). 24 town
squares = the Hanseatic cities. The whole burst fires under the new-game
orchestrator (below).

## The `.town` format (terrain grid) — `town_view_load_town_file@0x58e8c0`

Reads the **entire file in one `arc_Read`** into a heap buffer, then parses
in-memory (no seeking). Layout:

```
off 0   u16   tag/version
off 2   i32   width  W
off 6   i32   height H
off 10  cell[W*H]   layer 0     (4 bytes/cell, copied verbatim)
        cell[W*H]   layer 1     (4 bytes/cell)
        i32  field_a   (→ param_4)     map origin / count
        i32  field_b   (→ param_5)
       [i32  field_c   (→ param_6)]    only if bytes remain;
       [i32  field_d   (→ param_7)]    both forced 0 when town index > 0xC0
```

Each cell is a verbatim 4-byte record (the decompiler splits the copy into
`u16 + u8 + u8`, but it is `dst[0..3] = src[0..3]`) — most likely
`{u16 tileId, u8, u8 flags}`. Two layers (ground + overlay). Caller
`town_view_load_town_map@0x58eb30` allocates a **third** `W*H*4` grid (`[ECX+0xc310]`, zeroed) as
the runtime overlay, and stores `W → [ECX+0xc314]`, `H → [ECX+0xc318]`.

**Confirmed against a real `0.town` (2026-06-02).** Dumped from
`p2arch0_eng.cpr` (offset `0x08fa0220`, 231 450 B → `tests/fixtures/town/0.town`,
sha256 `ea4c496c…21fa`) and parsed:

| field | value |
|---|---|
| `tag` (off 0) | `0x0100` (read by us for completeness; retail never reads it) |
| `W` (off 2)   | **128** |
| `H` (off 6)   | **226** (`W·H = 28 928` cells) |
| trailer       | 16 B = `field_a=67, field_b=74, field_c=0, field_d=0` |

`(231450 − 10 − 16) / 8 = 28 928 = 128 × 226` ✓ (header 10 + two 4-byte layers +
16-byte trailer). Sample cells: `layer0[0] = 0x00000142` (tile id `0x142`);
`layer1[3] = 0x01000000` (the only non-zero in the first row of the overlay
layer — `flags = 1` under the inferred `{u16 tile, u8, u8 flags}` split).
`field_a/_b` (67, 74) look like a map origin / centre.

**Ported (2026-06-02):** `src/town.c` / `src/town.h` (`town_parse`) — the pure
parse over an already-read buffer; host-tested against the real fixture +
synthetic edge cases (`tests/test_town.c`, 33 checks). The file-I/O plumbing
(CArcFile path build + read) and the grid-reuse / runtime third-layer
bookkeeping (`town_view_load_town_map@0x58eb30`, below) land with the world-load orchestrator port.

### `.spawn` / `.nodes` (record lists) — `town_view_load_town_map@0x58eb30`

Both are read whole, then walked as a sequence of variable-length records
keyed by a small id. **The two files have *different* formats** — `.spawn`
is flat, `.nodes` is one level deeper.

> **Correction (2026-06-02, pm15):** the original pm13 writeup claimed both
> files shared one flat format and mapped `.nodes`→`0xc69c` / `.spawn`→
> `0xc670`. That prose was **backwards** — it contradicted this doc's own
> trace annotation (`+0x26d` reads `.spawn`, `+0x354` reads `.nodes`). Both
> formats are now **confirmed byte-for-byte** against the real extracted
> files, which settles it: the *first* read block (`+0x26d`, the flat one,
> tables `0xc688`/`0xc69c`) reads **`.spawn`**; the *second* (`+0x354`, the
> nested one, tables `0xc658`/`0xc670`) reads **`.nodes`**. The tables and
> the files line up exactly opposite to the old prose. Verified by extracting
> both and parsing under each candidate format — each file parses cleanly to
> EOF under exactly one (spawn↔flat, nodes↔nested) and overruns under the
> other.

**`.spawn` — flat** (read at `+0x26d`):

```
repeat until EOF:
   i32 id
   i32 count
   { i32 a, i32 b } × count          // 8-byte entries
```

stored per id: `count` at `[ECX+0xc688 + id*4]`, pair-array ptr at
`[ECX+0xc69c + id*4]` (5 id slots). The `(a,b)` pairs look like spawn-point
`(x,y)` coordinates (the `b` column is monotonically increasing within a
bucket — a sorted Y). **Confirmed against `iso\towns\0.spawn`** (528 B,
sha256 `36680dff…2736`): 5 buckets, ids `0..4`, counts `17,15,1,10,18`
(`5×8 + 61×8 = 528` ✓). Bucket 0 first pair `(32,45)`, last `(76,206)`.

**`.nodes` — nested** (read at `+0x354`):

```
repeat until EOF:
   i32 id
   i32 node_count
   ( i32 pair_count; { i32 a, i32 b } × pair_count ) × node_count
```

stored per id: `node_count` at `[ECX+0xc658 + id*4]`, node-array ptr at
`[ECX+0xc670 + id*4]` (6 id slots), where each node is an 8-byte
`{u32 pair_count, ptr}`. Each node carries its own `(a,b)` neighbour list —
this is the town path-graph adjacency. **Confirmed against
`iso\towns\0.nodes`** (2704 B, sha256 `3fb537dd…0a92`): 5 buckets, ids `0..4`,
node_counts `24,3,3,1,29`. Bucket 0 node 0 has 6 pairs, first `(2193,10)`.

For `id==4` only, `town_view_load_town_map@0x58eb30` additionally allocates a `node_count`-byte
flag array at `[ECX+0xc59c]` and sets **every byte to 1** as it walks — a
runtime "active" bitset initialised all-on, *not* data from the file
(engine-quirks #35). `0.nodes`'s id-4 bucket has 29 nodes → a 29-byte all-1
flag array.

**Ported (2026-06-02, pm15):** `src/townrec.c` / `src/townrec.h`
(`spawn_parse` / `nodes_parse`) — the two pure walks over already-read
buffers, in file order, host-tested against both real fixtures + synthetic
edge cases (`tests/test_townrec.c`, 65 checks). The CArcFile read, the
id-indexed table scatter, the id-4 flag array, the third overlay grid, and
the scroll-origin math are the orchestrator's job and land with the
`town_view_load_town_map@0x58eb30` world-load port.

### Navmap `.dat` files — `nav_load@0x444d30` (PORTED 2026-06-02 pm18)

The sea-navigation map loader. Member paths are resolved out of
`./scripts/scrollmaps.ini`, section `Navmap%u` (key 0 = base map), via
`ini_read_string@0x4be060` (an INI-keyed path resolver writing into the 4 KB global
`g_ini_text_buf@0x6dbb58`); the three CArcFile reads then run over the active container
(`g_archive@0x6dccc8`). Read order is **fixed** — matrix → vector → point-matrix —
because the point-matrix's dimension comes from the vector header:

| INI key (scrollmaps.ini) | member             | format (`0.*` world) |
|--------------------------|--------------------|----------------------|
| `Navigationsmatrix`      | `navdata\nav_matrix.dat` | `u16 W=640, u16 H=472`, then **W·H bytes** (1 B region id per cell). Read `(filelen-4)` into a `W·H` buffer. |
| `Navigationsvektor`      | `navdata\nav_vec.dat`    | `u16 N=350, u16 (ignored)`, then **N × u32** nav-point cells. Read `(filelen-4)` into an `N·4` buffer. The 2nd header u16 is read into a scratch local and **discarded** (always 0). |
| `Navpointmatrix`         | `navdata\matrix_int.dat` | **no header**: `N×N` cells, each **6 packed disk bytes** (`u32 a, u16 b`), read **cell-by-cell** into 4-byte-aligned **8-byte slots** (122 500 = 350² six-byte `arc_Read`s — the only element-at-a-time file, hence the outsized read count, quirk #33). |

The `nav_vec` cell (`u32`) is plausibly a packed `y·W + x` cell index of the
nav-point's grid location; the `matrix_int` cell's `a`/`b` split is inferred
from the 8-byte aligned slot + 6-byte read (the self-diagonal `a` are all 0 →
`a` plausibly a cost/distance, `b` a next-hop/flag). Semantics unconfirmed; the
port copies the bytes verbatim into the right shapes either way.

**Navmap-object field map** (retail `in_ECX` offsets → `src/navmap.h` fields):

| retail off | field        | what |
|------------|--------------|------|
| `+0x04`    | `matrix`     | `navcell_t**` — N row pointers, each → N 8-byte cells |
| `+0x0c`    | `vec`        | `uint32_t*` — N nav-point cells |
| `+0x14`    | `grid`       | `uint8_t*` — W·H region bytes |
| `+0x18`    | `width`      | `uint16_t` nav_matrix W |
| `+0x1a`    | `height`     | `uint16_t` nav_matrix H |
| `+0x1c`    | `n_points`   | `uint16_t` nav_vec N (drives matrix_int dims) |
| `+0x28`    | `ready`      | `uint8_t` success flag, set 1 at the end |

**Ported:** `src/navmap.c` / `src/navmap.h` — the three pure parsers
(`nav_matrix_parse` / `nav_vec_parse` / `matrix_int_parse`) over already-read
whole-file images + `navmap_load` orchestrator (fixed read order, fully-freed
fail paths) + `navmap_free`. The INI-keyed path resolution (`ini_read_string@0x4be060`) and
the CArcFile reads are the integration's job (`src/arc.c` provides the read
primitives). matrix_int's per-cell read is byte-identical to a strided walk of
the contiguous whole-file image, so we read it whole too. Host-tested against
the real `0.*` navdata triplet + synthetic edges (`tests/test_navmap.c`, 54
checks); the two cell pad bytes (indeterminate in retail — `0x64f7b9` is plain
malloc) are zeroed in the port (documented deviation, quirk #37).

### `.tow` town-square layout — `town_map_parse@0x4f9770` (PORTED 2026-06-02 pm19)

The per-town **town-square** ("Stadtplatz") building-layout records:
`iso/towns/stadtplatz%.2u.tow`, one per town (00..254). The loader
`town_map_load_tow@0x4f9b40` (← `town_init_map@0x51e8d0`) opens the member via CArcFile, reads it
whole, then calls the **version-gated record parser** `town_map_parse@0x4f9770` with the
version constant **`0x85`**. All `.tow` files are 29 028 B: a 100-byte header +
a **W·H = 128×226 = 28 928-byte cell grid** (1 B/cell — same dims as the town's
`.town` terrain grid).

`town_map_parse@0x4f9770` is shared by **four** call sites; the other three (the
`FUN_005156xx` / `FUN_0058xxxx` record-list readers) pass `version` as a
runtime value. The format embeds a version/record-size byte and **older
variants omit trailing header fields** — the parser walks a version ladder:

| `version` | header bytes (grid offset) | what differs |
|-----------|----------------------------|--------------|
| `< 0x69`  | `0x4c` (no `tail1` at end) | a 2-byte field at `+0x64` read early from `buf+0x28`, **duplicated** into `+0x66..0x67`; then the cursor skips `0xc`. |
| `0x69..0x7b` | `0x44`                  | `hdr3` reads only 16 B (upper 16 left `0xff`); `hdr4` left all-`0` (both from the `memset` defaults). |
| `0x7c`    | `0x4c`                     | as above **plus** `hdr4` reads 8 B (upper 8 left `0`). |
| `>= 0x7d` | `0x64` (the `.tow` case)   | full blobs: `hdr3` 32 B, `hdr4` 16 B. |

(`version < 0x69` and `version > 0x68` partition every value, so the `+0x64`
`tail1` field is written by exactly one path — no conflict — see quirk #38.)

**Square-object field map** (retail `in_ECX` offsets → `src/tow.h` fields). The
record is embedded at `+0x6f4` in the larger town object `town_init_map@0x51e8d0`
pre-zeroes, so retail's `this+0x68` grid pointer is that object's `+0x75c`:

| retail off | field   | what |
|------------|---------|------|
| `+0x00`    | `valid` | `uint32_t` set to 1 by the parser |
| `+0x04`    | `width` | `uint32_t` W |
| `+0x08`    | `height`| `uint32_t` H |
| `+0x0c`    | `hdr0`  | `u8[8]` opaque header blob (verbatim) |
| `+0x14`    | `hdr1`  | `u8[8]` opaque |
| `+0x1c`    | `hdr2`  | `u8[16]` opaque |
| `+0x2c`    | `hdr3`  | `u8[32]` opaque (older versions: partial + `0xff` fill) |
| `+0x4c`    | `hdr4`  | `u8[16]` opaque (older versions: partial + `0` fill) |
| `+0x5c`    | `tail0` | `u8[8]` opaque (always read) |
| `+0x64`    | `tail1` | `u8[4]` opaque (version-dependent source) |
| `+0x68`    | `grid`  | `uint8_t*` — W·H cell bytes |

The `hdrN`/`tailN` blobs are opaque metadata — they read as index/price lists
with `0xff` sentinels (e.g. `0.tow`: `hdr2 = 56 32 3e 33 51 3b 45 3f 4b 47 ff×6`);
the port copies them verbatim and only the W·H `grid` is interpreted.

**Ported:** `src/tow.c` / `src/tow.h` — `tow_square_parse(out, buf, len,
version)` (the full version ladder; returns bytes consumed so the chained
record-list callers advance correctly) + `tow_square_free` + the pure path
helper `tow_member_path`. The CArcFile read and retail's index→0 path fall-back
(`town_map_load_tow@0x4f9b40`) are the integration's job. Defensive deviation (house style):
retail trusts the archive size and reads W·H past the header unchecked — we
reject (return 0, leaving a zeroed object) any buffer too short for the
version's header or its declared grid. Host-tested against the real
`stadtplatz00.tow` + synthetic edges across the whole version ladder
(`tests/test_tow.c`, 46 checks).

### World-load camera/scroll tail — `town_view_load_town_map@0x58eb30` engine-state half (PORTED 2026-06-02 pm21)

The data half of `town_view_load_town_map@0x58eb30` (the three-member decode + table scatter) is
`src/world.c`. Everything *after* the grid is assembled — the camera placement
— is the **engine-state tail**. Its pure arithmetic is now ported to
`src/worldcam.c` (host-tested, `tests/test_worldcam.c`, 30 checks); only the
live screen push stays with the render.

What the tail does, in order (success branch of `0x58eb30`):

1. **Town-index remap** (`0x58eb44`, also at `0x58f1c0`): raw selector →
   member index. `0xff` passes through; `(raw&0x7f) < 0x6de4b0` →
   `0x6de4e0[raw&0x7f] | (raw&0x80)`; else a state-derived fallback
   `0xfe - (this[0xf]&3)` (quirk #39). → `worldcam_resolve_index`.
2. **Visible-tile span** across the viewport, both axes. X is a plain ceil;
   Y compares the truncated ratio against *2×* itself (quirk #40). The same
   span is recomputed inside the scroll setter `town_view_set_scroll@0x590ae0`, so our port is
   the single source of truth. → `worldcam_visible_tiles`.
3. **Initial scroll origin** from the town centre cell — the `.town` trailer
   words `field_a`/`field_b` (retail `local_20`/`local_1c`): `req = centre -
   visible/2`. → folded into `worldcam_place`.
4. **Clamp + even-row snap** (pure core of `town_view_set_scroll@0x590ae0`): clamp X to
   `[0, grid_w-vx]`, Y to `[0, grid_h-vy]` (retail's `hi-1 <= req` upper test),
   then snap Y down to an even row (the `& 0x80000001` sign-correct parity
   dance). → `worldcam_clamp_scroll`.
5. **Map pixel extents** `this+0xc31c = tile_w*grid_w`,
   `this+0xc320 = (grid_h>>1)*(tile_h+1)`. → `worldcam_extents`.

**Scroll-origin datapoints (the row-44/47/48 reconciliation, updated pm41):**
deriving from the town centre (row 67, col 74) via `worldcam_place` lands
**row 44 / col 59**. The pm26 LIVE ground-truth capture sat at **row 48**
(the old `SCROLL_ROW` hardcode — likely a user-nudged view, not the load
state). The trace-studio `ingame-panel` session (2026-06-10) measured retail's
**fresh new-game** scroll by phase correlation against the
`new_game.jsonl`→INGAME capture: **row 47 / col 59**, pixel-exact (residual
dx=dy=0). So the derivation is 3 rows off the real fresh-game placement —
col exact, row provenance still unexplained (the centre row the derivation
uses, or the even-row snap, hides a +3). `--scroll-cell R,C` (main.c) now
overrides the origin per run; the studio spec pins 47,59.

> **The Y half-span is the bug — disassembled (pm65, static, `town_view_load_town_map@0x58eb30`
> @ 0x58ec6e–0x58ecf5).** The initial-scroll success branch computes the requested
> origin as `req = centre − halfspan`, but the X and Y half-spans use **different
> formulas**:
> - **X (matches `worldcam_place`):** `vx = ceil((vp_w+half_w)/tile_w)`; `req_x =
>   Xcentre − vx/2`. Town-0: `vx=30`, `req_x = 74 − 15 = 59`. ✓ col exact.
> - **Y (does NOT match):** `req_y = Ycentre − (ceil(2·(vp_h+half_h)/(tile_h+1)) >> 1)`.
>   Town-0: `r=993/22=45.14`, `ceil(2r)=91`, `halfspan = 91>>1 = 45`. `worldcam_place`
>   instead reuses the **clamp's** `vy/2` (`vy=46` from `worldcam_visible_tiles`, the
>   `town_view_get_visible_rows@0x593b70` visible-rows formula) → halfspan **23**, not 45. So `worldcam_place`
>   ports the X centring for Y; the engine doubles-then-halves in Y (the iso grid is
>   doubled in the row direction). The X path has no doubling.
>
> So worldcam's `44` (= `67 − 23`) lands near the live `48` only because **two errors
> partially cancel**: the half-span is too small (23 vs 45, +22) and the centre is too
> small (`field_b=67` vs the engine's effective Ycentre, −26 → net −4). Fixing only the
> half-span gives `67 − 45 = 22` (worse). **Both** must be fixed together:
> 1. Y centring half-span → `ceil(2·(vp_h+half_h)/(tile_h+1)) >> 1` (a new
>    `worldcam`-internal computation, distinct from `worldcam_visible_tiles`).
> 2. The **centre** is almost certainly **not** the `.town` trailer (67,74) — for
>    `req_y = Ycentre − 45 = 48` the engine's `Ycentre` ≈ **93**. The finding already
>    flagged the real centre as `0x6de508[town]+0x800` (town record), assumed-but-
>    unconfirmed to coincide with the trailer. **Next-session capture:** extend
>    `dumpScrollmapGeom` to read `0x6de508[*(scrollmap+0xc324)]+0x800` (+ the
>    **load-time** `vp_h`, which may differ from the live 982 at `town_view_load_town_map@0x58eb30` time),
>    then host-test `worldcam_place` against the real (centre, half-span). Until then,
>    the hardcoded `48` is correct for town-0 and the studio retail is at 48, so parity
>    is unaffected — this only blocks deriving the framing for *other* towns. (Not
>    changing `worldcam_place` now: the half-span fix alone regresses the one datapoint.)
>
> **Update 2026-11-16:** the half-span is now retail's. `worldcam_visible_tiles`'s Y was
> itself the misread (quirk #40, corrected): retail's `vy` is `ceil32(2r)` at all three
> sites, so `worldcam_place`'s `vy / 2` IS the loader's `ceil(2r) >> 1`; oracle-verified
> (`rhost.py oracle worldcam_rows` / `worldcam_scroll`, 1M each, 0 mismatches). For
> town-0 that gives `67 − 45 = 22` against the live 48, so the **centre** (item 2) is
> now the one open error; `worldrender.c` keeps its hardcoded 48 until it is read.

Viewport geometry (retail `this+0x2c/0x30` viewport px, `+0x510/0x514` tile
px, `+0x4d0/0x4d4` half-tile px) is the live SGL scrollmap object's runtime
state — zeroed in its **reset/init `town_view_reset@0x587530`** (see below) and set up
per-scrollmap during the screen bring-up. The port takes it as a
`worldcam_viewport_t` the caller fills; **sourcing it live is the render
integration's job** (M2 #1), which needs the visual session anyway. The
stateful remainder of `town_view_set_scroll@0x590ae0` — the move-detection early-out
(`this+0xc640/c644/c648/c64c`), the render pixel-origin fields
(`this+0xc650/c654`), and the screen push (`screen_add_dirty_rect@0x4b9650`) — also lands with
the render. The `this+0xc324` member-handle churn (`town_view_leave_town@0x58b490`) and the
no-`.town` fallback (`town_view_load_fallback@0x58b680`) are the remaining engine-state odds and
ends, not camera math.

### Scrollmap-screen object — bring-up map (RE 2026-06-02 pm22)

The render's true entry is **`town_view_enter_town@0x58a4f0`** — the *switch-to-town*
orchestrator (think `SwitchToTown(townSel, force, doFade, skipDlg, recentre)`),
not a bare "`worldcam_place` + blit". Its flow, town-changed branch
(`this+0xc628 != 0x6dfc14` gen-counter, or `this+0xc324 != townSel`):

1. teardown the previous town (`town_view_leave_town@0x58b490`), push the current scroll, set
   `this+0xc324 = townSel`;
2. **`town_view_load_town_map@0x58eb30`** — the world-load (the M2 decode chain we ported);
3. recompute the render pixel-origin `this+0xc650 = (xcell+1)*tile_w - half_w`,
   `this+0xc654 = (tile_h+1)*(ycell>>1) - half_h + tile_h`, push the screen
   rect via `town_view_place_ships@0x58ad30`, run the per-town subsystems
   (`town_view_place_market_people@0x598280`/`00595ca0`/…), clear the `+0xc1c4..+0xc304` overlay band to
   `0xff`.

The same-town `recentre` branch (`param_5`) is the pure camera placement we
already ported: it reads the live viewport fields, computes **visible-X** (ceil
of `(half_w+view_w)/tile_w`) and **visible-Y** via the helper
**`town_view_get_visible_rows@0x593b70`**, then centres with `town_view_set_scroll@0x590ae0(cx - vx/2, cy - vy/2)`.

Two helpers worth naming (both static-verified this session):

- **`town_view_center_on_cell@0x593a70(cx, cy)`** = `center_on_tile` — computes vx (ceil) + vy
  (doubling formula) inline, then `town_view_set_scroll@0x590ae0(cx - vx/2, cy - vy/2)`. This is
  *exactly* what `worldcam_place` models; the difference is `worldcam_place`
  also bakes in the clamp + extents, whereas retail's `town_view_set_scroll@0x590ae0` does the
  clamp and `town_view_enter_town@0x58a4f0`/`0058b680` set the extents.
- **`town_view_get_visible_rows@0x593b70`** = `visible_rows` — `vy = trunc(r)+1` unless `trunc(r)==2r`
  (`r = (half_h+view_h)/(tile_h+1)`). **This independently confirms quirk #40
  and the pm21 `worldcam_visible_tiles` Y is faithful** — the doubling
  comparison appears verbatim here *and* inline in `town_view_set_scroll@0x590ae0`, two
  independent sites agreeing with our port.
- **`town_view_scroll_step@0x58e440(dir)`** = the live arrow-key scroll stepper (`dir` ∈
  `{0x00,0x40,0x80,0xc0}` = up/right/down/left): bumps `+0xc640/+0xc644` by ±2
  / ±1 against the same visible-tile bounds, recomputes the render origin, and
  pushes via `screen_add_dirty_rect@0x4b9650`. The runtime counterpart to `worldcam_clamp_scroll`.

**LIVE GROUND TRUTH (Frida dump at INGAME, retail, 2026-06-03).** The six
"can't-derive-offline" fields, read off `g_town_view@0x6e51ac` the frame INGAME is
entered (new_game → 0.town/Lübeck; agent `dumpScrollmapGeom`, fires auto on
INGAME). Retail runs at **1280×1024**:

| field | offset | value | meaning |
|-------|--------|------:|---------|
| vp_x / vp_y | +0x14 / +0x18 | **0 / 42** | map viewport origin (px): below a 42px top bar |
| vp_w / vp_h | +0x2c / +0x30 | **996 / 982** | map viewport extent (px): right 284px is the UI panel (996+284=1280; 42+982=1024) |
| tile_w / tile_h | +0x510 / +0x514 | **34 / 21** | tile geometry — *confirms* iso.ini; NOT resolution-scaled |
| half_w / half_h | +0x4d0 / +0x4d4 | **17 / 11** | half-tile — confirms iso.ini DownVector |
| scroll_row / scroll_col | +0xc640 / +0xc644 | **48 / 59** | top-left visible cell (row, col) |
| origin_x / origin_y | +0xc650 / +0xc654 | **2023 / 538** | render pixel origin (used by the cursor/overlay blit) |
| grid_w / grid_h | +0xc314 / +0xc318 | **128 / 226** | = 0.town dims |

So the in-game framing at 1280×1024 is: **map = the rect (0,42)–(996,1024); UI =
the 42px top bar + the right 284px panel.** Back-solving the scroll
(`scroll = centre − visible/2`, `visible_x = ceil((half_w+vp_w)/tile_w) = 30`)
gives **centre row 67, col 59+15=74** — i.e. the `.town` trailer `field_a=67` is
the **ROW**, `field_b=74` the **COL** (resolves the long-open field→axis
question; matches the c640=row/c644=col byte-fix). Tile geometry is
resolution-independent (34×21); only vp_w/vp_h (hence visible-tile count + scroll)
scale with the window. To match retail the port must render at 1280×1024 with
this viewport rect + scroll, or recompute vp_w/vp_h for its own client rect.

> 📍 Dump: `tools/frida/openmare-agent.js dumpScrollmapGeom` (auto at INGAME);
> run `runs/geom-dump/`. The earlier "read these six fields live" TODO is DONE.

**`town_view_reset@0x587530`** (1381 B) is the scrollmap reset/init: it tears down
(`town_view_leave_town@0x58b490`), frees `+0x4fc`, and zeroes the viewport fields
(`+0x4d0/+0x4d4/+0x510/+0x514 = 0`) plus the grid dims (`+0xc314/+0xc318 =
0xffffffff`) and scroll cells (`+0xc640/+0xc644 = 0`). So **the viewport-px /
tile-px fields start at 0 and are populated *after* reset** — `+0x2c/+0x30`
from the MFC client rect (window layer), `+0x510/+0x514`/`+0x4d0/+0x4d4` from
the scrollmap config (`scripts/scrollmaps.ini` tile geometry). Statically
tracing every setter is a rabbit hole; **read these six fields live off the
object under Frida** for the render session — that is the one piece the port
cannot derive offline.

**Camera-centre source — correction to the pm21 attribution.** `worldcam.h`
says the centre is the `.town` trailer words (`world.town.field_a/field_b`).
The switch-orchestrator actually reads the centre from the **global town
record**: `cx = *(u8*)(0x6de508 + 0x800 + townSel*0x9f8)`, `cy =` the next
byte. `town_view_load_town_map@0x58eb30` (the file load) does **not** write `0x6de508+0x800` —
~20 sim/economy functions do — so the `.town` trailer and the town record's
centre are *separate stores* that merely coincide for town 0 (both `(67,74)`).
The render must source the centre from `0x6de508[townSel]+0x800` to match
retail; whether the `.town` trailer feeds it at load time is unconfirmed (open
item for the live session). `worldcam_place` stays correct — it just takes the
centre as an argument; only the *provenance comment* needed fixing.

### The terrain renderer is `town_view_draw_terrain@0x590f30`, NOT the overlay `town_view_draw_grid_overlay@0x590e20` (RE 2026-06-02 pm23)

The pm21/pm22 notes called the visible payoff "the tile blit" and implicitly
pointed at the small adjacent function `town_view_draw_grid_overlay@0x590e20`. **That is wrong** — a
direct read of both functions (the scrollmap-class method cluster lives at
`0x58c000..0x591fff`) shows two *different* per-frame passes, both vtable-
dispatched (no direct callers; reached through the live screen's draw vtable):

- **`town_view_draw_grid_overlay@0x590e20` (264 B) — a single-source OVERLAY pass.** It walks
  a *byte* grid at **`this+0x51c`** (stride `this+0xc314`) and, for every
  non-zero cell, blits **one fixed source rect** (`sgl_draw_bitmap_rect@0x4bb330(0,0, x,
  y-tile_h, tile_w, tile_h)` with the render source pre-set from `this+0x558`).
  No per-cell texture lookup. This is the **selection / build-grid highlight**
  (a uniform tint over flagged cells), *not* the terrain. `this+0x51c` is a
  separate grid from the world overlay `this+0xc310` — it is the UI build mask.

- **`town_view_draw_terrain@0x590f30` (1208 B) — the real TERRAIN + OBJECT renderer.**
  This is the function the scrollmap render must port. It walks the layer-0
  terrain grid at **`this+0xc308`** (= `world_t.town` layer 0; 4-byte cells,
  stride `this+0xc314` *cells*), and per cell indexes a **per-tile-id sprite
  table at `this+0x98`**: `sprite = *(this+0x98)[tile_id]`, then
  `sprite->vtable[0x18](canvas=this+0x530, screen_x, screen_y, sub_id)`.

  **Cell format — confirmed/upgraded** (was inferred `{u16 tile, u8 ?, u8
  flags}` in town.c/world.h):
  - `+0` `u16 tile_id` → index into the `+0x98` sprite table.
  - `+2` `u8  sub_id`  → 4th blit arg (animation frame / iso-orientation).
    **`0xff` = empty cell, skipped** (the `(char)cell[1] != -1` guard).
  - `+3` `u8  tall_count` → number of cells *north* (one grid row back, i.e.
    `cell += grid_w` per step) that belong to a **tall structure rooted here**
    (buildings/ships that occupy >1 iso row). Nonzero `+3` drives the second
    pass's depth-sort collection.

  Render shape (two iso passes over the same screen-space walk; outer row step
  `+0x4d4` half_h, inner col step `+0x510` tile_w, odd-row x-shift `+0x4d0`
  half_w; the viewport box is `[+0x14, +0x14+0x2c) × [+0x18, +0x18+0x30)`):
  1. **Ground pass** — blit each cell's base tile (`vtable[0x18]`), top rows.
  2. **Tall pass** — same walk over the lower rows, but for each cell with
     `+3 != 0` it climbs `tall_count` rows north, and **inserts each tall sprite
     into a per-frame depth-sorted scratch list** (`this+0x4e0` base,
     `this+0x4f8` count, `this+0x4dc` capacity; 0x14-byte records `{x, y, _,
     tile u16, sub_id u8}`, grown by `+0x14` via `0x63a29f`, insertion-
     sorted by screen-y so painter's order is correct across building overlaps).
  3. **Flush** — walk the sorted list and `vtable[0x18]`-blit each tall sprite.
  4. **Cursor/marker** — if `this+0xc328`/`+0xc32c` set, blit the drag-marker at
     the render origin (`this+0xc650/c654`) via `canvas->vtable[0x14]`.

**Render dependency map (what the port still needs):**

| input | retail offset | status |
|-------|--------------|--------|
| layer-0 terrain grid | `this+0xc308` | ✅ have (`world_t.town` layer 0) |
| grid w / h | `this+0xc314/0xc318` | ✅ have (`world.width/height`) |
| viewport origin px | `this+0x14/0x18` | ⛳ live-read (was undocumented; see below) |
| viewport extent px | `this+0x2c/0x30` | ⛳ live-read |
| tile/half px | `this+0x510/514/4d0/4d4` | ⛳ live-read |
| scroll cell | `this+0xc640/0xc644` | ⛳ live-read / `worldcam_place` |
| render origin px | `this+0xc650/0xc654` | computed in `town_view_enter_town@0x58a4f0` |
| **tile-sprite table** | **`this+0x98`** | ✅ **RE'd — loader `town_view_load_tiles@0x589360`, see below** |
| canvas | `this+0x530` | SGL render target wrapper |

The **`this+0x98` tile-sprite table** is an array of sprite/animation objects
keyed by tile id, with a rich vtable (`0x14` blit, `0x18` blit+subid, `0x50`/
`0x54` metadata — `vtable[0x54]` returns a per-subid table whose `+6+sub*8` u16
is the sprite's height, used in the tall-pass visibility test). It is **not**
world data — it is an SGL resource built at screen/scenario init from the tile
texture set; **loader RE'd = `town_view_load_tiles@0x589360`** (see below; `tools/analyze/
tile_table.py` rebuilds it offline).

> **`vtable[0x50]` RESOLVED (pm36, 2026-06-03): it returns the `.let` param.**
> `vtable[0x50]` = `sprite_tile_get_type@0x552ad0` = `return *(byte*)(subobj-0xf)` — the byte the
> base ctor `sprite_tile_ctor@0x552820` stores from the sprite-class **param** the factory
> `sprite_create@0x54f7e0(param,…)` dispatches on, i.e. the **`.let` header @ offset 4**
> (`parse_let`/`tile_table.py` already read it). So the per-tile **terrain-type
> code** (used by the minimap colorizer `town_minimap_colour_cells@0x59ca00`, and the same taxonomy a
> faithful main-view terrain-type query would want) is just the param — no live
> object needed. Cliff (`0x676ab0`) and tree (`sprite_tree_ctor@0x582f20`) classes inherit the
> same slot. See `findings/ingame-minimap.md` §pm36.

Two signposts for that hunt (pm23, so the next session starts ahead):
- The screen class is **`CLightningView`** (Ascaron's iso 2D "Lightning" view);
  its factory is **`town_view_ctor@0x586ff0`** (`g_town_view@0x6e51ac = town_view_ctor@0x586ff0()`), base
  ctors `tile_table_ctor@0x586bd0`/`005689c0`/`0059d940`, reset `town_view_reset@0x587530`. The ctor
  does **not** populate `+0x98` — so the tile table is loaded later, during the
  town/scenario build (the `town_view_enter_town@0x58a4f0` subtree), not at construction.
- **`+0x98` collides across classes.** A separate minimap/scroll widget
  (methods `town_minimap_reset@0x59c410`/`0059c4a0`/`0059c590`, which read the global
  `g_town_view@0x6e51ac+0xc314/c318`) uses *its own* `+0x98` as a blit-rect x — e.g.
  `town_minimap_draw@0x59c590` does `sgl_draw_bitmap_rect@0x4bb330(0,0, +0x98,+0x9c,+0xa4,+0xa8)`. So you
  **cannot** grep `+0x98` by offset to find the CLightningView tile-table setter
  (the band's only `+0x98 =` write, `town_minimap_reset@0x59c410`, is the *widget's* reset, not
  the view's). Trace it instead from a known tile-blit site
  (`sprite[tile]->vtable[0x18]`) backward, or from the tile-set/graphics load in
  the `town_view_enter_town@0x58a4f0` town-build subtree.

**`g_town_view@0x6e51ac` = the global live scrollmap-screen object pointer** (the `this`
of every `town_view_enter_town@0x58a4f0`/`0059xxxx` method; dereferenced 860× across the engine,
e.g. `(*g_town_view@0x6e51ac)[0x60]()`, `g_town_view@0x6e51ac+0xc324` = current town selector,
`g_town_view@0x6e51ac+0xc314` = grid width). This is how both the render integration and
any live Frida field-dump address the object — **read the six viewport fields
off `g_town_view@0x6e51ac` at the INGAME anchor** (supersedes the pm22 "hook the object"
hand-wave with a concrete global).

**Viewport ORIGIN correction.** `worldcam.h` documents `this+0x2c/0x30` as the
viewport width/height but omits the **origin** `this+0x14` (left) / `this+0x18`
(top) — the screen-px top-left of the map viewport sub-rectangle (inset by the
in-game UI panels). The render needs both: a tile at grid cell screen-x starts
at `+0x14 - half_w` and the column clips at `+0x14 + +0x2c`. Added to the field
table in `worldcam.h`. See engine-quirk #41.

### The `+0x98` tile-sprite-table loader is `town_view_load_tiles@0x589360` (RESOLVED, RE 2026-06-02 pm24)

The pm23 "key open dep" — *how the `+0x98` per-tile-id sprite array is built* — is
solved end to end, **fully offline**. Tool: `tools/analyze/tile_table.py`
(reads the map straight from the CPR; validated 100% coverage against
`0.town`).

**Why the offset grep failed (the real reason).** `+0x98` is **not** a field the
view writes by name — it is **`container+0x04`** of a small grow-able `Sprite*`
vector embedded at **`view+0x94`**. Byte-verified in `town_view_load_tiles@0x589360`:
`lea edi,[esi+0x94]; mov ecx,edi; call tile_table_set@0x586d90` (store) immediately
followed by `mov ecx,[esi+0x98]; mov ecx,[ecx+eax*4]` (read base, index by
tile_id). So no `view+0x98 =` write ever exists — the array base is written as
`*(this+4)` inside the vector helper. The container layout (`this = view+0x94`):

| off | view off | field |
|-----|----------|-------|
| +0x00 | +0x94 | (unused by store) |
| +0x04 | **+0x98** | **`Sprite**` array base** — what `town_view_draw_terrain@0x590f30` indexes |
| +0x08 | +0x9c | count = highest tile_id stored |
| +0x0c | +0xa0 | watermark (used by the eraser `tile_table_remove@0x586e50`) |
| +0x10 | +0xa4 | capacity — grown to `tile_id + 100` on overflow |

Helpers: **`tile_table_set@0x586d90(sprite, tile_id)`** = store (grow-by-+100, copy, free
old); **`tile_table_remove@0x586e50(tile_id, force)`** = erase + shrink count; **`tile_table_finish_load@0x586e40`**
= finalize (watermark = count).

**The loader `town_view_load_tiles@0x589360`** (a CLightningView `__thiscall`, `ecx = view`;
reached from the Gamescreen init `ui_game_screen_create_windows@0x424d50` ~line 1282, after the iso.ini
parse). Steps, per the mmap and non-mmap branches (identical logic):

1. Open **`iso\let\files.lst`** via `arc_CreateMemMapped` — a NUL-separated
   manifest of `*.let` tile files. `TilePath=iso\let\` / `TileFormat=let` come
   from `scripts/iso.ini` `[LIGHTNINGVIEW0]`, parsed earlier by
   **`town_view_load@0x587ed0`** (the config reader; stores TilePath→`view[0x12e]`,
   CreaturePath→`view[0x12f]`, plus ~30 scalar keys incl. `SiteColor`→`+0x558`,
   `ScrollDelay`→`+0x4e8`, `ShadowClipCorrect`→`+0x500`, fog/sound bases).
2. For each `<name>.let`: build path (`TilePath + name`), `arc_CreateFile`, then
   read the header through the seek/read primitives (`arc_file_open@0x402760/4027d0/
   4027a0` = open / `arc_Seek(whence)` / `arc_Read`):
   - `let_file_read_tile_id@0x551300` → **seek abs to off 2, read u16 = `tile_id`**
   - `let_file_read_type@0x5512d0` → **seek abs to off 4, read u32 = sprite `param`**
3. Create the sprite `sprite_create@0x54f7e0(param, 0, 1)`, register it at
   `table[tile_id]` via `tile_table_set@0x586d90`, then load the actual graphic:
   `table[tile_id]->vtable[0x34](pathString)`.
4. **Render-order sort** (lines ~186-238): bubble-sort `view[0xab]` (a tile-id
   list of length `view[0x41]`) by the sprite's category byte at
   `sprite[-0x3c]+0x40`, then tally per-category counts into `view+0x574+cat`
   and prefix-sum them — a draw-priority bucket table.
5. Repeat 1-3 for **`iso\lcr\files.lst`** (`CreaturePath`) into a *separate*
   creature structure (`creature_create@0x557d10`/`creature_table_add_class@0x568c40`, vtable[0x10]) — not the
   `+0x98` tile table.

**`.let` file header** (every file, 923 of them): `{ u16 magic=0x5200, u16
tile_id@2, u32 param@4, … }`. See engine-quirk #42.

**tile_id → graphic mapping (validated).** `iso\let\files.lst` lists 923
`*.let`; their `tile_id@2` is a clean **bijection over 1..923** (no dups), and
**every one of the 498 distinct tile_ids used by `0.town`'s grid (range 1..904)
resolves to a `.let`** — 100% coverage. The names are the terrain/building set:
`1 schwarz` (void/black), `2-4 strasse_*` (street edges), `5-7 klippen_*`
(cliffs), `8 armenhauss1` (poorhouse), `10 getreidehof` (granary), `14 gilde`
(guild), … So the world-grid `u16 tile_id` indexes `view+0x98` directly; the
`.let` at manifest-resolved `tile_id` is the sprite. iso.ini also fixes the base
iso geometry: `TileSize=34 21`, `DownVector=17 11` (the per-map live
`+0x510/4d4/4d0` still override at scroll-init).

**Render is now offline-unblocked.** A placeholder blit keyed by `tile_id` (or
the real `.let` decode, a follow-up SGL-side task) can be driven entirely from
data the port already has: `g_world` grid + the `tile_table.py` map.

> 📍 Loader `town_view_load_tiles@0x589360`; vector helpers `tile_table_set@0x586d90`/`e50`/`e40`
> @ 0x586d90; config reader `town_view_load@0x587ed0`; consumer `town_view_draw_terrain@0x590f30`
> @ 0x590f30. Tool: `tools/analyze/tile_table.py`. Config: `scripts/iso.ini`.

### The `.let` descriptor format + offline iso-walk validation (RE 2026-06-02 pm25)

Took pm24 next-pick #2 ("decode the `.let` graphic / sprite vtable"). Outcome:
the **`.let` is a per-class sprite *descriptor*, not pixels** (quirk #43), so a
universal byte-decoder is a per-class rabbit hole that the render does **not**
need — the port calls the SGL DLL's `vtable[0x34]` load, which parses the `.let`
and decodes the referenced `.aim`. What the render *does* need (the tile_id →
material map) is fully recoverable offline, and is now **validated visually**.

- **`.let` payload** `{ u16 magic=0x5200, u16 tile_id@2, u32 param@4, u32
  colorkey=0xffff00ff@8, …per-class header…, frame records each ending in
  `{u32 len, char[len] ".aim" path}` }`. Header size is class-dependent (0x38
  single-frame, 0x3c for schwarz's multi-frame class). The real pixels live in
  the `.aim` files (3 409 in the archive; the engine-wide image format, decoded
  by `ddraw_Dll.dll`).
- **Classify by the embedded `.aim` basename, never the `.let` filename.**
  Numeric `.let` names (`1_1`, `2_9`, `8_1`, `5_8`) are material *variants* that
  all share one `.aim` (`wasser_neu` = harbour water). `tile_table.build_aim_map`
  returns tile_id → `.aim` basename; `town_preview.py` buckets those into
  water/grass/road/cliff/wall/building/tree/void/ship.
- **Offline iso-walk preview — `tools/analyze/town_preview.py`.** Renders a
  `.town` exactly as `town_view_draw_terrain@0x590f30` walks layer 0 (`screen_x = col·34 +
  (row&1)·17`, `screen_y = row·11`; `sub_id==0xff` skipped), placeholder-coloured
  by category. On `0.town` (Lübeck): 27 152 cells → a **coherent Hanseatic iso
  town** — harbour (6 179 water), road net (1 241), city clusters (643 building),
  shore cliffs (1 075) over grass. Structurally matches retail's INGAME frame
  (`runs/default-remote-smoke/frames/anchor_INGAME.bmp`) — harbour + walled city
  + roads in the right places. This validates the **grid parse + tile_id→material
  + iso projection end-to-end, with zero engine/Frida**. Pushed to the feed
  2026-06-02 (pm25). Exact scroll/zoom (and a true sprite blit) still need the
  live per-map geometry off `g_town_view@0x6e51ac` and the SGL load — that is the
  user-present visual checkpoint (M2 #1).

**Scroll-field correction (byte-verified).** `worldcam.h` labelled
`this+0xc640/0xc644` as "scroll cell x / y" — **reversed**. `town_view_draw_terrain@0x590f30`
(0x590f53‑0x590f7d) does `mov ecx,[+0xc640]; imul ecx,[+0xc314 grid_w]; add
ecx,[+0xc644]` → **`+0xc640` is the scroll ROW (y)** (also the odd-row parity
source `&1`), **`+0xc644` the COLUMN (x)**. Seed `worldcam_place` scroll_y →
`+0xc640`, scroll_x → `+0xc644`, or the camera transposes. Fixed in `worldcam.h`.

> 📍 Tools: `tools/analyze/town_preview.py` (offline iso render — **keep, reused
> by the render port + retail diff**), `tile_table.build_aim_map`. Quirk #43.
> Geometry: `scripts/iso.ini` `[LIGHTNINGVIEW0]` (`TileSize=34 21`,
> `DownVector=17 11`). Renderer `town_view_draw_terrain@0x590f30`.

### Tile load + blit — the SGL recipe, "the same way the game does" (RE 2026-06-02 pm26, Inc-0)

The keystone for the live render: how `(tile_id, sub_id)` becomes an on-screen
blit. Traced the terrain sprite class end to end. **The bulk of the terrain
(grass `rasen_grass_*` param 40, water `wasser_neu` param 14, `schwarz` param 40,
the numeric edge tiles) all fall to the `sprite_create@0x54f7e0` `default` case → one
class** (`sprite_tile_ctor@0x552820`, alloc 0x40, returns `alloc+0x3c`). Buildings use distinct
classes (armenhaus 0x2a→`sprite_house_ctor@0x54e2d0`, getreidehof 0x53→`sprite_grain_farm_ctor@0x5535f0`,
imkerei 0x59→`sprite_apiary_ctor@0x556080`) — port those later; the default class draws most cells.

**The terrain object** (renderer holds the `alloc+0x3c` subobject; vtable
`0x673ec8`): texture handle at `-0x30`, sub-image record table at `-0x2c`
(8 B/record `{u16 src_x, src_y, src_w, src_h}`, count `subA+subB`), sub-count
high-water at `-0x12`.

**BLIT** = `vtable[0x18]` = `sprite_tile_draw_ground@0x552900`:
```c
rec = sprite[-0x2c] + sub_id*8;                 // {src_x,src_y,src_w,src_h}
canvas->vtable[0x18]( tex=sprite[-0x30],
                      dst_x, dst_y - rec.src_h,  // bottom-anchored
                      rec.src_x, rec.src_y, rec.src_w, rec.src_h );
```
`HEIGHT` (`vtable[0x54]` = `sprite_tile_get_frames@0x552ae0`) returns the record table; the tall-pass
height (`town_view_draw_terrain@0x590f30`: `*(u16*)(ret+6+sub*8)`) is exactly `rec.src_h`.

**LOAD** = `vtable[0x34]` = `sprite_tile_load@0x552a70` → `sprite_def_load@0x551000(letPath, sprite)`:
1. `arc_CreateMemMapped` the `.let`; verify magic `0x5200`.
2. Header → sprite: `colorkey = u32@8`, `w=u16@0x14`, `h=u16@0x18`,
   `subA=u8@0x1c`, `subB=u8@0x20`. Cursor → `file+0x24`.
3. `vtable[1]` (`sprite_load_def_data@0x5512a0`) sub-parse: read `u32 N`, set `sprite[-0x2c flag]`
   from the next `u32`, skip `N` u32s.
4. Read `(subA+subB)` records, each `4×u32 → {src_x,src_y,src_w,src_h}` (stored u16).
5. Read `{u32 len, char[len] aimPath}`; load the texture via
   `sprite_texture_get@0x54f290(aimPath, &sprite[-0x30], colorkey, blend=-1, …)` (path-cached;
   miss → `sprite_texture_load@0x54f330`). A 2nd `sprite_texture_get@0x54f290` loads a `fogmaps/` texture.

`sprite_texture_load@0x54f330` is the SGL load: `flags = (colorkey?4:0)+3` (=7 with key — matches
`menu.c`'s `sgl_LoadTexture(name,2,7)`), then
**`sgl_SetColorKey(colorkey)` → `sgl_SetArchive(g_sgl_archive)` →
`sgl_LoadMemoryTexture(aimPath, flags)` → `sgl_SetArchive(prior)`**. (Thunk
map: `sgl_load_memory_texture@0x4bb5c0`=`sgl_LoadMemoryTexture`, `sgl_set_color_key@0x4bb850`=`sgl_SetColorKey`,
`sgl_set_archive@0x4bb790`=`sgl_SetArchive`.)

**Port recipe (public exports — the M0 pattern already proven in `menu.c`):**
```c
// per tile_id (cache by aimPath):
sgl_SetColorKey(colorkey);                       // .let@8 (0xFF00FF magenta)
prior = sgl_SetArchive(g_sgl_archive);
tex = sgl_LoadMemoryTexture(aimPath, 7);
sgl_SetArchive(prior);
// per cell (sub_id from the grid; rec = records[sub_id]):
sgl_SetRenderSource(tex);
sgl_DrawBitmapRect(rec.src_x, rec.src_y, dst_x, dst_y - rec.src_h, rec.src_w, rec.src_h);
```
`canvas->vtable[0x18]`(tex,dst,src) ≡ `sgl_SetRenderSource(tex)+sgl_DrawBitmapRect`
(to confirm empirically in the Inc-1 spike). For `schwarz`, record[0]=`{0,0,34,21}`
(whole image). The render port (Inc-2) ports `sprite_def_load@0x551000`+`sprite_load_def_data@0x5512a0` to
extract `(aimPath, colorkey, records)` per tile and drives the recipe over the
iso walk.

> 📍 Terrain class `sprite_tile_ctor@0x552820` (vtable `0x673ec8`); blit
> `sprite_tile_draw_ground@0x552900`, load `sprite_tile_load@0x552a70`→`sprite_def_load@0x551000`→`sprite_texture_get@0x54f290`→`sprite_texture_load@0x54f330`,
> height `sprite_tile_get_frames@0x552ae0`. SGL exports `sgl_LoadMemoryTexture`/`sgl_SetColorKey`/
> `sgl_SetArchive`/`sgl_SetRenderSource`/`sgl_DrawBitmapRect` (`sgl-renderer.md`).

### What's IN the `.town` — two layers, and NO buildings (RE 2026-06-02 pm26, Inc-2/3)

Verified against `0.town`'s actual cell data what the two grid layers carry,
which **corrects pm23's inference that `tall_count` marks "buildings/ships"**:

- **Layer 0 = ground terrain.** Every non-empty cell's sprite class (the `.let`
  `param`) is terrain: grass `param 40` (18 637 cells), water `14` (6 179),
  cliffs `26`, roads `16/23`, a few others (`17/24/28`). **No building classes**
  (the building params `0x2a/0x53/0x59` never appear). `tall_count`(cell+3) is 0
  for ~26 151 of 27 152 cells; the ~1 000 nonzero are tall *terrain* (cliffs).
- **Layer 1 = the static object/vegetation overlay.** Cells are either an object
  sprite (`param 20` = trees/bushes `baum*`/`busch*` — 2 008 cells; `param 15`)
  **or** a `{tile_id=0, tall=N}` tall-structure marker (4 234 cells). Rendering
  layer 1 on top of layer 0 adds the trees, market goods (barrels/crates),
  stalls, docks, fences and bollards — the static Lübeck scene.
- **Houses/ships/NPCs are NOT in the `.town` at all** — no building sprite class
  appears in either layer. They are **simulation objects** placed by the
  scenario/game-world state and drawn by a separate object renderer (a later
  milestone, M3+). So a faithful `.town` render = terrain + vegetation/scenery;
  the residential buildings come with the sim.

The port (`src/worldrender.c`) draws both layers in one top-to-bottom iso walk
(layer 0 then layer 1), a row-order approximation of painter's order. The exact
engine pass for layer 1 (a separate object renderer; `town_view_draw_terrain@0x590f30` itself only
walks `c308[0]`) and the depth-sort climb are still to be RE'd/ported.

**Sprite classes share the LOAD, not the BLIT (the "gray chevron" RCA).** Not
every tile uses the terrain class `sprite_tile_ctor@0x552820`. Cliffs (`param 26`,
`klippen`) are `sprite_cliff_ctor@0x581650` (vtable `0x676ab0`); trees (`param 20`) are
`sprite_tree_ctor@0x582f20`; road-edge (`param 23`) `sprite_road_edge_ctor@0x582e50`; quay (`param 28`). Each
has its **own `vtable[0x18]` blit**, but they **share the load** (`vtable[0x34]`
= `sprite_tile_load@0x552a70` → `sprite_def_load@0x551000`) and height (`sprite_tile_get_frames@0x552ae0`) with terrain — so
the port's single `.let` parse is correct *for all of them* (the records are
right). The gray-chevron artifact at the map's water edge is **cliff tiles**:
`sprite_cliff_draw_ground@0x581710` (the cliff blit, 378 B) is a **seasonal multi-part** renderer —
it reads render-state globals (`0x6e337c/84/88/90`) and a season→blend-byte
table (`0x6c4500`/`0x6c4504`) and composites the cliff face from several
sub-images, whereas the port currently draws each cliff sub-rect with the plain
terrain recipe (wrong blend/placement). A faithful cliff render needs that blit
+ its season state ported; the cliffs live on the coastline (likely the
unreachable map border), so this is low priority. Trees/roads render acceptably
because their custom blits are closer to the bottom-anchored terrain path.

## Orchestration (static-verified callers)

```
new game:   ui_new_game_on_frame@0x498760  ──calls──>  nav_load@0x444d30 (navmap)        [static ✓]
load save:  ui_load_start_game@0x4335b0  ──calls──>  nav_load@0x444d30 (navmap)        [static ✓]
                 │                       (archive/ROADMAP.md listed 0x4335b0/0x436ad0 = "save/load")
town build: town_view_enter_town@0x58a4f0 / town_view_enter_town_battle@0x58a310 ──> town_view_load_town_map@0x58eb30 ──> town_view_load_town_file@0x58e8c0 (.town) [static ✓]
squares:    town_init_map@0x51e8d0 ──> town_map_load_tow@0x4f9b40 (.tow)                   [static ✓]
missions:   mission_groups_start@0x511270 ──> mission_script_load@0x5116f0 (.p2m)                   [static ✓]
```

Both the **new-game** (`ui_new_game_on_frame@0x498760`) and **load-save** (`ui_load_start_game@0x4335b0`) entry
points share the same lower-level binary readers — confirming saves and fresh
scenarios deserialize through one world-load path (only the source data
differs). `ui_new_game_on_frame@0x498760` is the big (4455-byte) new-game orchestrator reached
from the Single-Game controller (`ui_new_game_ctor@0x496c90`, item 2 / sceneId 3 — see
`findings/main-menu.md`).

## Reproduce

```
nix develop -c python3 tools/frida_capture.py --remote cutestation.soy:27042 \
    --run-dir runs/m2-arc-trace --hide-window --silent-audio --force-windowed \
    --input-trace traces/new_game.jsonl --force-input \
    --arc-file-trace --anchor-trace --capture-at-anchor INGAME \
    --duration-ms 30000 --max-frames 420
```

→ `runs/m2-arc-trace/arc_trace.jsonl` (one `{arc_open}`/`{arc_close}` per
CArcFile; `arc_close` carries `bytes`, `reads`, and the open-site `callers`).
Filter to `open_frame >= 330` for the world-load burst; resolve `callers` VAs
against `docs/decompiled/functions.csv`.

## Next ports / open

- ✅ **`.town` reader ported** (`town_view_load_town_file@0x58e8c0` → `src/town.c`, 2026-06-02) —
  the terrain grid (W, H, two tile layers, trailer) over an already-read buffer,
  host-tested against the real fixture. *Note (correction):* the old "blocked on
  `cpr.py` choking on `p2arch*_eng.cpr`" claim was **stale** — the extractor is
  fine (`cpr.py verify` passes all 6485 entries, 0 bad / 0 overlap); `0.town`
  dumped straight from offset `0x08fa0220`. The exact middle-byte cell semantics
  (`{u16 tile, u8 ?, u8 flags}`) are still inferred, not proven.
- ✅ **`.spawn`/`.nodes` record-list parsers ported** (`town_view_load_town_map@0x58eb30` inner
  loops → `src/townrec.c`, 2026-06-02) — the flat spawn buckets and the nested
  node-adjacency walk, both confirmed byte-for-byte against real fixtures and
  host-tested (`tests/test_townrec.c`, 65 checks). The pm13 prose that swapped
  the two files' formats is corrected above. The CArcFile read, the id-indexed
  table scatter, the id-4 flag array, the third overlay grid, and the
  scroll-origin math (the rest of `town_view_load_town_map@0x58eb30`) are still the orchestrator's
  job (next).
- ✅ **CArcFile read plumbing ported** (`FUN_004027{40,60,80,a0,860}` →
  `src/arc.c`, 2026-06-02 pm16) — the `arc_file` object + `arc_read_member`
  whole-file idiom, all seven Archiver.dll exports bound. The `0x8000` "mode"
  the engine hands `CArcFile::Open` is discarded by the wrapper (quirk #36);
  the member-path format is `"%s/%u.%s"` — forward slash. See the CArcFile API
  section above.
- ✅ **World-load core ported** (`town_view_load_town_map@0x58eb30` data path → `src/world.c`,
  2026-06-02 pm17) — `world_load_town` runs the three parsers and assembles the
  town world: scatters records into the id-indexed tables
  (`spawn_by_id`/`nodes_by_id`, sized 5/6 from the retail table spacing),
  allocates + fills the id-4 all-active flag array, and allocates + zeroes the
  third `W*H` overlay grid. Host-tested end-to-end against the real town-0
  triplet + synthetic edges (`tests/test_world.c`, 62 checks); the world-object
  field map is in `src/world.h`. The pure member-path build (`world_member_path`,
  `"%s/%u.%s"`) lives here too.
- **Next M2 chips:**
  - ✅ **`town_view_load_town_map@0x58eb30` camera/scroll tail ported** (`src/worldcam.c`,
    2026-06-02 pm21) — the town-index remap, the visible-tile span, the
    initial scroll origin, the clamp + even-snap (pure core of `town_view_set_scroll@0x590ae0`),
    and the map extents `+0xc31c/+0xc320`. Pure, host-tested (30 checks). See
    the camera-tail section above. **Still the render's:** sourcing the live
    viewport geometry, `town_view_set_scroll@0x590ae0`'s stateful tail (move early-out, render
    pixel-origin `+0xc650/c654`, screen push `screen_add_dirty_rect@0x4b9650`), the `+0xc324`
    handle churn (`town_view_leave_town@0x58b490`), and the no-`.town` fallback
    (`town_view_load_fallback@0x58b680`). The data half (`world_load_town`) is already wired live
    via `--load-town N` (pm20).
  - ✅ **navmap `.dat` readers ported** (`nav_load@0x444d30` → `src/navmap.c`,
    2026-06-02 pm18) — `nav_matrix` / `nav_vec` / `matrix_int`, three pure
    parsers + `navmap_load`. `matrix_int` is the per-cell-read outlier
    (quirk #33). The INI-keyed path build (`ini_read_string@0x4be060`) + CArcFile reads are
    the integration's (feeds through `arc_read_member` once wired). See the
    navmap section above.
  - ✅ **`.tow` town-square reader ported** (`town_map_parse@0x4f9770` → `src/tow.c`,
    2026-06-02 pm19) — the version-gated `tow_square_parse` (full ladder; the
    `.tow` files use version `0x85`) + `tow_square_free` + `tow_member_path`,
    host-tested vs real `stadtplatz00.tow` (`tests/test_tow.c`). The CArcFile
    read + index→0 fall-back (`town_map_load_tow@0x4f9b40`) are the integration's. See the
    `.tow` section above.
  - **scrollmap render** consuming the decoded grid — the visible M2 payoff.
- `ui_load_start_game@0x4335b0` (load-save) vs `ui_new_game_on_frame@0x498760` (new-game) divergence — where a
  *saved* game injects live entity/economy state on top of the scenario base.
  **Entered — see [`save-game-format.md`](save-game-format.md).** The chain is
  `ui_load_start_game@0x4335b0` → header `save_game_read_header@0x547be0` → loader `save_game_load@0x5476e0` → the two
  deserializers `save_state_read@0x549f40` (`.pat` main state) / `stats_read@0x54da60` (`.pst`).
  Every member is packed with the bitstream-LZSS **container codec `lzss_decompress@0x6387e0`
  (now PORTED**, `src/savegame.{c,h}`, quirk #90), and the shipped `missav\*`
  scenarios are the deterministic save fixtures. The record deserializers
  themselves are the next multi-session chip (first: `game_world_read@0x52fb60` towns).
