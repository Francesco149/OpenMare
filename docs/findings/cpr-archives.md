# Finding: CPR archive format

> Last revised: 2026-05-23.
> Cross-references:
> - Format spec: `/opt/src/ref/p3modding.github.io/src/file-formats/cpr.md`
> - Reference impl: `/opt/src/ref/p3-lib/cprcli/src/main.rs`
> - Our parser: `tools/extract/cpr.py`

## Summary

**CPR** is Ascaron's container format, shared by Patrician 2, Patrician 3,
Port Royale, and probably others in the same engine line. Patrician 3 ships
two CPRs in `vendor/original/`:

| file              | size      | contents                                     |
|-------------------|-----------|----------------------------------------------|
| `p2arch0_eng.cpr` | 248 MB    | bulk archive — 6 485 files across 86 chunks  |
| `p2arch1_eng.cpr` | 7.7 KB    | one-file archive — single `.p2m` mission     |

`p2arch1_eng.cpr` looks like a vehicle for shipping out-of-band mission
files; the original 248 MB archive holds the core assets.

## Layout

All u32 are little-endian.

```
File:
    0x00  Magic     — 16 bytes ASCII "ASCARON_ARCHIVE " (trailing space)
    0x10  Version   — 16 bytes NUL-padded ASCII, e.g. "V0.9"
    0x20  Chunk[0]
          Chunk[1]
          …

Chunk:
    0x00  index_size  — u32, bytes ALLOCATED for the chunk's index (header
                        + index entries). Always 0x1000 in observed archives;
                        page-aligned even when only one entry is present.
                        The slack between the entries and the page boundary
                        is zero-padding.
    0x04  used_bytes  — u32, bytes ACTUALLY used by header + entries +
                        their paths. Reference cprcli ignores this; we
                        read it for verification.
    0x08  files       — u32, number of entries in this chunk
    0x0C  data_size   — u32, bytes of payload following the index page
    0x10  IndexEntry[files]
          (zero padding until offset 0x1000 within the chunk)
          data        — `data_size` bytes of raw file payloads

IndexEntry (variable length, NUL-terminated path):
    0x00  offset      — u32, payload start (absolute from CPR start)
    0x04  size        — u32, payload length
    0x08  tag         — u32, semantic TBD. Observed `=1` on every entry in
                        `p2arch0_eng.cpr`; may be a flag, version marker,
                        or always-1 reserved field. cprcli ignores it.
    0x0C  path        — NUL-terminated, Latin-1
                        (uses '\' as separator, not '/')
```

The next chunk begins at `(current_pos + index_size + data_size)`. Chunks
are read until EOF.

## Counts on `p2arch0_eng.cpr`

86 chunks, 6 485 files, 248 MB total. All chunk `index_size == 0x1000` —
the engine page-aligns index allocations. Per-chunk file counts range
from ~30 to ~120.

Extension histogram:

| ext       | count | bytes (MB) | role (best guess)                           |
|-----------|------:|-----------:|---------------------------------------------|
| `.aim`    | 3 409 |        108 | AIM scripts — probably the `AIM.dll` consumer |
| `.let`    |   934 |       0.54 | "letters" (in-game story letters)            |
| `.bmp`    |   755 |         48 | UI bitmaps                                   |
| `.tga`    |   318 |         15 | alpha-channel UI sprites                     |
| `.lcr`    |   287 |        1.8 | TBD — possibly localised lecture/story text  |
| `.p2m`    |   200 |       0.24 | Patrician 2 missions (engine compatibility?) |
| `.wav`    |   178 |         14 | SFX / voice                                  |
| `.town`   |    61 |         13 | town data                                    |
| `.editor` |    60 |         13 | map-editor data                              |
| `.nodes`  |    48 |       0.07 | navigation nodes (well-documented by p3modding) |
| `.lgr`    |    47 |       0.02 | TBD                                          |
| `.tow`    |    32 |       0.89 | town variants?                               |
| `.locked` |    28 |       0.81 | TBD — names suggest copy-protected data      |
| `.spawn`  |    28 |       0.02 | spawn-point data                             |
| `.jpg`    |    27 |        5.8 | JPEG (decoded via `ijl11.dll`)               |
| `.ini`    |    26 |       0.42 | configuration                                |
| `.pat`    |    22 |        4.2 | TBD — possibly path / route data             |
| `.txt`    |     8 |       0.01 | plain text                                   |
| `.pst`    |     5 |        2.0 | TBD                                          |
| `.dat`    |     5 |        1.0 | generic binary                               |
| `.ttf`    |     3 |       0.17 | TrueType fonts                               |
| `.lst`    |     2 |       0.02 | lists                                        |
| `.ttc`    |     1 |        8.3 | TrueType collection                          |
| `.gmf`    |     1 |       0.00 | TBD                                          |

Top-level path prefixes: `images/` (4 148), `iso/` (1 882, probably
isometric tile assets), `musik/` (178), `missions/` (108),
`missions_addon/` (93), `scripts/` (34), `missav/` (27), `fonts/` (10),
`navdata/` (4), `maps/` (1).

## Validation

`tools/extract/cpr.py verify` confirms:

- 0 out-of-bounds entries (every `[offset, offset+size)` lies within the
  CPR file)
- 0 overlapping entries (no two file payloads share bytes)
- 86 chunks, total entries match histogram sum

`tools/extract/cpr.py extract` on `p2arch1_eng.cpr` produces a
bit-identical copy of the one packed `.p2m` file, verified against the
raw bytes at the documented offset (sha256 match,
`aea3f8cb4f6c275ed28723500efa946137c560e9a66f3c8766d435fdbc159143`).

Performance: a 248 MB CPR walks in ~100 ms via memory-mapping — index
pages are only ~344 KB total across 86 chunks (86 × 0x1000), and the
parser only touches those plus the header offset of each entry's
payload.

## Open questions

1. **The `tag` field per IndexEntry.** Every entry in `p2arch0_eng.cpr`
   has `tag=1`. Could be:
   - A version/format marker (would expect divergent values across the
     P2/P3/PR fleet if so).
   - A "loaded" / generation counter.
   - A reserved field that's always 1.

   To resolve: parse a Patrician 2 CPR or Port Royale CPR and compare.
   Cross-game CPRs aren't part of our analysis surface, so this stays
   open until we encounter a real divergence.

2. **The `used_bytes` field per chunk header.** Always equals header +
   per-entry-records total. Could be a precomputed bound the engine uses
   to skip the index when seeking by offset. Worth tracing
   the engine's CPR loader (post-Ghidra) to see if it's actually read.

3. **Why the page-aligned index size?** Probable answer: the engine
   memory-maps or DMA-reads the index in one I/O. 0x1000 = standard
   Windows page size. Confirmable by inspecting the loader.

4. **What's `.aim`?** AIM.dll is one of the imports; we observed
   3 409 `.aim` files (108 MB). Hypothesis: animation or mission scripts
   compiled to a bytecode the `AIM.dll` interpreter runs. P3Modding's
   wiki doesn't cover .aim directly but the operations / scheduled-tasks
   bytecode they DO document looks like a candidate format. Worth a
   focused finding once we have the AIM.dll Ghidra read.
