"""edits/apply.py — turn viewer marks (edits.jsonl) into a Claude worklist.

OpenMare v1: no trace ops exist yet (plan S3), so every mark routes to
worklist.md — the session's actionable divergence list a Claude session (or
the user) picks up. Marks are keyed by the viewer frame index; the
anchor-relative LABEL is window.start + idx*stride (the manifest's caprange/
stride), recorded alongside so a worklist row names the exact captured frame.
"""
from __future__ import annotations

import json
from pathlib import Path


def _load_jsonl(p: Path) -> list[dict]:
    if not p.is_file():
        return []
    out = []
    for ln in p.read_text().splitlines():
        s = ln.strip()
        if not s:
            continue
        try:
            out.append(json.loads(s))
        except json.JSONDecodeError:
            pass
    return out


def apply(sess_dir: Path, trace_override: Path | None = None,
          auto_pin: bool = False, dry_run: bool = False) -> dict:
    sess_dir = Path(sess_dir)
    manifest = json.loads((sess_dir / "session.json").read_text())
    cr = manifest.get("caprange") or [0, 0]
    stride = int(manifest.get("stride", 1) or 1)
    anchor = (manifest.get("window") or {}).get("anchor", "?")
    edits = _load_jsonl(sess_dir / "edits.jsonl")

    rows: list[str] = []
    for e in edits:
        idx = int(e.get("frame", 0))
        label = int(cr[0]) + idx * stride
        kind = e.get("kind", "note")
        note = (e.get("note") or "").strip()
        box = e.get("box")
        loc = f"{anchor}+{label} (viewer idx {idx})"
        extra = f" box={box}" if box else ""
        rows.append(f"- **{kind}** @ {loc}{extra}: {note or '(no note)'}")

    if dry_run:
        return {"ok": True, "dry_run": True, "n_marks": len(edits),
                "worklist": rows}

    out = sess_dir / "worklist.md"
    if rows:
        body = (f"# Trace-studio worklist — {manifest.get('session', sess_dir.name)}\n\n"
                f"Window {anchor}+[{cr[0]}..] stride {stride}. Frames are "
                f"anchor-relative labels (= the frame_<label>.png files).\n\n"
                + "\n".join(rows) + "\n")
        out.write_text(body)
    return {"ok": True, "n_marks": len(edits), "applied": 0,
            "worklist_items": len(rows),
            "worklist": str(out) if rows else None}
