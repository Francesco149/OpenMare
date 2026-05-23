#!/usr/bin/env python3
"""Dump the SGL function-pointer name table from Patrician3.exe.

The retail binary runtime-resolves 180 sgl_* entries from ddraw_Dll.dll
via FUN_004bad00 (the generic GetProcAddress table-resolver). The table
of (slot_va, symbol_name) records lives at VA 0x006bbc28 with a 68-byte
stride per entry.

Usage:
    nix develop --command python3 tools/analyze/dump_sgl_table.py
        [--exe vendor/original/Patrician3.exe]
        [--va 0x006bbc28] [--count 180]

Output format: one line per record, tab-separated:
    <index>  <slot_va_hex>  <symbol_name>

The slot VAs are addresses in the .data section (writable on load) where
GetProcAddress results live. Thunks in .text (e.g. FUN_004bb780 at
0x004bb780) do `jmp [slot_va]` to dispatch to the resolved sgl_* fn.

See docs/findings/sgl-renderer.md for the engine-side architecture.
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path


def va_to_file_offset(data: bytes, va: int) -> int:
    """Translate a Ghidra VA (preferred-base form) to a file offset."""
    pe_off = struct.unpack_from("<I", data, 0x3c)[0]
    if data[pe_off : pe_off + 4] != b"PE\0\0":
        raise ValueError("not a PE file (missing 'PE\\0\\0' signature)")
    coff = pe_off + 4
    nsections = struct.unpack_from("<H", data, coff + 2)[0]
    size_oh = struct.unpack_from("<H", data, coff + 16)[0]
    opt = coff + 20
    image_base = struct.unpack_from("<I", data, opt + 28)[0]

    sec_off = opt + size_oh
    for i in range(nsections):
        so = sec_off + i * 40
        sec_va = struct.unpack_from("<I", data, so + 12)[0]
        sec_vs = struct.unpack_from("<I", data, so + 8)[0]
        sec_raw = struct.unpack_from("<I", data, so + 20)[0]
        rva = va - image_base
        if sec_va <= rva < sec_va + sec_vs:
            return sec_raw + (rva - sec_va)
    raise ValueError(
        f"VA {va:#x} not in any section (image_base={image_base:#x})"
    )


def dump_table(exe_path: Path, table_va: int, count: int) -> None:
    data = exe_path.read_bytes()
    off = va_to_file_offset(data, table_va)
    for i in range(count):
        rec = off + i * 68
        out_ptr = struct.unpack_from("<I", data, rec)[0]
        name = data[rec + 4 : rec + 68].split(b"\0", 1)[0].decode(
            "latin1", "replace"
        )
        print(f"{i:3d}\t{out_ptr:#010x}\t{name}")


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument(
        "--exe",
        type=Path,
        default=Path("vendor/original/Patrician3.exe"),
        help="path to retail Patrician3.exe (default: vendor symlink)",
    )
    p.add_argument(
        "--va",
        type=lambda s: int(s, 0),
        default=0x006BBC28,
        help="VA of the first table record's `name[0]` (default 0x006bbc28)",
    )
    p.add_argument(
        "--count",
        type=int,
        default=180,
        help="number of records to dump (FUN_004bad00 loop count = 0xb4)",
    )
    args = p.parse_args()
    if not args.exe.is_file():
        print(f"error: {args.exe} not found (run tools/setup.sh?)", file=sys.stderr)
        return 1
    dump_table(args.exe, args.va, args.count)
    return 0


if __name__ == "__main__":
    sys.exit(main())
