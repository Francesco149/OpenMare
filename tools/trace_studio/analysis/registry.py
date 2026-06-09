"""analysis/registry.py — the analyzer registry (served at GET /api/registries).

Describes the per-frame divergence views the SPA can render, decoupled from
component code. OpenMare v1 ships diff + verdict; `state` returns with the
call-trace wiring (plan S4).
"""
from __future__ import annotations

ANALYZERS = [
    {"id": "diff", "label": "pixel diff",
     "source": "manifest.diff.per_frame", "field": "meanabs"},
    {"id": "verdict", "label": "anchor-parity verdict",
     "source": "manifest.verdict"},
]


def registry() -> list[dict]:
    return ANALYZERS
