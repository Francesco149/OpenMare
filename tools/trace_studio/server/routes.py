"""server/routes.py — the POST/GET dispatch table.

Each handler is `(h, match, raw) -> None`; `h` is the BaseHTTPRequestHandler
(calls h._send_json / h._send_file / h._send_bytes, reads shared state off
h.server). Same wire API as openrecet's studio where the feature overlaps, so
the SPA ports unchanged. OpenMare deltas: capture takes a SPEC (not a trace);
the working-trace/divergent routes are gone until S3 (no editable trace yet).
"""
from __future__ import annotations

import json
import re
import shutil
import time
from pathlib import Path


def _json(raw: bytes) -> dict:
    try:
        return json.loads(raw or b"{}")
    except json.JSONDecodeError:
        return {}


# ── GET ──────────────────────────────────────────────────────────────────────
def list_sessions(sess_root: Path) -> list[dict]:
    out: list[dict] = []
    if not sess_root.exists():
        return out
    for d in sorted(sess_root.iterdir()):
        mf = d / "session.json"
        if mf.is_file():
            try:
                m = json.loads(mf.read_text())
            except json.JSONDecodeError:
                m = {}
            out.append({
                "name": d.name,
                "n_frames": m.get("n_frames"),
                "target": m.get("target"),
                "videos": list((m.get("videos") or {})),
                "forced_state": (m.get("port") or {}).get("forced_state"),
                "window": m.get("window"),
            })
    return out


def h_sessions(h, m, raw):
    h._send_json(list_sessions(h.server.sess_root))


def h_jobs(h, m, raw):
    h._send_json(h.server.jobs.list())


def h_registries(h, m, raw):
    from ..analysis import registry as analyzers
    from ..edits import marks
    h._send_json({"marks": marks.registry(), "analyzers": analyzers.registry()})


# ── POST: record ─────────────────────────────────────────────────────────────
def h_record_start(h, m, raw):
    d = _json(raw)
    h._send_json(h.server.recorder.start(d.get("name", "")))


def h_record_stop(h, m, raw):
    h._send_json(h.server.recorder.stop())


# ── POST: capture / recapture / drill ────────────────────────────────────────
def h_capture_cancel(h, m, raw):
    h._send_json(h.server.capturer.cancel())


def h_capture(h, m, raw):
    d = _json(raw)
    spec = d.get("spec") or d.get("trace")     # "trace" kept for SPA compat
    if not spec:
        h._send_bytes(b"need spec", "text/plain", 400)
        return
    session = d.get("session")
    if not session:
        base = Path(spec).name
        for suf in (".spec.json", ".json", ".jsonl"):
            if base.endswith(suf):
                base = base[: -len(suf)]
                break
        session = f"{re.sub(r'[^\w.-]', '_', base)}-{time.strftime('%Y%m%d-%H%M%S')}"
    h._send_json(h.server.capturer.start(
        spec, session, d.get("target", "both")))


def h_recapture(h, m, raw):
    sess = m.group(1)
    sdir = h.server.sess_root / sess
    if not (sdir / "spec.json").is_file():
        h._send_bytes(b"no session spec", "text/plain", 404)
        return
    d = _json(raw)
    mf = sdir / "session.json"
    man = json.loads(mf.read_text()) if mf.is_file() else {}
    h._send_json(h.server.capturer.start(
        str(sdir / "spec.json"), sess,
        d.get("target", man.get("target", "both")),
        only=d.get("only", "both"), kind="recapture"))


def h_drill(h, m, raw):
    from ..model.drill import drill_window
    sess = m.group(1)
    sdir = h.server.sess_root / sess
    mf = sdir / "session.json"
    if not mf.is_file():
        h._send_bytes(b"no session", "text/plain", 404)
        return
    man = json.loads(mf.read_text())
    d = _json(raw)
    try:
        start, span2, default_child = drill_window(
            man, sess, int(d.get("at", 0)), int(d.get("span", 24)))
    except (ValueError, TypeError) as e:
        h._send_bytes(str(e).encode(), "text/plain", 400)
        return
    child = d.get("session_out") or default_child
    res = h.server.capturer.start(
        str(sdir / "spec.json"), child,
        d.get("target", man.get("target", "both")),
        caprange=f"{start},{span2}", kind="drill")
    if res.get("ok"):
        res = {"ok": True, "session": child, "at": int(d.get("at", 0)),
               "caprange": [start, span2]}
    h._send_json(res)


# ── POST: marks / notes / clone ──────────────────────────────────────────────
def h_apply(h, m, raw):
    sess = m.group(1)
    sdir = h.server.sess_root / sess
    if not (sdir / "session.json").is_file():
        h._send_bytes(b"no session", "text/plain", 404)
        return
    d = _json(raw)
    try:
        from ..edits import apply as edits_apply
        res = edits_apply.apply(sdir, auto_pin=bool(d.get("auto_pin", False)))
        h._send_json(res)
    except Exception as e:                       # noqa: BLE001
        h._send_json({"ok": False, "error": repr(e)}, 500)


def h_feed(h, m, raw):
    """Render a label's NEAREST port│retail│Δ zoom (+ optional box) and push it
    to the llm-feed for phone verification. Body: {label, box?, factor?, note?,
    title?, diff?}. The push is best-effort — a feed-down still renders the zoom
    on disk and returns pushed=False (never a 5xx for that)."""
    sess = m.group(1)
    sdir = h.server.sess_root / sess
    if not (sdir / "session.json").is_file():
        h._send_bytes(b"no session", "text/plain", 404)
        return
    d = _json(raw)
    if "label" not in d:
        h._send_bytes(b"need label", "text/plain", 400)
        return
    try:
        from ..analysis.feed import push_zoom
        res = push_zoom(sdir, int(d["label"]), box=d.get("box"),
                        factor=d.get("factor"), note=d.get("note", ""),
                        title=d.get("title", ""), diff=d.get("diff", True))
        h._send_json(res, 200 if res.get("ok") else 400)
    except Exception as e:                       # noqa: BLE001
        h._send_json({"ok": False, "error": repr(e)}, 500)


def h_notes(h, m, raw):
    sess = m.group(1)
    sdir = h.server.sess_root / sess
    if not sdir.is_dir():
        h._send_bytes(b"no session", "text/plain", 404)
        return
    d = _json(raw)
    notes = d.get("notes", [])
    if not isinstance(notes, list):
        h._send_bytes(b"notes must be a list", "text/plain", 400)
        return
    (sdir / "notes.jsonl").write_text("".join(json.dumps(n) + "\n" for n in notes))
    h._send_json({"ok": True, "n": len(notes)})


def h_clone(h, m, raw):
    sess = m.group(1)
    sdir = h.server.sess_root / sess
    if not sdir.is_dir():
        h._send_bytes(b"no session", "text/plain", 404)
        return
    raw_name = _json(raw).get("name", "")
    name = re.sub(r"[^\w.-]", "_", raw_name) or (sess + "-copy")
    dst = h.server.sess_root / name
    if dst.exists():
        h._send_json({"ok": False, "error": f"{name} already exists"})
        return
    shutil.copytree(sdir, dst)
    try:
        m2 = json.loads((dst / "session.json").read_text())
        m2["session"] = name
        m2["cloned_from"] = sess
        (dst / "session.json").write_text(json.dumps(m2, indent=2))
    except Exception:                       # noqa: BLE001
        pass
    h._send_json({"ok": True, "name": name})


def h_edits_set(h, m, raw):
    sess = m.group(1)
    sdir = h.server.sess_root / sess
    if not sdir.is_dir():
        h._send_bytes(b"no session", "text/plain", 404)
        return
    d = _json(raw)
    edits = d.get("edits", [])
    if not isinstance(edits, list):
        h._send_bytes(b"edits must be a list", "text/plain", 400)
        return
    (sdir / "edits.jsonl").write_text(
        "".join(json.dumps(e) + "\n" for e in edits))
    h._send_json({"ok": True, "n": len(edits)})


def h_edits_append(h, m, raw):
    sess = m.group(1)
    sdir = h.server.sess_root / sess
    if not sdir.is_dir():
        h._send_bytes(b"no session", "text/plain", 404)
        return
    try:
        edit = json.loads(raw or b"{}")
    except json.JSONDecodeError:
        h._send_bytes(b"bad json", "text/plain", 400)
        return
    if "frame" not in edit or "kind" not in edit:
        h._send_bytes(b"need frame+kind", "text/plain", 400)
        return
    with (sdir / "edits.jsonl").open("a") as f:
        f.write(json.dumps(edit) + "\n")
    h._send_json({"ok": True, "edit": edit})


# ── POST: spec editing (the v1 stand-in for the working trace) ───────────────
def h_spec(h, m, raw):
    """Update the session's spec.json (window/args/trace). The next recapture
    drives the updated spec — the tweak→recapture loop without the CLI."""
    sess = m.group(1)
    sdir = h.server.sess_root / sess
    if not (sdir / "spec.json").is_file():
        h._send_bytes(b"no session spec", "text/plain", 404)
        return
    from ..model.spec import Spec
    d = _json(raw)
    try:
        sp = Spec.from_dict(d)
    except (ValueError, KeyError, TypeError) as e:
        h._send_bytes(f"bad spec: {e}".encode(), "text/plain", 400)
        return
    from ..model.spec import write_spec
    write_spec(sp, sdir / "spec.json")
    try:
        mf = sdir / "session.json"
        if mf.is_file():
            man = json.loads(mf.read_text())
            man["stale"] = True
            mf.write_text(json.dumps(man, indent=2))
    except Exception:                  # noqa: BLE001
        pass
    h._send_json({"ok": True})


POST_ROUTES = [
    (r"^/record/start$",          h_record_start),
    (r"^/record/stop$",           h_record_stop),
    (r"^/capture$",               h_capture),
    (r"^/capture/cancel$",        h_capture_cancel),
    (r"^/s/([^/]+)/recapture$",   h_recapture),
    (r"^/s/([^/]+)/drill$",       h_drill),
    (r"^/s/([^/]+)/apply$",       h_apply),
    (r"^/s/([^/]+)/feed$",        h_feed),
    (r"^/s/([^/]+)/spec$",        h_spec),
    (r"^/s/([^/]+)/notes$",       h_notes),
    (r"^/s/([^/]+)/clone$",       h_clone),
    (r"^/s/([^/]+)/edits/set$",   h_edits_set),
    (r"^/s/([^/]+)/edits$",       h_edits_append),
]

GET_ROUTES = [
    (r"^/api/sessions$",    h_sessions),
    (r"^/api/jobs$",        h_jobs),
    (r"^/api/registries$",  h_registries),
]
