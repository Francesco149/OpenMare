"""methods.py: every method behind one door.  `python3 methods.py jobs OUT.npz DIR..` collects the pieces of DIR/*.npy for nets.py;  `run(method, piece, k)` gives R G B A, k times as large.

  repeat, cubic, xbr (ffmpeg's xbr filter: for looking only, LGPL)       here
  NAME                                                                    a network: raw/NAME.npz as nets.py has written it, factor 2 or 4; brought to k by halving, or by a second pass (NAME2)"""
import json, subprocess, sys
from pathlib import Path
import numpy as np
import pictures as P

RAW = Path("raw")
_npz = {}


def raw(method, i):
    """from raw/METHOD.npz or raw/METHOD-*.npz"""
    if method not in _npz:
        _npz[method] = [np.load(f) for f in sorted(RAW.glob(method + ".npz")) + sorted(RAW.glob(method + "-*.npz"))]
    return next((z[i] for z in _npz[method] if i in z.files), None)


def xbr(c, k):
    h, w = c.shape[:2]
    p = subprocess.run(["ffmpeg", "-v", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{w}x{h}", "-i", "-", "-vf", f"format=bgra,xbr={k}", "-pix_fmt", "rgb24", "-f", "rawvideo", "-"],
                       input=np.clip(c + 0.5, 0, 255).astype(np.uint8).tobytes(), capture_output=True, check=True)
    return np.frombuffer(p.stdout, np.uint8).reshape(h * k, w * k, 3)


def to(x, f, k):
    """a result f times as large brought to k times (area for whole steps, else a cubic curve and area)"""
    if f == k:
        return x
    if f % k == 0:
        return P.shrink(x, f // k)
    return P.shrink(P.grow(x, k), f) if f > 1 else P.grow(x, k)


def tag(on):
    return "x" * on[0] + "y" * on[1]


def run(method, a, k, hard=False, back=True, sigma=0.75, rhomb=False, on=(False, False), edges=True):
    if method == "repeat":
        return a.repeat(k, 0).repeat(k, 1)
    kind = P.kind(a)
    c, al = P.prepare_rhomb(a) if rhomb else P.prepare(a, on=on)
    if method == "cubic":
        x, back = P.grow(c, k), False
    elif method == "xbr":
        x, back = xbr(c, k).astype(np.float32), False
    else:
        r = raw(method, P.name(a, kind) + ("r" if rhomb else tag(on)))
        if r is None:
            return None
        x = to(r.astype(np.float32), r.shape[0] // c.shape[0], k)
    e = None
    if edges and kind == "keyed" and not hard:
        e = raw("edges", P.name(a, kind) + tag(on))
        e = None if e is None else to(e.astype(np.float32), 4, k)
    return P.finish(x, c, al, k, hard=hard, back=back, sigma=sigma, cover=e)


if __name__ == "__main__":
    J = {}
    for d in sys.argv[3:]:
        for f in sorted(Path(d).glob("*.npy")):
            a = np.load(f)
            t = f.stem[16:]                                  # ID or IDx, IDy, IDxy: goes on with itself
            J[f.stem] = np.clip(P.prepare(a, on=("x" in t, "y" in t))[0] + 0.5, 0, 255).astype(np.uint8)
            if a.shape[:2] == (21, 34) and P.kind(a) == "keyed":
                J[f.stem[:16] + "r"] = np.clip(P.prepare_rhomb(a)[0] + 0.5, 0, 255).astype(np.uint8)
    np.savez(sys.argv[2], **J)
    E = {}                                                   # and the outlines, for edges.py
    for d in sys.argv[3:]:
        for f in sorted(Path(d).glob("*.npy")):
            a = np.load(f)
            if P.kind(a) == "keyed":
                E[f.stem] = P.prepare(a, on=("x" in f.stem[16:], "y" in f.stem[16:]))[1].astype(np.uint8)
    np.savez(sys.argv[2].replace(".npz", "-edges.npz"), **E)
    print(len(J), "pieces,", sum(v.shape[0] * v.shape[1] for v in J.values()), "pixels with surroundings")
