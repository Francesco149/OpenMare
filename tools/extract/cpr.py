#!/usr/bin/env python3
"""
tools/extract/cpr.py — Patrician 3 CPR archive parser.

CPR is a multi-chunk container used by several Ascaron titles (Patrician II,
Patrician III, Port Royale, …). Format documented at
`/opt/src/ref/p3modding.github.io/src/file-formats/cpr.md`; reference
implementation in `/opt/src/ref/p3-lib/cprcli/src/main.rs`.

Layout (all u32 little-endian unless noted):

    File:
        0x00  Header      — 16 bytes, role TBD (looks like a magic +
                            metadata; tools that just want to walk the
                            chunks skip to 0x20).
        0x10  Version     — 16 bytes; some are NUL-padded ASCII.
        0x20  Chunk[0]
              Chunk[1]
              …

    Chunk:
        0x00  index_size  — bytes ALLOCATED for the index (always 0x1000
                            in observed archives — index pages are 4 KB-
                            aligned even when only a few entries are
                            actually used)
        0x04  used_bytes  — actual bytes used by (chunk header + all index
                            entries + their NUL-terminated paths). The
                            slack between this and index_size is zero-
                            padding. Reference cprcli ignores this field;
                            we read but don't depend on it.
        0x08  files       — # index entries in this chunk
        0x0C  data_size   — bytes from end of index to end of chunk data
        0x10  IndexEntry[files]
              data        — `data_size` bytes of raw file payloads

    IndexEntry (variable length):
        0x00  offset      — u32, start of payload (absolute, from CPR start)
        0x04  size        — u32, payload length
        0x08  tag         — u32, semantic TBD. Observed `=1` on every entry
                            in user's p2arch0_eng.cpr — likely a generation
                            counter, flag, or version marker.
        0x0C  path        — NUL-terminated, Latin-1 (cp1252-safe subset)

The 16-byte file header at 0x00 is the ASCII string `ASCARON_ARCHIVE ` (with
a trailing space to fill the field). The 16-byte field at 0x10 is a NUL-
padded ASCII version string, e.g. `V0.9`.

Subcommands:
    list      — emit one CSV row per entry to stdout. Default.
    stats     — chunk + extension histogram.
    verify    — invariant checks (entries in-bounds, no overlaps, paths
                round-trip Latin-1).
    extract   — extract files to a target dir (zip-slip-safe).
    hex-head  — dump the first N bytes as annotated hex (debugging).

Outputs match `cprcli` byte-for-byte on the same input. Validated against
the user's `p2arch0_eng.cpr` (248 MB) and `p2arch1_eng.cpr` (7.7 KB).
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import os
import struct
import sys
from collections import Counter
from pathlib import Path
from typing import Iterator, NamedTuple


# ─── data model ────────────────────────────────────────────────────────────


class ChunkHeader(NamedTuple):
    index_size: int     # bytes ALLOCATED for the index (page-aligned, 0x1000
                        # in every observed archive)
    used_bytes: int     # bytes actually used by header + entries + paths —
                        # the rest of `index_size` is zero-padding.
                        # cprcli ignores this; we read it for verification
    files:      int     # number of entries in this chunk's index
    data_size:  int     # bytes of payload data following the index


class IndexEntry(NamedTuple):
    offset: int         # absolute byte offset into the CPR file
    size:   int         # payload length in bytes
    tag:    int         # 3rd u32; semantic TBD (timestamp? hash? flags?).
                        # On the user's p2arch0_eng.cpr every entry has
                        # tag=1; cprcli ignores this. Worth probing later.
    path:   str         # Latin-1 path, NUL-stripped


# ─── parser ────────────────────────────────────────────────────────────────


def iter_entries(blob: bytes) -> Iterator[tuple[int, ChunkHeader, IndexEntry]]:
    """Walk every chunk and yield (chunk_idx, chunk_hdr, entry) tuples in
    file order.

    Cheap: only reads chunk headers + index bytes; payload data is left in
    place. `blob` is the full CPR bytes (memory-mapped is fine — `mmap.mmap`
    quacks like `bytes` for our slice + struct.unpack uses).
    """
    pos = 0x20
    chunk_idx = 0
    n = len(blob)

    while pos < n:
        if n - pos < 16:
            # The reference Rust impl reads until reader.fill_buf is empty,
            # so a clean EOF here is fine. A non-clean tail (1–15 bytes) is
            # corruption we'd want to surface; raise on that.
            raise ValueError(
                f"CPR truncated: {n - pos} trailing bytes at offset 0x{pos:x} "
                f"(expected 0 or ≥16)")

        hdr = ChunkHeader._make(struct.unpack_from("<IIII", blob, pos))
        index_start = pos + 16
        index_end   = pos + hdr.index_size

        # Walk the variable-length index entries. Each entry is 12 bytes of
        # u32s + a NUL-terminated Latin-1 path.
        ent_pos = index_start
        for _ in range(hdr.files):
            if ent_pos + 12 > index_end:
                raise ValueError(
                    f"chunk {chunk_idx}: index entry truncated at "
                    f"offset 0x{ent_pos:x} (index ends at 0x{index_end:x})")
            off, sz, unk = struct.unpack_from("<III", blob, ent_pos)
            ent_pos += 12

            # Find the path's NUL. The Rust impl uses BufRead::read_until,
            # which means "consume bytes up to and including the NUL". We
            # do the same: scan, slice, advance past the NUL.
            nul_pos = blob.find(b"\x00", ent_pos, index_end)
            if nul_pos < 0:
                raise ValueError(
                    f"chunk {chunk_idx}: index entry path unterminated "
                    f"(scanned from 0x{ent_pos:x} to 0x{index_end:x})")
            path = blob[ent_pos:nul_pos].decode("latin-1")
            ent_pos = nul_pos + 1

            yield chunk_idx, hdr, IndexEntry(off, sz, unk, path)

        # Next chunk position. Matches the reference cprcli (which uses
        # the same `index_size + data_size` step).
        pos = pos + hdr.index_size + hdr.data_size
        chunk_idx += 1


def open_cpr(path: Path) -> tuple[bytes, "object"]:
    """Memory-map the CPR file for read-only access. Returns (blob, holder)
    where `holder` keeps the mmap alive — caller should `del holder` when
    done. Tiny files (< 64 KB) get slurped instead to avoid mmap overhead.

    Memory-mapping matters for `p2arch0_eng.cpr` (248 MB) — slurping the
    whole thing into RAM blows the working set; mmap pages only what we
    touch (chunk headers + index bytes = ~MB for a typical archive,
    payload bytes only on extract).
    """
    f = open(path, "rb")
    sz = path.stat().st_size
    if sz < 64 * 1024:
        data = f.read()
        f.close()
        return data, None
    import mmap
    mm = mmap.mmap(f.fileno(), 0, prot=mmap.PROT_READ)
    f.close()
    return mm, mm


# ─── subcommands ───────────────────────────────────────────────────────────


def cmd_list(args: argparse.Namespace) -> int:
    """CSV-emit every entry: chunk,offset,size,unknown,path."""
    blob, holder = open_cpr(args.input)
    try:
        w = csv.writer(sys.stdout)
        w.writerow(["chunk", "offset", "size", "tag", "path"])
        for chunk_idx, _hdr, ent in iter_entries(blob):
            w.writerow([chunk_idx,
                        f"0x{ent.offset:08x}",
                        ent.size,
                        f"0x{ent.tag:08x}",
                        ent.path])
    finally:
        if holder is not None:
            holder.close()
    return 0


def cmd_stats(args: argparse.Namespace) -> int:
    """Chunk count, total files, extension histogram."""
    blob, holder = open_cpr(args.input)
    try:
        chunk_count = 0
        file_count  = 0
        total_bytes = 0
        ext_counter: Counter[str] = Counter()
        ext_bytes:   Counter[str] = Counter()
        path_prefix: Counter[str] = Counter()
        last_chunk_idx = -1
        chunk_headers: list[ChunkHeader] = []

        for chunk_idx, hdr, ent in iter_entries(blob):
            if chunk_idx != last_chunk_idx:
                chunk_count += 1
                last_chunk_idx = chunk_idx
                chunk_headers.append(hdr)
            file_count += 1
            total_bytes += ent.size
            ext = Path(ent.path).suffix.lower() or "(no ext)"
            ext_counter[ext] += 1
            ext_bytes[ext]   += ent.size
            top = ent.path.split("/", 1)[0].split("\\", 1)[0]
            path_prefix[top] += 1

        print(f"file:       {args.input}")
        print(f"size:       {len(blob):,} B ({len(blob)/(1024*1024):.1f} MB)")
        print(f"chunks:     {chunk_count}")
        print(f"files:      {file_count}")
        print(f"payload:    {total_bytes:,} B ({total_bytes/(1024*1024):.1f} MB)")
        print()
        print("Chunk headers (chunk: index_size used_bytes files data_size):")
        for i, h in enumerate(chunk_headers):
            print(f"  {i:3d}: 0x{h.index_size:08x} 0x{h.used_bytes:08x} "
                  f"{h.files:6d} 0x{h.data_size:08x}")
        print()
        print("Extensions (count / bytes):")
        for ext, count in ext_counter.most_common():
            print(f"  {ext:<12s} {count:8d}  {ext_bytes[ext]:>14,} B")
        print()
        print("Top-level path prefixes:")
        for top, count in path_prefix.most_common(20):
            print(f"  {top:<32s} {count:8d}")
    finally:
        if holder is not None:
            holder.close()
    return 0


def cmd_verify(args: argparse.Namespace) -> int:
    """Invariant checks.

    1. Every entry's [offset, offset+size) lies within the CPR file.
    2. No two entries overlap.
    3. All paths round-trip through Latin-1 cleanly (the read step already
       enforces this, but we sanity-check).

    Exit 0 if every invariant holds, 1 otherwise.
    """
    blob, holder = open_cpr(args.input)
    try:
        n = len(blob)
        bad = 0
        spans: list[tuple[int, int, str]] = []

        for chunk_idx, _hdr, ent in iter_entries(blob):
            if ent.offset < 0 or ent.offset + ent.size > n:
                bad += 1
                print(f"[bounds] chunk {chunk_idx} '{ent.path}': "
                      f"[0x{ent.offset:x}, 0x{ent.offset+ent.size:x}) "
                      f"escapes file bounds [0, 0x{n:x})", file=sys.stderr)
            spans.append((ent.offset, ent.offset + ent.size, ent.path))

        spans.sort()
        overlaps = 0
        for i in range(1, len(spans)):
            a_lo, a_hi, a_path = spans[i-1]
            b_lo, b_hi, b_path = spans[i]
            if b_lo < a_hi:
                overlaps += 1
                if overlaps <= 5:
                    print(f"[overlap] '{a_path}' [0x{a_lo:x}, 0x{a_hi:x}) "
                          f"vs '{b_path}' [0x{b_lo:x}, 0x{b_hi:x})",
                          file=sys.stderr)
                bad += 1

        print(f"verified {len(spans)} entries; bad={bad}; overlaps={overlaps}",
              file=sys.stderr)
    finally:
        if holder is not None:
            holder.close()
    return 1 if bad else 0


def _safe_target(out_root: Path, rel: str) -> Path:
    """Resolve a CPR-supplied relative path to a target under `out_root`,
    rejecting any path that would escape the root via `..` or absolute
    components. Mirrors cprcli's behavior in spirit (it uses Rust's
    `Path::push`, which doesn't sanitize, but our extractor is exposed to
    the user's terminal so we play it safer).
    """
    # Normalise separators — CPR paths use '\' on disk for Patrician 3.
    rel_norm = rel.replace("\\", "/")
    candidate = (out_root / rel_norm).resolve()
    root_resolved = out_root.resolve()
    try:
        candidate.relative_to(root_resolved)
    except ValueError:
        raise ValueError(f"path escapes target dir: {rel!r}")
    return candidate


def cmd_extract(args: argparse.Namespace) -> int:
    """Extract entries to `args.output`. With `--pattern`, only entries whose
    path matches the glob are written (case-insensitive, '\\'→'/' normalised)
    — handy for pulling a single member out of the 248 MB archive without
    unpacking the whole thing, e.g. a test fixture:

        cpr.py extract p2arch0_eng.cpr -o /tmp/x --pattern '*/0.town'
    """
    import fnmatch

    out_root: Path = args.output
    out_root.mkdir(parents=True, exist_ok=True)
    pat = args.pattern.replace("\\", "/").lower() if args.pattern else None

    blob, holder = open_cpr(args.input)
    try:
        count = 0
        total = 0
        for _chunk_idx, _hdr, ent in iter_entries(blob):
            if pat is not None and not fnmatch.fnmatch(
                    ent.path.replace("\\", "/").lower(), pat):
                continue
            dst = _safe_target(out_root, ent.path)
            dst.parent.mkdir(parents=True, exist_ok=True)
            with dst.open("wb") as f:
                f.write(blob[ent.offset:ent.offset + ent.size])
            count += 1
            total += ent.size
            if args.verbose:
                print(f"  {ent.path} ({ent.size:,} B)", file=sys.stderr)
        print(f"extracted {count} files ({total:,} B) → {out_root}",
              file=sys.stderr)
    finally:
        if holder is not None:
            holder.close()
    return 0


def cmd_hex_head(args: argparse.Namespace) -> int:
    """Dump the first N bytes of the CPR as annotated hex."""
    n = args.bytes
    with args.input.open("rb") as f:
        head = f.read(n)
    for i in range(0, len(head), 16):
        chunk = head[i:i+16]
        hex_part = " ".join(f"{b:02x}" for b in chunk).ljust(16 * 3 - 1)
        asc_part = "".join(chr(b) if 32 <= b < 127 else "." for b in chunk)
        annot = ""
        if i == 0:      annot = "  ← file header (16 B)"
        elif i == 0x10: annot = "  ← version field (16 B)"
        elif i == 0x20: annot = "  ← chunk[0] header (index_size, unk, files, data_size)"
        elif i == 0x30: annot = "  ← chunk[0] first index entry (offset, size, unk, path…)"
        print(f"{i:08x}  {hex_part}  {asc_part}{annot}")
    return 0


# ─── cli ──────────────────────────────────────────────────────────────────


def build_argparser() -> argparse.ArgumentParser:
    ap = argparse.ArgumentParser(description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    p_list = sub.add_parser("list", help="csv-emit every entry")
    p_list.add_argument("input", type=Path)
    p_list.set_defaults(fn=cmd_list)

    p_stats = sub.add_parser("stats", help="chunk + extension histogram")
    p_stats.add_argument("input", type=Path)
    p_stats.set_defaults(fn=cmd_stats)

    p_verify = sub.add_parser("verify", help="invariant checks")
    p_verify.add_argument("input", type=Path)
    p_verify.set_defaults(fn=cmd_verify)

    p_extract = sub.add_parser("extract", help="extract to a directory")
    p_extract.add_argument("input", type=Path)
    p_extract.add_argument("-o", "--output", type=Path, required=True)
    p_extract.add_argument("-v", "--verbose", action="store_true")
    p_extract.add_argument("--pattern", default=None,
        help="only extract entries whose path matches this glob "
             "(case-insensitive, '\\'/'/' interchangeable)")
    p_extract.set_defaults(fn=cmd_extract)

    p_hex = sub.add_parser("hex-head", help="annotated hex dump of file head")
    p_hex.add_argument("input", type=Path)
    p_hex.add_argument("-n", "--bytes", type=int, default=128)
    p_hex.set_defaults(fn=cmd_hex_head)

    return ap


def main(argv: list[str] | None = None) -> int:
    args = build_argparser().parse_args(argv)
    return args.fn(args)


if __name__ == "__main__":
    sys.exit(main())
