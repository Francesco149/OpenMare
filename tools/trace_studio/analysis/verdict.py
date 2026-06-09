"""analysis/verdict.py — the anchor-parity verdict (OpenMare v1).

openrecet's verdict diffs the two call-trace streams (phase/RNG); OpenMare's
call-trace wiring is plan S4. Until then the verdict is ANCHOR PARITY: both
sides must fire the same anchor SEQUENCE (names in order — absolute frames
differ by construction: retail boots through ~50+ frames of logos, the port
hits the menu at ~1) and keep the same window frame count.

Shape matches openrecet ({available, exit_code, text}) so the SPA's
VerdictPanel renders it unchanged. exit 0 = parity; 1 = divergence.
A forced-state port side is REPORTED in the text (never silent).
"""
from __future__ import annotations

from pathlib import Path

from ..model import ops


def run_verdict(port_dir: Path, retail_dir: Path, *, window_anchor: str,
                n_port: int, n_retail: int, forced_state: bool) -> dict:
    pa = ops.read_anchor_stream(Path(port_dir) / "anchors.jsonl")
    ra = ops.read_anchor_stream(Path(retail_dir) / "anchors.jsonl")
    if not pa and not ra:
        return {"available": False}

    pseq = [f["anchor"] for f in pa]
    rseq = [f["anchor"] for f in ra]
    p_hit = ops.first_firing(pa, window_anchor)
    r_hit = ops.first_firing(ra, window_anchor)

    lines: list[str] = []
    rc = 0
    if forced_state:
        lines.append(f"NOTE port side is a FORCED STATE (spec port.args) — the "
                     f"port jumped to {window_anchor} rather than replaying there.")
    lines.append(f"anchor sequence  port:   {' → '.join(pseq) or '(none)'}")
    lines.append(f"anchor sequence  retail: {' → '.join(rseq) or '(none)'}")
    if p_hit is None:
        lines.append(f"DIVERGED: port never fired {window_anchor}")
        rc = 1
    if r_hit is None:
        lines.append(f"DIVERGED: retail never fired {window_anchor}")
        rc = 1
    if p_hit is not None and r_hit is not None:
        lines.append(f"window anchor {window_anchor}: port abs {p_hit}, "
                     f"retail abs {r_hit} (absolute frames differ by design; "
                     f"labels pair ordinally)")
        # Sequence parity up to the window anchor. A forced-state port
        # legitimately skips the menu flow, so only flag when NOT forced.
        if not forced_state:
            p_pre = pseq[:pseq.index(window_anchor) + 1]
            r_pre = rseq[:rseq.index(window_anchor) + 1]
            if p_pre != r_pre:
                lines.append(f"DIVERGED: anchor path to {window_anchor} differs "
                             f"(port {p_pre} vs retail {r_pre})")
                rc = 1
    if n_port != n_retail:
        lines.append(f"DIVERGED: kept-count mismatch port={n_port} "
                     f"retail={n_retail} — ordinal pairing unreliable")
        rc = 1
    elif n_port:
        lines.append(f"kept-count parity OK: port == retail == {n_port}")
    if rc == 0:
        lines.append("ANCHOR-PARITY CLEAN")
    return {"available": True, "exit_code": rc, "kind": "anchor-parity",
            "text": "\n".join(lines)}
