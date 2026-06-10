#!/usr/bin/env python3
"""
tools/analyze/aim_residual.py — minimap `.aim` overlay, decisive experiment #1.

The pm47b session proved the in-game minimap mottle is *born in the build*
(FUN_0059ceb0) but that the displayed water is NOT a per-channel function of the
stretched .aim (blue correlation only 0.42). The build order is

    colorize(0)  ->  .aim stretch+LUT+blit  ->  colorize(1)

where colorize == FUN_0059ca00 paints terrain cells into FLAT per-type ARGB
colors (no mottle). So the hypothesis is:

    displayed_water = base(colorize flat color) (+) k * pattern(.aim)

This tool tests it offline against ground truth on disk:
  * built display surface   runs/mmdisp/minimap_disp.bin (257x226 BGRA, pitch 1028)
  * the 256-byte recolor LUT runs/mmdisp/minimap_lut.bin  (= CTownMap ctor curve)
  * the source asset         /tmp/aim/iso/towns/0.aim     (272x155 RGB888, bottom-up)

It (1) decodes + nearest-stretches + per-byte-LUTs the .aim into a 257x226 BGRA
surface S, (2) loads the built surface D, (3) reproduces the pm47b per-channel
correlations, and (4) computes the residual D - S and asks whether it is
piecewise-flat (clusters at the FUN_0059ca00 flat colors). A flat residual
cracks the model.

    nix develop -c python3 tools/analyze/aim_residual.py

See docs/findings/ingame-minimap.md "The `.aim` overlay pipeline".
"""
from __future__ import annotations

import argparse
from collections import Counter
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
DISP = ROOT / "runs/mmdisp/minimap_disp.bin"
LUT = ROOT / "runs/mmdisp/minimap_lut.bin"
AIM = Path("/tmp/aim/iso/towns/0.aim")

DW, DH, PITCH = 257, 226, 1028          # built surface dims (minimap_disp.json)
AW, AH = 272, 155                       # .aim dims (header @0x2e/0x32)

# ---- FUN_0059ca00 colorize flat colors (negative-hex ARGB constants) --------
# Each `iVar4 = -0xNNNNNN` in docs/decompiled/by-address/59ca00.c is a 32-bit
# ARGB color stored two's-complement. Decode them so we can match the residual.
COLORIZE_NEG = {
    "water/default-A (0-0xb,0x15,0x16,0x1b,0x29,0x2e-0x31,0x37,0x52)": 0xFFB7BF,
    "land default": 0xA57CD3,
    "0xe water-blue": 0xDD9E6E,
    "0x10/0x17/0x18": 0x546074,
    "0x14": 0xE3A2E7,
    "0x2c grass": 0xF5FF67,
    "0x2d": 0x6CFFEE,
    "0x2a.. greenA (rec==0)": 0x6CFFF6,   # (-(...)&0x6cfff5)-0x6cfff6 -> base
    "0x50.. (bVar1>=thresh)": 0xC6CBD3,
}


def neg_to_argb(neg: int) -> tuple[int, int, int, int]:
    """-0xNNNNNN as a 32-bit ARGB -> (A,R,G,B)."""
    v = (-neg) & 0xFFFFFFFF
    return (v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF


def decode_aim(flip: bool = True) -> np.ndarray:
    """Decode 0.aim -> (AH, AW, 3) RGB uint8. Rows are bottom-up; flip to match
    display orientation."""
    raw = AIM.read_bytes()
    hdr = len(raw) - AW * AH * 3
    px = np.frombuffer(raw[hdr:], dtype=np.uint8).reshape(AH, AW, 3)
    if flip:
        px = px[::-1]
    return np.ascontiguousarray(px)


def stretch(aim: np.ndarray, mode: str = "floor") -> np.ndarray:
    """Nearest-resample 272x155 -> 257x226. mode in floor/round/center."""
    xs = np.arange(DW)
    ys = np.arange(DH)
    if mode == "floor":
        sx = np.floor(xs * AW / DW).astype(int)
        sy = np.floor(ys * AH / DH).astype(int)
    elif mode == "round":
        sx = np.round(xs * AW / DW).astype(int)
        sy = np.round(ys * AH / DH).astype(int)
    elif mode == "center":
        sx = np.floor((xs + 0.5) * AW / DW).astype(int)
        sy = np.floor((ys + 0.5) * AH / DH).astype(int)
    else:
        raise ValueError(mode)
    sx = np.clip(sx, 0, AW - 1)
    sy = np.clip(sy, 0, AH - 1)
    return aim[np.ix_(sy, sx)]            # (DH, DW, 3) RGB


def load_disp() -> np.ndarray:
    """built surface -> (DH, DW, 4) BGRA uint8."""
    raw = DISP.read_bytes()
    rows = []
    for y in range(DH):
        rows.append(np.frombuffer(raw[y * PITCH: y * PITCH + DW * 4], dtype=np.uint8))
    return np.stack(rows).reshape(DH, DW, 4)


def lutd_stretch(aim_rgb_stretched: np.ndarray, lut: np.ndarray) -> np.ndarray:
    """Build the LUT'd 32-bit work surface as BGRA, then return as RGB for
    comparison. The work surface is BGRA with A=255 pre-LUT; the LUT is applied
    to EVERY byte (B,G,R,A). Returns (DH,DW,4) BGRA after-LUT."""
    h, w, _ = aim_rgb_stretched.shape
    bgra = np.zeros((h, w, 4), np.uint8)
    bgra[..., 0] = aim_rgb_stretched[..., 2]   # B
    bgra[..., 1] = aim_rgb_stretched[..., 1]   # G
    bgra[..., 2] = aim_rgb_stretched[..., 0]   # R
    bgra[..., 3] = 255                          # A
    return lut[bgra]                            # per-byte LUT


def corr(a: np.ndarray, b: np.ndarray) -> float:
    a = a.astype(float); b = b.astype(float)
    if a.std() == 0 or b.std() == 0:
        return float("nan")
    return float(np.corrcoef(a, b)[0, 1])


def align_sweep() -> None:
    """Find the flip/stretch/shift/channel mapping that maximizes built-vs-aim
    correlation over water (reproduce pm47b's 0.84). Prints a compact report."""
    D = load_disp()
    D_rgb = D[..., [2, 1, 0]].astype(int)
    water = (D_rgb[..., 2] > D_rgb[..., 1]) & (D_rgb[..., 2] > D_rgb[..., 0] + 10)
    print(f"\n=== ALIGN SWEEP (water px = {int(water.sum())}) ===")
    best = (-2.0, None)
    for flip in (True, False):
        aim = decode_aim(flip=flip)
        for mode in ("floor", "round", "center"):
            str_rgb = stretch(aim, mode)            # raw stretched RGB (pre-LUT)
            # cross-channel corr matrix: built[i] vs stretch[j]
            mat = np.zeros((3, 3))
            for i in range(3):
                for j in range(3):
                    mat[i, j] = corr(D_rgb[..., i][water], str_rgb[..., j][water])
            mx = np.nanmax(np.abs(mat))
            bi, bj = np.unravel_index(np.nanargmax(np.abs(mat)), mat.shape)
            print(f"  flip={flip!s:5s} mode={mode:6s} | maxcorr={mx:.3f} "
                  f"(built {'RGB'[bi]} vs aim {'RGB'[bj]})  diag(GG)={mat[1,1]:+.3f}")
            if mx > best[0]:
                best = (mx, (flip, mode))
    # integer-shift search on the best config, channel G->G
    flip, mode = best[1]
    aim = decode_aim(flip=flip)
    str_rgb = stretch(aim, mode)
    print(f"\n  shift search on best (flip={flip}, mode={mode}), built-G vs aim-G:")
    bestshift = (-2.0, (0, 0))
    for dy in range(-4, 5):
        row = []
        for dx in range(-4, 5):
            s = np.roll(np.roll(str_rgb[..., 1], dy, 0), dx, 1)
            c = corr(D_rgb[..., 1][water], s[water])
            row.append(c)
            if c > bestshift[0]:
                bestshift = (c, (dy, dx))
        print("   dy=%+d  " % dy + " ".join(f"{v:+.2f}" for v in row))
    print(f"  best shift: corr={bestshift[0]:.3f} at (dy,dx)={bestshift[1]}")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", type=Path, default=Path("/tmp/aim_residual.png"))
    ap.add_argument("--mode", default="floor", choices=["floor", "round", "center"])
    ap.add_argument("--sweep", action="store_true", help="run alignment sweep only")
    args = ap.parse_args()

    if args.sweep:
        align_sweep()
        return 0

    # ---- CORRECTED alignment (from --sweep): flip=False, channel-swap B<->R ----
    # built channel order RGB is fed by aim bytes [2,1,0] (engine reads .aim BGR).
    aim = decode_aim(flip=False)
    str_rgb = stretch(aim, args.mode)                 # raw stretched, aim byte order
    pred_raw = str_rgb[..., [2, 1, 0]].astype(int)    # reorder -> built RGB space
    lut = np.frombuffer(LUT.read_bytes(), dtype=np.uint8)
    pred_lut = lut[str_rgb][..., [2, 1, 0]].astype(int)
    D = load_disp()
    D_rgb = D[..., [2, 1, 0]].astype(int)

    water = (D_rgb[..., 2] > D_rgb[..., 1]) & (D_rgb[..., 2] > D_rgb[..., 0] + 10)
    land = ~water
    print(f"=== affine fit  built[c] = a*pred[c] + b  (water={int(water.sum())}, "
          f"land={int(land.sum())}) ===")
    for label, P in (("RAW aim", pred_raw), ("LUT'd aim", pred_lut)):
        print(f"\n  -- {label} --")
        for region, mask in (("water", water), ("land", land), ("all", np.ones_like(water))):
            line = f"    {region:6s}"
            for ci, cn in enumerate("RGB"):
                x = P[..., ci][mask].astype(float)
                y = D_rgb[..., ci][mask].astype(float)
                if x.std() == 0:
                    line += f"  {cn}: flat"
                    continue
                a, b = np.polyfit(x, y, 1)
                err = y - (a * x + b)
                line += f"  {cn}: a={a:+.2f} b={b:+6.1f} σ={err.std():4.1f}"
            print(line)

    # ---- EXPLICIT MODULATE2X model: built = 2 * LUT'd_aim * base / 255 ----
    # base = colorize 0xe water-blue (34,97,146); blit = D3D modulate2x.
    base = np.array([34, 97, 146], float)
    mod2x = np.clip(2.0 * pred_lut * base / 255.0, 0, 255)
    err = np.abs(D_rgb - mod2x)
    print("\n=== EXPLICIT modulate2x: built ?= 2*LUT'd_aim*(34,97,146)/255 (water) ===")
    for ci, cn in enumerate("RGB"):
        e = err[..., ci][water]
        print(f"  {cn}: meanabs={e.mean():.2f}  max={e.max():.0f}  "
              f"(built {D_rgb[...,ci][water].mean():.1f} vs model "
              f"{mod2x[...,ci][water].mean():.1f})")
    ew = err[water].max(1)
    print(f"  water overall mean-abs={err[water].mean():.2f}  pct<8={100*(ew<8).mean():.1f}%"
          f"  pct<16={100*(ew<16).mean():.1f}%")

    # residual using the best simple model: per-channel affine over ALL px
    print("\n=== global affine model  built = a*pred_raw + b (per channel) ===")
    pred_model = np.zeros_like(D_rgb)
    for ci in range(3):
        x = pred_raw[..., ci].reshape(-1).astype(float)
        y = D_rgb[..., ci].reshape(-1).astype(float)
        a, b = np.polyfit(x, y, 1)
        pred_model[..., ci] = np.clip(a * pred_raw[..., ci] + b, 0, 255)
        err = D_rgb[..., ci] - (a * pred_raw[..., ci] + b)
        print(f"  {'RGB'[ci]}: a={a:+.3f} b={b:+6.1f}  meanabs={np.abs(err).mean():.2f} "
              f"max={np.abs(err).max():.0f}")
    diff = np.abs(D_rgb - pred_model)
    print(f"  overall mean-abs-diff = {diff.mean():.2f}  (pct<8: "
          f"{100*(diff.max(2)<8).mean():.1f}%)")
    panel = np.concatenate([D_rgb, np.clip(pred_model,0,255), np.clip(diff*3,0,255)],
                           axis=1).astype(np.uint8)
    Image.fromarray(panel, "RGB").resize((panel.shape[1]*2, panel.shape[0]*2),
                                         Image.NEAREST).save(args.out)
    print(f"\nwrote {args.out}  (built | affine-model | diff*3, 2x)")
    return 0


def _old_main_residual() -> int:
    args = argparse.Namespace(out=Path("/tmp/aim_residual.png"), mode="floor")

    print("=== FUN_0059ca00 colorize flat colors (ARGB) ===")
    for name, neg in COLORIZE_NEG.items():
        a, r, g, b = neg_to_argb(neg)
        print(f"  {name:48s} -> A{a:3d} R{r:3d} G{g:3d} B{b:3d}  (RGB {r},{g},{b})")

    lut = np.frombuffer(LUT.read_bytes(), dtype=np.uint8)
    print(f"\n=== LUT (256B) === min={lut.min()} max={lut.max()} "
          f"lut[0]={lut[0]} lut[128]={lut[128]} lut[255]={lut[255]}")

    aim = decode_aim(flip=True)
    str_rgb = stretch(aim, args.mode)             # (DH,DW,3) RGB
    S = lutd_stretch(str_rgb, lut)                # (DH,DW,4) BGRA, after LUT
    D = load_disp()                               # (DH,DW,4) BGRA built surface

    # ---- as RGB for human-readable stats ----
    S_rgb = S[..., [2, 1, 0]].astype(int)         # R,G,B
    D_rgb = D[..., [2, 1, 0]].astype(int)
    print(f"\n=== built surface D === mean RGB {D_rgb.reshape(-1,3).mean(0).round(1)} "
          f"alpha mean {D[...,3].mean():.1f}")
    print(f"=== LUT'd stretch S === mean RGB {S_rgb.reshape(-1,3).mean(0).round(1)} "
          f"alpha mean {S[...,3].mean():.1f}")

    # ---- water mask: blue-dominant in the BUILT surface (pm47b criterion) ----
    water = (D_rgb[..., 2] > D_rgb[..., 1]) & (D_rgb[..., 2] > D_rgb[..., 0] + 10)
    nwater = int(water.sum())
    print(f"\n=== water mask (built B>G and B>R+10): {nwater} px "
          f"({100*nwater/(DW*DH):.1f}%) ===")

    # ---- reproduce pm47b per-channel correlations over water ----
    print("\n=== per-channel correlation  built vs LUT'd-stretch (water px) ===")
    for ci, cn in enumerate("RGB"):
        d = D_rgb[..., ci][water].astype(float)
        s = S_rgb[..., ci][water].astype(float)
        if d.std() > 0 and s.std() > 0:
            cc = np.corrcoef(d, s)[0, 1]
        else:
            cc = float("nan")
        print(f"  {cn}: corr={cc:.3f}  built mean {d.mean():.1f} std {d.std():.1f}"
              f" | stretch mean {s.mean():.1f} std {s.std():.1f}")

    # ---- residual D - S over water; is it piecewise-flat? ----
    resid = D_rgb - S_rgb                          # signed per channel
    rw = resid[water]
    print("\n=== residual (D - S) over water ===")
    for ci, cn in enumerate("RGB"):
        col = rw[..., ci]
        print(f"  {cn}: mean {col.mean():7.2f} std {col.std():6.2f} "
              f"min {col.min():5d} max {col.max():5d}")

    # cluster the residual triplets: if flat-per-region, few dominant triplets
    trip = [tuple(v) for v in rw]
    common = Counter(trip).most_common(12)
    print("\n  most common residual (R,G,B) triplets over water:")
    for t, c in common:
        print(f"    {str(t):20s}  x{c:6d}  ({100*c/nwater:.1f}%)")

    # ---- also: does the BUILT water value itself cluster (flat colorize)? ----
    dtrip = Counter(tuple(v) for v in D_rgb[water]).most_common(12)
    print("\n  most common BUILT (R,G,B) values over water (flat-color test):")
    for t, c in dtrip:
        print(f"    {str(t):20s}  x{c:6d}  ({100*c/nwater:.1f}%)")

    # ---- visualization: built | LUT'd-stretch | residual(abs, x3) ----
    resid_vis = np.clip(np.abs(resid) * 3, 0, 255).astype(np.uint8)
    panel = np.concatenate([
        D_rgb.astype(np.uint8),
        S_rgb.astype(np.uint8),
        resid_vis,
    ], axis=1)
    Image.fromarray(panel, "RGB").resize((panel.shape[1] * 2, panel.shape[0] * 2),
                                         Image.NEAREST).save(args.out)
    print(f"\nwrote {args.out}  (built | LUT'd-stretch | |residual|x3, 2x)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
