"""model/drill.py — the OVERVIEW-index → dense sub-window mapping (one source of truth).

DRILL recaptures one sub-window of a coarse stride-N overview at cadence 1
(dense). A viewer index `at` in the overview maps to the anchor-relative LABEL
`window.start + at*stride` (the same math model/timeline.py documents as
`frames[0] + v*cadence`); `span` dense frames are taken from there, clamped to
the overview window's last label. Both the CLI (`cli.cmd_drill`) and the
in-browser drill route (`server/routes.h_drill`) call this so the index math
lives in exactly one place.

OpenMare delta vs openrecet: the drill derives a child SPEC (same scenario,
dense window) instead of re-densifying a working trace.
"""
from __future__ import annotations


def drill_window(manifest: dict, session: str, at: int, span: int
                 ) -> tuple[int, int, str]:
    """Map an overview viewer index → (start_label, span_clamped, default_child).

    Raises ValueError if the session has no caprange to drill."""
    cr = manifest.get("caprange")
    if not cr:
        raise ValueError("session has no caprange to drill")
    stride = int(manifest.get("stride", 1) or 1)
    s0, c0 = int(cr[0]), int(cr[1])
    start = s0 + int(at) * stride
    last_label = s0 + (c0 - 1) * stride            # the overview's final kept label
    end = min(start + int(span), last_label + 1)   # dense labels [start, end)
    span_clamped = max(1, end - start)
    default_child = f"{session}-drill-{start}-{span_clamped}"
    return start, span_clamped, default_child
