#!/usr/bin/env python3
"""check.py — the knowledge base kb/ is well-formed: run it after every edit (seconds).

  python3 tools/kb/check.py            all checks, exit 1 on an error
  python3 tools/kb/check.py --stats    counts per module too

types.h compiles with i686-w64-mingw32-gcc; every size / offset in layout.tsv holds; names.tsv: format, order, unique
names, known types (each data declaration and prototype compiles), no global inside another typed global; modules.tsv: a
partition of the code. With the IDA export present: every function VA exists there or is listed in not_in_ida.tsv."""
import argparse, bisect, collections, os, re, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
KB = os.path.join(ROOT, "kb")
EPHE = os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare")
CC = os.environ.get("KB_CC", "i686-w64-mingw32-gcc")
TEXT = (0x401000, 0x66a000)
IMAGE = (0x401000, 0x6f9000)
MAX_MODULE = 0xF000          # 60 KB of engine code
errors = []


def err(s):
    errors.append(s)


def table(name, header):
    rows = []
    with open(os.path.join(KB, name), encoding="utf-8") as f:
        first = f.readline().rstrip("\n").split("\t")
        if first != header:
            err(f"{name}: header {first} != {header}")
        for i, l in enumerate(f, 2):
            p = l.rstrip("\n").split("\t")
            if len(p) != len(header):
                err(f"{name}:{i}: {len(p)} columns")
                continue
            rows.append((i, p))
    return rows


def compile_c(src):
    """-> [(line, message)] of the errors"""
    with tempfile.TemporaryDirectory() as d:
        c = os.path.join(d, "kb.c")
        open(c, "w").write(src)
        r = subprocess.run([CC, "-std=gnu11", "-m32", "-fsyntax-only", "-Wall", "-Wno-unused", "-fmax-errors=0", "-I", KB, c],
                           capture_output=True, text=True)
        out = []
        for l in r.stderr.splitlines():
            m = re.match(r".*?([\w.]+):(\d+):\d+: (?:fatal )?(error|warning): (.*)", l)
            if m:
                out.append((m.group(1), int(m.group(2)), m.group(4)))
        if r.returncode and not out:
            out.append(("?", 0, r.stderr[:300]))
        return out


def data_decl(t, name):
    """'ship_t *[5]' + name -> C declaration"""
    m = re.match(r"^(.*?)((?:\[\w*\])*)$", t.strip())
    return f"extern {m.group(1).strip()} {name}{m.group(2)};"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stats", action="store_true")
    a = ap.parse_args()

    # modules
    mods = [(int(p[0], 16), int(p[1], 16), p[2]) for _, p in table("modules.tsv", ["va_start", "va_end", "module", "title", "doc"])]
    if mods[0][0] != TEXT[0] or mods[-1][1] != TEXT[1]:
        err("modules.tsv: does not cover the code")
    for x, y in zip(mods, mods[1:]):
        if x[1] != y[0]:
            err(f"modules.tsv: gap or overlap at {x[1]:x}")
    seen = set()
    for s, e, m in mods:
        if e <= s or not re.fullmatch(r"[a-z][a-z0-9_]*", m) or m in seen:
            err(f"modules.tsv: {m} at {s:x}")
        seen.add(m)
        if e - s > MAX_MODULE and not m.startswith(("lib_", "eh_")):
            err(f"modules.tsv: {m} has {(e - s) // 1024} KB")
    starts = [m[0] for m in mods]
    module_of = lambda va: mods[bisect.bisect_right(starts, va) - 1][2]

    # layout + types
    lay = table("layout.tsv", ["struct", "field", "offset", "size", "source"])
    src, where = ['#include "types.h"', "#define OFF(s, f) __builtin_offsetof(s, f)"], {}
    for i, (st, fl, off, size, _) in lay:
        off, size = int(off, 16), int(size, 16)
        if fl == "*":
            src.append(f'_Static_assert(sizeof({st}) == {size:#x}, "size");')
        else:
            src.append(f'_Static_assert(OFF({st}, {fl}) == {off:#x} && sizeof((({st} *)0)->{fl}) == {size:#x}, "offset");')
        where[len(src)] = f"layout.tsv:{i}: {st}.{fl}"
    for f, n, msg in compile_c("\n".join(src) + "\n"):
        err(f"{where.get(n, '') if f == 'kb.c' else 'types.h:%d' % n}: {msg}")
    sizes = {st: int(size, 16) for _, (st, fl, off, size, _) in lay if fl == "*"}
    sizes.update({"int8_t": 1, "uint8_t": 1, "char": 1, "int16_t": 2, "uint16_t": 2, "int32_t": 4, "uint32_t": 4, "float": 4, "double": 8})

    # names
    known = None
    p = os.path.join(EPHE, "decompiled-ida/p3/functions_ida.tsv")
    if os.path.exists(p):
        known = {int(l.split("\t", 1)[0], 16) for l in open(p, encoding="utf-8", errors="replace") if l[0] != "v"}
        known |= {int(q[0], 16) for _, q in table("not_in_ida.tsv", ["va", "evidence"])}
    names = table("names.tsv", ["va", "kind", "name", "module", "type", "doc"])
    last, uniq, src, where, extent = -1, {}, ['#include "types.h"'], {}, []
    cnt = collections.Counter()
    for i, (va, kind, name, mod, typ, doc) in names:
        w = f"names.tsv:{i}: {va} {name}"
        v = int(va, 16)
        if va != f"{v:x}" or v <= last:
            err(f"{w}: not sorted / not plain hex")
        last = v
        if kind not in ("func", "data") or not IMAGE[0] <= v < IMAGE[1]:
            err(f"{w}: kind / address")
        if not re.fullmatch(r"[a-z][a-z0-9_]*", name) or f"{v:x}" in name:
            err(f"{w}: name")
        if name in uniq:
            err(f"{w}: name also at {uniq[name]}")
        uniq[name] = va
        if not doc.strip():
            err(f"{w}: no doc")
        if kind == "func":
            if v >= TEXT[1] or mod != module_of(v):
                err(f"{w}: module {mod}")
            if known is not None and v not in known:
                err(f"{w}: no such function")
            if typ:
                if not re.search(rf"\b{name}\s*\(", typ):
                    err(f"{w}: the prototype names another function")
                src.append(typ.rstrip(";") + ";")
                where[len(src)] = w
        else:
            if typ:
                src.append(data_decl(typ, name))
                where[len(src)] = w
                b = typ.split("[")[0].strip()
                n = 1
                for x in re.findall(r"\[(\w*)\]", typ):
                    n *= int(x, 0) if x else 1
                extent.append((v, v + n * (4 if "*" in b else sizes.get(b, 1)), name))
        cnt[(mod, kind)] += 1
        cnt[kind] += 1
        cnt["guess"] += doc.rstrip().endswith("?")
        cnt["typed"] += bool(typ)
    for f, n, msg in compile_c("\n".join(src) + "\n"):
        err(f"{where.get(n, f)}: {msg}")
    end, owner = 0, ""
    vas = sorted((int(p[0], 16), p[2]) for _, p in names if p[1] == "data")
    ext = {v: (e, n) for v, e, n in extent}
    for v, n in vas:
        if v < end:
            err(f"names.tsv: {n} at {v:x} lies inside {owner}")
        if v in ext and ext[v][0] > end:
            end, owner = ext[v]
    tagged = set(re.findall(r"^typedef struct (\w+) \{", open(os.path.join(KB, "types.h")).read(), re.M))
    for t in tagged - set(sizes):
        err(f"types.h: {t} has no size line in layout.tsv")

    for e in errors[:80]:
        print("ERROR", e)
    if a.stats:
        for s, e, m in mods:
            print(f"  {s:x} {m:28s} {(e - s) // 1024:3d} KB  {cnt[(m, 'func')]:4d} functions")
    print(f"kb: {len(mods)} modules, {cnt['func']} functions, {cnt['data']} globals ({cnt['guess']} guesses, {cnt['typed']} with a type), "
          f"{len(sizes) - 9} records, {len(lay)} layout lines; {len(errors)} errors")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
