#!/usr/bin/env python3
"""x87_ops.py — a retail function's x87 instructions with their REAL memory-operand widths.

IDA prints `fstp [esp+18h+var_10]` for a typed stack variable without saying whether it is an m32
(rounds to float) or an m64 (rounds to double) store — exactly what decides retail's rounding
(src/x87.h). This reads the opcode bytes from the exe and annotates each x87 instruction:
  m32 / m64 / m80 (real), i16 / i32 / i64 (integer), or reg.

  python3 tools/analyze/x87_ops.py 0x517fe0 [0x5180c0 ...]
Needs the IDA export (functions_ida.tsv, all_ida.asm; tools/ida/ida.py export p3).
"""
import os
import re
import struct
import sys

IDA = os.environ.get("OPENMARE_IDA_LOCAL", "/mnt/ephemeral/openmare/decompiled-ida/p3")
EXE = os.path.join(os.environ.get("OPENMARE_GAME", "/mnt/ephemeral/gog/Patrician 3"), "Patrician3.exe")

# (opcode, reg field) -> width for the memory forms (mod != 3)
REAL = {0xD8: "m32", 0xD9: "m32", 0xDC: "m64", 0xDD: "m64"}
INT = {0xDA: "i32", 0xDE: "i16", 0xDB: "i32", 0xDF: "i16"}


def width(op, modrm):
    if modrm >> 6 == 3:
        return "reg"
    reg = (modrm >> 3) & 7
    if op == 0xD9 and reg >= 4:
        return "env"                     # fldenv / fldcw / fnstenv / fnstcw
    if op == 0xDB and reg in (5, 7):
        return "m80"                     # fld / fstp m80
    if op == 0xDF and reg in (5, 7):
        return "i64"                     # fild / fistp m64int
    if op == 0xDF and reg in (4, 6):
        return "bcd"
    if op == 0xDD and reg in (4, 6, 7):
        return "env"                     # frstor / fnsave / fnstsw
    return REAL.get(op) or INT.get(op)


def load_pe(path):
    b = open(path, "rb").read()
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    nsec = struct.unpack_from("<H", b, pe + 6)[0]
    opt = struct.unpack_from("<H", b, pe + 20)[0]
    base = struct.unpack_from("<I", b, pe + 24 + 28)[0]
    secs = []
    for i in range(nsec):
        o = pe + 24 + opt + 40 * i
        va, vs, raw, rs = struct.unpack_from("<IIII", b, o + 8)[0:4] if False else (
            struct.unpack_from("<I", b, o + 12)[0], struct.unpack_from("<I", b, o + 8)[0],
            struct.unpack_from("<I", b, o + 20)[0], struct.unpack_from("<I", b, o + 16)[0])
        secs.append((base + va, base + va + max(vs, rs), raw))
    def byte(va):
        for lo, hi, raw in secs:
            if lo <= va < hi:
                return b[raw + va - lo]
        return None
    return byte


def main():
    byte = load_pe(EXE)
    fns = {}
    for l in open(os.path.join(IDA, "functions_ida.tsv")).read().splitlines()[1:]:
        c = l.split("\t")
        fns[int(c[0], 16)] = (int(c[1], 16) if c[1].startswith("0x") else int(c[1]), c[2])
    asm = {}
    for l in open(os.path.join(IDA, "all_ida.asm"), errors="replace"):
        m = re.match(r"^([0-9a-f]{8})\s+(.*)$", l)
        if m:
            asm[int(m.group(1), 16)] = m.group(2).rstrip()
    for arg in sys.argv[1:]:
        va = int(arg, 16)
        size, name = fns.get(va, (0x400, "?"))
        print(f"== {va:08x} {name} ({size} bytes)")
        for a in sorted(k for k in asm if va <= k < va + size):
            text = asm[a]
            if not re.match(r"f[a-z]+", text):
                continue
            op = byte(a)
            k = a
            while op in (0x66, 0x2E, 0x3E, 0x26, 0x36, 0x64, 0x65, 0x9B):   # prefixes / fwait
                k += 1
                op = byte(k)
            w = width(op, byte(k + 1)) if op is not None and 0xD8 <= op <= 0xDF else ""
            print(f"  {a:08x}  {w or '':4s} {text}")


if __name__ == "__main__":
    main()
