#!/usr/bin/env python3
r"""tile_table.py — reconstruct the CLightningView `+0x98` tile-sprite table.

The scrollmap terrain renderer (`FUN_00590f30`) blits each world-grid cell by
indexing a per-tile-id sprite array at `view+0x98`:

    sprite = ((Sprite**)view->p98)[cell.tile_id];   // view+0x98 = container+0x04
    sprite->vtable[0x18](canvas, x, y, cell.sub_id); // blit

That array is built once, at Gamescreen init, by the loader `FUN_00589360`
(a CLightningView method, reached from `FUN_00424d50` line ~1282). The loader:

  1. reads `iso\let\files.lst` — a NUL-separated manifest of `*.let` tile files
     (`TilePath`/`TileFormat` come from `scripts/iso.ini` `[LIGHTNINGVIEW0]`);
  2. for each `<name>.let`, opens it through the archiver and reads two fields:
       - `FUN_00551300`: seek to **offset 2**, read u16 -> **tile_id**
       - `FUN_005512d0`: seek to **offset 4**, read u32 -> sprite param
  3. creates a sprite (`FUN_0054f7e0(param, 0, 1)`) and registers it at
     `table[tile_id]` via `FUN_00586d90` (a grow-by-+100 Sprite* vector whose
     base lives at container+0x04 == view+0x98), then loads the graphic via
     `table[tile_id]->vtable[0x34](path)`.

This tool reproduces step 1+2 offline straight from the CPR archive: it walks
`iso\let\files.lst`, parses each `.let` header, and emits the
**tile_id -> (file, param)** map — i.e. exactly the mapping the port needs to
drive a faithful (or placeholder) terrain blit. With `--town <file.town>` it
cross-checks that every tile_id used by a real town grid resolves to a `.let`.

See `docs/findings/save-load.md` ("The +0x98 tile-sprite-table loader") and
engine-quirk #42.
"""
from __future__ import annotations

import argparse
import struct
import sys
from collections import Counter
from pathlib import Path

# Import the sibling CPR parser.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "extract"))
import cpr  # noqa: E402

LET_DIR = "iso/let/"
LET_MANIFEST = LET_DIR + "files.lst"
LET_MAGIC = 0x5200  # u16@0 of every .let; constant format tag.


def _norm(path: str) -> str:
    """Normalise a CPR path for lookup: backslashes -> forward, lowercased."""
    return path.replace("\\", "/").lower()


def _index_archive(blob) -> dict[str, "cpr.IndexEntry"]:
    """path(normalised) -> IndexEntry for every file in the archive."""
    out: dict[str, cpr.IndexEntry] = {}
    for _chunk, _hdr, ent in cpr.iter_entries(blob):
        out[_norm(ent.path)] = ent
    return out


def _payload(blob, ent: "cpr.IndexEntry") -> bytes:
    return bytes(blob[ent.offset:ent.offset + ent.size])


def build_map(cpr_path: Path):
    """Return (id2file, magics) where id2file[tile_id] = (name, param, size)."""
    blob, holder = cpr.open_cpr(cpr_path)
    try:
        idx = _index_archive(blob)
        man = idx.get(_norm(LET_MANIFEST))
        if man is None:
            raise SystemExit(f"{cpr_path}: no {LET_MANIFEST} in archive")
        names = [n.decode("latin-1")
                 for n in _payload(blob, man).split(b"\x00") if n]

        id2file: dict[int, tuple[str, int, int]] = {}
        magics: Counter[int] = Counter()
        missing: list[str] = []
        for nm in names:
            ent = idx.get(_norm(LET_DIR + nm))
            if ent is None:
                missing.append(nm)
                continue
            hdr = _payload(blob, ent)[:8]
            if len(hdr) < 8:
                missing.append(nm)
                continue
            # .let header: { u16 magic@0, u16 tile_id@2, u32 param@4, ... }
            magic, tile_id, param = struct.unpack_from("<HHI", hdr, 0)
            magics[magic] += 1
            id2file[tile_id] = (nm, param, ent.size)
        return id2file, magics, names, missing
    finally:
        if holder is not None:
            del holder


def _first_aim(payload: bytes) -> "str | None":
    """The first embedded `.aim` image path inside a `.let` payload, or None.

    A `.let` is a sprite descriptor: a per-class header followed by
    length-prefixed `{u32 len, char[len] path}` strings naming the `.aim`
    images the SGL sprite-load (vtable[0x34]) decodes. The first such `.aim`
    is the authoritative descriptor of *what the tile is* — numeric `.let`
    filenames (`2_9.let`, `1_1.let`) all share one base image (e.g.
    `wasser_neu.aim`), so the filename is useless for classification but the
    `.aim` basename is not."""
    i, n = 0, len(payload)
    while i + 4 <= n:
        L = struct.unpack_from("<I", payload, i)[0]
        if 4 <= L <= 256 and i + 4 + L <= n:
            s = payload[i + 4:i + 4 + L]
            if s and s[-1] == 0 and all(32 <= b < 127 for b in s[:-1]) \
                    and b".aim" in s.lower():
                return s[:-1].decode("latin-1")
        i += 1
    return None


def build_aim_map(cpr_path: Path) -> "dict[int, str]":
    """tile_id -> first `.aim` basename (lowercased, no dir, no extension)."""
    blob, holder = cpr.open_cpr(cpr_path)
    try:
        idx = _index_archive(blob)
        man = idx.get(_norm(LET_MANIFEST))
        if man is None:
            raise SystemExit(f"{cpr_path}: no {LET_MANIFEST} in archive")
        names = [n.decode("latin-1")
                 for n in _payload(blob, man).split(b"\x00") if n]
        out: "dict[int, str]" = {}
        for nm in names:
            ent = idx.get(_norm(LET_DIR + nm))
            if ent is None:
                continue
            d = _payload(blob, ent)
            if len(d) < 8:
                continue
            tile_id = struct.unpack_from("<H", d, 2)[0]
            aim = _first_aim(d)
            if aim:
                base = aim.replace("\\", "/").rsplit("/", 1)[-1]
                if base.lower().endswith(".aim"):
                    base = base[:-4]
                out[tile_id] = base.lower()
        return out
    finally:
        if holder is not None:
            del holder


def _grid_ids(town_path: Path) -> set[int]:
    """Distinct non-zero tile_ids across both layers of a .town grid."""
    data = town_path.read_bytes()
    W = struct.unpack_from("<i", data, 2)[0]
    H = struct.unpack_from("<i", data, 6)[0]
    cells = W * H
    ids: set[int] = set()
    for layer in (10, 10 + cells * 4):
        for i in range(cells):
            ids.add(struct.unpack_from("<H", data, layer + i * 4)[0])
    ids.discard(0)
    return ids


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cpr", type=Path,
                    help="CPR archive containing iso/let/ (p2arch0_eng.cpr)")
    ap.add_argument("--town", type=Path, default=None,
                    help="cross-check coverage against a .town grid")
    ap.add_argument("--csv", action="store_true",
                    help="emit tile_id,file,param,bytes for every tile")
    ap.add_argument("--limit", type=int, default=16,
                    help="rows to show in the summary head (default 16)")
    args = ap.parse_args(argv)

    id2file, magics, names, missing = build_map(args.cpr)
    ids = sorted(id2file)

    if args.csv:
        print("tile_id,file,param,bytes")
        for t in ids:
            nm, param, sz = id2file[t]
            print(f"{t},{nm},{param},{sz}")
        return 0

    print(f"manifest entries : {len(names)}")
    print(f"parsed .let files: {len(id2file)}")
    if missing:
        print(f"missing/short    : {len(missing)} (e.g. {missing[:3]})")
    print(f"magic@0          : " +
          ", ".join(f"0x{m:04x}×{c}" for m, c in magics.most_common(4)))
    if ids:
        print(f"tile_id range    : {min(ids)}..{max(ids)}  "
              f"({len(ids)} distinct, "
              f"{'no dups' if len(ids) == len(id2file) else 'DUPES'})")
    print(f"\nfirst {args.limit} tiles (id -> file [param]):")
    for t in ids[:args.limit]:
        nm, param, sz = id2file[t]
        print(f"  {t:4d}  {nm:28s}  param={param:<6d} {sz}B")

    if args.town:
        grid = _grid_ids(args.town)
        have = set(id2file)
        uncovered = sorted(grid - have)
        print(f"\n--- coverage vs {args.town.name} ---")
        print(f"grid distinct ids: {len(grid)}  range {min(grid)}..{max(grid)}")
        print(f"covered by a .let: {len(grid & have)}/{len(grid)}")
        if uncovered:
            print(f"UNCOVERED ({len(uncovered)}): {uncovered[:20]}")
            return 1
        print("coverage: 100% — every grid tile_id resolves to a .let")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
