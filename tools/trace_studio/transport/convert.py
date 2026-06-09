"""transport/convert.py — frame format conversion.

Both sides land label-named BMPs (frame_<label:05d>.bmp, renamed by the
drivers); the studio works in PNG (3× smaller, what the diff/encode read).
Wraps tools/frame_io.convert_dir (idempotent, deletes the BMP after).
"""
from __future__ import annotations

from pathlib import Path


def convert_to_png(frames_dir: Path) -> int:
    """BMP→PNG in place (idempotent). Returns the number converted."""
    from frame_io import convert_dir
    if not Path(frames_dir).is_dir():
        return 0
    return convert_dir(Path(frames_dir))
