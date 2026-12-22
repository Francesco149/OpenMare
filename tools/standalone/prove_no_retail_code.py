#!/usr/bin/env python3
"""prove_no_retail_code.py — openmare-standalone.exe runs no code of the original game and contains none.

  python3 tools/standalone/prove_no_retail_code.py [--game DIR] [--exe EXE] [--audit standalone_audit.txt] [-v]

Worked out from the files, independently of the program:
  1. image   — of Patrician3.exe and the five game DLLs only sections without code are copied: no function of the IDA listing lies in one, none may execute
  2. binary  — our exe shares no long byte run with retail's code: every run of 32 bytes or more is listed, one of 128 (but for rows of `mov [address],
               constant`, which have one encoding) or one that covers a whole function of 32 bytes or more is a FAIL; the same for the original's data (its strings and tables must not be in there either)
  3. source  — every address inside retail's code that the port's C names is an entry the port replaces, or stands in KNOWN with the reason; the tables
               the port reads inside .text are read by symbol; every pointer to code in retail's data leads to a port (the rest = known gaps)
  4. audit   — standalone_audit.txt of a run: every module OK, nothing but INT3 and jumps in the code ranges, no window of retail's code, nothing executable
               outside, the same ranges as in 1
Exit 0 = every check passes."""
import argparse
import glob
import os
import re
import struct
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools", "port"))
import link_syms  # noqa: E402

IDA = os.path.join(os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare"), "decompiled-ida")
MODULES = {"p3": ("Patrician3.exe", 0x400000), "sgl": ("ddraw_Dll.dll", 0x5000000), "archiver": ("archiver.dll", 0x5100000),
           "aim": ("AIM.dll", 0x5140000), "vto": ("Vto.dll", 0x5180000), "schnell": ("Schnelltransfer.dll", 0x5200000)}
CODE = 0x20000020
STORES = re.compile(rb"(?:\xC7\x05.{8}|\x66\xC7\x05.{6}|\xC6\x05.{5})+", re.S)      # mov [address], constant: one encoding, whoever compiles `x = 5` for an x at a given address
# addresses of code in the port's source that no jump stands behind: (pattern of the line, reason)
KNOWN = [
    (r"case 0x[0-9a-f]+: (return eh_[0-9a-f]+_[0-9a-f]+\(ebp\);|goto eh_|return\b|eh_n->state = |v3 = EH_M)|^    return 0x[0-9a-f]+;$|^    eax = 0x[0-9a-f]+;$",
     "C++ exceptions: the names the compiler's tables give an unwind step or a catch block, and where it goes on; each is a function or a label of ours (tools/port/eh.py)"),
    (r"RtlUnwind\(|fr1\.v13\[[38]\] = |savedregsa = ", "retail's own frame handling (__CxxFrameHandler and its helpers), which no frame of the port names"),
    (r"\(int32_t \(STDCALL \*\)\(void\)\)0x", "a leftover register the tree returns: the address of an exception frame's handler, never called"),
    (r"#define raise_exc", "the C runtime raises a floating point exception: only when the control word unmasks one, which the game never does"),
    (r"FNPTR\(f_5228454", "SchnellTransfer: MFC's writer for a debug heap dump, which nobody asks for"),
    (r"= -0x|\(-0x|, -0x|>= \d{8}\b|= \d{8};|- \d{7,8};|[-+]= \d{8};|\+ 0x460000|, 0x4e0000|DlgCtrlID|& ?0x|, 0x474a00|0x4749ff|0x5a003a|0x5fffff|<< ?\d|-0x[0-9a-f]+\)?;", "a number: colours, dates, masks"),
]
results = []


def check(name, ok, detail=()):
    results.append(ok)
    print(("PASS  " if ok else "FAIL  ") + name)
    for d in list(detail)[:0 if ok and not A.v else 40]:
        print("      " + d)


class Pe:
    def __init__(self, path, base=None):
        b = self.b = open(path, "rb").read()
        o = struct.unpack_from("<I", b, 0x3C)[0]
        self.ib = struct.unpack_from("<I", b, o + 52)[0]
        self.base = base or self.ib
        self.reloc = struct.unpack_from("<II", b, o + 24 + 96 + 40)
        self.secs = []
        for i in range(struct.unpack_from("<H", b, o + 6)[0]):
            s = o + 24 + struct.unpack_from("<H", b, o + 20)[0] + 40 * i
            vs, va, rs, rp = struct.unpack_from("<IIII", b, s + 8)
            self.secs.append((b[s:s + 8].rstrip(b"\0").decode("latin1"), self.base + va, vs, b[rp:rp + min(rs, vs)], struct.unpack_from("<I", b, s + 36)[0]))

    def code(self):
        return [s for s in self.secs if s[4] & CODE]

    def data(self):
        return [s for s in self.secs if not s[4] & CODE]


def functions(t):
    d = MODULES[t][1] - Pe(os.path.join(A.game, MODULES[t][0])).ib
    return [(int(c[0], 16) + d, int(c[1]), c[2]) for c in (l.split("\t") for l in open(os.path.join(IDA, t, "functions_ida.tsv")).read().splitlines()[1:])]


def image(mods, funcs):
    for t, m in mods.items():
        hit = [f"{n} {va:08x} in {s[0]}" for va, sz, n in funcs[t] for s in m.data() if va < s[1] + s[2] and va + sz > s[1]]
        check(f"image: {MODULES[t][0]}: copied {' '.join(s[0] for s in m.data())}; never {' '.join(s[0] for s in m.code())}; none of its {len(funcs[t])} functions is in a copied section", not hit, hit)


def plain(w):
    return len(set(w)) <= 4


def shared(ours, secs, least=32):
    """the runs of `least` bytes or more that `ours` shares with the sections: [(offset in ours, address, length)]"""
    idx = {}
    for k, s in enumerate(secs):
        r = s[3]
        for o in range(0, len(r) - 15, 16):
            w = r[o:o + 16]
            if not plain(w):
                idx.setdefault(w, []).append((k, o))
    out, end = [], {}
    for i in range(len(ours) - 15):
        for k, o in idx.get(ours[i:i + 16], ())[:200]:
            r, d = secs[k][3], (k, o - i)
            if end.get(d, 0) > i:
                continue
            a = 0
            while i - a > 0 and o - a > 0 and ours[i - a - 1] == r[o - a - 1]:
                a += 1
            b = 16
            while i + b < len(ours) and o + b < len(r) and ours[i + b] == r[o + b]:
                b += 1
            end[d] = i + b
            if a + b >= least and not plain(ours[i - a:i + b]):
                out.append((i - a, secs[k][1] + o - a, a + b))
    return out


def binary(mods, funcs, exe):
    e = Pe(exe)
    dbg = exe + ".dbg"
    syms = []
    if os.path.exists(dbg):
        for l in subprocess.run(["i686-w64-mingw32-nm", "-n", dbg], capture_output=True, text=True).stdout.splitlines():
            c = l.split()
            if len(c) == 3 and c[1] in "tT":
                syms.append((int(c[0], 16), c[2]))
    import bisect
    keys = [s[0] for s in syms]
    fl = sorted((va, sz, n, t) for t in funcs for va, sz, n in funcs[t])
    fk = [f[0] for f in fl]
    bad, seen, longest, most = [], [], 0, 0
    for name, va, _, raw, ch in e.secs:
        for i, at, n in shared(raw, [s for m in mods.values() for s in m.code()]):
            j = bisect.bisect_right(keys, va + i) - 1
            k = bisect.bisect_right(fk, at) - 1
            whole = [f[2] for f in fl[max(k, 0):bisect.bisect_left(fk, at + n)] if f[1] >= 32 and f[0] >= at and f[0] + f[1] <= at + n]
            stores = sum(len(x.group(0)) for x in STORES.finditer(raw[i:i + n])) >= n - 32
            line = f"{n} bytes{' (constant stores)' if stores else ''}: {name} {va + i:08x} ({syms[j][1] if j >= 0 else '?'}) = {at:08x} ({fl[k][2]}){' WHOLE ' + ' '.join(whole) if whole else ''}"
            seen.append(line)
            if stores:
                most = max(most, n)
            else:
                longest = max(longest, n)
            if (n >= 128 and not stores) or whole:
                bad.append(line)
    check(f"binary: {os.path.basename(exe)} holds no code of the original: {len(seen)} shared runs of 32 bytes or more, the longest {longest} (constant stores: {most}), no whole function", not bad, bad or seen)
    d = [f"{n} bytes: {s[0]} {s[1] + i:08x} = {at:08x} {bytes(s[3][i:i + 48])!r}" for s in e.secs for i, at, n in shared(s[3], [x for m in mods.values() for x in m.data() if x[0] not in (".reloc",)], 40)]
    check(f"binary: and none of its data: {len(d)} shared runs of 40 bytes or more", not d, d)


def source(mods, funcs):
    rows = {r[1] for t in link_syms.TARGETS for r in link_syms.load_rows(t)}
    code = {t: [(s[1], s[1] + s[2]) for s in m.code() if not s[4] & 0x80000000] for t, m in mods.items()}
    odd, known = [], 0
    for t, d in link_syms.TARGETS.items():
        for f in glob.glob(os.path.join(d, "**", "*.[ch]"), recursive=True):
            text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), open(f, encoding="utf-8").read(), flags=re.S)
            for n, l in enumerate(text.splitlines(), 1):
                if l.startswith(("PORT_MANUAL", "COPY", "MODULE", "MSIZE", "FLTOUT2")):
                    continue
                for x in re.findall(r"\b(0x[0-9a-fA-F]{6,8}|\d{7,8})u?\b", l):
                    v = int(x, 0)
                    if any(a <= v < b for a, b in code[t]) and v not in rows:
                        if any(re.search(p, l) for p, _ in KNOWN):
                            known += 1
                        else:
                            odd.append(f"{os.path.relpath(f, ROOT)}:{n}: {v:#x}: {l.strip()[:110]}")
    check(f"source: every address in retail's code that the port names is a port's entry ({known} others are of known kinds)", not odd, odd)
    tabs = sum(l.startswith("text_") and l.count("\t") == 3 for l in open(os.path.join(ROOT, "src", "p3", "syms.tsv")))
    check(f"source: the tables inside .text are read by symbol: {tabs}", tabs > 0)
    lost = {}
    for t, m in mods.items():
        starts = {va: n for va, _, n in funcs[t]}
        for name, va, _, raw, _ in m.data():
            for o in range(0, len(raw) - 3, 4) if name in (".rdata", ".data", ".data1") else ():
                v = struct.unpack_from("<I", raw, o)[0] - m.ib + m.base
                if v in starts and v not in rows and v & 0xffff:
                    lost.setdefault(v, f"{t} {v:08x} {starts[v][:70]} (from {name} {va + o:08x})")
    print(f"info  gaps: {len(lost)} functions without a port stand in retail's tables; reaching one ends the game with its address" + ("" if A.v else " (-v lists them)"))
    for v in sorted(lost) if A.v else ():
        print("      " + lost[v])


def audit(mods, path):
    text, bad = open(path, encoding="latin1").read(), []
    done = re.findall(r"^verdict (\S+) (\w+)$", text, re.M)
    bad += [f"{m}: {v}" for m, v in done if v != "OK"]
    for t, (f, base) in MODULES.items():
        m = re.search(rf"^module (\S+) base {base:08x} size.*?^verdict", text, re.M | re.S)
        if not m:
            bad.append(f"{f} is not in the audit (never loaded?)")
            continue
        got = {(n, int(a, 16)): kind for n, a, kind in re.findall(r"^range (\S+) ([0-9a-f]{8})\+\S+ .*?(copied|CODE-not-copied)$", m.group(0), re.M)}
        bad += [f"{f} {s[0]}: {got.get((s[0], s[1]))}" for s in mods[t].secs if got.get((s[0], s[1])) != ("CODE-not-copied" if s[4] & CODE else "copied")]
        bad += [f"{f}: {x}" for x in re.findall(r"^code_range .* other (?!0$)\d+$|^retail_code_windows .* identical (?!0 )\d+ .*$|^executable data .*$", m.group(0), re.M)]
    for x in re.findall(r"^process .* retail's data (\d+),", text, re.M):
        if x != "0":
            bad.append(f"executable data of retail: {x} bytes")
    n = re.findall(r"^process", text, re.M)
    check(f"audit: {len(done)} modules OK, {len(n)} looks at the whole process", not bad and len(done) == len(MODULES), bad)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", default=os.environ.get("OPENMARE_GAME", "/mnt/ephemeral/gog/Patrician 3"))
    ap.add_argument("--exe", default=os.path.join(ROOT, "build", "rhost", "openmare-standalone.exe"))
    ap.add_argument("--audit")
    ap.add_argument("-v", action="store_true", help="list everything")
    A = ap.parse_args()
    M = {t: Pe(os.path.join(A.game, f), b) for t, (f, b) in MODULES.items()}
    F = {t: functions(t) for t in MODULES}
    image(M, F)
    binary(M, F, A.exe)
    source(M, F)
    if A.audit:
        audit(M, A.audit)
    print(f"{sum(results)} of {len(results)} checks pass")
    raise SystemExit(0 if all(results) else 1)
