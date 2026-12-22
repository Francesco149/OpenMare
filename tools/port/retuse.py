#!/usr/bin/env python3
"""retuse.py — is a function's result read by anybody, and how much of it?  From the machine code of every call site.

  python3 tools/port/retuse.py [--target p3]     → $EPHE/decompiled-ida/<t>/retuse.tsv; prints what the export types wrongly
  python3 tools/port/retuse.py --target all      the exe, then the DLLs (their exports' results are read by the modules analysed before them)
  python3 tools/port/retuse.py --why VA          the call sites of one function and what each does with the result

The decompiler looks only at the callee: a constructor that ends in `mov eax, esi` becomes void and its callers lose the result; a
function that leaves something in eax becomes int and a shadow run compares garbage.  After every call this walks on (all paths) until
eax is overwritten, and notes which bytes were read: 1 = al, 2 = ah, 4 = the upper half.  What reaches a `ret` unread is the caller's own
result: its callers decide.  Calls through pointers: the targets seen at run time (icalls.tsv); a function whose address is stored may
also be called from a site nobody has seen: the seen sites of the same slot in the same class hierarchy count for it, unseen sites
count when the slot is one only the window classes have, and a callback nobody has seen called counts as read.  Not covered: an unseen
call through a low slot (`--why VA` cannot show those either); the report counts them.

retuse.tsv: va, used (bytes read by a known call site), maybe (the same with the unknown ones), known (1 = its callers were seen), a site
that reads it.
outuse.tsv: dll, export, bytes read of its result, known (0 = its address is also loaded into a register), a site: this module's calls into the
game's DLLs, through import slots and the engine's table of renderer functions.  A DLL's own run reads the files of the other modules.
noedx.tsv: functions that read nothing of edx before they write to it: no __fastcall, whatever the decompiler thinks.
keeps.tsv: va, registers, call sites: functions that never touch ecx / edx and whose callers go on using what was in them (the compiler
knew the callee).  The decompiler takes both for lost and shows a variable nobody set.
takes.tsv: functions that use ecx as it was at their entry and are no thiscall in the tree.
  om_ctree.py   takes → `void *this` in front; keeps → the function's list of spoiled registers; used, but void in the tree → gets a result before the prototypes are pinned
  emit.py       the row's result kind: nothing used by the callers seen (or by any) → PR_VOID; only al → PR_I8; only ax → PR_I16
"""
import argparse, collections, json, os, re, struct, subprocess, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import memcap
if __name__ == "__main__":
    memcap.hard(3000)
import capstone
import spsolve
from capstone import x86_const as X

EPHE = os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare")
IDA = os.environ.get("OPENMARE_IDA_LOCAL", os.path.join(EPHE, "decompiled-ida"))
MODS = ("p3", "sgl", "vto", "schnell", "aim", "archiver")      # who may import from whom: run them in this order
MASK = {X.X86_REG_AL: 1, X.X86_REG_AH: 2, X.X86_REG_AX: 3, X.X86_REG_EAX: 7}
FULL = 7
LIB = 0x638a16       # from here on the static runtime and MFC (kb/modules.tsv): they come with their own prototypes
BIG = 0x80           # only the window classes have vtables this long: an unseen `call [reg+80h..]` is one of theirs


class Image:
    def __init__(self, fn):
        b = open(fn, "rb").read()
        pe = struct.unpack_from("<I", b, 0x3c)[0]
        n, opt = struct.unpack_from("<H", b, pe + 6)[0], struct.unpack_from("<H", b, pe + 20)[0]
        self.base = struct.unpack_from("<I", b, pe + 52)[0]
        self.sec = []
        for i in range(n):
            o = pe + 24 + opt + 40 * i
            vs, va, rs, ro = struct.unpack_from("<IIII", b, o + 8)
            self.sec.append((self.base + va, b[ro:ro + min(rs, max(vs, 1))], struct.unpack_from("<I", b, o + 36)[0]))

    def at(self, va, n):
        for a, d, _ in self.sec:
            if a <= va < a + len(d):
                return d[va - a:va - a + n]
        return b""

    def u32(self, va):
        d = self.at(va, 4)
        return struct.unpack("<I", d)[0] if len(d) == 4 else None


Ins = collections.namedtuple("Ins", "va size kind target reads writes slot imms text cdr cdw")
CD = {X.X86_REG_ECX: 1, X.X86_REG_CX: 1, X.X86_REG_CL: 1, X.X86_REG_CH: 1, X.X86_REG_EDX: 2, X.X86_REG_DX: 2, X.X86_REG_DL: 2, X.X86_REG_DH: 2}


class Code:
    """instructions on demand, with what they do to eax"""
    def __init__(self, img):
        self.img, self.c = img, {}
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        self.md.detail = True

    def ins(self, va):
        if va not in self.c:
            q = next(self.md.disasm(self.img.at(va, 16), va, 1), None)
            self.c[va] = self.sem(q) if q else None
        return self.c[va]

    def sem(self, q):
        m, ops = q.mnemonic, q.operands
        kind, target, slot = "", None, None
        if m in ("ret", "retf"):
            kind = "ret"
        elif m == "call" or m == "jmp" or q.group(capstone.CS_GRP_JUMP):
            kind = "call" if m == "call" else "jmp" if m == "jmp" else "jcc"
            o = ops[0]
            if o.type == X.X86_OP_IMM:
                target = o.imm & 0xffffffff
            elif o.type == X.X86_OP_MEM:
                slot = (o.mem.base, o.mem.index, o.mem.disp & 0xffffffff)
        elif m in ("int3", "hlt", "ud2"):
            kind = "stop"
        rr, ww = q.regs_access()
        r = w = 0
        for x in rr:
            r |= MASK.get(x, 0) if m not in ("pushal", "pushaw") else 0       # hand-written code saves everything: no use of a result
        cr = cw = 0                       # ecx = 1, edx = 2; cdw: overwritten as a whole = +4 / +8
        for x in rr:
            cr |= CD.get(x, 0) << (0 if x in (X.X86_REG_ECX, X.X86_REG_EDX) else 2)      # cl alone = 4, dl alone = 8
        for x in ww:
            w |= MASK.get(x, 0)
            cw |= CD.get(x, 0) | (4 if x == X.X86_REG_ECX else 8 if x == X.X86_REG_EDX else 0)
        if m in ("xor", "sub") and len(ops) == 2 and ops[0].type == ops[1].type == X.X86_OP_REG and ops[0].reg == ops[1].reg:
            cr = 0
        if m == "push" and ops[0].type == X.X86_OP_REG and CD.get(ops[0].reg):
            cr = 0                        # `push ecx` makes room on the stack as often as it passes ecx
        if len(ops) == 2 and ops[0].type == X.X86_OP_REG and ops[0].reg in MASK:
            k = MASK[ops[0].reg]
            o = ops[1]
            if m in ("xor", "sub", "sbb") and o.type == X.X86_OP_REG and o.reg == ops[0].reg:
                r &= ~k
            elif m in ("and", "or", "test") and o.type == X.X86_OP_IMM:
                v, dead = o.imm & 0xffffffff, 0
                if ops[0].reg == X.X86_REG_AH:
                    v <<= 8
                for bit, sel in ((1, 0xff), (2, 0xff00), (4, 0xffff0000)):
                    f = v & sel
                    if k & bit and (m != "or" and f == 0 or m == "or" and f == sel):
                        dead |= bit                 # and eax, 0FFh reads al only; or eax, -1 reads nothing
                r &= ~dead
        imms = [o.imm & 0xffffffff for o in ops if o.type == X.X86_OP_IMM] + [o.mem.disp & 0xffffffff for o in ops if o.type == X.X86_OP_MEM]
        return Ins(q.address, q.size, kind, target, r, w, slot, imms, m + " " + q.op_str, cr, cw)


class Use:
    def __init__(self, target="p3"):
        self.t, self.d = target, os.path.join(IDA, target)
        path = os.path.join(spsolve.GAME, spsolve.FILE[target])
        self.img, self.pe = Image(path), spsolve.PE(path)
        self.outer()
        self.code = Code(self.img)
        self.F, self.ch = {}, {}
        for l in open(os.path.join(self.d, "ctree.jsonl")):
            h = re.match(r'\{"va":(\d+),"name":("(?:[^"\\]|\\.)*").*?"chunks":(\[\[.*?\]\])', l)
            r = json.loads(l)
            r.pop("body", None)
            self.F[r["va"]] = {k: r.get(k) for k in ("name", "type", "lib", "thunk")}
            self.ch[r["va"]] = r["chunks"]
        self.T = json.load(open(os.path.join(self.d, "ctypes.json")))
        self.icalls = {}
        p = os.path.join(self.d, "icalls.tsv")
        if os.path.exists(p):
            for l in open(p):
                c = l.rstrip("\n").split("\t")
                if len(c) > 2 and c[1].isdigit():
                    self.icalls[int(c[0], 16)] = [int(x, 16) for x in c[2].split(",") if re.fullmatch("[0-9a-f]+", x)]
        self.scan()
        self.tables()
        self.solve()

    def outer(self):
        """what the other modules do with this one's exports: {va: [(module, site, bytes, known)]}"""
        self.exp = {v: n for n, v in self.pe.exports().items()} if self.t != "p3" else {}
        self.out = collections.defaultdict(list)
        me = spsolve.FILE[self.t].lower()
        by = {n: v for v, n in self.exp.items()}
        for m in MODS:
            p = os.path.join(IDA, m, "outuse.tsv")
            if self.exp and m != self.t and os.path.exists(p):
                for l in list(open(p))[1:]:
                    dll, n, used, known, site = l.rstrip("\n").split("\t")
                    if dll == me and n in by:
                        self.out[by[n]].append((m, int(site, 16), int(used), known == "1"))

    def slots(self):
        """address of an import slot (or of a variable the engine keeps a renderer function in) → (dll, export)"""
        game = {f.lower() for f in spsolve.FILE.values()}
        out = {a: (d.lower(), n) for a, (d, n) in self.pe.imports.items() if d.lower() in game}
        if self.t == "p3":
            for i in range(180):
                out[self.pe.dw(0x6bbc28 + 68 * i)] = (spsolve.FILE["sgl"].lower(), self.pe.cstr(0x6bbc28 + 68 * i + 4))
        return out

    def outuse(self):
        slots, got = self.slots(), {}
        for f in self.F:
            for q, body in self.sites[f]:
                if q.target is None and q.slot and not q.slot[0] and not q.slot[1] and q.slot[2] in slots:
                    u, _, ret = self.after(f, q.va + q.size) if q.kind == "call" else (0, None, FULL)
                    r = got.setdefault(slots[q.slot[2]], [0, 1, q.va])
                    if (u | ret & self.used[f]) & ~r[0]:
                        r[0], r[2] = r[0] | u | ret & self.used[f], q.va
        for q in self.code.c.values():
            if q and q.kind not in ("call", "jmp") and "[" in q.text and not q.text.split(",")[0].endswith("]"):
                for a in q.imms:
                    if a in slots:
                        got.setdefault(slots[a], [0, 0, q.va])[1] = 0
        return got

    def inside(self, f, va):
        return any(a <= va < b for a, b in self.ch[f])

    def succ(self, f, q):
        """next instructions inside the function; a jump out of it is a tail call"""
        if q.kind in ("ret", "stop"):
            return []
        nxt = q.va + q.size
        if q.kind == "jmp":
            if q.target is not None:
                return [q.target] if self.inside(f, q.target) else []
            if q.slot and q.slot[1]:                 # jmp [reg*4 + table]
                out, a = [], q.slot[2]
                while True:
                    v = self.img.u32(a)
                    if v is None or not self.inside(f, v) or len(out) > 1024:
                        return out
                    out.append(v)
                    a += 4
            return []
        if q.kind == "jcc":
            return [nxt] + ([q.target] if self.inside(f, q.target) else [])
        return [nxt]

    def scan(self):
        """every reachable instruction of every function: call sites, constants"""
        self.sites = {}                   # function → [(call / tail jump, reached from the entry: not in an unwind funclet)]
        self.consts = set()
        for f in self.F:
            seen, todo, out, rest, body = set(), [f], [], [a for a, b in self.ch[f][1:]], True
            while todo or rest:
                if not todo:
                    todo, rest, body = rest, [], False
                va = todo.pop()
                if va in seen:
                    continue
                seen.add(va)
                q = self.code.ins(va)
                if q is None:
                    continue
                if q.target is None:
                    self.consts.update(q.imms)
                if q.kind == "call" or q.kind == "jmp" and (not self.succ(f, q)):
                    out.append((q, body))
                todo += self.succ(f, q)
            self.sites[f] = out

    def tables(self):
        """vtables: runs of function addresses in data whose start the code mentions.  slotof[f] = {(table, slot)}"""
        self.slotof = collections.defaultdict(set)
        self.stored = set(x for x in self.consts if x in self.F)
        self.vt = {}
        for a, d, ch in self.img.sec:
            if ch & 0x20000000:
                continue
            start = None
            for o in range(0, len(d) - 3, 4):
                v = struct.unpack_from("<I", d, o)[0]
                if v not in self.F:
                    start = None
                    continue
                self.stored.add(v)
                if a + o in self.consts:
                    start = a + o
                    self.vt[start] = []
                if start is not None:
                    self.slotof[v].add((start, (a + o - start)))
                    self.vt[start].append(v)

    def after(self, f, va, mask=FULL):
        """what happens to eax from `va` on: (bytes read, the first reader, bytes that arrive at a return)"""
        used, who, ret = 0, None, 0
        seen, todo = {}, [(va, mask)]
        while todo:
            va, m = todo.pop()
            if seen.get(va, 0) | m == seen.get(va, 0):
                continue
            seen[va] = seen.get(va, 0) | m
            q = self.code.ins(va)
            if q is None:
                continue
            r = q.reads & m
            if r & ~used:
                used |= r
                who = who or q
            if q.kind == "ret":
                ret |= m
                continue
            if q.kind == "call" or q.kind == "jmp" and not self.succ(f, q):
                if q.target in self.F:
                    e = self.entry(q.target) & m
                    if e:
                        used |= e
                        who = who or q
                continue
            m = 0 if q.writes & 1 else m & ~q.writes      # al is new: what is left above it is garbage that a `push eax` carries along
            if m:
                todo += [(x, m) for x in self.succ(f, q)]
        return used, who, ret

    def entry(self, f):
        """eax bytes a function reads that it did not set (the CRT's __alloca_probe and friends)"""
        if not hasattr(self, "_e"):
            self._e = {}
        if f not in self._e:
            self._e[f] = 0
            self._e[f] = self.after(f, f)[0]
        return self._e[f]

    # ---- registers a callee leaves alone.  MSVC knows the callees of the same source file: `this` stays in ecx across such a call
    def live(self, f, va, reg, whole=False):
        """is ecx (1) / edx (2) read from `va` on before it is written?  whole: all of it, not a byte of whatever was in it"""
        seen, todo = set(), [va]
        while todo:
            va = todo.pop()
            if va in seen:
                continue
            seen.add(va)
            q = self.code.ins(va)
            if q is None or q.kind == "ret":
                continue
            if q.cdr & (reg if whole else reg | reg << 2):
                return True
            if q.kind == "call" or q.kind == "jmp" and not self.succ(f, q):
                if q.target not in self.F:
                    continue
                if self.takes(q.target, reg, whole):
                    return True
                if self.spoils[q.target] & reg:
                    continue
            elif q.cdw & reg << 2:
                continue
            todo += self.succ(f, q)
        return False

    def takes(self, f, reg, whole=False):
        """does the function read the register as it was at its entry (`this`)?"""
        k = f, reg, whole
        if k not in self._t:
            self._t[k] = False
            self._t[k] = self.live(f, f, reg, whole)
        return self._t[k]

    def given_edx(self, f):
        """does the function read any of edx before it writes any of it?  `mov dx, w; push edx` does not: what lies above dx is garbage"""
        if f not in self._g:
            self._g[f] = False
            seen, todo = set(), [f]
            while todo:
                va = todo.pop()
                q = self.code.ins(va) if va not in seen else None
                seen.add(va)
                if q is None or q.kind == "ret":
                    continue
                if q.cdr & 10:
                    self._g[f] = True
                    break
                if q.kind == "call" or q.kind == "jmp" and not self.succ(f, q):
                    if q.target not in self.F:
                        continue
                    if self.given_edx(q.target):
                        self._g[f] = True
                        break
                    if self.spoils[q.target] & 2:
                        continue
                elif q.cdw & 10:
                    continue
                todo += self.succ(f, q)
        return self._g[f]

    def preserve(self):
        """→ {function: registers out of ecx / edx it never touches, itself or below, that a caller counts on after the call}"""
        self._t, self._g = {}, {}
        own, callees = {}, {}
        for f in self.F:
            w, cs = 0, set()
            seen, todo = set(), [f]
            while todo:
                va = todo.pop()
                if va in seen:
                    continue
                seen.add(va)
                q = self.code.ins(va)
                if q is None:
                    w = 3
                    continue
                w |= q.cdw & 3
                if q.kind == "call" or q.kind == "jmp" and not self.succ(f, q):
                    if q.target in self.F:
                        cs.add(q.target)
                    else:
                        w = 3
                todo += self.succ(f, q)
            own[f], callees[f] = w, cs
        ch = True
        while ch:
            ch = False
            for f in self.F:
                w = own[f]
                for c in callees[f]:
                    w |= own[c]
                if w != own[f]:
                    own[f], ch = w, True
        self.spoils = own
        out, self.relies = collections.defaultdict(int), {}
        for f in self.F:
            for q, body in self.sites[f]:
                if body and q.kind == "call" and q.target in self.F:
                    for reg in (1, 2):
                        if not own[q.target] & reg and self.live(f, q.va + q.size, reg):
                            out[q.target] |= reg
                            self.relies.setdefault((q.target, reg), []).append(q.va)
        return out

    def solve(self):
        self.calls = collections.defaultdict(list)       # callee → [(site, caller, read, reader, arrives at the return, seen)]
        blind = collections.defaultdict(list)            # slot offset → the same for sites with no observed target
        # class hierarchies: vtables that share a function at a slot
        par = {}

        def find(x):
            while par.setdefault(x, x) != x:
                par[x] = par[par[x]]
                x = par[x]
            return x
        small = {f for f in self.F if sum(b - a for a, b in self.ch[f]) <= 8}
        for f, s in self.slotof.items():
            if f in small:
                continue
            by = collections.defaultdict(list)
            for t, o in s:
                by[o].append(t)
            for ts in by.values():
                for t in ts[1:]:
                    par[find(t)] = find(ts[0])
        fam = collections.defaultdict(list)              # (family, slot) → sites
        for f in self.F:
            for q, body in self.sites[f]:
                if not body:
                    u, who, ret = 0, None, 0
                elif q.kind == "call":
                    u, who, ret = self.after(f, q.va + q.size)
                else:
                    u, who, ret = 0, None, FULL          # a tail jump: the target's result is ours
                rec = (q.va, f, u, who, ret)
                if q.target is not None:
                    if q.target in self.F:
                        self.calls[q.target].append(rec)
                    continue
                ts = self.icalls.get(q.va)
                if ts:
                    for t in ts:
                        if t in self.F:
                            self.calls[t].append(rec)
                    k = {(find(t), o) for x in ts for t, o in self.slotof.get(x, ()) if q.slot and o == q.slot[2] or not q.slot}
                    for x in k:
                        fam[x].append(rec)
                elif q.slot and q.slot[0] and not q.slot[1]:
                    blind[q.slot[2]].append(rec)
                elif not (q.slot and not q.slot[0]):     # call reg: any function whose address is stored
                    blind[None].append(rec)
        self.unseen = sum(len(v) for v in blind.values()), sum(len(v) for k, v in blind.items() if k is None or k < BIG)
        self.more = {}
        for f in self.F:
            m = []
            if f in self.stored:
                for t, o in self.slotof.get(f, ()):
                    m += fam.get((find(t), o), []) + (blind.get(o, []) if o >= BIG else [])
            self.more[f] = m
        seen = {t for ts in self.icalls.values() for t in ts}
        for f in self.stored:                            # a callback nobody has seen called: whoever it was given to may read it
            if self.slotof.get(f) or f in seen:
                continue
            self.more[f] = [(0, None, FULL, None, 0)]
        for f in self.exp:                               # the other modules' calls; one nobody imports may be anybody's
            if f in self.F:
                self.calls[f] += [(s, None, u, None, 0) for m, s, u, k in self.out[f]]
                if not self.out[f] or not all(k for m, s, u, k in self.out[f]):
                    self.more[f] = self.more[f] + [(0, None, FULL, None, 0)]
        self.used, self.maybe = self.fix(False), self.fix(True)

    def fix(self, unknown):
        U = {f: 0 for f in self.F}
        while True:
            ch = False
            for f in self.F:
                u = U[f]
                for site, g, r, who, ret in self.calls[f] + (self.more[f] if unknown else []):
                    u |= r | (ret & U[g] if g is not None else 0)
                if u != U[f]:
                    U[f], ch = u, True
            if not ch:
                return U

    def chain(self, f):
        """the shortest way from f's result to an instruction that reads it: [(site, function it is in, reader)]"""
        prev, todo = {f: None}, collections.deque([f])
        while todo:
            g = todo.popleft()
            for site, h, r, who, ret in self.calls[g] + self.more[g]:
                if r:
                    out = [(site, h, who)]
                    while prev[g]:
                        out.append(prev[g][1:])
                        g = prev[g][0]
                    return out[::-1]
                if ret and h is not None and h not in prev:
                    prev[h] = (g, site, h, None)
                    todo.append(h)
        return []

    def known(self, f):
        """have we seen who calls it?  A tail jump through a slot is never logged at run time: its function's own use stands for it"""
        if any(not k for m, s, u, k in self.out.get(f, ())):
            return False
        tail = [c[1] for c in self.more[f] if c[1] is not None and not c[2] and self.code.ins(c[0]).kind == "jmp"]
        tail = [g for g in tail if not self.F[g]["lib"]]          # MFC's own windows have tables this long too
        return bool(self.calls[f] or tail) and not any(self.used[g] for g in tail)

    def ret(self, f):
        """the result type of the tree: (kind, size)"""
        t = self.F[f]["type"]
        t = self.T[t] if t is not None and t >= 0 else {}
        r = t.get("ret", -1)
        return (self.T[r]["k"], self.T[r]["sz"], self.T[r]["s"]) if t.get("k") == "func" and r >= 0 else ("?", 0, "?")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--target", default="p3")
    ap.add_argument("--why")
    a = ap.parse_args()
    if a.target == "all":
        for t in MODS:
            if os.path.exists(os.path.join(IDA, t, "ctree.jsonl")):
                print("== " + t, flush=True)
                subprocess.run([sys.executable, os.path.abspath(__file__), "--target", t], check=True)
        return
    u = Use(a.target)
    if a.why:
        for v in a.why.split(","):
            f = int(v, 16)
            print("%x %s: %s, used %d, maybe %d, callers %d" % (f, u.F[f]["name"], u.ret(f), u.used[f], u.maybe[f], len(u.calls[f])))
            for site, g, who in u.chain(f):
                print("   → %x in %s%s" % (site, u.F[g]["name"] if g else "?", ": %x %s" % (who.va, who.text) if who else ""))
            for tag, L in (("", u.calls[f]), ("unseen? ", u.more[f])):
                for site, g, r, who, ret in L[:400]:
                    if r or ret:
                        print("   %s%x in %s: reads %d %s, returned %d (its own use %d)" % (tag, site, u.F[g]["name"] if g else "?", r, "%x %s" % (who.va, who.text) if who else "", ret, u.maybe[g] if g else 0))
        return
    with open(os.path.join(u.d, "retuse.tsv"), "w") as o:
        o.write("va\tused\tmaybe\tknown\tsite\n")
        for f in sorted(u.F):
            s = next(("%x" % c[0] for c in u.calls[f] if c[2]), "") or next(("%x" % c[0] for c in u.calls[f] if c[4] and u.used[c[1]]), "")
            o.write("%x\t%d\t%d\t%d\t%s\n" % (f, u.used[f], u.maybe[f], u.known(f), s))
    print("calls through pointers never seen: %d, of them through a low slot or a register: %d" % u.unseen)
    with open(os.path.join(u.d, "outuse.tsv"), "w") as o:
        o.write("dll\texport\tused\tknown\tsite\n")
        for (dll, n), (b, k, site) in sorted(u.outuse().items()):
            o.write("%s\t%s\t%d\t%d\t%x\n" % (dll, n, b, k, site))
    keep = u.preserve()
    with open(os.path.join(u.d, "keeps.tsv"), "w") as o:
        o.write("va\tkeeps\tsites\n")
        for f in sorted(keep):
            sites = sorted({v for r in (1, 2) for v in u.relies.get((f, r), [])})
            o.write("%x\t%s\t%s\n" % (f, ",".join(n for r, n in ((1, "ecx"), (2, "edx")) if keep[f] & r), ",".join("%x" % v for v in sites)))
    # a thiscall / fastcall that the tree has as something else: `jmp method` with ecx passed on
    with open(os.path.join(u.d, "takes.tsv"), "w") as o:
        o.write("va\tpop\tcc in the tree\n")
        n = 0
        for f in sorted(u.F):
            t = u.F[f]["type"]
            t = u.T[t] if t is not None and t >= 0 else {}
            if t.get("k") != "func" or t["cc"] & 0xf0 not in (0x30, 0x40, 0x20, 0x50) or u.F[f]["lib"] or f >= LIB:
                continue
            if t["cc"] & 0xf0 != 0x50 and t["args"]:      # the caller cleans up its arguments: no method
                continue
            if u.takes(f, 1, True):
                o.write("%x\t0\t%x\n" % (f, t["cc"] & 0xf0))
                n += 1
    with open(os.path.join(u.d, "noedx.tsv"), "w") as o:
        o.write("va\n" + "".join("%x\n" % f for f in sorted(u.F) if f < LIB and not u.F[f]["lib"] and not u.given_edx(f)))
    print("functions that read ecx at entry and are not thiscall in the tree: %d" % n)
    print("functions whose callers count on ecx / edx surviving the call: %d (%d sites)" % (len(keep), len({v for l in u.relies.values() for v in l})))
    n = collections.Counter()
    lost = []
    for f in u.F:
        k, sz, s = u.ret(f)
        n["void" if k == "void" else "value", "read" if u.used[f] else "maybe" if u.maybe[f] else "never read"] += 1
        if k == "void" and u.used[f]:
            lost.append(f)
    print("functions %d:" % len(u.F), {" / ".join(k): v for k, v in n.items()})
    print("void in the tree, but read: %d" % len(lost), " ".join("%x" % f for f in lost[:400]))
    wide = [f for f in u.F if u.ret(f)[0] in ("int", "bool", "enum") and 0 < u.ret(f)[1] < 4 and u.used[f] >> (1 if u.ret(f)[1] == 1 else 2)]
    print("narrower than what is read: %d" % len(wide), " ".join("%x" % f for f in wide[:100]))


if __name__ == "__main__":
    main()
