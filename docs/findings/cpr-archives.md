# CPR archives

Ascaron's container format, read in the game through `Archiver.dll`. Format from the P3Modding specification
(`file-formats/cpr.md`) and `p3-lib`'s `cprcli`, checked against the two archives of the GOG install with `tools/extract/cpr.py`.

| file | size | contents |
|---|---|---|
| `p2arch0_eng.cpr` | 248 MB | 6,485 files in 86 chunks |
| `p2arch1_eng.cpr` | 7.7 KB | one `.p2m` mission |

## Layout

Little-endian.

```
File:
  0x00  "ASCARON_ARCHIVE " (16 bytes, trailing space)
  0x10  version, 16 bytes NUL-padded ("V0.9")
  0x20  chunks until end of file

Chunk:
  0x00  u32 index_size   bytes reserved for the index, 0x1000 in every chunk (zero padded)
  0x04  u32 used_bytes   bytes used by header, entries and paths
  0x08  u32 files
  0x0c  u32 data_size
  0x10  entries
  +index_size   data_size bytes of payload
  next chunk at chunk start + index_size + data_size

Entry:
  0x00  u32 offset (from the start of the file)
  0x04  u32 size
  0x08  u32 tag (1 in every entry)
  0x0c  NUL-terminated Latin-1 path, '\' separators
```

The game's lookup ignores case and accepts `/` (`save-load.md`). Entries of `p2arch0_eng.cpr` are all inside the file and do not overlap.

## What is inside

| extension | files | MB | content |
|---|---:|---:|---|
| `.aim` | 3,409 | 108 | images (decoded by the renderer DLL) |
| `.let` | 934 | 0.5 | tile sprite descriptors (`save-load.md`) |
| `.bmp`, `.tga`, `.jpg` | 755, 318, 27 | 69 | UI images and backgrounds |
| `.lcr` | 287 | 1.8 | creature sprite descriptors |
| `.p2m` | 200 | 0.2 | mission scripts |
| `.wav` | 178 | 14 | sound |
| `.town`, `.spawn`, `.nodes`, `.tow` | 61, 28, 48, 32 | 14 | town data (`save-load.md`) |
| `.editor` | 60 | 13 | map editor data |
| `.pat`, `.pst` | 22, 5 | 6 | missions (`save-game-format.md`) |
| `.ini`, `.txt`, `.lst`, `.dat` | 26, 8, 2, 5 | 1.5 | configuration, lists, navigation matrices |
| `.lgr`, `.locked`, `.gmf` | 47, 28, 1 | 0.8 | not identified |
| `.ttf`, `.ttc` | 3, 1 | 8.5 | fonts |

Top folders: `images/` (4,148), `iso/` (1,882), `musik/` (178), `missions/` (108), `missions_addon/` (93), `scripts/`, `missav/`, `fonts/`,
`navdata/`, `maps/`.

## Open

- The entry's `tag` and whether the loader reads `used_bytes`.
