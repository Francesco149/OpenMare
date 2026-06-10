#!/usr/bin/env python3
"""tools/test_trace_studio_triage.py — the S2 triage ranker (analysis/triage).

Pins the divergence-ranking backbone:
  1. rank_labels ranks by gt8 desc, exposes the captured ORDINAL (the drill --at
     index) distinct from the anchor-relative LABEL, and computes the static
     floor + per-row excess above it.
  2. A temporal outlier (one bad frame in an otherwise-flat window) ranks first
     and is the only row outliers() flags; a uniform (static) window flags none.
  3. metric selection (meanabs / differ) and the empty/unknown-metric guards.

Run: nix develop --command python3 tools/test_trace_studio_triage.py
Exits non-zero on failure; prints OK on success.
"""
from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

from trace_studio.analysis import triage as T   # noqa: E402

fails: list[str] = []


def want(cond: bool, msg: str):
    if not cond:
        fails.append(msg)


def main() -> int:
    # ── 1) ordinal vs label, floor, excess ───────────────────────────────────
    # A strided window (start=4, stride=2): labels 4,6,8,10; one bad frame.
    per = [
        {"frame": 4,  "differ": 1000, "meanabs": 5.0,  "gt8": 100},
        {"frame": 6,  "differ": 1000, "meanabs": 40.0, "gt8": 900},   # the outlier
        {"frame": 8,  "differ": 1000, "meanabs": 5.1,  "gt8": 103},   # within 5% of floor
        {"frame": 10, "differ": 1000, "meanabs": 5.0,  "gt8": 100},
    ]
    rows, floor = T.rank_labels(per, "gt8")
    want(floor == 100, f"floor should be min gt8 100, got {floor}")
    want([r["label"] for r in rows] == [6, 8, 4, 10],
         f"gt8 rank order wrong: {[r['label'] for r in rows]}")
    top = rows[0]
    want(top["label"] == 6 and top["ordinal"] == 1,
         f"top row should be label 6 / ordinal 1, got {top}")
    want(top["excess"] == 800, f"top excess should be 900-100=800, got {top['excess']}")
    # ties keep ordinal order (label 4 ordinal 0 before label 10 ordinal 3)
    tied = [r for r in rows if r["gt8"] == 100]
    want([r["ordinal"] for r in tied] == [0, 3],
         f"equal-gt8 rows should keep ordinal order, got {[r['ordinal'] for r in tied]}")

    # ── 2) outliers: one temporal spike flagged; uniform window flags none ───
    outs = T.outliers(rows, floor)
    want([r["label"] for r in outs] == [6],
         f"only label 6 should clear the 5%-above-floor bar, got {[r['label'] for r in outs]}")
    flat = [{"frame": i, "differ": 9, "meanabs": 23.0, "gt8": 805000} for i in range(5)]
    frows, ffloor = T.rank_labels(flat, "gt8")
    want(ffloor == 805000 and all(r["excess"] == 0 for r in frows),
         "a uniform window should have excess 0 everywhere")
    want(T.outliers(frows, ffloor) == [],
         "a uniform (static) window should flag no outliers")

    # ── 3) metric selection + guards ─────────────────────────────────────────
    rows_ma, floor_ma = T.rank_labels(per, "meanabs")
    want(rows_ma[0]["label"] == 6 and abs(floor_ma - 5.0) < 1e-9,
         f"meanabs ranking/floor wrong: top={rows_ma[0]['label']} floor={floor_ma}")
    # differ is flat here → ranking falls back to stable ordinal order
    rows_d, floor_d = T.rank_labels(per, "differ")
    want(floor_d == 1000 and [r["ordinal"] for r in rows_d] == [0, 1, 2, 3],
         f"flat-differ ranking should keep ordinal order, got {[r['ordinal'] for r in rows_d]}")
    want(T.rank_labels([], "gt8") == ([], 0), "empty per_frame should give ([],0)")
    try:
        T.rank_labels(per, "bogus")
        want(False, "unknown metric should raise ValueError")
    except ValueError:
        pass

    if fails:
        print("FAIL: trace_studio triage\n  " + "\n  ".join(fails))
        return 1
    print("OK: trace_studio triage (ordinal/label/floor/excess + outliers + metrics)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
