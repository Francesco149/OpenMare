#!/usr/bin/env python3
"""link_syms.py — bind port objects (src/p3) to retail's address space.

  link_syms.py bind TARGET IN.o OUT.o      one object: see below (build.py runs it after each compile)
  link_syms.py asm OUT.s OBJ.o ..          the absolute symbols the bound objects use → assembly (.globl / .set)
  link_syms.py rows OUT.inc                every *rows.inc under src/p3 → one file for rh_port.c, checked
  link_syms.py key TARGET                  hash of what binding depends on (rows + symbol tables)

TARGETS: p3 (the exe, src/p3) and the game's DLLs, each a directory of its own with its own port_rows.inc / syms.tsv, all VAs
being those of rhost's fixed slots (rh_load.c). A DLL's rows are named TARGET__SYM everywhere outside its directory.

The contract: port code names every engine function, global and import slot by a C symbol. The symbol tables
(src/p3/syms.tsv + src/p3/manual/*syms.tsv: `symbol<TAB>va<TAB>kind`, kind = func | data | import) give the addresses.

EVERY reference to an engine function goes to retail's VA, also when the function is ported (even from the same file):
  - an excluded / bisected row is retail for every caller, port callers included, and a shadow's port phase runs retail
    callees, so a divergence names the function that is wrong, not its callers;
  - `&fn` stored into game state is the value retail stores.
A replaced function carries a jmp to the port at its VA, so the price is that one jmp. Hence `bind` rewrites the object:
  definition of a ported function   _sym / _sym@N / @sym@N  → _rhp_sym (what rh_port.c's row table names)
  reference to an engine symbol     (decorated likewise)    → __rt_XXXXXXXX (its VA), defined by `asm`
The renames also keep engine names (rand, malloc, sprintf ..) from capturing rhost's own C library calls.
An undefined symbol in no table and not in the compiler's runtime (RUNTIME, libgcc) = an error listing all of them."""
import glob
import hashlib
import os
import re
import struct
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
P3 = os.environ.get("OPENMARE_P3", os.path.join(ROOT, "src", "p3"))
TARGETS = {"p3": P3, **{t: os.path.join(ROOT, "src", t) for t in ("sgl", "archiver", "aim", "vto", "schnell")}}
if os.environ.get("OPENMARE_P3"):               # a test tree stands alone
    TARGETS = {"p3": P3}


def present():
    return [t for t, d in TARGETS.items() if glob.glob(os.path.join(d, "**", "*.c"), recursive=True)]


def public(t, sym):
    return sym if t == "p3" else f"{t}__{sym}"


ROW = re.compile(r"^\s*(PORT_ROW|PORT_ROW_C|PORT_ROW_TEST)\(\s*0x([0-9a-fA-F]+)\s*,\s*(\w+)\s*,\s*(\d+)\s*,\s*(PR_\w+)\s*\)", re.M)
RUNTIME = {"memcpy", "memmove", "memset", "memcmp",      # calls the compiler makes up: rhost's own C library
           "eh_frame", "eh_again", "eh_lost"}            # tools/port/rt/eh.c
FALLBACK = {"strcpy", "strcat", "strcmp", "strlen"}      # p3rt.h's inline-string builtins: ours when the module's table has none
KINDS = {"PR_VOID", "PR_I8", "PR_I16", "PR_I32", "PR_I64", "PR_F"}


def die(msg):
    sys.stderr.write(f"link_syms: {msg}\n")
    raise SystemExit(1)


def table_files(t="p3"):
    P3 = TARGETS[t]
    return [f for f in sorted(glob.glob(os.path.join(P3, "*syms.tsv"))) + sorted(glob.glob(os.path.join(P3, "manual", "*syms.tsv"))) if os.path.exists(f)]


def row_files(t="p3"):
    P3 = TARGETS[t]
    return [f for f in sorted(glob.glob(os.path.join(P3, "*rows.inc"))) + sorted(glob.glob(os.path.join(P3, "manual", "*rows.inc"))) if os.path.exists(f)]


def load_syms(t="p3"):
    syms = {}
    for f in table_files(t):
        for i, l in enumerate(open(f), 1):
            l = l.rstrip("\r\n")
            if not l or l.startswith("#") or l.startswith("symbol\t"):
                continue
            c = l.split("\t")
            if len(c) < 3:
                die(f"{f}:{i}: want symbol<TAB>va<TAB>kind")
            va = int(c[1], 16)
            if syms.setdefault(c[0], (va, c[2]))[0] != va:
                die(f"{f}:{i}: {c[0]} is {va:#x} here and {syms[c[0]][0]:#x} in an earlier table")
    return syms


def load_rows(t="p3"):
    """[(macro, va, sym, argbytes, kind, file)] — a VA (test rows aside) or a symbol listed twice is an error"""
    rows, va_of, seen = [], {}, {}
    for f in row_files(t):
        text = re.sub(r"/\*.*?\*/|//[^\n]*", "", open(f).read(), flags=re.S)
        for m in ROW.finditer(text):
            r = (m.group(1), int(m.group(2), 16), m.group(3), int(m.group(4)), m.group(5), f)
            if r[4] not in KINDS:
                die(f"{f}: {r[2]}: unknown return kind {r[4]}")
            if r[2] in seen:
                die(f"{r[2]} has two rows ({seen[r[2]]}, {f})")
            seen[r[2]] = f
            if r[0] != "PORT_ROW_TEST":
                if r[1] in va_of:
                    die(f"{r[1]:#x} has two rows: {va_of[r[1]]} and {r[2]} ({f})")
                va_of[r[1]] = r[2]
            rows.append(r)
    return rows


def key(t="p3"):
    h = hashlib.sha256(open(os.path.abspath(__file__), "rb").read())
    for f in table_files(t) + row_files(t):
        h.update(open(f, "rb").read())
    return h.hexdigest()


def undecorate(n):
    """COFF i386 name → (C name, @N or None)"""
    m = re.fullmatch(r"[_@](.+?)(?:@(\d+))?", n)
    return (m.group(1), int(m.group(2)) if m.group(2) else None) if m else (n, None)


def libgcc_names():
    cc = os.environ.get("RHOST_CC", "i686-w64-mingw32-gcc")
    cache = os.path.join(ROOT, "build", "rhost", "libgcc.syms")
    if not os.path.exists(cache):
        lib = subprocess.run([cc, "-print-libgcc-file-name"], capture_output=True, text=True, check=True).stdout.strip()
        out = subprocess.run([cc.replace("gcc", "nm"), "--defined-only", "-g", lib], capture_output=True, text=True).stdout
        names = {l.split()[-1] for l in out.splitlines() if len(l.split()) == 3}
        os.makedirs(os.path.dirname(cache), exist_ok=True)
        tmp = f"{cache}.{os.getpid()}"
        open(tmp, "w").write("\n".join(sorted(names)))
        os.replace(tmp, cache)
    return set(open(cache).read().split())


def bind(target, src, dst):
    syms, rows = load_syms(target), {r[2]: r for r in load_rows(target)}
    b = bytearray(open(src, "rb").read())
    mach, nsec, _, psym, nsym, opt, _ = struct.unpack_from("<HHIIIHH", b, 0)
    if mach != 0x14C:
        die(f"{src}: not an i386 COFF object")
    strs = bytearray(b[psym + 18 * nsym:])
    tab = bytearray(b[psym:psym + 18 * nsym])

    def name_at(i):
        raw = bytes(tab[18 * i:18 * i + 8])
        if raw[:4] == b"\0\0\0\0":
            o = struct.unpack_from("<I", raw, 4)[0]
            return strs[o:strs.index(0, o)].decode()
        return raw.rstrip(b"\0").decode()

    def name_bytes(n):
        e = n.encode()
        if len(e) <= 8:
            return e.ljust(8, b"\0")
        o = len(strs)
        strs.extend(e + b"\0")
        return struct.pack("<II", 0, o)

    moved, bad, extra, i, new = {}, [], bytearray(), 0, nsym
    row_sec, sec_syms = {}, []          # section → the row defined at its start; the section symbols
    rt = None
    while i < nsym:
        val, sec, typ, cls, naux = struct.unpack_from("<IhHBB", tab, 18 * i + 8)
        if cls == 3 and sec > 0 and val == 0 and naux:
            sec_syms.append((i, sec))
        if cls == 2:
            full = name_at(i)
            n, argn = undecorate(full)
            if sec > 0:
                r = rows.get(n)
                if r:
                    if argn is not None and full.startswith("_") and r[0] != "PORT_ROW_C" and argn != r[3]:
                        bad.append(f"{n}: its row says {r[3]} argument bytes, the definition is @{argn}")
                    tab[18 * i:18 * i + 8] = name_bytes("_rhp_" + public(target, n))
                    extra += name_bytes(f"__rt_{r[1]:08x}") + struct.pack("<IhHBB", 0, 0, 0x20, 2, 0)
                    moved[i] = new
                    row_sec[sec] = i
                    if val:
                        bad.append(f"{n}: not at the start of its section (-ffunction-sections is needed)")
                    new += 1
                elif n in syms and syms[n][1] == "func":
                    bad.append(f"{n}: defined here but it has no PORT_ROW")
            elif sec == 0:
                if n in RUNTIME:
                    pass
                elif n in syms or n in rows:
                    va = syms[n][0] if n in syms else rows[n][1]
                    tab[18 * i:18 * i + 8] = name_bytes(f"__rt_{va:08x}")
                    struct.pack_into("<I", tab, 18 * i + 8, 0)      # a "common" becomes a plain reference
                else:
                    if rt is None:
                        rt = libgcc_names()
                    if full not in rt and n not in FALLBACK:
                        bad.append(f"{n}: in no symbol table ({', '.join(os.path.relpath(f, ROOT) for f in table_files(target)) or 'none exists'})")
        i += 1 + naux
    if bad:
        die(f"{os.path.basename(src)}: {len(bad)} symbol(s) cannot be bound:\n  " + "\n  ".join(bad))
    # a call within the file goes through the SECTION symbol of the callee (.text$ini_lookup + 0), not through its own
    for i, sec in sec_syms:
        if sec in row_sec:
            moved[i] = (moved[row_sec[sec]], sec)
    if moved:
        for s in range(nsec):
            h = 20 + opt + 40 * s
            praw = struct.unpack_from("<I", b, h + 20)[0]
            prel, nrel, ch = struct.unpack_from("<I", b, h + 24)[0], struct.unpack_from("<H", b, h + 32)[0], struct.unpack_from("<I", b, h + 36)[0]
            first = 0
            if ch & 0x01000000 and nrel == 0xFFFF:
                nrel, first = struct.unpack_from("<I", b, prel)[0], 1
            for k in range(first, nrel):
                t = struct.unpack_from("<I", b, prel + 10 * k + 4)[0]
                if t not in moved:
                    continue
                to = moved[t]
                if isinstance(to, tuple):       # jump tables refer to their own section; an offset is a place inside the function
                    at = struct.unpack_from("<I", b, prel + 10 * k)[0]
                    if to[1] == s + 1:
                        continue
                    if struct.unpack_from("<I", b, praw + at)[0]:
                        if b[h:h + 5] == b".text" or ch & 0x20:
                            die(f"{src}: a reference into the middle of a row from another function (section {to[1]})")
                        continue                # .rdata: a jump table of that function
                    to = to[0]
                struct.pack_into("<I", b, prel + 10 * k + 4, to)
    struct.pack_into("<I", b, 12, new)
    struct.pack_into("<I", strs, 0, len(strs))
    tmp = f"{dst}.{os.getpid()}"
    open(tmp, "wb").write(bytes(b[:psym]) + bytes(tab) + bytes(extra) + bytes(strs))
    os.replace(tmp, dst)


def write_asm(out, objs):
    vas = set()
    for o in objs:
        vas |= set(re.findall(rb"__rt_([0-9a-f]{8})", open(o, "rb").read()))
    lines = ["# generated by tools/port/link_syms.py: retail's addresses as absolute symbols"]
    for v in sorted(vas):
        v = v.decode()
        lines += [f".globl __rt_{v}", f".set __rt_{v}, 0x{v}"]
    text = "\n".join(lines) + "\n"
    if not os.path.exists(out) or open(out).read() != text:
        open(out, "w").write(text)


def write_rows(out, targets):
    files = [f for t in targets for f in row_files(t)]
    text = "/* generated by tools/port/link_syms.py from " + (", ".join(os.path.relpath(f, ROOT) for f in files) or "nothing") + " */\n"
    rows = [(va, m, public(t, s), n, k) for t in targets for m, va, s, n, k, _ in load_rows(t)]
    text += "".join(f"{m}(0x{va:08x}, {s}, {n}, {k})\n" for va, m, s, n, k in sorted(rows))
    if not os.path.exists(out) or open(out).read() != text:
        open(out, "w").write(text)


if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) == 4 and a[0] == "bind":
        bind(a[1], a[2], a[3])
    elif len(a) >= 2 and a[0] == "asm":
        write_asm(a[1], a[2:])
    elif len(a) == 2 and a[0] == "rows":
        write_rows(a[1], present())
    elif len(a) == 2 and a[0] == "key":
        print(key(a[1]))
    else:
        raise SystemExit(__doc__)
