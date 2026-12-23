#!/usr/bin/env python3
"""check_code.py [Patrician3.exe]: the pieces of code in mods/fixes/patches.lua are what their right column says (needs i686-w64-mingw32-as); with the exe also: the bytes to be replaced are there."""
import os
import re
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
text = open(os.path.join(ROOT, "mods/fixes/patches.lua")).read()
bad = n = 0
for m in re.finditer(r"code = \[\[\n(.*?)\n *\]\]", text, re.S):
    rows = [r.split(";", 1) for r in m[1].splitlines()]
    want = b""
    for left, _ in rows:
        for w in left.split():
            want += struct.pack("<I", (int(w[1:], 16) - len(want) - 4) & 0xFFFFFFFF) if w[0] == "@" else bytes.fromhex(w)
    with tempfile.TemporaryDirectory() as d:
        o = os.path.join(d, "a")
        src = ".intel_syntax noprefix\n" + "\n".join(r[1] for r in rows) + "\n"
        subprocess.run(["i686-w64-mingw32-as", "-o", o + ".o", "-"], input=src.encode(), check=True)
        subprocess.run(["i686-w64-mingw32-ld", "-Ttext=0", "--image-base=0", "-e0", "-o", o + ".exe", o + ".o"], check=True, stderr=subprocess.DEVNULL)
        subprocess.run(["i686-w64-mingw32-objcopy", "-O", "binary", "-j", ".text", o + ".exe", o], check=True)
        got = open(o, "rb").read()
    n += 1
    if got[: len(want)] != want:
        bad += 1
        print("FAIL", text.count("\n", 0, m.start()) + 1, "\n ", want.hex(" "), "\n ", got.hex(" "))
if len(sys.argv) > 1:
    exe = open(sys.argv[1], "rb").read()                        # .text lies at the same distance in the file as in memory
    pe = struct.unpack_from("<I", exe, 60)[0]
    sec = pe + 24 + struct.unpack_from("<H", exe, pe + 20)[0]
    va, _, raw = struct.unpack_from("<III", exe, sec + 12)
    for at, old in re.findall(r"\{ at = 0x(\w+), old = '([^']+)'", text):
        p, b = int(at, 16) - 0x400000 - va + raw, bytes.fromhex(old)
        n += 1
        if exe[p : p + len(b)] != b:
            bad += 1
            print("FAIL", at, exe[p : p + len(b)].hex(" "))
print(n, "checked,", bad, "wrong")
sys.exit(bad > 0)
