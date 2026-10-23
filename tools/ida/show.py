#!/usr/bin/env python3
"""show.py — print one function from the IDA export by VA or name.

  python3 tools/ida/show.py 4bd180            # pseudocode
  python3 tools/ida/show.py 4bd180 --asm      # disassembly
  python3 tools/ida/show.py 4bd180 --xrefs    # callers / callees / data refs
  python3 tools/ida/show.py 4bd180 --raw      # objdump of the binary's own bytes: operand sizes explicit (IDA's listing
                                              # names a typed stack slot without `qword ptr`: a double reads like a float)
  python3 tools/ida/show.py econ_price_sell   # by (sub)name, first match
  python3 tools/ida/show.py 5024cb0           # an SGL VA (0x05000000..) picks the sgl target automatically
  -t TARGET selects the binary (p3 | sgl | archiver | aim | vto; default: by address, else p3).
"""
import argparse, os, re, struct, subprocess, sys, tempfile

EPHE = os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare")
GAME = os.environ.get("OPENMARE_GAME", "/mnt/ephemeral/gog/Patrician 3")
FILES = {"p3": "Patrician3.exe", "sgl": "ddraw_Dll.dll", "archiver": "archiver.dll", "aim": "AIM.dll", "vto": "Vto.dll", "gogddraw": "ddraw.dll"}


def load_funcs(d):
    rows = {}
    with open(os.path.join(d, "functions_ida.tsv"), encoding="utf-8") as f:
        next(f)
        for line in f:
            c = line.rstrip("\n").split("\t")
            rows[int(c[0], 16)] = c
    return rows


def resolve(funcs, key):
    try:
        va = int(key, 16)
        if va in funcs:
            return va
        best = max((v for v in funcs if v <= va), default=None)
        if best is not None and va < best + int(funcs[best][1]):
            return best
    except ValueError:
        pass
    for v, c in sorted(funcs.items()):
        if key in c[2]:
            return v
    sys.exit("no function matches %s" % key)


def block(path, va, header):
    want = re.compile(header % va)
    out, on = [], False
    with open(path, encoding="utf-8") as f:
        for line in f:
            if want.search(line):
                on = True
            elif on and line.startswith("/* ===== "):
                break
            if on:
                out.append(line)
    return "".join(out)


def raw(va, size, tgt):
    exe = os.path.join(GAME, FILES[tgt])
    img = open(exe, "rb").read()
    pe = struct.unpack_from("<I", img, 0x3c)[0]
    nsec, opt = struct.unpack_from("<H", img, pe + 6)[0], struct.unpack_from("<H", img, pe + 20)[0]
    base = struct.unpack_from("<I", img, pe + 52)[0]
    for i in range(nsec):
        o = pe + 24 + opt + 40 * i
        vsize, sva, rsize, roff = struct.unpack_from("<IIII", img, o + 8)
        if base + sva <= va < base + sva + vsize:
            code = img[roff + va - base - sva:roff + va - base - sva + size]
            break
    else:
        sys.exit("%08x: not in the exe" % va)
    with tempfile.NamedTemporaryFile(suffix=".bin") as t:   # objdump needs a seekable file
        t.write(code); t.flush()
        out = subprocess.run(["objdump", "-D", "-b", "binary", "-mi386", "-Mintel", "--adjust-vma=0x%x" % va, t.name],
                             capture_output=True, check=True).stdout.decode()
    sys.stdout.write(out[out.index("%x:" % va) - 2:] if ("%x:" % va) in out else out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("key")
    ap.add_argument("-t", "--target", choices=sorted(FILES))
    ap.add_argument("--asm", action="store_true")
    ap.add_argument("--xrefs", action="store_true")
    ap.add_argument("--raw", action="store_true")
    a = ap.parse_args()
    tgt = a.target
    if not tgt:
        try:
            tgt = "sgl" if 0x05000000 <= int(a.key, 16) < 0x050a8000 else "p3"
        except ValueError:
            tgt = "p3"
    d = os.path.join(EPHE, "decompiled-ida", tgt)
    funcs = load_funcs(d)
    va = resolve(funcs, a.key)
    c = funcs[va]
    if a.raw:
        return raw(va, int(c[1]), tgt)
    if a.xrefs:
        name = lambda x: funcs[int(x, 16)][2] if x and int(x, 16) in funcs else "?"
        print("%08x %s size=%s cc=%s proto=%s" % (va, c[2], c[1], c[4], c[8]))
        print("callers:", ", ".join("%s(%s)" % (x, name(x)) for x in c[6].split(",") if x))
        print("callees:", ", ".join("%s(%s)" % (x, name(x)) for x in c[7].split(",") if x))
        with open(os.path.join(d, "data_xrefs.tsv"), encoding="utf-8") as f:
            refs = sorted({(l.split("\t")[0], l.split("\t")[1], l.split("\t")[4].strip()) for l in f
                           if l.split("\t")[2] == "%08x" % va})
        print("data:", ", ".join("%s %s(%s)" % (k, t, n) for t, n, k in refs))
        return
    if a.asm:
        lines = []
        with open(os.path.join(d, "all_ida.asm"), encoding="utf-8") as f:
            on = False
            for line in f:
                if line.startswith("%08x " % va):
                    on = True
                if on:
                    if line == "\n":
                        break
                    lines.append(line)
        sys.stdout.write("".join(lines))
    else:
        sys.stdout.write(block(os.path.join(d, "all_ida.c"), va, r"^/\* ===== .* @ 0x%08x "))


if __name__ == "__main__":
    main()
