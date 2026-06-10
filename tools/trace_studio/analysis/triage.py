"""analysis/triage.py — rank a session's labels by divergence (S2).

"Find the worst frames fast." Reads the diff curve `diff.per_frame` (built by
pixeldiff.build_diff) and ranks labels by a divergence metric so the most
divergent frames surface immediately instead of scrubbing the ribbon by hand.

Default metric is **gt8** — pixels with any channel |Δ| > 8, the project's
bit-clean criterion. `differ` (any 1-LSB pixel) is dominated by the global
16-bit-565-vs-32-bit noise floor and so ranks everything the same; gt8 sees
through it (pixeldiff.py says as much). We also report the **static floor**
(min metric across the window) and each label's **excess** above it, so a
*temporal* divergence (an animation the port gets wrong on specific frames)
stands out from the *constant* divergence (unported widgets + 565 noise) that
sits on every frame of a static session.

Pure + side-effect-free so it is unit-testable; the CLI formatter lives in
cli.cmd_triage.
"""
from __future__ import annotations

METRICS = ("gt8", "meanabs", "differ")


def rank_labels(per_frame: list[dict], metric: str = "gt8"):
    """Rank `per_frame` (pixeldiff order == captured ordinal) by `metric` desc.

    Returns (rows, floor):
      rows  — list of {ordinal, label, gt8, meanabs, differ, excess}, sorted by
              `metric` descending (ties keep ordinal order, so equal frames read
              low-label-first). `ordinal` is the viewer/`drill --at` index;
              `label` is the anchor-relative frame number.
      floor — min(`metric`) across the window: the static divergence baseline.
              `excess = metric - floor` per row (0 on every frame of a session
              whose divergence is constant).
    """
    if metric not in METRICS:
        raise ValueError(f"unknown metric {metric!r} (want one of {METRICS})")
    if not per_frame:
        return [], 0

    def m(e):
        return e.get(metric, 0)

    floor = min(m(e) for e in per_frame)
    rows = []
    for ordinal, e in enumerate(per_frame):
        rows.append({
            "ordinal": ordinal,
            "label": e.get("frame", ordinal),
            "gt8": e.get("gt8", 0),
            "meanabs": e.get("meanabs", 0.0),
            "differ": e.get("differ", 0),
            "excess": m(e) - floor,
        })
    # stable sort: Python's sort is stable, so equal-metric rows keep the
    # ordinal order they were appended in (low ordinal/label first).
    rows.sort(key=lambda r: r[metric], reverse=True)
    return rows, floor


def outliers(rows: list[dict], floor: int | float, rel: float = 0.05):
    """The rows whose `metric` rises more than `rel` (default 5 %) above the
    static floor — i.e. frame-specific divergences worth drilling. Uses the
    already-computed `excess`. floor==0 (a fully-clean baseline) treats any
    excess>0 as an outlier."""
    thresh = floor * rel
    return [r for r in rows if r["excess"] > thresh]
