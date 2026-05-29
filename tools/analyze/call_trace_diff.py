#!/usr/bin/env python3
"""
tools/analyze/call_trace_diff.py — retail ↔ port call-trace diff.

Reads two call_trace.jsonl files ({"va", "ret_va", "frame"} per line):
  retail — tools/frida_capture.py --call-trace (va = Ghidra VA, frame =
           engine var_frame_counter)
  port   — openmare(-debug).exe --call-trace (va = the engine VA a ported
           function declares via CALL_TRACE_ENTER; frame = g_frame_counter)

Per aligned frame reports:
  • overlap     — VAs both sides called (candidates for I/O / state diff)
  • retail-only — VAs retail called that the port did not. Either an
                  UNPORTED engine function (= a chip to do) or a ported
                  function missing its CALL_TRACE_ENTER probe.
  • port-only   — VAs the port called that retail didn't (= structural
                  divergence, or a probe with a wrong VA argument).

Frame alignment (absolute frame counts are NOT deterministic across runs —
see docs/plans/parity-diff-machinery.md):
  • default            retail_frame == port_frame
  • --align-on-first 0xVA
                       renumber each side relative to the first frame that
                       VA fired (frame 0 = anchor). The robust default for
                       cross-run comparison.
  • --retail-frame-offset D   shift retail frames by D before matching
  • --retail-frame N --port-frame M   compare a single frame on each side
  • --window           when comparing all frames, also print a UNION diff
                       over every aligned frame (set overlap across the run)

VAs are cross-referenced against docs/decompiled/functions.csv (names) and
flagged ported? by grepping src/ for the VA hex / FUN_<offset> (heuristic —
a hint, not ground truth).

Usage:
    nix develop -c python3 tools/analyze/call_trace_diff.py \\
        --retail runs/retail/call_trace.jsonl \\
        --port   runs/port/call_trace.jsonl \\
        --align-on-first 0x4b8a40
"""
from __future__ import annotations

import argparse
import csv
import json
import subprocess
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
FUNCTIONS_CSV = ROOT / "docs" / "decompiled" / "functions.csv"
SRC_DIR = ROOT / "src"


def load_trace(path: Path) -> dict[int, set[int]]:
    """frame -> set(va)."""
    out: dict[int, set[int]] = defaultdict(set)
    for line in path.read_text().splitlines():
        line = line.strip()
        if not line:
            continue
        d = json.loads(line)
        out[int(d["frame"])].add(int(d["va"]))
    return out


def load_names() -> dict[int, str]:
    out: dict[int, str] = {}
    if not FUNCTIONS_CSV.exists():
        return out
    with FUNCTIONS_CSV.open() as f:
        for row in csv.DictReader(f):
            out[int(row["entry"], 16)] = row["name"]
    return out


def first_frame_with(trace: dict[int, set[int]], va: int) -> int | None:
    hits = [f for f, vas in trace.items() if va in vas]
    return min(hits) if hits else None


_ported_cache: dict[int, bool] = {}


def is_ported(va: int) -> bool:
    """Heuristic: grep src/ for the VA hex or FUN_<offset>."""
    if va in _ported_cache:
        return _ported_cache[va]
    pats = [f"{va:#x}", f"{va:08x}", f"FUN_{va:08x}"]
    found = False
    for p in pats:
        r = subprocess.run(["grep", "-rqiE", p, str(SRC_DIR)],
                           capture_output=True)
        if r.returncode == 0:
            found = True
            break
    _ported_cache[va] = found
    return found


def fmt_va(va: int, names: dict[int, str]) -> str:
    nm = names.get(va, "?")
    tag = "ported" if is_ported(va) else "UNPORTED"
    return f"  {va:#08x}  {nm:<28} [{tag}]"


def report(retail: set[int], port: set[int], names: dict[int, str],
           label: str) -> None:
    overlap = retail & port
    retail_only = retail - port
    port_only = port - retail
    print(f"\n=== {label} ===")
    print(f"  overlap={len(overlap)}  retail-only={len(retail_only)}  "
          f"port-only={len(port_only)}")
    if retail_only:
        print(" retail-only (unported fn, or ported but un-probed):")
        for va in sorted(retail_only):
            print(fmt_va(va, names))
    if port_only:
        print(" port-only (divergence / bad probe VA):")
        for va in sorted(port_only):
            print(fmt_va(va, names))


def main() -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--retail", type=Path, required=True)
    ap.add_argument("--port", type=Path, required=True)
    ap.add_argument("--align-on-first", type=lambda s: int(s, 0), default=None,
                    metavar="0xVA", help="anchor: renumber each side relative "
                    "to the first frame this VA fired")
    ap.add_argument("--retail-frame-offset", type=int, default=0)
    ap.add_argument("--retail-frame", type=int, default=None)
    ap.add_argument("--port-frame", type=int, default=None)
    ap.add_argument("--window", action="store_true",
                    help="also print a union diff over all aligned frames")
    args = ap.parse_args()

    retail = load_trace(args.retail)
    port = load_trace(args.port)
    names = load_names()

    # Single-frame mode.
    if args.retail_frame is not None and args.port_frame is not None:
        report(retail.get(args.retail_frame, set()),
               port.get(args.port_frame, set()), names,
               f"retail frame {args.retail_frame} vs port frame {args.port_frame}")
        return 0

    offset = args.retail_frame_offset
    if args.align_on_first is not None:
        rf = first_frame_with(retail, args.align_on_first)
        pf = first_frame_with(port, args.align_on_first)
        if rf is None or pf is None:
            ap.error(f"--align-on-first {args.align_on_first:#x}: not found in "
                     f"{'retail' if rf is None else 'port'} trace")
        offset = pf - rf   # retail_frame + offset → port_frame space
        print(f"[anchor {args.align_on_first:#x}] retail first@{rf} "
              f"port first@{pf} → retail offset {offset:+d}")

    # Per-frame diff in the common (port-frame) space.
    aligned = sorted({f + offset for f in retail} & set(port))
    if not aligned:
        print("no overlapping frames after alignment")
        return 1
    union_r: set[int] = set()
    union_p: set[int] = set()
    for pf in aligned:
        r = retail.get(pf - offset, set())
        p = port.get(pf, set())
        union_r |= r
        union_p |= p
        if r != p:
            report(r, p, names, f"frame {pf}")
    if args.window:
        report(union_r, union_p, names, "UNION over all aligned frames")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
