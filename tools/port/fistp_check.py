#!/usr/bin/env python3
"""fistp_check.py — every float → integer store of retail's machine code against what the port does there.

  python3 tools/port/fistp_check.py [-v]        exit 1 if a line is open

x87 stores integers by the control word: truncating inside __ftol or behind a function's own fldcw, else to the nearest.  The decompiler shows an (int) cast for
both.  Read here: the code of all six modules (every function of the export, the static MFC / CRT included, and the bytes between functions).  A place is settled if
  truncating   a fldcw stands before it in the function (listed with -v, the control word is not followed),
  rounds       the emitted function converts with F2IR (p3rt.h) and never with F2I,
  by hand      src/p3/manual/*.c has the function (PORT_MANUAL): not compared here, the file is named to be read (2 on 2026-12-22, both read),
  copy         `fild qword; fistp qword`: eight bytes moved, no conversion,
  table        between functions, and an instruction of a function reads the bytes there as data (a switch's table): no code,
  not ported   no C for it: retail's own code runs.
Everything else is OPEN.  Run it after a new export or a change of emit.py's casts."""
import bisect, collections, csv, glob, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import memcap
import emit, spsolve
import capstone

ROUND = ("fist", "fistp", "cvtss2si", "cvtsd2si", "cvtps2pi", "cvtps2dq", "cvtpd2pi", "cvtpd2dq", "frndint")


def bodies(target):
    """{va: text} of the emitted functions"""
    out = {}
    rows = {}
    for f in glob.glob(os.path.join(emit.ROOT, "src", target, "*rows.inc")):
        rows.update((n, int(v, 16)) for v, n in re.findall(r"^PORT_ROW\w*\((0x\w+), *(\w+)", open(f).read(), re.M))
    for f in glob.glob(os.path.join(emit.ROOT, "src", target, "*.c")):
        for m in re.finditer(r"^[^\s#/}][^;\n]*?\b(\w+)\([^;\n]*\)\n\{\n.*?^\}", open(f, errors="replace").read(), re.M | re.S):
            va = rows.get(m[1], rows.get("%s__%s" % (target, m[1])))
            if va is None and re.fullmatch(r"f_[0-9a-f]+", m[1]):
                va = int(m[1][2:], 16)
            if va is not None:
                out[va] = m[0]
    return out


def main():
    verbose, opened, tally = "-v" in sys.argv, 0, collections.Counter()
    manual = {int(v, 16): os.path.basename(f) for f in glob.glob(os.path.join(emit.ROOT, "src", "p3", "manual", "*.c"))
              for v in re.findall(r"^PORT_MANUAL\((0x\w+)\)", open(f).read(), re.M)}
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.skipdata = True
    for t in spsolve.FILE:
        pe = spsolve.PE(os.path.join(spsolve.GAME, spsolve.FILE[t]))
        a, b = emit.REBASE.get(t, (0, 0))
        delta, C = b - a, bodies(t)
        fn = sorted((int(r["va"], 16), int(r["size"]), r["name"]) for r in csv.DictReader(open(os.path.join(emit.IDA, t, "functions_ida.tsv")), delimiter="\t"))
        spans, at = [], fn[0][0]
        for va, size, name in fn:
            if va > at:
                spans.append((at, va - at, None))
            spans.append((va, size, name))
            at = max(at, va + size)
        reads = {}                                   # address -> who reads memory there
        for va, size, name in fn:
            for ea, _n, m, o in md.disasm_lite(pe.rd(va, size), va):
                if m not in ("call",) and "[" in o:
                    for x in re.findall(r"0x[0-9a-f]{6,8}(?=\])", o):
                        reads.setdefault(int(x, 16), (ea, name))
        order = sorted(reads)
        seen = set()
        for va, size, name in spans:
            cw, prev = False, ("", "")
            for ea, _n, m, o in md.disasm_lite(pe.rd(va, size), va):
                if m == "fldcw":
                    cw = True
                elif m in ROUND and ea not in seen:
                    seen.add(ea)
                    here = va + delta
                    if name is None:
                        i = bisect.bisect_right(order, ea) - 1
                        x = order[i] if i >= 0 else 0
                        how = "table (%x, read at %x in %s)" % (x, *reads[x]) if x >= va else "OPEN (outside every function)"
                    elif prev[0] == "fild" and "qword" in prev[1] and "qword" in o and m == "fistp":
                        how = "copy"
                    elif cw:
                        how = "truncating (fldcw before it)"
                    elif here in manual:
                        how = "by hand (%s)" % manual[here]
                    elif here not in C:
                        how = "not ported"
                    elif "F2IR(" in C[here] and "F2I(" not in C[here]:
                        how = "rounds"
                    else:
                        how = "OPEN (the port truncates)" if "F2I(" in C[here] else "OPEN (no conversion in the port)"
                    tally[t, how.split(" (")[0]] += 1
                    opened += how.startswith("OPEN")
                    if verbose or how.startswith("OPEN"):
                        print("%-9s%x  %-28s%-9s%-34s%s" % (t, ea + delta, name, m, o, how))
                prev = (m, o)
        print("%-9s%d functions, %d emitted: " % (t, len(fn), len(C)) + (", ".join("%s %d" % (k[1], n) for k, n in sorted(tally.items()) if k[0] == t) or "no such store"))
    print("open: %d" % opened)
    return 1 if opened else 0


if __name__ == "__main__":
    memcap.hard(2000)
    sys.exit(main())
