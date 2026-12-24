"""town.py: recorded frames with enlarged pictures.
    python3 town.py collect DIR STREAM..                 the pieces the frames draw, as DIR/ID.npy (then: methods.py jobs, nets.py)
    python3 town.py draw STREAM K METHOD OUT.png         the frame K times as large
Which pieces are treated how, by what is drawn (KIND of the call, target):
  into the town's ground buffer   hard coverage: the tiles are rhombs that meet; soft edges would let the black below shine through
  letters                         left to display/mirror_font.c; here a cubic curve
  the light map, fills, lines     nothing to enlarge"""
import sys
from pathlib import Path
import numpy as np
import methods as M, pictures as P
from scene import Scene, E_SMOOTH

LETTERS = {(1770, 16), (3068, 24)}


def parts(s):
    h, w = s.image.shape[:2]
    for (x0, y0, x1, y1), on in P.pieces(s.rects, w, h):
        a = s.image[y0:y1, x0:x1].copy()
        if s.keyed or P.kind(a) == "keyed":
            a[a[..., 3] == 0] = 0
        yield x0, y0, a, on


def whole(c):
    return np.dstack([c, np.full(c.shape[:2], 255, np.uint8)])


def wanted(s):
    return s.entry < E_SMOOTH and s.image.shape[1::-1] not in LETTERS


def collect(out, streams):
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    n = px = 0
    for f in streams:
        scene = Scene(f)

        def ground(c):
            np.save(out / (P.name(whole(c), "plain") + ".npy"), whole(c))
            return c
        scene.draw(1, None, ground)
        for s in scene.sources.values():
            if wanted(s):
                for _, _, a, on in parts(s):
                    p = out / (P.name(a, P.kind(a)) + M.tag(on) + ".npy")
                    if not p.exists():
                        np.save(p, a)
                        n, px = n + 1, px + a.shape[0] * a.shape[1]
    print(n, "pieces,", px, "pixels")


def enlarger(scene, k, method, rhomb=False, **more):
    ground = {o.dst for st in scene.steps if st[0] == "op" for o in [st[1]] if o.dst != max(scene.truth, key=lambda i: scene.truth[i].size)}
    tiles = {st[2].id for st in scene.steps if st[0] == "op" and st[2] is not None and st[1].dst in ground}

    def f(s):
        if s.entry >= E_SMOOTH:
            return None
        big = s.image.repeat(k, 0).repeat(k, 1)
        for x, y, a, on in parts(s):
            r = M.run(method if wanted(s) else "cubic", a, k, hard=s.id in tiles, rhomb=rhomb and s.id in tiles and a.shape[:2] == (21, 34), on=on, **more)
            if r is None:
                print("no result for", a.shape)
                continue
            big[y * k:(y + a.shape[0]) * k, x * k:(x + a.shape[1]) * k] = r
        return big
    return f


def draw(stream, k, method, one=True, **more):
    """one: the ground as one picture; else tile by tile (rhomb=True: each with copies of itself around it)"""
    s = Scene(stream)
    T = s.draw(k, None if method == "repeat" else enlarger(s, k, method, **more), (lambda c: M.run(method, whole(c), k)[..., :3]) if one and method != "repeat" else None)
    return s.screen(T)[0]


if __name__ == "__main__":
    if sys.argv[1] == "collect":
        collect(sys.argv[2], sys.argv[3:])
    else:
        from PIL import Image
        Image.fromarray(draw(sys.argv[2], int(sys.argv[3]), sys.argv[4])).save(sys.argv[5])
