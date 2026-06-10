"""analysis/feed.py — push a studio zoom triptych to the llm-feed (S2).

Closes the loop the user runs by hand: box-select a divergence → render the
NEAREST port│retail│Δ zoom (analysis/zoom) → push it to the llm-feed
(localhost:8777) so it lands on the user's phone for a parity call. The push
itself reuses the feed's own `feed.py image` CLI (stdlib-only, same pattern as
tools/feed_push_run / push_comparison).

Best-effort: if the feed is down the zoom still renders on disk and we report
``pushed=False`` with the reason — never an exception that could break the
serve loop or a recapture.
"""
from __future__ import annotations

import os
import subprocess
import sys
import urllib.request
from pathlib import Path

from .zoom import build_zoom

FEED_PY = Path(os.environ.get("LLM_FEED_PY", "/opt/src/llm-feed/feed.py"))
FEED_PORT = int(os.environ.get("LLM_FEED_PORT", "8777"))


def feed_up() -> bool:
    try:
        with urllib.request.urlopen(
                f"http://localhost:{FEED_PORT}/healthz", timeout=2) as r:
            return r.status == 200
    except Exception:                       # noqa: BLE001
        return False


def feed_url() -> str:
    return f"http://localhost:{FEED_PORT}/"


def push_zoom(sess_dir, label, box=None, factor=None, note="", title="",
              diff=True) -> dict:
    """``build_zoom`` then push the PNG via ``feed.py image``.

    Returns build_zoom's dict augmented with ``pushed`` (bool), ``feed_url`` and,
    when the push did not happen/failed, ``feed_error``. A render failure (a
    missing frame) short-circuits with ``ok=False`` and ``pushed=False``.
    """
    sess_dir = Path(sess_dir)
    res = build_zoom(sess_dir, label, box=box, factor=factor, diff=diff)
    if not res.get("ok"):
        return {**res, "pushed": False}

    res["feed_url"] = feed_url()
    crop = res.get("crop")
    where = (f"box {crop[0]},{crop[1]} {crop[2]}x{crop[3]}" if crop
             else "full frame")
    ttl = title or f"{sess_dir.name} · f{res['label']} · {where} · port | retail"
    nd = res.get("ndiff")
    nt = note or (f"Δ>8: {nd} px · x{res['factor']} NEAREST" if nd is not None
                  else f"x{res['factor']} NEAREST")

    if not FEED_PY.is_file():
        return {**res, "pushed": False, "feed_error": "no feed.py"}
    if not feed_up():
        return {**res, "pushed": False, "feed_error": "feed down"}
    try:
        cp = subprocess.run(
            [sys.executable, str(FEED_PY), "image", res["path"],
             "--title", ttl, "--note", nt],
            capture_output=True, text=True, timeout=30)
        ok = cp.returncode == 0
        out = {**res, "pushed": ok}
        if not ok:
            out["feed_error"] = (cp.stderr or cp.stdout).strip()[:300]
        return out
    except Exception as e:                  # noqa: BLE001
        return {**res, "pushed": False, "feed_error": repr(e)}
