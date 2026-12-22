#!/usr/bin/env python3
"""Every C++ catch block and __except / __finally of the exe and the game DLLs, from the compiler's tables (docs/findings/exceptions.md).
    eh_tables.py [--module p3] [--all]      --all: also functions that only have destructors to run
C++: FuncInfo (magic 0x19930520) named by a handler `mov eax, FuncInfo; jmp ___CxxFrameHandler`, the handler pushed by the function's prologue.
SEH: `push scopetable; push __except_handler3` in the prologue."""
import argparse, bisect, os, re, struct, sys

GAME = os.environ.get("OPENMARE_GAME", "/mnt/ephemeral/gog/Patrician 3")
IDA = os.environ.get("OPENMARE_IDA_LOCAL", "/mnt/ephemeral/openmare/decompiled-ida")
MODS = {"p3": ("Patrician3.exe", 0x400000), "sgl": ("ddraw_Dll.dll", 0x5000000), "archiver": ("archiver.dll", 0x5100000), "aim": ("AIM.dll", 0x5140000),
        "vto": ("VTO.dll", 0x5180000), "schnell": ("SchnellTransfer.dll", 0x5200000)}


class Pe:
    def __init__(self, key):
        fn = MODS[key][0]
        p = next((os.path.join(GAME, x) for x in os.listdir(GAME) if x.lower() == fn.lower()))
        d = self.d = open(p, "rb").read()
        nt = struct.unpack_from("<I", d, 0x3c)[0]
        n, opt = struct.unpack_from("<H", d, nt + 6)[0], struct.unpack_from("<H", d, nt + 20)[0]
        self.base = struct.unpack_from("<I", d, nt + 24 + 28)[0]
        self.delta = MODS[key][1] - self.base
        self.sec = []
        for i in range(n):
            vs, va, rs, ro = struct.unpack_from("<4I", d, nt + 24 + opt + 40 * i + 8)
            self.sec.append((self.base + va, min(vs, rs) if vs else rs, ro, struct.unpack_from("<I", d, nt + 24 + opt + 40 * i + 36)[0] & 0x20))

    def off(self, va):
        return next((va - v + o for v, s, o, c in self.sec if v <= va < v + s), None)

    def u32(self, va, n):
        o = self.off(va)
        return struct.unpack_from("<%dI" % n, self.d, o) if o is not None else None

    def code(self, va):
        return any(c and v <= va < v + s for v, s, o, c in self.sec)

    def find(self, pat, code=None):
        for v, s, o, c in self.sec:
            if code is None or bool(c) == code:
                for m in re.finditer(pat, self.d[o:o + s], re.S):
                    yield v + m.start(), m

    def cstr(self, va):
        o = self.off(va)
        return self.d[o:self.d.index(b"\0", o)].decode("latin1") if o is not None else "?"


def functions(key):
    out = []
    for l in open(os.path.join(IDA, key, "functions_ida.tsv")).read().split("\n")[1:]:
        c = l.split("\t")
        if len(c) > 3:
            out.append((int(c[0], 16), int(c[1]), c[2], c[3]))
    return sorted(out)


def scan(key):
    pe, fs = Pe(key), functions(key)
    lo = [f[0] for f in fs]
    shift = 0 if fs[0][0] >= pe.base else pe.delta          # the listing's addresses: the slot's or the file's

    def fn(va):
        i = bisect.bisect_right(lo, va + shift) - 1
        f = fs[i]
        return f if va + shift < f[0] + max(f[1], 1) else (f[0], f[1], f[2] + "(+)", f[3])
    out = []
    push = {}
    for at, m in pe.find(rb"\x68(....)", True):
        push.setdefault(struct.unpack("<I", m.group(1))[0], []).append(at)
    for at, m in pe.find(rb"\xb8(....)\xe8", True):            # mov eax, handler; call __EH_prolog
        push.setdefault(struct.unpack("<I", m.group(1))[0], []).append(at)
    for at, m in pe.find(rb"\xb8(....)\xe9", True):
        fi = struct.unpack("<I", m.group(1))[0]
        w = pe.u32(fi, 7)
        if not w or w[0] != 0x19930520:
            continue
        tries = []
        for i in range(w[3]):
            tl, th, ch, nc, ha = pe.u32(w[4] + 20 * i, 5)
            for j in range(nc):
                adj, ty, disp, addr = pe.u32(ha + 16 * j, 4)
                tries.append((tl, th, ch, pe.cstr(ty + 8) if ty else "...", addr + pe.delta))
        for p in push.get(at, []) or [None]:
            f = fn(p) if p else (0, 0, "?", "?")
            out.append(("c++", f, fi + pe.delta, w[1], tries))
    h3 = {}
    for at, m in pe.find(rb"\x6a\xff\x68(....)\x68(....)\x64\xa1\x00\x00\x00\x00", True):
        sc, h = struct.unpack("<II", m.group(1) + m.group(2))
        w = pe.u32(sc, 3)
        if not w or not pe.code(w[2]) or pe.code(sc):
            continue
        ents, i = [], 0
        while (w := pe.u32(sc + 12 * i, 3)) and pe.code(w[2]) and (w[0] == 0xffffffff or w[0] < i) and (not w[1] or pe.code(w[1])):
            ents.append((w[0], w[1] and w[1] + pe.delta, w[2] + pe.delta))
            i += 1
            if sc + 12 * i in push:
                break
        out.append(("seh", fn(at), sc + pe.delta, h + pe.delta, ents))
    return sorted(out, key=lambda r: r[1][0])


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--module")
    a.add_argument("--all", action="store_true")
    a = a.parse_args()
    for k in [a.module] if a.module else MODS:
        R = scan(k)
        cpp, seh = [r for r in R if r[0] == "c++"], [r for r in R if r[0] == "seh"]
        print("== %s: C++ frames %d, with catch %d (%d blocks); SEH frames %d, with __except %d" % (k, len(cpp), sum(bool(r[4]) for r in cpp), sum(len(r[4]) for r in cpp),
              len(seh), sum(any(e[1] for e in r[4]) for r in seh)))
        for t, f, tab, n, L in R:
            if t == "c++" and (L or a.all):
                print("%x %s%s states %d %s" % (f[0], f[2], " LIB" if f[3] == "1" else "", n, "; ".join("try %d-%d catch %s @%x" % (x[0], x[1], x[3], x[4]) for x in L)))
            elif t == "seh" and (a.all or any(e[1] for e in L)):
                print("%x %s%s __except %s" % (f[0], f[2], " LIB" if f[3] == "1" else "", " ".join("%x/%x" % (e[1], e[2]) if e[1] else "finally %x" % e[2] for e in L)))


if __name__ == "__main__":
    main()
