#!/usr/bin/env python3
"""capture_565_probe.py — the port-side 565-quantization oracle.

Reads a native Trace-Studio capture (`runs/trace-studio-native/<sess>/sgltrace.bin`)
and reports the 565-truncation signature (`R&7==0 && G&3==0 && B&7==0`, chance
rate ~0.39%) for:
  • every captured SOURCE texture — its pixels (32-bit) or its palette (8-bit),
  • the COMPOSITE (the proxy `ref_*.raw` secondary-surface dumps), whole-frame
    and over a region.

This is the cheap bisector behind findings/render-565-quantization.md §Update 4:
it shows the terrain palettes are 888 yet the composite is ~76% 565, localizing
the gap to the SGL palette→RGB expansion (NOT the blit, NOT the palettes). No
frida, no rebuild — just reads an existing capture.

Usage:
  nix develop --command python3 tools/analyze/capture_565_probe.py \
      runs/trace-studio-native/ingame [--region X0 Y0 X1 Y1] [--top N]

`ref_*.raw` layout: 8-byte (w,h) header + w*h*4 little-endian ARGB (BGRA in mem).
"""
import argparse
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/trace_studio_native"))
from sgltrace import Container, RES_TEX  # noqa: E402


def is565(px: int) -> bool:
    b, g, r = px & 0xFF, (px >> 8) & 0xFF, (px >> 16) & 0xFF
    return (r & 7) == 0 and (g & 3) == 0 and (b & 7) == 0


def sig(pixels) -> float:
    return sum(is565(p) for p in pixels) / len(pixels) if pixels else 0.0


def probe_textures(c: Container, top: int) -> None:
    d = c.data
    u = lambda o: struct.unpack_from("<I", d, o)[0]
    rows = []
    for rid, (t, start, _end) in c.resources.items():
        if t != RES_TEX:
            continue
        p = start + 4
        u(p); p += 4
        w, h, bpp, blend, flags, ck = struct.unpack_from("<6I", d, p); p += 24
        pallen = u(p); p += 4; pal_off = p; p += pallen
        datalen = u(p); p += 4; data_off = p
        npx = w * h
        if bpp == 4 and npx and datalen >= npx * 4:
            px = struct.unpack_from(f"<{npx}I", d, data_off)
            step = max(1, npx // 4000)
            f, what = sig(px[::step]), "pixels"
        elif bpp == 1 and pallen >= 1024:
            pal = struct.unpack_from(f"<{pallen // 4}I", d, pal_off)
            used = [x for x in pal if (x & 0xFFFFFF) != 0xFF00FF and x != 0]
            f, what = sig(used), "palette"
        else:
            f, what = 0.0, "skip"
        rows.append((rid, w, h, bpp, blend, flags, ck, f, what))
    rows.sort(key=lambda r: -(r[1] * r[2]))
    print(f"\n{'rid':>4} {'w':>5} {'h':>5} {'bpp':>3} {'bl':>2} {'flags':>9} "
          f"{'colorkey':>10} {'565sig':>7} what")
    for rid, w, h, bpp, bl, flags, ck, f, what in rows[:top]:
        print(f"{rid:>4} {w:>5} {h:>5} {bpp:>3} {bl:>2} 0x{flags:07x} "
              f"0x{ck:08x} {f * 100:6.1f}% {what}")
    pal565 = [r for r in rows if r[8] == "palette" and r[7] > 0.5]
    print(f"\npalettized: {sum(r[8]=='palette' for r in rows)}  "
          f"(of which >50% 565: {len(pal565)} -> rids {[r[0] for r in pal565]})  "
          f"| 32-bit: {sum(r[8]=='pixels' for r in rows)}")


def probe_composite(sess: Path, region) -> None:
    refs = sorted(sess.glob("ref_*.raw")) or sorted(
        (Path.home() / ".." ).glob("**/openmare/trace/ref_*.raw"))
    # LOCALAPPDATA fallback for a fresh (uncopied) run:
    if not refs:
        import os
        la = os.environ.get("LOCALAPPDATA_TRACE")
        if la:
            refs = sorted(Path(la).glob("ref_*.raw"))
    if not refs:
        print("\n[composite] no ref_*.raw found in session dir")
        return
    import random
    random.seed(1)
    for ref in refs[:1]:
        d = ref.read_bytes()
        w, h = struct.unpack_from("<2I", d, 0)
        off = 8
        def samp(x0, y0, x1, y1, k=6000):
            out = []
            for _ in range(k):
                x = random.randint(x0, x1 - 1); y = random.randint(y0, y1 - 1)
                out.append(struct.unpack_from("<I", d, off + (y * w + x) * 4)[0])
            return out
        print(f"\n[composite] {ref.name}  {w}x{h}")
        print(f"  whole frame 565sig = {sig(samp(0,0,w,h))*100:5.1f}%")
        if region:
            x0, y0, x1, y1 = region
            print(f"  region {region} 565sig = {sig(samp(x0,y0,x1,y1))*100:5.1f}%")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("session", help="capture dir (holds sgltrace.bin [+ ref_*.raw])")
    ap.add_argument("--region", nargs=4, type=int, metavar=("X0", "Y0", "X1", "Y1"),
                    help="composite sub-region to sample (e.g. terrain viewport)")
    ap.add_argument("--top", type=int, default=40, help="textures to list")
    a = ap.parse_args()
    sess = Path(a.session)
    binp = sess / "sgltrace.bin"
    if not binp.exists():
        print(f"no sgltrace.bin under {sess}"); return 1
    c = Container.load(binp)
    print(f"capture {binp}  frames={c.n_frames} resources={len(c.resources)} dev={c.dev}")
    probe_textures(c, a.top)
    probe_composite(sess, a.region)
    return 0


if __name__ == "__main__":
    sys.exit(main())
