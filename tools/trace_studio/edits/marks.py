"""edits/marks.py — the mark-type registry (single source of truth).

A "mark" is a viewer annotation at a frame (kind + optional note/box). OpenMare
v1 has no trace-pin ops (those arrive with the S3 segtrace work), so every kind
routes to the worklist; the registry is served verbatim at GET /api/registries
so the SPA MarkBar renders one button per entry — adding a kind here surfaces
it end-to-end with zero JS edits.
"""
from __future__ import annotations

MARK_TYPES = [
    {"kind": "diverge", "label": "⚠ divergence", "applies": False,
     "hint": "worklist: port≠retail here — describe what's wrong in the note"},
    {"kind": "confirm", "label": "✓ confirmed 1:1", "applies": False,
     "hint": "worklist: human-verified parity at this frame (cite in "
             "findings/verified-parity.md)"},
    {"kind": "note", "label": "✎ note", "applies": False,
     "hint": "worklist: free text"},
]

# kinds apply.py auto-inserts as trace ops vs routes to the worklist.
# v1: nothing auto-applies (no trace ops yet — plan S3).
APPLY_KINDS = frozenset(m["kind"] for m in MARK_TYPES if m["applies"])
WORKLIST_KINDS = frozenset(m["kind"] for m in MARK_TYPES if not m["applies"])


def registry() -> list[dict]:
    return MARK_TYPES
