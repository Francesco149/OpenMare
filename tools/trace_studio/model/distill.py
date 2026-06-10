"""model/distill.py — raw (messages + anchors) → anchor-segmented segtrace (pure).

S3 piece 1 (docs/plans/trace-studio.md §S3): the OpenMare *segtrace v1*
distiller core. Converts a recording's two absolute-frame streams —

  * window-message rows  (input.jsonl: {frame, msg, wparam, lparam, pt_x, pt_y})
  * anchor firings       (anchors.jsonl: {anchor, frame})

— into the anchor-gated segtrace both targets replay:

  * each anchor firing → a ``{"wait": NAME}`` sync op. This is what makes the
    trace turbo/jitter-immune: on replay each side spins until that state
    *actually* fires, then counts frames from THERE, so a load that stretches
    under turbo doesn't desync the inputs that follow it;
  * the messages between two anchors are rebased to frames **relative to the
    preceding anchor** (an absolute frame F in the segment that anchor A@fa
    opened becomes F - fa);
  * an optional capture window (from the session spec) → a
    ``{"caprange": [start, count, stride]}`` op in its anchor's segment.

Mirrors openrecet's ``emit_anchor_segments`` (tools/distill_trace.py), adapted
for OpenMare's *discrete window-message rows*: openrecet records a per-frame
button mask it collapses into change-points; we keep the message rows verbatim
and only rewrite ``frame`` (and, by default, slim off the recording-only
bookkeeping fields). The emitted op vocabulary is exactly what
``model/segments.parse_segments`` already reads (wait / {frame,msg,…} input /
caprange), so one format feeds the studio timeline, the port ``--input-trace``
parser (S3 piece 2), and the retail segment-gated replay (S3 piece 3).

Pure: no I/O, no engine. The file I/O + CLI live in tools/distill_segtrace.py;
the host test is tools/test_trace_studio_distill.py (incl. a round-trip against
``parse_segments``/``resolve_bases`` that proves the rebase is invertible).
"""
from __future__ import annotations

import json

WM_MOUSEMOVE = 0x0200

# The replay-relevant fields kept when slimming a recorded row. Everything else
# in input.jsonl (seq, t_ms, v_ms, msg_time, hwnd, api) is a recording artifact
# the replay doesn't consume — the agent picks the target HWND itself (class-
# gated, see findings/input-trace.md) and fires via Send/PostMessageA. msg_name
# is kept purely so the segtrace reads as a human-legible click skeleton.
_KEEP = ("frame", "msg", "msg_name", "wparam", "lparam", "pt_x", "pt_y")


def _sync_anchors(anchors: list[dict]) -> list[dict]:
    """Anchor firings in frame order, one sync point per *distinct frame*
    (first-named wins on a same-frame tie — matches openrecet's dedup).

    Distinct-frame firings of the SAME name are kept (a re-entered MAIN_MENU is
    a real new sync point); only exact same-frame duplicates collapse."""
    seen: set[int] = set()
    out: list[dict] = []
    for a in sorted(anchors, key=lambda x: int(x["frame"])):
        f = int(a["frame"])
        if f in seen:
            continue
        seen.add(f)
        out.append({"anchor": str(a["anchor"]), "frame": f})
    return out


def _segment(messages: list[dict], syncs: list[dict]) -> list[dict]:
    """Bucket messages into segments. Returns
    ``[{wait: str|None, base: int, rows: [row…]}]`` — segment 0 (wait None,
    base 0) holds rows before the first anchor; each sync opens a segment whose
    base is the anchor's absolute frame. A row at frame F joins the segment of
    the last anchor with frame ≤ F (so the click that *triggers* a transition,
    which precedes the resulting state-change anchor, lands in the segment
    BEFORE that anchor — exactly where replay re-fires it)."""
    segs: list[dict] = [{"wait": None, "base": 0, "rows": []}]
    for a in syncs:
        segs.append({"wait": a["anchor"], "base": a["frame"], "rows": []})
    for m in messages:
        f = int(m["frame"])
        idx = 0
        for i, a in enumerate(syncs):
            if a["frame"] <= f:
                idx = i + 1
            else:
                break
        segs[idx]["rows"].append(m)
    return segs


def _slim(row: dict) -> dict:
    return {k: row[k] for k in _KEEP if k in row}


def _frame_first(o: dict) -> dict:
    """Re-key so ``frame`` reads first in the emitted JSON (cosmetic)."""
    if "frame" not in o:
        return o
    return {"frame": o["frame"], **{k: v for k, v in o.items() if k != "frame"}}


def distill(messages: list[dict], anchors: list[dict],
            window: dict | None = None, drop_moves: bool = False,
            slim: bool = True) -> list[dict]:
    """(messages, anchors) → flat segtrace op list.

    ``window`` (optional) = ``{"anchor","start","count","stride"}`` (a spec
    Window as a plain dict) → a ``{"caprange":[start,count,stride]}`` op placed
    right after the matching ``{"wait"}``; if the recording never fired that
    anchor, a trailing ``{"wait": anchor}`` + caprange is appended so the
    capture intent survives (replay waits for the anchor live).
    ``drop_moves`` strips WM_MOUSEMOVE rows (button-only trace).
    ``slim`` keeps only the replay-relevant fields (``_KEEP``)."""
    syncs = _sync_anchors(anchors)
    segs = _segment(messages, syncs)

    cap = None
    cap_anchor = None
    if window is not None:
        cap = [int(window["start"]), int(window["count"]),
               int(window.get("stride", 1) or 1)]
        cap_anchor = str(window["anchor"])
    cap_done = False

    ops: list[dict] = []
    for seg in segs:
        if seg["wait"] is not None:
            ops.append({"wait": seg["wait"]})
            if cap is not None and not cap_done and seg["wait"] == cap_anchor:
                ops.append({"caprange": cap})
                cap_done = True
        base = seg["base"]
        for row in seg["rows"]:
            if drop_moves and int(row.get("msg", -1)) == WM_MOUSEMOVE:
                continue
            o = _slim(row) if slim else dict(row)
            o["frame"] = int(row["frame"]) - base
            ops.append(_frame_first(o))

    if cap is not None and not cap_done:
        ops.append({"wait": cap_anchor})
        ops.append({"caprange": cap})

    return ops


def summary(ops: list[dict]) -> dict:
    """Counts for the CLI's stderr report."""
    waits = [o["wait"] for o in ops if "wait" in o]
    inputs = [o for o in ops if "frame" in o and "msg" in o]
    return {
        "ops": len(ops),
        "segments": len(waits) + 1,
        "waits": waits,
        "inputs": len(inputs),
        "moves": sum(1 for o in inputs if int(o.get("msg", -1)) == WM_MOUSEMOVE),
        "caprange": next((o["caprange"] for o in ops if "caprange" in o), None),
    }


def emit(ops: list[dict], header: list[str] | None = None) -> str:
    """Op list → segtrace JSONL text (one op per line, optional ``# `` header)."""
    lines: list[str] = ["# " + h for h in (header or [])]
    lines += [json.dumps(op) for op in ops]
    return "\n".join(lines) + "\n"
