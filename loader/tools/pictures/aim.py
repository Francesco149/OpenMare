"""aim.py: the game's pictures as arrays.  Reads the player's own archives; nothing here holds game data.

A .aim file (Ascaron's AIM.dll): "AIM\\0", then records {u8 type, u32 length, ...}.  Record 3 is a file head; the picture is the record behind it:
  type 34  8 bits: 3 depths, w, h, pitch, then packed blocks: the palette (256 x B G R X), then the rows in pieces of 64 KB          2,988 files
  type 33  32 bits: flags, 4 depths, w, h, pitch, then packed pieces (flag 4) or the four channels one after the other                  79
  type 22  24 bits, plain rows                                                                                                         305
  26, 30   JPEG inside, without / with coverage: 37 files, not read here
A packed piece: u32 packed length, u32 length (negative: stored), then the bit stream of src/p3/manual/lzss.c.
Alpha: X of the palette, but for the 16 files where it is 0 everywhere.  Nearly every picture is keyed as well: magenta, 0xff00ff, with whatever X (254 in the trees)."""
import io, struct, sys
from pathlib import Path
import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools" / "extract"))
import cpr  # noqa: E402


def unpack(d, at):
    """one packed piece at `at`: (bytes, place behind it)"""
    packed, n = struct.unpack_from("<Ii", d, at)
    end = at + 4 + packed
    at += 8
    if n < 0:
        return bytes(d[at:at - n]), end
    words = d[at:end] + b"\0" * 16
    out = bytearray()
    p = 0

    def take(k):
        nonlocal p
        v = int.from_bytes(words[p >> 3:(p >> 3) + 5], "little") >> (p & 7) & ((1 << k) - 1)
        p += k
        return v
    while len(out) < n:
        if not take(1):
            out.append(take(8))
            continue
        c = take(3)
        dist = (2 << c) - 2 + take(c + 1) + 1
        length, g = 2, 2
        while True:
            v = take(g)
            length += v
            if v != (1 << g) - 1:
                break
            g += 1
        if dist >= length:
            out += out[len(out) - dist:len(out) - dist + length]
        else:
            for _ in range(length):
                out.append(out[-dist])
    return bytes(out[:n]), end


def pieces(d, at, n):
    out = b""
    while len(out) < n:
        b, at = unpack(d, at)
        out += b
    return out[:n], at


class Picture:
    """index: h x w u8 and palette: 256 x 4 (RGBA), or rgba: h x w x 4; key: (r, g, b) or None"""
    def __init__(self, name, index=None, palette=None, rgba=None, key=None):
        self.name, self.index, self.palette, self.key = name, index, palette, key
        self._rgba = rgba

    @property
    def rgba(self):
        """colours, with alpha 0 where the key is"""
        c = self.palette[self.index] if self._rgba is None else self._rgba.copy()
        if self.key is not None:
            c[np.all(c[..., :3] == self.key, -1)] = 0
        return c


def read(d, name=""):
    if d[:2] == b"BM" or name.lower().endswith((".tga", ".jpg")):
        im = Image.open(io.BytesIO(d))
        if im.mode == "P":
            pal = np.zeros((256, 4), np.uint8)
            q = np.array(im.getpalette("RGB"), np.uint8).reshape(-1, 3)
            pal[:len(q), :3], pal[:, 3] = q, 255
            return keyed(Picture(name, np.array(im), pal))
        return keyed(Picture(name, rgba=np.array(im.convert("RGBA"))))
    assert d[:3] == b"AIM", name
    at = 0x29
    t = d[at]
    if t == 34:
        w, h, pitch = struct.unpack_from("<3I", d, at + 9)
        pal, at2 = unpack(d, at + 21)
        rows, _ = pieces(d, at2, h * pitch)
        pal = np.frombuffer(pal, np.uint8).reshape(256, 4)[:, [2, 1, 0, 3]].copy()
        if not pal[:, 3].any():
            pal[:, 3] = 255
        return keyed(Picture(name, np.frombuffer(rows, np.uint8).reshape(h, pitch)[:, :w].copy(), pal))
    if t == 33:
        w, h, pitch = struct.unpack_from("<3I", d, at + 10)
        flags = d[at + 5]
        if flags & 4:
            rows, _ = pieces(d, at + 22, h * pitch)
            a = np.frombuffer(rows, np.uint8).reshape(h, pitch // 4, 4)
        else:
            a, at2 = np.zeros((h * pitch // 4, 4), np.uint8), at + 22
            for i in range(4):
                b, at2 = pieces(d, at2, h * pitch // 4)
                a[:, i] = np.frombuffer(b, np.uint8)
            a = a.reshape(h, pitch // 4, 4)
        a = a[:, :w, [2, 1, 0, 3]].copy()
        if flags & 1 or not a[..., 3].any():
            a[..., 3] = 255
        return keyed(Picture(name, rgba=a))
    if t == 22:
        w, h, pitch = struct.unpack_from("<3I", d, at + 6)
        a = np.frombuffer(d, np.uint8, h * pitch, at + 18).reshape(h, pitch)[:, :w * 3].reshape(h, w, 3)[..., ::-1]
        return keyed(Picture(name, rgba=np.dstack([a, np.full((h, w), 255, np.uint8)])))
    raise ValueError(f"{name}: record {t} is not read here")


def keyed(p):
    c = p.palette[p.index] if p.index is not None else p._rgba
    if np.all(c[..., :3] == (255, 0, 255), -1).any():
        p.key = (255, 0, 255)
    return p


class Archive:
    def __init__(self, path):
        self.blob, self._keep = cpr.open_cpr(Path(path))
        self.at = {e.path.replace("\\", "/").lower(): e for _, _, e in cpr.iter_entries(self.blob)}

    def bytes(self, name):
        e = self.at[name.replace("\\", "/").lower()]
        return bytes(self.blob[e.offset:e.offset + e.size])

    def names(self, part=""):
        return [n for n in self.at if part.lower() in n]

    def picture(self, name):
        return read(self.bytes(name), name)
