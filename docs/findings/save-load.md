# Binary save / scenario world load (M2)

Covers `Patrician3.exe` (ImageBase `0x00400000`). Resolves the long-open M2
question — *"the binary save deserializer is NOT in the decompiled INI loaders;
locate the town/ship/world binary reader"* (ROADMAP M2, PROGRESS 2026-05-26).

The deserializer was located by **live `arc_*` file-trace** (`frida_capture.py
--arc-file-trace`, added this session) replaying `traces/new_game.jsonl`
(`MAIN_MENU@1 → SUBSCREEN@216 → INGAME@339`), then cross-checked against the
static decompile. The world is loaded in a burst at **engine frames 336–337**,
right before the `INGAME` anchor.

> **Method caveat (cite when reading the caller chains):** the open-site
> back-traces come from `Backtracer.FUZZY`, which scans the stack for
> return-address-shaped values and **emits false frames past the first 1–2**.
> The *immediate* caller (the function that calls `FUN_00402760`) is always
> real — it matches the static decompile exactly. Deeper frames were each
> **re-verified against static callers** (`grep` the decompile) before being
> asserted here. One FUZZY frame (`FUN_004b21a0`, actually the view
> visible-flag setter, `findings/main-menu-scene-state.md`) was a false
> positive and is excluded. See engine-quirks #32.

## The read API — a `CArcFile` over `Archiver.dll`

All binary game data is read through one tiny reader class (vtable
`PTR_LAB_0066a7dc`), built on the **`Archiver.dll`** exports (the same DLL the
CPR loader uses — `src/arc.c`, `findings/cpr-archives.md`):

| wrapper (EXE)   | `__thiscall` on `this`=CArcFile | calls (`Archiver.dll`) | role |
|-----------------|----------------------------------|------------------------|------|
| `FUN_00402740`  | `this->vtbl=0x66a7dc; this[+4]=0`| —                      | ctor |
| `FUN_00402760(name, mode)` | `this[+4] = arc_CreateFile(DAT_006dccc8, name)` | `arc_CreateFile` | open |
| `FUN_004027a0(dst, n)`     | `arc_Read(this[+4], dst, n)`     | `arc_Read`    | read `n` bytes |
| `FUN_00402860()`           | `arc_FileLength(this[+4])`       | `arc_FileLength` | file length |
| `FUN_00402780()`           | `arc_ReleaseFile(this[+4])`      | `arc_ReleaseFile` | close |
| `FUN_00402750`  | dtor (calls close)               | —                      | dtor |

`this[+4]` is the archive file handle. `DAT_006dccc8` is the active CPR
container (created in `FUN_004bc880`). So **save/scenario files are read out of
the CPR archives via the same container as every other asset** — there is no
separate on-disk `.sav` parser; the "save" *is* a set of binary members in the
archive (plus the live game state serialized to the same town-file shape).

`arc_*` live at thunk VAs `0x6389a0`+ (`jmp [Archiver.dll IAT]`); hook the DLL
exports directly (`--arc-file-trace` does).

## World-load file set (frames 336–337, immediately before `INGAME`)

Grouped by deserializer (immediate caller of `FUN_00402760`, **static-verified**):

| file(s)                                   | bytes | deserializer (direct caller)          | what it is |
|-------------------------------------------|------:|----------------------------------------|------------|
| `iso\towns/N.town`                        | 231 KB (1 read) | `FUN_0058e8c0` ← `FUN_0058eb30` | **iso terrain grid** (2 tile layers) |
| `iso\towns/N.spawn`                       | 528 B | `FUN_0058eb30` (+0x26d)                 | zone/spawn record lists |
| `iso\towns/N.nodes`                       | 2.7 KB| `FUN_0058eb30` (+0x354)                 | path-graph adjacency |
| `NavData\nav_matrix.dat`                  | 302 KB| `FUN_00444d30` (+0x9f)                  | sea-nav grid (W×H bytes) |
| `NavData\matrix_int.dat`                  | 735 KB (122 500 reads) | `FUN_00444d30` (+0x1df)   | nav-point matrix (W×W ×6-byte, read cell-by-cell) |
| `NavData\nav_vec.dat`                     | 1.4 KB| `FUN_00444d30` (+0x140)                 | nav vector |
| `iso/towns/stadtplatzNN.tow` ×24          | 29 KB ea | `FUN_004f9b40` ← `FUN_0051e8d0`      | per-town square building layout |
| `missions_addon/NNNN.p2m` ×66             | ~700 B ea | `FUN_005116f0` ← `FUN_00511270`    | mission/event scripts |
| `iso\let\*.let` ×900+, `iso\lcr\*.lcr` ×370+ | tiny | `FUN_00589360` (generic ISO asset)  | building/sprite cel descriptors |
| `scripts/*.ini` (scrollmaps/iso/screengame/animation/…) | — | `FUN_0063xxxx` INI path | config (already mapped, M-strings) |

`N` is the town/scenario index (`0` for the single-game default). 24 town
squares = the Hanseatic cities. The whole burst fires under the new-game
orchestrator (below).

## The `.town` format (terrain grid) — `FUN_0058e8c0`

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
`FUN_0058eb30` allocates a **third** `W*H*4` grid (`[ECX+0xc310]`, zeroed) as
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
bookkeeping (`FUN_0058eb30`, below) land with the world-load orchestrator port.

### `.spawn` / `.nodes` (record lists) — `FUN_0058eb30`

Both are read whole, then walked as a flat sequence of variable-length records:

```
repeat until EOF:
   i32 id
   i32 count
   { i32 a, i32 b } × count          // 8-byte entries
```

stored into per-`id` arrays:
- `.nodes` → count at `[ECX+0xc688 + id*4]`, ptr at `[ECX+0xc69c + id*4]`
  (the town path/street graph adjacency).
- `.spawn` → count at `[ECX+0xc658 + id*4]`, ptr at `[ECX+0xc670 + id*4]`,
  with `id==4` additionally allocating a parallel bool array at `[ECX+0xc59c]`
  (a per-entry flag set — the special spawn category).

### Navmap `.dat` files — `FUN_00444d30` (already decoded)

See `findings/` history; recap: `nav_matrix.dat` is `u16 W, u16 H` then a bulk
`(filelen-4)`-byte read; `matrix_int.dat` is the `W×W` **6-byte-per-cell**
nav-point matrix read **cell-by-cell** (122 500 = 350² reads for `0.town`'s
world — the only file read element-at-a-time, hence the outsized read count).

## Orchestration (static-verified callers)

```
new game:   FUN_00498760  ──calls──>  FUN_00444d30 (navmap)        [static ✓]
load save:  FUN_004335b0  ──calls──>  FUN_00444d30 (navmap)        [static ✓]
                 │                       (ROADMAP listed 0x4335b0/0x436ad0 = "save/load")
town build: FUN_0058a4f0 / FUN_0058a310 ──> FUN_0058eb30 ──> FUN_0058e8c0 (.town) [static ✓]
squares:    FUN_0051e8d0 ──> FUN_004f9b40 (.tow)                   [static ✓]
missions:   FUN_00511270 ──> FUN_005116f0 (.p2m)                   [static ✓]
```

Both the **new-game** (`FUN_00498760`) and **load-save** (`FUN_004335b0`) entry
points share the same lower-level binary readers — confirming saves and fresh
scenarios deserialize through one world-load path (only the source data
differs). `FUN_00498760` is the big (4455-byte) new-game orchestrator reached
from the Single-Game controller (`FUN_00496c90`, item 2 / sceneId 3 — see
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

- ✅ **`.town` reader ported** (`FUN_0058e8c0` → `src/town.c`, 2026-06-02) —
  the terrain grid (W, H, two tile layers, trailer) over an already-read buffer,
  host-tested against the real fixture. *Note (correction):* the old "blocked on
  `cpr.py` choking on `p2arch*_eng.cpr`" claim was **stale** — the extractor is
  fine (`cpr.py verify` passes all 6485 entries, 0 bad / 0 overlap); `0.town`
  dumped straight from offset `0x08fa0220`. The exact middle-byte cell semantics
  (`{u16 tile, u8 ?, u8 flags}`) are still inferred, not proven.
- **Next M2 chips (independent of the `.town` parse):**
  - `.spawn`/`.nodes` record-list reader (`FUN_0058eb30`, the caller) — zone +
    path-graph adjacency, plus the third runtime overlay grid + the grid-reuse
    bookkeeping the parser slice deliberately omits.
  - navmap `.dat` readers (`FUN_00444d30`) — `nav_matrix` / `matrix_int` /
    `nav_vec`; `matrix_int` is the per-cell-read outlier (quirk #33).
  - the CArcFile path-build + read plumbing that wraps `town_parse` into a real
    file loader (`FUN_00402760`/`004027a0` over `src/arc.c`).
  - **scrollmap render** consuming the decoded grid — the visible M2 payoff.
- `FUN_004335b0` (load-save) vs `FUN_00498760` (new-game) divergence — where a
  *saved* game injects live entity/economy state on top of the scenario base.
