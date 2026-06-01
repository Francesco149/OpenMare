#!/usr/bin/env python3
"""
tools/compare_pair.py — push ONE openmare|retail (or any A|B) image pair to the
llm-feed as an interactive `comparison` item, without needing the full scenario
harness.

This is the thin glue the early OpenMare workflow needs: the scenario-test /
push_comparison path (mirrored from openrecet) resolves captures out of a
`<name>-both-<ts>` run-dir layout that doesn't exist yet. While we're still
hand-driving retail and the port to a single matched state (e.g. the title
screen), this builds the same click-to-reveal atlas
(`comparison_page.build_capture_atlas`: row0 [A|B], row1 amplified diff) for a
single pair and pushes it to the feed (localhost:8777).

    nix develop --command python3 tools/compare_pair.py \
        --a runs/title-openmare/frames/frame_00120.png \
        --b runs/title-retail/frames/frame_00120.png \
        --title "title screen · openmare | retail" \
        --note  "boot → title, frame ~120"

A/B accept .bmp or .png. The diff math is the canonical amplified white-diff
(BLACK = bit-identical). Best-effort: if the feed is down, the atlas is still
written under --out (or a tempdir) and its path printed.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import comparison_page as cp   # noqa: E402

FEED_PY = Path("/opt/src/llm-feed/feed.py")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--a", required=True, help="left image (convention: openmare)")
    ap.add_argument("--b", required=True, help="right image (convention: retail)")
    ap.add_argument("--label", default="pair", help="per-capture label (default %(default)s)")
    ap.add_argument("--title", default=None, help="feed item title")
    ap.add_argument("--note", default="", help="feed item note")
    ap.add_argument("--left-label", default="openmare")
    ap.add_argument("--right-label", default="retail")
    ap.add_argument("--amp", type=float, default=cp.AMP_DEFAULT,
                    help=f"diff amplification (default {cp.AMP_DEFAULT})")
    ap.add_argument("--crop", default=None, metavar="x0,y0,x1,y1",
                    help="crop BOTH images to this box before diffing — ALWAYS "
                         "use for changes that don't span the whole screen "
                         "(cursor, a widget, a texture detail); the full-frame "
                         "diff hides local changes")
    ap.add_argument("--out", type=Path, default=None,
                    help="dir to write the atlas into (default: a tempdir)")
    ap.add_argument("--no-feed", action="store_true",
                    help="just build the atlas, don't push to the feed")
    args = ap.parse_args(argv)

    a, b = Path(args.a), Path(args.b)
    for p in (a, b):
        if not p.exists():
            print(f"compare_pair: not a file: {p}", file=sys.stderr)
            return 1

    dest = args.out or Path(tempfile.mkdtemp(prefix="feedpair_"))
    dest.mkdir(parents=True, exist_ok=True)
    atlas = dest / "atlas_00.png"

    # Crop both to the region of interest first. For local/pixel-level diffs the
    # atlas then renders the crop large (comparison_page fits each panel to
    # PANEL_W and NEAREST-upscales the diff row), so a tight crop = an effective
    # ≥4× zoom into the area of interest. See memory feedback_comparison_flow.
    a_src, b_src = a, b
    if args.crop:
        from PIL import Image  # local import; PIL is in the devshell
        box = tuple(int(v) for v in args.crop.replace(" ", "").split(","))
        if len(box) != 4:
            print("compare_pair: --crop wants x0,y0,x1,y1", file=sys.stderr)
            return 1
        a_src = dest / "a_crop.png"
        b_src = dest / "b_crop.png"
        Image.open(a).convert("RGB").crop(box).save(a_src)
        Image.open(b).convert("RGB").crop(box).save(b_src)

    meta = cp.build_capture_atlas(a_src, b_src, atlas, args.label, amp=args.amp)
    if meta is None:
        print("compare_pair: could not read one of the images", file=sys.stderr)
        return 1

    print(f"compare_pair: {meta['differ_px']} px differ · mean|abs|/ch "
          f"{meta['meanabs']} · atlas {atlas}")

    if args.no_feed:
        return 0

    spec = {
        "title":       args.title or f"{args.label} · {args.left_label} | {args.right_label}",
        "note":        args.note,
        "left_label":  args.left_label,
        "right_label": args.right_label,
        "panels": [{
            "atlas":     str(atlas),
            "label":     meta["label"],
            "row0_pct":  meta["row0_pct"],
            "total_pct": meta["total_pct"],
            "differ_px": meta["differ_px"],
            "meanabs":   meta["meanabs"],
        }],
    }
    spec_path = dest / "spec.json"
    spec_path.write_text(json.dumps(spec))

    if not FEED_PY.is_file():
        print(f"compare_pair: feed.py not found at {FEED_PY}; atlas left at {atlas}",
              file=sys.stderr)
        return 0
    return subprocess.run(
        [sys.executable, str(FEED_PY), "comparison", "--spec", str(spec_path),
         "--title", spec["title"], "--note", spec["note"]],
    ).returncode


if __name__ == "__main__":
    sys.exit(main())
