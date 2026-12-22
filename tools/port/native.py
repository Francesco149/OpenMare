#!/usr/bin/env python3
"""native.py — hand-written ports (src/p3/manual/) against retail's own machine code, as a 32-bit Linux program (no wine, no game).

  python3 tools/port/native.py NAME [ROUNDS] [SEED] [ARG..]     builds and runs tools/port/native/NAME.c
  python3 tools/port/native.py --list

NAME.c names its needs in comment lines: `// images: p3 sgl` (retail modules, mapped where rhost maps them) and `// ports: lzss.c` (files of
src/p3/manual/, compiled with the flags of the rhost build; `../lib_crt.c` = an emitted file: what else it calls stays unresolved, 0).  Exit code 0 = no difference.  The images are made from the user's own install into
build/native/ (gitignored)."""
import glob
import importlib.util
import os
import re
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(ROOT, "build", "native")
GAME = os.environ.get("OPENMARE_GAME", "/mnt/ephemeral/gog/Patrician 3")
IMAGES = {"p3": ("Patrician3.exe", 0x400000), "sgl": ("ddraw_Dll.dll", 0x5000000), "archiver": ("Archiver.dll", 0x5100000),
          "aim": ("AIM.dll", 0x5140000), "vto": ("VTO.dll", 0x5180000)}

EMITTED = ["-D__%s=__attribute__((%s))" % (c, c) for c in ("thiscall", "stdcall", "fastcall", "cdecl")]        # MSVC's words, which mingw knows


def image(name):
    """the module as the loader lays it out at rhost's address (no imports)"""
    fn, base = IMAGES[name]
    hits = [p for p in glob.glob(os.path.join(GAME, "**", "*"), recursive=True) if os.path.basename(p).lower() == fn.lower()]
    if not hits:
        sys.exit("native: no %s under %s (OPENMARE_GAME)" % (fn, GAME))
    b = open(hits[0], "rb").read()
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    nsec, optsz = struct.unpack_from("<H", b, pe + 6)[0], struct.unpack_from("<H", b, pe + 20)[0]
    pref, size = struct.unpack_from("<I", b, pe + 52)[0], struct.unpack_from("<I", b, pe + 80)[0]
    m = bytearray(size)
    for i in range(nsec):
        vs, va, rs, ro = struct.unpack_from("<4I", b, pe + 24 + optsz + 40 * i + 8)
        d = b[ro:ro + rs][:max(vs, rs)]
        m[va:va + len(d)] = d
    m = m[:size]
    rva, rsz = struct.unpack_from("<2I", b, pe + 24 + 96 + 8 * 5)
    if pref != base:
        if not rsz:
            sys.exit("native: %s has no relocations" % fn)
        p = rva
        while p < rva + rsz:
            page, n = struct.unpack_from("<2I", m, p)
            if not n:
                break
            for k in range(p + 8, p + n, 2):
                e = struct.unpack_from("<H", m, k)[0]
                if e >> 12 == 3:
                    a = page + (e & 0xFFF)
                    struct.pack_into("<I", m, a, (struct.unpack_from("<I", m, a)[0] + base - pref) & 0xFFFFFFFF)
            p += n
    os.makedirs(OUT, exist_ok=True)
    f = os.path.join(OUT, name + ".img")
    with open(f, "wb") as h:
        h.write(m)
    return "%s@%x" % (f, base)


def flags():
    sp = importlib.util.spec_from_file_location("rhbuild", os.path.join(ROOT, "tools", "rhost", "build.py"))
    m = importlib.util.module_from_spec(sp)
    sp.loader.exec_module(m)
    return m.P3_FLAGS


def main():
    if len(sys.argv) < 2 or sys.argv[1] == "--list":
        print("\n".join(sorted(os.path.basename(p)[:-2] for p in glob.glob(os.path.join(HERE, "native", "*.c")))))
        return 0
    name, rest = sys.argv[1], sys.argv[2:] or ["1000"]
    src = os.path.join(HERE, "native", name + ".c")
    text = open(src).read()
    need = {k: v.split() for k, v in re.findall(r"^// (images|ports): *(.*)$", text, re.M)}
    os.makedirs(OUT, exist_ok=True)
    objs, common = [], ["gcc", "-m32", "-fno-pic", "-fno-pie", "-fno-stack-protector", "-ffreestanding", "-w"]
    for p in need.get("ports", []):
        o = os.path.join(OUT, os.path.basename(p) + ".o")
        subprocess.run(common + flags() + (EMITTED if p.startswith("../") else []) + ["-c", "-o", o, os.path.join(ROOT, "src", "p3", "manual", p)], check=True)
        objs.append(o)
    exe = os.path.join(OUT, name)
    subprocess.run(common + ["-std=gnu11", "-O2", "-mno-sse", "-nostdlib", "-static", "-no-pie", "-Wl,--build-id=none", "-Wl,-z,noexecstack",
                             *(["-Wl,--unresolved-symbols=ignore-all"] if any(p.startswith("../") for p in need.get("ports", [])) else []),
                             "-I" + os.path.join(HERE, "native"), "-o", exe, src] + objs + ["-lgcc"], check=True)
    r = subprocess.run([exe] + [image(i) for i in need.get("images", [])] + rest)
    if r.returncode < 0:
        print("native: %s died with signal %d" % (name, -r.returncode))
    return 0 if r.returncode == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
