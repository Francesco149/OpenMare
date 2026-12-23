#!/usr/bin/env python3
"""emit.py — Hex-Rays syntax trees (tools/ida/om_ctree.py) + the knowledge base (kb/) → the port's C (src/p3/).

  python3 tools/port/emit.py [--target p3] [--only VA,VA..|A-B] [--out DIR] [--stdout]

Why from the tree: every node carries its operator (signed or unsigned compare / shift / divide), its type and its address, so
widths, signedness and evaluation order are read, not guessed.  What it guarantees or reports (`emit_report.tsv`):
  * retail's calling convention and argument bytes on every function (a port function is a drop-in for its address);
  * data is read in place: every global is `(*(T *)0xVA)` (src/p3/globals.h), so no compiler assumption about object bounds;
  * a function not ported is an extern that the linker puts at retail's address (tools/port/link_syms.py);
  * stack variables an escaping address can reach are kept in one struct at retail's offsets;
  * single trees the decompiler got wrong are corrected by tools/port/fixes.py;
  * sibling calls / loads in one expression are evaluated in retail's order (by address), where C leaves it open.
A function defined in src/p3/manual/*.c (a line `PORT_MANUAL(0xVA)`) is not emitted.
"""
import argparse, collections, csv, fractions, functools, json, multiprocessing, os, re, sys
from concurrent.futures import ProcessPoolExecutor
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import memcap
from fixes import FIXES
import eh
import ehfix
if __name__ == "__main__":
    memcap.hard(4000)

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EPHE = os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare")
IDA = os.environ.get("OPENMARE_IDA_LOCAL", os.path.join(EPHE, "decompiled-ida"))
CC = {0x80: "THISCALL", 0x50: "STDCALL", 0x70: "FASTCALL", 0x30: "CDECL", 0x40: "CDECL", 0x20: "CDECL", 0x60: "STDCALL"}
KEYWORDS = set("""auto break case char const continue default do double else enum extern float for goto if inline int long register restrict return short
signed sizeof static struct switch typedef union unsigned void volatile while asm typeof bool true false near far main errno signal rand srand abs labs
memcpy memset memcmp memmove strcpy strlen strcat strcmp strncpy strchr strrchr strstr sprintf printf sin cos tan atan atan2 sqrt fabs floor ceil exp log pow
malloc free calloc realloc exit abort atexit atoi atol time clock tolower toupper isdigit isalpha isspace fopen fclose fread fwrite fseek ftell remove rename
index y0 y1 yn j0 j1 jn gamma round trunc div ldiv environ stdin stdout stderr unix linux i386""".split())


_SIMD = None


def simd():
    """the helpers src/p3/p3simd.h defines"""
    global _SIMD
    if _SIMD is None:
        _SIMD = set(re.findall(r"^#define (_m\w+|_Inter\w+|_bit\w+|__debugbreak|__rdtsc)\(", open(os.path.join(ROOT, "src", "p3", "p3simd.h")).read(), re.M))
    return _SIMD


def cid(s):
    s = re.sub(r"[^A-Za-z0-9_]", "_", s)
    if not s or s[0].isdigit():
        s = "_" + s
    return s


# ---------------------------------------------------------------------------------------------------------------- the database
class DB:
    def __init__(self, target, rebase=None):
        d = os.path.join(IDA, target)
        self.dir, self.target = d, target
        self.base, to = rebase or REBASE.get(target, (0, 0))
        self.delta = to - self.base          # every address below is where the module runs; the export's and kb/'s are where it was linked
        self.relocated()
        self.T = json.load(open(os.path.join(d, "ctypes.json")))
        for t in self.T:             # IDA's "a byte / a word, nothing known" counts as not unsigned; the decompiler widens them with zeros (its defs.h: uint8, uint16)
            if t["s"] in ("_BYTE", "_WORD"):
                t["u"] = 1
        g = json.load(open(os.path.join(d, "cglobals.json")))
        self.G = {self.at(k): v for k, v in g["globals"].items()}
        self.IMP = {self.at(k): v for k, v in g["imports"].items()}
        nc = os.path.join(ROOT, "kb", "notcode.tsv")
        skip = {int(l.split("\t")[0], 16) for l in open(nc) if l[0] in "0123456789"} if target == "p3" and os.path.exists(nc) else set()
        self.F = {}          # va -> record without the tree
        f = os.path.join(d, "functions_ida.tsv")
        self.blockfn = {int(l.split("\t")[0], 16) for l in list(open(f, encoding="utf-8", errors="replace"))[1:] if re.match(r"_mem(cpy|move|set)(_\d+)?$", l.split("\t")[2])} if os.path.exists(f) else set()
        self.touch, self.hand_on = collections.defaultdict(int), collections.defaultdict(set)      # what a function does with the object behind an argument
        ic = os.path.join(d, "icalls.tsv")
        self.icalls = {int(l.split("\t")[0], 16): [int(x, 16) for x in l.split("\t")[2].split(",") if x.strip()] for l in list(open(ic))[1:]} if os.path.exists(ic) else {}
        self.off = {}
        with open(os.path.join(d, "ctree.jsonl"), "rb") as f:
            while True:
                o = f.tell()
                l = f.readline()
                if not l:
                    break
                r = json.loads(l)
                if r["va"] in skip:
                    continue
                r["va"] += self.delta
                r["chunks"] = [[x + self.delta, y + self.delta] for x, y in r["chunks"]]
                self.off[r["va"]] = o
                b = r.pop("body", None)
                if b is not None:
                    self.touches(r, b)
                r["has"] = b is not None
                r["jumpout"] = b'"JUMPOUT"' in l
                self.F[r["va"]] = r
        if target == "schnell":
            f, i32 = self.F[DBG_REPORT], next(i for i, t in enumerate(self.T) if t["s"] == "int")
            self.T[f["type"]]["args"][5]["t"] = f["lvars"][5]["t"] = i32
        self.conventions()
        self.kb()
        self.ecx = set()     # call sites that pass the object in ecx whose vtable they call through
        self.pops = {}       # call site -> bytes the callee pops (tools/port/spsolve.py), for calls that name no function of ours
        p = os.path.join(d, "pops.tsv")
        if os.path.exists(p):
            R = [l.split("\t") for l in open(p)]
            self.pops = {self.at(c[0]): int(c[1]) for c in R[1:] if len(c) > 2 and c[1].isdigit() and c[2] != "guess"}
            self.ecx = {self.at(c[0]) for c in R[1:] if len(c) > 3 and c[3].startswith("this ")}
        self.sites = self.relied()
        self.ru = {}         # va -> bytes of eax its callers read (tools/port/retuse.py); None: nobody knows
        p = os.path.join(d, "retuse.tsv")
        if os.path.exists(p):
            for r in csv.DictReader(open(p), delimiter="\t"):
                u, m = int(r["used"]), int(r["maybe"])
                self.ru[self.at(r["va"])] = u if u or not m or r["known"] == "1" else None

    def at(self, x):
        return int(x, 16) + self.delta

    def lib(self):
        return LIB[self.target] + self.delta if self.target in LIB else 1 << 32

    def relocated(self):
        """a module that does not run where it was linked: the values its relocation table corrects are addresses, whatever type the tree gives them"""
        self.reloc = set()
        if not self.delta:
            return
        import struct
        import spsolve
        pe = spsolve.PE(os.path.join(spsolve.GAME, spsolve.FILE[self.target]))
        at, n = pe.dirs[5]
        at += pe.base
        end = at + n
        while at < end:
            page, size = struct.unpack("<II", pe.rd(at, 8))
            if not size:
                break
            for x in struct.unpack("<%dH" % ((size - 8) // 2), pe.rd(at + 8, size - 8)):
                if x >> 12 == 3:
                    self.reloc.add(pe.dw(pe.base + page + (x & 0xfff)))
            at += size

    def shift(self, n):
        """a tree node and what is below it, at the address the module runs at"""
        if n and isinstance(n[0], str) and len(n) >= 3:
            if isinstance(n[1], int) and n[1]:
                n[1] += self.delta
            if n[0] == "obj":
                n[3] += self.delta
            elif n[0] == "num" and n[3] & 0xffffffff in self.reloc:
                n[3] = (n[3] & 0xffffffff) + self.delta
            elif n[0] == "asm":
                return
        for c in n:
            if isinstance(c, list):
                self.shift(c)

    def relied(self):
        """call sites after which retail goes on using ecx / edx (tools/port/retuse.py, keeps.tsv).  An export that knew it shows that; an
        older one shows a variable nobody set"""
        p = os.path.join(self.dir, "keeps.tsv")
        return {self.at(x) for l in list(open(p))[1:] for x in l.split("\t")[2].split(",")} if os.path.exists(p) else set()

    @property
    def varargs(self):
        """call of a function with `...` → bytes retail pushes for it (tools/port/spsolve.py, varargs.tsv)"""
        if not hasattr(self, "_va"):
            p = os.path.join(self.dir, "varargs.tsv")
            self._va = {self.at(l.split("\t")[0]): int(l.split("\t")[1]) for l in list(open(p))[1:]} if os.path.exists(p) else {}
        return self._va

    def signed_jump(self, ea):
        """does the branch go by a signed integer compare?  After fnstsw or sahf it is a parity, zero or carry jump"""
        b = self.code(ea, 2) if ea else b""
        return len(b) == 2 and (0x7c <= b[0] <= 0x7f or b[0] == 0x0f and 0x8c <= b[1] <= 0x8f)

    def counts_late(self, load, store):
        """a counter read at `load`, an element stored at `store`: is the counter still the old one in memory then?"""
        if not load or not 0 < store - load < 200:
            return False
        import capstone
        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        cell = None
        for a, _n, m, o in md.disasm_lite(self.code(load, store - load), load):
            if a == load:
                cell = o[o.find("["):o.find("]") + 1] if "[" in o and not o.startswith(("byte ptr [", "word ptr [", "dword ptr [")) else None
            if not cell or m.startswith(("j", "ret")) or a != load and cell in o.split(",")[0]:
                return False
        return cell is not None

    def touches(self, r, body):
        """how far behind each pointer argument the function reads or writes: by itself (self.touch) and through the functions it hands the pointer to
        (self.hand_on).  Addresses as linked"""
        T, lv = self.T, r["lvars"]
        va = r["va"] - self.delta
        size = lambda t: max(T[t]["sz"], 0) if t >= 0 else 0
        root, sets = {i: (k, 0) for k, i in enumerate(r["argidx"])}, collections.defaultdict(list)

        def writes(n):
            if len(n) >= 4 and isinstance(n[0], str) and (n[0].startswith("asg") or n[0] in ("preinc", "postinc", "predec", "postdec")) and n[3][0] == "var":
                sets[n[3][3]].append(n[4] if n[0] == "asg" else None)
            for c in n:
                if isinstance(c, list):
                    writes(c)
        writes(body)
        for i in sets:
            root.pop(i, None)
        if not root:
            return

        def address(e):
            """(argument, offset) an expression points at"""
            if e[0] == "cast":
                return address(e[3])
            if e[0] == "var":
                return root.get(e[3])
            if e[0] == "ref":
                return place(e[3])
            if e[0] in ("add", "sub") and e[4][0] == "num":
                a, t = address(e[3]), T[e[3][2]] if e[3][2] >= 0 else {}
                k = max(size(t.get("to", -1)), 1) if t.get("k") == "ptr" else 1
                n = e[4][3] & 0xffffffff
                n -= (n >> 31) << 32
                return a and (a[0], a[1] + (k * n if e[0] == "add" else -k * n))
            if e[2] >= 0 and T[e[2]]["k"] == "arr" and e[0] in ("memref", "memptr", "idx", "ptr"):
                return place(e)

        def place(e):
            if e[0] == "cast":
                return place(e[3])
            if e[0] == "memref":                 # (of a union the tree gives the member's number, not an offset)
                a, t = place(e[3]), T[e[3][2]] if e[3][2] >= 0 else {}
                return a and (a[0], a[1] + (e[4] if t.get("k") == "struct" else 0))
            if e[0] == "memptr":
                a, t = address(e[3]), T[e[3][2]] if e[3][2] >= 0 else {}
                return a and (a[0], a[1] + (e[4] if t.get("k") == "ptr" and T[t["to"]]["k"] == "struct" else 0))
            if e[0] == "ptr":
                return address(e[3])
            if e[0] == "idx" and e[4][0] == "num":
                a = address(e[3])
                return a and (a[0], a[1] + e[4][3] * size(e[2]))

        for i, w in list(sets.items()):          # `v = a1 + 4`, once and for all
            a = address(w[0]) if len(w) == 1 and w[0] is not None and i not in r["argidx"] else None
            if a:
                root[i] = a

        def walk(n, whole):
            if n and isinstance(n[0], str) and len(n) >= 4:
                if n[0] in ("ptr", "memptr", "memref", "idx") and whole and n[2] >= 0:
                    a = place(n)
                    if a and 0 <= a[1] and a[1] + size(n[2]) <= 4096:
                        self.touch[va, a[0]] = max(self.touch[va, a[0]], a[1] + size(n[2]))
                if n[0] == "call" and len(n) > 4:
                    to = [n[3][3]] if n[3][0] == "obj" else self.icalls.get(n[1], []) if n[3][0] != "helper" else []
                    for k, x in enumerate(n[4]):
                        a = address(x)
                        if a and 0 <= a[1] < 4096:
                            self.hand_on[va, a[0]] |= {(t, k, a[1]) for t in to}
                    name = n[3][3] if n[3][0] == "helper" else ""
                    if (name in ("qmemcpy", "memcpy", "memset") or n[3][0] == "obj" and n[3][3] in self.blockfn) and len(n[4]) == 3 and n[4][2][0] == "num":
                        for x in n[4][:2]:
                            a = address(x)
                            if a and 0 <= a[1] and a[1] + n[4][2][3] <= 4096:
                                self.touch[va, a[0]] = max(self.touch[va, a[0]], a[1] + n[4][2][3])
                if n[0] == "ref":                # its address only
                    walk(n[3], False)
                    return
                if n[0] == "memref":             # the member, not the whole structure
                    walk(n[3], False)
                    return
            for c in n:
                if isinstance(c, list):
                    walk(c, True)
        walk(body, True)

    @functools.cached_property
    def reach(self):
        """(function, argument) → bytes of the object behind it that the function and those it hands it to read or write"""
        R = dict(self.touch)
        for _ in range(4):
            more = False
            for k, to in self.hand_on.items():
                n = max((o + R[t, j] for t, j, o in to if (t, j) in R), default=0)
                if R.get(k, 0) < n <= 4096:
                    R[k], more = n, True
            if not more:
                break
        return {(va + self.delta, k): n for (va, k), n in R.items()}

    def exceptions(self):
        """handler, catch, unwind (tools/port/spsolve.py, eh.tsv)"""
        p = os.path.join(self.dir, "eh.tsv")
        return {self.at(l.split("\t")[0]): l.split("\t")[1].strip() for l in list(open(p))[1:]} if os.path.exists(p) else {}

    @functools.cached_property
    def eh(self):
        return eh.Eh(self)

    def reproto(self):
        """kb/protos.tsv: an argument (counted from 1, `this` included) or a result the export gives the wrong type"""
        self.widened = collections.defaultdict(set)                  # va -> argument positions that are wider
        self.retyped = {}                    # va -> {lvar: (type, width)}: arguments that are wider than the export has them
        p = os.path.join(ROOT, "kb", "protos.tsv")
        named = {}
        for i, t in enumerate(self.T):
            named.setdefault(t["s"], i)
        for l in list(open(p))[1:] if self.target == "p3" and os.path.exists(p) else []:
            va, place, to, _why = l.rstrip("\n").split("\t")
            r = self.F.get(self.at(va))
            if r is None:
                continue
            f, to = self.T[r["type"]], named[to]
            n = dict(f, args=[dict(a) for a in f["args"]], s="%s /* kb/protos.tsv */" % f["s"])
            if place == "ret":
                n["ret"] = to
            else:
                i = int(place) - 1
                if self.T[n["args"][i]["t"]]["sz"] < self.T[to]["sz"]:
                    self.retyped.setdefault(self.at(va), {})[r["argidx"][i]] = (to, self.T[to]["sz"])
                    self.widened[self.at(va)].add(i)
                n["args"][i]["t"] = to
            self.T.append(n)
            r["type"] = len(self.T) - 1
            self.retyped.setdefault(self.at(va), {})
        for va, q in self.retyped.items():
            for i, (t, w) in q.items():
                self.F[va]["lvars"][i].update(t=t, w=w)

    def conventions(self):
        """`__usercall`: arguments the decompiler saw in al, bl, st0, the carry flag ..  Compiled code only takes ecx, edx and the stack: the
        others are reads of registers nobody set, and leave the prototype (keep = the argument positions that stay).  Hand-written assembler
        and the CRT's helpers (library functions) do take them: C cannot, `regcall` holds them and their callers back."""
        self.keep, self.regcall, self.thunkthis = {}, set(), {}
        self.reproto()
        hi = self.lib()
        for va, r in self.F.items():         # `jmp method`: ecx goes through, the decompiler shows a __stdcall and a `this` nobody set
            f = self.T[r["type"]] if r.get("type", -1) >= 0 else {}
            i = next((i for i, v in enumerate(r.get("lvars", [])) if v["n"] == "this" and v.get("reg") == 16 and not v.get("arg")), None)
            if i is not None and f.get("k") == "func" and f["cc"] & 0xf0 == 0x50 and r["size"] == 5 and self.code(va, 1) == b"\xe9":
                n = dict(f, cc=0x80, args=[{"t": r["lvars"][i]["t"], "n": "this", "loc": ["r", 1, 0]}] + f["args"], s="%s /* with this */" % f["s"])
                self.T.append(n)
                r["type"], self.thunkthis[va] = len(self.T) - 1, i
        for va, r in self.F.items():
            t = r.get("type", -1)
            f = self.T[t] if t is not None and t >= 0 else {}
            if f.get("k") != "func" or (f["cc"] & 0xf0) not in (0xd0, 0xe0, 0xf0):
                continue
            hand = va in BYHAND.get(self.target, ()) or self.target == "sgl" and self.code(va, 1) == b"\x60"       # (pushal comes first in every blitter)
            if (va >= hi or r["lib"]) and not hand:
                self.regcall.add(va)
                continue
            loc = [a["loc"] for a in f["args"]]
            reg = {l[1]: i for i, l in enumerate(loc) if l[0] == "r" and l[1] in (1, 2) and max(self.T[f["args"][i]["t"]]["sz"], 1) <= 4}
            ecx, edx = reg.get(1), reg.get(2) if 1 in reg else None
            if hand:
                ecx = edx = None
            keep = [i for i in (ecx, edx) if i is not None] + [i for i, l in enumerate(loc) if l[0] == "s"]
            n = dict(f, args=[f["args"][i] for i in keep])
            n["cc"] = 0x70 if edx is not None else 0x80 if ecx is not None else 0x50 if r["argsize"] else 0x30
            n["s"] = "%s /* registers dropped */" % f["s"]
            self.T.append(n)
            r["type"], self.keep[va] = len(self.T) - 1, keep
            r["st0"] = [r["argidx"][i] for i, l in enumerate(loc) if i < len(r.get("argidx", [])) and self.T[f["args"][i]["t"]]["k"] == "flt" and l[0] == "r"]

    def rec(self, va):
        with open(os.path.join(self.dir, "ctree.jsonl"), "rb") as f:
            f.seek(self.off[va])
            r = json.loads(f.readline())
        if self.delta:
            r["va"] += self.delta
            r["chunks"] = [[x + self.delta, y + self.delta] for x, y in r["chunks"]]
            if r.get("body"):
                self.shift(r["body"])
        if r.get("body"):
            self.divisors(r["body"])
        if va in self.thunkthis:
            i = self.thunkthis[va]
            r["type"], r["argidx"] = self.F[va]["type"], [i] + r["argidx"]
            r["lvars"][i]["arg"] = 1
        if va == DBG_REPORT:
            r["lvars"][5].update(t=self.F[va]["lvars"][5]["t"], w=4)
        if va in self.retyped:
            r["type"] = self.F[va]["type"]
            for i, (t, w) in self.retyped[va].items():
                r["lvars"][i].update(t=t, w=w)
        if va in self.keep:
            r["type"], r["st0"] = self.F[va]["type"], self.F[va]["st0"]
            r["argidx"] = [r["argidx"][i] for i in self.keep[va]]
        return r

    def divisors(self, n):
        """`x / 2000 + y` compiled as a multiplication, with the sum in the middle of it: the decompiler makes `x / 2 + y` of it (0x4da860, 0x4d3b40).
        The divisor carries the address of `mov eax, MAGIC`: the constant and the shift behind it say what it is"""
        if len(n) >= 5 and n[0] in ("sdiv", "udiv", "smod", "umod") and n[4][0] == "num" and n[4][1] and n[4][3] > 1:
            b = self.code(n[4][1], 5)
            magic = int.from_bytes(b[1:], "little") if len(b) == 5 and 0xb8 <= b[0] <= 0xbf else 0
            q = magic * n[4][3] / 2.0 ** 32
            if magic >> 25 and not any(abs(q / 2.0 ** k - 1) < 1e-5 for k in range(-6, 17)):
                import capstone
                md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
                mul = False
                for _a, _n, m, o in md.disasm_lite(self.code(n[4][1], 60), 0):
                    if m in ("mul", "imul") and "," not in o:
                        if mul:
                            break
                        mul = True
                    elif mul and m in ("sar", "shr") and re.match(r"edx, (?!0x1f)", o):
                        d = 2.0 ** (32 + int(o[5:], 0)) / magic
                        if abs(d - round(d)) < 1e-5 * d:
                            self.fixed = getattr(self, "fixed", []) + [(n[4][1], n[4][3], round(d))]
                            n[4][3] = round(d)
                        break
                    elif m.startswith(("j", "call", "ret")):
                        break
        # `lea / shl; mov eax, MAGIC; imul`: the tree folds the small factor into the constant (`0x155555558 * x`), and the 32 bits of `8 * x` are lost (0x49c171)
        if len(n) >= 5 and n[0] == "mul" and n[3][0] == "num" and n[3][1] and n[3][3] > 0x7fffffff and self.T[n[2]]["sz"] == 8 and self.T[n[4][2]]["k"] == "int" and self.T[n[4][2]]["sz"] == 4:
            b = self.code(n[3][1], 5)
            k = int.from_bytes(b[1:], "little") if len(b) == 5 and 0xb8 <= b[0] <= 0xbf else 0
            if k and k != n[3][3] and n[3][3] % k == 0 and n[3][3] // k <= 4096:
                n[4] = ["mul", n[1], n[4][2], ["num", n[3][1], n[4][2], n[3][3] // k], n[4]]
                n[3] = n[3][:3] + [k]
        if len(n) >= 5 and n[0] == "udiv" and n[4][0] == "num" and n[4][3] & 0xffffffff >= 0xffffff00:
            n[4][2] = next(i for i, t in enumerate(self.T) if t["s"] == "int")
            n[0] = "sdiv"        # `table[4 * i / -4]`: retail subtracts 4 * i from the address (0x45f05d); no compiler divides by 0xfffffffc
        for c in n:
            if isinstance(c, list):
                self.divisors(c)

    @functools.cached_property
    def pe(self):
        import spsolve
        return spsolve.PE(os.path.join(spsolve.GAME, spsolve.FILE[self.target]))

    def code(self, va, n):
        return self.pe.rd(va - self.delta, n)

    def in_code(self, va):
        """lies va in an executable section?  (A DLL's hand-written section can stand behind its data.)"""
        return self.pe.incode(va - self.delta)

    def reads_args(self, va):
        """stack argument bytes the function's first straight run of code reads: for one without a usable tree, whose prototype is a guess"""
        import capstone
        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        sp = most = 0
        for _a, _n, m, o in md.disasm_lite(self.code(va, 96), va):
            for q in re.finditer(r"(\w+) ptr \[esp(?: \+ (\w+))?\]", o):
                k = int(q.group(2) or "0", 0) - sp
                if k >= 4:
                    most = max(most, (k - 4 + 4) & ~3)
            if m == "push":
                sp += 4
            elif m == "pop":
                sp -= 4
            elif m in ("sub", "add") and re.match(r"esp, (\w+)$", o) and o[5].isdigit():
                sp += int(o[5:], 0) * (1 if m == "sub" else -1)
            elif m.startswith(("j", "ret", "call", "leave")) or re.match(r"esp\b", o) and m not in ("test", "cmp"):
                break
        return most

    def guessed(self, va):
        """is the prototype of a function without a usable tree short of arguments?"""
        if not hasattr(self, "_g"):
            self._g = {}
        if va not in self._g:
            r = self.F[va]
            bad = not r["has"] or r["jumpout"]
            f = self.T[r["type"]] if r.get("type", -1) >= 0 else {}
            n = sum((max(self.T[a["t"]]["sz"], 1) + 3) & ~3 for a in f.get("args", []) if a["loc"][0] == "s") if f.get("k") == "func" else 0
            self._g[va] = bad and self.reads_args(va) > n
        return self._g[va]

    def switch(self, ea, chunks):
        """does the table of pointers at ea lead into the function itself?  A `switch` the decompiler took for a call"""
        import struct
        for k in range(4):
            b = self.code(ea + 4 * k, 4)
            v = struct.unpack("<I", b)[0] + self.delta if len(b) == 4 else 0
            if any(x < v < y for x, y in chunks):
                return True
        return False

    def copies(self, ea):
        """is the instruction at ea a call of memcpy?"""
        import struct
        b = self.code(ea, 5) if ea else b""
        return len(b) == 5 and b[0] == 0xe8 and "memcpy" in self.F.get(ea + 5 + struct.unpack("<i", b[1:])[0] & 0xffffffff, {}).get("name", "")

    def f2i(self, r):
        """the conversion of a function's (int) casts: truncating through __ftol, or rounding where it has a bare `fistp` instead (7 functions of the SGL)"""
        import capstone
        import spsolve
        if not hasattr(self, "f2i_code"):
            self.f2i_code = (spsolve.PE(os.path.join(spsolve.GAME, spsolve.FILE[self.target])), {va for va, n in self.name.items() if "ftol" in n})
        (pe, ftols), md = self.f2i_code, capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        bare = calls = False
        for a, b in r.get("chunks", []):
            for _i, _n, m, o in md.disasm_lite(pe.rd(a - self.delta, b - a), a):
                bare |= m in ("fistp", "fist")
                calls |= m == "call" and o.startswith("0x") and int(o, 16) in ftols
        if bare and calls:
            raise ValueError("fistp beside __ftol in %x: which cast is which?" % r["va"])
        return "F2IR" if bare else "F2I"

    def cmpwidth(self, ea):
        """operand size of the compare instruction whose result the tree node at ea is"""
        if not hasattr(self, "cw"):
            import bisect, pickle
            import capstone
            import spsolve
            exe = os.path.join(spsolve.GAME, spsolve.FILE[self.target])
            fn = os.path.join(self.dir, "cmpwidth2.pkl")
            key = (os.path.getmtime(exe), os.path.getmtime(os.path.join(self.dir, "ctree.jsonl")))
            c = pickle.load(open(fn, "rb")) if os.path.exists(fn) else (None, None)
            if c[0] != key:
                pe, md, w = spsolve.PE(exe), capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32), {}
                for r in self.F.values():
                    for a, b in ((x - self.delta, y - self.delta) for x, y in r.get("chunks", [])):
                        was = ""
                        for i, _n, m, o in md.disasm_lite(pe.rd(a, b - a), a):
                            was, prev = m, was
                            if m == "cmp" or m == "test" and not prev.startswith("set"):      # `cmp; setl al; test al, al`: the first one counts
                                w[i] = 1 if re.search(r"byte ptr|\b[abcd][lh]\b", o) else 2 if re.search(r"(?<!d)word ptr|(?<!e)\b[abcd]x\b|(?<!e)\b(si|di|bp)\b", o) else 4
                c = (key, w)
                pickle.dump(c, open(fn + ".%d" % os.getpid(), "wb"))
                os.replace(fn + ".%d" % os.getpid(), fn)
            self.cw, self.cwk = c[1], sorted(c[1])
        import bisect
        ea -= self.delta
        i = bisect.bisect_right(self.cwk, ea) - 1
        return self.cw[self.cwk[i]] if i >= 0 and ea - self.cwk[i] <= 12 else 0      # 0: unknown

    def kb(self):
        self.name, self.doc, self.gtype = {}, {}, {}
        local = {v["n"] for r in self.F.values() for v in r.get("lvars", [])} | {m["n"] for t in self.T for m in t.get("m", [])}
        p = os.path.join(ROOT, "kb", "names.tsv" if self.target == "p3" else "names.%s.tsv" % self.target)
        used = set(KEYWORDS)
        if os.path.exists(p):
            for r in csv.DictReader(open(p, encoding="utf-8"), delimiter="\t", quoting=csv.QUOTE_NONE):
                va, n = self.at(r["va"]), cid(r["name"])
                if n in used or n in local:
                    n = "%s_%x" % (n, va)
                used.add(n)
                self.name[va] = n
                self.doc[va] = r.get("doc") or ""
        for va, r in self.F.items():
            if va not in self.name:
                n = r["name"]
                n = cid(n) if not n.startswith("?") else "lib_%x" % va
                n = re.sub(r"^sub_[0-9A-F]+$", "f_%x" % va, n)
                if n in used or n in KEYWORDS:
                    n = "%s_%x" % (n, va)
                used.add(n)
                self.name[va] = n
        for va, r in self.G.items():
            if va in self.name:
                continue
            n = cid(r["n"]) if r["n"] else ""
            m = re.match(r"^(dword|word|byte|flt|dbl|qword|unk|off|stru|asc|tbyte|xmmword)_[0-9A-F]+$", n)
            n = "g_%x" % va if m or not n else "%s_%x" % (n, va)
            used.add(n)
            self.name[va] = n
        for va, r in self.IMP.items():
            n = "imp_" + cid(r["n"])
            if n in used or n in local:
                n = "%s_%x" % (n, va)
            used.add(n)
            self.name[va] = n

    def modules(self):
        """[(lo, hi, name, title, doc)]"""
        p = os.path.join(ROOT, "kb", "modules.tsv" if self.target == "p3" else "modules.%s.tsv" % self.target)
        out = []
        if os.path.exists(p):
            for r in csv.DictReader(open(p, encoding="utf-8"), delimiter="\t", quoting=csv.QUOTE_NONE):
                out.append((self.at(r["va_start"]), self.at(r["va_end"]), cid(r["module"]), r.get("title") or "", r.get("doc") or ""))
        out.sort()
        return out


# ---------------------------------------------------------------------------------------------------------------- C types
class Types:
    def __init__(self, T):
        self.T = T
        self.need = {}       # struct name -> type index, in first-use order
        self.blobs = set()

    def k(self, i):
        return self.T[i]["k"] if i is not None and i >= 0 else "unk"

    def sz(self, i):
        return self.T[i]["sz"] if i is not None and i >= 0 else 4

    def scalar(self, i):
        """(kind, size, unsigned) — kind i(nt) f(loat) p(ointer) v(oid) s(truct) a(rray) fn"""
        if i is None or i < 0:
            return ("i", 4, 0)
        t = self.T[i]
        k = t["k"]
        if k == "int":
            return ("i", t["sz"], t["u"]) if t["sz"] in (1, 2, 4, 8) else ("s", t["sz"], 0)
        if k == "bool":
            return ("i", t["sz"] if t["sz"] > 0 else 1, 1)
        if k == "enum":
            return ("i", t["sz"] if t["sz"] > 0 else 4, 1)
        if k == "unk":
            return ("i", t["sz"], 1) if t["sz"] in (1, 2, 4, 8) else ("s", t["sz"], 0)
        if k == "flt":
            return ("f", t["sz"], 0)
        return ({"ptr": "p", "void": "v", "struct": "s", "union": "s", "arr": "a", "func": "fn"}[k], t["sz"], 1)

    KB = None

    @classmethod
    def kbnames(cls):
        if cls.KB is None:
            p = os.path.join(ROOT, "kb", "types.h")
            t = open(p).read() if os.path.exists(p) else ""
            cls.KB = set(re.findall(r"^typedef (?:struct|union) (\w+) \{", t, re.M))
        return cls.KB

    KBW = None

    @classmethod
    def kbwords(cls):
        """every identifier kb/types.h spells (its enum members): the others have no definition here"""
        if cls.KBW is None:
            p = os.path.join(ROOT, "kb", "types.h")
            cls.KBW = set(re.findall(r"[A-Za-z_]\w*", re.sub(r"/\*.*?\*/|//[^\n]*", "", open(p).read(), flags=re.S))) if os.path.exists(p) else set()
        return cls.KBW

    def sname(self, i):
        t = self.T[i]
        n = cid(t["name"]) if t["name"] else "anon_%d" % i
        n = re.sub(r"_{2,}", "_", n.replace("$", "")).strip("_") if "$" in t["name"] else n
        n = "s_" + n if n[0].isdigit() else n
        self.need.setdefault(n, i)
        return n

    def base(self, i):
        kind, sz, u = self.scalar(i)
        if kind == "i":
            return ("u" if u else "") + "int%d_t" % (sz * 8)
        if kind == "f":
            return {4: "float", 8: "double"}.get(sz, "long double")
        if kind == "v":
            return "void"
        if i >= 0 and self.T[i]["k"] in ("struct", "union") and self.T[i]["name"] in self.kbnames():
            return self.T[i]["name"]
        if i >= 0 and self.T[i]["k"] in ("struct", "union"):
            return self.T[i]["k"] + " " + self.sname(i)
        if sz <= 0:
            return "uint8_t"
        self.blobs.add(sz)
        return "blob%d_t" % sz

    def decl(self, i, name="", depth=0):
        """a C declaration of `name` with type i (name "" = the abstract type)"""
        if i is None or i < 0:
            return ("int32_t " + name).rstrip()
        t = self.T[i]
        k = t["k"]
        if k == "ptr":
            to = t["to"]
            tk = self.k(to)
            if tk == "func":
                return self.fdecl(to, "*" + name, paren=True, depth=depth)
            if tk == "arr":
                return self.decl(to, "(*%s)" % name, depth)
            if tk in ("unk", "int") and self.T[to]["sz"] <= 0:
                return "void *" + name
            return self.decl(to, "*" + name, depth)
        if k == "arr":
            n = t["n"]
            return self.decl(t["of"], "%s[%s]" % (name, n if n else ""), depth)
        if k == "func":
            return self.fdecl(i, name, depth=depth)
        b = self.base(i)
        return (b + " " + name).rstrip()

    def fdecl(self, i, name, paren=False, args=None, depth=0):
        t = self.T[i]
        cc = CC.get(t.get("cc", 0x30) & 0xf0, "CDECL")
        if args is None:
            a = [self.param(x["t"], depth) for x in t.get("args", [])]
        else:
            a = args
        if (t.get("cc", 0) & 0xf0) == 0x40:
            a = a + ["..."] if a else ["..."]
        elif not a:
            a = ["void"]
        ccs = "" if cc == "CDECL" else cc + " "
        nm = ("(%s%s)" % (ccs, name)) if paren else ccs + name
        r = t.get("ret", -1)
        if self.k(r) == "ptr" and self.k(self.T[r]["to"]) == "func":      # two conventions in one declarator: gcc mixes them up
            return "void *%s(%s)" % (nm, ", ".join(a))
        return self.decl(r, "%s(%s)" % (nm, ", ".join(a)), depth + 1)

    def param(self, ti, depth=0, name=""):
        if ti >= 0 and self.T[ti]["k"] == "arr":
            return self.decl(self.T[ti]["of"], "*" + name, depth)
        return self.decl(ti, name, depth)

    def same(self, a, b):
        if a == b:
            return True
        if a is None or b is None or a < 0 or b < 0:
            return False
        return self.decl(a) == self.decl(b)


# ---------------------------------------------------------------------------------------------------------------- one function
ASG = {"asg": "=", "asgadd": "+=", "asgsub": "-=", "asgmul": "*=", "asgbor": "|=", "asgband": "&=", "asgxor": "^=", "asgshl": "<<=",
       "asgsshr": ">>=", "asgushr": ">>=", "asgsdiv": "/=", "asgudiv": "/=", "asgsmod": "%=", "asgumod": "%="}
# op -> (C operator, precedence, required signedness of the operands: None any, 0 signed, 1 unsigned)
BIN = {"mul": ("*", 13, None), "fmul": ("*", 13, None), "sdiv": ("/", 13, 0), "udiv": ("/", 13, 1), "fdiv": ("/", 13, None), "smod": ("%", 13, 0),
       "umod": ("%", 13, 1), "add": ("+", 12, None), "sub": ("-", 12, None), "fadd": ("+", 12, None), "fsub": ("-", 12, None), "shl": ("<<", 11, None),
       "sshr": (">>", 11, 0), "ushr": (">>", 11, 1), "slt": ("<", 10, 0), "ult": ("<", 10, 1), "sle": ("<=", 10, 0), "ule": ("<=", 10, 1),
       "sgt": (">", 10, 0), "ugt": (">", 10, 1), "sge": (">=", 10, 0), "uge": (">=", 10, 1), "eq": ("==", 9, None), "ne": ("!=", 9, None),
       "band": ("&", 8, None), "xor": ("^", 7, None), "bor": ("|", 6, None), "land": ("&&", 5, None), "lor": ("||", 4, None)}
LV = ("var", "obj", "ptr", "idx", "memref", "memptr")
INT, UINT = ("i", 4, 0), ("i", 4, 1)


class Fn:
    def __init__(self, db, ty, r):
        self.db, self.ty, self.r = db, ty, r
        self.va = r["va"]
        self.lv = r["lvars"]
        self.issues = []
        self.callees, self.globals = set(), {}
        self.used = collections.Counter()
        self.tmp = 0
        self.names()
        self.rooms_only()
        x = db.eh.info(self.va)
        self.eh = eh.Frame(db.eh, r, x, ehfix.GOES_ON.get(self.va)) if x and (x.steps or x.catches) else None
        self.escape()

    def issue(self, kind, what=""):
        self.issues.append((kind, what))

    def f2i(self):
        if not hasattr(self, "f2i_"):
            self.f2i_ = self.db.f2i(self.r)
        return self.f2i_

    # ---- locals
    def names(self):
        used = set(KEYWORDS)
        self.vn = []
        for i, v in enumerate(self.lv):
            n = cid(v["n"]) if v["n"] else "u%d" % i
            if n in KEYWORDS and n != "this" or n in used or n in ("db",):
                n = "%s_%d" % (n, i)
            used.add(n)
            self.vn.append(n)

    def rooms_only(self):
        """`push ecx; mov ecx, esp; push text; call CString::CString`: the push only makes room for an object passed by value, the
        constructor fills it.  The tree stores a register nobody set there: nothing is lost.  → self.room, the variables only read so"""
        def bare(a):
            while a[0] == "cast":
                a = a[3]
            return a
        reads, rooms = collections.Counter(), collections.Counter()

        def walk(n):
            if not isinstance(n, list):
                return
            if n and isinstance(n[0], str) and len(n) >= 4:
                if n[0] == "expr" and isinstance(n[3], list) and n[3][0] == "asg" and bare(n[3][4])[0] == "var":
                    i, x = bare(n[3][4])[3], n[3][3]
                    while x[0] in ("idx", "memref"):
                        x = x[3]
                    if self.lv[i].get("reg") in (8, 12, 16) and x[0] == "var" and "stk" in self.lv[x[3]] and self.makes_room(n[3][1]):
                        rooms[i] += 1
                if n[0] == "var":
                    reads[n[3]] += 1
            for c in n:
                walk(c)
        walk(self.r["body"])
        self.room = {i for i, n in rooms.items() if n == reads[i]}

    def makes_room(self, ea):
        """is the instruction at ea a `push` of a register whose place the next instructions take the address of?"""
        b = self.db.code(ea, 28)
        if not b or b[0] not in (0x50, 0x51, 0x52):
            return False
        import capstone
        if not hasattr(DB, "md"):
            DB.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        for k, i in enumerate(DB.md.disasm(b[1:], ea + 1)):
            if i.mnemonic == "mov" and i.op_str.endswith(", esp"):
                return True
            if k > 6 or i.mnemonic in ("push", "pop", "call") or i.mnemonic[0] == "j":
                return False
        return False

    def escape(self):
        """which locals have their address taken; which must share one frame struct (see the module docstring)"""
        esc = set()
        self.refs = collections.Counter()
        T = self.ty

        def base(e):
            while e[0] in ("memref", "idx"):
                if e[0] == "idx" and T.k(e[3][2]) != "arr":
                    return None
                e = e[3]
            return e[3] if e[0] == "var" else None

        def walk(n, ctx):
            if not isinstance(n, list):
                return
            if n and isinstance(n[0], str) and len(n) >= 3:
                if n[0] == "var":
                    self.used[n[3]] += 1
                    if (T.k(n[2]) == "arr" or T.k(self.lv[n[3]]["t"]) == "arr" and T.k(n[2]) == "ptr") and ctx != "idx0":
                        esc.add(n[3])
                    return
                if n[0] == "ref":
                    if n[3][0] == "var":
                        self.refs[n[3][3]] += 1
                    b = base(n[3])
                    if b is not None:
                        esc.add(b)
                if n[0] == "idx" and n[3][0] == "var" and T.k(n[3][2]) == "arr":
                    walk(n[3], "idx0" if n[4][0] == "num" and n[4][3] < max(1, T.T[n[3][2]].get("n", 0)) else "idx")
                    walk(n[4], None)
                    return
                if n[0] == "call" and n[3][0] == "helper" and n[3][3] in ("va_start", "va_arg", "va_copy"):
                    self.issue("vararg")
                for c in n[3:]:
                    walk(c, n[0])
            else:
                for c in n:
                    walk(c, ctx)
        walk(self.r["body"], None)
        self.esc = esc
        # read, never assigned: only a callee can have set it, through the address of a local below it (an out structure with a hole in it)
        written = self.written = set()
        self.swof = {}
        self.fpuflags = []       # (address, register, variable): C0, C2, C3 as a float compare sets them

        def writes(n):
            if isinstance(n, list):
                if len(n) >= 4 and isinstance(n[0], str) and (n[0] in ASG or n[0] in ("preinc", "predec", "postinc", "postdec")):
                    x = n[3]
                    while isinstance(x, list) and x and x[0] in ("memref", "idx", "cast", "call"):
                        x = (x[4] or [None])[0] if x[0] == "call" else x[3]
                    if isinstance(x, list) and x and x[0] == "var":
                        written.add(x[3])
                        if self.lv[x[3]].get("reg") in (181, 182, 183) and n[0] == "asg":
                            self.fpuflags.append((n[1], self.lv[x[3]]["reg"], x[3]))
                for c in n:
                    writes(c)
        writes(self.r["body"])
        self.written = written
        # an assignment that also reads (`v31 += v31 / 5`) does not make a local's first value
        first = set()

        def firsts(n):
            if isinstance(n, list):
                if len(n) >= 4 and n[0] == "asg":
                    x = n[3]
                    while isinstance(x, list) and x and x[0] in ("memref", "idx", "cast", "call"):
                        x = (x[4] or [None])[0] if x[0] == "call" else x[3]
                    if isinstance(x, list) and x and x[0] == "var" and not (n[3][0] == "var" and reads(n[4], x[3])):
                        first.add(x[3])
                for c in n:
                    firsts(c)

        def reads(n, i):
            return isinstance(n, list) and (len(n) == 4 and n[0] == "var" and n[3] == i or any(reads(c, i) for c in n))
        firsts(self.r["body"])
        # the address of a scalar that is indexed or walked: an array the decompiler saw only the first elements of.  It may reach every
        # local behind it
        walked = set()

        def walks(n):
            if not isinstance(n, list):
                return
            if len(n) >= 5 and n[0] in ("add", "sub", "idx", "asg", "asgadd"):
                for a, b in ((n[3], n[4]), (n[4], n[3])):
                    while a[0] == "cast":
                        a = a[3]
                    if a[0] != "ref" or n[0] != "asg" and b[0] == "num" or n[0] == "asg" and (a is n[3] or b[0] != "var" or b[3] not in stepped):
                        continue
                    q = a[3]
                    if q[0] == "var" and T.k(self.lv[q[3]]["t"]) not in ("struct", "union", "arr"):
                        walked.add(q[3])
            for c in n:
                walks(c)
        stepped = set()

        def steps(n):
            if isinstance(n, list):
                if len(n) >= 4 and n[0] in ("preinc", "postinc", "asgadd", "predec", "postdec", "asgsub") and n[3][0] == "var":
                    stepped.add(n[3][3])
                for c in n:
                    steps(c)
        steps(self.r["body"])
        walks(self.r["body"])
        # and below it: `v28[2 * i - 1]`, `*(p - 9)` with p = &v29 read the locals in front of the one that is named
        low, starts = collections.Counter(), collections.defaultdict(set)

        def bare(a):
            while a[0] == "cast":
                a = a[3]
            return a

        def below(n):
            """the constant an index takes off"""
            n = bare(n)
            if n[0] == "num":
                v = n[3] & 0xffffffff
                return (1 << 32) - v if v >> 31 else 0
            if n[0] == "sub" and bare(n[4])[0] == "num":
                return bare(n[4])[3]
            if n[0] == "add" and bare(n[4])[0] == "num":
                return below(n[4])
            return 0

        def origins(n):
            if isinstance(n, list):
                if len(n) >= 5 and n[0] == "asg" and n[3][0] == "var":
                    a = bare(n[4])
                    a = a[3] if a[0] == "ref" else a
                    if a[0] == "var" and (a is not bare(n[4]) or T.k(self.lv[a[3]]["t"]) == "arr"):
                        starts[n[3][3]].add(a[3])
                for c in n:
                    origins(c)

        def lows(n):
            if isinstance(n, list):
                if len(n) >= 5 and n[0] in ("idx", "sub"):
                    a = bare(n[3])
                    k = below(n[4]) if n[0] == "idx" else bare(n[4])[3] if bare(n[4])[0] == "num" else 0
                    if a[0] == "var" and 0 < k < 4096:
                        t = T.T[n[3][2]] if n[3][2] >= 0 else {}
                        k *= max(T.sz(t.get("to", t.get("of", -1))), 1) if t.get("k") in ("ptr", "arr") else 1
                        for i in ([a[3]] if T.k(self.lv[a[3]]["t"]) == "arr" else starts[a[3]]):
                            low[i] = max(low[i], k)
                for c in n:
                    lows(c)
        origins(self.r["body"])
        lows(self.r["body"])
        # a callee takes a bigger structure than the local declared at that place: what lies behind the local belongs to it
        room = collections.Counter()

        def rooms(n):
            if isinstance(n, list):
                if len(n) >= 7 and n[0] == "call" and n[3][0] != "helper":
                    ft = self.db.F[n[3][3]].get("type", -1) if n[3][0] == "obj" and n[3][3] in self.db.F else n[6]
                    ps = T.T[ft].get("args", []) if T.k(ft) == "func" else []
                    to = [n[3][3]] if n[3][0] == "obj" else [x + self.db.delta for x in self.db.icalls.get(n[1] - self.db.delta, [])]
                    for k, a in enumerate(n[4]):             # and what it, or a function behind it, really touches there (a record whose owner the tree keeps apart, 0x5244f0)
                        a, at = bare(a), 0
                        if a[0] == "add" and bare(a[4])[0] == "num" and bare(a[3])[0] in ("ref", "var"):
                            t = T.T[a[3][2]] if a[3][2] >= 0 else {}
                            at, a = bare(a[4])[3] * (max(T.sz(t.get("to", t.get("of", -1))), 1) if t.get("k") in ("ptr", "arr") else 1), bare(a[3])
                        a = a[3] if a[0] == "ref" else a if a[0] == "var" and T.k(self.lv[a[3]]["t"]) == "arr" else None
                        while a and a[0] in ("memref", "idx"):
                            if a[0] == "idx" and a[4][0] != "num":
                                break
                            at += (a[4] if T.k(a[3][2]) == "struct" else 0) if a[0] == "memref" else a[4][3] * T.sz(a[2])
                            a = a[3]
                        far = max((self.db.reach.get((x, k), 0) for x in to), default=0)
                        if a and a[0] == "var" and far and 0 <= at < 4096:
                            room[a[3]] = max(room[a[3]], at + far)
                    for a, p in zip(n[4], ps):
                        while a[0] == "cast":
                            a = a[3]
                        to = T.T[p["t"]]["to"] if T.k(p["t"]) == "ptr" else -1
                        a = a[3] if a[0] == "ref" else a if a[0] == "var" and T.k(self.lv[a[3]]["t"]) == "arr" else None
                        at = 0          # `(op_t *)&op.data.field`: the structure starts inside the local
                        while a and a[0] in ("memref", "idx"):
                            if a[0] == "memref":
                                at += a[4] if T.k(a[3][2]) == "struct" else 0
                            elif T.k(a[3][2]) == "arr" and a[4][0] == "num":
                                at += a[4][3] * T.sz(a[2])
                            else:
                                break
                            a = a[3]
                        if a and a[0] == "var" and T.k(to) in ("struct", "union"):
                            room[a[3]] = max(room[a[3]], at + T.sz(to))
                for c in n:
                    rooms(c)
        rooms(self.r["body"])
        orphan = {i for i, v in enumerate(self.lv) if "stk" in v and not v.get("arg") and self.used[i] and i not in first and i not in esc}
        # the mirror image: a local that is set and never read.  Retail's compiler drops such a store, unless a callee reads the place
        # through the address of a local below it: the rest of a record (a building's type and owner behind the costs it asks for).
        # Not the exception state: numbers only, in the frame's last place
        stores = collections.defaultdict(list)

        def sets(n):
            if isinstance(n, list):
                if len(n) >= 5 and n[0] == "asg" and n[3][0] == "var":
                    stores[n[3][3]].append(n[4][0])
                for c in n:
                    sets(c)
        sets(self.r["body"])
        top = min((v["stk"] for v in self.lv if "stk" in v and v.get("arg")), default=1 << 30)
        last = max((v["stk"] for i, v in enumerate(self.lv) if "stk" in v and v["stk"] < top and self.used[i] and v["n"] != "retaddr"), default=0)
        sink = {i for i, v in enumerate(self.lv) if "stk" in v and not v.get("arg") and i not in esc and stores[i] and self.used[i] == len(stores[i])
                   and v["stk"] < top and not (v["stk"] == last and set(stores[i]) == {"num"})}
        orphan |= sink
        self.frame = {}          # var index -> "fr.name"
        self.clusters = []
        # `p >= &retaddr`: the end of the array in front of it
        self.ends = {i for i, v in enumerate(self.lv) if v["n"] == "retaddr" and i in esc and self.used[i] == self.refs[i]}
        stk = sorted((v["stk"], i) for i, v in enumerate(self.lv) if "stk" in v and not v.get("arg") and (v["n"] != "retaddr" or i in self.ends))
        # after a real alloca (its size is no constant) the array at the bottom of the frame is what esp points at: the new block
        self.sp = next((i for o, i in stk if self.vn[i] and T.k(self.lv[i]["t"]) == "arr"), None) if self.allocas(self.r["body"]) else None
        if self.sp is not None:
            stk = [x for x in stk if x[1] != self.sp]
            self.frame[self.sp] = "(*(%s)sp_)" % T.decl(self.lv[self.sp]["t"], "(*)")
        args = sorted((v["stk"], i) for i, v in enumerate(self.lv) if "stk" in v and v.get("arg"))
        homes = args[0][0] if args else 1 << 30      # from here on: the arguments' own places, reused for locals
        whole = None
        if self.eh:              # what the unwind steps work on: one block, at retail's offsets
            whole = [x for x in stk + args if self.eh.withargs or x[0] < homes]
            # an argument whose place the compiler uses again lives in a register from then on: it stays the parameter, its place gets the value once
            self.eh.twice = [(o, i) for o, i in args if i not in esc and any(j != i and p < o + 4 and o < p + self.size(j) for p, j in whole)] if self.eh.withargs else []
            whole = [x for x in whole if x not in self.eh.twice]
            stk, args = ([], []) if self.eh.withargs else ([x for x in stk if x[0] >= homes], args)
        for group, isarg in ((stk, 0), (args, 1)):
            k, taken = 0, set()
            while k < len(group):
                o, i = group[k]
                big = T.k(self.lv[i]["t"]) in ("struct", "union") or (T.k(self.lv[i]["t"]) == "arr" and T.sz(self.lv[i]["t"]) >= 64)
                # (a structure is whole by itself, unless such stores follow it at once: an array of eight that got the type of its first five)
                more = k + 1 < len(group) and (group[k + 1][1] in self.ends or group[k + 1][1] in sink and group[k + 1][0] <= o + self.size(i) + 3)
                if i not in esc or big and room[i] <= self.size(i) and not more:
                    k += 1
                    continue
                run, end = [(o, i)], o + max(self.size(i), 1, room[i])
                j = k + 1
                while j < len(group) and (group[j][0] <= end + 3 or not isarg and group[j][0] < homes and any(x[1] in walked for x in run)):
                    run.append(group[j])
                    end = max(end, group[j][0] + max(self.size(group[j][1]), 1, room[group[j][1]]))
                    j += 1
                m = j
                while m < len(group) and group[m][1] not in esc:
                    if group[m][1] in orphan:
                        run += group[j:m + 1]
                        end = max([end] + [x[0] + max(self.size(x[1]), 1) for x in group[j:m + 1]])
                        j = m + 1
                    m += 1
                # variables below the escaping one that overlap it, or that a negative index reaches
                b = k - 1
                least = min(x - low[y] for x, y in run)
                while b >= 0 and group[b][0] + self.size(group[b][1]) > min(o, least) and group[b][1] not in taken:
                    run.insert(0, group[b])
                    b -= 1
                # it touches the block before: the two are one, as in retail's frame.  What a callee writes or an index reaches beyond its variable lands
                # on the same neighbour (three arrays of four words filled by one callee, 0x5f2a20: `p - 8` from the third read beside the first)
                if b >= 0 and self.clusters and self.clusters[-1][2] == isarg and group[b][1] in taken and self.clusters[-1][1] >= min(x[0] for x in run) \
                        and not {x[1] for x in self.clusters[-1][0]} & {x[1] for x in run}:
                    prev = self.clusters.pop()
                    run, end = prev[0] + run, max(end, prev[1])
                # the frame goes on behind it with nothing the tree names: what a callee fills through this address (a third coordinate
                # nobody reads) lands there in retail, and in the port's other variables unless the room up to the next local is kept
                if not isarg:
                    # (without arguments the return address is not known: frsize leaves out the saved registers and pushed arguments)
                    end = max(end, group[j][0] if j < len(group) and group[j][0] < homes else max(homes if args else self.r.get("frsize", 0) + 64, end + 16))
                if len(run) > 1 or end > o + max(self.size(i), 1):
                    taken |= {x[1] for x in run}
                    self.clusters.append((run, end, isarg))
                k = j
        if whole is not None:
            lo = min([self.eh.bp - 16] + [x[0] for x in whole + self.eh.twice] + [self.eh.bp + d for d in self.eh.touch]) - self.eh.bp & ~3
            hi = max([self.eh.bp] + [x[0] + max(self.size(x[1]), 1) for x in whole + self.eh.twice] + [self.eh.bp + d + 4 for d in self.eh.touch]) - self.eh.bp + 3 & ~3
            self.eh.lo, self.eh.hi = lo, hi
            self.clusters.append((sorted(whole), hi, 2))
        for c, (run, end, isarg) in enumerate(self.clusters):
            fr = ("args%d" if isarg == 1 else "fr%d") % c
            for o, i in run:
                self.frame[i] = "%s.%s" % (fr, self.vn[i])

    def allocas(self, n):
        if not isinstance(n, list):
            return False
        return len(n) > 4 and n[0] == "call" and n[3][0] == "helper" and n[3][3] == "alloca" and n[4][0][0] != "num" or any(map(self.allocas, n))

    def size(self, i):
        s = self.ty.sz(self.lv[i]["t"])
        return s if s > 0 else self.lv[i]["w"]

    def var(self, i):
        return self.frame.get(i, self.vn[i])

    # ---- expressions: return (text, precedence, C type tuple as `scalar`)
    def p(self, t, prec):
        return t[0] if t[1] >= prec else "(" + t[0] + ")"

    def cast(self, ti, e, text=None):
        return "(%s)%s" % (self.ty.decl(ti), text or self.p(e, 14))

    def coerce(self, e, want, t):
        """text of e such that its C type has the size and signedness `want` = (kind, size, unsigned)"""
        have = t[2]
        if have[0] == "p" and want[0] == "i":
            return ("(%sint32_t)%s" % ("u" if want[2] else "", self.p(t, 14)), 14, want)
        if have[0] == "i" and want[0] == "i" and (have[1], have[2]) != (want[1], want[2]):
            return ("(%sint%d_t)%s" % ("u" if want[2] else "", want[1] * 8, self.p(t, 14)), 14, want)
        return t

    def val(self, e):
        """the expression with the integer type its node says (what a widening, a compare or a division looks at)"""
        t = self.e(e)
        n = self.ty.scalar(e[2])
        if n[0] == "i" and t[2][0] == "i" and n[1] >= 4 and (t[2][1], t[2][2]) != (n[1], n[2]):
            if t[2][1] < 4 and n[1] == 4:      # promoted by C as retail extended it
                return t
            return self.coerce(e, n, t)
        if n[0] == "i" and n[1] < 4 and t[2] == ("i", n[1], 1 - n[2]):      # the node reads the variable with the other sign than it is declared
            return self.coerce(e, n, t)
        return t

    @staticmethod
    def promote(s):
        return INT if s[0] == "i" and s[1] < 4 else s

    def usual(self, a, b):
        if a[0] == "f" or b[0] == "f":
            return max((x for x in (a, b) if x[0] == "f"), key=lambda x: x[1])
        if a[0] == "p":
            return a
        if b[0] == "p":
            return b
        a, b = self.promote(a), self.promote(b)
        if a[1] == b[1]:
            return ("i", a[1], a[2] | b[2])
        return a if a[1] > b[1] else b

    def has(self, e, kinds):
        if not isinstance(e, list):
            return False
        if e and isinstance(e[0], str) and len(e) >= 3:
            if e[0] == "call" and "call" in kinds and e[3][0] != "helper":
                return True
            if e[0] in kinds and e[0] != "call":
                return True
            if e[0] in ("ref",):
                b = e[3]
                return self.has(b[3], kinds) if b[0] in ("ptr", "memptr") else any(self.has(c, kinds) for c in b[3:])
            return any(self.has(c, kinds) for c in e[3:])
        return any(self.has(c, kinds) for c in e)

    WRITES = ("call", "preinc", "predec", "postinc", "postdec") + tuple(ASG)
    READS = ("ptr", "idx", "obj", "memptr")

    def lastea(self, e):
        m = 0
        if isinstance(e, list):
            if e and isinstance(e[0], str) and len(e) >= 3:
                m = e[1] if isinstance(e[1], int) and self.va <= e[1] else 0
                if e[0] == "call":
                    return m
            for c in e:
                if isinstance(c, list):
                    m = max(m, self.lastea(c))
        return m

    def actea(self, e, kinds):
        """address of the last call / store (or, for a plain operand, the last load) in e: not of the arithmetic around it"""
        m = 0
        if isinstance(e, list):
            if e and isinstance(e[0], str) and len(e) >= 3 and (e[0] in kinds or e[0] == "var" and kinds is self.READS) and isinstance(e[1], int) and self.va <= e[1]:
                m = e[1] if e[0] != "call" or e[3][0] != "helper" else 0
            for c in e:
                if isinstance(c, list):
                    m = max(m, self.actea(c, kinds))
        return m

    def sequence(self, items, rtl):
        """items = sibling operands.  When one has side effects and another reads or writes memory, their order matters and C leaves
        it open: return {index: temp name} + the statements that evaluate them in retail's order"""
        eff = [self.has(x, self.WRITES) for x in items]
        if not any(eff):
            return {}, []
        rd = [f or self.has(x, self.READS) or (x[0] == "var" and any(self.writes_var(y, x[3]) for y in items if y is not x)) for x, f in zip(items, eff)]
        if sum(rd) < 2:
            return {}, []
        idx = [i for i in range(len(items)) if rd[i]]
        order = list(reversed(idx)) if rtl else idx
        ea = {i: self.actea(items[i], self.WRITES if eff[i] else self.READS) for i in idx}
        if all(ea.values()) and len(set(ea.values())) == len(ea):
            order = sorted(idx, key=lambda i: ea[i])
        elif not rtl:                # no address: what has effects comes first (a value read before a call would have to survive it)
            order = sorted(idx, key=lambda i: not eff[i])
        names, out = {}, []
        for i in order:
            t = self.e(items[i])
            self.tmp += 1
            n = "t%d" % self.tmp
            names[i] = n
            out.append("%s = %s;" % (self.tdecl(items[i], t, n), t[0]))
        return names, out

    def writes_var(self, e, v):
        if not isinstance(e, list):
            return False
        if e and isinstance(e[0], str) and len(e) >= 4 and (e[0] in ASG or e[0] in ("preinc", "predec", "postinc", "postdec")) and \
                e[3][0] == "var" and e[3][3] == v:
            return True
        return any(self.writes_var(c, v) for c in e if isinstance(c, list))

    def tdecl(self, e, t, n):
        k = t[2]
        if k[0] == "i":
            return "%sint%d_t %s" % ("u" if k[2] else "", k[1] * 8, n)
        if k[0] == "f":
            return "long double " + n
        if self.ty.k(e[2]) == "arr":
            return self.ty.decl(self.ty.T[e[2]]["of"], "*" + n)
        if self.ty.k(e[2]) == "func":
            return "void *" + n
        return self.ty.decl(e[2], n)

    def num(self, v, ti):
        k, sz, u = self.ty.scalar(ti)
        if ti >= 0 and self.ty.T[ti]["k"] == "enum":
            for n, x in self.ty.T[ti].get("e", []):
                if x & 0xffffffff == v & 0xffffffff and n in self.ty.kbwords():
                    return (n, 16, INT)
        if k == "p":
            if v in self.db.F and v in self.db.name:
                self.callees.add(v)
                return ("(%s)FNPTR(%s, %#x)" % (self.ty.decl(ti), self.db.name[v], v), 14, (k, 4, 1))
            return ("(%s)%s" % (self.ty.decl(ti), hex(v & 0xffffffff) if v > 9 else v), 14, (k, 4, 1)) if v else ("0", 16, INT)
        sz = max(sz, 1)
        v &= (1 << (8 * sz)) - 1
        if not u and v >> (8 * sz - 1):
            v -= 1 << (8 * sz)
        if sz == 8:
            return ("%s%s" % (hex(v) if abs(v) > 0xffff else v, "ull" if u else "ll"), 16 if v >= 0 else 14, ("i", 8, u))
        if v == -0x80000000:
            return ("(int32_t)0x80000000", 14, INT)
        s = hex(v) if abs(v) > 0xffff and not self.round10(v) else str(v)
        if u and sz == 4:
            return (s + "u", 16, UINT)
        return (s, 16 if v >= 0 else 14, INT)

    @staticmethod
    def unescape(s):
        if s[0] == "x":
            return chr(int(s[1:], 16))
        if s[0] in "01234567":
            return chr(int(s, 8) & 255)
        return {"n": "\n", "r": "\r", "t": "\t", "a": "\a", "b": "\b", "f": "\f", "v": "\v"}.get(s[0], s[0])

    @staticmethod
    def round10(v):
        return v % 1000 == 0

    def glob(self, ea, ti, place=False):
        db = self.db
        if ea in db.F:              # a function's address as a value: retail's, whoever holds the body
            self.callees.add(ea)
            return ("FNPTR(%s, %#x)" % (db.name[ea], ea), 16, ("fn", 4, 1))
        self.globals[ea] = None
        g = db.G.get(ea)
        if g is None or g["code"] and ea not in db.IMP:
            if not place and self.ty.k(ti) == "ptr" and self.ty.k(self.ty.T[ti]["to"]) == "func":
                return (hex(ea), 16, ("i", 4, 1))       # a number that looks like an address in the code (days << 8, two words of a table): no function starts there
            self.issue("code address", hex(ea))
            return ("*(%s)%#x" % (self.pt(ti) if self.ty.k(ti) != "func" else "uint8_t *", ea), 14, self.ty.scalar(ti))
        gt = db.gt(ea) if hasattr(db, "gt") else g["t"]
        n = db.name[ea]
        if ea in db.IMP:
            return (n, 16, ("p", 4, 1))
        if ti >= 0 and self.ty.same(ti, gt):
            return (n, 16, self.ty.scalar(ti))
        if not place and self.ty.k(ti) == self.ty.k(gt) == "ptr" and self.ty.k(self.ty.T[ti]["to"]) == "ptr" and self.ty.k(self.ty.T[gt]["to"]) == "func":
            return ("(%s)&%s" % (self.ty.decl(ti), n), 14, ("p", 4, 1))      # a vtable that IDA typed as its first entry
        if self.ty.k(ti) == "ptr" and not place and self.decays(ti, gt):
            return (n, 16, ("a", 4, 1))
        if self.ty.k(ti) == "ptr" and not place and (self.ty.k(gt) == "arr" or g.get("str") is not None and self.ty.k(gt) != "ptr"):
            return ("(%s)&%s" % (self.ty.decl(ti), n), 14, ("p", 4, 1))      # the array itself, not a pointer stored in it
        if self.ty.k(ti) == "arr":
            return ("(*(%s)&%s)" % (self.ty.decl(ti, "(*)") if 0 else self.arrptr(ti), n), 16, self.ty.scalar(ti))
        return ("*(%s)&%s" % (self.pt(ti), n) if self.ty.k(ti) not in ("func",) else n, 14, self.ty.scalar(ti))

    def decays(self, ti, decl):
        """an array named where the tree wants a pointer to its elements: plain C decay, no cast"""
        ty = self.ty
        return ty.k(ti) == "ptr" and ty.k(decl) == "arr" and ty.same(ty.T[ti]["to"], ty.T[decl]["of"])

    def arrptr(self, ti):
        return self.ty.decl(ti, "(*)")

    def lvalue(self, e):
        return e[0] in LV or (e[0] == "cast" and False)

    def e(self, e):
        op, ea, ti = e[0], e[1], e[2]
        ty = self.ty
        nt = ty.scalar(ti)
        place, self.place = getattr(self, "place", False), False      # under & or left of =: the object, an array does not decay
        if op == "var":
            i = e[3]
            if ty.k(ti) == "ptr" and ty.k(self.lv[i]["t"]) == "arr" and not place:
                if self.decays(ti, self.lv[i]["t"]):
                    return (self.var(i), 16, ("a", 4, 1))
                return ("(%s)&%s" % (ty.decl(ti), self.var(i)), 14, nt)
            t = ty.scalar(self.lv[i]["t"])
            if self.lv[i].get("reg") == 40 and self.lv[i]["w"] == 2 and i not in self.written:
                return (self.fpusw(ea, e[3]), 16, ("i", 2, 1))
            if not ty.same(ti, self.lv[i]["t"]) and ti >= 0 and ty.k(ti) != "arr" and ty.sz(ti) != ty.sz(self.lv[i]["t"]):
                return ("*(%s)&%s" % (self.pt(ti), self.var(i)), 14, nt)
            return (self.var(i), 16, t)
        if op == "num":
            return self.num(e[3], ti)
        if op == "fnum":
            return self.fnum(e)
        if op == "str":
            self.issue("inline string")
            raw = re.sub(r"\\(x[0-9a-fA-F]{2}|[0-7]{1,3}|.)", lambda m: self.unescape(m[1]), e[3])      # the decompiler hands it over as C text
            return ('"%s"' % "".join(c if " " <= c < "\x7f" and c not in '"\\?' else "\\%03o" % (ord(c) & 255) for c in raw), 16, ("p", 4, 1))
        if op == "obj":
            if not place and ty.k(ti) == "ptr" and ty.k(ty.T[ti]["to"]) == "func" and self.db.in_code(e[3]) and e[3] not in self.db.F and e[3] not in self.db.IMP:
                return ("(%s)0x%x" % (ty.decl(ti), e[3]), 14, nt)       # `push offset loc_..`: code without a function of its own, not a pointer kept there
            return self.glob(e[3], ti, place)
        if op == "cast":
            return self.ecast(e)
        if op == "ref":
            x = e[3]
            if x[0] == "obj" and (x[3] in self.db.F or x[3] in self.db.IMP):
                return self.glob(x[3], x[2])
            self.place = True
            t = self.e(x)
            s = "&" + self.p(t, 14)
            if s.startswith("&*(") and s.endswith(")") is False:
                pass
            return (s, 14, ("p", 4, 1))
        if op == "ptr":
            t = self.e(e[3])
            xt = e[3][2]
            if t[2][0] != "p" and t[2][0] != "a" or ty.k(xt) == "ptr" and (ty.k(ty.T[xt]["to"]) == "void" or ty.scalar(ty.T[xt]["to"])[0] == "s" and nt[0] != "s"):
                return ("*(%s)%s" % (self.pt(ti), self.p(t, 14)), 14, nt)
            return ("*" + self.p(t, 14), 14, nt)
        if op == "idx":
            a = self.p(self.e(e[3]), 15)
            if ty.scalar(e[3][2])[0] not in ("p", "a"):
                a = "((%s)%s)" % (self.pt(ti), self.p(self.e(e[3]), 14))
            el = ty.T[self.lv[e[3][3]]["t"]].get("of", -1) if e[3][0] == "var" and ty.k(self.lv[e[3][3]]["t"]) == "arr" and self.lv[e[3][3]]["t"] >= 0 else -1
            return ("%s[%s]" % (a, self.e(e[4])[0]), 15, ty.scalar(el) if el >= 0 and ty.scalar(el)[:2] == nt[:2] else nt)      # as declared
        if op in ("memref", "memptr"):
            return self.member(e, nt)
        if op == "call":
            return self.call(e)
        if op in ASG:
            return self.assign(e)
        if op in BIN:
            return self.binary(e)
        if op in ("preinc", "predec", "postinc", "postdec"):
            x = e[3]
            t = (self.helper(x, lhs=True), 15, ty.scalar(x[2])) if x[0] == "call" and x[3][0] == "helper" else self.e(x)
            c = "++" if op.endswith("inc") else "--"
            return (c + self.p(t, 14), 14, t[2]) if op.startswith("pre") else (self.p(t, 15) + c, 15, t[2])
        if op in ("neg", "fneg", "bnot"):
            t = self.e(e[3])
            return (("~" if op == "bnot" else "-") + (self.p(t, 15) if not t[0].startswith("-") else "(" + t[0] + ")"), 14, self.promote(t[2]))
        if op == "lnot":
            return ("!" + self.p(self.e(e[3]), 14), 14, INT)
        if op == "tern":
            a, b, c = self.e(e[3]), self.val(e[4]), self.val(e[5])
            r = self.usual(b[2], c[2]) if b[2][0] in "ifp" and c[2][0] in "ifp" else nt
            bs, cs = b[0], self.p(c, 3)
            if (b[2][0] == "p") != (c[2][0] == "p"):
                bs, cs = self.cast(ti, b), self.cast(ti, c)
                r = nt
            elif b[2][0] == "p" and not ty.same(e[4][2], e[5][2]):
                bs, cs = self.p(b, 4) if ty.same(e[4][2], ti) else self.cast(ti, b), cs if ty.same(e[5][2], ti) else self.cast(ti, c)
            return ("%s ? %s : %s" % (self.p(a, 4), bs, cs), 3, r)
        if op == "comma":
            b = self.e(e[4])
            return ("%s, %s" % (self.p(self.e(e[3]), 1), self.p(b, 1)), 1, b[2])
        if op == "sizeof":
            return ("%d" % ty.sz(e[3][2]), 16, UINT)
        if op == "empty":
            return ("", 16, INT)
        if op == "type":
            return (ty.decl(ti), 16, INT)
        if op == "helper":
            self.issue("helper value", e[3])
            return (cid(e[3]), 16, INT)
        self.issue("op", op)
        return ("/* ? %s */ 0" % op, 16, INT)

    def fpusw(self, ea, u):
        """the x87 status word, which the tree reads as a variable nobody sets when code stands between the compare and `fnstsw`:
        built from the flags the last compare before it did set"""
        f = {}
        for a, reg, v in sorted(self.fpuflags):
            if a and a <= ea:
                f[reg] = (a, v)
        last = max([a for a, _ in f.values()] or [0])
        f = {reg: self.var(v) for reg, (a, v) in f.items() if last - a < 16}
        if not f:
            self.issue("x87 flags lost", hex(ea))
            return "0"
        # each `fnstsw` is a variable of its own: a second one on the same compare means that the decompiler dropped the one in between
        # (om_ctree.py status_words() rewrites the code it does that to)
        if self.swof.setdefault(last, u) != u:
            self.issue("x87 flags of another compare", hex(ea))
        return "X87_SW(%s, %s, %s)" % (f.get(181, "0"), f.get(182, "0"), f.get(183, "0"))

    def tobool(self, ti, y, t):
        """a BOOL stored in or returned as a bool: retail makes it 0 or 1 (`setnz`), a C cast to 8 bits would keep the low byte"""
        if self.ty.k(ti) == "bool" and y[2] >= 0 and self.ty.T[y[2]]["s"] == "BOOL" and y[0] != "num":
            return ("%s != 0" % self.p(t, 10), 9, INT)
        return t

    def pt(self, ti):
        """the type `pointer to ti`"""
        k = self.ty.k(ti)
        if k == "func":
            return self.ty.fdecl(ti, "*", paren=True)
        if k == "arr":
            return self.ty.decl(ti, "(*)")
        return self.ty.decl(ti, "*")

    def fnum(self, e):
        s = re.sub(r"[\x01\x02].", "", e[4]) if isinstance(e[4], str) else repr(e[4])
        k = ("f", e[3], 0)
        if len(e) > 5 and e[5] is not None:       # the exact value
            v = float.fromhex(e[5])
            s = repr(v)
            if v != v or v in (float("inf"), float("-inf")):
                self.issue("NaN / infinity constant")
                return ("%s__builtin_%s%s(%s)" % ("-" if v < 0 else "", "nan" if v != v else "inf", "f" if e[3] == 4 else "", '""' if v != v else ""), 14, k)
            if e[3] == 4:
                import struct
                for d in range(6, 10):
                    c = "%.*g" % (d, v)
                    if struct.unpack("f", struct.pack("f", float(c)))[0] == v:
                        s = c
                        break
                else:
                    self.issue("float constant", e[5])
            # C may keep a constant wider than its type (with -fexcess-precision=standard gcc does: 1.4f is the long double 1.4):
            # a value the decimal does not hit exactly is written as its bits
            if fractions.Fraction(s) != fractions.Fraction(v):
                h = re.sub(r"\.?0*p", "p", v.hex())
                return ("%s%s /* %s */" % (h, "f" if e[3] == 4 else "", s), 16 if v >= 0 else 14, k)
        if not re.search(r"[.eEnx]", s):
            s += ".0"
        return (s + ("f" if e[3] == 4 else ""), 16 if not s.startswith("-") else 14, k)

    def ecast(self, e):
        ti, x = e[2], e[3]
        ty = self.ty
        nt, xt = ty.scalar(ti), ty.scalar(x[2])
        if nt[0] == "i" and xt[0] == "f":
            t = self.e(x)
            return ("(%s)%s(%s)" % (ty.decl(ti), self.f2i(), t[0]), 14, nt)
        if nt[0] in ("s", "a"):
            t = self.e(x)
            if x[0] == "var" and (ty.sz(x[2]) or 99) < (ty.sz(ti) or 0):
                self.issue("a variable read wider than it is")
            if self.lvalue(x) and not ("__m" in ty.decl(ti) and (ty.sz(x[2]) or 99) < (ty.sz(ti) or 0)):   # (__m128)float = movss: the rest is 0
                return ("*(%s)&%s" % (self.pt(ti), self.p(t, 14)), 14, nt)
            return ("BITCAST(%s, %s)" % (ty.decl(ti), t[0]), 15, nt)
        if xt[0] == "s" and x[0] == "call" and nt[0] in "ipf":      # a packed value read as a number
            return ("BITCAST(%s, %s)" % (ty.decl(ti), self.e(x)[0]), 15, nt)
        if xt[0] == "s" and x[0] != "call":
            t = self.e(x)
            return ("*(%s)&%s" % (self.pt(ti), self.p(t, 14)), 14, nt)
        t = self.val(x)
        if nt[0] == "f" and t[2][0] == "p":
            self.issue("pointer to float")
        if nt == t[2] and nt[0] == "i":
            return t
        if nt[0] == "v":
            return ("(void)" + self.p(t, 14), 14, nt)
        return ("(%s)%s" % (ty.decl(ti), self.p(t, 14)), 14, nt)

    def member(self, e, nt):
        x, m = e[3], e[4]
        ty = self.ty
        st = x[2]
        if e[0] == "memptr":
            st = ty.T[st]["to"] if ty.k(st) == "ptr" else -1
        t = self.e(x)
        if ty.k(st) not in ("struct", "union"):
            self.issue("member of non-struct")
            return ("0", 16, INT)
        s = ty.T[st]
        if s["k"] == "union":
            mm = s["m"][m] if m < len(s["m"]) else None
        else:
            mm = next((q for q in s["m"] if q["o"] == m and ty.same(q["t"], e[2])), None) or next((q for q in s["m"] if q["o"] == m), None)
        if mm is None:
            self.issue("no member", "%s+%#x" % (s["name"], m))
            return ("*(%s)((uint8_t *)%s%s + %d)" % (self.pt(e[2]), "" if e[0] == "memptr" else "&", self.p(t, 14), m), 14, nt)
        n = member_name(s, mm)
        if t[1] < 15 or (e[0] == "memptr" and t[2][0] != "p"):
            t = ("(%s)" % t[0], 16, t[2])
        return ("%s%s%s" % (t[0], "->" if e[0] == "memptr" else ".", n), 15, ty.scalar(mm["t"]) if ty.scalar(mm["t"])[:2] == nt[:2] and nt[0] == "i" else nt)

    def assign(self, e):
        if e[0] == "asg" and e[3][0] == "var" and self.objvar.get(e[3][3]):
            o = self.object_of(e[4])
            if self.has(o, self.WRITES):         # X is computed once
                nt = self.ty.scalar(e[2])
                return ("ob%d = (void *)%s, %s = *(%s)ob%d" % (e[3][3], self.p(self.e(o), 14), self.p(self.e(e[3]), 14), self.pt(self.lv[e[3][3]]["t"]), e[3][3]), 1, nt)
            r = self.assign_(e)
            return ("ob%d = (void *)%s, %s" % (e[3][3], self.p(self.e(self.object_of(e[4])), 14), self.p(r, 1)), 1, r[2])
        return self.assign_(e)

    def counted(self, e):
        """x++ and x-- of a cell in memory inside an expression"""
        if not isinstance(e, list):
            return []
        if len(e) > 3 and e[0] in ("postinc", "postdec") and e[3][0] in ("ptr", "idx", "memptr", "memref", "obj"):
            return [e]
        return [q for c in e for q in self.counted(c)]

    def without(self, e, q):
        return q[3] if e is q else [self.without(c, q) for c in e] if isinstance(e, list) else e

    def assign_(self, e):
        op, x, y = e[0], e[3], e[4]
        ty = self.ty
        c = ASG[op]
        # `a[this->n++] = v`: C leaves open when it counts, and a[] may reach n: after the store where retail's code does (0x5c6740)
        if op == "asg" and x[0] in ("ptr", "idx", "memptr") and ty.scalar(x[2])[0] in "ipf" and not self.has(x, ("call",)) and not self.has(y, ("call",)):
            late = self.counted(x)
            if len(late) == 1 and self.db.counts_late(late[0][1], e[1]):
                q = late[0]
                self.tmp += 1
                n = "t%d" % self.tmp
                x2 = self.without(x, q)
                self.place = True
                l = self.e(x2)
                star = self.assign_(["asg", e[1], e[2], x2, y])
                if star[0].startswith(l[0] + " = "):
                    return ("({ %s = &%s; *%s = %s; %s; *%s; })" % (ty.decl(x[2], "*" + n), self.p(l, 14), n, star[0][len(l[0]) + 3:], self.e(["preinc" if q[0] == "postinc" else "predec"] + q[1:])[0], n), 16, l[2])
        # a helper on the left: LOBYTE(v) = ..
        if x[0] == "call":
            l = (self.helper(x, lhs=True), 15, ty.scalar(x[2]))
        else:
            self.place = True
            l = self.e(x)
        lt = l[2]
        if op in ("asgsshr", "asgushr", "asgsdiv", "asgudiv", "asgsmod", "asgumod"):
            want = 1 if op in ("asgushr", "asgudiv", "asgumod") else 0
            b = {"asgsshr": "sshr", "asgushr": "ushr", "asgsdiv": "sdiv", "asgudiv": "udiv", "asgsmod": "smod", "asgumod": "umod"}[op]
            if lt[0] != "i" or lt[2] != want or (op not in ("asgsshr", "asgushr") and self.promote(self.val(y)[2])[2] != want) or lt[1] < 4:
                r = self.binary([b, e[1], x[2], x, y])
                return ("%s = %s" % (l[0], r[0]), 2, lt)
        r = self.val(y) if (ty.sz(y[2]) or 4) < (lt[1] or 4) or lt[0] == "f" else self.e(y)
        if op == "asg":
            if lt[0] == "f" and y[0] == "cast" and ty.scalar(y[3][2])[:2] == ("i", lt[1]) and self.lvalue(y[3]) and self.db.copies(e[1]):
                self.place = True    # memcpy(&float, int *, 4) shown as an assignment: the bits, no conversion
                return ("%s = *(%s)&%s" % (l[0], self.pt(x[2]), self.p(self.e(y[3]), 14)), 2, lt)
            r = self.tobool(x[2], y, r)
            if lt[0] == "s":
                # a union of two dwords given one value: the tree has joined retail's two stores, the second is 0 (the length of a letter's text: 0x53efc0 and
                # 0x53efd0; 0x5ff568 and 0x5ff56c)
                src = y
                while src[0] == "cast":
                    src = src[3]
                if ty.sz(x[2]) == 8 and "__m" not in ty.decl(x[2]) and ty.scalar(src[2])[0] in "ip" and ty.sz(src[2]) == 4:
                    v = self.val(src)
                    return ("*(uint64_t *)&%s = %s" % (self.p(l, 14), v[0] if src[0] == "num" and src[3] == 0 else "(uint32_t)" + self.p(v, 14)), 2, lt)
                if y[0] == "cast" and "__m" not in ty.decl(x[2]) and ty.scalar(y[3][2])[0] in "ipf" and (ty.sz(y[3][2]) or 99) < (ty.sz(x[2]) or 0):
                    self.issue("part of a struct stored")      # `u = (union)v`, v narrower: retail writes v's bytes, the rest stays
                    return ("*(%s)&%s = %s" % (self.pt(y[3][2]), self.p(l, 14), self.p(self.val(y[3]), 2)), 2, lt)
                if ty.same(x[2], y[2]):
                    return ("%s = %s" % (l[0], self.p(r, 2)), 2, lt)
                if self.lvalue(y):
                    return ("%s = *(%s)&%s" % (l[0], self.pt(x[2]), self.p(r, 14)), 2, lt)
                if r[2][0] in "ip" and y[0] == "num":      # a constant stored over a union / struct: through its own width
                    return ("*(%s)&%s = %s" % (self.pt(y[2]), self.p(l, 14), r[0]), 2, lt)
                self.issue("struct assign")
            if lt[0] == "i" and r[2][0] == "f":
                r = ("(%s)%s(%s)" % (ty.decl(x[2]), self.f2i(), r[0]), 14, lt)
                self.issue("implicit float to int")
            elif lt[0] == "f" and r[2][0] == "p":
                self.issue("pointer to float")
            elif (lt[0] == "p") != (r[2][0] in ("p", "a", "fn")) and r[0] != "0" or lt[0] == "p" and not ty.same(x[2], y[2]):
                r = (self.cast(x[2], r), 14, lt)
        elif lt[0] == "i" and r[2][0] in ("p", "a", "fn"):
            r = ("(uint32_t)" + self.p(r, 14), 14, UINT)
        if self.has(x, ("call",)) and self.has(y, ("call", "obj", "ptr")) or (self.has(y, ("call",)) and x[0] in ("ptr", "idx", "memptr") and self.has(x[3:], ("ptr", "obj", "memptr", "idx"))):
            # `*p = f()`: is p read before or after the call?  by address
            pe, ce = self.lastea(x[3:]), self.callea(y)
            if pe and ce and pe < ce and op == "asg" and lt[0] in "ipf":
                self.tmp += 1
                n = "t%d" % self.tmp
                return ("({ %s = &%s; *%s = %s; })" % (ty.decl(x[2], "*" + n), self.p(l, 14), n, self.p(r, 2)), 16, lt)
            if pe and ce and pe > ce and op == "asg" and lt[0] in "ipf":
                self.tmp += 1
                n = "t%d" % self.tmp
                return ("({ %s = %s; %s = %s; })" % (self.tdecl(y, r, n), r[0], l[0], n), 16, lt)
        return ("%s %s %s" % (l[0], c, self.p(r, 2)), 2, lt)

    def callea(self, e):
        m = 0
        if isinstance(e, list):
            if e and isinstance(e[0], str) and len(e) >= 3 and e[0] == "call" and e[3][0] != "helper":
                m = e[1]
            for c in e:
                if isinstance(c, list):
                    m = max(m, self.callea(c))
        return m

    def binary(self, e):
        op, x, y = e[0], e[3], e[4]
        c, prec, sign = BIN[op]
        ty = self.ty
        nt = ty.scalar(e[2])
        if op in ("land", "lor"):
            a, b = self.e(x), self.e(y)
            sa = "(%s)" % a[0] if a[1] < prec or (op == "lor" and a[1] == 5) else a[0]
            sb = "(%s)" % b[0] if b[1] < prec + 1 or (op == "lor" and b[1] == 5) else b[0]
            return ("%s %s %s" % (sa, c, sb), prec, INT)
        if c in ("<", ">", "<=", ">=") and ty.scalar(x[2])[0] == ty.scalar(y[2])[0] == "f" and self.db.signed_jump(e[1]):
            # `cmp [f], 0; jl`: the renderer compares floats as integers, and -0.0 is below 0 then (0x5005beb)
            return ("(int32_t)F2BITS(%s) %s (int32_t)F2BITS(%s)" % (self.val(x)[0], c, self.val(y)[0]), prec, INT)
        pre = []
        nm, pre = self.sequence([x, y], rtl=False)

        def operand(i, q):
            if i in nm:
                t = self.e(q)
                return (nm[i], 16, t[2] if t[2][0] != "f" else ("f", 12, 0))
            return self.val(q)
        a, b = operand(0, x), operand(1, y)
        sx, sy = ty.scalar(x[2]), ty.scalar(y[2])
        shift = op in ("sshr", "ushr")
        iscmp = op in ("eq", "ne") or BIN[op][1] == 10
        w = self.db.cmpwidth(e[1]) if iscmp and sx[0] == sy[0] == "i" and min(sx[1], sy[1]) < 4 and a[2][0] == b[2][0] == "i" else 0
        if 0 < w < 4 and any(q[0] == "band" and q[4][0] == "num" and q[4][3] & 0xffffffff and not q[4][3] & (1 << 8 * w) - 1 for q in (x, y)):
            w = 4                    # `test ah, 1` compares 8 bits too, but not the low ones: (flags & 0x100) != 0
        if w and w < 4 and w != (max(sx[1], sy[1]) if max(sx[1], sy[1]) < 4 else min(sx[1], sy[1])):
            w = 0                    # some other compare nearby
        if w >= 4 and op in ("eq", "ne") and sx[1] == sy[1] == 1 and sx[2] != sy[2] and "num" not in (x[0], y[0]):
            w = sx[1]                # both extended alike (`and edx, 0FFh` / `mov cl`), the tree calls one of them signed: the bits decide (0x61c81a)
        if w and w < 4:              # retail compares 8 / 16 bits: both sides at that width, with the operator's signedness
            sg = sign if sign is not None else 1
            a, b = self.narrow(x, a, sg, w), self.narrow(y, b, sg, w)
        elif w:                      # it compares 32 bits of what was extended before: C's promotion, each side by its own type
            a, b = ((str((q[3] + (1 << 31) & 0xffffffff) - (1 << 31)), 16 if q[3] >> 31 & 1 == 0 else 14, INT) if q[0] == "num" else t for q, t in ((x, a), (y, b)))
        elif (op in ("eq", "ne") or sign == 1 or shift) and max(ty.scalar(q[2])[1] for q in ((e, e) if shift else (x, y))) < 4:
            # an 8 / 16 bit operation: C would promote both sides first, each by its own type
            sg = sign if sign is not None else ty.scalar((y if x[0] == "num" else x)[2])[2]
            a = self.narrow(x, a, sg)
            b = b if op in ("sshr", "ushr") else self.narrow(y, b, sg)
        elif op in ("eq", "ne") and y[0] == "num" and ty.scalar(y[2])[0] == "i" and ty.scalar(y[2])[1] < 4 <= a[2][1] and a[2][0] == "i":
            b = (str(y[3] & ((1 << 8 * ty.scalar(y[2])[1]) - 1)), 16, INT)      # (x & 0x80) == 0x80 with the constant typed char: not -128
        if iscmp and min(sx[1], sy[1]) >= 4 and a[2][0] == b[2][0] == "i" and any(self.sum32(q) for q in (x, y)):
            # `(x & 0xa1) == flag - 95`: ints on both sides in the tree, retail compares their low bytes (0x4fcbd0)
            k = next((q for q in (y, x) if q[0] == "num"), None)       # a constant sits at the address of the compare itself
            w = self.db.cmpwidth(k[1] if k and k[1] else e[1])
            if 0 < w < 4 and not (k and -(1 << 8 * w - 1) <= (k[3] + (1 << 31) & 0xffffffff) - (1 << 31) < 1 << 8 * w) and k:
                w = 4
            if 0 < w < 4:
                a, b = (self.towidth(q, t, w, sign or 0) for q, t in ((x, a), (y, b)))
        pa, pb = a[2][0] in ("p", "a", "fn"), b[2][0] in ("p", "a", "fn")
        cmp = op in ("eq", "ne") or prec == 10
        res = None
        if cmp:
            if pa != pb and (a[0] != "0" and b[0] != "0" or prec == 10):
                if pa:
                    a = ("(uint32_t)" + self.p(a, 14), 14, UINT)
                else:
                    b = ("(uint32_t)" + self.p(b, 14), 14, UINT)
            elif pa and pb and not ty.same(x[2], y[2]):
                a = ("(uint32_t)" + self.p(a, 14), 14, UINT)
                b = ("(uint32_t)" + self.p(b, 14), 14, UINT)
            res = INT
        elif op in ("add", "sub"):
            if pa and pb and op == "add":
                b = ("(int32_t)" + self.p(b, 14), 14, INT)
                res = ("p", 4, 1)
            elif pa and pb and op == "sub" and x[0] == "add" and ty.k(x[2]) != "ptr":
                a, b, res = ("(int32_t)(%s)" % a[0], 14, INT), ("(int32_t)" + self.p(b, 14), 14, INT), INT
            elif pa and pb:
                res = INT
                el = ty.T[x[2]]["to"] if ty.k(x[2]) == "ptr" else ty.T[x[2]]["of"] if ty.k(x[2]) == "arr" else -1
                if ty.sz(el) & (ty.sz(el) - 1) and not pre:      # C takes the distance as a multiple of the size; retail divides, and truncates
                    d = "(int32_t)%s - (int32_t)%s" % (self.p(a, 14), self.p(b, 14))
                    return (d, 12, INT) if ty.sz(el) <= 1 else ("(%s) / %d" % (d, ty.sz(el)), 13, INT)       # void *: bytes (its size reads as -1)
                if not ty.same(x[2], y[2]):
                    ex, ey = (ty.T[q]["to"] if ty.k(q) == "ptr" else ty.T[q]["of"] if ty.k(q) == "arr" else -1 for q in (x[2], y[2]))
                    if max(ty.sz(ex), 1) == max(ty.sz(ey), 1):
                        b = ("(%s)%s" % (self.pt(ex), self.p(b, 14)), 14, b[2])
                    else:
                        self.issue("pointer difference of different types")
            elif pa or pb:
                res = ("p", 4, 1)
                q = x[2] if pa else y[2]
                if ty.k(q) == "arr":
                    pass
            if nt[0] == "i" and (pa or pb) and not (pa and pb):
                self.issue("int result of pointer arithmetic")
        elif pa or pb:
            if pa:
                a = ("(uint32_t)" + self.p(a, 14), 14, UINT)
            if pb:
                b = ("(uint32_t)" + self.p(b, 14), 14, UINT)
        if op in ("shl", "sshr", "ushr"):
            lt = self.promote(a[2])
            if sign is not None and (lt[2] != sign or a[2][1] < 4 and a[2][2] == 0 and sign == 1):
                sz = max(4, a[2][1])
                a = ("(%sint%d_t)%s" % ("u" if sign else "", sz * 8, self.p(a, 14)), 14, ("i", sz, sign))
                lt = a[2]
            if nt[0] == "i" and nt[1] == 8 and lt[1] == 4:
                a = ("(%sint64_t)%s" % ("u" if nt[2] else "", self.p(a, 14)), 14, nt)
                lt = nt
            res = lt
            if y[0] != "num" and lt[0] == "i" and lt[1] == 4 and b[2][0] == "i" and not (y[0] == "band" and y[4][0] == "num" and 0 <= y[4][3] < 32):     # `shl eax, cl` shifts by the low five bits; in C 32 and more is undefined, and gcc makes `1 << n != 1` an `n != 0`
                b = ("%s & 31" % (b[0] if b[1] >= 14 else "(%s)" % b[0]), 8, INT)
        elif sign is not None and a[2][0] == "i" and b[2][0] == "i":
            u = self.usual(a[2], b[2])
            if u[2] != sign:
                w = ("i", u[1], sign)
                num = lambda t: re.match(r"^\d+u?$", t[0]) or re.match(r"^0x[0-9a-f]+u?$", t[0])
                if not (num(a)):
                    a = ("(%sint%d_t)%s" % ("u" if sign else "", u[1] * 8, self.p(a, 14)), 14, w)
                elif sign == 0:
                    a = (a[0].rstrip("u"), a[1], INT)
                if not (num(b)):
                    b = ("(%sint%d_t)%s" % ("u" if sign else "", u[1] * 8, self.p(b, 14)), 14, w)
                elif sign == 0:
                    b = (b[0].rstrip("u"), b[1], INT)
                if self.usual(a[2], b[2])[2] != sign:
                    a = ("(%sint%d_t)%s" % ("u" if sign else "", u[1] * 8, self.p(a, 14)), 14, w)
        if res is None:
            res = self.usual(a[2], b[2]) if a[2][0] in "ifp" and b[2][0] in "ifp" else nt
        if nt[0] == "i" and nt[1] == 8 and res[0] == "i" and res[1] == 4 and op in ("mul", "add", "sub"):
            a = ("(%sint64_t)%s" % ("u" if a[2][2] else "", self.p(a, 14)), 14, ("i", 8, a[2][2]))
            res = ("i", 8, nt[2])
        # `a + (b - c)` keeps its parentheses: with pointers they decide the types, with floats the rounding
        noassoc = op not in ("add", "mul", "band", "bor", "xor") or y[0] != op or a[2] != b[2] or a[2][0] != "i"
        s = "%s %s %s" % (self.p(a, prec if prec not in (6, 7, 8, 9, 10, 11) or a[1] == prec and prec in (6, 7, 8) else prec + 1),
                          c, self.p(b, prec + 1 if noassoc or b[1] != prec else prec))
        if prec in (6, 7, 8):     # & ^ | : parenthesise anything but themselves and unary / postfix
            s = "%s %s %s" % (a[0] if a[1] >= 14 or a[1] == prec else "(%s)" % a[0], c, b[0] if b[1] >= 14 else "(%s)" % b[0])
        if pre:
            return ("({ %s %s; })" % (" ".join(pre), s), 16, res)
        return (s, prec, res)

    def sum32(self, q):
        """arithmetic that can leave the width of its operands"""
        return q[0] in ("add", "sub", "mul", "shl", "neg") and self.ty.scalar(q[2])[:2] == ("i", 4)

    def towidth(self, q, t, w, sign):
        if q[0] == "num":
            v = q[3] & ((1 << 8 * w) - 1)
            v -= (1 << 8 * w) if not sign and v >> (8 * w - 1) else 0
            return (str(v), 16 if v >= 0 else 14, INT)
        return ("(%sint%d_t)%s" % ("u" if sign else "", 8 * w, self.p(t, 14)), 14, ("i", w, sign))

    def narrow(self, q, t, sign, w=0):
        """operand t of tree node q, whose type is narrower than an int, as a value of that width and the operator's signedness"""
        k = self.ty.scalar(q[2])
        if k[0] != "i" or k[1] >= 4 and not w or t[2][0] != "i":
            return t
        k = ("i", w or k[1], k[2])
        if q[0] == "num":
            v = q[3] & ((1 << 8 * k[1]) - 1)
            v -= (1 << 8 * k[1]) if not sign and v >> (8 * k[1] - 1) else 0
            return (str(v), 16 if v >= 0 else 14, INT)
        if t[2] == ("i", k[1], sign):
            return t
        return ("(%sint%d_t)%s" % ("u" if sign else "", 8 * k[1], self.p(t, 14)), 14, ("i", k[1], sign))

    # ---- calls
    @staticmethod
    def nocast(q):
        while q[0] == "cast":
            q = q[3]
        return q

    def table_of(self, x):
        """the vtable of a virtual call's callee: `*(T + 70h)` → T"""
        x = self.nocast(x)
        if x[0] == "memref":                                         # T[1].member
            while x[0] in ("memref", "idx"):
                x = self.nocast(x[3])
            return x if x[0] == "var" else None
        if x[0] not in ("ptr", "memptr"):
            return None
        y = self.nocast(x[3])
        if x[0] == "ptr" and y[0] in ("add", "idx") and self.nocast(y[4])[0] == "num":
            y = self.nocast(y[3])
        return y

    def object_of(self, y):
        """whose vtable is it?  `*X` → X, the expression whose value is in ecx; None = cannot tell"""
        y = self.nocast(y)
        if y[0] == "ptr" or y[0] == "memptr" and y[4] == 0:
            return y[3]
        if y[0] == "idx" and self.nocast(y[4])[0] == "num" and self.nocast(y[4])[3] == 0 and self.ty.k(y[3][2]) == "ptr":
            return y[3]
        if y[0] in ("memref", "obj", "memptr", "idx"):               # the table's address stored in a named place: the object starts there
            return ["ref", y[1], -1, y]
        return None

    def lost(self, e):
        """is this a call through a pointer without its `this` (no argument at all, or a register variable nobody set)?"""
        x, args = self.nocast(e[3]), e[4]
        if x[0] in ("helper", "obj") or len(args) > 1:
            return False
        if args:
            a = self.nocast(args[0])
            return a[0] == "var" and a[3] not in self.written and a[3] not in self.esc and a[3] not in self.r["argidx"] and "reg" in self.lv[a[3]]
        return True

    def dropped(self, e):
        """a __stdcall through a vtable whose first argument is not the object: no COM method, the tree dropped ecx (retail joins two branches
        that pushed the arguments, and loads ecx in both)"""
        x = self.nocast(e[3])
        if x[0] in ("helper", "obj") or not e[4] or self.lost(e):
            return False
        ft = e[3][2] if self.ty.k(e[3][2]) != "ptr" else self.ty.T[e[3][2]]["to"]
        if self.ty.k(ft) != "func" or self.ty.T[ft]["cc"] & 0xf0 != 0x50:
            return False
        y = self.table_of(x)
        if y is None:
            return False
        if y[0] == "var":
            obs = [self.object_of(v) for v in self.sets_of.get(y[3], [])]
        else:
            obs = [self.object_of(y)]
        if not obs or None in obs:
            return False

        def bare(n):
            if not isinstance(n, list):
                return n
            if n and isinstance(n[0], str) and len(n) >= 3:
                return bare(n[3]) if n[0] == "cast" else [n[0]] + [bare(c) for c in n[3:]]
            return [bare(c) for c in n]
        return bare(e[4][0]) not in [bare(o) for o in obs]

    def lost_objects(self):
        """vtables such a call has in a variable: the object is noted where the variable is set (`v = *X`)"""
        self.objvar, self.sets_of = {}, collections.defaultdict(list)
        want = set()

        def walk(n, f):
            if isinstance(n, list):
                f(n)
                for c in n:
                    walk(c, f)

        def assigned(n):
            if len(n) >= 5 and n[0] == "asg" and n[3][0] == "var":
                self.sets_of[n[3][3]].append(n[4])
        walk(self.r["body"], assigned)

        def calls(n):
            if len(n) >= 7 and n[0] == "call" and (self.lost(n) or self.dropped(n)):
                y = self.table_of(n[3])
                if y and y[0] == "var" and self.ty.k(self.lv[y[3]]["t"]) not in ("struct", "union", "arr"):
                    want.add(y[3])

        def sets(n):
            if len(n) >= 5 and n[0] == "asg" and n[3][0] == "var" and n[3][3] in want:
                o = self.object_of(n[4])
                ok = o is not None
                self.objvar[n[3][3]] = self.objvar.get(n[3][3], True) and ok
        walk(self.r["body"], calls)
        if want:
            walk(self.r["body"], sets)

    def lost_this(self, e):
        """a call through a vtable whose `this` the decompiler dropped, or took for a variable nobody set"""
        if not self.lost(e):
            return None
        x, ty = e[3], self.ty
        y = self.table_of(x)
        if y is not None and y[0] == "var" and self.objvar.get(y[3]):
            t = ("ob%d" % y[3], 16, ("p", 4, 1))
        else:
            o = self.object_of(y) if y is not None and y[0] != "var" else None
            if o is None or self.has(o, self.WRITES):
                self.issue("virtual call without an object", hex(e[1]))
                return None
            t = self.e(o)
        r = ty.decl(e[2], "(THISCALL *)(void *)") if ty.k(e[2]) != "ptr" or ty.k(ty.T[e[2]]["to"]) != "func" else "void *(THISCALL *)(void *)"
        return ("((%s)%s)((void *)%s)" % (r, self.p(self.e(x), 14), self.p(t, 14)), 15, ty.scalar(e[2]))

    def call(self, e):
        x, args = e[3], e[4]
        ty = self.ty
        v = self.lost_this(e)
        if v:
            return v
        if x[0] == "helper":
            h = self.helper(e)
            if ty.scalar(e[2])[0] == "p" and x[3] in ("NtCurrentTeb", "alloca"):
                h = "((%s)%s)" % (ty.decl(e[2]), h)
            return (h, 15 if not h.startswith("(") or h.startswith("((") else 14, self.hres(e))
        nt = ty.scalar(e[2])
        ft, direct = None, None
        if x[0] == "obj" and x[3] in self.db.F:
            direct = x[3]
            ft = self.db.F[direct].get("type")
            fn = self.db.name[direct]
            self.callees.add(direct)
            if self.db.guessed(direct):
                self.issue("arguments of a callee unknown", "%x" % direct)
            if direct in self.db.regcall:
                self.issue("register arguments", "calls %x" % direct)
            if direct in self.db.keep:
                args = [args[i] for i in self.db.keep[direct] if i < len(args)]
        elif x[0] == "obj" and x[3] in self.db.IMP:
            fn = self.db.name[x[3]]
            self.globals[x[3]] = None
            ft = self.db.IMP[x[3]]["t"]
            if ty.k(ft) == "ptr":
                ft = ty.T[ft]["to"]
        else:
            ft = x[2]
            if ty.k(ft) == "ptr":
                ft = ty.T[ft]["to"]
            o = x[3] if x[0] == "cast" else x
            if o[0] == "idx" and o[3][0] == "obj" and self.db.switch(o[3][3], self.r["chunks"]):
                self.issue("switch taken for a call", hex(e[1]))
            if o[0] == "obj" and self.db.in_code(o[3]) and o[3] not in self.db.F and ty.k(x[2]) == "ptr":
                self.issue("call of code IDA has no function for", hex(o[3]))      # the export's find_functions missed it
                fn = "((%s)0x%x)" % (ty.decl(x[2]), o[3])
            elif x[0] == "var" and ty.k(x[2]) == "ptr" and not ty.same(x[2], self.lv[x[3]]["t"]):   # this call sees the variable as another type
                fn = "((%s)%s)" % (ty.decl(x[2]), self.e(x)[0])
            else:
                fn = "(%s)" % self.e(x)[0]
        f = ty.T[ft] if ft is not None and ty.k(ft) == "func" else None
        if f is None and e[6] >= 0 and ty.k(e[6]) == "func":
            f = ty.T[e[6]]
        params = [p["t"] for p in f["args"]] if f else None
        va = bool(f) and (f["cc"] & 0xf0) == 0x40
        if params is None:
            self.issue("untyped call", hex(e[1]))
        elif len(args) != len(params) and not (va and len(args) >= len(params)):
            self.issue("argument count", "%s: %d given, %d taken @%x" % (fn[:40], len(args), len(params), e[1]))
            if len(args) > len(params):
                args = args[:len(params)]
        if direct is None and f and not va and e[1] in self.db.pops:      # the tree may rest on a stack depth IDA guessed
            cc = f["cc"] & 0xf0
            b = 0 if CC.get(cc, "CDECL") == "CDECL" else sum((max(ty.sz(t), 1) + 3) & ~3 for t in params[{0x80: 1, 0x70: 2}.get(cc, 0):])
            if b != self.db.pops[e[1]]:
                self.issue("popped bytes of a call", "%x: %d in the tree, retail %d" % (e[1], b, self.db.pops[e[1]]))
            elif e[1] in self.db.ecx and cc not in (0x80, 0x70):
                self.issue("this of a call lost", hex(e[1]))
        if va:
            args = self.halves(args, len(params))
            size = sum(8 if ty.scalar(a[2])[0] == "f" else (max(ty.sz(a[2]), 1) + 3) & ~3 if ty.k(a[2]) != "arr" else 4 for a in args)
            if size < self.db.varargs.get(e[1], 0):
                self.issue("arguments of `...` lost", "%x: %d bytes in the tree, retail %d" % (e[1], size, self.db.varargs[e[1]]))
            # C passes no float behind `...`: where retail pushes 4 bytes for each of them, a field the tree calls float is a plain dword (`push [ecx+14h]` for %i)
            singles = [a for a in args[len(params):] if ty.scalar(a[2])[0] == "f" and ty.sz(a[2]) == 4]
            raw = bool(singles) and size - self.db.varargs.get(e[1], 0) == 4 * len(singles)
            if raw:
                self.issue("float field as a dword behind `...`", hex(e[1]))
        nm, pre = self.sequence(args, rtl=True) if len(args) > 1 else ({}, [])
        out = []
        for i, a in enumerate(args):
            if i in nm:
                t = self.e(a)
                t = (nm[i], 16, t[2])
            else:
                t = None
            if direct in self.db.widened and i in self.db.widened[direct] and a[0] == "idx" and a[3][0] == "var" and a[4][:1] == ["num"] and a[4][3] == 0 and self.lv[a[3][3]].get("w") == 4 and ty.sz(a[2]) == 2:
                out.append("*(int32_t *)&%s" % self.p(self.e(a), 15))      # the slot holds a dword; the tree cut it for the prototype it believed in
            elif params is not None and i < len(params):
                out.append(self.arg(a, t, params[i]))
            else:
                t = t or self.val(a)
                out.append("F2BITS(%s)" % t[0] if raw and ty.scalar(a[2])[0] == "f" and ty.sz(a[2]) == 4 else self.p(t, 2))
        if params is not None:
            for i in range(len(args), len(params)):
                out.append("0 /* not passed */")
        if direct is None and f and self.dropped(e):
            y = self.table_of(x)
            o = None if y[0] == "var" else self.object_of(y)
            if y[0] == "var" and self.objvar.get(y[3]) or o is not None and not self.has(o, self.WRITES):
                fn = "((%s)%s)" % (ty.decl(f["ret"], "(THISCALL *)(%s)" % ", ".join(["void *"] + [ty.decl(t) for t in params])), fn)
                out.insert(0, "(void *)%s" % ("ob%d" % y[3] if y[0] == "var" else self.p(self.e(o), 14)))
            else:
                self.issue("virtual call without an object", hex(e[1]))
        s = "%s(%s)" % (fn, ", ".join(out))
        rt = ty.scalar(f["ret"]) if f and f.get("ret", -1) >= 0 else nt
        if rt[0] == "v" and nt[0] not in ("v",):
            self.issue("result of a void function", hex(e[1]))
            if direct is None:
                rt = nt
            else:
                s = "((%s)%s)(%s)" % (self.callty(e, direct), fn, ", ".join(out))
                rt = nt
        if rt[0] == "p" and f and not ty.same(f["ret"], e[2]) and ty.scalar(e[2])[0] == "p":
            s = "(%s)%s" % (ty.decl(e[2]), s)
            if not pre:
                return (s, 14, rt)
        if pre:
            return ("({ %s %s; })" % (" ".join(pre), s), 16, rt)
        return (s, 15, rt)

    def callty(self, e, direct):
        f = dict(self.ty.T[self.db.F[direct]["type"]])
        f["ret"] = e[2]
        self.ty.T.append(f)
        r = self.ty.fdecl(len(self.ty.T) - 1, "*", paren=True)
        self.ty.T.pop()
        return r

    def halves(self, args, fixed):
        """`push edx; push eax` of one 64-bit value behind the fixed arguments: the tree has the value, whole, and once more its upper half
        (0x416b8c).  C passes both dwords with the value: the half goes"""
        def same(a, b):
            while a[0] == "cast":
                a = a[3]
            while b[0] == "cast":
                b = b[3]
            if a[0] in ("var", "obj", "num"):
                return a[0] == b[0] and a[3] == b[3]
            return a[0] == b[0] and len(a) == len(b) and all(same(x, y) if isinstance(x, list) and x and isinstance(x[0], str) and isinstance(y, list) and y else x == y
                                                              for x, y in zip(a[3:], b[3:]))
        out = []
        for i, a in enumerate(args):
            h = a
            while h[0] == "cast":
                h = h[3]
            if i > fixed and h[0] in ("ushr", "sshr") and h[4][0] == "num" and h[4][3] == 32 and self.ty.scalar(args[i - 1][2])[:2] == ("i", 8) and same(h[3], args[i - 1]):
                continue
            out.append(a)
        return out

    def arg(self, a, t, pt):
        ty = self.ty
        ps = ty.scalar(pt)
        t = t or (self.val(a) if ps[0] in "if" else self.e(a))
        h = t[2]
        if ps[0] == "i" and h[0] == "f":
            self.issue("float argument as int")
            return "F2BITS(%s)" % t[0]
        if ps[0] == "f" and h[0] in "ip":
            self.issue("int argument as float")
            return "I2BITS(%s)" % t[0]
        if ps[0] in ("s", "a") or h[0] == "s":
            if ps[0] != h[0]:
                if self.lvalue(a):
                    return "*(%s)&%s" % (self.pt(pt), self.p(t, 14))
                self.issue("struct argument")
            return self.p(t, 2)
        if (ps[0] == "p") != (h[0] in ("p", "a", "fn")) and t[0] != "0" or ps[0] == "p" and (not ty.same(pt, a[2]) or h[0] == "fn"
                or a[0] == "ref" and a[3][0] in ("memptr", "memref") and "char" in ty.T[pt]["s"]):      # (kb/types.h says char where the rest says int8_t)
            return self.cast(pt, t)
        return self.p(t, 2)

    def hres(self, e):
        n = e[3][3]
        r = {"LOBYTE": ("i", 1, 1), "HIBYTE": ("i", 1, 1), "LOWORD": ("i", 2, 1), "HIWORD": ("i", 2, 1), "LODWORD": UINT, "HIDWORD": UINT, "SLOBYTE": ("i", 1, 0),
             "SHIBYTE": ("i", 1, 0), "SLOWORD": ("i", 2, 0), "SHIWORD": ("i", 2, 0), "SLODWORD": INT, "SHIDWORD": INT, "COERCE_FLOAT": ("f", 4, 0),
             "COERCE_DOUBLE": ("f", 8, 0), "COERCE_UNSIGNED_INT": UINT, "COERCE_UNSIGNED_INT64": ("i", 8, 1), "strlen": UINT, "__PAIR64__": ("i", 8, 1),
             "__SPAIR64__": ("i", 8, 0), "__PAIR32__": UINT, "abs32": INT, "__SETP__": INT, "__OFSUB__": INT, "__OFADD__": INT, "__CFADD__": INT, "__CFSUB__": INT}
        if n in r:
            return r[n]
        m = re.match(r"^(S?)(BYTE|WORD|DWORD)(\d)$", n)
        if m:
            return ("i", 1 if m.group(2) == "BYTE" else 2, 0 if m.group(1) else 1)
        return self.ty.scalar(e[2])

    def helper(self, e, lhs=False):
        n, args = e[3][3], e[4]
        ty = self.ty
        a0 = args[0] if args else None
        m = re.match(r"^(S?)(LO|HI)(BYTE|WORD|DWORD)$", n) or re.match(r"^(S?)(BYTE|WORD|DWORD)(\d)$", n)
        if m:
            g = m.groups()
            s, unit, idx = (g[0], g[2], g[1]) if g[1] in ("LO", "HI") else (g[0], g[1], int(g[2]))
            b = {"BYTE": 1, "WORD": 2, "DWORD": 4}[unit]
            ct = "%sint%d_t" % ("" if s else "u", b * 8)
            xt = ty.scalar(a0[2])
            sz = xt[1] if xt[1] > 0 else 4
            k = 0 if idx == "LO" else sz // b - 1 if idx == "HI" else idx
            inner = a0
            while inner[0] == "cast" and ty.sz(inner[2]) == ty.sz(inner[3][2]) and not lhs:
                break
            t = self.e(a0)
            if lhs:
                if not self.lvalue(a0):
                    self.issue("helper lvalue", n)
                return "((%s *)&%s)[%d]" % (ct, self.p(t, 14), k)
            if xt[0] in ("f", "s", "a"):
                if self.lvalue(a0):
                    return "((%s *)&%s)[%d]" % (ct, self.p(t, 14), k)
                self.tmp += 1
                tn = "t%d" % self.tmp
                return "({ %s = %s; ((%s *)&%s)[%d]; })" % (ty.decl(a0[2], tn), t[0], ct, tn, k)
            if k == 0:
                return "(%s)%s" % (ct, self.p(t, 14))
            return "(%s)((uint%d_t)%s >> %d)" % (ct, max(sz, 4) * 8, self.p(t, 14), 8 * b * k)
        if n in ("COERCE_FLOAT", "COERCE_DOUBLE", "COERCE_UNSIGNED_INT", "COERCE_UNSIGNED_INT64", "COERCE_INT"):
            t = self.e(a0)
            return "%s(%s%s)" % (n, "(uint32_t)" if t[2][0] in ("p", "a", "fn") else "", self.p(t, 14) if t[2][0] in ("p", "a", "fn") else t[0])
        if n in ("memset", "qmemcpy", "memcpy", "strcpy", "strlen", "memset32", "strcat", "memcmp", "strcmp", "memset16"):
            out = []
            for i, a in enumerate(args):
                t = self.val(a)
                out.append(self.p(t, 2))
            return "P3_%s(%s)" % (n, ", ".join(out))
        if n in ("__PAIR64__", "__SPAIR64__", "__PAIR32__", "__OFSUB__", "__OFADD__", "__CFADD__", "__CFSUB__", "abs32", "__ROL4__", "__ROR4__", "__ROR2__", "__ROL2__", "__ROL1__",
                 "__ROR1__", "__SETP__", "NtCurrentTeb", "alloca", "abs64", "bswap32", "_byteswap_ulong"):
            out = []
            for a in args:
                t = self.val(a)
                if ty.scalar(a[2])[1] < 4 and n.startswith(("__OF", "__CF", "__RO")):
                    t = ("(%s)%s" % (ty.decl(a[2]), self.p(t, 14)), 14, t[2])
                out.append(t[0])
            if n == "alloca" and self.sp is not None:
                return "(sp_ = __builtin_alloca(%s))" % out[0]
            return "%s(%s)" % ("__builtin_alloca" if n == "alloca" else n, ", ".join(out))
        if n in ("sin", "cos", "sqrt", "fabs", "rint"):       # the x87 instruction
            return "P3_%s(%s)" % (n, self.val(a0)[0])
        if n in simd():
            return "%s(%s)" % (n, ", ".join(self.val(a)[0] for a in args))
        if n in ("va_start", "va_copy"):
            args = [a[3] if a[0] == "cast" and n == "va_copy" else a for a in args]      # the list itself, not its value
            return "%s(%s)" % (n.upper(), ", ".join(self.e(a)[0] for a in args))
        if n == "va_arg":
            return "VA_ARG(%s, %s)" % (self.e(args[0])[0], ty.decl(e[2]))
        self.issue("helper", n)
        return "%s(%s)" % (cid(n), ", ".join(self.val(a)[0] for a in args))

    # ---- statements
    def block(self, s, ind):
        """the statement as the body of a control statement: list of lines, braces included when needed"""
        if s is None:
            return [ind + "    ;"]
        if s[0] == "block":
            body = []
            for c in s[3]:
                body += self.s(c, ind + "    ")
            return body or [ind + "    ;"]
        return self.s(s, ind + "    ")

    def s(self, s, ind):
        if self.eh and (id(s) in self.eh.before or id(s) in self.eh.after):
            pre, post = self.eh.before.pop(id(s), []), self.eh.after.pop(id(s), [])
            return ["%s{" % ind] * 0 + [ind + x for x in pre] + self.s(s, ind) + [ind + (x if i is None else x % self.var(i)) for x, i in post]
        op, ea, lab = s[0], s[1], s[2]
        out = []
        if lab >= 0:
            out.append("%sLABEL_%d:" % (ind[:-2] if len(ind) >= 2 else "", lab))
        if op == "block":
            b = []
            for c in s[3]:
                b += self.s(c, ind)
            if lab >= 0 and not b:
                b = [ind + ";"]
            return out + b
        if op == "expr":
            t = self.e(s[3])[0]
            m = re.match(r"^\(\{ (.*); \}\)$", t)
            if m and "({" not in m.group(1):
                return out + [ind + "{ " + m.group(1) + "; }"]
            return out + [ind + t + ";"]
        if op == "if":
            return out + self.ifs(s, ind)
        if op == "for":
            h = "for (%s; %s; %s) {" % (self.e(s[3])[0], self.e(s[4])[0], self.e(s[5])[0])
            return out + [ind + h] + self.block(s[6], ind) + [ind + "}"]
        if op == "while":
            return out + [ind + "while (%s) {" % self.e(s[3])[0]] + self.block(s[4], ind) + [ind + "}"]
        if op == "do":
            return out + [ind + "do {"] + self.block(s[3], ind) + [ind + "} while (%s);" % self.e(s[4])[0]]
        if op == "switch":
            out.append(ind + "switch (%s) {" % self.val(s[3])[0])
            k, sz, u = self.ty.scalar(s[3][2])
            for vals, c in s[4]:
                if not vals:
                    out.append(ind + "default:")
                for v in vals:
                    v &= 0xffffffff
                    if not u and v >> 31:
                        v -= 1 << 32
                    if sz < 4:
                        v &= (1 << (8 * sz)) - 1
                        if not u and v >> (8 * sz - 1):
                            v -= 1 << (8 * sz)
                    out.append(ind + "case %s:" % (v if abs(v) < 0x10000 else hex(v)))
                b = self.s(c, ind + "    ")
                out += b if b else [ind + "    ;"]
            return out + [ind + "}"]
        if op == "return":
            x = s[3]
            rt = self.rett
            if x[0] == "empty":
                return out + [ind + "return;" if self.ty.scalar(rt)[0] == "v" else ind + "return 0;"]
            t = self.val(x)
            t = self.tobool(rt, x, t)
            r = self.ty.scalar(rt)
            if r[0] == "v":
                return out + [ind + "%s;" % t[0], ind + "return;"]
            if r[0] == "i" and t[2][0] == "f":
                return out + [ind + "return %s(%s);" % (self.f2i(), t[0])]
            if (r[0] == "p") != (t[2][0] in ("p", "a", "fn")) and t[0] != "0" or r[0] == "p" and not self.ty.same(rt, x[2]):
                return out + [ind + "return %s;" % self.cast(rt, t)]
            return out + [ind + "return %s;" % t[0]]
        if op == "goto":
            return out + [ind + "goto LABEL_%d;" % s[3]]
        if op == "break":
            return out + [ind + "break;"]
        if op == "continue":
            return out + [ind + "continue;"]
        if op == "empty":
            return out + [ind + ";"]
        if op == "asm" and all(a[1].split(";")[0].strip() in ("fnclex", "fninit", "fwait", "wait", "emms", "cld") for a in s[3]):      # processor state, no operands
            return out + [ind + "__asm__ volatile(\"%s\");" % "; ".join(a[1].split(";")[0].strip().replace("emms", "") for a in s[3])]
        if op == "asm":
            self.issue("asm", "; ".join(a[1] for a in s[3])[:120])
            return out + [ind + "/* asm: %s */;" % "; ".join(a[1] for a in s[3])]
        self.issue("statement", op)
        return out + [ind + "/* ? %s */;" % op]

    def ifs(self, s, ind):
        out = [ind + "if (%s) {" % self.e(s[3])[0]] + self.block(s[4], ind)
        el = s[5]
        while el is not None:
            i = el
            if i[0] == "block" and len(i[3]) == 1 and i[2] < 0:
                i = i[3][0]
            if i[0] == "if" and i[2] < 0 and not (self.eh and (id(i) in self.eh.before or id(i) in self.eh.after)):
                out.append(ind + "} else if (%s) {" % self.e(i[3])[0])
                out += self.block(i[4], ind)
                el = i[5]
            else:
                out.append(ind + "} else {")
                out += self.block(el, ind)
                el = None
        return out + [ind + "}"]

    # ---- the whole function
    def emit(self):
        ty, r = self.ty, self.r
        ft = r["type"]
        f = ty.T[ft]
        self.rett = f.get("ret", -1)
        self.lost_objects()
        body = self.s(r["body"], "    ")
        args, seen = [], set()
        stackbytes = 0
        for i, li in enumerate(r["argidx"]):
            at = f["args"][i]["t"] if i < len(f["args"]) else self.lv[li]["t"]
            n = self.vn[li]
            seen.add(li)
            pt = f["args"][i]["t"] if self.va in self.db.retyped and i < len(f["args"]) else self.lv[li]["t"]
            args.append(ty.param(pt, 0, n + "_" if li in self.frame else n))
        for i in range(len(r["argidx"]), len(f["args"])):
            args.append(ty.param(f["args"][i]["t"], 0, "unused%d" % i))
        cc = f["cc"] & 0xf0
        if self.va in BYHAND.get(self.db.target, ()):
            self.issue("asm", "whole registers saved around code with its arguments in globals")
        if self.va in self.db.regcall:
            self.issue("register arguments")
        nreg = {0x80: 1, 0x70: 2}.get(cc, 0)
        for i, a in enumerate(f["args"]):
            if i < nreg:
                continue
            stackbytes += (max(ty.sz(a["t"]), 1) + 3) & ~3 if ty.k(a["t"]) != "arr" else 4
        if any(a <= x < b for x in self.db.sites for a, b in r["chunks"]):
            for i, v in enumerate(self.lv):
                if v.get("reg") in (12, 16) and self.used[i] and i not in self.written and i not in self.esc and i not in seen and i not in self.room \
                        and re.search(r"\b%s\b" % self.vn[i], "\n".join(body)):       # (it may have been an argument that went)
                    self.issue("ecx / edx of a call lost", self.vn[i])
        for i, v in enumerate(self.lv):
            if self.used[i] and i not in self.written and i not in self.esc and i not in seen and i not in self.room and i not in self.frame and v["n"] != "retaddr" \
                    and ("ecx / edx of a call lost", self.vn[i]) not in self.issues and re.search(r"\b%s\b" % self.vn[i], "\n".join(body)):
                self.issue("local nobody sets", "%s in %s" % (self.vn[i], "reg %s" % v["reg"] if "reg" in v else "stk %s" % v.get("stk")))
        for i in r.get("st0", []):         # st0 "at the entry" is the result of a call in here whose prototype says void
            if re.search(r"\b%s\b" % self.vn[i], "\n".join(body)):
                self.issue("float result lost", self.vn[i])
        head = ty.fdecl(ft, self.db.name[self.va], args=args)
        dec = []
        front = []
        for c, (run, end, isarg) in enumerate(self.clusters):
            if isarg == 2:
                front = (["#define EH_TOP_%x %d" % (self.va, self.eh.hi)] if self.eh.info.catches else []) + \
                    (["#define EH_OWN_%x %d" % (self.va, self.eh.hi + (EH_TOP if self.eh.info.catches else 0))] if self.eh.shadow else []) + self.eh.functions()
                dec += self.eh_frame(c, run)
                body = self.eh_begin(c, run) + body
                head = ("__attribute__((optimize(\"O0\"))) " if self.eh.info.catches else "") + head
                for at, what in self.eh.notes:
                    self.issue("exception", "%x: %s" % (at, what))
                for q in [self.eh.before, self.eh.after]:
                    if q:
                        self.issue("exception", "%d lines lost: %s" % (len(q), list(q.values())[:2]))
                for b in self.eh.blocks.values():
                    self.callees |= b.callees
                continue
            dec += self.cluster(c, run, end, isarg)
        for i, v in enumerate(self.lv):
            if i in seen or i in self.frame or not self.used[i]:
                continue
            if v["n"] == "retaddr" and i not in self.ends:
                self.issue("retaddr")
            q = " = {0}" if False else ""
            dec.append("    %s%s;" % (ty.decl(v["t"], self.vn[i]), q))
        if self.sp is not None:
            dec.append("    void *sp_ = 0;      /* the block of the last alloca: retail's esp */")
        dec += ["    void *ob%d;      /* the object of the vtable %s */" % (i, self.vn[i]) for i, ok in sorted(self.objvar.items()) if ok]
        doc = self.db.doc.get(self.va, "")
        c = "/* %#x%s */" % (self.va, " — " + doc if doc else "")
        pop = stackbytes if cc in (0x80, 0x50, 0x70, 0x60) else -1
        if pop >= 0 and pop != r["argsize"]:
            self.issue("popped bytes", "C %d, retail %d" % (pop, r["argsize"]))
        rk = ty.scalar(self.rett)
        rk = {"v": "PR_VOID", "f": "PR_F", "p": "PR_I32", "s": "PR_VOID", "a": "PR_I32", "fn": "PR_I32"}.get(rk[0]) or \
            {1: "PR_I8", 2: "PR_I16", 4: "PR_I32", 8: "PR_I64"}.get(rk[1], "PR_I32")
        # what no caller reads is whatever was left in eax: not a result
        u = self.db.ru.get(self.va)
        if rk not in ("PR_VOID", "PR_F") and u is not None and u < 4:
            rk = "PR_VOID" if u == 0 else "PR_I8" if u == 1 else rk if rk == "PR_I8" else "PR_I16"
        return {"va": self.va, "name": self.db.name[self.va], "text": "\n".join([c] + front + [head, "{"] + merge_decls(dec) + body + ["}"]) + "\n",
                "issues": self.issues, "callees": sorted(self.callees), "globals": sorted(self.globals), "pop": pop, "nstack": stackbytes, "ret": rk,
                "need": dict(ty.need), "blobs": sorted(ty.blobs)}

    def eh_frame(self, c, run):
        """the frame of a function the exception machinery can unwind: every place at retail's offset, the registration node in it"""
        ty, base = self.ty, self.eh.bp + self.eh.lo
        overlap = any(a[0] + max(self.size(a[1]), 1) > b[0] for a, b in zip(run, run[1:]))
        size = self.eh.hi - self.eh.lo + (EH_TOP if self.eh.info.catches else 0) + 4 * len(self.eh.shadow)
        L = ["    %s PACKED __attribute__((aligned(4))) {" % ("union" if overlap else "struct")]
        at = base
        for o, i in run:
            d = ty.decl(self.lv[i]["t"], self.vn[i])
            if overlap:
                L.append("        struct PACKED { %s%s; };" % ("uint8_t pad%d[%d]; " % (i, o - base) if o > base else "", d))
            else:
                L += (["        uint8_t pad%d[%d];" % (i, o - at)] if o > at else []) + ["        %s;" % d]
                at = o + max(self.size(i), 1)
        if overlap or base + size > at:
            L.append("        uint8_t pad_end[%d];" % (base + size - at))
        return L + ["    } fr%d;" % c]

    def eh_begin(self, c, run):
        x, n = self.eh, "%x" % self.va
        L = ["    %s = %s_;" % (self.var(i), self.vn[i]) for o, i in run if self.lv[i].get("arg") and i in self.r["argidx"]]
        L.append("    EH_ENTER(&fr%d, %d, eh_on_%s);" % (c, -x.lo, n))
        L += ["    EH_M(int32_t, EH_BP %+d) = (int32_t)%s;" % (o - x.bp, self.vn[i]) for o, i in x.twice if self.size(i) <= 4 and self.ty.scalar(self.lv[i]["t"])[0] in "ip"]
        L += ["    %s = 0;" % x.place(d) for d in sorted(x.flags | set(x.shadow))]
        L += ["    %s = (int32_t)%s%s;" % (x.place(t[0]), self.var(t[1]), " + %d" % t[2] if len(t) > 2 and t[2] else "") for t in x.start]
        if x.info.catches:
            L += ["    if (EH_LANDED(EH_BP + EH_TOP_%s)) {" % n, "        switch (eh_%s(((struct eh_top *)(EH_BP + EH_TOP_%s))->block, EH_BP)) {" % (n, n)]
            L += ["        case %#x: %s" % (a, " ".join(filter(None, [x.extra[a], "goto eh_%x;" % a if x.where[a] else ""]))) for a in x.conts if a in x.where] + ["        }", "        eh_lost();", "    }"]
        return L

    def cluster(self, c, run, end, isarg):
        ty = self.ty
        fr = ("args%d" if isarg else "fr%d") % c
        base = run[0][0]
        overlap = any(a[0] + max(self.size(a[1]), 1) > b[0] for a, b in zip(run, run[1:]))
        L = ["    %s PACKED {" % ("union" if overlap else "struct")]
        at, k = base, 0
        for o, i in run:
            d = ty.decl(self.lv[i]["t"], self.vn[i])
            if overlap:
                L.append("        struct PACKED { %s%s; };" % ("uint8_t pad%d[%d]; " % (i, o - base) if o > base else "", d))
            else:
                if o > at:
                    L.append("        uint8_t pad%d[%d];" % (i, o - at))
                L.append("        %s;" % d)
                at = o + max(self.size(i), 1)
        if not isarg and end > max(o + max(self.size(i), 1) for o, i in run):
            L.append("        struct PACKED { uint8_t pad_end[%d]; };" % (end - base) if overlap else "        uint8_t pad_end[%d];" % (end - at))
        init = ""
        if isarg:
            init = " = { %s }" % ", ".join((("{ .%s = " if overlap else ".%s = ") % self.vn[i]) + self.vn[i] + "_" + (" }" if overlap else "") for o, i in run)
            if overlap:
                self.issue("overlapping arguments")
        L.append("    } %s%s;" % (fr, init))
        return L


def merge_decls(dec):
    """`int32_t a; int32_t b;` → `int32_t a, b;` for the plain scalar types"""
    out, g = [], collections.OrderedDict()
    infr = False
    for d in dec:
        if d.endswith("{"):
            infr = True
        if infr:
            out.append(d)
            if d.startswith("    }"):
                infr = False
            continue
        m = re.match(r"^    ((?:u?int\d+_t|float|double)) (\w+);$", d)
        if m:
            g.setdefault(m.group(1), []).append(m.group(2))
        else:
            out.append(d)
    for t, ns in g.items():
        line = "    %s " % t
        first = True
        for n in ns:
            if len(line) + len(n) > 140:
                out.append(line + ";")
                line, first = "    %s " % t, True
            line += ("" if first else ", ") + n
            first = False
        out.append(line + ";")
    return out + ([""] if out else [])


_LAYOUT = {}


def kb_member(struct, offset, name):
    """the field's name in kb/layout.tsv: a field that is named there today needs no new export from IDA"""
    if not _LAYOUT:
        for l in open(os.path.join(ROOT, "kb", "layout.tsv"), encoding="utf-8"):
            c = l.rstrip("\n").split("\t")
            if len(c) > 3 and c[1] != "*" and c[0] != "struct":
                _LAYOUT.setdefault(c[0], {}).setdefault(int(c[2], 16), []).append(c[1])
    f = _LAYOUT.get(struct)
    if not f or name in sum(f.values(), []):
        return name
    return f[offset][0] if len(f.get(offset, [])) == 1 else name


def member_name(s, m):
    if m["n"]:
        n = cid(m["n"])
    else:                                 # unnamed members of a union share their offset
        same = [x for x in s.get("m", []) if not x["n"] and x["o"] == m["o"]]
        i = next((i for i, x in enumerate(same) if x is m or x == m), 0)
        n = "f_%x" % m["o"] + ("_%d" % i if i else "")
    if s["name"] in Types.kbnames():      # kb/types.h spells it, perhaps with a name it got after the export
        return kb_member(s["name"], m["o"], n)
    return n + "_" if n in KEYWORDS else n


# ---------------------------------------------------------------------------------------------------------------- driver
_DB = None


DBG_REPORT = 0x5208610      # SchnellTransfer's _CrtDbgReport(type, file, line, module, format, ...): the listing makes a char of what the dots stand for


EH_TOP = 48                 # sizeof(struct eh_top), p3rt.h


def finally_unlock(o):
    """a __finally of the C runtime: `call L; ..; L: push 9; call __unlock; ..; ret`. The tree takes the return address for the pushed lock number"""
    lock = set(re.findall(r"\b__lock\((\d+)\)", o.get("text", "")))
    if len(lock) == 1:
        o["text"] = re.sub(r"\b__unlock\(0x[0-9a-f]{6,}\)", "__unlock(%s)" % min(lock), o["text"])        # (the same, named as an address)
    for i in list(o.get("issues", ())):
        v = i[1].split(" ")[0]
        if i[0] == "local nobody sets" and len(lock) == 1 and re.search(r"\b__unlock\(%s\)" % v, o["text"]):
            o["text"] = re.sub(r"\b__unlock\(%s\)" % v, "__unlock(%s)" % min(lock), o["text"])
            if not re.search(r"(?m)^(?!    \w+ %s;$).*\b%s\b" % (v, v), o["text"]):
                o["text"] = re.sub(r"(?m)^    \w+ %s;\n" % v, "", o["text"])
                o["issues"].remove(i)


def work(vas):
    out = []
    for va in vas:
        r = _DB.rec(va)
        ty = Types(_DB.T)
        try:
            o = Fn(_DB, ty, r).emit()
            finally_unlock(o)
            if va != DBG_REPORT and "__CrtDbgReport(" in o.get("text", ""):
                o["text"] = re.sub(r"(__CrtDbgReport\((?:[^()]|\([^()]*\))*, )\(int8_t\)", r"\1(int32_t)", o["text"])
            for pat, rep, *want in FIXES[va][1] if va in FIXES and "text" in o else ():
                o["text"], n = re.subn(pat, rep, o["text"])
                if n != (want or [1])[0] and not (want == [None] and n < 2):
                    raise ValueError("tools/port/fixes.py: %d matches of %s" % (n, pat))
            if va in FIXES and "abort(" not in o.get("text", ""):
                o["issues"] = [i for i in o["issues"] if tuple(i) != ("helper", "abort")]
            out.append(o)
        except Exception as x:
            import traceback
            out.append({"va": va, "name": _DB.name[va], "error": traceback.format_exc()[-900:]})
    return out


def struct_defs(db, need):
    """definitions of every struct reached from `need`, dependencies first"""
    ty = Types(db.T)
    done, out, fwd, busy = set(), [], [], set()

    def emit(n, i):
        if n in done or n in busy:
            return
        busy.add(n)
        t = db.T[i]
        body, at, k = [], 0, 0
        ms = t.get("m", [])
        bits = None
        for m in ms:
            if m["bs"]:
                if bits is None or m["o"] * 8 + m["bo"] >= bits[1]:
                    unit = max(db.T[m["t"]]["sz"], 1)
                    bits = (m["o"], m["o"] * 8 + unit * 8)
                    if t["k"] == "struct" and m["o"] > at:
                        body.append("    uint8_t gap_%x[%d];" % (at, m["o"] - at))
                    body.append("    uint%d_t bits_%x;" % (unit * 8, m["o"]))
                    at = m["o"] + unit
                continue
            bits = None
            dep(m["t"])
            sz = db.T[m["t"]]["sz"] if m["t"] >= 0 else m["sz"]
            if t["k"] == "struct" and m["o"] > at:
                body.append("    uint8_t gap_%x[%d];" % (at, m["o"] - at))
            body.append("    %s;" % ty.decl(m["t"], member_name(t, m)))
            at = m["o"] + max(sz, 0) if t["k"] == "struct" else 0
        if t["k"] == "struct" and t["sz"] > at:
            body.append("    uint8_t gap_%x[%d];" % (at, t["sz"] - at))
        busy.discard(n)
        done.add(n)
        fwd.append("%s %s;" % (t["k"], n))
        if t["sz"] > 0:
            out.append("%s PACKED %s {\n%s\n};\n_Static_assert(sizeof(%s %s) == %d, \"%s\");\n" % (t["k"], n, "\n".join(body), t["k"], n, t["sz"], n))

    def dep(i):
        """a member / element held by value needs its definition first; a pointer only the forward declaration"""
        if i < 0:
            return
        t = db.T[i]
        if t["k"] in ("struct", "union"):
            if t["name"] not in ty.kbnames():
                emit(ty.sname(i), i)
        elif t["k"] == "arr":
            dep(t["of"])
        else:
            ty.decl(i)

    pend = dict(need)
    while pend:
        n, i = pend.popitem()
        emit(n, i)
        for a, b in ty.need.items():
            if a not in done:
                pend[a] = b
    return fwd, out, ty.blobs


# where the static MFC / CRT begins; where rhost and the standalone map what was not linked for its place (rh_load.c SLOTS)
REBASE = {"archiver": (0x10000000, 0x05100000), "aim": (0x10000000, 0x05140000), "vto": (0x10000000, 0x05180000), "schnell": (0x10000000, 0x05200000)}
LIB = {"p3": 0x638a16, "sgl": 0x502fc81, "archiver": 0x10005f30, "aim": 0x100111fc, "vto": 0x10001979, "schnell": 0x10003d40}       # (sgl: then its CRT / MFC, and ASSEG 0x508d000, hand-written assembler)


# hand-written assembler below LIB: takes arguments in registers
# assembler between pushal and popal that reads no register at its entry (arguments in globals): its callers are plain C, the body is not
BYHAND = {"sgl": {0x5091154, 0x502c3c8}}


def table_size(db, va):
    """bytes of a table inside .text: up to the next function, a jump table (addresses of code) or the padding"""
    end = min(f for f in db.F if f > va)
    b = db.code(va, end - va)
    for i in range(-va % 4, len(b) - 3, 4):
        if db.in_code(int.from_bytes(b[i:i + 4], "little")):
            b = b[:i]
            break
    return len(b.rstrip(b"\x90\xcc"))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--target", default="p3")
    ap.add_argument("--only")
    ap.add_argument("--out")
    ap.add_argument("--stdout", action="store_true")
    ap.add_argument("--rebase", metavar="FROM:TO", help="addresses of a module that runs elsewhere than it was linked for (default: REBASE)")
    ap.add_argument("--hi", help="emit functions below this address (default: where the target's static MFC / CRT begins)")
    ap.add_argument("-j", type=int, default=6)
    a = ap.parse_args()
    global _DB
    db = _DB = DB(a.target, tuple(int(x, 16) for x in a.rebase.split(":")) if a.rebase else None)
    db.trial = bool(a.out)           # a run into another directory leaves the shared report alone
    outdir = a.out or os.path.join(ROOT, "src", a.target)
    manual = set()
    for md in {os.path.join(outdir, "manual"), os.path.join(ROOT, "src", "p3", "manual")}:      # a DLL's hand-written functions are kept there too
        if not os.path.isdir(md):
            continue
        for fn in os.listdir(md):
            if fn.endswith(".c"):
                manual |= {int(x, 16) for x in re.findall(r"^PORT_MANUAL\(0x([0-9a-fA-F]+)\)", open(os.path.join(md, fn)).read(), re.M)}
    hi = int(a.hi, 16) if a.hi else db.lib()
    # what only the exception machinery enters works in another function's frame: no function C could express, and nothing calls it
    eh = db.exceptions()
    vas = [va for va, r in db.F.items() if r["has"] and va < hi and va not in manual and va not in eh]
    out_eh = sorted(va for va in eh if va < hi and va in db.F)
    if out_eh and not a.stdout:
        print("exception glue, not emitted: %d %s" % (len(out_eh), " ".join("%x" % v for v in out_eh)))
    if a.only:
        sel = set()
        for q in a.only.split(","):
            if "-" in q:
                lo, h = (int(x, 16) for x in q.split("-"))
                sel |= {v for v in db.F if lo <= v < h}
            else:
                sel.add(int(q, 16))
        vas = [v for v in vas if v in sel]
    vas.sort()
    if a.stdout:
        for r in work(vas):
            print(r.get("text") or r["error"])
            for i in r.get("issues", []):
                print("// issue:", *i)
        return
    chunks = [vas[i:i + 60] for i in range(0, len(vas), 60)]
    res = []
    with ProcessPoolExecutor(a.j, mp_context=multiprocessing.get_context("fork")) as ex:
        for o in ex.map(work, chunks):
            res += o
    write(db, outdir, res)


# the tree is wrong for these (a misjudged stack, code IDA cannot follow): the function stays retail's until its cause is fixed
BROKEN = {"arguments of `...` lost", "popped bytes", "popped bytes of a call", "retaddr", "asm", "helper", "helper value", "op", "statement", "untyped call", "helper lvalue", "register arguments", "float result lost", "this of a call lost", "ecx / edx of a call lost",
          "arguments of a callee unknown", "switch taken for a call"}


def write(db, outdir, res):
    os.makedirs(outdir, exist_ok=True)
    kept = [r for r in res if any(i[0] in BROKEN for i in r.get("issues", []))]
    print("kept retail (broken tree): %d %s" % (len(kept), " ".join("%x" % r["va"] for r in kept)))
    mods = db.modules()
    by = collections.OrderedDict()
    need, gl, blobs = {}, set(), set()
    errs = [r for r in res if "error" in r]
    allres = res
    res = sorted((r for r in res if "error" not in r and r not in kept), key=lambda r: r["va"])
    ported = {r["va"] for r in res}
    for r in res:
        m = next((m for m in mods if m[0] <= r["va"] < m[1]), None)
        k = m[2] if m else "p%02x" % (r["va"] >> 16)
        by.setdefault(k, (m, []))[1].append(r)
        need.update(r["need"])
        blobs |= set(r["blobs"])
        gl |= set(r["globals"])
    ty = Types(db.T)
    gdef, fdef, tabs = [], [], []
    for ea in sorted(gl):
        n = db.name.get(ea)
        if ea in db.IMP:
            t = db.IMP[ea]["t"]
            if ty.k(t) == "ptr":
                t = ty.T[t]["to"]
            d = ty.fdecl(t, "**", paren=True) if ty.k(t) == "func" else "int32_t (STDCALL **)()"
            gdef.append("#define %s (*(%s)%#x)" % (n, d, ea))
            continue
        g = db.G.get(ea)
        if g is None or g["code"]:
            continue
        doc = db.doc.get(ea)
        at = "%#x" % ea
        if db.target == "p3" and db.in_code(ea):        # a switch's index table inside .text: by symbol, so that the product can keep it outside its code pages
            at = "text_%x" % ea
            tabs.append(ea)
            gdef.append("extern uint8_t %s[];" % at)
        gdef.append("#define %s (*(%s)%s)%s" % (n, Fn.pt(type("X", (), {"ty": ty})(), g["t"]) if g["t"] >= 0 else "int32_t *", at, "   /* %s */" % doc if doc else ""))
    calls = set(ported)
    for r in res:
        calls |= set(r["callees"])
    for va in sorted(calls):
        t = db.F[va].get("type", -1)
        d = ty.fdecl(t, db.name[va]) if ty.k(t) == "func" else "int32_t %s()" % db.name[va]
        fdef.append("%s;%s" % (d, "" if va in ported else "   /* retail %#x */" % va))
    need.update(ty.need)
    fwd, defs, b2 = struct_defs(db, need)
    bl = ["typedef struct { uint8_t b[%d]; } blob%d_t;" % (n, n) for n in sorted(blobs | b2 | ty.blobs)]

    def put(fn, s):
        p = os.path.join(outdir, fn)
        if not os.path.exists(p) or open(p, encoding="utf-8").read() != s:
            open(p, "w", encoding="utf-8").write(s)
    G = "/* generated by tools/port/emit.py from the retail syntax tree and kb/ — edit kb/, not this file */\n"
    put("types.gen.h", G + "#pragma once\n#include \"p3rt.h\"\n#define OPENMARE_KB_HAVE_STDINT\n#include \"../../kb/types.h\"\n\n" + "\n".join(bl + sorted(set(fwd))) + "\n\n" + "\n".join(defs))
    put("globals.h", G + "#pragma once\n#include \"types.gen.h\"\n\n" + "\n".join(gdef) + "\n")
    put("funcs.h", G + "#pragma once\n#include \"types.gen.h\"\n\n" + "\n".join(fdef) + "\n")
    files = set()
    for k, (m, rs) in by.items():
        t = "/* %s%s\n * %s */\n" % (k, " — " + m[3] if m and m[3] else "", (m[4] if m and m[4] else "").strip()) if m else "/* %s */\n" % k
        put(k + ".c", G + t + "#include \"globals.h\"\n#include \"funcs.h\"\n\n" + "\n".join(r["text"] for r in rs))
        files.add(k + ".c")
    for fn in os.listdir(outdir):
        if fn.endswith(".c") and fn not in files:
            os.remove(os.path.join(outdir, fn))
    rows = []
    for r in res:
        rows.append("PORT_ROW(%#x, %s, %d, %s)" % (r["va"], r["name"], r["pop"], r["ret"]) if r["pop"] >= 0 else
                    "PORT_ROW_C(%#x, %s, %d, %s)" % (r["va"], r["name"], r["nstack"], r["ret"]))
    put("port_rows.inc", G + "\n".join(rows) + "\n")
    put("syms.tsv", "symbol\tva\tkind\n" + "".join("%s\t%x\tfunc\n" % (db.name[v], v) for v in sorted(db.F)) + "".join("text_%x\t%x\tdata\t%d\n" % (v, v, table_size(db, v)) for v in tabs))
    rp = os.path.join(outdir, "emit_report.tsv")
    with open(rp, "w") as f:
        f.write("va\tname\tissue\tdetail\n")
        for r in allres:
            for i in r.get("issues", []):
                f.write("%x\t%s\t%s\t%s\n" % (r["va"], r["name"], i[0], i[1]))
        for r in errs:
            f.write("%x\t%s\tERROR\t%s\n" % (r["va"], r["name"], r["error"].replace("\n", " | ")))
    c = collections.Counter(i[0] for r in res for i in r["issues"])
    print("emitted %d functions in %d files, %d errors → %s" % (len(res), len(files), len(errs), outdir))
    print("issues:", dict(c.most_common()), "→", rp)
    if errs:
        ec = collections.Counter(r["error"].strip().split("\n")[-1] for r in errs)
        print("errors:", ec.most_common(12))


if __name__ == "__main__":
    main()
