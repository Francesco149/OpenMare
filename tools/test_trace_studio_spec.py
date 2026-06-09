#!/usr/bin/env python3
"""tools/test_trace_studio_spec.py — session spec + label math + drill + verdict.

Pins the OpenMare studio v1 backbone (docs/plans/trace-studio.md S1):
  1. Spec round-trip + window expansion: (anchor,start,count,stride) →
     count cap specs at labels start+i*stride (the shared coordinate).
  2. drill_window: overview viewer index → dense label window, clamped to the
     overview's last label.
  3. anchor-parity verdict: clean / kept-count mismatch / missing anchor /
     forced-state note.
  4. label relabel: anchor_<NAME>+k artifacts → frame_<label:05d>.

Run: nix develop --command python3 tools/test_trace_studio_spec.py
"""
from __future__ import annotations

import json
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

from trace_studio.model import spec as SPEC          # noqa: E402
from trace_studio.model.drill import drill_window    # noqa: E402
from trace_studio.analysis import verdict as VD      # noqa: E402
from trace_studio.drive.retail import relabel_frames  # noqa: E402

fails: list[str] = []


def want(cond: bool, msg: str):
    if not cond:
        fails.append(msg)


def main() -> int:
    # ── 1) spec round-trip + window expansion ────────────────────────────────
    d = {"trace": "traces/new_game.jsonl",
         "window": {"anchor": "INGAME", "start": 4, "count": 6, "stride": 8},
         "port": {"args": ["--render-town"], "forced_state": True,
                  "crop": [0, 0, 800, 600]},
         "retail": {"resolution": [1280, 1024], "max_frames": 900}}
    sp = SPEC.Spec.from_dict(d)
    want(sp.port_crop == (0, 0, 800, 600), f"crop wrong: {sp.port_crop}")
    want(sp.window.labels == [4, 12, 20, 28, 36, 44],
         f"labels wrong: {sp.window.labels}")
    want(sp.window.last_label == 44, f"last_label wrong: {sp.window.last_label}")
    cs = sp.window.cap_specs()
    want(len(cs) == 6 and cs[0] == {"name": "INGAME", "offset": 4}
         and cs[-1] == {"name": "INGAME", "offset": 44},
         f"cap_specs wrong: {cs[:2]}...{cs[-1:]}")
    rt = SPEC.Spec.from_dict(sp.to_dict())
    want(rt.to_dict() == sp.to_dict(), "spec round-trip not stable")
    want(rt.retail_resolution == (1280, 1024), "resolution lost in round-trip")
    try:
        SPEC.Spec.from_dict({"window": {"anchor": "NOPE"}})
        want(False, "bad anchor should raise")
    except ValueError:
        pass

    # ── 2) drill math (label = start + at*stride, clamped) ───────────────────
    man = {"caprange": [4, 6], "stride": 8}
    start, span, child = drill_window(man, "ov", at=2, span=24)
    want(start == 20, f"drill start wrong: {start}")
    # overview last label = 4 + 5*8 = 44 → dense [20, 45) clamped at 45
    want(span == 24 and child == "ov-drill-20-24",
         f"drill span/child wrong: {span} {child}")
    start, span, _ = drill_window(man, "ov", at=5, span=24)
    want(start == 44 and span == 1, f"drill clamp wrong: {start},{span}")

    # ── 3) anchor-parity verdict ─────────────────────────────────────────────
    with tempfile.TemporaryDirectory() as td:
        pd_, rd_ = Path(td) / "p", Path(td) / "r"
        pd_.mkdir(), rd_.mkdir()
        (pd_ / "anchors.jsonl").write_text(json.dumps(
            {"anchor": "MAIN_MENU", "frame": 1}) + "\n" + json.dumps(
            {"anchor": "INGAME", "frame": 3}) + "\n")
        (rd_ / "anchors.jsonl").write_text(json.dumps(
            {"anchor": "MAIN_MENU", "frame": 52}) + "\n" + json.dumps(
            {"anchor": "SUBSCREEN", "frame": 120}) + "\n" + json.dumps(
            {"anchor": "INGAME", "frame": 339}) + "\n")
        v = VD.run_verdict(pd_, rd_, window_anchor="INGAME",
                           n_port=6, n_retail=6, forced_state=True)
        want(v["available"] and v["exit_code"] == 0,
             f"forced-state verdict should be clean: {v}")
        want("FORCED STATE" in v["text"], "forced_state must be reported")
        # NOT forced: the port skipped SUBSCREEN → path divergence
        v2 = VD.run_verdict(pd_, rd_, window_anchor="INGAME",
                            n_port=6, n_retail=6, forced_state=False)
        want(v2["exit_code"] == 1 and "anchor path" in v2["text"],
             f"path divergence should flag: {v2}")
        # kept-count mismatch
        v3 = VD.run_verdict(pd_, rd_, window_anchor="INGAME",
                            n_port=6, n_retail=5, forced_state=True)
        want(v3["exit_code"] == 1 and "kept-count" in v3["text"],
             f"kept-count mismatch should flag: {v3}")
        # missing anchor on retail
        (rd_ / "anchors.jsonl").write_text(json.dumps(
            {"anchor": "MAIN_MENU", "frame": 52}) + "\n")
        v4 = VD.run_verdict(pd_, rd_, window_anchor="INGAME",
                            n_port=6, n_retail=0, forced_state=True)
        want(v4["exit_code"] == 1 and "retail never fired" in v4["text"],
             f"missing retail anchor should flag: {v4}")

    # ── 4) relabel: anchor_<NAME>+k → frame_<label> ──────────────────────────
    with tempfile.TemporaryDirectory() as td:
        fd = Path(td)
        for name in ("anchor_INGAME.bmp", "anchor_INGAME+12.bmp",
                     "anchor_MAIN_MENU+4.bmp", "frame_00099.bmp"):
            (fd / name).write_bytes(b"x")
        n = relabel_frames(fd, "INGAME")
        want(n == 2, f"should relabel 2 INGAME frames, got {n}")
        names = sorted(p.name for p in fd.iterdir())
        want("frame_00000.bmp" in names and "frame_00012.bmp" in names,
             f"label names wrong: {names}")
        want("anchor_MAIN_MENU+4.bmp" in names,
             "foreign-anchor artifact must be left alone")

    if fails:
        print("FAIL: trace_studio spec\n  " + "\n  ".join(fails))
        return 1
    print("OK: trace_studio spec (window labels + drill + verdict + relabel)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
