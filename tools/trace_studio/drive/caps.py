"""drive/caps.py — EngineCaps: detect what the built exe / harness supports.

Probes the built port exe for the flag TOKEN STRINGS it parses (the literal is
embedded in .rdata), side-effect-free; the studio degrades with a one-line log
instead of crashing on an older build. The window expansion needs
--capture-at-anchor + --anchor-trace; `anchor_slots` reflects the
ANCHOR_CAP_MAX bump (a pre-bump exe truncates windows at 8 frames).
"""
from __future__ import annotations

import inspect
import re
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class EngineCaps:
    exe: Path | None
    supports_capture_at_anchor: bool
    supports_anchor_trace: bool
    anchor_slots: int                  # 64 post-bump; 8 on an old exe (best effort)
    retail_supports_anchor_capture: bool

    def summary(self) -> str:
        f = lambda b: "yes" if b else "NO"   # noqa: E731
        return (f"engine caps (exe={self.exe.name if self.exe else 'MISSING'}): "
                f"capture_at_anchor={f(self.supports_capture_at_anchor)} "
                f"anchor_trace={f(self.supports_anchor_trace)} "
                f"slots={self.anchor_slots} "
                f"retail_anchor_capture={f(self.retail_supports_anchor_capture)}")


def _find_exe(root: Path) -> Path | None:
    for name in ("openmare-debug.exe", "openmare.exe"):
        p = Path(root) / "build" / name
        if p.exists():
            return p
    return None


def _anchor_slots(root: Path) -> int:
    """Read ANCHOR_CAP_MAX from src/main.c (the exe doesn't embed the number).
    Falls back to 8 (the historical floor) when unreadable."""
    try:
        text = (Path(root) / "src" / "main.c").read_text(errors="replace")
        m = re.search(r"#define\s+ANCHOR_CAP_MAX\s+(\d+)", text)
        return int(m.group(1)) if m else 8
    except OSError:
        return 8


def _retail_supports() -> bool:
    try:
        import frida_capture
        return "capture_at_anchor" in inspect.signature(
            frida_capture.run_capture).parameters
    except Exception:                                   # noqa: BLE001
        return False


def probe(root: Path) -> EngineCaps:
    exe = _find_exe(root)
    data = exe.read_bytes() if exe else b""
    return EngineCaps(
        exe=exe,
        supports_capture_at_anchor=b"--capture-at-anchor" in data,
        supports_anchor_trace=b"--anchor-trace" in data,
        anchor_slots=_anchor_slots(root),
        retail_supports_anchor_capture=_retail_supports(),
    )
