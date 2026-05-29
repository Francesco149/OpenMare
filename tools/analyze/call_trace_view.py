#!/usr/bin/env python3
"""
tools/analyze/call_trace_view.py — per-frame view of a call_trace.jsonl.

Reads a call_trace.jsonl (retail from frida_capture.py --call-trace, or port
from openmare --call-trace), filters to one frame (or summarises all), and
prints an ordered table cross-referenced against docs/decompiled/functions.csv
and the port tree (src/).

The "ported?" column is heuristic (grep src/ for the VA hex / FUN_<offset>) —
a hint, not ground truth: a renamed port without an address comment is a
false negative. Use it to triage which retail-only calls are the next chips.

Usage:
    nix develop -c python3 tools/analyze/call_trace_view.py \\
        --trace runs/retail/call_trace.jsonl --frame 5
    # summary across all frames (call counts per VA):
    tools/analyze/call_trace_view.py --trace runs/retail/call_trace.jsonl
"""
from __future__ import annotations

import argparse
import csv
import json
import subprocess
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
FUNCTIONS_CSV = ROOT / "docs" / "decompiled" / "functions.csv"
SRC_DIR = ROOT / "src"


def load_names() -> dict[int, str]:
    out: dict[int, str] = {}
    if FUNCTIONS_CSV.exists():
        with FUNCTIONS_CSV.open() as f:
            for row in csv.DictReader(f):
                out[int(row["entry"], 16)] = row["name"]
    return out


_pc: dict[int, bool] = {}


def is_ported(va: int) -> bool:
    if va in _pc:
        return _pc[va]
    found = any(subprocess.run(["grep", "-rqiE", p, str(SRC_DIR)],
                               capture_output=True).returncode == 0
                for p in (f"{va:#x}", f"{va:08x}", f"FUN_{va:08x}"))
    _pc[va] = found
    return found


def main() -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--trace", type=Path, required=True)
    ap.add_argument("--frame", type=int, default=None,
                    help="show calls for this frame in invocation order "
                         "(default: per-VA call-count summary over all frames)")
    args = ap.parse_args()

    names = load_names()
    per_frame: dict[int, list[int]] = defaultdict(list)
    for line in args.trace.read_text().splitlines():
        line = line.strip()
        if line:
            d = json.loads(line)
            per_frame[int(d["frame"])].append(int(d["va"]))

    if args.frame is not None:
        vas = per_frame.get(args.frame, [])
        print(f"frame {args.frame}: {len(vas)} call(s)")
        for i, va in enumerate(vas):
            tag = "ported" if is_ported(va) else "UNPORTED"
            print(f"  {i:3} {va:#08x}  {names.get(va,'?'):<28} [{tag}]")
        return 0

    counts: Counter[int] = Counter()
    for vas in per_frame.values():
        counts.update(vas)
    print(f"{len(per_frame)} frame(s), {len(counts)} distinct VA(s):")
    for va, n in counts.most_common():
        tag = "ported" if is_ported(va) else "UNPORTED"
        print(f"  x{n:<5} {va:#08x}  {names.get(va,'?'):<28} [{tag}]")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
