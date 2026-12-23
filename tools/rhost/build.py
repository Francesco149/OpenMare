#!/usr/bin/env python3
"""build.py — build/rhost/rhost.exe (what build.sh used to do, incrementally and in parallel).

The host links at 0x200000 without ASLR, with rhost.x putting .bss FIRST: its RETAIL_HOLE (rhost.h) covers
0x201000..0x05401000 whatever the code size, and rh_load.c maps retail's modules into it (exe 0x400000, game DLLs
0x05000000..). Three sets of objects, each recompiled only when its command or the CONTENT of a file it read changed:
  host     tools/rhost/*.c
  mods     the hand-written port modules of src/ that rh_hooks.c wraps (RHOST_PORT_MODS), with the port's own -std
  p3, sgl..  src/p3/**/*.c, and src/<dll>/ likewise: port functions in retail's calling convention (P3_FLAGS), then bound to retail's addresses
           (tools/port/link_syms.py); their row table is rh_port.c's
A second link, --product: build/rhost/openmare-standalone.exe (docs/standalone.md) = tools/product/*.c instead of the host + the same p3 objects.
Environment: RHOST_CC, PORT_STD, RHOST_PORT_MODS, RHOST_BUILD_J (default 8), RHOST_NO_P3=1 (leave src/p3 out),
OPENMARE_P3=DIR (another tree instead of src/p3: tests/rhost-samples tests the machinery)."""
import concurrent.futures
import glob
import hashlib
import os
import re
import shlex
import struct
import subprocess
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import memcap
if __name__ == "__main__":
    memcap.hard(5000)

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
S, H, B = os.path.join(ROOT, "src"), os.path.join(ROOT, "tools", "rhost"), os.environ.get("RHOST_BUILD_DIR") or os.path.join(ROOT, "build", "rhost")
sys.path.insert(0, os.path.join(ROOT, "tools", "port"))
import link_syms  # noqa: E402

CC = os.environ.get("RHOST_CC", "i686-w64-mingw32-gcc")
J = int(os.environ.get("RHOST_BUILD_J", "8"))
# a FIXED SizeOfImage: the system allocations Windows / wine place right after the image (heaps retail's pointers may
# lead into) must not move when rhost grows, so .bss is padded up to it. 0x7000000 leaves ~28 MB for code + data after
# the hole (2026-12-22, was 0x5800000 = 4 MB: src/p3 will need ~15).
IMG_SIZE = 0x7000000
HOST = ("rhost rh_load rh_heap rh_files rh_handles rh_thread rh_miles rh_display rh_input rh_state rh_shot rh_gdi rh_hooks "
        "rh_views rh_wscheck rh_wwcheck rh_scrub rh_dev9 rh_ddraw rh_snap rh_live rh_port rh_shx rh_sa rh_gamesize").split()
MODS = os.environ.get("RHOST_PORT_MODS", "economy econ_tick worldtick ships warehouse trade_op trade_book worldsave office mtrack "
                      "stats worldwrite worldcam career").split()
HOST_FLAGS = ["-std=gnu11", "-O2", "-Wall", "-Wno-unused-function", "-Wno-format-truncation", "-Wno-cast-function-type",
              f"-I{S}", f"-I{H}", f"-I{B}", "-include", f"{H}/rh_hostalloc.h"]
# p3: retail's arithmetic (wrapping ints, x87 only, no value-changing float folding), retail's 4-byte stack alignment, and
# no interprocedural knowledge: a call to another row may land in retail's body, so nothing may be assumed about it
# (its clobbers, purity, constant arguments) and rows are never inlined into each other. `inline` helpers still are.
P3_FLAGS = ("-std=gnu11 -O2 -fwrapv -fwrapv-pointer -fno-strict-aliasing -fno-aggressive-loop-optimizations -fno-tree-pta -fno-delete-null-pointer-checks -mno-sse -mfpmath=387 "
            "-fexcess-precision=standard -frounding-math -fno-omit-frame-pointer -mpreferred-stack-boundary=2 "
            "-mincoming-stack-boundary=2 -ffunction-sections -fno-asynchronous-unwind-tables -fno-common -fno-builtin "
            "-fno-inline-functions -fno-inline-small-functions -fno-inline-functions-called-once -fno-partial-inlining "
            "-fno-ipa-ra -fno-ipa-cp -fno-ipa-sra -fno-ipa-icf -fno-ipa-pure-const -fno-ipa-modref -fno-ipa-reference "
            "-fno-ipa-bit-cp -fno-ipa-vrp -fno-ipa-stack-alignment -fno-reorder-blocks-and-partition "
            "-Wno-int-conversion -Wno-incompatible-pointer-types").split() + os.environ.get("RHOST_P3_CFLAGS", "").split()
# (RHOST_P3_CFLAGS=-ftrivial-auto-var-init=pattern: every local the C never sets holds fe fe fe fe: whose leftover is a dword of an end state?)
LDF = ["-Wl,--image-base,0x200000", "-Wl,--large-address-aware", "-Wl,--disable-dynamicbase", f"-Wl,-T,{H}/rhost.x", "-static-libgcc"]
P = os.path.join(ROOT, "tools", "product")
PRODUCT = "product map audit debugwin".split()
ASSEG = ((0x508D000, 0x509A2BA), (0x515D000, 0x515DEC6))       # hand-written code between its variables (SGL, AIM; rh_port.c MT)
PRODUCT_LDF = ["-mwindows", "-Wl,--image-base,0x200000", "-Wl,--disable-dynamicbase", "-Wl,--nxcompat", f"-Wl,-T,{H}/rhost.x", "-static-libgcc"]   # no large addresses: retail had none
LIBS = "-luser32 -lgdi32 -lwinmm -ladvapi32 -lws2_32".split()

_h = {}


def fhash(p):
    if p not in _h:
        try:
            _h[p] = hashlib.sha256(open(p, "rb").read()).hexdigest()
        except OSError:
            _h[p] = "missing"
    return _h[p]


def deps_of(d):
    try:
        t = open(d).read()
    except OSError:
        return None
    return [x.replace("\\ ", " ") for x in re.split(r"(?<!\\)\s+", t.replace("\\\n", " ").split(": ", 1)[1].strip()) if x]


def key_of(cmd, d, extra):
    deps = deps_of(d)
    if deps is None:
        return None
    h = hashlib.sha256((CCID + "\0".join(cmd) + extra).encode())
    for p in deps:
        h.update((p + fhash(p)).encode())
    return h.hexdigest()


def write(p, text):
    if not os.path.exists(p) or open(p).read() != text:
        open(p, "w").write(text)


def compile_one(job):
    """(source, object, flags, bind?) → an error text, or None; '' = was up to date"""
    src, obj, flags, bind, extra = job
    os.makedirs(os.path.dirname(obj), exist_ok=True)
    raw, d, k = (obj + ".raw" if bind else obj), obj + ".d", obj + ".key"
    cmd = [CC] + flags + ["-MMD", "-MF", d, "-c", "-o", raw, src]
    want = key_of(cmd, d, extra)
    if want and os.path.exists(obj) and os.path.exists(k) and open(k).read() == want:
        return ""
    if os.path.exists(k):
        os.remove(k)
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.stderr and (r.returncode or not bind):
        sys.stderr.write(r.stderr)
    if r.returncode:
        return f"{os.path.relpath(src, ROOT)}: compile failed" + ("" if len(r.stderr) < 4000 else " (above)")
    if bind:
        r = subprocess.run([sys.executable, link_syms.__file__, "bind", bind, raw, obj], capture_output=True, text=True)
        if r.returncode:
            return r.stderr.strip()
        os.remove(raw)
    open(k, "w").write(key_of(cmd, d, extra))
    return None


def img_size(p):
    b = open(p, "rb").read(4096)
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    return struct.unpack_from("<I", b, pe + 80)[0]


def build_product(p3o, t0):
    """openmare-standalone.exe.  What stands inside a code section of retail but is not a jump gets another place here:
    the switch tables of .text (kind data in syms.tsv) buffers of our own, the functions of ASSEG (between variables) a direct binding."""
    rows = [(t, r) for t in link_syms.TARGETS for r in link_syms.load_rows(t) if r[0] != "PORT_ROW_TEST"]
    out = {int(l.split("\t")[0], 16) for l in open(os.path.join(ROOT, "tools", "port", "exclude.tsv")) if re.match(r"[0-9a-f]+\tboth\t", l)}
    text = [l for l in open(f"{B}/port_rows_all.inc").read().splitlines() if l.startswith(("PORT_ROW(", "PORT_ROW_C(")) and int(l.split("(")[1].split(",")[0], 16) not in out]
    write(f"{B}/product_rows.inc", "\n".join(text) + "\n")
    entries = sorted(int(l.split("(")[1].split(",")[0], 16) for l in text)
    tabs = sorted(v for n, (v, k) in link_syms.load_syms("p3").items() if k == "data" and n.startswith("text_"))
    size = {int(c[1], 16): int(c[3]) for c in (l.split("\t") for f in link_syms.table_files("p3") for l in open(f).read().splitlines()) if len(c) > 3}       # emit.py table_size
    if set(size) != set(tabs):
        raise SystemExit("src/p3/syms.tsv: tables without a size: run emit.py again")
    write(f"{B}/product_gen.h", "/* generated by tools/rhost/build.py */\n#pragma once\n#include <stdint.h>\ntypedef struct { uint32_t va, size; uint8_t *to; } text_table_t;\nextern const text_table_t g_text_tables[];\n")
    write(f"{B}/product_gen.c", "/* generated by tools/rhost/build.py: room for the tables of retail's .text, filled from the user's file */\n#include \"product_gen.h\"\n"
          + "".join(f"uint8_t _rt_{v:08x}[{size[v]}];\n" for v in tabs)
          + "const text_table_t g_text_tables[] = {\n" + "".join(f"    {{ {v:#x}, {size[v]}, _rt_{v:08x} }},\n" for v in tabs) + "    { 0 },\n};\n")
    asseg = {r[1]: link_syms.public(t, r[2]) for t, r in rows if any(lo <= r[1] < hi for lo, hi in ASSEG)}
    used = {int(x, 16) for x in re.findall(r"__rt_([0-9a-f]{8})$", open(f"{B}/retail_syms.s").read(), re.M)}
    write(f"{B}/product_syms.s", "".join(l + "\n" for l in open(f"{B}/retail_syms.s").read().splitlines()
                                        if not (m := re.search(r"__rt_([0-9a-f]{8})", l)) or int(m.group(1), 16) not in asseg and int(m.group(1), 16) not in size))
    flags = ["-std=gnu11", "-O2", "-Wall", "-Wextra", "-Wno-missing-field-initializers", "-Wno-format-truncation", "-Wno-cast-function-type", "-Wno-incompatible-pointer-types", "-fno-omit-frame-pointer", "-fno-reorder-functions", f"-I{B}", f"-I{P}"]
    objs = [f"{B}/{n}_product.o" for n in PRODUCT] + [f"{B}/product_gen.o"]
    for src, obj in list(zip([f"{P}/{n}.c" for n in PRODUCT], objs)) + [(f"{B}/product_gen.c", objs[-1])]:
        subprocess.run([CC, *flags, "-c", "-o", obj, src], check=True)
    subprocess.run([CC, "-c", "-o", f"{B}/product_syms.o", f"{B}/product_syms.s"], check=True)
    subprocess.run([CC.replace("gcc", "windres"), "-I", P, "-o", f"{B}/product_res.o", f"{P}/product.rc"], check=True)          # our icon
    objs = [objs[1], objs[0], *objs[2:]] + p3o + [f"{B}/port_eh.o", f"{B}/product_syms.o", f"{B}/product_res.o"]         # map.o first: its hole heads .bss
    open(f"{B}/product.rsp", "w").write("\n".join([shlex.quote(o) for o in objs] + [f"-Wl,--defsym,__rt_{va:08x}=_rhp_{s}" for va, s in sorted(asseg.items()) if va in used]) + "\n")
    exe = f"{B}/openmare-standalone.exe"
    subprocess.run([CC, *PRODUCT_LDF, "-o", exe + ".dbg", f"@{B}/product.rsp", *LIBS], check=True)
    nm = subprocess.run([CC.replace("gcc", "nm"), exe + ".dbg"], capture_output=True, text=True, check=True).stdout
    hole = int(re.search(r"^([0-9a-f]+) \w _g_retail_hole$", nm, re.M).group(1), 16)
    if hole > 0x400000 or hole + 0x5200000 < 0x05400000:
        raise SystemExit(f"openmare-standalone.exe: the retail hole is at {hole:#x}: the game's modules cannot map")
    subprocess.run([CC.replace("gcc", "strip"), "-o", exe, exe + ".dbg"], check=True)
    print(f"built {exe}: {len(entries)} port functions, {len(asseg)} of them bound directly, {len(tabs)} tables; {os.path.getsize(exe) >> 10} KB, {time.time() - t0:.1f} s")


def main():
    global CCID
    t0 = time.time()
    CCID = subprocess.run([CC, "--version"], capture_output=True, text=True, check=True).stdout.splitlines()[0]
    os.makedirs(B, exist_ok=True)
    std = os.environ.get("PORT_STD") or re.search(r"^CFLAGS *\?= *(-std=[a-z0-9]*)", open(os.path.join(S, "Makefile")).read(), re.M).group(1)
    mod_flags = [std, "-O2", "-fno-omit-frame-pointer", f"-I{S}", "-include", f"{H}/rh_hostalloc.h", "-DUNICODE=0", "-D_UNICODE=0",
                 "-DWINVER=0x0500", "-D_WIN32_WINNT=0x0500"]
    # the fake D3D9's and the own DirectDraw's method tables (default stubs + vtables + signature asserts)
    for gen, c, out in (("gen_dev9.py", "rh_dev9.c", "rh_dev9_gen.h"), ("gen_ddraw.py", "rh_ddraw.c", "rh_ddraw_gen.h")):
        write(os.path.join(B, out), subprocess.run([sys.executable, os.path.join(H, gen), os.path.join(H, c)],
                                                   capture_output=True, text=True, check=True).stdout)
    targets = [] if os.environ.get("RHOST_NO_P3") else link_syms.present()
    p3 = [(t, f) for t in targets for f in sorted(glob.glob(os.path.join(link_syms.TARGETS[t], "**", "*.c"), recursive=True))]
    rows_inc = os.path.join(B, "port_rows_all.inc")
    if p3:
        link_syms.write_rows(rows_inc, targets)
    else:
        write(rows_inc, "/* no src/p3 */\n")
    jobs = [(f"{H}/{n}.c", f"{B}/{n}.o", HOST_FLAGS, None, "") for n in HOST]
    jobs.append((f"{H}/rh_hostalloc.c", f"{B}/rh_hostalloc.o", ["-std=gnu11", "-O2", "-Wall", f"-I{H}"], None, ""))
    jobs += [(f"{S}/{n}.c", f"{B}/mod_{n}.o", mod_flags, None, "") for n in MODS]
    jobs.append((f"{ROOT}/tools/port/rt/eh.c", f"{B}/port_eh.o", P3_FLAGS + [f"-I{S}/p3"], None, ""))      # C++ exceptions for the generated functions
    lk = {t: link_syms.key(t) for t in targets}
    p3o = []
    for t, f in p3:
        d = link_syms.TARGETS[t]
        o = os.path.join(B, t, os.path.relpath(f, d)[:-2] + ".o")
        p3o.append(o)
        jobs.append((f, o, P3_FLAGS + [f"-I{d}", f"-I{S}/p3", f"-I{S}"], t, lk[t]))
    objs = [j[1] for j in jobs if not j[3]]                  # link order: rhost.o first (its hole heads .bss)
    jobs.sort(key=lambda j: -os.path.getsize(j[0]))          # compile the big ones first
    with concurrent.futures.ThreadPoolExecutor(J) as ex:
        res = list(ex.map(compile_one, jobs))
    errs = [r for r in res if r]
    if errs:
        raise SystemExit("\n".join(errs) + f"\nrhost build: {len(errs)} of {len(jobs)} files failed")
    if p3o:
        link_syms.write_asm(f"{B}/retail_syms.s", p3o)
        subprocess.run([CC, "-c", "-o", f"{B}/retail_syms.o", f"{B}/retail_syms.s"], check=True)
        objs += p3o + [f"{B}/retail_syms.o"]
    if "--product" in sys.argv:
        if len(targets) < len(link_syms.TARGETS) or not p3o:
            raise SystemExit("the product needs all of the port: emit.py for " + ", ".join(t for t in link_syms.TARGETS if t not in targets))
        return build_product(p3o, t0)
    exe = f"{B}/rhost.exe"
    h = hashlib.sha256(repr((LDF, LIBS, IMG_SIZE, CCID, fhash(f"{H}/rhost.x"))).encode())
    for o in objs:
        h.update(open(o, "rb").read())
    if os.path.exists(exe) and os.path.exists(exe + ".key") and open(exe + ".key").read() == h.hexdigest():
        os.utime(exe)
        print(f"rhost.exe is up to date ({len(jobs)} files checked in {time.time() - t0:.1f} s)")
        return
    open(f"{B}/objs.rsp", "w").write("\n".join(shlex.quote(o) for o in objs) + "\n")

    def link(pad):
        write(f"{B}/rh_pad.c", f"unsigned char rh_img_pad[{pad}] __attribute__((used, aligned(4096)));\n")
        subprocess.run([CC, "-c", "-o", f"{B}/rh_pad.o", f"{B}/rh_pad.c"], check=True)
        subprocess.run([CC] + LDF + ["-o", exe + ".new", f"@{B}/objs.rsp", f"{B}/rh_pad.o"] + LIBS, check=True)
        return img_size(exe + ".new")
    try:
        pad = int(open(f"{B}/pad").read())
    except (OSError, ValueError):
        pad = 4096
    for _ in range(4):
        now = link(pad)
        if now == IMG_SIZE:
            break
        pad += IMG_SIZE - now
        if pad <= 0:
            raise SystemExit(f"rhost.exe needs {IMG_SIZE - pad:#x} bytes of image > {IMG_SIZE:#x}: raise IMG_SIZE (and re-check the corpus)")
    else:
        raise SystemExit(f"rhost.exe: cannot pin SizeOfImage ({now:#x})")
    open(f"{B}/pad", "w").write(str(pad))
    nm = subprocess.run([CC.replace("gcc", "nm"), exe + ".new"], capture_output=True, text=True, check=True).stdout
    hole = int(re.search(r"^([0-9a-f]+) \w _g_retail_hole$", nm, re.M).group(1), 16)
    if hole > 0x400000 or hole + 0x5200000 < 0x05400000:
        raise SystemExit(f"rhost.exe: the retail hole is at {hole:#x}..{hole + 0x5200000:#x}: retail's modules cannot map")
    os.replace(exe + ".new", exe)
    open(exe + ".key", "w").write(h.hexdigest())
    print(f"built {exe}: {sum(r is None for r in res)} of {len(jobs)} files compiled ({len(p3)} p3), {time.time() - t0:.1f} s; "
          f"port std {std}, SizeOfImage {IMG_SIZE:#x} (pad {pad >> 10} KB), retail hole {hole:#x}..")


if __name__ == "__main__":
    main()
