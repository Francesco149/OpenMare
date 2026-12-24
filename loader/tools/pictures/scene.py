"""scene.py: a recorded frame of the game (record.sh) drawn again at N times the size, each picture enlarged by a method of choice.  What the player would see, before anything of it
is in the renderer.   The formulas are those of display/mirror.hlsl; at N = 1 the result is the game's own picture, bit for bit (`python3 scene.py STREAM` checks it).

What differs from the loader at N > 1, and is proposed for it (docs/findings/larger-pictures.md):
  a keyed picture has coverage at its edge instead of the key (hard: 0 or 255, soft: between), so KEY becomes a blend;
  the stretched light map is sampled at the place of the large pixel, not repeated."""
import struct, sys, hashlib
from collections import namedtuple
import numpy as np

KEY, BLEND, COPY, ADD, ADD_COLOUR, MUL, MUL_COLOUR, MUL2, FILL, FILL_ADD, FILL_MUL = range(11)
KINDS = [KEY, BLEND, BLEND, BLEND, KEY, BLEND, BLEND, BLEND, ADD_COLOUR, ADD, ADD_COLOUR, ADD, COPY, COPY, MUL_COLOUR, MUL, MUL2, MUL_COLOUR, MUL, BLEND, BLEND]
E_PAL_MASK, E_STRETCH, E_SMOOTH, E_FILL, E_LINE = 19, 21, 40, 43, 44
Op = namedtuple("Op", "entry src dst mask palette sx sy sw sh dx dy w h clip cx cy cw ch colour key mode last_column last_row odd caller")
T_FRAME, T_PIXELS, T_PALETTE, T_OP, T_UPLOAD, T_PICTURE, T_SHIFT, T_SHOW = range(1, 9)


def blocks(path):
    d = memoryview(open(path, "rb").read())
    at = 0
    while at < len(d):
        t, n = struct.unpack_from("<II", d, at)
        yield t, d[at + 8:at + 8 + n]
        at += 8 + n


def rgba(u32):
    """u32 0xAARRGGBB -> .., 4 as R G B A"""
    return np.ascontiguousarray(u32).view(np.uint8).reshape(*u32.shape, 4)[..., [2, 1, 0, 3]]


class Source:
    """a picture as one call reads it.  image: h x w x 4, alpha = what the kind of the call makes of it; id: the same for the same content"""
    def __init__(self, image, keyed, indexed, entry, caller):
        self.image, self.keyed, self.indexed, self.entry, self.caller = image, keyed, indexed, entry, caller
        self.id = hashlib.sha1(image.tobytes() + str(image.shape).encode()).hexdigest()[:16]
        self.rects = {}                                      # sx, sy, w, h -> {(dx, dy)}: where it is drawn


class Scene:
    def __init__(self, path):
        self.steps, self.sources, self.truth, self.size = [], {}, {}, {}
        pix, pal, made = {}, {}, {}
        targets = set()
        for t, b in blocks(path):
            if t in (T_PIXELS, T_PICTURE):
                i, w, h, bpp = struct.unpack_from("<4I", b)
                a = np.frombuffer(b, np.uint8 if bpp == 1 else np.uint32, w * h, 16).reshape(h, w)
                if t == T_PICTURE:
                    self.truth[i] = a
                else:
                    pix[i] = (a, len(self.steps))
                    self.steps.append(("pixels", i, a))
            elif t == T_PALETTE:
                pal[struct.unpack_from("<I", b)[0]] = (np.frombuffer(b, np.uint32, 256, 4), len(self.steps))
            elif t == T_UPLOAD:
                i, x, y, w, h = struct.unpack_from("<I4i", b)
                self.steps.append(("upload", i, x, y, np.frombuffer(b, np.uint32, w * h, 20).reshape(h, w)))
            elif t == T_OP:
                o = Op(*struct.unpack("<5I8i5i3I2iII", b))
                targets.add(o.dst)
                s = None
                if o.entry < E_FILL and o.src not in targets:
                    a, v = pix[o.src]
                    kind = COPY if o.entry >= E_SMOOTH else KINDS[o.entry - E_STRETCH if o.entry >= E_STRETCH else o.entry]
                    k = (o.src, v, o.palette, pal[o.palette][1] if o.palette else 0, kind == KEY, o.key, o.mask)
                    s = made.get(k)
                    if s is None:
                        c = pal[o.palette][0][a] if o.palette else a
                        m = rgba(c).copy()
                        if kind == KEY:
                            m[..., 3] = np.where(c == o.key, 0, 255)
                        if o.entry in (E_PAL_MASK, E_PAL_MASK + 1):
                            m[..., 3] = pix[o.mask][0]
                        elif kind not in (KEY, BLEND):
                            m[..., 3] = 255                  # nobody looks at it: half of these pictures have 0 there
                        s = made[k] = Source(m, kind == KEY, bool(o.palette), o.entry, o.caller)
                        s = made[k] = self.sources.setdefault(s.id, s)
                    r = (o.sx, o.sy, o.sw, o.sh)
                    s.rects.setdefault(r, set()).add((o.dx, o.dy))
                self.steps.append(("op", o, s))
        self.targets = targets

    def draw(self, n=1, enlarge=None, ground=None):
        """enlarge(source) -> the picture n times as large (h n x w n x 4), or None: repeated.  Returns {target: h n x w n x 4}
        ground(picture h x w x 3) -> the same n times as large: the town's ground is then put together at the game's size and enlarged as one picture before the light falls on it"""
        T = {}
        small, buffer = {}, next((st[1].dst for st in self.steps if st[0] == "op" and st[1].entry == E_SMOOTH + 2), None) if ground else None
        large = {}
        self.lit = False

        def big(s):
            if s.id not in large:
                e = enlarge(s) if enlarge and n > 1 else None
                large[s.id] = s.image.repeat(n, 0).repeat(n, 1) if e is None else e
            return large[s.id]
        for step in self.steps:
            if step[0] == "pixels":
                if step[1] in self.targets and step[2].dtype == np.uint32:
                    T[step[1]] = rgba(step[2]).repeat(n, 0).repeat(n, 1).copy()
                    if step[1] == buffer:
                        small[buffer] = rgba(step[2]).copy()
            elif step[0] == "upload":
                _, i, x, y, a = step
                T[i][y * n:(y + a.shape[0]) * n, x * n:(x + a.shape[1]) * n] = rgba(a).repeat(n, 0).repeat(n, 1)
            elif step[1].dst == buffer and small:
                if step[1].entry == E_SMOOTH + 2:
                    if not self.lit:
                        T[buffer][..., :3] = ground(small[buffer][..., :3])
                        self.lit = True
                    self.call(T, n, big, *step[1:])
                else:
                    self.call(small, 1, lambda s: s.image, *step[1:])
            else:
                self.call(T, n, big, *step[1:])
        self.large = large
        return T

    def call(self, T, n, big, o, s):
        d = T[o.dst]
        H, W = d.shape[0] // n, d.shape[1] // n
        c = np.array([o.colour >> 16 & 255, o.colour >> 8 & 255, o.colour & 255, o.colour >> 24], np.uint32)
        x0, y0, x1, y1 = o.dx, o.dy, o.dx + o.w, o.dy + o.h
        if o.entry == E_LINE:
            return self.line(d, n, o, c)
        if o.clip:
            x0, y0, x1, y1 = max(x0, o.cx), max(y0, o.cy), min(x1, o.cx + o.cw), min(y1, o.cy + o.ch)
        x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, W), min(y1, H)
        if x0 >= x1 or y0 >= y1:
            return
        view = d[y0 * n:y1 * n, x0 * n:x1 * n]
        e = view.astype(np.uint32)
        if o.entry == E_FILL:
            if o.mode == 2:
                r = e * c >> 8
            elif o.mode == 3:
                r = e + np.array([c[0], c[1], c[2], 255], np.uint32)
            elif c[3] == 255:
                r = np.broadcast_to(c, e.shape)
            else:
                plus = c * c[3] >> 8
                plus[3] = 255
                r = (e * (255 - c[3]) >> 8) + plus
            view[:] = np.minimum(r, 255)
            return
        stretch, smooth = o.entry >= E_STRETCH, o.entry >= E_SMOOTH
        kind = [COPY, MUL, MUL2][o.entry - E_SMOOTH] if smooth else KINDS[o.entry - E_STRETCH if stretch else o.entry]
        src = T[o.src] if s is None else big(s)
        if smooth and n > 1:                                  # bilinear at the place of the large pixel, between the centres of the small ones
            a = (T[o.src][::n, ::n] if s is None else s.image).astype(np.float32)
            def place(first, count, from_, size, to, last):
                p = (np.arange(first * n, (first + count) * n) + 0.5) / n * size / to + from_      # the SGL's own pixel is the upper left of the four: no half taken off
                q = np.clip(np.floor(p).astype(int), 0, last)
                return q, np.minimum(q + 1, last), np.clip(p - q, 0, 1).astype(np.float32)
            xa, xb, fx = place(x0 - o.dx, x1 - x0, o.sx, o.sw, o.w, o.last_column)
            ya, yb, fy = place(y0 - o.dy, y1 - y0, o.sy, o.sh, o.h, o.last_row)
            fx, fy = fx[None, :, None], fy[:, None, None]
            t = a[ya][:, xa] * (1 - fx) + a[ya][:, xb] * fx
            u = a[yb][:, xa] * (1 - fx) + a[yb][:, xb] * fx
            v = (t * (1 - fy) + u * fy + 0.5).astype(np.uint32)
        elif smooth:
            v = self.smooth(src.astype(np.int64), o, x0, y0, x1, y1)
        elif stretch:
            sx, sy = (o.sw << 16) // o.w, (o.sh << 16) // o.h
            if n == 1:
                xs = ((np.arange(x0 - o.dx, x1 - o.dx, dtype=np.int64) * sx + (o.sx << 16) + (sx >> 1)) >> 16)
                ys = ((np.arange(y0 - o.dy, y1 - o.dy, dtype=np.int64) * sy + (o.sy << 16) + (sy >> 1)) >> 16)
            else:
                xs = np.floor((np.arange((x0 - o.dx) * n, (x1 - o.dx) * n) + 0.5) * o.sw / o.w + o.sx * n).astype(int)
                ys = np.floor((np.arange((y0 - o.dy) * n, (y1 - o.dy) * n) + 0.5) * o.sh / o.h + o.sy * n).astype(int)
            v = src[np.clip(ys, 0, src.shape[0] - 1)][:, np.clip(xs, 0, src.shape[1] - 1)].astype(np.uint32)
        else:
            ax, ay = (o.sx + x0 - o.dx) * n, (o.sy + y0 - o.dy) * n
            v = src[ay:ay + (y1 - y0) * n, ax:ax + (x1 - x0) * n].astype(np.uint32)
        if v.shape != e.shape:                                # a rectangle that reaches over the picture's end
            e = e[:v.shape[0], :v.shape[1]]
            view = view[:v.shape[0], :v.shape[1]]
        if kind == KEY:
            a = v[..., 3:]
            r = np.where(a == 255, v, (v * a + e * (255 - a) + 127) // 255)
            if n == 1 or s is None:
                r = np.where(a > 0, v, e)
            r[..., 3] = 255 if n > 1 else np.where(a[..., 0] > 0, (s.image[ay:ay + y1 - y0, ax:ax + x1 - x0, 3] if not stretch and s is not None else 255), e[..., 3])
        elif kind == BLEND:
            v = v * c >> 8
            a = v[..., 3:]
            r = (v * a + e * (256 - a) & 0xffff) >> 8
        elif kind == COPY:
            r = v
        elif kind in (ADD, ADD_COLOUR):
            r = e + (v * c >> 8 if kind == ADD_COLOUR else v)
        elif kind == MUL:
            r = (v * e & 0xffff) >> 8
        elif kind == MUL_COLOUR:
            r = (v * c >> 8) * e >> 8
        else:
            r = (v * e & 0xffff) >> 7
        view[:] = np.minimum(r, 255)

    @staticmethod
    def smooth(a, o, x0, y0, x1, y1):
        step = [((o.sw << 16) // o.w) >> 1, ((o.sh << 16) // o.h) >> 1]
        at = [(((o.sx << 16) + (((o.sw << 16) // o.w) >> 1)) >> 1) + step[0] * (x0 - o.dx), (((o.sy << 16) + (((o.sh << 16) // o.h) >> 1)) >> 1) + step[1] * (y0 - o.dy)]
        px, py = at[0] + np.arange(x1 - x0) * step[0], at[1] + np.arange(y1 - y0) * step[1]
        fx, fy, px, py = (px & 0x7fff)[None, :, None], (py & 0x7fff)[:, None, None], px >> 15, py >> 15
        qx, qy = np.where(px == o.last_column, px, px + 1), np.where(py < o.last_row, py + 1, py)
        A, B, C, D = (a[y][:, x] << 7 for y, x in ((py, px), (py, qx), (qy, px), (qy, qx)))
        left, right = ((C - A) * fy >> 16) + (A >> 1), ((D - B) * fy >> 16) + (B >> 1)
        return ((((right - left) * fx >> 16) + (left >> 1) >> 5) & 0xffff).astype(np.uint32)

    @staticmethod
    def line(d, n, o, c):
        x0, y0, x1, y1 = o.sx, o.sy, o.sw, o.sh
        if x0 > x1:
            x0, y0, x1, y1 = x1, y1, x0, y0
        L = max(x1 - x0, abs(y1 - y0))
        m = min(x1 - x0, abs(y1 - y0))
        for i in range(L + 1):
            side = i if m == L else ((m << 32) // L * i + (0x80000000 if o.clip else 0)) >> 32
            x, y = (x0 + side, y0 + i * (1 if y1 >= y0 else -1)) if abs(y1 - y0) > x1 - x0 else (x0 + i, y0 + side * (1 if y1 >= y0 else -1))
            if o.clip and not (o.cx <= x < o.cx + o.cw and o.cy <= y < o.cy + o.ch) or not (0 <= x < d.shape[1] // n and 0 <= y < d.shape[0] // n):
                continue
            v = d[y * n:y * n + n, x * n:x * n + n]
            v[:] = c if c[3] == 255 else np.minimum((v.astype(np.uint32) * (255 - c[3]) >> 8) + (c * c[3] >> 8), 255)

    def screen(self, T):
        """the target with the whole picture: the one of the secondary surface, the largest"""
        i = max((k for k in T if k in self.truth), key=lambda k: self.truth[k].size)
        return T[i][..., :3], i


if __name__ == "__main__":
    from PIL import Image
    for p in sys.argv[1:]:
        s = Scene(p)
        T = s.draw()
        for i, want in s.truth.items():
            off = (T[i][..., :3] != rgba(want)[..., :3]).any(-1)
            ys, xs = np.nonzero(off)
            print(p.split("/")[-1], hex(i), want.shape[::-1], "differ:", int(off.sum()), (xs.min(), ys.min(), xs.max(), ys.max()) if len(xs) else "")
        px = sum(v.image.shape[0] * v.image.shape[1] for v in s.sources.values())
        used = sum(sum(r[2] * r[3] for r in v.rects) for v in s.sources.values())
        print("  pictures", len(s.sources), "of", px, "pixels; 8 bits:", sum(v.indexed for v in s.sources.values()), "; rectangles", sum(len(v.rects) for v in s.sources.values()), "of", used, "pixels")
        a, i = s.screen(T)
        Image.fromarray(a).save("/tmp/scene_%s.png" % p.split("/")[-1].split(".")[0])
