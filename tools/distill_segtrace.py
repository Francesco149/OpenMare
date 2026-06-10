#!/usr/bin/env python3
"""distill_segtrace.py — distil a recording into an anchor-segmented segtrace.

S3 piece 1 CLI (docs/plans/trace-studio.md §S3). Thin file-I/O wrapper around
the pure core ``trace_studio.model.distill``; mirrors openrecet's standalone
``tools/distill_trace.py`` but for OpenMare's window-message recordings.

Takes a recording's two absolute-frame streams — the window-message trace
(input.jsonl) and the anchor stream (anchors.jsonl) — and emits the segtrace
both targets replay: each anchor firing becomes a ``{"wait": NAME}`` sync point
and the messages after it are rebased relative to it, so the trace replays 1:1
under turbo/load jitter with no hand-rebasing (see the core module docstring).

NOTE: distinct from tools/analyze/distill_trace.py, which is the ddmin
*minimiser* (reduce a trace to the fewest events by replaying). This tool is a
pure *format conversion* (absolute frames → anchor segments); no engine in the
loop.

Usage:
    # messages + sibling anchors.jsonl, capture window from a spec:
    nix develop --command python3 tools/distill_segtrace.py \
        runs/<rec>/input.jsonl --spec tests/studio/ingame-panel.spec.json \
        -o traces/new_game.seg.jsonl

    # explicit anchor file + window, button-only (drop mouse moves):
    python3 tools/distill_segtrace.py traces/new_game.jsonl \
        -a runs/ingame-fix-3/anchors.jsonl \
        --window INGAME:0:24:4 --drop-moves
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

from trace_studio.model import distill as D      # noqa: E402
from trace_studio.model import ops as OPS         # noqa: E402


def _default_anchor_path(messages_path: Path) -> Path | None:
    """Find the anchor stream for a message trace: a sibling ``anchors.jsonl``
    (the run-dir convention) or a ``<stem>.anchors.jsonl`` sidecar."""
    for cand in (messages_path.with_name("anchors.jsonl"),
                 messages_path.with_name(f"{messages_path.stem}.anchors.jsonl")):
        if cand.exists():
            return cand
    return None


def _parse_window(arg: str) -> dict:
    """ANCHOR:START:COUNT:STRIDE → window dict (STRIDE optional, default 1)."""
    parts = arg.split(":")
    if not (3 <= len(parts) <= 4):
        raise SystemExit(f"distill_segtrace: --window wants ANCHOR:START:COUNT"
                         f"[:STRIDE], got {arg!r}")
    anchor, start, count = parts[0], int(parts[1]), int(parts[2])
    stride = int(parts[3]) if len(parts) == 4 else 1
    return {"anchor": anchor, "start": start, "count": count, "stride": stride}


def _window_from_spec(spec_path: Path) -> dict:
    from trace_studio.model import spec as SPEC
    sp = SPEC.load_spec(spec_path)
    w = sp.window
    return {"anchor": w.anchor, "start": w.start, "count": w.count,
            "stride": w.stride}


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("messages", type=Path,
                    help="window-message trace JSONL (absolute frames)")
    ap.add_argument("-a", "--anchors", type=Path,
                    help="anchor stream JSONL (default: sibling anchors.jsonl "
                         "or <stem>.anchors.jsonl)")
    ap.add_argument("-o", "--out", type=Path, help="output (default stdout)")
    grp = ap.add_mutually_exclusive_group()
    grp.add_argument("--spec", type=Path,
                     help="read the capture window from a session spec.json")
    grp.add_argument("--window", help="capture window ANCHOR:START:COUNT[:STRIDE]")
    ap.add_argument("--drop-moves", action="store_true",
                    help="strip WM_MOUSEMOVE rows (button-only trace)")
    ap.add_argument("--no-slim", action="store_true",
                    help="keep every recorded field (default slims to the "
                         "replay-relevant set)")
    args = ap.parse_args(argv)

    if not args.messages.exists():
        raise SystemExit(f"distill_segtrace: no message trace {args.messages}")
    messages = [json.loads(l) for l in args.messages.read_text().splitlines()
                if l.strip() and not l.lstrip().startswith("#")]
    messages = [m for m in messages if isinstance(m, dict) and "frame" in m
                and "msg" in m]

    anchor_path = args.anchors or _default_anchor_path(args.messages)
    if anchor_path is None:
        raise SystemExit(
            "distill_segtrace: no anchor stream found next to "
            f"{args.messages} — pass -a/--anchors (a recording with "
            "--anchor-trace active produces anchors.jsonl).")
    anchors = OPS.read_anchor_stream(anchor_path)
    if not anchors:
        raise SystemExit(f"distill_segtrace: anchor stream {anchor_path} is "
                         f"empty — nothing to segment on.")

    window = None
    if args.spec:
        window = _window_from_spec(args.spec)
    elif args.window:
        window = _parse_window(args.window)

    ops = D.distill(messages, anchors, window=window,
                    drop_moves=args.drop_moves, slim=not args.no_slim)
    s = D.summary(ops)

    header = [
        f"OpenMare segtrace v1 — distilled from {args.messages.name} "
        f"+ {Path(anchor_path).name}",
        f"{s['segments']} segments {s['waits']}, {s['inputs']} input rows "
        f"({s['moves']} moves)"
        + (f", caprange {s['caprange']}" if s["caprange"] else ""),
    ]
    text = D.emit(ops, header=header)

    if args.out:
        args.out.write_text(text)
        where = str(args.out)
    else:
        sys.stdout.write(text)
        where = "stdout"
    print(f"distill_segtrace: {len(messages)} msgs + {len(anchors)} anchors → "
          f"{s['segments']} segments, {s['inputs']} input rows "
          f"({s['moves']} moves){', caprange ' + str(s['caprange']) if s['caprange'] else ''} "
          f"→ {where}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
