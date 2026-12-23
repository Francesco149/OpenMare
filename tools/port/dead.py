#!/usr/bin/env python3
"""dead.py — which functions of the exe and its DLLs nothing can reach.

  python3 tools/port/dead.py [-t MODULE] [-l]      count (and -l list) the unreachable functions, per module
  python3 tools/port/dead.py --why VA              the chain of references that makes a function reachable
  python3 tools/port/dead.py --check FILE..        addresses that ran (coverage.txt, ports.tsv); exit 1 if one of them lies in a "dead" function

Reached: the entry points, and whatever a reached function refers to: a relative call or jump to its first byte (the export gives a tail that two functions share to both), or the address of a function anywhere in its bytes (in the DLLs:
where the relocations say an address is). A word of data that holds an address counts as a reference by everybody, unless it lies in a constant table (.rdata: virtual tables) or in
the tables of the exception handling: those count when something reached refers to them. A DLL's function is an entry when something reached reads its import
slot (the exe and the video player find the renderer by name: a table of slot and name in .data). References are never dropped on a guess, so "dead" is safe and "reached" is not a proof.
What no table can know (a pointer nobody ever sets) is in dead.tsv, by hand, each with its reason."""
import argparse, bisect, collections, csv, json, os, re, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))
GAME = os.environ.get("OPENMARE_GAME", "/mnt/ephemeral/gog/Patrician 3")
IDAS = os.environ.get("OPENMARE_IDA_LOCAL", os.path.join(os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare"), "decompiled-ida"))
FILES = {"p3": "patrician3.exe", "sgl": "ddraw_dll.dll", "archiver": "archiver.dll", "aim": "aim.dll", "vto": "vto.dll", "schnell": "schnelltransfer.dll"}
RUNS_AT = {"archiver": 0x05100000, "aim": 0x05140000, "vto": 0x05180000, "schnell": 0x05200000}      # where rhost maps them; the others: as linked

PAD = re.compile(rb"(?:\xcc|\x90|\0|\x8d\x74\x26\0|\x8d\xb4\x26\0{4}|\x8d\xbc\x27\0{4}|\x8d\xa4\x24\0{4}|\x8d\x9b\0{4}|\x8d\x49\0|\x8b\xff|\x8d\x76\0|\x89\xf6|\x8d\xb6\0{4})*", re.S)      # what compilers fill with


class Mod:
    def __init__(self, name):
        self.name = name
        p = next(os.path.join(GAME, f) for f in sorted(os.listdir(GAME)) if f.lower() == FILES[name])
        b = open(p, "rb").read()
        pe = struct.unpack_from("<I", b, 0x3c)[0]
        n, opt = struct.unpack_from("<H", b, pe + 6)[0], struct.unpack_from("<H", b, pe + 20)[0]
        self.base = struct.unpack_from("<I", b, pe + 52)[0]
        self.entry = self.base + struct.unpack_from("<I", b, pe + 40)[0]
        size = struct.unpack_from("<I", b, pe + 80)[0]
        m = self.m = bytearray(size)
        self.secs = []
        for i in range(n):
            o = pe + 24 + opt + 40 * i
            vs, va, rs, ro = struct.unpack_from("<4I", b, o + 8)
            m[va:va + min(rs, vs or rs)] = b[ro:ro + min(rs, vs or rs)]
            self.secs.append((b[o:o + 8].rstrip(b"\0").decode(), self.base + va, max(vs, rs), struct.unpack_from("<I", b, o + 36)[0]))
        self.delta = RUNS_AT.get(name, self.base) - self.base
        dirs = [struct.unpack_from("<2I", b, pe + 24 + 96 + 8 * i) for i in range(16)]
        self.relocs = None
        if dirs[5][1]:
            r, q = [], dirs[5][0]
            while q < dirs[5][0] + dirs[5][1]:
                page, k = struct.unpack_from("<2I", m, q)
                if not k:
                    break
                r += [self.base + page + (e & 0xfff) for e in struct.unpack_from("<%dH" % ((k - 8) // 2), m, q + 8) if e >> 12 == 3]
                q += k
            self.relocs = sorted(r)
        self.exports = {}
        if dirs[0][1] and name != "p3":
            e = dirs[0][0]
            nf, nn, af, an, ao = struct.unpack_from("<5I", m, e + 20)
            for i in range(nn):
                s = struct.unpack_from("<I", m, an + 4 * i)[0]
                s = m[s:m.index(0, s)].decode()
                self.exports[s] = self.base + struct.unpack_from("<I", m, af + 4 * struct.unpack_from("<H", m, ao + 2 * i)[0])[0]
        D = os.path.join(IDAS, name)
        rows = list(csv.DictReader(open(os.path.join(D, "functions_ida.tsv"), errors="replace"), delimiter="\t", quoting=csv.QUOTE_NONE))
        self.names = {int(r["va"], 16): r["name"] for r in rows}
        self.size = {int(r["va"], 16): int(r["size"]) for r in rows}
        chunks = {va: [[va, va + max(1, s)]] for va, s in self.size.items()}
        for l in open(os.path.join(D, "ctree.jsonl")):
            q = re.match(r'\{"va":(\d+),.*?"chunks":(\[\[.*?\]\])', l)
            chunks[int(q.group(1))] = json.loads(q.group(2))
        self.imports = {int(r["iat_va"], 16): (r["dll"].lower(), r["name"]) for r in csv.DictReader(open(os.path.join(D, "imports_ida.tsv")), delimiter="\t")}
        # nodes: functions, and the pieces of code no function has
        self.code = [s for s in self.secs if s[3] & 0x20000020 or s[0] == "ASSEG"]
        iv = sorted((a, z, va) for va, c in chunks.items() for a, z in c)
        self.nodes = collections.defaultdict(list)
        for a, z, va in iv:
            self.nodes[va].append((a, z))
        for _n, a, sz, _f in self.code:
            at = a
            for lo, hi, _va in [x for x in iv if a <= x[0] < a + sz] + [(a + sz, a + sz, 0)]:
                if lo > at:
                    q = at + len(PAD.match(bytes(m[at - self.base:lo - self.base])).group(0))
                    if q < lo:
                        self.nodes[-q].append((q, lo))
                at = max(at, hi)
        self.iv = sorted((a, z, va) for va, c in self.nodes.items() for a, z in c)
        self.starts = [x[0] for x in self.iv]
        self.tables(D)

    def is_code(self, a):
        return any(s <= a < s + n for _x, s, n, _f in self.code)

    def node(self, a):
        """the node an address lies in; for the exe (no relocations) a function only by its first byte"""
        i = bisect.bisect_right(self.starts, a) - 1
        if i < 0 or a >= self.iv[i][1]:
            return None
        va = self.iv[i][2]
        return va if self.relocs is not None or va < 0 or va == a else None

    def u32(self, a):
        return struct.unpack_from("<I", self.m, a - self.base)[0]

    def tables(self, D):
        """data that counts only when referred to: {first address: [the addresses in it]}"""
        self.gated, inside = {}, set()
        for r in csv.DictReader(open(os.path.join(D, "vtables_ida.tsv")), delimiter="\t"):
            t, n = int(r["tab_va"], 16), int(r["nslots"])
            self.gated[t] = [self.u32(t + 4 * i) for i in range(n)]
            inside |= set(range(t, t + 4 * n, 4))
        hi = self.base + len(self.m)
        ok = lambda a: self.base <= a < hi - 16
        i = self.m.find(struct.pack("<I", 0x19930520))
        while i >= 0:                                         # a FuncInfo of the C++ runtime: unwind and catch blocks
            f = self.base + i
            _g, nu, pu, nt, pt = struct.unpack_from("<5I", self.m, i)
            if nu < 4096 and nt < 1024 and (not nu or ok(pu)) and (not nt or ok(pt)):
                w = []
                for k in range(nu):
                    w.append(self.u32(pu + 8 * k + 4)); inside.add(pu + 8 * k + 4)
                for k in range(nt):
                    nc, pc = self.u32(pt + 20 * k + 12), self.u32(pt + 20 * k + 16)
                    for c in range(nc):
                        w.append(self.u32(pc + 16 * c + 12)); inside.add(pc + 16 * c + 12)
                self.gated[f] = w
            i = self.m.find(struct.pack("<I", 0x19930520), i + 4)
        self.free = []                                        # every other word of data that is the address of code
        code = [(s, s + n) for _x, s, n, _f in self.code]
        in_code = lambda a: any(s <= a < z for s, z in code)
        if self.relocs is not None:
            words = [a for a in self.relocs if not in_code(a) or self.node(a) is None]
        else:
            words = [a for _n, s, n, _f in self.secs if not in_code(s) and _n != ".rsrc" for a in range(s, s + n - 3)]
        for a in words:
            w = self.u32(a)
            if a not in inside and w >= self.base and self.is_code(w) and self.node(w) is not None:
                if self.node(w) > 0 and self.node(w) != w:
                    continue                          # into the middle of a function: a case of its own switch
                self.free.append((a, self.node(w)))
        # a table in .rdata is constant: nobody calls through it who does not hold its address (or one shortly before it: an index that starts at 1)
        ro = [(s, s + n) for x, s, n, _f in self.secs if x == ".rdata"]
        runs, rest = [], []
        for a, k in sorted(self.free):
            if not any(s <= a < z for s, z in ro):
                rest.append((a, k))
            elif runs and a - runs[-1][-1][0] <= 64:          # (a message map has other words between its handlers)
                runs[-1].append((a, k))
            else:
                runs.append([(a, k)])
        vals = sorted({self.u32(a) for a in words})
        self.runs = []
        for r in runs:
            lo, hi = r[0][0] - 64, r[-1][0] + 4
            i = bisect.bisect_left(vals, lo)
            if i < len(vals) and vals[i] < hi:
                rest += r
            else:
                self.runs.append((lo, hi, r))
        self.free = rest

    def insns(self, a, z):
        """where the instructions of a piece of code begin: two bytes look like a short jump too often"""
        import capstone
        md, out, at = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32), set(), a
        while at < z:
            for x, n, _m, _o in md.disasm_lite(bytes(self.m[at - self.base:z - self.base]), at):
                out.add(x)
                at = x + n
            at += 1
        return out

    def refs(self, va):
        """addresses the bytes of a node hold or jump to"""
        out = set()
        for a, z in self.nodes[va]:
            b = self.m[a - self.base:z - self.base]
            for i in range(len(b) - 4):
                if b[i] in (0xe8, 0xe9) or b[i] & 0xf0 == 0x80 and i and b[i - 1] == 0x0f:
                    t = (a + i + 5 + struct.unpack_from("<i", b, i + 1)[0]) & 0xffffffff
                    if t in self.nodes or self.node(t) is not None and self.node(t) < 0:
                        out.add(t)
                if b[i] & 0xf0 == 0x70 or b[i] == 0xeb:
                    t = a + i + 2 + (b[i + 1] ^ 0x80) - 0x80
                    if (t in self.nodes or self.node(t) is not None and self.node(t) < 0) and a + i in self.insns(a, z):
                        out.add(t)
            if self.relocs is None:
                lo, hi = self.base + 0x1000, self.base + len(self.m)
                for i in range(len(b) - 3):
                    w = b[i] | b[i + 1] << 8 | b[i + 2] << 16 | b[i + 3] << 24
                    if lo <= w < hi:
                        out.add(w)
            else:
                for r in self.relocs[bisect.bisect_left(self.relocs, a):bisect.bisect_left(self.relocs, z)]:
                    out.add(self.u32(r))
            i = bisect.bisect_left(self.starts, z)            # code that runs on into the next piece
            table = len(b) > 3 and self.is_code(struct.unpack("<I", re.sub(rb"[\x90\xcc]+$", b"", bytes(b))[-4:].rjust(4, b"\0"))[0])
            if i < len(self.iv) and self.iv[i][0] == z and b and not table and not re.search(
                    rb"(\xc3|\xc2..|\xcc|\xe9....|\xeb.|\xff\x25....|\xff[\xe0-\xe7]|\xcb)" + PAD.pattern + b"$", bytes(b[-40:]), re.S):
                out.add(z)
        return out


def analyse():
    M = {n: Mod(n) for n in FILES}
    cuts = {}
    for l in open(os.path.join(HERE, "dead.tsv")):
        if l.strip() and l[0] != "#":
            t, frm, to, _why = l.rstrip("\n").split("\t")
            if to == "-":
                continue
            lo, hi = (int(x, 16) for x in (frm + "-" + frm).split("-")[:2])
            for v in range(lo, hi + 1, 4):
                cuts.setdefault((t, v), set()).add(-1 if to == "*" else int(to, 16))
    # import slots: (module, slot) -> (module, function)
    slot = {}
    for n, m in M.items():
        for a, (dll, nm) in m.imports.items():
            t = next((x for x in FILES if FILES[x].split(".")[0] == dll or x == dll), None)
            t = "sgl" if t is None and dll == "ddraw_dll" else t
            if t and nm in M[t].exports:
                slot[n, a] = (t, M[t].exports[nm])
            elif t:
                print("no export %s in %s" % (nm, t), file=sys.stderr)
        if n in ("p3", "vto"):                                # slot, name: found with GetProcAddress
            for _s, s, z, _f in m.secs:
                if _s != ".data":
                    continue
                d = bytes(m.m[s - m.base:s - m.base + z])
                for q in re.finditer(rb"sgl_\w+(?=\0)", d):
                    if q.group().decode() in M["sgl"].exports:
                        e = ("sgl", M["sgl"].exports[q.group().decode()])
                        slot[n, struct.unpack_from("<I", d, q.start() - 4)[0]] = e
    why, todo = {}, []

    def add(k, w):
        if k not in why:
            why[k] = w
            todo.append(k)

    def refer(n, a, w):
        m = M[n]
        if (n, a) in slot:
            add(slot[n, a], w)
        k = m.node(a)
        if k is not None and (a if k > 0 and m.relocs is None else k) not in cuts.get(w, ()):
            add((n, k), w)
        i = bisect.bisect_right(m.gk, a) - 1
        if i >= 0 and m.gk[i] <= a < m.gk[i] + max(1, 4 * len(m.gated[m.gk[i]])) and (n, "t", m.gk[i]) not in why:
            why[n, "t", m.gk[i]] = w
            for x in m.gated[m.gk[i]]:
                if m.is_code(x) and m.node(x) is not None:
                    add((n, m.node(x)), (n, "t", m.gk[i]))
        for lo, hi, ks in m.runs:
            if lo <= a < hi and (n, "t", lo) not in why:
                why[n, "t", lo] = w
                for x, k in ks:
                    if -1 not in cuts.get((n, x), ()):
                        add((n, k), (n, "t", lo))
    for n, m in M.items():
        m.gk = sorted(m.gated)
    for n, m in M.items():
        refer(n, m.entry, "entry")
        for a, k in m.free:
            if not cuts.get((n, a), set()) & {k, -1}:
                add((n, k), (n, "word", a))
    while todo:
        n, k = todo.pop()
        for a in M[n].refs(k) if -1 not in cuts.get((n, k), ()) else ():
            if a not in cuts.get((n, k), ()):
                refer(n, a, (n, k))
    return M, why


def dead(name):
    """{first address as rhost has it: size} of the unreachable functions of a module"""
    M, why = _cached()
    m = M[name]
    return {va + m.delta: m.size.get(va) or sum(z - a for a, z in m.nodes[va]) for va in m.nodes if va > 0 and (name, va) not in why}


def dead_code(name):
    """[(first, behind the last)]: code inside living functions that no state reaches (dead.tsv, `-`), where rhost has it"""
    out = []
    for l in open(os.path.join(HERE, "dead.tsv")):
        p = l.split("\t")
        if l[0] != "#" and p[0] == name and p[2] == "-":
            lo, hi = (int(x, 16) + RUNS_AT.get(name, 0x10000000) - 0x10000000 if name in RUNS_AT else int(x, 16) for x in p[1].split("-"))
            out.append((lo, hi))
    return out


_C = []


def _cached():
    if not _C:
        _C.append(analyse())
    return _C[0]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-t")
    ap.add_argument("-l", action="store_true")
    ap.add_argument("--why")
    ap.add_argument("--check", nargs="+")
    a = ap.parse_args()
    M, why = _cached()
    if a.why:
        v = int(a.why, 16)
        n, m = next((n, m) for n, m in reversed(M.items()) if m.base + m.delta <= v < m.base + m.delta + len(m.m))
        k = (n, m.node(v - m.delta))
        while isinstance(k, tuple) and k in why:
            x = k[-1]
            print(k[0], k[1] if len(k) > 2 else "", "%x" % (abs(x) + M[k[0]].delta) if x is not None else x, M[k[0]].names.get(x, ""))
            k = why[k]
        print(k if not isinstance(k, tuple) else "%s: unreachable" % (k,) if len(k) < 3 else "%s %s %x" % k)
        return 0
    if a.check:
        ran, bad = set(), 0
        for f in a.check:
            ran |= {int(q.group(1), 16) for q in re.finditer(r"^(?:0x)?([0-9a-f]{6,8})\b", open(f, errors="replace").read(), re.M)}
        for n, m in M.items():
            for v in sorted(ran):
                i = bisect.bisect_right(m.starts, v - m.delta) - 1
                if i >= 0 and v - m.delta < m.iv[i][1] and (n, m.iv[i][2]) not in why:
                    bad += 1
                    print("%s %x ran, in %x, called dead" % (n, v, abs(m.iv[i][2]) + m.delta))
        print("%d addresses that ran, %d in dead functions" % (len(ran), bad))
        return 1 if bad else 0
    for n in FILES:
        if a.t and n != a.t:
            continue
        d = dead(n)
        print("%-9s %5d functions, %5d dead, %7d bytes" % (n, sum(1 for k in M[n].nodes if k > 0), len(d), sum(d.values())))
        if a.l:
            for va, s in sorted(d.items()):
                print("  %x\t%d\t%s" % (va, s, M[n].names.get(va - M[n].delta, "")))
    return 0


if __name__ == "__main__":
    sys.exit(main())
