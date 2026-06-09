"""model/ops.py — anchor-stream + trace JSONL readers (pure).

OpenMare subset of openrecet's ops module: our traces are raw window-message
JSONL (no embedded ops — the capture window lives in the session spec, see
model/spec.py), so this module only reads the small JSONL artifacts both
targets emit: anchors.jsonl (the anchor stream) and input traces (for trace
metadata like the last input frame).
"""
from __future__ import annotations

import json
from pathlib import Path


def _rows(path: Path) -> list[dict]:
    out: list[dict] = []
    p = Path(path)
    if not p.exists():
        return out
    for ln in p.read_text().splitlines():
        s = ln.strip()
        if not s or s.startswith("#"):
            continue
        try:
            o = json.loads(s)
        except json.JSONDecodeError:
            continue
        if isinstance(o, dict):
            out.append(o)
    return out


def read_anchor_stream(path: Path) -> list[dict]:
    """Absolute anchor firings [{anchor, frame, ...}] in file order, as both
    sides emit them (port: --anchor-trace; retail: anchor_trace=True)."""
    return [{**o, "frame": int(o["frame"])}
            for o in _rows(path) if "anchor" in o and "frame" in o]


def read_anchors(path: Path, base: int) -> list[dict]:
    """anchors.jsonl rebased to anchor-relative index ({anchor, frame-base})."""
    return [{"anchor": a["anchor"], "frame": a["frame"] - base}
            for a in read_anchor_stream(path)]


def first_firing(firings: list[dict], anchor: str) -> int | None:
    """Absolute frame of the FIRST firing of `anchor`, or None."""
    return next((f["frame"] for f in firings if f["anchor"] == anchor), None)


def trace_extent(path: Path) -> int | None:
    """Last input frame of a raw message trace (None for empty/missing) —
    used to sanity-check retail max_frames against the replay length."""
    frames = [int(o["frame"]) for o in _rows(path) if "frame" in o]
    return max(frames) if frames else None
