"""analysis/zoom.py — render a NEAREST zoom triptych for a captured label (S2).

The studio's box→pixel-detail render: given a session, an anchor-relative LABEL
and an optional box (the SPA's box-select, `[x0,y0,x1,y1]` in native frame px),
crop the port + retail frame PNGs to the box, NEAREST-upscale ≥3× (the project's
zoom-3to1 rule), and lay them out port│retail│Δ — the same artifact the manual
`tools/analyze/zoom_compare.py` loop produced, now session-aware and on disk so
it can be pushed to the llm-feed (analysis/feed) or banked in findings.

The NEAREST renderer itself is the single source of truth in zoom_compare; this
module only does the session→frame-file resolution + box→crop conversion + the
output path. Pure filesystem in/out, so it is unit-testable with synthetic
frames (no capture, no feed).
"""
from __future__ import annotations

from pathlib import Path

# zoom_compare lives in tools/analyze; tools/ is on sys.path via trace_studio.paths.
from analyze.zoom_compare import render_sheet

# Δ panel threshold: the project's bit-clean criterion is >8/ch (== triage gt8),
# so the red-tint flags exactly the structural divergence, not the global 565
# 1-LSB noise floor that zoom_compare's standalone default (12) also tolerates.
DIFF_THRESHOLD = 8
# Box renders are pixel-detail; floor the upscale at 3:1 (the zoom-3to1 rule).
MIN_BOX_FACTOR = 3
# Friendly panel labels by capture side.
SIDE_LABELS = {"port": "openmare", "retail": "retail"}


def frame_path(sess_dir: Path, side: str, label: int) -> Path:
    """The label-named frame png the drivers/transport wrote for `side`."""
    return Path(sess_dir) / side / "frames" / f"frame_{int(label):05d}.png"


def box_to_crop(box):
    """SPA box `[x0,y0,x1,y1]` (corners, native px) → zoom_compare crop
    `(x,y,w,h)`; corners are sorted so a drag in any direction works. Returns
    None for a falsy/whole-frame box."""
    if not box:
        return None
    x0, y0, x1, y1 = (int(v) for v in box)
    x0, x1 = sorted((x0, x1))
    y0, y1 = sorted((y0, y1))
    return (x0, y0, max(1, x1 - x0), max(1, y1 - y0))


def zoom_name(label: int, box, factor: int) -> str:
    """Deterministic output filename (re-rendering the same box overwrites)."""
    crop = box_to_crop(box)
    if crop:
        x, y, w, h = crop
        return f"L{int(label):05d}_{x}-{y}-{w}x{h}_x{factor}.png"
    return f"L{int(label):05d}_full_x{factor}.png"


def build_zoom(sess_dir, label, box=None, factor=None,
               sides=("port", "retail"), diff=True):
    """Render the zoom sheet for `label` (+ optional box) → <sess>/zoom/<name>.png.

    factor: NEAREST upscale. Default 6 for a box (floored at MIN_BOX_FACTOR), 1
    for a whole-frame side-by-side. Returns a dict::

        {ok, path, rel, label, box, crop, factor, ndiff, width, height, sides}

    or ``{ok: False, error}`` if a required frame png is missing.
    """
    sess_dir = Path(sess_dir)
    crop = box_to_crop(box)
    if factor is None:
        factor = 6 if crop else 1
    factor = int(factor)
    if crop:
        factor = max(MIN_BOX_FACTOR, factor)

    srcs = []
    for s in sides:
        p = frame_path(sess_dir, s, label)
        if not p.is_file():
            return {"ok": False, "error": f"missing frame: {p}"}
        srcs.append(p)

    labels = [SIDE_LABELS.get(s, s) for s in sides]
    sheet, meta = render_sheet(
        srcs, crop=crop, factor=factor, diff=bool(diff) and len(srcs) >= 2,
        diff_threshold=DIFF_THRESHOLD, labels=labels)

    out_dir = sess_dir / "zoom"
    out_dir.mkdir(parents=True, exist_ok=True)
    out = out_dir / zoom_name(label, box, factor)
    sheet.save(out)
    return {"ok": True, "path": str(out), "rel": f"zoom/{out.name}",
            "label": int(label), "box": list(box) if box else None,
            "crop": meta["crop"], "factor": factor, "ndiff": meta["ndiff"],
            "width": meta["width"], "height": meta["height"],
            "sides": list(sides)}
