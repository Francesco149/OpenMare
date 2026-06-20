#!/usr/bin/env python3
"""Read a RES_TEX resource's LOADED palette out of an sgltrace container.

The decisive reader for the water-desaturation experiment
(docs/findings/water-desaturation.md): the in-game water sheet is captured as a
palettized RES_TEX (the port's = rid 9, 512x256 bpp=1). Its palette is exactly
what the SGL decoded from the asset at load — so comparing the PORT vs RETAIL
loaded palette for the same sheet tells us whether retail's teal comes from a
variant/at-load recolor (palette differs) or a per-blit modulate at draw time
(palette identical-gray, tint applied later).

Palette entries are 4-byte ARGB u32 (0xAARRGGBB), matching the finding's
`0xff515861 = R81 G88 B97`.

  read_palette.py <cap.bin>            # list every palettized RES_TEX (rid, dims, palette stats)
  read_palette.py <cap.bin> <rid>      # dump that rid's full palette + saturation summary
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from sgltrace import Container, RES_TEX  # noqa: E402


def res_tex_fields(d: bytes, rec: int) -> dict:
    """Decode a RES_TEX record header + palette starting at byte `rec`."""
    u = lambda o: struct.unpack_from("<I", d, o)[0]
    assert u(rec) == RES_TEX, f"record at {rec} is not RES_TEX"
    rid = u(rec + 4)
    w, h, bpp, blend, flags, ck = struct.unpack_from("<6I", d, rec + 8)
    pallen = u(rec + 32)
    pal_off = rec + 36
    pal = [u(pal_off + 4 * k) for k in range(pallen // 4)]
    datalen = u(pal_off + pallen)
    return dict(rid=rid, w=w, h=h, bpp=bpp, blend=blend, flags=flags, ck=ck,
                pallen=pallen, pal=pal, datalen=datalen)


def argb(v: int) -> tuple[int, int, int, int]:
    return (v >> 24) & 0xff, (v >> 16) & 0xff, (v >> 8) & 0xff, v & 0xff


def pal_stats(pal: list[int]) -> dict:
    """Saturation / hue summary so 'gray' vs 'teal' is a number, not a vibe.

    teal = G,B noticeably above R (water); gray = R≈G≈B. Reports the mean RGB,
    the mean (B-R)/(G-R) lifts, and what fraction of entries are 'tealish'
    (B>R+8 and G>R+4) vs 'grayish' (max-min channel spread <= 8).
    """
    rs = gs = bs = 0
    teal = gray = 0
    n = 0
    for v in pal:
        _, r, g, b = argb(v)
        if (r, g, b) == (0, 0, 0):
            continue  # transparent/unused slot — don't pollute the mean
        n += 1
        rs += r; gs += g; bs += b
        if b > r + 8 and g > r + 4:
            teal += 1
        if max(r, g, b) - min(r, g, b) <= 8:
            gray += 1
    if not n:
        return dict(n=0)
    return dict(n=n, mean=(rs / n, gs / n, bs / n),
                g_lift=(gs - rs) / n, b_lift=(bs - rs) / n,
                teal_frac=teal / n, gray_frac=gray / n)


def main() -> int:
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    cap = sys.argv[1]
    c = Container.load(cap)
    d = c.data
    want = int(sys.argv[2], 0) if len(sys.argv) >= 3 else None

    rows = []
    for rid, (typ, rec, _end) in sorted(c.resources.items()):
        if typ != RES_TEX:
            continue
        f = res_tex_fields(d, rec)
        if f["pallen"] == 0:
            continue
        rows.append(f)

    if want is None:
        print(f"{cap}: {len(rows)} palettized RES_TEX")
        print(f"{'rid':>5} {'dims':>10} {'bpp':>3} {'pal':>5} {'flags':>10} "
              f"{'mean RGB':>18} {'b_lift':>7} {'teal%':>6} {'gray%':>6}")
        for f in rows:
            s = pal_stats(f["pal"])
            mean = (f"{s['mean'][0]:5.1f},{s['mean'][1]:5.1f},{s['mean'][2]:5.1f}"
                    if s.get("n") else " " * 17)
            print(f"{f['rid']:>5} {f['w']}x{f['h']:<5} {f['bpp']:>3} "
                  f"{f['pallen']//4:>5} 0x{f['flags']:08x} {mean:>18} "
                  f"{s.get('b_lift', 0):7.1f} {s.get('teal_frac', 0)*100:5.1f} "
                  f"{s.get('gray_frac', 0)*100:5.1f}")
        return 0

    match = [f for f in rows if f["rid"] == want]
    if not match:
        raise SystemExit(f"rid {want} not a palettized RES_TEX in {cap} "
                         f"(have {[f['rid'] for f in rows]})")
    f = match[0]
    s = pal_stats(f["pal"])
    print(f"rid {f['rid']}: {f['w']}x{f['h']} bpp={f['bpp']} "
          f"flags=0x{f['flags']:x} ck=0x{f['ck']:x} pal={f['pallen']//4} entries")
    print(f"  stats: mean RGB={tuple(round(x,1) for x in s['mean'])} "
          f"b_lift={s['b_lift']:.1f} g_lift={s['g_lift']:.1f} "
          f"teal={s['teal_frac']*100:.0f}% gray={s['gray_frac']*100:.0f}%  (n={s['n']})")
    for k, v in enumerate(f["pal"]):
        a, r, g, b = argb(v)
        tag = "teal" if (b > r + 8 and g > r + 4) else ("gray" if max(r, g, b) - min(r, g, b) <= 8 else "")
        print(f"  [{k:>3}] 0x{v:08x}  R{r:<3} G{g:<3} B{b:<3}  {tag}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
