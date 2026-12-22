#!/usr/bin/env python3
"""lockstep.py — every generated port function against retail's machine code, in an x86 emulator, with no game state.

  python3 tools/port/lockstep.py run  --va VA[,VA..] | --module NAME[,..] | --all [-j N] [--force] [--runs N]
  python3 tools/port/lockstep.py show VA            the first divergence, both sides' last events, the C line
  python3 tools/port/lockstep.py changed OLD NEW    before a commit to emit.py: two emissions (emit.py --out DIR), the functions whose text differs,
                                                    both versions run, what got worse; exit 1 if anything did
  python3 tools/port/lockstep.py causes [-n N]      results.tsv grouped by kind of divergence
  python3 tools/port/lockstep.py blocks [--corpus BATCHDIR]   the code neither the emulator nor the recorded games ran, by function
  python3 tools/port/lockstep.py publish            this checkout's rows to the shared results
  python3 tools/port/lockstep.py plant [-n N]       plant small bugs in functions that pass; are they caught?
     common: [--target sgl|archiver|aim|vto|schnell]  a DLL instead of the exe    [--src DIR]  the generated sources (default: src/p3, or $OPENMARE_EPHE/lockstep/src while src/p3 has none)

How: tools/port/lockstep/engine.c drives Unicorn.  Memory is total: every address has contents, a function of (seed, address), shaped
into useful values (what the function compares with, object pointers, floats where it loads floats).  Calls out of the function are
answered by the harness, with invented results and side effects, the same for both sides.  Compared: the sequence of calls, their
arguments, `this`, the memory outside the frame at every call and at the return, the returned value, the popped bytes, the saved
registers, the x87 state, faults.  States that reach new blocks are kept; where a branch is missing, the compare in front of it is
traced back to the memory cell, argument or call result it read, and that is set to the value that turns the branch.

Results: results.tsv and evidence.json in the work directory, one per checkout ($OPENMARE_EPHE/lockstep-work/..; --work); one run at a time
holds it.  `publish` (or run --publish) copies the rows to $OPENMARE_EPHE/lockstep/results.tsv.  Evidence is keyed by the function's
retail bytes + port object code + engine, so an unchanged function is not run again.  Nothing of it is ever committed.  See tools/port/README.md.
"""
import argparse, collections, csv, fcntl, hashlib, json, os, pickle, re, shutil, struct, subprocess, sys, threading, time
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import memcap

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EPHE = os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare")
IDAS = os.environ.get("OPENMARE_IDA_LOCAL", os.path.join(EPHE, "decompiled-ida"))
IDA = os.path.join(IDAS, "p3")
TARGET, BASE, DELTA = "p3", 0x400000, 0                    # set by target(): the module, where it runs, how far that is from where it was linked
SHARED = os.path.join(EPHE, "lockstep")                    # the venv and what was published on purpose; no run writes here
SHARED_AT = SHARED                                         # a DLL's rows: a directory of their own in there
W = os.environ.get("LOCKSTEP_WORK") or os.path.join(EPHE, "lockstep-work", "%s-%s" % (os.path.basename(ROOT), hashlib.sha1(os.path.realpath(ROOT).encode()).hexdigest()[:6]))
EXE = os.environ.get("OPENMARE_P3_EXE", "/mnt/ephemeral/gog/Patrician 3/Patrician3.exe")
HERE = os.path.join(ROOT, "tools", "port", "lockstep")
UC = os.path.join(SHARED, "venv", "lib")
CC = "i686-w64-mingw32-gcc"
CFLAGS = ("-std=gnu11 -O2 -fwrapv -fwrapv-pointer -fno-strict-aliasing -fno-aggressive-loop-optimizations -fno-tree-pta -fno-delete-null-pointer-checks -mno-sse -mfpmath=387 -fexcess-precision=standard "
          "-frounding-math -fno-omit-frame-pointer -Wno-int-conversion -fwrapv-pointer").split()
# what makes interception reliable: a section per function, no call turned into a loop, no knowledge about a callee's body (noipa, below)
XFLAGS = "-w -ffunction-sections -fdata-sections -fno-optimize-sibling-calls -fno-asynchronous-unwind-tables -fmax-errors=0".split()
PORT_BASE = 0x6b3d0000
NATIVE = re.compile(r"^_*(ftol|allmul|alldiv|aulldiv|allrem|aullrem|allshl|allshr|aullshr|alloca_probe|chkstk|chkesp|EH_prolog|LeadUp\d|LeadDown\d|CopyUp\d?|CopyDown\d?|UnwindUp\d|UnwindDown\d|CopyUnwind\w+|TrailUp\d|TrailDown\d)(_\d+)?$")
STRFN = re.compile(r"^_*(memcpy|memmove|memset|memcmp|strlen|strcpy|strcat|strcmp|strncpy|strncmp|strncat|strchr|strrchr|strstr)(_\d+)?$")


class Lock:
    """one writer per directory; a second one refuses and names the first.  The kernel drops the lock when its holder dies"""
    def __init__(self, d, what):
        os.makedirs(d, exist_ok=True)
        self.f = open(os.path.join(d, "lock"), "a+")
        try:
            fcntl.flock(self.f, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            self.f.seek(0)
            sys.exit("%s is in use by %s\nUse another directory (--work DIR or $LOCKSTEP_WORK) or wait." % (d, self.f.read().strip() or "an unknown process"))
        self.f.truncate(0)
        self.f.write("pid %d, %s, from %s, since %s\n" % (os.getpid(), what, ROOT, time.strftime("%F %T")))
        self.f.flush()


def put_dir(path, fill):
    """a directory named after its contents: made aside, renamed into place, never changed again"""
    if not os.path.isdir(path):
        t = "%s.tmp%d" % (path, os.getpid())
        os.makedirs(t)
        fill(t)
        try:
            os.rename(t, path)
        except OSError:              # somebody else made the same one
            shutil.rmtree(t)
    return path


def sh(*a, **k):
    return subprocess.run(a, capture_output=True, text=True, **k)


# ---------------------------------------------------------------------------------------------------------------- what the engine knows
class Tok:
    """a type as the engine wants it: i4  f8  s12  p4:s120"""
    def __init__(self, T):
        self.T = T

    def one(self, i, ptr=True):
        if i is None or i < 0:
            return "i4"
        t = self.T[i]
        k, sz = t["k"], t["sz"]
        if t["s"] == "BOOL":
            return "b4"
        if k in ("int", "enum", "unk"):
            return "i%d" % sz if sz in (1, 2, 4, 8) else ("s%d" % sz if sz > 0 else "v0")
        if k == "bool":
            return "b%d" % (sz if sz > 0 else 1)
        if k == "flt":
            return "f%d" % sz
        if k in ("void", "func"):
            return "v0"
        if k in ("struct", "union"):
            return "s%d" % sz if sz > 0 else "v0"
        to = t["to"] if k == "ptr" else t["of"]
        if not ptr:
            return "p4"
        q = self.one(to, False)
        if k == "ptr" and to >= 0 and self.T[to]["k"] == "arr":
            q = "s%d" % self.T[to]["sz"] if self.T[to]["sz"] > 0 else self.one(self.T[to]["of"], False)
        return "p4:" + ("c1" if q == "i1" else q)

    def proto(self, ti, pop=None):
        t = self.T[ti] if ti is not None and ti >= 0 else None
        if t and t["k"] == "ptr":
            t = self.T[t["to"]] if t["to"] >= 0 else None
        if not t or t["k"] != "func":
            return None
        cc = t["cc"] & 0xf0
        cc = {0x60: 0x50}.get(cc, cc)
        ps = [self.one(a["t"]) for a in t["args"]]
        nreg = {0x80: 1, 0x70: 2}.get(cc, 0)
        sb = sum(max(1, (int(re.match(r"\w(\d+)", p).group(1)) + 3) // 4) * 4 for p in ps[nreg:])
        if pop is None:
            pop = sb if cc in (0x80, 0x50, 0x70) else 0
        return cc, max(pop, 0), self.one(t["ret"]), ps


def pstr(p):
    return "%x %d %s %d%s" % (p[0], p[1], p[2], len(p[3]), "".join(" " + x for x in p[3]))


def target(t):
    """a DLL instead of the exe: its own export, image, sources and work directory"""
    global TARGET, BASE, DELTA, IDA, EXE, W, SHARED_AT
    if t == "p3":
        return
    import emit
    import glob
    import spsolve
    fn = {"sgl": "ddraw_dll.dll", "archiver": "archiver.dll", "aim": "aim.dll", "vto": "vto.dll", "schnell": "schnelltransfer.dll"}[t]
    TARGET, IDA, W, SHARED_AT = t, os.path.join(IDAS, t), W + "-" + t, os.path.join(SHARED, t)
    EXE = next(p for p in sorted(glob.glob(os.path.join(os.path.dirname(EXE), "*"))) if os.path.basename(p).lower() == fn)
    base = spsolve.PE(EXE).base
    lo, to = emit.REBASE.get(t, (base, base))
    DELTA, BASE = to - lo, base + to - lo


def pe_sections():
    d = open(EXE, "rb").read()
    pe = struct.unpack_from("<I", d, 0x3c)[0]
    n, opt = struct.unpack_from("<H", d, pe + 6)[0], struct.unpack_from("<H", d, pe + 20)[0]
    out = []
    for i in range(n):
        o = pe + 24 + opt + 40 * i
        nm = d[o:o + 8].rstrip(b"\0").decode()
        vs, va, rs, ro = struct.unpack_from("<IIII", d, o + 8)
        out.append((nm, BASE + va, max(vs, rs), bytearray(d[ro:ro + rs])))
    return d, out


def relocate(d, img):
    """the image where the module runs: the addresses its relocation table names, moved"""
    pe = struct.unpack_from("<I", d, 0x3c)[0]
    p, n = struct.unpack_from("<II", d, pe + 24 + 96 + 8 * 5)
    n += p
    while DELTA and p < n:
        page, sz = struct.unpack_from("<II", img, p)
        if not sz:
            break
        for k in range(p + 8, p + sz, 2):
            e = struct.unpack_from("<H", img, k)[0]
            if e >> 12 == 3:
                a = page + (e & 0xfff)
                struct.pack_into("<I", img, a, (struct.unpack_from("<I", img, a)[0] + DELTA) & 0xffffffff)
        p += sz


def meta():
    """the directory with meta.txt, retail.img, info.pkl, made from the syntax trees and the exe, named after what it was made from"""
    src = [os.path.join(IDA, f) for f in ("ctree.jsonl", "ctypes.json", "cglobals.json")] + [EXE] + [f for f in (os.path.join(IDA, "pops.tsv"), os.path.join(IDA, "varargs.tsv"), os.path.join(IDA, "keeps.tsv"), os.path.join(IDA, "icalls.tsv"), os.path.join(IDA, "retuse.tsv")) if os.path.exists(f)]
    key = hashlib.sha1((repr([(f, os.path.getmtime(f), os.path.getsize(f)) for f in src]) + open(os.path.abspath(__file__)).read() + open(os.path.join(ROOT, "kb", "protos.tsv")).read()).encode()).hexdigest()[:12]
    d = put_dir(os.path.join(W, "meta-" + key), lambda t: make_meta(src, key, t))
    i = pickle.load(open(os.path.join(d, "info.pkl"), "rb"))
    i["dir"] = d
    return i


def read_bytes(F, trees, T, tk):
    """how many low bytes of each `int` argument a function reads: {va: [bytes per argument]}, over its locals and the functions it hands them on to.  A caller may
    leave the rest as it was: neither side is to be judged by it"""
    use, edges = collections.defaultdict(int), collections.defaultdict(set)
    pos = {va: {li: i for i, li in enumerate(r.get("argidx", []))} for va, r in F.items()}
    pars = {}
    for va, r in F.items():
        p = tk.proto(r.get("type", -1))
        pars[va] = p[3] if p else None

    def width(t):
        return T[t]["sz"] if t is not None and t >= 0 and T[t]["k"] in ("int", "enum", "unk", "bool") and T[t]["sz"] in (1, 2, 4) else 4

    def walk(n, va, w):                        # w: the bytes of this value that count, or ("v", ..) / ("a", ..): as many as there
        if not isinstance(n, list) or not n:
            return
        if not isinstance(n[0], str):
            for c in n:
                walk(c, va, 4)
            return
        op = n[0]

        def cut(k):
            return min(w, k) if isinstance(w, int) else (w if k >= 4 else k)      # (a name behind a cut: the cut alone is on the safe side)
        if op == "var":
            if isinstance(w, int):
                use["v", va, n[3]] = max(use["v", va, n[3]], w)
            else:
                edges[w].add(("v", va, n[3]))
        elif op == "cast":
            a = n[3]
            k = width(n[2]) if T[n[2]]["k"] in ("int", "enum", "unk") else 4
            inner = width(a[2]) if len(a) > 2 and isinstance(a[2], int) else 4
            walk(a, va, cut(k) if inner >= k else 4)
        elif op in ("add", "sub", "mul", "bor", "xor", "band", "neg", "bnot") and T[n[2]]["k"] in ("int", "enum", "unk"):
            for i, c in enumerate(n[3:]):
                o = n[4 - i] if op == "band" and len(n) > 4 else None
                m = o[3] if o and o[0] == "num" else None
                walk(c, va, cut(1) if m is not None and 0 <= m < 256 else cut(2) if m is not None and 0 <= m < 65536 else w)
        elif op == "asg":
            l = n[3]
            if l[0] == "var" and T[l[2]]["k"] in ("int", "enum", "unk") and width(l[2]) == 4:
                walk(n[4], va, ("v", va, l[3]))
                if isinstance(w, int):
                    use["v", va, l[3]] = max(use["v", va, l[3]], w if w != 9 else 0)
                else:
                    edges[w].add(("v", va, l[3]))
            else:
                walk(n[4], va, width(l[2]) if T[l[2]]["k"] in ("int", "enum", "unk") else 4)
                if l[0] == "call" and l[3][0] == "helper" and l[3][3] in ("LOWORD", "LOBYTE", "BYTE1", "HIWORD", "HIBYTE") and l[4][0][0] == "var":
                    pass                       # (a part of it is written, none read)
                elif l[0] != "var":
                    walk(l, va, 4)
        elif op == "call" and n[3][0] == "helper" and n[3][3] in ("LOWORD", "LOBYTE", "BYTE1"):
            walk(n[4][0], va, 1 if n[3][3] == "LOBYTE" else 2)
        elif op == "call":
            walk(n[3], va, 4)
            t = n[3][3] if n[3][0] == "obj" and n[3][3] in F else None
            ps = pars.get(t)
            for i, a in enumerate(n[4]):
                li = F[t]["argidx"][i] if ps and i < len(ps) and i < len(F[t].get("argidx", [])) and F[t].get("argidx") and t in has else None
                if li is None:
                    walk(a, va, 4)
                elif ps[i] in ("i1", "i2"):
                    walk(a, va, int(ps[i][1]))
                else:
                    walk(a, va, ("v", t, li) if ps[i] == "i4" else 4)
        elif op == "expr":                     # a statement: nobody takes its value
            walk(n[-1], va, 9) if isinstance(n[-1], list) and n[-1] and n[-1][0] == "asg" else [walk(c, va, 4) for c in n[1:]]
        else:
            for c in n[1:]:
                if isinstance(c, list):
                    walk(c, va, 4)
    has = {r["va"] for _b, _lv, r in trees}
    for b, _lv, r in trees:
        walk(b, r["va"], 4)
    # a name's count flows to what is assigned to it or passed as it
    todo = [k for k, v in use.items() if v]
    while todo:
        k = todo.pop()
        for x in edges.get(k, ()):
            if use[x] < use[k]:
                use[x] = use[k]
                todo.append(x)
    out = {}
    for _b, _lv, r in trees:
        va = r["va"]
        out[va] = [min(4, use["v", va, li]) for li in r.get("argidx", [])]
    return out


def make_meta(src, key, out):
    T = json.load(open(src[1]))
    g = json.load(open(src[2]))
    tk = Tok(T)
    d, secs = pe_sections()
    s = {x[0]: x for x in secs}
    hi = max((x[1] + x[2] + 0xfff) & ~0xfff for x in secs)
    img = bytearray(hi - BASE)
    img[:0x1000] = d[:0x1000]
    for nm, va, sz, b in secs:
        img[va - BASE:va - BASE + len(b)] = b
    relocate(d, img)
    open(os.path.join(out, "retail.img"), "wb").write(img)
    tx, da = s[".text"], s[".data"]
    end = max(x[1] + x[2] for x in secs if x[0].startswith(".data") or x[0] == "ASSEG")          # (hand-written code lies in the middle of the renderer's data)
    L = ["X %x %x %x %x %x %x" % (tx[1], tx[1] + tx[2], da[1], (end + 0xfff) & ~0xfff, hi, BASE)]
    import emit
    import spsolve
    db = object.__new__(emit.DB)
    db.dir, db.target, db.base, db.delta, db.T, db.F, db.pe = IDA, TARGET, BASE - DELTA, DELTA, T, {}, spsolve.PE(EXE)
    db.relocated()
    at = db.at
    g["globals"] = {"%x" % at(k): v for k, v in g["globals"].items()}
    g["imports"] = {"%x" % at(k): v for k, v in g["imports"].items()}
    funcs, sites = {}, {}

    def objsize(e, lv):
        n = 0
        while e[0] == "cast":
            e = e[3]
        if e[0] == "var" and lv[e[3]]["t"] >= 0 and T[lv[e[3]]["t"]]["k"] == "arr":       # the node itself may say pointer already
            return T[lv[e[3]]["t"]]["sz"]
        if e[0] == "ref":
            x, off = e[3], 0
            n = T[x[2]]["sz"] if x[2] >= 0 else 0
            while x[0] in ("memref", "idx"):
                if x[0] == "idx":
                    if x[4][0] != "num" or T[x[3][2]]["k"] != "arr":
                        return n
                    n = max(n, T[x[3][2]]["sz"] - x[4][3] * max(T[x[2]]["sz"], 0))
                x = x[3]
            return n if x[0] == "var" else 0
        return 0

    def walk(n, lv):
        if not isinstance(n, list):
            return
        if len(n) >= 8 and n[0] == "call" and n[3][0] != "helper" and n[1]:
            x, args = n[3], n[4]
            ft = n[6]
            direct = x[0] == "obj"
            if direct and x[3] in F:
                ft = F[x[3]].get("type", ft)
                if x[3] in db.keep:
                    args = [args[i] for i in db.keep[x[3]] if i < len(args)]
            elif not direct and x[2] >= 0:
                ft = x[2]
            p = tk.proto(ft) or tk.proto(n[6])
            if p:
                cc, pop, ret, ps = p
                ps = list(narrowed(x[3], ps) if direct else ps)
                va = [i for i, v in enumerate(n[5]) if v]
                if cc == 0x40:
                    for a in args[len(ps):]:
                        q = tk.one(a[2])
                        ps.append("f8" if q[0] == "f" else "i4" if q in ("i1", "i2") else q)
                    f4 = [i for i, a in enumerate(args) if i >= len(p[3]) and tk.one(a[2]) == "f4"]
                    if f4 and sum(max(1, (int(re.match(r"\w(\d+)", q).group(1)) + 3) // 4) * 4 for q in ps) - vabytes.get(n[1], 0) == 4 * len(f4):
                        for i in f4:                               # pushed as it stands in memory: no float to C (emit.py says the same)
                            ps[i] = "i4"
                for i, a in enumerate(args[:len(ps)]):
                    o = objsize(a, lv)
                    if o > 0:
                        ps[i] += "@%d" % o
                if n[1] not in sites:
                    sites[n[1]] = (cc, pop, ret, ps)
        for c in n:
            if isinstance(c, list):
                walk(c, lv)
    vabytes = {at(l.split("\t")[0]): int(l.split("\t")[1]) for f in src[4:] if f.endswith("varargs.tsv") for l in list(open(f))[1:]}
    F, trees = {}, []
    for l in open(src[0], encoding="utf-8"):
        r = json.loads(l)
        b = r.pop("body", None)
        if DELTA:
            r["va"] += DELTA
            r["chunks"] = [[x + DELTA, y + DELTA] for x, y in r["chunks"]]
            if b is not None:
                db.shift(b)
        F[r["va"]] = r
        if b is not None:
            trees.append((b, r["lvars"], r))
    db.F = F
    db.conventions()                           # register arguments the decompiler imagined: out here as in the C
    reads = read_bytes(F, trees, T, tk)

    def narrowed(va, ps):
        q = reads.get(va) if va not in db.retyped else None
        return [("i%d" % (1 if q[i] < 2 else 2)) if p == "i4" and 0 < q[i] <= 2 else p for i, p in enumerate(ps)] if q is not None and len(q) == len(ps) else ps
    for b, lv, _r in trees:
        walk(b, lv)
    # what no call site reads is a leftover in eax, not a result (tools/port/retuse.py; emit.py goes by the same table)
    unread = {at(r["va"]) for f in src if f.endswith("retuse.tsv") for r in csv.DictReader(open(f), delimiter="\t") if r["known"] == "1" and r["used"] == r["maybe"] == "0"}
    for va, r in sorted(F.items()):
        p = tk.proto(r.get("type", -1), r["argsize"]) or (0x30 if not r["argsize"] else 0x50, r["argsize"], "i4", ["i4"] * (r["argsize"] // 4))
        ch = r["chunks"]
        ch.sort(key=lambda c: c[0] != va)
        if va in unread and p[2][0] in "ibp":
            p = (p[0], p[1], "v0", p[3])
        p = (p[0], p[1], p[2], narrowed(va, p[3]))
        funcs[va] = {"name": r["name"], "chunks": ch, "proto": p}
        L.append("F %x %d %s %s %s" % (va, len(ch), " ".join("%x %x" % tuple(c) for c in ch), pstr(p), r["name"].replace(" ", "_")))
        lv = r.get("lvars", [])
        a0 = [lv[i]["stk"] for i in r.get("argidx", []) if "stk" in lv[i]]
        if a0:
            w = ["%d %d" % (v["stk"] - a0[0] + 4, max(T[v["t"]]["sz"] if v["t"] >= 0 else 0, v["w"])) for v in lv if "stk" in v and v["n"] != "retaddr"]
            L.append("V %x %s" % (va, " ".join(w[:64])))
        if NATIVE.match(r["name"]) or STRFN.match(r["name"]):      # run for real on both sides, not logged
            for a, b in ch:                                        # labels inside memcpy are functions of their own to IDA, and leave holes
                L.append("N %x %x" % (a, min([x for x in sorted(F) if x >= b][:1] + [b + 0x400])))
        o = va - BASE
        # `push ecx` in a prologue only makes room for a local: push the undefined edx instead, or `this` shows up in what nobody set
        q = o + (21 if re.match(rb"\x6a\xff\x68....\x64\xa1\0\0\0\0\x50\x64\x89\x25\0\0\0\0", img[o:o + 21], re.S) else 0)
        for n in range(r["frsize"] // 4):
            if img[q + n] != 0x51:
                break
            L.append("P %x" % (BASE + q + n))
        for a, b in ch:
            for m in re.finditer(rb"\x51(?:\x8d[\x44\x4c\x54\x5c\x6c\x74\x7c]\x24.)?\x8b\xcc", bytes(img[a - BASE:b - BASE]), re.S):
                L.append("H %x" % (a + m.start()))                 # room for an object passed by value
        if img[o] == 0xe9:
            t = va + 5 + struct.unpack_from("<i", img, o + 1)[0]
            if t in F and r["size"] <= 8:
                L.append("T %x %x" % (va, t))
    # what a call really pops, solved from the machine code (spsolve.py): retail's stack must not drift because a pointer's type is wrong.
    # The port pops by the type; where the two differ, that shows
    for f in src[4:]:                # callees written so that ecx / edx survive them: retail's caller goes on with it
        if f.endswith("keeps.tsv"):
            for r in csv.DictReader(open(f), delimiter="\t"):
                L += ["K %x %d" % (at(x), ("ecx" in r["keeps"]) + 2 * ("edx" in r["keeps"])) for x in r["sites"].split(",")]
    pops = {}
    slots, lost = collections.defaultdict(collections.Counter), {}
    ic = {at(r["site"]): [at(x) for x in r["targets"].split(",") if x] for f in src if f.endswith("icalls.tsv") for r in csv.DictReader(open(f), delimiter="\t")}
    for f in (f for f in src if f.endswith("pops.tsv")):
        for r in csv.DictReader(open(f), delimiter="\t"):
            if r["how"] != "guess" and r["pop"].lstrip("-").isdigit():
                ea = at(r["site"])
                pops[ea] = int(r["pop"])
                m = re.match(r"(this|\?|com) slot\+(\w+) n(\d+)", r["shape"] or "")
                if m and ea in sites:
                    slots[m.groups()][json.dumps(sites[ea])] += 1
                elif m:
                    lost[ea] = m.groups()
    # calls the tree does not show: the compiler wrote them twice, the decompiler merged them.  Prototype: of the one known target, else of the same slot elsewhere, else plain dwords
    for ea, sh in lost.items():
        p = {json.dumps(q): q for q in (tk.proto(F[t].get("type", -1)) for t in ic.get(ea, []) if t in F) if q}
        if len(p) == 1:
            sites[ea] = list(p.values())[0]
        elif slots.get(sh):
            sites[ea] = json.loads(slots[sh].most_common(1)[0][0])
        else:
            n = int(sh[2])
            sites[ea] = (0x80, 4 * n, "i4", ["p4:v0"] + ["i4"] * n) if sh[0] == "this" else (0x50 if pops[ea] else 0x30, pops[ea], "i4", ["i4"] * n)
    for ea, p in sorted(sites.items()):
        p = (p[0], pops.get(ea, p[1]), p[2], p[3])
        L.append("S %x %s" % (ea, pstr(p)))
    for k, v in sorted(g["imports"].items()):
        p = tk.proto(v["t"]) or (0, 0, "i4", [])
        L.append("I %s %s %s" % (k, pstr(p), v["n"]))
    # text in .data, which the tree may have put into the C as a constant: it is what it is
    for m in re.finditer(rb"(?<=\0)[\t\n\r\x20-\x7e]{4,}\0", bytes(img[da[1] - BASE:da[1] - BASE + len(da[3])])):
        L.append("Z %x %x" % (da[1] + m.start(), len(m.group(0))))
    for k, v in sorted(g["globals"].items()):
        t = tk.one(v["t"])
        if t[0] in "pf" and not v["code"] and v["t"] >= 0 and T[v["t"]]["k"] != "arr":
            L.append("G %s %s" % (k, t))
        if v["t"] >= 0 and T[v["t"]]["k"] == "arr" and T[v["t"]]["n"] > 1:
            L.append("A %s %x" % (k, T[v["t"]]["sz"]))
    # an import thunk (jmp [slot]) is the import
    slots = {int(k, 16): i for i, k in enumerate(sorted(g["imports"]))}
    for va, r in F.items():
        o = va - BASE
        if img[o:o + 2] == b"\xff\x25":
            t = struct.unpack_from("<I", img, o + 2)[0]
            if t in slots:
                L.append("T %x %x" % (va, 0x73c50000 + 16 * slots[t]))
    open(os.path.join(out, "meta.txt"), "w").write("\n".join(L) + "\n")
    rb = {va: hashlib.sha1(b"".join(bytes(img[a - BASE:b - BASE]) for a, b in f["chunks"])).hexdigest()[:16] for va, f in funcs.items()}
    i = {"key": key, "said": hashlib.sha1("\n".join(L).encode()).hexdigest()[:8], "funcs": funcs, "bytes": rb, "sites": sites}
    pickle.dump(i, open(os.path.join(out, "info.pkl"), "wb"))


# ---------------------------------------------------------------------------------------------------------------- the port's code
class Src:
    def __init__(self, d):
        self.d = d
        self.syms = {}
        for l in open(os.path.join(d, "syms.tsv")):
            p = l.split("\t")
            if len(p) >= 2 and p[0] != "symbol":
                self.syms[p[0]] = int(p[1], 16)
        H = {}
        h = hashlib.sha1(" ".join(CFLAGS + XFLAGS).encode())
        own = os.path.join(ROOT, "src", "p3")                      # hand-written headers live there, wherever the generated sources are
        for f in sorted({x for q in (d, own) for x in os.listdir(q)}):
            if f.endswith(".h"):
                s = open(os.path.join(own if os.path.exists(os.path.join(own, f)) and f not in ("types.gen.h", "globals.h", "funcs.h") else d, f), encoding="utf-8").read()
                if f == "funcs.h":       # a call may do anything to memory and registers, whatever gcc sees of the callee's body
                    s = re.sub(r"^(?=[A-Za-z].*\).*;)", "__attribute__((noipa)) ", s, flags=re.M)
                for q in re.findall(r'^#include "(\.\./[^"]+)"', s, re.M):      # kb/types.h, from wherever the sources are
                    k = os.path.join(ROOT, os.path.normpath(os.path.join("src/p3", q)))
                    s = s.replace('"%s"' % q, '"%s"' % k)
                    h.update(open(k, "rb").read())
                H[f] = s
                h.update(s.encode())
        self.hk = h.hexdigest()
        self.hdr = put_dir(os.path.join(W, "hdr-" + self.hk[:12]), lambda t: [open(os.path.join(t, f), "w", encoding="utf-8").write(x) for f, x in H.items()])
        self.mods = {}                   # module -> [(va, text)]
        self.where = {}
        for root, _, fs in os.walk(d):
            for f in sorted(fs):
                if not f.endswith(".c"):
                    continue
                s = open(os.path.join(root, f), encoding="utf-8").read()
                m = f[:-2]
                parts = re.split(r"^(?=/\* 0x[0-9a-f]+(?: |\*/))", s, flags=re.M)
                fl = [(int(re.match(r"/\* 0x([0-9a-f]+)", x).group(1), 16), x) for x in parts[1:]]
                self.mods[m] = (parts[0], fl)
                for i, (va, _t) in enumerate(fl):
                    self.where[va] = (m, i)

    def text(self, va):
        m, i = self.where[va]
        return self.mods[m][1][i][1]


PRE = '#include "globals.h"\n#include "funcs.h"\n\n'


def compile_unit(src, name, funcs, pre=PRE, g=False):
    """functions [(va, text)] -> object file; a function that does not compile is left out.  Returns (path, {va: error})"""
    od = os.path.join(W, "obj")
    os.makedirs(od, exist_ok=True)
    key = hashlib.sha1((src.hk + name + pre + "g%d" % g + "".join(t for _, t in funcs)).encode()).hexdigest()[:20]
    o = os.path.join(od, "%s.%s.o" % (name, key))
    if os.path.exists(o + ".err"):
        return o, {int(k): v for k, v in json.load(open(o + ".err")).items()}
    bad = {}
    for _ in range(8):
        c = "%s.%d.c" % (o[:-2], os.getpid())
        lines, start = pre.count("\n"), []
        with open(c, "w", encoding="utf-8") as f:
            f.write(pre)
            for va, t in funcs:
                if va in bad:
                    continue
                start.append((lines + 1, va))
                f.write(t if t.endswith("\n") else t + "\n")
                lines += t.count("\n") + (0 if t.endswith("\n") else 1)
        r = sh(CC, *CFLAGS, *XFLAGS, *(["-g"] if g else []), "-I", src.hdr, "-c", c, "-o", "%s.tmp%d" % (o, os.getpid()))
        if r.returncode == 0:
            break
        n = 0
        for m in re.finditer(r"^[^\n:]+\.c:(\d+):\d+: (?:fatal )?error: (.*)$", r.stderr, re.M):
            ln = int(m.group(1))
            va = next((v for s, v in reversed(start) if s <= ln), None)
            if va is not None and va not in bad:
                bad[va] = m.group(2)[:160]
                n += 1
        if not n and "fatal error" in r.stderr or n and not start:
            sys.exit(r.stderr[-600:])
        if not n:
            for va, _t in funcs:
                bad.setdefault(va, "compiler: " + r.stderr[-300:])
            break
    os.path.exists("%s.tmp%d" % (o, os.getpid())) and os.replace("%s.tmp%d" % (o, os.getpid()), o)
    json.dump(bad, open("%s.err%d" % (o, os.getpid()), "w"))
    os.replace("%s.err%d" % (o, os.getpid()), o + ".err")
    os.path.exists(c) and os.remove(c)
    if not g:
        for f in os.listdir(od):         # older builds of the same unit
            if f.startswith(name + ".") and key not in f:
                try:
                    os.remove(os.path.join(od, f))
                except OSError:
                    pass
    return o, bad


def helpers():
    """what gcc itself calls: block functions, 64-bit division, the stack probe"""
    o = os.path.join(W, "obj", "helpers.o")
    c = os.path.join(HERE, "helpers.c")
    if not os.path.exists(o) or os.path.getmtime(o) < os.path.getmtime(c):
        os.makedirs(os.path.dirname(o), exist_ok=True)
        r = sh(CC, "-O2", "-w", "-mno-sse", "-ffreestanding", "-fno-tree-loop-distribute-patterns", "-fno-asynchronous-unwind-tables", "-c", c, "-o", o + ".0.o")
        r = r if r.returncode else sh(CC, "-r", "-nostdlib", "-o", o, o + ".0.o", "-lgcc")
        if r.returncode:
            sys.exit(r.stderr)
    return o


class Coff:
    def __init__(self, path):
        d = self.d = open(path, "rb").read()
        _, ns, _, so, nsy, opt, _ = struct.unpack_from("<HHIIIHH", d, 0)
        st = so + 18 * nsy

        def name(b):
            if b[:4] == b"\0\0\0\0":
                q = st + struct.unpack_from("<I", b, 4)[0]
                return d[q:d.index(b"\0", q)].decode()
            return b.rstrip(b"\0").decode()
        self.sec = []
        for i in range(ns):
            o = 20 + opt + 40 * i
            nm = d[o:o + 8]
            if nm[:1] == b"/":
                q = st + int(nm[1:].rstrip(b"\0"))
                nm = d[q:d.index(b"\0", q)].decode()
            else:
                nm = nm.rstrip(b"\0").decode()
            _, _, sz, ro, rr, _, nr, _, fl = struct.unpack_from("<IIIIIIHHI", d, o + 8)
            if fl & 0x01000000:
                nr = struct.unpack_from("<I", d, rr)[0]
                rl = [struct.unpack_from("<IIH", d, rr + 10 * k) for k in range(1, nr)]
            else:
                rl = [struct.unpack_from("<IIH", d, rr + 10 * k) for k in range(nr)]
            self.sec.append((nm, d[ro:ro + sz] if ro else b"\0" * sz, rl, fl))
        self.sym = []
        i = 0
        while i < nsy:
            o = so + 18 * i
            v, s, t, c, a = struct.unpack_from("<IhHBB", d, o + 8)
            self.sym.append((name(d[o:o + 8]), v, s, c))
            self.sym += [None] * a
            i += 1 + a


def undecorate(n):
    if n[:1] in "_@":
        n = n[1:]
    return re.sub(r"@\d+$", "", n)


def link(src, objs, out):
    """a flat image at PORT_BASE; a symbol nobody defines is retail's.  Returns {va: (address, size, hash of the object code)}"""
    co = [Coff(o) for o in objs]
    at, place = 0x1000, {}
    for ci, c in enumerate(co):
        for si, (nm, b, rl, fl) in enumerate(c.sec):
            if nm.startswith((".text", ".rdata", ".data", ".bss")) and not nm.startswith(".rdata$zzz") and b:
                at = (at + 15) & ~15
                place[ci, si] = at
                at += len(b)
    img = bytearray(at + 16)
    glob = {}
    for ci, c in enumerate(co):
        for s in c.sym:
            if s and s[2] > 0 and s[3] == 2 and (ci, s[2] - 1) in place:
                glob.setdefault(s[0], PORT_BASE + place[ci, s[2] - 1] + s[1])
    res, miss = {}, collections.Counter()
    for ci, c in enumerate(co):
        defs = {}
        for s in c.sym:
            if s and s[2] > 0 and s[3] == 2:
                defs[s[2] - 1] = s[0]
        for si, (nm, b, rl, fl) in enumerate(c.sec):
            if (ci, si) not in place:
                continue
            p = place[ci, si]
            img[p:p + len(b)] = b
            h = hashlib.sha1(b)
            for (o, sy, ty) in rl:
                s = c.sym[sy]
                if s[2] > 0:
                    if (ci, s[2] - 1) not in place:
                        continue
                    v = PORT_BASE + place[ci, s[2] - 1] + s[1]
                    if c.sec[s[2] - 1][0].startswith((".rdata", ".data")):
                        h.update(c.sec[s[2] - 1][1] if len(c.sec[s[2] - 1][1]) < 4096 else c.sec[s[2] - 1][1][:4096])
                elif s[0] in glob:
                    v = glob[s[0]]
                else:
                    v = src.syms.get(undecorate(s[0]))
                    if v is None:
                        miss[s[0]] += 1
                        v = 0
                h.update(("%x %s %d" % (o, s[0], ty)).encode())
                a = struct.unpack_from("<I", img, p + o)[0]
                if ty == 6:
                    struct.pack_into("<I", img, p + o, (a + v) & 0xffffffff)
                elif ty == 20:
                    struct.pack_into("<I", img, p + o, (a + v - (PORT_BASE + p + o + 4)) & 0xffffffff)
            n = defs.get(si)
            if n and nm.startswith(".text"):
                va = src.syms.get(undecorate(n))
                if va:
                    res[va] = (PORT_BASE + p, len(b), h.hexdigest()[:16])
    if miss:
        print("link: undefined symbols:", dict(miss.most_common(12)), file=sys.stderr)
    tmp = "%s.%d" % (out, os.getpid())
    open(tmp, "wb").write(img)
    os.replace(tmp, out)
    with open(out + ".map", "w") as f:
        for va, (a, sz, _h) in sorted(res.items()):
            f.write("%x %x %d\n" % (va, a, sz))
        for (ci, si), p in sorted(place.items()):       # the port's own variables: it may write them, retail has none
            if co[ci].sec[si][0].startswith((".data", ".bss")):
                f.write("0 %x %d\n" % (PORT_BASE + p, len(co[ci].sec[si][1])))
    return res


BUILD = threading.Lock()


def engine():
    with BUILD:                      # threads of one process would write the same file aside
        return _engine()


def _engine():
    c = os.path.join(HERE, "engine.c")
    h = hashlib.sha1(open(c, "rb").read()).hexdigest()[:12]
    b = os.path.join(W, "engine-" + h)
    if not os.path.exists(b):
        import glob
        u = glob.glob(os.path.join(UC, "python3*", "site-packages", "unicorn"))
        if not u:
            sys.exit("no Unicorn: uv venv %s/venv && VIRTUAL_ENV=%s/venv uv pip install unicorn" % (SHARED, SHARED))
        r = sh("gcc", "-O2", "-g", "-w", c, "-I", os.path.join(u[0], "include"), "-o", "%s.tmp%d" % (b, os.getpid()), os.path.join(u[0], "lib", "libunicorn.a"), "-lcapstone", "-lpthread", "-lm")
        if r.returncode:
            sys.exit(r.stderr)
        os.replace("%s.tmp%d" % (b, os.getpid()), b)
    return b, h


# ---------------------------------------------------------------------------------------------------------------- running
def drive(info, image, vas, j, runs=None, progress=True, timeout=900, save=None):
    """j engines, each fed one address at a time; an engine that dies or hangs is replaced and its function marked"""
    b, _ = engine()
    q, res, lock, t0, again = collections.deque(vas), {}, threading.Lock(), time.time(), {}
    env = dict(os.environ, **({"LS_RUNS": str(runs)} if runs else {}))

    def worker():
        p = None
        while True:
            with lock:
                if not q:
                    break
                va = q.popleft()
            if p is not None and p.poll() is not None:       # it leaves when it has grown too big
                p = None
            if p is None:
                p = subprocess.Popen([b, info["dir"], image], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, env=env)
            tm = threading.Timer(timeout, p.kill)
            tm.start()
            try:
                p.stdin.write("%x\n" % va)
                p.stdin.flush()
                l = p.stdout.readline()
            except OSError:
                l = ""
            tm.cancel()
            if not l and p.wait() == 0 and again.get(va, 0) < 5:      # it had just left
                again[va] = again.get(va, 0) + 1
                with lock:
                    q.append(va)
                p = None
                continue
            if l:
                r = json.loads(l)
            else:
                p.wait()
                r = {"va": va, "verdict": "unsupported", "why": "engine %s" % ("timed out" if p.returncode == -9 else "died (%d)" % p.returncode)}
                p = None
            with lock:
                res[va] = r
                if progress and len(res) % 250 == 0:
                    c = collections.Counter(x["verdict"] for x in res.values())
                    print("%5d / %d  %4.0f s  %s" % (len(res), len(vas), time.time() - t0, dict(c)), flush=True)
                    if save and len(res) % 1000 == 0:
                        save(dict(res))
        if p:
            p.stdin.close()
            p.wait()
    th = [threading.Thread(target=worker) for _ in range(j)]
    [t.start() for t in th]
    [t.join() for t in th]
    return res


def modmap(src):
    return {va: m for m, (_, fl) in src.mods.items() for va, _t in fl}


def merge(res, info, src, ek, d=None):
    """add rows to the evidence in directory d (its lock is held); what is not in `res` stays.  results.tsv = the evidence as a table"""
    d = d or W
    ep = os.path.join(d, "evidence.json")
    ev = json.load(open(ep)) if os.path.exists(ep) else {}
    ev.update({"%x" % va: dict(r, engine=r.get("engine", ek), root=r.get("root", ROOT)) for va, r in res.items()})
    mm = modmap(src)

    def write(fn, f):
        t = "%s.tmp%d" % (os.path.join(d, fn), os.getpid())
        with open(t, "w") as o:
            f(o)
        os.replace(t, os.path.join(d, fn))

    def table(f):
        f.write("va\tname\tmodule\tverdict\truns\tblocks_hit\tblocks\tkind\tretail_pc\tport_pc\tfirst_mismatch\tinsn\tengine\tmasked\tundef\n")
        for k in sorted(ev, key=lambda x: int(x, 16)):
            r, va = ev[k], int(k, 16)
            if va not in src.where:          # held back or gone from the sources since: says nothing about them
                continue
            f.write("\t".join(str(x) for x in (k, info["funcs"].get(va, {}).get("name", "?"), mm.get(va, "?"), r["verdict"], r.get("runs", 0), r.get("hit", 0), r.get("total", 0), r.get("kind", ""),
                    "%x" % r.get("rpc", 0), "%x" % r.get("ppc", 0), r.get("text") or r.get("why", ""), r.get("insn", ""), r["engine"], "%d/%d" % (r.get("undefp", 0), r.get("pass", 0)), r.get("undef", 0))) + "\n")
    write("evidence.json", lambda f: json.dump(ev, f))
    write("results.tsv", table)
    return ev


def cmd_publish(a, info=None, src=None):
    """copy this directory's rows of the present engine to $OPENMARE_EPHE/lockstep, over the rows of the same functions there"""
    info, src = info or meta(), src or Src(a.src)
    ek = engine()[1]
    rows = {int(k, 16): r for k, r in json.load(open(os.path.join(W, "evidence.json"))).items() if r.get("engine") == ek and int(k, 16) in src.where}
    lk = Lock(SHARED_AT, "lockstep.py publish")
    merge(rows, info, src, ek, SHARED_AT)
    print("published %d rows to %s/results.tsv" % (len(rows), SHARED_AT))
    del lk


def summary(rs):
    c = collections.Counter(r["verdict"] for r in rs)
    h, t = sum(r.get("hit", 0) for r in rs), sum(r.get("total", 0) for r in rs)
    print("verdicts:", dict(c.most_common()), "| blocks %d / %d = %.1f %% | runs %d" % (h, t, 100.0 * h / max(t, 1), sum(r.get("runs", 0) for r in rs)))
    k = collections.Counter(r["kind"] for r in rs if r["verdict"] == "mismatch")
    if k:
        print("mismatches:", dict(k.most_common()))
    k = collections.Counter(re.sub(r"[0-9a-f]{5,8}", "#", r.get("why", "?")) for r in rs if r["verdict"] == "unsupported")
    if k:
        print("unsupported:", dict(k.most_common(8)))


def cmd_run(a):
    lk = Lock(W, "lockstep.py " + " ".join(sys.argv[1:]))
    info, src = meta(), Src(a.src)
    for f in os.listdir(W):                                       # made from what is no longer there
        if f.startswith(("meta-", "hdr-")) and f not in (os.path.basename(info["dir"]), os.path.basename(src.hdr)) and time.time() - os.path.getmtime(os.path.join(W, f)) > 86400:
            shutil.rmtree(os.path.join(W, f))
    if a.va:
        vas = [int(x, 16) for x in a.va.split(",")]
        miss = [v for v in vas if v not in src.where]
        if miss:
            sys.exit("not in the generated sources: " + " ".join("%x" % v for v in miss))
    elif a.module:
        vas = [va for m in a.module.split(",") for va, _t in src.mods[m][1]]
    else:
        vas = sorted(src.where)
    if a.limit:
        vas = vas[:a.limit]
    if len(vas) <= 40 and not a.module:
        units = [("quick%d" % os.getpid(), [(v, src.text(v)) for v in vas])]
    else:
        units = [(m, src.mods[m][1]) for m in sorted({src.where[v][0] for v in vas})]
    t0 = time.time()
    with ThreadPoolExecutor(a.j) as ex:
        objs = list(ex.map(lambda u: compile_unit(src, u[0], u[1]), units))
    bad = {k: v for _, b in objs for k, v in b.items()}
    image = os.path.join(W, "port%d.img" % os.getpid())
    try:
        L = link(src, [helpers()] + [o for o, _ in objs if os.path.exists(o)], image)
        ek = engine()[1]
        keys = {va: "%s %s %s %s %s" % (info["bytes"].get(va), L[va][2] if va in L else "-", ek, info["said"], a.runs or "") for va in vas}
        ep = os.path.join(W, "evidence.json")
        old = json.load(open(ep)) if os.path.exists(ep) and not a.force else {}
        todo = [va for va in vas if old.get("%x" % va, {}).get("key") != keys[va]]
        if len(vas) > 40:
            print("%d functions compiled and linked in %.0f s (%d do not compile); %d to run" % (len(L), time.time() - t0, len(bad), len(todo)), flush=True)
        # the big ones first, so that the last minutes are not one engine's
        todo.sort(key=lambda v: -sum(b - c for c, b in info["funcs"].get(v, {"chunks": []})["chunks"]))
        def save(rs):
            for v, x in rs.items():
                x["key"] = keys[v]
            merge(rs, info, src, ek)
        res = drive(info, image, [v for v in todo if v not in bad], a.j, a.runs, save=save)
        for v in todo:
            if v in bad:
                res[v] = {"va": v, "verdict": "unsupported", "why": "does not compile: " + bad[v]}
            res[v]["key"] = keys[v]
    finally:
        for f in (image, image + ".map"):
            os.path.exists(f) and os.remove(f)
        if units and units[0][0].startswith("quick"):
            for f in os.listdir(os.path.join(W, "obj")):
                f.startswith(units[0][0]) and os.remove(os.path.join(W, "obj", f))
    ev = merge(res, info, src, ek)
    if a.publish:
        cmd_publish(a, info, src)
    if len(vas) <= 40:
        for v in vas:
            r = ev["%x" % v]
            print("%x %s: %s  runs %d  blocks %d/%d  %s %s" % (v, info["funcs"][v]["name"], r["verdict"], r.get("runs", 0), r.get("hit", 0), r.get("total", 0), r.get("kind", ""), r.get("text") or r.get("why", "")))
    print("%.0f s." % (time.time() - t0), end=" ")
    summary([ev["%x" % v] for v in vas])


class Build:
    """these functions as src has them, compiled and linked aside; nothing is recorded"""
    def __init__(self, src, vas, j):
        self.tag = "judge%d_%s" % (os.getpid(), hashlib.sha1((src.d + src.hk).encode()).hexdigest()[:6])
        units = [("%s_%d" % (self.tag, i), [(v, src.text(v)) for v in vas[i:i + 60]]) for i in range(0, len(vas), 60)]
        self.image = os.path.join(W, self.tag + ".img")
        with ThreadPoolExecutor(j) as ex:
            objs = list(ex.map(lambda u: compile_unit(src, u[0], u[1]), units))
        self.bad = {k: v for _, b in objs for k, v in b.items()}
        self.code = {v: x[2] for v, x in link(src, [helpers()] + [o for o, _ in objs if os.path.exists(o)], self.image).items()}

    def run(self, info, vas, j, runs):
        res = drive(info, self.image, [v for v in vas if v not in self.bad], j, runs, progress=False)
        res.update({v: {"va": v, "verdict": "unsupported", "why": "does not compile: " + self.bad[v]} for v in vas if v in self.bad})
        return res

    def close(self):
        for f in os.listdir(os.path.join(W, "obj")):
            f.startswith(self.tag) and os.remove(os.path.join(W, "obj", f))
        for f in (self.image, self.image + ".map"):
            os.path.exists(f) and os.remove(f)


def cmd_changed(a):
    """before a commit to emit.py: run the functions whose text differs between two emissions, both versions, and say what got worse"""
    old, new = Src(a.old), Src(a.new)
    info = meta()
    com = [v for v in new.where if v in old.where]
    vas = sorted(v for v in com if old.text(v) != new.text(v))
    gone, more = sorted(set(old.where) - set(new.where)), sorted(set(new.where) - set(old.where))
    for f in ("types.gen.h", "globals.h", "funcs.h"):
        x, y = (open(os.path.join(d, f), encoding="utf-8").read() for d in (a.old, a.new))
        if x != y:
            print("%s differs as well: functions that use it with the same text are not run here (run --all does)" % f)
    print("%d functions with another text, %d new, %d gone" % (len(vas), len(more), len(gone)))
    if not vas and not more:
        return
    bo, bn = Build(old, vas, a.j), Build(new, vas + more, a.j)
    try:
        vas = [v for v in vas if bo.code.get(v) != bn.code.get(v) or v in bo.bad or v in bn.bad]
        print("%d of them compile to other code: run" % len(vas), flush=True)
        A, B = bo.run(info, vas, a.j, a.runs), bn.run(info, vas + more, a.j, a.runs)
    finally:
        bo.close()
        bn.close()
    rank = {"pass": 0, "undefined-data": 1, "unsupported": 2, "mismatch": 3}
    tab, worse = collections.Counter(), []
    for v in vas + more:
        x, y = A.get(v, {"verdict": "(new)"}), B[v]
        tab[x["verdict"], y["verdict"]] += 1
        # fewer blocks with the same verdict: something no longer gets where it got
        if rank[y["verdict"]] > rank.get(x["verdict"], 0) or x["verdict"] == y["verdict"] == "pass" and y["hit"] < x["hit"] - 1:
            worse.append((v, x, y))
    for (x, y), n in sorted(tab.items(), key=lambda q: -q[1]):
        print("  %5d  %s -> %s" % (n, x, y))
    for v, x, y in worse:
        print("WORSE %x %s: %s %s/%s -> %s %s/%s  %s" % (v, info["funcs"].get(v, {}).get("name", "?"), x["verdict"], x.get("hit", 0), x.get("total", 0), y["verdict"], y.get("hit", 0), y.get("total", 0), y.get("text") or y.get("why", "")))
    print("%d worse" % len(worse))
    sys.exit(1 if worse else 0)


def cmd_show(a):
    info, src = meta(), Src(a.src)
    va = int(a.what, 16)
    text = src.text(va)
    o, bad = compile_unit(src, "show%d" % os.getpid(), [(va, text)], g=True)
    try:
        if bad:
            sys.exit("does not compile: " + bad[va])
        image = os.path.join(W, "port%d.img" % os.getpid())
        L = link(src, [helpers(), o], image)
        env = dict(os.environ, **({"LS_RUNS": str(a.runs)} if a.runs else {}))
        r = subprocess.run([engine()[0], info["dir"], image, "2" if a.l else "1"], input="%x\n" % va, capture_output=True, text=True, env=env)
        out = r.stdout.strip().split("\n")
        res = json.loads(out[-1]) if out[-1:] and out[-1].startswith("{") else {}
        R, P = [l[2:] for l in out if l.startswith("R ")], [l[2:] for l in out if l.startswith("P ")]
        secs = Coff(o)
        line = {}

        def where(pc):
            if not L[va][0] <= pc < L[va][0] + L[va][1]:
                return ""
            if pc not in line:
                q = sh("i686-w64-mingw32-addr2line", "-j", next(s[0] for i, s in enumerate(secs.sec) if s[0].startswith(".text$")), "-e", o, "%x" % (pc - L[va][0]))
                m = re.search(r":(\d+)", q.stdout)
                line[pc] = int(m.group(1)) - PRE.count("\n") if m else 0
            return line[pc]
        P = [re.sub(r"^([0-9a-f]{8})", lambda m: "%s L%-4s" % (m.group(1), where(int(m.group(1), 16) - (1 if "call" in l else 0))), l) for l in P]
        N = a.n
        w = 76
        import itertools
        print("%-*s | %s" % (w, "RETAIL", "PORT"))
        # aligned at the end: the port stops where it differs; retail goes on
        ne = res.get("event", 0)

        def cut(X):
            c, i = -1, 0
            for i, l in enumerate(X):
                if re.search(r"  call |return eax", l):
                    c += 1
                    if c == ne:
                        break
            return X[max(0, i - N):i + 1]
        for x, y in itertools.zip_longest(cut(R), cut(P), fillvalue=""):
            print("%-*s | %s" % (w, x[:w], y[:110]))
        for l in out:
            if l.startswith("=="):
                print(l)
        if res.get("kind"):
            print("retail %x: %s" % (res["rpc"], res.get("insn", "")))
            if res["rpc"]:
                k = sh("objdump", "-d", "-Mintel", "--no-show-raw-insn", "--start-address=%#x" % (res["rpc"] - 24), "--stop-address=%#x" % (res["rpc"] + 12), EXE).stdout.split("\n")[7:] if not DELTA else []
                print("\n".join("    " + x.strip() for x in k if x.strip()))
            ln = where(res["ppc"] - (1 if res["kind"] in ("call-arg", "call-target", "frame-object", "extra-call", "frame-uninit") else 0)) if res["ppc"] else ""
            print("port %x, line %s:" % (res["ppc"], ln))
            T = text.split("\n")
            for i in range(max(0, (ln or 1) - 5), min(len(T), (ln or 1) + 4)):
                print("  %s %4d  %s" % (">" if i + 1 == ln else " ", i + 1, T[i][:170]))
            if res.get("portundef"):
                print("the port's result changes with the contents of undefined locals")
        print({k: v for k, v in res.items() if k not in ("text", "miss")})
        if r.returncode:
            print("engine:", r.returncode, r.stderr[-300:])
        if os.environ.get("LS_DBG"):
            print(r.stderr[:3000])
        if a.c:
            print(text)
    finally:
        for f in os.listdir(os.path.join(W, "obj")):
            f.startswith("show%d." % os.getpid()) and os.remove(os.path.join(W, "obj", f))
        for f in ("port%d.img" % os.getpid(), "port%d.img.map" % os.getpid()):
            os.path.exists(os.path.join(W, f)) and os.remove(os.path.join(W, f))


def cmd_causes(a):
    rows = list(csv.DictReader(open(os.path.join(W, "results.tsv")), delimiter="\t", quoting=csv.QUOTE_NONE))
    g = collections.defaultdict(list)
    ek = engine()[1]
    old = sum(r["engine"] != ek for r in rows)
    if old:
        print("%d rows of an older engine left out" % old)
    rows = [r for r in rows if r["engine"] == ek]
    for r in rows:
        if r["verdict"] == "mismatch":
            t = re.sub(r"\b[0-9a-f]{5,8}\b", "#", r["first_mismatch"])
            t = re.sub(r"(retail|port|calls|returns) \S+( \(#\))?", r"\1 .", t)
            t = re.sub(r"call \d+ to \S+", "call to .", t)
            t = re.sub(r"dword \d+|argument \d+|\+\d+|\(\S+\) and the port", ".", t)
            g[r["kind"], t[:110]].append(r)
    for (k, t), v in sorted(g.items(), key=lambda x: -len(x[1]))[:a.n]:
        print("%4d  %-14s %s\n      %s" % (len(v), k, t, " ".join(r["va"] for r in v[:10])))


def cmd_blocks(a):
    """code no proof has run: blocks the emulator did not reach (or whose function does not pass), less those a coverage batch saw in the recorded games and the functions nothing can reach"""
    info, src = meta(), Src(a.src)
    ev = json.load(open(os.path.join(W, "evidence.json")))
    size = lambda va: sum(e - s for s, e in info["funcs"][va]["chunks"])
    seen = set()
    for b in a.corpus or []:
        for root, _, fs in os.walk(b):
            if "coverage.txt" in fs:
                seen |= {int(l.split()[0], 16) for l in open(os.path.join(root, "coverage.txt")) if l.strip()}
    import dead
    mm, rows, traps, total, gone, unreachable = modmap(src), [], set(), 0, dead.dead(TARGET), 0
    ranges = dead.dead_code(TARGET)
    for va in sorted(src.where):
        r = ev.get("%x" % va)
        total += r["bytes"] if r and "bytes" in r else size(va)
        bl = list(zip(r["miss"][::2], r["miss"][1::2])) if r and "bytes" in r else [(va, size(va))]
        traps |= {x for x, _n in bl}
        left = [(x, n) for x, n in bl if x not in seen]
        never = [(x, n) for x, n in left if any(lo <= x < hi for lo, hi in ranges)]
        unreachable += sum(n for _x, n in never)
        left = [x for x in left if x not in never]
        if va in gone:
            unreachable += sum(n for _x, n in left)
            left = []
        rows.append((sum(n for _x, n in left), sum(n for _x, n in bl), va, r["verdict"] if r else "not run", left))
    print("%d functions nothing can reach (dead.py); with the dead code inside others %d of the bytes nobody ran; not counted below as unproven" % (sum(va in gone for va in src.where), unreachable))
    print("%d bytes in blocks; not proven by the emulator %d (%.1f %%), nor run by the recorded games %d (%.1f %%)" % (
        total, sum(x[1] for x in rows), 100.0 * sum(x[1] for x in rows) / total, sum(x[0] for x in rows), 100.0 * sum(x[0] for x in rows) / total))
    p = os.path.join(W, "blocks.txt")              # rhost.py coverage --list
    open(p, "w").write("".join("%x\n" % x for x in sorted(traps)))
    with open(os.path.join(W, "blocks.tsv"), "w") as f:
        f.write("unproven_bytes\tnot_emulated\tva\tname\tmodule\tverdict\tblocks\n")
        for u, n, va, v, left in sorted(rows, key=lambda x: (-x[0], x[2])):
            if n:
                f.write("%d\t%d\t%x\t%s\t%s\t%s\t%s\n" % (u, n, va, info["funcs"][va]["name"], mm[va], v, " ".join("%x+%x" % x for x in left)))
    for u, n, va, v, left in sorted(rows, key=lambda x: (-x[0], x[2]))[:a.n]:
        print("%6d  %x %-34s %-20s %s" % (u, va, info["funcs"][va]["name"][:34], mm[va][:20], v))
    print("%d blocks to trap: %s (rhost.py coverage --list); all functions: blocks.tsv beside it" % (len(traps), p))


# ---------------------------------------------------------------------------------------------------------------- planted bugs
def mutants(text):
    """(kind, mutated text) of one function: one small, plausible translation bug each"""
    h = text.index("\n{\n")
    head, body = text[:h], text[h:]
    out = []

    def sub(kind, rx, rp, nth=0):
        ms = list(re.finditer(rx, body))
        for m in ms[nth:nth + 1]:
            out.append((kind, head + body[:m.start()] + (rp(m) if callable(rp) else m.expand(rp)) + body[m.end():]))
    sub("< for <=", r"(?<=\w|\)) <= (?=[\w(])", " < ")
    sub("<= for <", r"(?<=\w|\)) < (?=[\w(])", " <= ")
    sub("> for >=", r"(?<=\w|\)) >= (?=[\w(])", " > ")
    sub("== flipped", r"(?<=\w|\)) == (?=[\w(])", " != ")
    sub("signed compare", r"\((\w+) (<|>|<=|>=) (\w+)\)", r"((uint32_t)\1 \2 (uint32_t)\3)")
    sub("cast signedness", r"\(uint(8|16)_t\)", r"(int\1_t)")
    sub("cast dropped", r"= \(u?int(?:8|16)_t\)(?=[\w(])", "= ")
    sub("offset", r"\+ (\d+)\)(?=;| [=)])", lambda_plus)
    sub("index", r"(?<=[\w)])(?<!pad_end)\[(\d+)\](?!;)", lambda_idx)          # not in a declaration
    sub("deref width", r"\*\(uint16_t \*\)", "*(uint8_t *)")
    sub("deref sign", r"\*\(uint16_t \*\)", "*(int16_t *)")
    sub("args swapped", r"(\w+)\((\w+), (\w+)\);", r"\1(\3, \2);")
    sub("this changed", r"(\w+)\((this)([,)])", r"\1((void *)((char *)this + 4)\3")
    sub("float rounded", r"= (\(?[^=;{}]*\w\)? \* [^=;{}]*\w\)?);", r"= (float)(\1);") if "float" in text or "double" in text else None
    sub("shift signedness", r"(\w+) >> (\d+)", r"(uint32_t)\1 >> \2")
    sub("statement lost", r"\n    \*[^\n]* = [^\n]*;(?=\n)", "\n    ;")
    sub("constant", r"= (\d+);", lambda_const)
    sub("operator", r"(?<=\w) \+ (?=\w)", " - ")
    return [x for x in out if x[1] != text]


def cmd_plant(a):
    import random
    info, src = meta(), Src(a.src)
    ev = json.load(open(os.path.join(W, "evidence.json")))
    rnd = random.Random(a.seed)
    ok = [int(k, 16) for k, r in ev.items() if r["verdict"] == "pass" and r["hit"] == r["total"] and r["total"] >= 3 and int(k, 16) in src.where]
    rnd.shuffle(ok)
    per, picked = collections.Counter(), []
    for va in ok:
        for kind, t in mutants(src.text(va)):
            if per[kind] < a.per:
                per[kind] += 1
                picked.append((va, kind, t))
        if len(picked) >= a.n:
            break
    picked = picked[:a.n]
    # the same bytes = not a bug: compare the object code with the original's
    caught, same, missed, nc = [], [], [], []
    vas = []

    def one(i):
        va, kind, t = picked[i]
        o0, _ = compile_unit(src, "plantA%d_%d" % (os.getpid(), i), [(va, src.text(va))])
        o1, bad = compile_unit(src, "plantB%d_%d" % (os.getpid(), i), [(va, t)])
        if bad:
            return "does not compile", None
        im = os.path.join(W, "plant%d_%d.img" % (os.getpid(), i))
        h0 = link(src, [helpers(), o0], im)[va][2]
        h1 = link(src, [helpers(), o1], im)[va][2]
        if h0 == h1:
            r = "no change in the code", None
        else:
            x = drive(info, im, [va], 1, progress=False)[va]
            r = x["verdict"], x
        for f in (im, im + ".map"):
            os.remove(f)
        return r
    with ThreadPoolExecutor(a.j) as ex:
        rs = list(ex.map(one, range(len(picked))))
    for f in os.listdir(os.path.join(W, "obj")):
        f.startswith(("plantA", "plantB")) and os.remove(os.path.join(W, "obj", f))
    tab = collections.defaultdict(collections.Counter)
    for (va, kind, t), (v, x) in zip(picked, rs):
        tab[kind]["caught" if v == "mismatch" else v] += 1
        if v not in ("mismatch", "does not compile", "no change in the code"):
            d = [(p, q) for p, q in zip(src.text(va).split("\n"), t.split("\n")) if p != q]
            print("MISSED %x %s (%s)\n   - %s\n   + %s" % (va, kind, v, d[0][0].strip()[:150], d[0][1].strip()[:150]))
    for k, c in tab.items():
        print("%-18s %s" % (k, dict(c)))
    t = collections.Counter()
    for c in tab.values():
        t.update(c)
    print("total:", dict(t))


def lambda_plus(m):
    return "+ %d)" % (int(m.group(1)) + 1)


def lambda_idx(m):
    return "[%d]" % (int(m.group(1)) + 1)


def lambda_const(m):
    return "= %d;" % (int(m.group(1)) + 1)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sp = ap.add_subparsers(dest="cmd", required=True)
    for n in ("run", "show", "changed", "causes", "plant", "publish", "blocks"):
        p = sp.add_parser(n)
        p.add_argument("--src", help="the generated sources (default: src/<target>)")
        p.add_argument("--target", default="p3", choices=("p3", "sgl", "archiver", "aim", "vto", "schnell"))
        p.add_argument("--work", help="work directory (default: $LOCKSTEP_WORK, else one of this checkout's own under $OPENMARE_EPHE/lockstep-work)")
        p.add_argument("-j", type=int, default=4)
        p.add_argument("--runs", type=int, help="states per function (default 40000)")
        if n == "run":
            g = p.add_mutually_exclusive_group(required=True)
            g.add_argument("--va")
            g.add_argument("--module")
            g.add_argument("--all", action="store_true")
            p.add_argument("--force", action="store_true", help="run again what the evidence covers")
            p.add_argument("--limit", type=int)
            p.add_argument("--publish", action="store_true", help="copy the rows to $OPENMARE_EPHE/lockstep/results.tsv at the end")
        elif n == "show":
            p.add_argument("what", metavar="VA")
            p.add_argument("-n", type=int, default=20, help="events before the divergence")
            p.add_argument("-c", action="store_true", help="print the C as well")
            p.add_argument("-l", action="store_true", help="writes to locals too")
        elif n == "changed":
            p.add_argument("old", metavar="OLD_DIR")
            p.add_argument("new", metavar="NEW_DIR")
        elif n == "blocks":
            p.add_argument("-n", type=int, default=20)
            p.add_argument("--corpus", action="append", help="a `rhost.py coverage --list` batch directory (more than once: the union)")
        elif n == "causes":
            p.add_argument("-n", type=int, default=40)
        elif n == "plant":
            p.add_argument("-n", type=int, default=60)
            p.add_argument("--per", type=int, default=5, help="at most this many of one kind")
            p.add_argument("--seed", type=int, default=1)
    a = ap.parse_args()
    memcap.hard(4000)                    # everything this starts included
    a.j = min(a.j, 4)
    if a.work:
        globals()["W"] = os.path.abspath(a.work)
    target(a.target)
    d = os.path.join(ROOT, "src", a.target)
    a.src = a.src or (d if os.path.exists(os.path.join(d, "syms.tsv")) else os.path.join(W, "src"))
    os.makedirs(W, exist_ok=True)
    globals()["cmd_" + a.cmd](a)


if __name__ == "__main__":
    main()
