#!/usr/bin/env python3
"""icon.svg (48 px and up) + icon-small.svg (below) -> icon.ico and site/icon.png.  Needs rsvg-convert and Pillow.  The drawing is ours: nothing of the game's own icon."""
import io, os, struct, subprocess
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))


def png(size):
    src = "icon-small.svg" if size < 48 else "icon.svg"
    return subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size), os.path.join(HERE, src)], check=True, capture_output=True).stdout


def dib(data, s):
    """32-bit bitmap, bottom up, and an empty mask: what Windows expects below 256 px"""
    im = Image.open(io.BytesIO(data)).convert("RGBA").transpose(Image.FLIP_TOP_BOTTOM)
    r, g, b, a = im.split()
    return struct.pack("<IiiHHIIiiII", 40, s, 2 * s, 1, 32, 0, 0, 0, 0, 0, 0) + Image.merge("RGBA", (b, g, r, a)).tobytes() + bytes((s + 31) // 32 * 4 * s)


if __name__ == "__main__":
    parts = [(s, dib(png(s), s) if s < 128 else png(s)) for s in (16, 20, 24, 32, 40, 48, 64, 128, 256)]
    head, off = struct.pack("<HHH", 0, 1, len(parts)), 6 + 16 * len(parts)
    for s, d in parts:
        head += struct.pack("<BBBBHHII", s & 255, s & 255, 0, 0, 1, 32, len(d), off)
        off += len(d)
    open(os.path.join(HERE, "icon.ico"), "wb").write(head + b"".join(d for _, d in parts))
    open(os.path.join(HERE, "..", "..", "..", "site", "icon.png"), "wb").write(png(64))
