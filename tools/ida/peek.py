#!/usr/bin/env python3
"""peek.py — typed values at a VA of the retail exe (the user's own copy, read at run time).

  python3 tools/ida/peek.py VA [VA..] [-t f32|f64|u32|i32|u16|u8|str] [-n N] [--exe PATH]

Constants in .rdata / initial .data the IDA export only names (dbl_52C080, flt_52DD58, …).
Default binary: $OPENMARE_GAME/Patrician3.exe (default game dir /mnt/ephemeral/gog/Patrician 3); --exe for
ddraw_Dll.dll etc. (VAs at the binary's own ImageBase).
"""
import argparse, os, struct, sys

FMT = {"f32": ("<f", 4), "f64": ("<d", 8), "u32": ("<I", 4), "i32": ("<i", 4), "u16": ("<H", 2), "u8": ("<B", 1)}


def sections(img):
    pe = struct.unpack_from("<I", img, 0x3c)[0]
    nsec = struct.unpack_from("<H", img, pe + 6)[0]
    opt = struct.unpack_from("<H", img, pe + 20)[0]
    base = struct.unpack_from("<I", img, pe + 24 + 28)[0]
    out = []
    for i in range(nsec):
        o = pe + 24 + opt + 40 * i
        name = img[o:o + 8].rstrip(b"\0").decode()
        vsize, va, rsize, roff = struct.unpack_from("<IIII", img, o + 8)
        out.append((name, base + va, vsize, roff, rsize))
    return out


def read(img, secs, va, n):
    for name, sva, vsize, roff, rsize in secs:
        if sva <= va < sva + max(vsize, rsize):
            off = va - sva
            b = img[roff + off:roff + min(off + n, rsize)] if off < rsize else b""
            return b + b"\0" * (n - len(b)), name      # past the raw data: zero-filled (.bss)
    raise SystemExit(f"{va:#x}: not in any section")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("va", nargs="+")
    ap.add_argument("-t", "--type", default="u32", choices=list(FMT) + ["str"])
    ap.add_argument("-n", type=int, default=1, help="values per VA")
    ap.add_argument("--exe", default=os.path.join(os.environ.get("OPENMARE_GAME", "/mnt/ephemeral/gog/Patrician 3"), "Patrician3.exe"))
    a = ap.parse_args()
    img = open(a.exe, "rb").read()
    secs = sections(img)
    for v in a.va:
        va = int(v, 16)
        if a.type == "str":
            b, sec = read(img, secs, va, 256)
            print(f"{va:08x} {sec:6s} {b.split(b'\0')[0]!r}")
            continue
        f, sz = FMT[a.type]
        b, sec = read(img, secs, va, sz * a.n)
        vals = [struct.unpack_from(f, b, sz * i)[0] for i in range(a.n)]
        shown = " ".join(repr(x) if a.type.startswith("f") else f"{x:#x}" for x in vals)
        print(f"{va:08x} {sec:6s} {shown}")


if __name__ == "__main__":
    sys.exit(main())
