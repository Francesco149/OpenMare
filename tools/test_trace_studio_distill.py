#!/usr/bin/env python3
"""tools/test_trace_studio_distill.py — the segtrace distiller (S3 piece 1).

Pins trace_studio.model.distill (docs/plans/trace-studio.md §S3):
  1. segmentation + rebase: each anchor → a {wait} op; messages between anchors
     rebased to frames relative to the preceding anchor; pre-first-anchor rows
     land in segment 0 (base 0).
  2. caprange: a spec window → {"caprange":[start,count,stride]} after its
     {wait}; an anchor the recording never fired → trailing {wait}+caprange.
  3. drop_moves strips WM_MOUSEMOVE; slim drops recording-only fields.
  4. same-frame anchors dedup to one sync point.
  5. ROUND-TRIP: distill → parse_segments/resolve_bases/item_abs recovers the
     original ABSOLUTE frames (incl. a re-entered anchor) — proves the rebase
     is invertible against the model contract both targets replay against.

Run: nix develop --command python3 tools/test_trace_studio_distill.py
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

from trace_studio.model import distill as D                       # noqa: E402
from trace_studio.model.segments import (parse_segments,          # noqa: E402
                                         resolve_bases, item_abs)

fails: list[str] = []


def want(cond: bool, msg: str):
    if not cond:
        fails.append(msg)


def _mm(frame, msg, **kw):
    return {"frame": frame, "msg": msg, "msg_name": "M", **kw}


# A new-game-shaped recording: a move before the menu loads, a menu click, the
# New-Game click (both halves before SUBSCREEN@216), the Start confirm (both
# halves before INGAME@339), and a stray move in each later state. Extra
# recording-only fields (seq/t_ms/hwnd) exercise slimming.
MSGS = [
    _mm(0,   0x200, seq=1, t_ms=10, hwnd=999, wparam=0, lparam=111, pt_x=5, pt_y=6),
    _mm(50,  0x200, seq=2, wparam=0, lparam=1, pt_x=1, pt_y=1),
    _mm(60,  0x201, seq=3, wparam=1, lparam=2, pt_x=1321, pt_y=654),
    _mm(66,  0x202, seq=4, wparam=0, lparam=3, pt_x=1320, pt_y=654),
    _mm(205, 0x201, seq=5, wparam=1, lparam=4, pt_x=780, pt_y=513),
    _mm(214, 0x202, seq=6, wparam=0, lparam=5, pt_x=780, pt_y=513),
    _mm(250, 0x200, seq=7, wparam=0, lparam=6, pt_x=900, pt_y=300),
    _mm(326, 0x201, seq=8, wparam=1, lparam=7, pt_x=1464, pt_y=1025),
    _mm(335, 0x202, seq=9, wparam=0, lparam=8, pt_x=1465, pt_y=1025),
    _mm(360, 0x200, seq=10, wparam=0, lparam=9, pt_x=100, pt_y=100),
]
ANCH = [{"anchor": "MAIN_MENU", "frame": 1},
        {"anchor": "SUBSCREEN", "frame": 216},
        {"anchor": "INGAME", "frame": 339}]


def seg_frames(ops):
    """{wait_anchor: [item frames]} for assertion, segment 0 keyed None."""
    out = {}
    for sg in parse_segments(ops):
        out[sg["wait_anchor"]] = [it["frame"] for it in sg["items"]
                                  if it["kind"] == "input"]
    return out


def main() -> int:
    # ── 1) segmentation + rebase ─────────────────────────────────────────────
    ops = D.distill(MSGS, ANCH)
    sf = seg_frames(ops)
    want(sf.get(None) == [0], f"seg0 (pre-anchor) wrong: {sf.get(None)}")
    want(sf.get("MAIN_MENU") == [49, 59, 65, 204, 213],
         f"MAIN_MENU seg frames wrong: {sf.get('MAIN_MENU')}")
    want(sf.get("SUBSCREEN") == [34, 110, 119],
         f"SUBSCREEN seg frames wrong (confirm click 326-216=110?): "
         f"{sf.get('SUBSCREEN')}")
    want(sf.get("INGAME") == [21], f"INGAME seg frames wrong: {sf.get('INGAME')}")
    # waits in firing order
    waits = [o["wait"] for o in ops if "wait" in o]
    want(waits == ["MAIN_MENU", "SUBSCREEN", "INGAME"], f"wait order: {waits}")

    # ── 2) slim drops recording-only fields, keeps replay-relevant ───────────
    first_input = next(o for o in ops if "msg" in o)
    want("seq" not in first_input and "t_ms" not in first_input
         and "hwnd" not in first_input, f"slim kept junk: {first_input}")
    want(all(k in first_input for k in ("frame", "msg", "wparam", "lparam",
                                        "pt_x", "pt_y")),
         f"slim dropped a replay field: {first_input}")
    # frame reads first
    want(list(first_input)[0] == "frame", f"frame not first: {list(first_input)}")
    # --no-slim keeps everything
    ops_fat = D.distill(MSGS, ANCH, slim=False)
    fat_input = next(o for o in ops_fat if "msg" in o)
    want("seq" in fat_input, f"no-slim should keep seq: {fat_input}")

    # ── 3) caprange in its anchor's segment ──────────────────────────────────
    ops_c = D.distill(MSGS, ANCH,
                      window={"anchor": "INGAME", "start": 0, "count": 24, "stride": 4})
    i_wait = next(i for i, o in enumerate(ops_c) if o.get("wait") == "INGAME")
    want(ops_c[i_wait + 1] == {"caprange": [0, 24, 4]},
         f"caprange not right after INGAME wait: {ops_c[i_wait + 1]}")
    want(sum(1 for o in ops_c if "caprange" in o) == 1, "exactly one caprange")
    # anchor the recording never fired → trailing wait+caprange appended
    ops_a = D.distill(MSGS, [{"anchor": "MAIN_MENU", "frame": 1}],
                      window={"anchor": "INGAME", "start": 2, "count": 3})
    want(ops_a[-2] == {"wait": "INGAME"} and ops_a[-1] == {"caprange": [2, 3, 1]},
         f"absent-anchor caprange not appended: {ops_a[-2:]}")

    # ── 4) drop_moves + same-frame dedup ─────────────────────────────────────
    ops_d = D.distill(MSGS, ANCH, drop_moves=True)
    want(not any(int(o.get("msg", -1)) == 0x200 for o in ops_d),
         "drop_moves left a WM_MOUSEMOVE")
    want(seg_frames(ops_d).get("MAIN_MENU") == [59, 65, 204, 213],
         f"drop_moves seg wrong: {seg_frames(ops_d).get('MAIN_MENU')}")
    ops_dd = D.distill(MSGS, [{"anchor": "MAIN_MENU", "frame": 1},
                              {"anchor": "SUBSCREEN", "frame": 1}])
    waits_dd = [o["wait"] for o in ops_dd if "wait" in o]
    want(waits_dd == ["MAIN_MENU"], f"same-frame anchors not deduped: {waits_dd}")

    # ── 5) emit round-trips as JSONL; header is commented ────────────────────
    text = D.emit(ops, header=["hello world"])
    lines = text.splitlines()
    want(lines[0] == "# hello world", f"header not commented: {lines[0]}")
    reparsed = [json.loads(l) for l in lines if l.strip() and not l.startswith("#")]
    want(reparsed == ops, "emit/parse not stable")

    # ── 6) ROUND-TRIP: recover absolute frames via the model ─────────────────
    def recover(msgs, anch):
        o = D.distill(msgs, anch, slim=False)
        segs = parse_segments(o)
        bases = resolve_bases(segs, D._sync_anchors(anch))
        return sorted(item_abs(it, si, bases)
                      for si, sg in enumerate(segs) for it in sg["items"]
                      if it["kind"] == "input")
    want(recover(MSGS, ANCH) == sorted(int(m["frame"]) for m in MSGS),
         "round-trip did not recover absolute frames")
    # a RE-ENTERED anchor (MAIN_MENU twice) must resolve to the 2nd firing
    msgs2 = [_mm(50, 0x201), _mm(150, 0x201), _mm(250, 0x201)]
    anch2 = [{"anchor": "MAIN_MENU", "frame": 1}, {"anchor": "SUBSCREEN", "frame": 100},
             {"anchor": "MAIN_MENU", "frame": 200}]
    want(recover(msgs2, anch2) == [50, 150, 250],
         f"re-entered-anchor round-trip wrong: {recover(msgs2, anch2)}")

    if fails:
        print("FAIL: trace_studio distill\n  " + "\n  ".join(fails))
        return 1
    print("OK: trace_studio distill (segment/rebase + caprange + slim + "
          "round-trip)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
