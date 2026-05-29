#!/usr/bin/env python3
"""
tools/gen_calltrace_vas.py — emit a Ghidra-VA list for --call-trace.

Reads docs/decompiled/functions.csv and writes a JSON list of engine-proper
function entry VAs for the Frida call tracer to hook (frida_capture.py
--call-trace, default file tools/calltrace_vas.json).

"Engine-proper" = entry below the CRT/MFC/STL tail boundary (0x630000, see
STATUS.md) and non-thunk. Hooking all ~4k is heavy and some functions
destabilise the engine when hooked, so by default we scope to a VA band
(--min/--max) — the render/menu/input band is the cheap, Frida-safe starting
point. Drop the band (--all) once tools/bisect_call_trace_vas.py has vetted
the full set.

Usage:
    # default: render/menu/input band (0x4b0000..0x4c2000)
    nix develop -c python3 tools/gen_calltrace_vas.py
    # custom band:
    tools/gen_calltrace_vas.py --min 0x401000 --max 0x630000 -o tools/calltrace_vas.json
    # everything engine-proper:
    tools/gen_calltrace_vas.py --all
"""
from __future__ import annotations

import argparse
import csv
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FUNCTIONS_CSV = ROOT / "docs" / "decompiled" / "functions.csv"
ENGINE_TAIL_BOUNDARY = 0x630000   # below = engine-proper, above = CRT/MFC/STL tail


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--min", type=lambda s: int(s, 0), default=0x4b0000,
                    help="lowest VA to include (default 0x4b0000)")
    ap.add_argument("--max", type=lambda s: int(s, 0), default=0x4c2000,
                    help="highest VA (exclusive, default 0x4c2000 — "
                         "render/menu/input band)")
    ap.add_argument("--all", action="store_true",
                    help="ignore --min/--max; include all engine-proper "
                         "(non-thunk, entry < 0x630000) functions")
    ap.add_argument("--csv", type=Path, default=FUNCTIONS_CSV)
    ap.add_argument("-o", "--out", type=Path,
                    default=ROOT / "tools" / "calltrace_vas.json")
    args = ap.parse_args()

    lo, hi = (0x401000, ENGINE_TAIL_BOUNDARY) if args.all else (args.min, args.max)

    vas: list[int] = []
    with args.csv.open() as f:
        for row in csv.DictReader(f):
            if (row.get("is_thunk", "").strip().lower() == "true"):
                continue
            va = int(row["entry"], 16)
            if lo <= va < hi:
                vas.append(va)
    vas.sort()

    args.out.write_text(json.dumps(
        {"note": f"engine-proper VAs in [{lo:#x}, {hi:#x}) from "
                 f"{args.csv.name}; --call-trace hook list",
         "min": lo, "max": hi, "count": len(vas), "vas": vas}, indent=0))
    print(f"wrote {len(vas)} VAs in [{lo:#x}, {hi:#x}) → {args.out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
