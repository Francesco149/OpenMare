#!/usr/bin/env python3
"""tools/test_trace_studio_zoom.py — the S2 crop-zoom render (analysis/zoom).

Pins the box→pixel-detail render that feeds the llm-feed push (analysis/feed):
  1. box_to_crop normalises the SPA's [x0,y0,x1,y1] corners (drag any direction)
     → (x,y,w,h), clamps a zero-size box to 1px, and passes a falsy box through
     as None (whole-frame).
  2. zoom_name is deterministic (re-rendering the same box overwrites one file).
  3. build_zoom resolves the label-named frame pngs, lays out port│retail│Δ at
     the right dims, computes the Δ>8 count over the UPSCALED crop, defaults the
     factor (6 box / 1 full) and FLOORS a box factor at 3 (the zoom-3to1 rule),
     and guards a missing frame with ok=False instead of raising.
  4. render_sheet (the shared zoom_compare renderer) single-image path.

No capture, no feed — synthetic frames in a tmp dir. Run:
  nix develop --command python3 tools/test_trace_studio_zoom.py
Exits non-zero on failure; prints OK on success.
"""
from __future__ import annotations

import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

from PIL import Image                                    # noqa: E402

from analyze.zoom_compare import render_sheet            # noqa: E402
from trace_studio.analysis import zoom as Z              # noqa: E402

fails: list[str] = []


def want(cond: bool, msg: str):
    if not cond:
        fails.append(msg)


def _mk_session(d: Path) -> Path:
    """A 20x16 two-side session: port all-black, retail with a 4x4 white block at
    (2,3)..(6,7). A box on that block diverges on every covered pixel."""
    for side in ("port", "retail"):
        (d / side / "frames").mkdir(parents=True)
    Image.new("RGB", (20, 16), (0, 0, 0)).save(d / "port" / "frames" / "frame_00001.png")
    rt = Image.new("RGB", (20, 16), (0, 0, 0))
    for y in range(3, 7):
        for x in range(2, 6):
            rt.putpixel((x, y), (255, 255, 255))
    rt.save(d / "retail" / "frames" / "frame_00001.png")
    (d / "session.json").write_text("{}")
    return d


def main() -> int:
    # ── 1) box_to_crop ───────────────────────────────────────────────────────
    want(Z.box_to_crop([2, 3, 6, 7]) == (2, 3, 4, 4), "box_to_crop basic")
    want(Z.box_to_crop([6, 7, 2, 3]) == (2, 3, 4, 4),
         "box_to_crop should sort corners (reverse drag)")
    want(Z.box_to_crop([5, 5, 5, 5]) == (5, 5, 1, 1),
         "box_to_crop should clamp a zero-size box to 1px")
    want(Z.box_to_crop(None) is None and Z.box_to_crop([]) is None,
         "box_to_crop falsy → None (whole frame)")

    # ── 2) zoom_name determinism ─────────────────────────────────────────────
    want(Z.zoom_name(1, [2, 3, 6, 7], 6) == "L00001_2-3-4x4_x6.png",
         f"zoom_name box wrong: {Z.zoom_name(1, [2, 3, 6, 7], 6)}")
    want(Z.zoom_name(1, None, 1) == "L00001_full_x1.png",
         f"zoom_name full wrong: {Z.zoom_name(1, None, 1)}")

    with tempfile.TemporaryDirectory() as td:
        sess = _mk_session(Path(td) / "sess")

        # ── 3a) box render: dims + Δ over the UPSCALED crop, default factor 6 ──
        r = Z.build_zoom(sess, 1, box=[2, 3, 6, 7])
        want(r["ok"] and r["factor"] == 6, f"box default factor 6: {r}")
        # 3 panels (port|retail|Δ) of 4*6=24px + 2 gaps of 6 = 84 wide
        want(r["width"] == 3 * 24 + 2 * 6, f"box sheet width: {r['width']}")
        # all 16 source px differ; upscaled ×6² = 576
        want(r["ndiff"] == 16 * 36, f"box ndiff should be 576, got {r['ndiff']}")
        want(Path(r["path"]).is_file() and r["rel"] == f"zoom/{Path(r['path']).name}",
             "box render should write the png")

        # ── 3b) factor floor (zoom-3to1): a box factor < 3 is raised to 3 ─────
        r2 = Z.build_zoom(sess, 1, box=[2, 3, 6, 7], factor=2)
        want(r2["factor"] == 3, f"box factor 2 should floor to 3, got {r2['factor']}")
        want(r2["ndiff"] == 16 * 9, f"floored ndiff should be 144, got {r2['ndiff']}")

        # ── 3c) full-frame: default factor 1, Δ over native crop ─────────────
        rf = Z.build_zoom(sess, 1, box=None)
        want(rf["factor"] == 1 and rf["crop"] is None, f"full-frame factor/crop: {rf}")
        want(rf["width"] == 3 * 20 + 2 * 6, f"full-frame width: {rf['width']}")
        want(rf["ndiff"] == 16, f"full-frame ndiff should be 16, got {rf['ndiff']}")

        # ── 3d) no-diff drops the Δ panel ────────────────────────────────────
        rnd = Z.build_zoom(sess, 1, box=[2, 3, 6, 7], diff=False)
        want(rnd["ndiff"] is None and rnd["width"] == 2 * 24 + 1 * 6,
             f"no-diff should be 2 panels, no ndiff: {rnd}")

        # ── 3e) missing frame → ok=False (no raise) ──────────────────────────
        rm = Z.build_zoom(sess, 999, box=[0, 0, 4, 4])
        want(rm["ok"] is False and "missing frame" in rm.get("error", ""),
             f"missing frame should be ok=False: {rm}")

    # ── 4) render_sheet single-image path ────────────────────────────────────
    img = Image.new("RGB", (10, 8), (1, 2, 3))
    sheet, meta = render_sheet([img], factor=2)
    want(meta["n_panels"] == 1 and meta["ndiff"] is None and meta["factor"] == 2,
         f"single-image render_sheet meta: {meta}")
    want(sheet.width == 20, f"single-image sheet width 10*2=20, got {sheet.width}")

    if fails:
        print("FAIL: trace_studio zoom\n  " + "\n  ".join(fails))
        return 1
    print("OK: trace_studio zoom (box_to_crop + zoom_name + build_zoom dims/Δ/"
          "factor-floor/guard + render_sheet)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
