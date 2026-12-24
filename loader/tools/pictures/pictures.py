"""pictures.py: what surrounds every method of enlarging: cutting a sheet into what is drawn, colours for the transparent part, coverage, and the checks.

A job is a piece of a picture as the game draws it (R G B A, 8 bits) with its kind:
  keyed   alpha is 0 or 255; the pixels at 0 have no colour (the key was there)
  blend   alpha is coverage with steps between (window frames, buttons, letters); shadows are blend with black
  plain   no alpha
Everything is numpy; nothing is random."""
import hashlib
import numpy as np

PAD = 12                       # pixels of made-up surroundings around a piece: the reach of the networks


def pieces(rects, w, h):
    """rects: (x, y, w, h) -> {places on the target}.  Rectangles become one piece when they touch on the sheet and are drawn with the same shift, so touch on the screen as well: a building
    is drawn in columns of 17 pixels.  What only lies side by side on the sheet (ground tiles, parts of a window's frame) stays apart.  -> [((x0, y0, x1, y1), (goes on to the side, down))]:
    a part that is drawn beside itself (a frame's edge) goes on with itself"""
    out = [[[max(x, 0), max(y, 0), min(x + a, w), min(y + b, h)], {(u - x, v - y) for u, v in at}, (any((u + a, v) in at for u, v in at), any((u, v + b) in at for u, v in at))]
           for (x, y, a, b), at in rects.items()]
    again = True
    while again:
        again = False
        out.sort(key=lambda r: r[0])
        i = 0
        while i < len(out):
            j = i + 1
            while j < len(out):
                (a, s, _), (b, t, _) = out[i], out[j]
                if s & t and a[0] <= b[2] and b[0] <= a[2] and a[1] <= b[3] and b[1] <= a[3]:
                    out[i] = [[min(a[0], b[0]), min(a[1], b[1]), max(a[2], b[2]), max(a[3], b[3])], s | t, (False, False)]
                    del out[j]
                    again = True
                else:
                    j += 1
            i += 1
    return [(tuple(r), on) for r, _, on in out if r[2] > r[0] and r[3] > r[1]]


def kind(a):
    v = np.unique(a[..., 3])
    return "plain" if v[0] == 255 else "keyed" if set(v.tolist()) <= {0, 255} else "blend"


def name(a, k):
    return hashlib.sha1(a.tobytes() + str((a.shape, k)).encode()).hexdigest()[:16]


def spread(c, seen, turns=PAD + 2):
    """Colours for pixels that have none: ring by ring the mean of the neighbours that have one; what is left gets the mean of the piece.  So a filter or a network sees the wall go on
    behind its edge and brings no magenta, no black and no light rim into it."""
    c = c.astype(np.float32).copy()
    seen = seen.copy()
    if not seen.any():
        return np.zeros_like(c)
    mean = c[seen].mean(0)
    for _ in range(turns):
        if seen.all():
            break
        s, n = np.zeros_like(c), np.zeros(seen.shape, np.float32)
        p = np.pad(c * seen[..., None], ((1, 1), (1, 1), (0, 0)))
        q = np.pad(seen.astype(np.float32), 1)
        for dy in (0, 1, 2):
            for dx in (0, 1, 2):
                f = 1.0 if dx == 1 or dy == 1 else 0.7
                s += f * p[dy:dy + c.shape[0], dx:dx + c.shape[1]]
                n += f * q[dy:dy + c.shape[0], dx:dx + c.shape[1]]
        new = ~seen & (n > 0)
        c[new] = s[new] / n[new][:, None]
        seen |= new
    c[~seen] = mean
    return c


def prepare(a, pad=PAD, on=(False, False)):
    """(colours, coverage) with `pad` pixels around, both 0 .. 255 float.  Outside the piece both go on as at its edge: an outer edge of a wall that is met by another picture stays full.
    on: to the side, down: there the piece itself begins again"""
    b = a
    for ax, again in ((1, on[0]), (0, on[1])):
        b = np.pad(b, [(pad, pad) if i == ax else (0, 0) for i in range(3)], mode="wrap" if again else "edge")
    c, al = b[..., :3], b[..., 3]
    return spread(c, al > 0), al.astype(np.float32)


def prepare_rhomb(a, w=34, h=21, pad=PAD):
    """prepare() for a ground tile of 34 x 21: around it lie the same tile again as its neighbours on the map would (17 to the side, half a tile up or down), not its edge drawn out"""
    H, W = a.shape[0] + 2 * pad, a.shape[1] + 2 * pad
    c, seen = np.zeros((H, W, 3), np.uint8), np.zeros((H, W), bool)
    ys, xs = np.nonzero(a[..., 3])
    for row in range(-3, 4):                                 # the game's own order: rows 11 (10 and a half) apart, every other one shifted
        for col in range(-2, 3):
            y, x = ys + pad + row * 21 // 2 + (row & 1) * 0, xs + pad + col * w + (row & 1) * w // 2
            ok = (y >= 0) & (y < H) & (x >= 0) & (x < W)
            new = ok.copy()
            new[ok] = ~seen[y[ok], x[ok]]
            c[y[new], x[new]] = a[ys[new], xs[new], :3]
            seen[y[new], x[new]] = True
    ok = (slice(pad, pad + a.shape[0]), slice(pad, pad + a.shape[1]))
    m = a[..., 3] > 0
    c[ok][m] = a[..., :3][m]
    return spread(c, seen), np.pad(a[..., 3], pad, mode="edge").astype(np.float32)


# ---- plain arithmetic, all on the last two axes [h, w] or [h, w, c] ----
def shrink(x, k):
    h, w = x.shape[0] // k, x.shape[1] // k
    return x[:h * k, :w * k].reshape(h, k, w, k, *x.shape[2:]).mean((1, 3))


def _weights(n, k, f, r):
    at = (np.arange(n * k) + 0.5) / k - 0.5
    first = np.floor(at).astype(int)
    i = first[:, None] + np.arange(1 - r, r + 1)
    w = f(at[:, None] - i)
    return np.clip(i, 0, n - 1), (w / w.sum(1, keepdims=True)).astype(np.float32)


def _kernel(name):
    def cubic(x, a=-0.5):
        x = abs(x)
        return np.where(x < 1, (a + 2) * x**3 - (a + 3) * x**2 + 1, np.where(x < 2, a * (x**3 - 5 * x**2 + 8 * x - 4), 0))
    return {"cubic": (cubic, 2), "linear": (lambda x: np.maximum(1 - abs(x), 0), 1), "lanczos": (lambda x: np.where(abs(x) < 3, np.sinc(x) * np.sinc(x / 3), 0), 3)}[name]


def grow(x, k, by="cubic"):
    f, r = _kernel(by)
    i, w = _weights(x.shape[0], k, f, r)
    y = np.einsum("ij,ij...->i...", w, x[i].astype(np.float32))
    i, w = _weights(x.shape[1], k, f, r)
    y = np.moveaxis(y, 1, 0)
    return np.moveaxis(np.einsum("ij,ij...->i...", w, y[i]), 0, 1)


def blur(x, sigma):
    r = int(np.ceil(sigma * 3))
    g = np.exp(-np.arange(-r, r + 1)**2 / (2 * sigma * sigma)).astype(np.float32)
    g /= g.sum()
    for ax in (0, 1):
        y = np.pad(x, [(r, r) if i == ax else (0, 0) for i in range(x.ndim)], mode="edge")
        y = np.moveaxis(y, ax, 0)
        x = np.moveaxis(sum(g[j] * y[j:j + x.shape[ax]] for j in range(2 * r + 1)), 0, ax)
    return x


def coverage(al, k, sigma=0.75, hard=False):
    """Coverage k times as large.  Every step gives 1 - f(a) for 1 - a: two pictures that meet (ground tiles, a gate in three pieces) still share each large pixel, none is left open or
    drawn twice.  sigma: in pixels of the game, how far a staircase is smoothed; then steep, so that the edge is one large pixel wide.  hard: 0 or 255"""
    a = al / 255.0
    if not ((a > 0) & (a < 1)).any():
        x = blur(grow(a, k, "linear"), sigma * k)
        x = np.clip((x - 0.5) * (2.2 * sigma * k) + 0.5, 0, 1)
        # what a pixel says stays true: a full pixel deep inside or a thin line of single pixels must not vanish
        for _ in range(2):
            x = np.clip(x + grow(np.clip(a - shrink(x, k), -1, 1) * 0.8, k, "linear"), 0, 1)
    else:
        x = np.clip(grow(a, k), 0, 1)
    return np.where(x >= 0.5, 255.0, 0.0) if hard else x * 255


def settle(large, small, k, sigma=1.5):
    """Takes the drift of colour out: what the method has changed over several pixels goes back, what it has changed from pixel to pixel (dither) stays changed"""
    return large + grow(blur(small - shrink(large, k), sigma), k, "linear")


def finish(colour, small, al, k, pad=PAD, hard=False, sigma=0.75, back=True, cover=None):
    """colour: (h + 2 pad) k x (w + 2 pad) k x 3 from any method, small, al: of prepare().  -> R G B A, h k x w k"""
    # cover: coverage from a network (edges.py) in the place of coverage()
    if back:
        colour = settle(colour, small, k)
    a = cover if cover is not None else coverage(al, k, sigma, hard) if al.min() < 255 else np.full(colour.shape[:2], 255, np.float32)
    x = np.dstack([colour, a])[pad * k:-pad * k, pad * k:-pad * k]
    return np.clip(x + 0.5, 0, 255).astype(np.uint8)


# ---- checks: small is the game's piece (h x w x 4), large what a method made of it ----
def check(small, large, k):
    s, l = small.astype(np.float32), large.astype(np.float32)
    m = s[..., 3] > 0
    r = {}
    pre = shrink(l[..., :3] * l[..., 3:] / 255, k)
    cov = shrink(l[..., 3], k) / 255
    back = pre / np.maximum(cov, 1e-3)[..., None]
    inner = m & (cov > 0.9)
    d = (back - s[..., :3])[inner]
    r["colour"] = float(np.abs(d.mean(0)).max()) if inner.any() else 0.0                 # drift of the mean, worst channel, of 255
    b1, b2 = blur(np.where(inner[..., None], back - s[..., :3], 0), 2), blur(inner.astype(np.float32), 2)
    r["patch"] = float(np.percentile(np.abs(b1 / np.maximum(b2, 0.2)[..., None])[inner], 99)) if inner.any() else 0.0      # the same around each pixel (2 px): 99 of 100 stay below
    r["pixel"] = float(np.sqrt((d**2).mean())) if inner.any() else 0.0                       # per pixel: dither taken out counts here, it is not an error by itself
    r["outline"] = float((np.abs(cov - s[..., 3] / 255) > 0.5).mean() * 100)                 # % of pixels whose coverage tipped over
    r["area"] = float((cov.sum() - (s[..., 3] / 255).sum()) / max((s[..., 3] / 255).sum(), 1) * 100)      # % of area gained
    return r
