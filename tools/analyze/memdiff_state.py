#!/usr/bin/env python3
"""
tools/analyze/memdiff_state.py — find the state-discriminating engine globals
from memory-dump-oracle blobs (frida_capture.py --mem-dump).

Given dumps of the SAME address range captured at several engine frames, each
frame tagged with a known game STATE, this finds the dwords (and bytes) that
are **stable within each state but differ between states** — i.e. the globals
that actually encode "which screen are we on", filtered clean of per-frame
noise (frame counter, timers, RNG, mouse, animation phase).

Methodology (the openrecet "state oracle" idea): a real screen-state global is
constant while the screen is static and flips on transition. Per-frame churn is
constant *between* states too only by accident; requiring stability across ≥2
frames per state and a difference across the boundary rejects the churn.

Usage:
    memdiff_state.py --base 0x006d0000 \
        --state menu=runs/probe/memdump_00150_006d0000.bin,runs/probe/memdump_00180_006d0000.bin \
        --state setup=runs/probe/memdump_00230_006d0000.bin,runs/probe/memdump_00300_006d0000.bin

Prints candidate VAs (base+offset) with each state's stable value, as u32 and
as f32, so you can pick the watch/anchor source. `--width` 1/2/4 sets the cell
size (default 4 = dword).
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path


def load(paths: list[Path]) -> list[bytes]:
    out = []
    for p in paths:
        b = p.read_bytes()
        if not b:
            sys.exit(f"memdiff_state: empty dump {p}")
        out.append(b)
    return out


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--base", required=True, help="VA the dumps start at (e.g. 0x006d0000)")
    ap.add_argument("--state", action="append", default=[], required=True,
                    metavar="NAME=f1.bin,f2.bin[,...]",
                    help="a state name + ≥2 dump files captured while in it. Repeatable.")
    ap.add_argument("--width", type=int, default=4, choices=(1, 2, 4),
                    help="cell size in bytes (default 4 = dword)")
    ap.add_argument("--max", type=int, default=200, help="max candidates to print")
    args = ap.parse_args(argv)

    base = int(args.base, 0)
    states: dict[str, list[bytes]] = {}
    for spec in args.state:
        name, _, files = spec.partition("=")
        paths = [Path(f) for f in files.split(",") if f]
        if len(paths) < 2:
            sys.exit(f"memdiff_state: state {name!r} needs ≥2 dumps to prove stability")
        states[name] = load(paths)

    names = list(states)
    length = min(len(b) for blobs in states.values() for b in blobs)
    length -= length % args.width
    w = args.width

    fmt = {1: "B", 2: "<H", 4: "<I"}[w]
    candidates = []
    for off in range(0, length, w):
        # Each state must be internally stable at this cell.
        per_state_val = {}
        stable = True
        for nm, blobs in states.items():
            vals = {struct.unpack_from(fmt, b, off)[0] for b in blobs}
            if len(vals) != 1:
                stable = False
                break
            per_state_val[nm] = next(iter(vals))
        if not stable:
            continue
        # And must differ across at least one state boundary.
        distinct = set(per_state_val.values())
        if len(distinct) < 2:
            continue
        candidates.append((off, per_state_val))

    print(f"memdiff_state: {len(candidates)} state-discriminating "
          f"{w}-byte cell(s) (stable within each of {names}, differ between)\n")
    hdr = "  VA          off    " + "".join(f"{nm:>12}" for nm in names) + "   f32(first)"
    print(hdr)
    print("  " + "-" * (len(hdr) - 2))
    for off, vals in candidates[:args.max]:
        va = base + off
        cells = "".join(f"{vals[nm]:>12}" for nm in names)
        f32 = ""
        if w == 4:
            try:
                f32 = f"{struct.unpack('<f', struct.pack('<I', vals[names[0]]))[0]:.4g}"
            except (struct.error, OverflowError):
                f32 = "?"
        print(f"  0x{va:08x}  +{off:05x} {cells}   {f32}")
    if len(candidates) > args.max:
        print(f"  … {len(candidates) - args.max} more (raise --max)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
