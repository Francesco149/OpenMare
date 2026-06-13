#!/usr/bin/env python3
"""OpenMare native Trace Studio — sgltrace container reader (Python).

A faithful parser for the flat container the proxy ddraw_Dll.dll writes and the
C replayer reads (format: format/sgltrace_format.h). The C replayer renders
frames; this library lets the Python side REASON about a container — frame
count, each kept frame's present index + byte range + resources referenced /
defined — and re-emit a sub-window as a standalone container (for the slice
cache). Streaming, native endian (i686), no external deps.

A container is `[MAGIC][VERSION][DEV_PARAMS]` then, per kept frame, a section:
`[new RES…][scalar-state preamble][this frame's calls][Present]`. Resources
(source bitmaps) are content-hash dedup'd across the WHOLE window, so a frame's
bound resource may have been DEFINED in an earlier section — slicing pulls those
forward (see slice_window).
"""
from __future__ import annotations

import struct
import sys
from dataclasses import dataclass, field
from pathlib import Path

MAGIC = 0x314C4753  # "SGL1"

# record types (mirror sgltrace_format.h)
DEV_PARAMS, RES_TEX, RES_CLIPPER, RES_FONT, RES_RAW = 1, 2, 3, 4, 5
SetRenderSource, SetRenderDest, SetConstantColor, SetBlendMode = 16, 17, 18, 19
Set2dClippingMode, SetActiveClipper, SetColorKey, SetFont = 20, 21, 22, 23
SetTextMode, SetZoomFactor, SetScreenDimensions = 24, 25, 26
ResetClipper, SetClipRect4i, AddClipRect4i, SubClipRect4i = 32, 33, 34, 35
FillSolidRect, ClearBuffer, DrawBitmapRect, StretchBitmapRect = 40, 41, 42, 43
DrawBitmapAlphaMask, Blt_RC, Blt, DrawText, DrawLine = 44, 45, 46, 47, 48
Begin3D, Finish3D, OffscreenToFront, RawBlit = 49, 50, 51, 52
UNSUPPORTED, Present, EOF = 80, 90, 99

OPNAME = {v: k for k, v in globals().items() if isinstance(v, int) and k[0].isupper()}

# payload size (bytes) for fixed-size call records, keyed by type. Variable-size
# records (RES_*, DrawText, UNSUPPORTED-with-data) are handled explicitly.
_FIXED = {
    SetConstantColor: 4, SetBlendMode: 4, Set2dClippingMode: 4, SetActiveClipper: 4,
    SetColorKey: 4, SetFont: 4, SetTextMode: 4, SetZoomFactor: 12, SetScreenDimensions: 24,
    ResetClipper: 0, SetClipRect4i: 16, AddClipRect4i: 16, SubClipRect4i: 16,
    FillSolidRect: 16, ClearBuffer: 12, DrawBitmapRect: 24, StretchBitmapRect: 32,
    DrawBitmapAlphaMask: 24, Blt_RC: 4, Blt: 4, DrawLine: 16, RawBlit: 12,
    Begin3D: 0, Finish3D: 0, OffscreenToFront: 4, UNSUPPORTED: 4,
}
_DRAWS = {FillSolidRect, DrawBitmapRect, StretchBitmapRect, DrawBitmapAlphaMask,
          Blt_RC, Blt, DrawText, DrawLine, OffscreenToFront, RawBlit}


@dataclass
class Frame:
    index: int
    present: int                      # SwapBuffer present-count
    byte_start: int
    byte_end: int
    res_defined: list[int] = field(default_factory=list)
    res_referenced: set[int] = field(default_factory=set)
    n_draws: int = 0
    n_calls: int = 0


class Container:
    def __init__(self, data: bytes):
        self.data = data
        self.magic = self.version = 0
        self.dev: dict[str, int] = {}
        self.frames: list[Frame] = []
        self.resources: dict[int, tuple[int, int, int]] = {}   # id -> (type, start, end)
        self._parse()

    @classmethod
    def load(cls, path) -> "Container":
        return cls(Path(path).read_bytes())

    def _parse(self) -> None:
        d, n, p = self.data, len(self.data), 0
        u = lambda off: struct.unpack_from("<I", d, off)[0]
        i = lambda off: struct.unpack_from("<i", d, off)[0]
        self.magic = u(p); p += 4
        self.version = u(p); p += 4
        if self.magic != MAGIC:
            raise ValueError(f"bad magic 0x{self.magic:08x} (want 0x{MAGIC:08x})")
        sect_start = p
        res_def: list[int] = []
        res_ref: set[int] = set()
        ndraws = ncalls = 0
        while p < n:
            t = u(p); rec = p; p += 4
            if t == DEV_PARAMS:
                fields = ("w", "h", "bpp", "refresh", "fullscreen", "flags")
                self.dev = dict(zip(fields, struct.unpack_from("<6I", d, p))); p += 24
                sect_start = p
            elif t == RES_TEX:
                rid = u(p); p += 4
                p += 24                                  # w,h,bpp,blend,flags,colorkey
                pallen = u(p); p += 4; p += pallen
                datalen = u(p); p += 4; p += datalen
                self.resources[rid] = (RES_TEX, rec, p); res_def.append(rid)
            elif t in (RES_CLIPPER,):
                rid = u(p); p += 4
                self.resources[rid] = (t, rec, p); res_def.append(rid)
            elif t == RES_FONT:
                rid = u(p); p += 4
                p += 24                                  # atlas_resid,kind,cw,ch,a5,a6
                clen = u(p); p += 4; p += clen
                self.resources[rid] = (t, rec, p); res_def.append(rid)
            elif t == RES_RAW:
                rid = u(p); p += 4
                p += 8                                   # w,h
                dl = u(p); p += 4; p += dl
                self.resources[rid] = (RES_RAW, rec, p); res_def.append(rid)
            elif t == RawBlit:
                resid = u(p); p += 12                    # resid, dx, dy
                res_ref.add(resid); ndraws += 1; ncalls += 1
            elif t == SetRenderSource:
                tag = u(p); val = i(p + 4); p += 8
                if tag == 0 and val >= 0:
                    res_ref.add(val)
            elif t == SetRenderDest:
                p += 8                                   # tag, val
            elif t == DrawText:
                p += 8; ln = u(p); p += 4; p += ln; ndraws += 1; ncalls += 1
            elif t == Present:
                present = u(p); p += 4
                self.frames.append(Frame(len(self.frames), present, sect_start, p,
                                         res_def, res_ref, ndraws, ncalls))
                sect_start = p; res_def, res_ref = [], set(); ndraws = ncalls = 0
            elif t == EOF:
                break
            elif t in _FIXED:
                p += _FIXED[t]
                if t in _DRAWS: ndraws += 1
                ncalls += 1
            else:
                raise ValueError(f"unknown op {t} at {rec}")

    @property
    def n_frames(self) -> int: return len(self.frames)

    def header_bytes(self) -> bytes:
        return self.data[: self.frames[0].byte_start] if self.frames else self.data

    def slice_window(self, a: int, b: int) -> bytes:
        """Re-emit kept frames [a,b) as a STANDALONE container (pull forward any
        content-dedup'd resource first defined before the slice)."""
        if not (0 <= a < b <= self.n_frames):
            raise ValueError(f"slice [{a},{b}) out of range (0..{self.n_frames})")
        out = bytearray(self.header_bytes())
        need: set[int] = set(); inside: set[int] = set()
        for f in self.frames[a:b]:
            need |= f.res_referenced; inside.update(f.res_defined)
        for rid in sorted(need - inside):
            ent = self.resources.get(rid)
            if ent: out += self.data[ent[1]:ent[2]]
        for f in self.frames[a:b]:
            out += self.data[f.byte_start:f.byte_end]
        out += struct.pack("<I", EOF)
        return bytes(out)


def summary(path) -> dict:
    c = Container.load(path)
    return {
        "file": str(path), "version": c.version, "n_frames": c.n_frames,
        "dims": f"{c.dev.get('w')}x{c.dev.get('h')}@{c.dev.get('bpp')}",
        "present_first": c.frames[0].present if c.frames else None,
        "present_last": c.frames[-1].present if c.frames else None,
        "n_resources": len(c.resources),
        "draws_total": sum(f.n_draws for f in c.frames),
    }


def dump_frame(path, idx: int) -> None:
    """Decode one frame's call stream (for de-risk sanity)."""
    c = Container.load(path)
    d = c.data
    f = c.frames[idx]
    u = lambda o: struct.unpack_from("<I", d, o)[0]
    i = lambda o: struct.unpack_from("<i", d, o)[0]
    print(f"frame {idx} present={f.present} bytes[{f.byte_start},{f.byte_end}) "
          f"draws={f.n_draws} calls={f.n_calls} res_ref={sorted(f.res_referenced)}")
    p = f.byte_start
    while p < f.byte_end:
        t = u(p); p += 4
        name = OPNAME.get(t, f"op{t}")
        if t == RES_TEX:
            rid = u(p); w, h, bpp, blend, flags, ck = struct.unpack_from("<6I", d, p+4)
            print(f"  RES_TEX id={rid} {w}x{h} bpp={bpp} blend={blend} flags=0x{flags:x} ck=0x{ck:x}")
            p += 4 + 24; pl = u(p); p += 4 + pl; dl = u(p); p += 4 + dl
        elif t == RES_RAW:
            rid = u(p); w, h = struct.unpack_from("<2I", d, p+4); p += 12; dl = u(p); p += 4 + dl
            print(f"  RES_RAW id={rid} {w}x{h}")
        elif t == RES_FONT:
            rid = u(p); p += 4 + 24; cl = u(p); cs = d[p+4:p+4+cl]; p += 4 + cl
            print(f"  RES_FONT id={rid} charset={cs!r}")
        elif t == RES_CLIPPER:
            print(f"  RES_CLIPPER id={u(p)}"); p += 4
        elif t == RawBlit:
            print(f"  RawBlit res={u(p)} dst=({struct.unpack_from('<2i', d, p+4)})"); p += 12
        elif t == Present:
            print(f"  Present {u(p)}"); p += 4
        elif t in (SetRenderSource, SetRenderDest):
            tag, val = u(p), i(p+4); p += 8
            print(f"  {name} {'res' if tag==0 else 'sentinel'} {val}")
        elif t == DrawText:
            x, y = i(p), i(p+4); ln = u(p+8); s = d[p+12:p+12+ln]; p += 12+ln
            print(f"  DrawText ({x},{y}) {s!r}")
        elif t in _FIXED:
            sz = _FIXED[t]; args = struct.unpack_from(f"<{sz//4}i", d, p) if sz else ()
            p += sz
            print(f"  {name} {args}")
        else:
            print(f"  ?? {name} (no decoder)"); break


if __name__ == "__main__":
    import json
    if len(sys.argv) < 2:
        raise SystemExit("usage: sgltrace.py <cap.bin> [frame_idx_to_dump]")
    if len(sys.argv) >= 3:
        dump_frame(sys.argv[1], int(sys.argv[2]))
    else:
        print(json.dumps(summary(sys.argv[1]), indent=1))
