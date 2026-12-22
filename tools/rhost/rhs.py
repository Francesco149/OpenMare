"""rhs.py — read rhost state dumps (.rhs, "RHS2") and diff them (from openrecet via OpenSummoners).

Layout (little-endian): "RHS2" frame x87cw nranges, nranges×(lo,hi), the bytes of
each range in order, a 128 KB bitmap (1 bit per 4 KB page: value points into a
non-deterministic committed mapping at dump time), nvol, nvol×volatile address.
"""
import bisect
import struct
import sys
from array import array
from collections import Counter



class Dump:
    def __init__(self, path):
        b = open(path, "rb").read()
        magic, self.frame, self.cw, n = struct.unpack_from("<4I", b, 0)
        if magic != 0x32534852:
            raise ValueError(f"{path}: not an RHS2 dump")
        off = 16
        self.ranges = [struct.unpack_from("<2I", b, off + 8 * i) for i in range(n)]
        off += 8 * n
        self.words = {}
        for lo, hi in self.ranges:
            a = array("I")
            a.frombytes(b[off:off + (hi - lo)])
            self.words[lo] = a
            off += hi - lo
        self.ext = b[off:off + (1 << 17)]
        off += 1 << 17
        (nv,) = struct.unpack_from("<I", b, off)
        self.vol = set(struct.unpack_from(f"<{nv}I", b, off + 4))
        off += 4 + 4 * nv
        self.handles = set()
        if off + 4 <= len(b):   # trailer: the USER / GDI handle values the run received
            (nh,) = struct.unpack_from("<I", b, off)
            self.handles = set(struct.unpack_from(f"<{nh}I", b, off + 4))

    def is_ext(self, v):
        return v >= 0x10000 and (self.ext[v >> 15] >> ((v >> 12) & 7)) & 1

    def word(self, va):
        if not hasattr(self, "los"):
            self.los = sorted(self.ranges)
        i = bisect.bisect_right(self.los, (va, 1 << 32)) - 1
        return self.words[self.los[i][0]][(va - self.los[i][0]) >> 2] if i >= 0 and va < self.los[i][1] else 0

    def is_string(self, va):
        """does a std::string with a buffer start here?  (Its characters are followed by a 0; an empty one could be anything)"""
        p, n, cap = (self.word(va + 4 * k) for k in (1, 2, 3))
        if not (p or n or cap):
            return self.word(va - 4) in (0x1f, 0x3f)      # {?, 0, 0, 0} right behind a string: an empty one
        return 0x20000000 <= p < 0x58000000 and n <= cap < 0x1000000 and not self.word((p + n) & ~3) >> 8 * ((p + n) & 3) & 0xff

    def is_view_z(self, va):
        """the third word of a view's position (+0x1c), and a scroll button's copy of it (+0xf4, 0x46cd60): the engine moves positions as
        12 bytes, and callers that set x and y only leave what was on their stack in it (retail's: a return address)"""
        return 0x66c000 <= self.word(va - 0x1c) < 0x6b0000 or self.word(va - 0xf4) == 0x66e950

    @staticmethod
    def region(va):
        if 0x400000 <= va < 0x6f9000:
            return "exe"     # Patrician3.exe .data/.bss
        if 0x05000000 <= va < 0x050a8000:
            return "sgl"     # ddraw_Dll.dll
        if 0x05100000 <= va < 0x05400000:
            return "dll"     # Archiver / AIM / VTO / ijl11 / SchnellTransfer (rh_load.c slots)
        return "arena"


RESIDUE = ("volatile-addr", "handle", "stack-ptr", "string-byte", "view-z", "code")     # says nothing about what the code did


# the writable sections ASSEG of the SGL and of AIM: code there holds rhost's jumps, the operands that retail patches stay as they are in the file, and the
# loop counters and prepared colours between the code (and at 0x5063df0) are retail's alone (docs/findings/sgl-asseg.md).  The arguments are compared.
PATCHED_CODE = ((0x0508D1E0, 0x0508D58C), (0x050910D8, 0x050910E8), (0x05091114, 0x05099104), (0x05063DF0, 0x05063E20),
                (0x0515D01C, 0x0515D5A0), (0x0515D5D8, 0x0515DEC6))


def classify(da, db, va, a, b):
    if any(lo <= va < hi for lo, hi in PATCHED_CODE):
        return "code"
    if va in da.vol:
        return "volatile-addr"
    if 0x58800000 <= a < 0x59000000 and 0x58800000 <= b < 0x59000000:
        return "stack-ptr"      # an address in retail's main stack: moves with the size of the frames below it
    if (a ^ b) < 0x100 and a < 0x50000000 and da.is_string(va) and db.is_string(va):
        return "string-byte"    # MSVC6's std::string {allocator (1 byte, never set), pointer, length, capacity}: a stack leftover
    if va == 0x6DD528 and (a ^ b) < 0x10000:
        return "string-byte"    # the same in the ini cache's std::map (comparer and allocator, two bytes 0x4bde30 copies from a local nobody sets)
    if (is_det(a) or is_det(b)) and da.is_view_z(va) and db.is_view_z(va):      # an address is no depth
        return "view-z"
    if a in da.handles and b in db.handles:
        return "handle"         # session-numbered HWND / HMENU / HDC / GDI object: masked by address
    ea, eb = da.is_ext(a), db.is_ext(b)
    if ea and eb:
        return "ext-ptr(both)"
    if ea or eb:
        return "ext-ptr(one)"
    if is_det(a) or is_det(b):
        return "det-ptr"
    if (a | b) & 3 == 0 and a >= 0x10000 and b >= 0x10000 and (a ^ b) < 0x1000000:
        return "ext-ptr(stale)"   # aligned pointers into memory unmapped at dump time (e.g. old D3D lock ptr)
    return "value"


def is_det(v):
    # host image (incl. retail's modules inside its hole), heap arena + fixed stack, call stubs + fixed host
    # objects, the file-view window (rh_handles.c), the host heap (rh_hostalloc.c) — addresses that are a pure
    # function of the run
    return (0x200000 <= v < 0x7200000) or (0x20000000 <= v < 0x59000000) or \
        (0x5e000000 <= v < 0x5e400000) or (0x5f000000 <= v < 0x5f0a0000) or (0x80000000 <= v < 0xe8000000)


def diff(pa, pb, show=40, out=sys.stdout):
    da, db = Dump(pa), Dump(pb)
    if da.ranges != db.ranges:
        print(f"range layout differs: {len(da.ranges)} vs {len(db.ranges)} ranges", file=out)
        sa, sb = set(da.ranges), set(db.ranges)
        for r in sorted(sa ^ sb)[:20]:
            print(f"  {'A' if r in sa else 'B'} only {r[0]:08x}..{r[1]:08x}", file=out)
    rows = []
    for lo, hi in da.ranges:
        if lo not in db.words or db.words[lo] is None:
            continue
        A, B = da.words[lo], db.words[lo]
        n = min(len(A), len(B))
        if A[:n] == B[:n]:
            continue
        for i in range(n):
            if A[i] != B[i]:
                va = lo + 4 * i
                rows.append((va, A[i], B[i], classify(da, db, va, A[i], B[i])))
    c = Counter(r[3] for r in rows)
    print(f"frames {da.frame}/{db.frame}  differing dwords: {len(rows)}  " + "  ".join(f"{k}={v}" for k, v in c.most_common()), file=out)
    real = [r for r in rows if r[3] in ("value", "det-ptr", "ext-ptr(one)", "ext-ptr(stale)")]
    for va, a, b, k in real[:show]:
        fa = struct.unpack("<f", struct.pack("<I", a))[0]
        fb = struct.unpack("<f", struct.pack("<I", b))[0]
        print(f"  {va:08x} {Dump.region(va):5s} {a:08x} {b:08x}  {k:13s} f={fa:.6g}/{fb:.6g}", file=out)
    if len(real) > show:
        print(f"  ... {len(real) - show} more", file=out)
    return rows


if __name__ == "__main__":
    diff(sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 40)
