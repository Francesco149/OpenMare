#!/usr/bin/env python3
"""spsolve.py — how many bytes every call pops, solved from the machine code.

  python3 tools/port/spsolve.py [--target p3|sgl|archiver|vto|aim|schnell] [--at VA[,VA..]] [--dry]
  → $OPENMARE_IDA_LOCAL/<target>/pops.tsv       site, pop, how, slot     every call site (om_ctree.py `pops=` pins them)
    $OPENMARE_IDA_LOCAL/<target>/purge.tsv      function, bytes its `retn` pops
    $OPENMARE_IDA_LOCAL/<target>/funcs.tsv      the functions: entry, popped bytes, the runs of code reached (om_ctree.py `funcs=` makes IDA's list this one)
    $OPENMARE_IDA_LOCAL/<target>/spd.tsv        function, address:stack depth where it changes in address order (`spd=`: IDA's own depths are replaced)
    $OPENMARE_IDA_LOCAL/<target>/thunkargs.tsv  `jmp [slot]` thunks: dwords their callers push (kb_ida.py: prototypes of the renderer's thunks)
    $OPENMARE_IDA_LOCAL/<target>/varargs.tsv    calls of functions with variable arguments: bytes the caller passes (`varargs=`)
    $OPENMARE_IDA_LOCAL/<target>/eh.tsv         functions only the C++ exception machinery enters: handler, catch, unwind (emit.py leaves them out)
    $OPENMARE_IDA_LOCAL/<target>/spsolve.tsv    functions whose stack does not come out even, and why

A callee cleans its arguments (`retn N`), so the caller's stack depth after a call through a pointer is not in the caller's code.  Each such
call is an unknown here.  Facts first: the targets seen at run time (icalls.tsv), import names (`_Name@N`), the renderer's slot table, the
vtables a method itself is in.  Then the function's own equations: depth equal at every join, 0 at every `retn`, a saved register popped
from the slot it was pushed to.  What the equations leave open is chosen by evidence (`how`):
  read    kb/pops.tsv                 seen    run-time targets            import / slot   by name          vtable  the class's own table      even    the equations leave one answer
  like    same table slot and shape as sites that are known, and the equations hold          guess   only plausible"""
import argparse, collections, os, pickle, re, struct, subprocess, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import memcap
if __name__ == "__main__":
    memcap.hard(3000)
import capstone
from capstone import x86_const as X

EPHE = os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare")
MASTER = os.path.join(EPHE, "decompiled-ida")
IDA = os.environ.get("OPENMARE_IDA_LOCAL", MASTER)
GAME = os.environ.get("OPENMARE_GAME", "/mnt/ephemeral/gog/Patrician 3")
FILE = {"p3": "Patrician3.exe", "sgl": "ddraw_Dll.dll", "archiver": "archiver.dll", "aim": "AIM.dll", "vto": "Vto.dll", "schnell": "Schnelltransfer.dll"}
NORET = re.compile(r"_CxxThrowException|^_*(exit|abort|_exit|amsg_exit|ExitProcess|purecall|c_exit)$|ExitProcess|ExitThread|RaiseException_never", re.I)
ODD = {"clc", "cli", "sti", "stc", "in", "out", "insb", "insd", "outsb", "outsd", "hlt", "arpl", "das", "daa", "aaa", "aas", "bound", "into", "iretd", "les", "lds", "retf", "salc", "aad", "aam"}      # data read as code
SAVED = ("ebx", "esi", "edi", "ebp")


# ------------------------------------------------------------------------------------------------ the image
class PE:
    def __init__(self, path):
        b = self.b = open(path, "rb").read()
        pe = struct.unpack_from("<I", b, 0x3c)[0]
        n, opt = struct.unpack_from("<H", b, pe + 6)[0], struct.unpack_from("<H", b, pe + 20)[0]
        self.base = struct.unpack_from("<I", b, pe + 52)[0]
        self.entry = self.base + struct.unpack_from("<I", b, pe + 40)[0]
        self.secs = []
        for i in range(n):
            o = pe + 24 + opt + 40 * i
            vs, va, rs, ro = struct.unpack_from("<IIII", b, o + 8)
            self.secs.append((self.base + va, self.base + va + max(vs, rs), ro, rs, b[o:o + 8].rstrip(b"\0").decode("latin1"), struct.unpack_from("<I", b, o + 36)[0]))
        self.dirs = [struct.unpack_from("<II", b, pe + 24 + 96 + 8 * i) for i in range(16)]
        self.code = [(s[0], s[0] + min(s[1] - s[0], s[3])) for s in self.secs if s[5] & 0x20000000]
        self.imports = self._imports()

    def rd(self, va, n):
        for a, z, ro, rs, _, _ in self.secs:
            if a <= va < z:
                return self.b[ro + va - a:min(ro + va - a + n, ro + rs)]
        return b""

    def dw(self, va):
        x = self.rd(va, 4)
        return struct.unpack("<I", x)[0] if len(x) == 4 else None

    def cstr(self, va):
        return self.rd(va, 256).split(b"\0")[0].decode("latin1")

    def incode(self, va):
        return any(a <= va < z for a, z in self.code)

    def _imports(self):
        out = {}
        rva, sz = self.dirs[1]
        if not rva:
            return out
        d = self.base + rva
        while True:
            oft, _, _, nm, ft = struct.unpack("<IIIII", self.rd(d, 20))
            if not ft:
                break
            dll = self.cstr(self.base + nm)
            i = 0
            while True:
                v = self.dw(self.base + (oft or ft) + 4 * i)
                if not v:
                    break
                out[self.base + ft + 4 * i] = (dll, "ord%d" % (v & 0xffff) if v >> 31 else self.cstr(self.base + v + 2))
                i += 1
            d += 20
        return out

    def exports(self):
        rva, sz = self.dirs[0]
        if not rva:
            return {}
        d = self.base + rva
        nf, nn, af, an, ao = struct.unpack("<IIIII", self.rd(d + 20, 20))
        out = {}
        for i in range(nn):
            o = struct.unpack("<H", self.rd(self.base + ao + 2 * i, 2))[0]
            out[self.cstr(self.base + self.dw(self.base + an + 4 * i))] = self.base + self.dw(self.base + af + 4 * o)
        return out


_WINAPI = None


def winapi():
    """name → bytes popped, from the import libraries of the cross compiler"""
    global _WINAPI
    if _WINAPI is None:
        _WINAPI = {}
        d = os.path.dirname(subprocess.run(["i686-w64-mingw32-gcc", "-print-file-name=libkernel32.a"], capture_output=True, text=True).stdout.strip())
        for l in ("kernel32", "user32", "gdi32", "advapi32", "ole32", "oleaut32", "winmm", "ws2_32", "wsock32", "shell32", "comdlg32", "comctl32", "winspool", "version", "imm32", "ddraw", "dinput",
                  "dinput8", "dsound", "dplayx", "msacm32", "avifil32", "msvfw32", "olepro32", "oledlg", "rasapi32", "wininet", "mpr", "setupapi", "netapi32", "iphlpapi", "tapi32", "vfw32"):
            p = os.path.join(d, "lib%s.a" % l)
            if os.path.exists(p):
                for m in re.finditer(r"__imp__(\w+)@(\d+)$", subprocess.run(["i686-w64-mingw32-nm", p], capture_output=True, text=True).stdout, re.M):
                    _WINAPI.setdefault(m.group(1), int(m.group(2)))
    return _WINAPI


def import_pop(dll, name):
    m = re.match(r"^_?(\w+?)@(\d+)$", name)
    if m:
        return int(m.group(2))
    if re.match(r"(msvc|crtdll)", dll, re.I) and not name.startswith("?"):
        return 0
    m = re.match(r"^\?.*?@@Y([AG])", name)
    if m and m.group(1) == "A" or name.startswith("wsprintf"):      # __cdecl by its decoration
        return 0
    if name in winapi():
        return winapi()[name]
    if (dll.lower(), name) == ("comctl32.dll", "ord17"):            # InitCommonControls()
        return 0
    if dll.lower() in ("ws2_32.dll", "wsock32.dll") and name.startswith("ord"):
        return WINSOCK.get(int(name[3:]))
    if dll.lower() == "comctl32.dll" and name in ("ord13", "ord14", "ord15"):       # MakeDragList, LBItemFromPt, DrawInsert
        return {"ord13": 4, "ord14": 16, "ord15": 12}[name]
    return gamedll(dll).get(name)


# accept bind closesocket connect getpeername getsockname getsockopt htonl htons ioctlsocket inet_addr inet_ntoa listen ntohl ntohs recv ...
WINSOCK = {1: 12, 2: 12, 3: 4, 4: 12, 5: 12, 6: 12, 7: 20, 8: 4, 9: 4, 10: 12, 11: 4, 12: 4, 13: 8, 14: 4, 15: 4, 16: 16, 17: 24, 18: 20, 19: 16, 20: 24, 21: 20,
           22: 8, 23: 12, 51: 12, 52: 4, 55: 8, 56: 8, 57: 8, 101: 16, 111: 0, 112: 4, 115: 8, 116: 0, 151: 8}


_GAMEDLL = {}


def gamedll(dll):
    """export name or ordN → popped bytes, for a DLL that comes with the game: the first `ret` its code reaches"""
    k = dll.lower()
    if k not in _GAMEDLL:
        out = _GAMEDLL[k] = {}
        fn = next((x for x in os.listdir(GAME) if x.lower() == k), None)
        if fn:
            pe = PE(os.path.join(GAME, fn))
            ex = pe.exports()
            base = pe.dw(pe.base + pe.dirs[0][0] + 16) if ex else 0
            fns = pe.base + pe.dw(pe.base + pe.dirs[0][0] + 28) if ex else 0
            byva = {va: n for n, va in ex.items()}
            for i in range(pe.dw(pe.base + pe.dirs[0][0] + 20) if ex else 0):
                va = pe.base + pe.dw(fns + 4 * i)
                p = firstret(pe, va)
                if p is not None:
                    out["ord%d" % (base + i)] = p
                    if va in byva:
                        out[byva[va]] = p
    return _GAMEDLL[k]


def firstret(pe, va):
    seen, work = set(), [va]
    while work and len(seen) < 20000:
        at = work.pop()
        while at not in seen and pe.incode(at):
            seen.add(at)
            i = next(MD.disasm(pe.rd(at, 16), at, 1), None)
            if i is None:
                break
            if i.mnemonic == "ret":
                return i.operands[0].imm if i.operands else 0
            if i.mnemonic[0] == "j":
                if i.operands[0].type == X.X86_OP_IMM:
                    work.append(i.operands[0].imm & 0xffffffff)
                if i.mnemonic == "jmp":
                    break
            at += i.size
    return None


# ------------------------------------------------------------------------------------------------ one function, instruction by instruction
MD = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
MD.detail = True
R32 = {X.X86_REG_EAX: "eax", X.X86_REG_EBX: "ebx", X.X86_REG_ECX: "ecx", X.X86_REG_EDX: "edx", X.X86_REG_ESI: "esi", X.X86_REG_EDI: "edi", X.X86_REG_EBP: "ebp", X.X86_REG_ESP: "esp"}
SUB = {}
for full, parts in (("eax", "AX AL AH"), ("ebx", "BX BL BH"), ("ecx", "CX CL CH"), ("edx", "DX DL DH"), ("esi", "SI"), ("edi", "DI"), ("ebp", "BP"), ("esp", "SP")):
    for q in parts.split():
        SUB[getattr(X, "X86_REG_" + q)] = full
ANY = {**R32, **SUB}


class Lin:
    """constant + a sum of unknown pops (sp relative to the return address; the stack grows down)"""
    __slots__ = ("c", "u")

    def __init__(self, c, u=()):
        self.c, self.u = c, u

    def add(self, k):
        return Lin(self.c + k, self.u)

    def plus(self, site):
        d = dict(self.u)
        d[site] = d.get(site, 0) + 1
        return Lin(self.c, tuple(sorted(d.items())))

    def __eq__(self, o):
        return isinstance(o, Lin) and self.c == o.c and self.u == o.u

    def __hash__(self):
        return hash((self.c, self.u))

    def __repr__(self):
        return "%d%s" % (self.c, "".join("+p_%x" % s + ("*%d" % k if k != 1 else "") for s, k in self.u))

    def val(self, A):
        t = self.c
        for s, k in self.u:
            if s not in A:
                return None
            t += k * A[s]
        return t


class World:
    def __init__(self, target):
        self.t = target
        self.pe = PE(os.path.join(GAME, FILE[target]))
        self.cachef = os.path.join(EPHE, "wt", "cache", "insn.%s.pkl" % target)
        self.cache = pickle.load(open(self.cachef, "rb")) if os.path.exists(self.cachef) else {}
        self.cache0 = len(self.cache)
        self.names, self.F = {}, set()
        p = os.path.join(IDA, target, "ctree.jsonl")
        if not os.path.exists(p):
            p = os.path.join(MASTER, target, "ctree.jsonl")
        if not os.path.exists(p):                # never exported as trees yet: the text export's list
            q = os.path.join(IDA, target, "functions_ida.tsv")
            for l in open(q if os.path.exists(q) else os.path.join(MASTER, target, "functions_ida.tsv")):
                q = l.rstrip("\n").split("\t")
                if re.match(r"^(0x)?[0-9a-fA-F]{6,8}$", q[0]):
                    self.F.add(int(q[0], 16))
                    self.names[int(q[0], 16)] = q[2]
        for l in open(p) if os.path.exists(p) else ():
            m = re.match(r'\{"va":(\d+),"name":"(.*?)","size":\d+,"lib":(\d)', l)
            va = int(m.group(1))
            self.F.add(va)
            self.names[va] = m.group(2)
        # what an earlier run found in a gap is found again or not: it does not count as known
        q = os.path.join(os.path.dirname(p), "funcs.tsv")
        self.F -= {int(l.split("\t")[0], 16) for l in open(q) if l.rstrip().endswith("\tgap")} if os.path.exists(q) else set()
        self.F.add(self.pe.entry)
        self.F0 = set(self.F)
        for n, va in self.pe.exports().items():
            if self.pe.incode(va):
                self.F.add(va)
                self.names[va] = n
        nc = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "kb", "notcode.tsv" if target == "p3" else "notcode.%s.tsv" % target)
        self.notcode = {int(l.split("\t")[0], 16) for l in open(nc) if l[0] in "0123456789"} if os.path.exists(nc) else set()
        self.F -= self.notcode
        # the arguments of the cdecl functions, in bytes (None: `...`), from the trees there are
        self.cargs = {}
        q = os.path.join(os.path.dirname(p), "ctypes.json")
        if os.path.exists(p) and os.path.exists(q):
            import json
            T = json.load(open(q))
            for l in open(p):
                m = re.search(r'"type":(-?\d+)[,}]', l)
                f = T[int(m.group(1))] if m and int(m.group(1)) >= 0 else {}
                if f.get("k") == "func":
                    va = int(l[6:l.index(",")])
                    if "..." in f["s"]:
                        self.cargs[va] = None
                    elif f["cc"] & 0xf0 == 0x30:
                        self.cargs[va] = sum((max(T[a["t"]]["sz"], 1) + 3) & ~3 for a in f["args"])
        self.purge = {}
        self.known, self.how = {}, {}
        self.slots = self.renderer_slots() if target == "p3" else {}
        self.vt_scan()
        self.tables, self.btables = set(), set()
        self.after = set()           # behind a call that does not come back: the next function may start there, unaligned
        self.ptrs = collections.Counter()
        for a, z, ro, rs, nm, fl in self.pe.secs:
            if not fl & 0x20000000 and rs and nm != ".rsrc":
                b = self.pe.b[ro:ro + (rs & ~3)]
                self.ptrs.update(v for v in struct.unpack("<%dI" % (len(b) // 4), b) if v in self.F)

    def keep(self):
        if len(self.cache) > self.cache0 * 1.01:
            os.makedirs(os.path.dirname(self.cachef), exist_ok=True)
            pickle.dump(self.cache, open(self.cachef, "wb"), 4)

    # -------- facts from outside the function
    def renderer_slots(self):
        """slot address → popped bytes: the engine's own table {slot*, export name[64]} x 180, the DLL's own `retn`s"""
        w = PE(os.path.join(GAME, FILE["sgl"]))
        ex = w.exports()
        self.sgl_exports = ex
        out = {}
        purge = {}
        p = os.path.join(IDA, "sgl", "purge.tsv")
        p = p if os.path.exists(p) else os.path.join(MASTER, "sgl", "purge.tsv")
        for l in open(p) if os.path.exists(p) else ():
            a, n = l.split("\t")[:2]
            if n.strip().isdigit():
                purge[int(a, 16)] = int(n)
        for i in range(180):
            s, n = self.pe.dw(0x6bbc28 + 68 * i), self.pe.cstr(0x6bbc28 + 68 * i + 4)
            if n in ex and ex[n] in purge:
                out[s] = purge[ex[n]]
        return out

    def ins(self, va):
        i = self.cache.get(va)
        if i is None:
            b = self.pe.rd(va, 16)
            i = next(MD.disasm(b, va, 1), None) if self.pe.incode(va) else None
            i = self.cache[va] = self.compact(i) if i else 0
        return i

    @staticmethod
    def compact(i):
        ops = []
        for o in i.operands:
            if o.type == X.X86_OP_REG:
                ops.append(("r", R32.get(o.reg), ANY.get(o.reg)))
            elif o.type == X.X86_OP_IMM:
                ops.append(("i", o.imm & 0xffffffff))
            else:
                ops.append(("m", R32.get(o.mem.base), R32.get(o.mem.index), o.mem.scale, o.mem.disp & 0xffffffff, o.mem.segment != 0, o.size))
        try:
            wr = tuple({ANY[r] for r in i.regs_access()[1] if r in ANY})
        except capstone.CsError:
            wr = ()
        return (i.mnemonic, ops, i.address + i.size, wr)

    def vt_scan(self):
        """tables of function pointers in data that code refers to by address; function → [(table, index)]"""
        refs = set()
        for a, z in self.pe.code:
            t = self.pe.rd(a, z - a)
            for m in re.finditer(rb"\xc7[\x00-\x07\x40-\x47\x80-\x87]", t):       # mov dword [r+x], imm32
                k = m.start()
                md = t[k + 1]
                n = 2 + (md & 7 == 4) + (0 if md < 0x40 else 1 if md < 0x80 else 4)
                v = t[k + n:k + n + 4]
                if len(v) == 4:
                    v = struct.unpack("<I", v)[0]
                    if not self.pe.incode(v) and v & 3 == 0:
                        f = self.pe.dw(v)
                        if f in self.F:
                            refs.add(v)
        starts = sorted(refs)
        self.vt, self.inv = {}, collections.defaultdict(list)
        for i, s in enumerate(starts):
            e, L = s, []
            while (i + 1 >= len(starts) or e < starts[i + 1]) and self.pe.dw(e) in self.F:
                L.append(self.pe.dw(e))
                e += 4
            self.vt[s] = L
            for k, f in enumerate(L):
                self.inv[f].append((s, k))

    # -------- tables behind `jmp [r*4+T]`
    def jtable(self, T, lo):
        out = []
        while len(out) < 1024:
            v = self.pe.dw(T + 4 * len(out))
            if v is None or not self.pe.incode(v) or v in self.F and v != lo or abs(v - lo) > 0x20000:
                break
            if out and T + 4 * len(out) in self.tabend:
                break
            out.append(v)
        if out:
            self.tables.add((T, T + 4 * len(out)))
        return out

    def istable(self, va):
        """in a jump table, or in the byte table `mov cl, [eax+T]` that selects from one"""
        if self.names.get(va, "").startswith("jpt_") or any(t <= va < e for t, e in self.tables):
            return True
        return any(t <= va < t + 256 and max(self.pe.rd(t, va - t + 4)) < 64 for t in self.btables)

    tabend = frozenset()


class Func:
    """walks one function; collects unknown pops, equations and what each unknown call looks like"""
    def __init__(self, w, va):
        self.w, self.va = w, va
        self.eq = []            # (Lin, what)  must be 0
        self.sites = {}         # unknown call site → dict
        self.calls = {}         # every call site → pop | None
        self.rets, self.tails, self.notes = set(), [], []
        self.saved = collections.defaultdict(set)
        self.pops = []
        self.visited = {}
        self.uninit = set()
        self.imms = set()
        self.slot, self.jmps = [], []
        self.va_bytes = {}      # call of a function with variable arguments → bytes passed
        self.pushed = {}        # call site → (direct target, pushes since the call before it)
        self.run()
        self.objects()

    def table_in(self, s, r):
        """was the register loaded with the first dword of something (an object's table) before the call at s, or ecx set for it?"""
        import bisect
        order = sorted(self.visited)
        k = bisect.bisect_left(order, s) - 1
        for x in order[max(0, k - 24):k + 1][::-1]:
            i = self.w.ins(x)
            if not i or i[0] == "call":
                break
            if i[0] in ("mov", "lea") and i[1][0][0] == "r" and i[1][0][1] == "ecx":
                return True
        for x in order[max(0, k - 24):k + 1][::-1]:
            i = self.w.ins(x)
            if i and i[1] and i[1][0][0] == "r" and i[1][0][1] == r and i[0] not in ("push", "cmp", "test"):
                return i[0] == "mov" and i[1][1][0] == "m" and i[1][1][4] == 0 and i[1][1][1] is not None
        return False

    def objects(self):
        """a call through a table of an object the walk lost (a loop variable): the instructions in front say how the object is passed.
        `mov t, [R+d]` .. `lea ecx, [R+d]` / `mov ecx, R` (or t loaded from [ecx]): this; `push R`: a COM object"""
        lost = [s for s, d in self.sites.items() if d["conv"] == "?" and d["t"][0] == "slot" and d["t"][1] is None]
        if not lost:
            return
        import bisect
        w, order = self.w, sorted(self.visited)
        for s in lost:
            t = w.ins(s)[1][0]
            k = bisect.bisect_left(order, s) - 1
            src, how, end = None, None, s
            ecx = pushed = phome = None
            for _ in range(16):
                if k < 0:
                    break
                i = w.ins(order[k])
                if not i or i[2] != end or i[0].startswith(("call", "j", "ret")):
                    break
                a = i[1]
                if i[0] in ("mov", "lea") and a[0][0] == "r" and a[0][1] == "ecx" and ecx is None and t[1] != "ecx":
                    ecx = ("r", a[1][1], 0) if a[1][0] == "r" else (i[0], a[1][1], a[1][4]) if a[1][0] == "m" and not a[1][2] else ("x",)
                    if src and src[0] == "ecx" and src[1] == 0:
                        how = "this"
                elif i[0] == "push" and a[0][0] == "r" and pushed is None:
                    pushed = a[0][1]
                if i[0] == "mov" and a[0][0] == "r" and a[0][1] == t[1] and src is None:
                    if a[1][0] != "m" or a[1][2]:
                        break
                    src = (a[1][1], a[1][4])
                    if src == ("ecx", 0) and ecx is None and pushed != "ecx":       # the table comes from [ecx], and ecx is still that
                        how = "this"
                if i[0] == "mov" and a[0][0] == "r" and a[1][0] == "m" and not a[1][2] and src and how is None:      # both read from the same local
                    if a[0][1] == src[0] and src[1] == 0:
                        home = (a[1][1], a[1][4])
                        if ecx and ecx == ("mov",) + home:
                            how = "this"
                        elif phome and phome == home and not ecx:
                            how = "com"
                    elif a[0][1] == pushed and phome is None:
                        phome = (a[1][1], a[1][4])
                elif i[0] == "mov" and a[0][0] == "r" and a[0][1] == pushed and phome is None and a[1][0] == "m" and not a[1][2]:
                    phome = (a[1][1], a[1][4])
                if src and how is None:
                    if ecx and (ecx in (("r", src[0], 0), ("lea",) + src) and (ecx[0] == "lea" or src[1] == 0)):
                        how = "this"
                    elif pushed and pushed == src[0] and src[1] == 0 and not ecx:
                        how = "com"
                if how:
                    d = self.sites[s]
                    d["conv"] = how
                    break
                end = order[k]
                k -= 1

    def run(self):
        w = self.w
        st0 = (Lin(0), {r: ("init", r) for r in ("eax", "ebx", "ecx", "edx", "esi", "edi", "ebp")}, {})
        st0[1]["#"] = ("n", 0)
        st0[1]["#L"] = ("L", frozenset())       # the slots pushed as arguments and not used by a call yet
        work = [(self.va, st0, None)]
        IN = {}
        n = 0
        while work:
            at, (sp, regs, stk), frm = work.pop()
            while True:
                n += 1
                if n > 400000:
                    self.notes.append("too long")
                    return
                old = IN.get(at)
                if old is not None:
                    if old[0] != sp:
                        e = (sub(old[0], sp), "join %x" % at)
                        if e not in self.eq:
                            self.eq.append(e)
                    m = {r: v for r, v in old[1].items() if regs.get(r) == v}
                    if "#L" in regs and "#L" in old[1] and "#L" not in m:      # what both ways have pushed
                        m["#L"] = ("L", regs["#L"][1] & old[1]["#L"][1])
                    if len(m) == len(old[1]) and m.get("#L") == old[1].get("#L"):
                        break
                    if len(old) > 2 and old[2] > 6:
                        break
                    IN[at] = (old[0], m, old[2] + 1)
                    sp, regs = old[0], dict(m)
                else:
                    if at in self.heads or frm is not None:
                        IN[at] = (sp, dict(regs), 0)
                    elif at in self.visited:
                        IN[at] = (sp, dict(regs), 0)
                self.visited[at] = sp
                i = w.ins(at)
                if not i:
                    self.notes.append("bad code at %x" % at)
                    break
                r = self.step(at, i, sp, regs, stk)
                if r is None:
                    break
                sp, regs, stk, nxt = r
                for t in nxt[1:]:
                    work.append((t, (sp, dict(regs), dict(stk)), at))
                if not nxt or nxt[0] is None:
                    break
                if nxt[0] != i[2]:
                    work.append((nxt[0], (sp, dict(regs), dict(stk)), at))
                    break
                at, frm = nxt[0], None
                if at in IN:
                    frm = at

    heads = frozenset()
    frame0 = framed = None

    def operand(self, o, regs, sp, at):
        if o[0] == "r":
            if o[1] == "esp":
                return ("sp", sp)
            return regs.get(o[1]) if o[1] else None
        if o[0] == "i":
            return ("c", o[1])
        _, b, x, sc, d, seg, sz = o
        if seg or sz != 4 and sz != 0:
            return None
        if x:
            return None
        if b is None:
            return ("m", ("c", 0), d)
        v = ("sp", sp) if b == "esp" else regs.get(b)
        if v is None:
            return None
        if v[0] == "init" and v[1] in SAVED:
            self.uninit.add(v[1])
        if v[0] == "sp":
            return ("slot", v[1].add(sx(d)))
        if v[0] == "c" and v[1] < 0x10000:       # a local set to 0 whose address went to a call since
            return None
        return ("m", v, d)

    def step(self, at, i, sp, regs, stk):
        w = self.w
        mn, ops, nx, wr = i
        if mn in ("mov", "movzx") and ops[1][0] == "m" and ops[1][6] == 1 and ops[1][1] and w.pe.incode(ops[1][4]):
            w.btables.add(ops[1][4])
        if mn in ("push", "mov", "cmp") and ops[-1][0] == "i" and ops[-1][1] in w.F:
            self.imms.add(ops[-1][1])
        if mn in ("push", "pop") and ops[0][0] == "r" and not ops[0][1]:      # push ax
            return sp.add(-2 if mn == "push" else 2), regs, stk, [nx]
        if mn == "push":
            v = self.operand(ops[0], regs, sp, at) or ("?", at)
            if v[0] == "slot":
                v = stk.get(v[1], ("?", at))
            sp = sp.add(-4)
            stk = dict(stk)
            stk[sp] = v
            if "#L" in regs and not (v[0] == "init" and (v[1] in SAVED or v[1] == "ecx" and (at < self.va + 6 or at == self.framed))):
                regs["#L"] = ("L", regs["#L"][1] | {sp})
            if v[0] == "init" and v[1] in SAVED and ops[0][0] == "r":
                self.saved[v[1]].add(sp)
            elif v == ("init", "ecx") and at < self.va + 6:       # `push ecx` at the start is room for a local, nothing a call could pop
                del stk[sp]
            else:
                regs["#"] = ("n", regs["#"][1] + 1) if "#" in regs else ("n", 0)
            return sp, regs, stk, [nx]
        if mn == "pop":
            r = ops[0][1] if ops[0][0] == "r" else None
            v = stk.get(sp)
            if r in SAVED:
                self.pops.append((at, r, sp))
            if r and r != "esp":
                regs[r] = v if v else ("?", at)
            return sp.add(4), regs, stk, [nx]
        if mn in ("pushal", "pushad"):
            return sp.add(-32), regs, stk, [nx]
        if mn in ("popal", "popad"):
            for r in ("eax", "ebx", "ecx", "edx", "esi", "edi", "ebp"):
                regs[r] = ("?", at, r)
            return sp.add(32), regs, stk, [nx]
        if mn in ("pushfd", "pushf"):
            return sp.add(-4 if mn == "pushfd" else -2), regs, stk, [nx]
        if mn in ("popfd", "popf"):
            return sp.add(4 if mn == "popfd" else 2), regs, stk, [nx]
        if mn in ("add", "sub", "and", "lea", "mov") and ops[0][0] == "r" and ops[0][1] == "esp":
            if mn in ("add", "sub") and ops[1][0] == "i":
                k = sx(ops[1][1])
                if mn == "sub":
                    regs["#s"] = ("s", at)
                    if 0 < k <= 32 and "#L" in regs and self.fills(nx):      # sub esp, 8; fstp qword [esp]
                        regs["#L"] = ("L", regs["#L"][1] | {sp.add(-j) for j in range(4, k + 4, 4)})
                return sp.add(k if mn == "add" else -k), regs, stk, [nx]
            if mn == "and":                      # `and esp, -8` behind `mov ebp, esp`: the padding is not counted
                return sp, regs, stk, [nx]
            v = None
            if mn == "mov":
                v = self.operand(ops[1], regs, sp, at)
            elif mn == "lea" and ops[1][2] is None and ops[1][1]:
                b = ("sp", sp) if ops[1][1] == "esp" else regs.get(ops[1][1])
                v = ("sp", b[1].add(sx(ops[1][4]))) if b and b[0] == "sp" else None
            if v and v[0] == "slot":
                v = stk.get(v[1])
            if v and v[0] == "sp":
                return v[1], regs, stk, [nx]
            self.notes.append("esp set at %x" % at)
            return sp.plus(at), regs, stk, [nx]
        if mn == "leave":
            v = regs.get("ebp")
            if not v or v[0] != "sp":
                self.notes.append("leave at %x" % at)
                return None
            regs["ebp"] = stk.get(v[1]) or ("?", at)
            return v[1].add(4), regs, stk, [nx]
        if mn in ("ret", "retf"):
            self.rets.add(ops[0][1] if ops else 0)
            self.eq.append((sp, "ret %x" % at))
            return None
        if mn == "jmp":
            t = self.target(ops[0], regs, sp, stk, at)
            if ops[0][0] == "r" and regs.get(ops[0][1], ("",))[0] == "jt":        # mov eax, [eax*4+T] / jmp eax
                return sp, regs, stk, [None] + sorted(set(w.jtable(regs[ops[0][1]][1], self.va)))
            if t[0] == "va":
                if t[1] in w.F and t[1] != self.va:
                    self.eq.append((sp, "jmp out %x" % at))
                    self.tails.append((at, t[1]))
                    return None
                if abs(t[1] - nx) > 16:
                    self.jmps.append((t[1], sp))
                return sp, regs, stk, [t[1]]
            if ops[0][0] == "m" and ops[0][2] and ops[0][3] == 4:
                ts = w.jtable(ops[0][4], self.va)
                if ts:
                    return sp, regs, stk, [None] + sorted(set(ts))
            if ops[0][0] == "m" and ops[0][1] and ops[0][2] is None and w.jtable(ops[0][4], self.va) and not w.pe.incode(0):
                return sp, regs, stk, [None] + sorted(set(w.jtable(ops[0][4], self.va)))
            p = self.pop_of(t, at)
            if t[0] == "ptr":
                self.slot.append(t[1])
            self.eq.append((sp, "jmp out %x" % at))
            self.tails.append((at, p if p is None else ("pop", p)))
            if p is None:
                self.site(at, t, regs, stk, sp, True)
            return None
        if mn == "call":
            return self.call(at, ops[0], sp, regs, stk, nx)
        if mn.startswith("j") or mn.startswith("loop"):
            t = ops[0][1]
            if t in w.F and t != self.va:
                self.eq.append((sp, "jcc out %x" % at))
                self.tails.append((at, t))
                return sp, regs, stk, [nx]
            return sp, regs, stk, [nx, t]
        if mn in ("int3", "hlt", "ud2"):
            return None
        if "#L" in regs and mn in ("fst", "fstp", "fistp", "mov") and ops[0][0] == "m" and ops[0][1] == "esp" and not ops[0][2] and ops[0][4] == 0 and not ops[0][5]:
            room = {sp.add(j) for j in range(0, max(ops[0][6], 4), 4)}
            if room <= (regs["#D"][1] if "#D" in regs else frozenset()):       # the room of the call before is used again (a local at [esp] is none)
                regs["#L"] = ("L", regs["#L"][1] | room)
        # everything else: values of registers
        if mn == "mov" and ops[0][0] == "r":
            r, full = ops[0][1], ops[0][2]
            if r and ops[1][0] == "m" and ops[1][1] is None and ops[1][2] and ops[1][3] == 4 and (w.pe.incode(w.pe.dw(ops[1][4]) or 0) or w.pe.incode(w.pe.dw(ops[1][4] + 4) or 0)):
                regs[r] = ("jt", ops[1][4] if w.pe.incode(w.pe.dw(ops[1][4]) or 0) else ops[1][4] + 4)      # an index that starts at 1
                return sp, regs, stk, [nx]
            if r:
                v = self.operand(ops[1], regs, sp, at)
                if v and v[0] == "init" and v[1] in SAVED or v and v[0] == "m" and v[1][0] == "init" and v[1][1] in SAVED:
                    self.uninit.add(ops[1][1])
                if v and v[0] == "slot":
                    v = stk.get(v[1]) or ("arg", v[1].c) if not v[1].u else stk.get(v[1])
                regs[r] = v or ("?", at)
            elif full and full != "esp":
                regs[full] = ("?", at)
            return sp, regs, stk, [nx]
        if mn == "mov" and ops[0][0] == "m" and ops[0][5] and ops[1][0] == "r" and ops[1][1] == "esp":      # mov fs:[0], esp: what lies there is the frame's
            self.frame0, self.framed = sp, nx
            if "#L" in regs:
                regs["#L"] = ("L", frozenset())         # the frame's own, no arguments
            return sp, regs, stk, [nx]
        if mn == "mov" and ops[0][0] == "m":
            a = self.operand(ops[0], regs, sp, at)
            if a and a[0] == "slot":
                if ops[0][1] == "esp" and not ops[0][2] and ops[0][4] < 64:      # Intel's compiler writes the arguments instead of pushing them
                    regs["#m"] = ("m", (regs["#m"][1] if "#m" in regs else frozenset()) | {ops[0][4] // 4})
                stk = dict(stk)
                v = self.operand(ops[1], regs, sp, at) if ops[0][6] == 4 else None
                stk[a[1]] = v if v and v[0] != "slot" else ("?", at)
            return sp, regs, stk, [nx]
        if mn == "lea" and ops[0][1]:
            m = ops[1]
            b = ("sp", sp) if m[1] == "esp" else regs.get(m[1]) if m[1] else ("c", 0)
            if b and b[0] == "init" and b[1] in SAVED:
                self.uninit.add(b[1])
            if m[2] is None and b and b[0] == "sp":
                regs[ops[0][1]] = ("sp", b[1].add(sx(m[4])))
            elif m[2] is None and b:
                regs[ops[0][1]] = ("+", b, m[4]) if m[4] else b
            else:
                regs[ops[0][1]] = ("?", at)
            return sp, regs, stk, [nx]
        if mn == "xor" and ops[0] == ops[1] and ops[0][0] == "r" and ops[0][1]:
            regs[ops[0][1]] = ("c", 0)
            return sp, regs, stk, [nx]
        if mn == "add" and ops[0][0] == "r" and ops[0][1] and ops[1][0] == "i":
            b = regs.get(ops[0][1])
            regs[ops[0][1]] = ("sp", b[1].add(sx(ops[1][1]))) if b and b[0] == "sp" else ("+", b, ops[1][1]) if b and len(repr(b)) < 200 else ("?", at)
            return sp, regs, stk, [nx]
        for r in wr:
            if r == "esp":
                self.notes.append("esp changed by %s at %x" % (mn, at))
            else:
                regs[r] = ("?", at, r)
        return sp, regs, stk, [nx]

    def target(self, o, regs, sp, stk, at):
        """("va", x) | ("ptr", x) call through the pointer stored at x | ("slot", object, offset) | ("?",)"""
        if o[0] == "i":
            return ("va", o[1])
        v = self.operand(o, regs, sp, at)
        if v and v[0] == "slot":
            v = stk.get(v[1])
        if not v:
            if o[0] == "m" and o[1] and not o[2] and o[1] != "esp" and regs.get(o[1]) is None:      # what the register holds is lost, the place in the table is not
                return ("slot", None, sx(o[4]))
            return ("?",)
        if v[0] == "c":
            return ("va", v[1])
        if v[0] == "m":
            if v[1] == ("c", 0):
                return ("ptr", v[2])
            if v[1][0] == "m":
                obj = v[1][1] if v[1][2] == 0 else ("+", v[1][1], v[1][2])
                if v[1][1] == ("c", 0):
                    obj = ("&", v[1][2])
                return ("slot", obj, v[2])
            if v[1][0] == "c":
                return ("ptr", (v[1][1] + v[2]) & 0xffffffff)
            return ("slot", None, v[2])
        return ("?",)

    def pop_of(self, t, at):
        w = self.w
        if at in w.known:
            return w.known[at]
        p = None
        if t[0] == "va":
            p = w.purge.get(t[1])
            if p is None and t[1] not in w.F:
                w.newf.add(t[1])
        elif t[0] == "ptr":
            if t[1] in w.pe.imports:
                p = import_pop(*w.pe.imports[t[1]])
                if p is not None:
                    w.how[at] = "import"
                else:
                    w.unkimp[w.pe.imports[t[1]]] += 1
            elif t[1] in w.slots:
                p = w.slots[t[1]]
                w.how[at] = "slot"
        elif t[0] == "slot" and t[1] == ("init", "ecx") and t[2] & 3 == 0 and self.va in w.inv:
            ps = set()
            for s, k in w.inv[self.va]:
                L = w.vt[s]
                if t[2] // 4 < len(L):
                    ps.add(w.purge.get(L[t[2] // 4]))
            ps.discard(None)
            if len(ps) == 1:
                p = ps.pop()
                w.how[at] = "vtable"
        return p

    def site(self, at, t, regs, stk, sp, tail=False):
        w = self.w
        top = stk.get(sp)
        d = {"t": t, "tail": tail, "sp": sp, "at": at}
        obj = t[1] if t[0] == "slot" else None
        if obj is not None and regs.get("ecx") == obj:
            d["conv"] = "this"
        elif obj is not None and top == obj:
            d["conv"] = "com"
        else:
            d["conv"] = "?"
        self.sites[at] = d
        return d

    def fills(self, at):
        """do the next instructions write to [esp]?"""
        for _ in range(8):
            i = self.w.ins(at)
            if not i or i[0].startswith(("j", "call", "ret", "push", "pop")):
                return False
            if i[0].startswith(("fst", "fist")) and i[1] and i[1][0][0] == "m" and i[1][0][1] == "esp" and not i[1][0][2] and i[1][0][4] == 0 \
                    or i[0] == "mov" and i[1][1][:2] == ("r", "esp"):
                return True
            at = i[2]
        return False

    def cleaned(self, at):
        """bytes the first `add esp, N` / `pop ecx` behind the call takes off; 0: none before the stack is used otherwise"""
        n, i = 0, self.w.ins(at)
        for _ in range(14):
            i = self.w.ins(i[2])
            if not i or n and i[0] != "pop":
                return n
            if i[0] == "add" and i[1][0][:2] == ("r", "esp") and i[1][1][0] == "i":
                return i[1][1][1]
            if i[0] == "pop" and i[1][0][1] == "ecx":
                n += 4
            elif i[0][0] == "j" or i[0] in ("push", "pop", "call", "ret") or i[0] == "sub" and i[1][0][1] == "esp":
                return n
        return n

    def used(self, at, t, sp, regs):
        """which of the pushed slots this call takes: what is left belongs to a call around it"""
        if "#L" not in regs:
            return
        w, L = self.w, regs["#L"][1]
        n, q = 0, sp
        while q in L:
            n += 4
            q = q.add(4)
        k = None
        if t[0] == "va":
            if t[1] in w.cargs and w.cargs[t[1]] is None:
                self.va_bytes[at] = n
                k = n
            else:
                k = w.purge.get(t[1]) or w.cargs.get(t[1], 0)
        if k is None:
            p = self.pop_of(t, at)
            k = p if p else min(n, 4 * max(regs["#"][1] if "#" in regs else 0, 0))
        gone = frozenset(x for x in L if x.u == sp.u and x.c < sp.c + k)
        regs["#L"] = ("L", L - gone)
        regs["#D"] = ("D", (regs["#D"][1] if "#D" in regs else frozenset()) | gone)       # arguments once, room now

    def call(self, at, o, sp, regs, stk, nx):
        w = self.w
        t = self.target(o, regs, sp, stk, at)
        if t[0] == "va":
            if t[1] == nx:                       # call $+5
                return sp.add(-4), regs, stk, [nx]
            n = w.names.get(t[1], "")
            self.calls[at] = None
            if re.match(r"^_*(alloca_probe|chkstk)$", n):
                v = regs.get("eax")
                if v and v[0] == "c":
                    return sp.add(-((v[1] + 3) & ~3)), regs, stk, [nx]
                self.notes.append("alloca at %x" % at)
                return Lin(sp.c, sp.u).plus(at), regs, stk, [nx]
            if re.match(r"^_*EH_prolog$", n):
                stk = dict(stk)
                stk[sp.add(-4)] = regs.get("ebp") or ("?", at)
                if regs.get("ebp") == ("init", "ebp"):
                    self.saved["ebp"].add(sp.add(-4))
                regs["ebp"] = ("sp", sp.add(-4))
                return sp.add(-16), regs, stk, [nx]
            if NORET.search(n):
                self.calls[at] = w.purge.get(t[1], 0)
                w.after.add(nx)
                return None
        if t[0] == "ptr" and t[1] in w.pe.imports and NORET.search(w.pe.imports[t[1]][1]):
            self.calls[at] = import_pop(*w.pe.imports[t[1]]) or 0
            return None
        self.used(at, t, sp, regs)
        p = self.pop_of(t, at)
        self.calls[at] = p
        self.pushed[at] = (t[1] if t[0] == "va" else None, regs["#"][1] if "#" in regs else -1)
        ind = o[0] != "i"
        if ind or p is None:
            d = self.site(at, t, regs, stk, sp)
            d["pop"] = p
            d["ind"] = ind
            # what lies on the stack above the call: slots pushed by `push` and not a saved register
            k, q = 0, sp
            while q in stk and q != self.frame0 and not (stk[q][0] == "init" and stk[q][1] in SAVED and q in self.saved[stk[q][1]]) and k < 40:
                k += 1
                q = q.add(4)
            d["out"] = 4 * k
            d["loose"] = "#s" in regs or bool(sp.u) and not regs.get("#u")      # there may be more: room made with `sub esp`, a call lost at a join
            if regs.get("#u") and regs["#u"][2].u == sp.u:      # what the last call of unknown pops may have left there comes on top: Solve.reach
                d["prev"] = (regs["#u"][1], regs["#u"][2].c - sp.c)
        nsp = sp.add(p) if p is not None else sp.plus(at)
        if p is None:
            regs["#u"] = ("u", at, nsp)
        stk = {k: v for k, v in stk.items() if not (k.u == nsp.u and k.c < nsp.c)} if p is not None else stk
        if ind or p is None:
            d["n"] = regs["#"][1] if "#" in regs else -1
            k = 0
            while "#m" in regs and k in regs["#m"][1] and w.t == "aim":
                k += 1
            d["n"] = max(d["n"], k)
        regs.pop("#m", None)
        for r in ("eax", "ecx", "edx"):
            regs[r] = ("?", at, r)
        regs["#"] = ("n", 0)
        regs.pop("#s", None)
        return nsp, regs, stk, [nx]


def sx(v):
    return v - (1 << 32) if v >> 31 else v


def sub(a, b):
    d = dict(a.u)
    for s, k in b.u:
        d[s] = d.get(s, 0) - k
    return Lin(a.c - b.c, tuple(sorted((s, k) for s, k in d.items() if k)))


# ------------------------------------------------------------------------------------------------ equations
def epilogue(w, at, r):
    """`pop r` at `at` belongs to the function's exit: only pops, frame release and `ret` follow"""
    for _ in range(14):
        i = w.ins(at)
        if not i:
            return False
        if r == "ebp" and (i[0] == "leave" or i[0] == "mov" and i[1][0] == ("r", "esp", "esp")):
            return False                         # the frame pointer itself, pushed around a call
        if i[0] in ("ret", "leave"):
            return True
        if i[0] == "pop" or i[0] in ("add", "mov") and i[1][0][0] == "r" and i[1][0][1] in ("esp", "eax", "ecx", "edx") or i[0] == "mov" and i[1][0][0] == "m" and i[1][0][5] or i[0] in ("xor", "or") and i[1][0][0] == "r":
            at = i[2]
            continue
        return False
    return False


def equations(w, f):
    E = [(l, q) for l, q in f.eq]
    for at, r, sp in f.pops:
        if len(f.saved.get(r, ())) == 1 and epilogue(w, at, r):
            E.append((sub(sp, next(iter(f.saved[r]))), "pop %s %x" % (r, at)))
    out, seen = [], set()
    for l, q in E:
        if (l.c, l.u) not in seen and (l.c or l.u):
            seen.add((l.c, l.u))
            out.append((l, q))
    return out


def reduce(E, A):
    """gaussian elimination over the unknowns not in A → (rows {pivot: (const, {var: k})}, conflicts)"""
    from fractions import Fraction as Q
    rows, bad = {}, []
    for l, q in E:
        c, d = Q(l.c), {}
        for s, k in l.u:
            if s in A:
                c += k * A[s]
            else:
                d[s] = d.get(s, 0) + Q(k)
        for p, (c2, d2) in rows.items():
            if d.get(p):
                k = d[p]
                c -= k * c2
                for s, v in d2.items():
                    d[s] = d.get(s, 0) - k * v
        d = {s: v for s, v in d.items() if v}
        if not d:
            if c:
                bad.append((int(c), q))
            continue
        p = min(d)
        k = d[p]
        c, d = c / k, {s: v / k for s, v in d.items()}
        for p2 in list(rows):
            c2, d2 = rows[p2]
            if d2.get(p):
                k = d2[p]
                rows[p2] = (c2 - k * c, {s: x for s in set(d) | set(d2) if (x := d2.get(s, 0) - k * d.get(s, 0))})
        rows[p] = (c, d)
    return rows, bad


def even(rows):
    return {p: int(-c) for p, (c, d) in rows.items() if len(d) == 1 and c.denominator == 1}


def S_bad(S, va):
    return [b for b in S.bad.get(va, ()) if b[1].startswith(("ret", "pop", "jmp"))]


# ------------------------------------------------------------------------------------------------ the whole image
def rooted(o):
    """does the object's expression start at something that keeps its meaning across functions?"""
    while isinstance(o, tuple):
        if o[0] in ("&", "c"):
            return True
        if o[0] in ("m", "+"):
            o = o[1]
            continue
        return False
    return False


class Solve:
    def __init__(self, target, hide=()):
        w = self.w = World(target)
        w.newf, w.unkimp = set(), collections.Counter()
        self.this = {}
        if target == "p3":
            for l in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "kb", "this.tsv")):
                p = l.split("\t")
                if p[0][:1] in "0123456789":
                    self.this[int(p[0], 16)] = p[1]
        self.functions(first=True)
        self.entries()
        self.seen()
        for s in hide:
            w.known.pop(s, None)
            w.how.pop(s, None)

    def functions(self, first=False):
        """what every function pops, by its own `retn`, or by the one it jumps to"""
        w = self.w
        for rnd in range(6):
            w.newf = set()
            self.R = {va: Func(w, va) for va in sorted(w.F)} if not rnd else {**self.R, **{va: Func(w, va) for va in new}}
            new = {v for v in w.newf if w.pe.incode(v)} - w.F
            w.F |= new
            if not new:
                break
        self.purges()

    def purges(self):
        w = self.w
        tail = {}
        for va, f in self.R.items():
            if len(f.rets) == 1:
                w.purge[va] = next(iter(f.rets))
            elif len(f.rets) > 1:
                f.notes.append("different retn: %s" % sorted(f.rets))
            elif f.tails:
                tail[va] = [t for _, t in f.tails]
        for _ in range(20):
            n = 0
            for va, ts in list(tail.items()):
                p = {t[1] if isinstance(t, tuple) else w.purge.get(t) for t in ts} - {None}
                if len(p) == 1:
                    w.purge[va] = p.pop()
                    del tail[va]
                    n += 1
            if not n:
                break
        self.dead = {va for va, f in self.R.items() if not f.rets and not f.tails and not f.notes}

    def entries(self):
        """which entries are functions.  Out: tables, blocks and constants the export took for one.  In: call targets, unvisited aligned code"""
        w = self.w
        self.pieces = []            # code that is no function of its own, but code: no gap either
        self.out, self.new = {}, {v: "called" for v in w.F - w.F0}
        for rnd in range(4):
            called, tails, inside, held = set(), set(), {}, set()
            isT = {va for va in self.R if w.istable(va)}
            for va, f in self.R.items():
                if va in isT:
                    continue
                held |= f.imms
                for c in f.calls:
                    i = w.ins(c)
                    if i and i[1][0][0] == "i":
                        called.add(i[1][0][1])
                tails |= {t for a, t in f.tails if not isinstance(t, tuple) and t is not None and w.ins(a)[0] == "jmp"}
                for v in f.visited:
                    if v != va and v in w.F:
                        inside.setdefault(v, va)
            firm = called | set(w.inv) | set(w.pe.exports().values()) | {w.pe.entry}
            cand = {}
            for va, f in self.R.items():
                if va in firm:
                    continue
                E = equations(w, f)
                odd = f.uninit - {"ecx", "edx", "eax"} or any(not l.u and l.c for l, q in E) or any(n.startswith(("bad", "leave", "esp changed")) for n in f.notes)
                if va in isT:
                    cand[va] = "table"
                elif isT and rnd == 0:
                    continue
                elif va in inside and va not in tails:
                    cand[va] = "block of %x" % inside[va]
                elif odd and va not in tails and not w.ptrs[va] and va not in held and (w.names.get(va, "").startswith(("sub_", "Lead", "Trail")) or not w.names.get(va)):
                    cand[va] = "not callable"
                elif odd and (w.ptrs[va] or va in held):
                    # a data pointer or a number?  a block if the function in front runs into it without this entry
                    cand[va] = "?"
            if not cand:
                break
            w.F -= set(cand)
            keys = sorted(w.F)
            import bisect
            redo = {va for va, f in self.R.items() if va in w.F and any(t in cand for _, t in f.tails if not isinstance(t, tuple))}
            redo |= {keys[bisect.bisect_left(keys, v) - 1] for v in cand if v > keys[0]}
            for va in redo:
                self.R[va] = Func(w, va)
            vis = set()
            for va in redo:
                vis |= set(self.R[va].visited)
            for v, why in cand.items():
                if why == "?" and v not in vis:
                    w.F.add(v)
                    continue
                self.out[v] = why
                f = self.R.pop(v, None)
                if f and why != "table":
                    self.pieces.append(f)
        # code nobody walked
        vis = bytearray(b"")
        for lo, hi in w.pe.code:
            vis = bytearray(hi - lo)
            for f in list(self.R.values()) + self.pieces:
                for v in f.visited:
                    if lo <= v < hi:
                        i = w.ins(v)
                        if i:
                            vis[v - lo:i[2] - lo] = b"\1" * (i[2] - v)
            for t, e in w.tables:
                vis[t - lo:e - lo] = b"\1" * (e - t)
            text = w.pe.rd(lo, hi - lo)
            starts = [m.end() for m in re.finditer(rb"(?:^|\x90|\xcc|\xc3|\xc2..|\x00)(?=[^\x90\xcc\x00])", text, re.S)]
            starts = sorted(set(starts) | {v - lo for v in w.after if lo <= v < hi and text[v - lo] in (0x55, 0x56, 0x53, 0x57, 0x8b, 0xb8, 0x6a, 0x83, 0x51)})
            for o in starts:
                v = lo + o
                if o + 16 > len(text) or vis[o] or v in w.F or v in self.out or v in w.notcode or w.pe.incode(w.pe.dw(v)) or w.istable(v):
                    continue
                if v & 15 and v not in w.after and (vis[o - 1] or set(text[(o & ~3) - 4 + (o & 3 > 0) * 0:o]) - {0x90, 0xcc}):
                    continue
                i = w.ins(v)
                if not i or i[0].startswith(("stos", "scas", "lods", "movs", "cmps")) or any(q[0] == "m" and q[1] == "eax" for q in i[1]):
                    continue
                f = Func(w, v)
                E = equations(w, f)
                if f.notes or f.uninit & set(SAVED) or not (f.rets or f.tails) or any(not l.u and l.c for l, q in E) or len(f.visited) < 2 or any(w.ins(x)[0] in ODD or w.ins(x)[0] in ("push", "pop") and w.ins(x)[1][0] == ("r", None, None) or w.ins(x)[0] in ("add", "or", "adc", "and", "xor") and w.ins(x)[1][0][0] == "m" and w.ins(x)[1][0][6] == 1 and w.ins(x)[1][0][1] == w.ins(x)[1][1][2] for x in f.visited if w.ins(x)):
                    continue
                w.F.add(v)
                self.R[v] = f
                self.new[v] = "gap"
                for x in f.visited:
                    i = w.ins(x)
                    if lo <= x < hi:
                        vis[x - lo:i[2] - lo] = b"\1" * (i[2] - x)
        for va in list(w.newf - w.F):
            if w.pe.incode(va) and va not in self.out:
                w.F.add(va)
                self.R[va] = Func(w, va)
                self.new[va] = "called"

        # `jmp X` with nothing on the stack, from several functions: X is a function they end in, not a piece of each
        J = collections.defaultdict(list)
        for va, f in self.R.items():
            for x, sp in f.jmps:
                J[x].append((va, sp))
        J = {x: q for x, q in J.items() if len({va for va, _ in q}) > 1 and all(not sp.u and sp.c == 0 for _, sp in q)}
        tails = {}
        for x in J:
            f = Func(w, x)
            if not f.uninit & set(SAVED) and not f.notes and (f.rets or f.tails) and not any(not l.u and l.c for l, q in equations(w, f)):
                tails[x] = f
        w.F |= set(tails)
        for x in tails:
            self.new[x] = "shared end"
            self.R[x] = Func(w, x)
        for va in {va for x in tails for va, _ in J[x]}:
            self.R[va] = Func(w, va)
        self.purges()

    def extents(self, f):
        """[start, end) runs of the instructions reached"""
        out = []
        for v in sorted(f.visited):
            i = self.w.ins(v)
            if not i:
                continue
            if out and v <= out[-1][1]:
                out[-1][1] = max(out[-1][1], i[2])
            elif out and v - out[-1][1] < 16 and not any(x in self.w.F for x in range(out[-1][1], v)) and self.w.pe.rd(out[-1][1], v - out[-1][1]).strip(b"\x90\xcc") in (b"", b"\x8b\xff", b"\x8d\x49\x00", b"\x8b\xc0", b"\x2e\x8b\xc0"):
                out[-1][1] = i[2]
            else:
                out.append([v, i[2]])
        return out

    def suspects(self):
        """entries of the export that are no functions: a table in the code, or a block of the function in front of it"""
        w = self.w
        called, jumped, owner = collections.Counter(), collections.defaultdict(set), {}
        for va, f in self.R.items():
            for c in f.calls:
                i = w.ins(c)
                if i and i[1][0][0] == "i":
                    called[i[1][0][1]] += 1
            for at, t in f.tails:
                if not isinstance(t, tuple) and t is not None:
                    jumped[t].add((at, va))
        out = []
        for va in sorted(w.F):
            f = self.R.get(va)
            nm = w.names.get(va, "")
            if called[va] or va in w.pe.exports().values() or va == w.pe.entry:
                continue
            reads = f.uninit
            js = [a for a, o in jumped.get(va, ()) if w.ins(a)[0] != "jmp"]
            out.append((va, nm, "table" if nm.startswith("jpt_") or any(t <= va < e for t, e in w.tables) else "", len(js), len(jumped.get(va, ())), reads, S_bad(self, va), w.ptrs[va], f.notes[:2]))
        return out

    def seen(self):
        for l in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "kb", "pops.tsv")):      # read by a person
            q = l.split("\t")
            if q[0] == self.w.t:
                self.w.known[int(q[1], 16)] = int(q[2])
                self.w.how[int(q[1], 16)] = "read"
        p = os.path.join(MASTER, self.w.t, "icalls.tsv")
        if not os.path.exists(p):
            return
        for l in open(p):
            q = l.rstrip("\n").split("\t")
            if len(q) > 1 and q[1].isdigit():
                self.w.known[int(q[0], 16)] = int(q[1])
                self.w.how[int(q[0], 16)] = "seen"

    def walk(self):
        w = self.w
        for va in self.dead:
            w.names[va] = "_exit" if not NORET.search(w.names.get(va, "")) else w.names[va]
        self.R = {va: Func(w, va) for va in sorted(w.F)}
        self.functions_again()

    def functions_again(self):
        w = self.w
        self.A, self.E, self.bad, self.rows = {}, {}, {}, {}
        for va, f in self.R.items():
            E = self.E[va] = equations(w, f)
            rows, bad = reduce(E, {})
            self.rows[va] = rows
            self.bad[va] = bad
            for s, p in even(rows).items():
                if 0 <= p <= 400 and p % 4 == 0 and s in f.sites:
                    self.A[s] = p
                    w.how.setdefault(s, "even")
                elif s in f.sites:
                    bad.append((p, "call %x would pop %d" % (s, p)))

    def reach(self, f, s, B, depth=0):
        """bytes on the stack that a call could pop, given the pops B (and the solved ones) of the calls before it"""
        d = f.sites[s]
        o, pv = d["out"], d.get("prev")
        if pv is None or depth > 60 or pv[0] not in f.sites or "out" not in f.sites[pv[0]]:
            return o
        p = B.get(pv[0], self.A.get(pv[0]))
        if p is None:
            return o
        return max(o, self.reach(f, pv[0], B, depth + 1) - p + pv[1])

    def keys(self, va, d, o=None):
        t = d["t"]
        out = []
        if o is None:
            o = d["out"]
        if t[0] == "ptr":
            out.append(("P", t[1]))
        if t[0] != "slot" or t[2] is None:
            return out + [("X", d["conv"], d["n"], o)]
        off = t[2]
        if rooted(t[1]):
            out.append(("R", repr(t[1]), off))
        cls = self.this.get(va)
        if cls and t[1] is not None and "'init', 'ecx'" in repr(t[1]) and "?" not in repr(t[1]):
            out.append(("T", cls, repr(t[1]), off))
        out += [("S", off, d["conv"], d["n"], o), ("S2", off, d["conv"], d["n"]), ("S3", off, d["conv"])]
        out.append(("N", d["conv"], d["n"], o))
        out.append(("N2", d["conv"], d["n"]))
        return out

    def votes(self):
        w = self.w
        V = self.V = collections.defaultdict(collections.Counter)
        for va, f in self.R.items():
            for s, d in f.sites.items():
                p = d.get("pop")
                if p is None:
                    p = self.A.get(s)
                if p is None or "n" not in d:
                    continue
                for k in self.keys(va, d, self.reach(f, s, {})):
                    V[k][p] += 1
        self.tab = collections.defaultdict(collections.Counter)      # slot offset → what the tables of this image pop there
        for s, L in w.vt.items():
            for k, f in enumerate(L):
                if w.purge.get(f) is not None and w.names.get(f) != "__purecall":
                    self.tab[4 * k][w.purge[f]] += 1

    def weigh(self, va, d, o=None):
        """→ (score per candidate, sure)"""
        import math
        o = d.get("out", 40) if o is None else o
        lim = min(max(o, 0), 60)
        c = {p: 0.0 for p in range(0, lim + 1, 4)} or {0: 0.0}
        sure = None
        for k in self.keys(va, d, o):
            v = self.V.get(k)
            if not v:
                continue
            n = sum(v.values())
            wt = {"P": 6, "R": 5, "T": 5, "S": 3, "S2": 1.5, "S3": 1, "N": .5, "N2": .3, "X": .5}[k[0]]
            for p in c:
                c[p] += wt * math.log((v.get(p, 0) + .02) / (n + .5))
            if sure is None and len(v) == 1 and (k[0] in "PRT" or k[0] == "S" and n >= 3):
                sure = next(iter(v))
        if d.get("n", -1) >= 0:                  # without evidence: what was pushed since the last call, rather less than more
            for p in c:
                c[p] -= 0 if p == 4 * d["n"] else 1.5 if p < 4 * d["n"] else 2.5
            i = self.w.ins(self.w.ins(d["at"])[2]) if d["n"] else None
            if i and i[0] == "add" and i[1][0][:2] == ("r", "esp") and i[1][1] == ("i", 4 * d["n"]):       # the caller takes them off itself
                c[0] += 6
        t = self.tab.get(d["t"][2]) if d["t"][0] == "slot" and d["conv"] == "this" else None
        if t:
            n = sum(t.values())
            for p in c:
                c[p] += 1.5 * math.log((t.get(p, 0) + .02) / (n + .5))
            if len(t) == 1 and sure is None and n >= 2:
                sure = next(iter(t))
        return c, sure

    def choose(self):
        """the unknowns the equations leave open: the best scored assignment that satisfies them"""
        w = self.w
        self.guess, self.margin = {}, {}
        for va, f in self.R.items():
            un = [s for s, d in f.sites.items() if d.get("pop") is None and s not in self.A and "out" in d]
            if not un:
                continue
            rows, _ = reduce(self.E[va], {s: self.A[s] for s in f.sites if s in self.A})
            comp = {s: {s} for s in un}
            extra = set()
            for p, (c, d) in rows.items():
                g = set()
                for s in d:
                    if s in comp:
                        g |= comp[s]
                    else:
                        extra.add(s)
                for s in g:
                    comp[s] = g
            memo = {}

            def W(s, B):
                o = self.reach(f, s, B)
                if (s, o) not in memo:
                    memo[s, o] = self.weigh(va, f.sites[s], o)
                return memo[s, o]
            done = set()
            for s in un:
                if s in done:
                    continue
                g = sorted(comp[s])
                done |= set(g)
                R = [(c, d) for p, (c, d) in rows.items() if set(d) & set(g) and not set(d) & extra]
                beam = self.search(g, R, W)
                if not beam:                     # arguments made with `sub esp, N`, not pushed: any count goes
                    beam = self.search(g, R, lambda s, B: ({**{p: -9.0 for p in range(0, 44, 4)}, **W(s, B)[0]}, W(s, B)[1]))
                best = None if not beam else min(beam[:200], key=lambda q: (self.strays(va, f, q[1]), -q[0]))[1]
                if best is None:
                    self.bad[va].append((0, "no even answer for %s" % " ".join("%x" % x for x in g)))
                    for x in g:
                        c, sure = W(x, {})
                        self.guess[x] = max(c, key=lambda p: c[p])
                        w.how[x] = "guess"
                    continue
                for x, p in best.items():
                    self.guess[x] = p
                    if W(x, best)[1] == p or not p and not self.reach(f, x, best):       # the evidence, or nothing there to pop
                        w.how[x] = "like"
                # one equation, all its other calls sure: the last follows
                for c, d in R:
                    q = [x for x in d if w.how.get(x) != "like"]
                    if len(q) == 1:
                        w.how[q[0]] = "like"
                for x in g:
                    w.how.setdefault(x, "guess")

    def strays(self, va, f, B):
        """instructions that would touch the return address or slots behind the arguments: a sign of a wrong depth"""
        w = self.w
        pop = w.purge.get(va) or 0
        n = 0
        for at, sp in f.visited.items():
            if not sp.u:
                continue
            i = w.ins(at)
            if not i:
                continue
            for o in i[1]:
                if o[0] == "m" and o[1] == "esp" and not o[2]:
                    v = sp.val({**self.A, **self.guess, **B})
                    if v is not None and (0 <= v + sx(o[4]) < 4 or pop and v + sx(o[4]) >= 4 + pop):
                        n += 1
        return n

    def search(self, g, R, W):
        """beam search over the group in address order, equations checked as soon as complete"""
        beam = [(0.0, {})]
        last = [(max(g.index(x) for x in d), c, d) for c, d in R]
        for i, x in enumerate(g):
            nb = []
            eq = [(c, d) for m, c, d in last if m == i]
            for sc, A in beam:
                for p, v in W(x, A)[0].items():
                    B = dict(A)
                    B[x] = p
                    if all(c + sum(k * B[y] for y, k in d.items()) == 0 for c, d in eq):
                        nb.append((sc + v, B))
            nb.sort(key=lambda t: -t[0])
            # keep the beam diverse: the partial sums the open equations need
            keep, cnt = [], collections.Counter()
            opn = [d for m, c, d in last if m > i]
            for sc, A in nb:
                k = tuple(sum(v * A.get(y, 0) for y, v in d.items()) for d in opn)
                if cnt[k] < 3:
                    cnt[k] += 1
                    keep.append((sc, A))
                if len(keep) > 3000:
                    break
            beam = keep
        return beam

    def tailpops(self):
        """a function that ends in `jmp [method]` pops what the method pops: what its callers' equations say, else the evidence for the slot"""
        w = self.w
        by = collections.defaultdict(collections.Counter)
        for f in self.R.values():
            for at, (t, n) in f.pushed.items():
                if t is not None and at in self.A:
                    by[t][self.A[at]] += 1
        n = 0
        for va, f in self.R.items():
            if w.purge.get(va) is not None or f.rets or not f.tails:
                continue
            p = None
            slots = {w.purge[w.vt[s][k]] for s, k in w.inv.get(va, ()) if w.purge.get(w.vt[s][k]) is not None}
            if len(by[va]) == 1:
                p, how = next(iter(by[va])), "callers"
            else:
                for at, d in f.sites.items():
                    if d.get("tail"):
                        c, sure = self.weigh(va, dict(d, n=-1, out=40))
                        best = max(c, key=lambda q: c[q])
                        if any(c.values()):
                            p, how = best, "slot, sure" if sure == best else "slot"
            if p is not None:
                w.purge[va] = p
                self.tailhow[va] = how
                n += 1
        return n

    def all(self):
        self.tailhow = {}
        for rnd in range(3):
            self.walk()
            self.votes()
            if not self.tailpops():
                break
        self.choose()
        return self

    def depths(self, va, f):
        """[(address, depth)] in address order, where the depth is another than at the instruction before; None: not known throughout.
        IDA keeps the depth as a running sum over addresses, not along jumps: a corrected call needs the points behind it moved too"""
        if S_bad(self, va) or self.bad.get(va) or f.notes or f.uninit & {"ebp"}:
            return None
        A = {}
        for s in f.sites:
            p = self.A.get(s, self.guess.get(s))
            if p is not None:
                A[s] = p
        out, last = [], 0
        for at in sorted(f.visited):
            v = f.visited[at].val(A)
            if v is None:
                return None
            if v != last:
                out.append((at, v))
                last = v
        return out or [(va, 0)]

    def exceptions(self):
        """functions only the C++ exception machinery enters: → {va: kind}.  `mov eax, table; jmp ___CxxFrameHandler`; a catch block (returns the
        address to go on at); an unwind step (works in the frame of the function it belongs to)"""
        w, out = self.w, {}
        for va, f in self.R.items():
            i = w.ins(va)
            L = [w.ins(x) for x in sorted(f.visited)][-2:]
            if not i or any(not x for x in L):
                continue
            if len(L) == 2 and L[1][0] == "ret" and L[0][0] == "mov" and L[0][1][0][:2] == ("r", "eax") and L[0][1][1][0] == "i" and w.pe.incode(L[0][1][1][1]) \
                    and L[0][1][1][1] not in w.F and L[0][1][1][1] - va < 0x4000 and L[0][1][1][1] > va:
                out[va] = "catch"
            elif i[0] == "mov" and i[1][0][:2] == ("r", "eax") and i[1][1][0] == "i" and len(f.visited) == 2 and (n := w.ins(i[2])) and n[0] == "jmp" and n[1][0][0] == "i" \
                    and w.pe.rd(i[1][1][1], 4)[1:] == b"\x05\x93\x19":
                out[va] = "handler"
            elif "ebp" in f.uninit and not f.saved.get("ebp") and len(f.visited) < 40:
                out[va] = "unwind"
        return out

    def thunk_args(self):
        w = self.w
        """`jmp [slot]` with cdecl callees: the arguments every caller pushes (all call sites agree) → dwords"""
        out = {}
        c = collections.defaultdict(collections.Counter)
        for f in self.R.values():
            for at, (t, n) in f.pushed.items():
                if t is not None and n >= 0:
                    c[t][n] += 1
        for va, f in self.R.items():
            # also behind instructions that rearrange the arguments in place
            t = f.sites and [d["t"][1] for d in f.sites.values() if d.get("tail") and d["t"][0] == "ptr"] or f.slot
            if len(f.tails) == 1 and not f.rets and not f.calls and len(f.visited) < 24 and t:
                uses = [(sp.c + sx(o[4])) // 4 for at, sp in f.visited.items() if not sp.u and w.ins(at) for o in w.ins(at)[1] if o[0] == "m" and o[1] == "esp"]
                out[va] = (min(c[va]) if c[va] else "?", len(c[va]) == 1, sum(c[va].values()), t[0], max(uses + [0]))
        return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--target", default="p3")
    ap.add_argument("--at", help="functions: print what is known about them")
    ap.add_argument("--dry", action="store_true")
    ap.add_argument("--suspects", action="store_true", help="functions of the export that look like tables or like a piece of the one before")
    ap.add_argument("--test", type=int, metavar="N", help="hide every N-th run-time site and see how many come out right")
    a = ap.parse_args()
    S = Solve(a.target)
    w = S.w
    if a.test:
        truth = dict(w.known)
        ks = sorted(truth)
        tot = collections.Counter()
        for r in range(min(a.test, 3)):
            hid = ks[r::a.test]
            w.known = {k: v for k, v in truth.items() if k not in set(hid)}
            w.how = {k: "seen" for k in w.known}
            S.all()
            for s in hid:
                p = S.A.get(s, S.guess.get(s))
                if p is None:
                    p = next((f.sites[s].get("pop") for f in S.R.values() if s in f.sites), None)
                tot[w.how.get(s, "unwalked"), "ok" if p == truth[s] else "WRONG"] += 1
                if p != truth[s] and r == 0:
                    print("  %x is %d, solved %s (%s)" % (s, truth[s], p, w.how.get(s)))
        for k, v in sorted(tot.items()):
            print(*k, v)
        return
    S.all()
    rows, seen = [], set()
    cnt = collections.Counter()
    # a call at a join, the object lost: this module passes the objects of that place in the table in ecx everywhere else
    by = collections.defaultdict(collections.Counter)
    for f in S.R.values():
        for d in f.sites.values():
            if d["t"][0] == "slot":
                by[d["t"][2]][d["conv"]] += 1
    for f in S.R.values():
        for s, d in f.sites.items():
            o = w.ins(s)[1][0]
            if o[0] != "m" or o[1] == "ecx" or not f.table_in(s, o[1]):      # `call eax`, `call [esi+48h]`: a pointer kept in a record (0x654234)
                continue
            c = by.get(d["t"][2]) if d["t"][0] == "slot" and d["conv"] == "?" else None
            if c and c["this"] >= 10 and not c["com"]:
                d["conv"] = "this"
    for va, f in S.R.items():
        for s, p in f.calls.items():
            d = f.sites.get(s)
            if s in seen:
                continue
            seen.add(s)
            if p is None:
                p = S.A.get(s, S.guess.get(s))
            if p is None and d is None and w.ins(s)[0] == "call":
                continue
            if d is None:
                if p is not None:
                    rows.append((s, p, "direct", ""))
                continue
            t = d["t"]
            h = w.how.get(s, "direct" if not d.get("ind") else "?")
            cnt[h] += d.get("ind", True)
            rows.append((s, "?" if p is None else p, h, "%s %s+%x n%s out%s" % (d["conv"], t[0], t[2] if t[0] == "slot" and t[2] is not None else t[1] if t[0] == "ptr" else 0, d.get("n"), "%d%s" % (S.reach(f, s, S.guess), "+" if d["loose"] else "") if "out" in d else None)))
    w.keep()
    if a.suspects:
        for q in S.suspects():
            if q[2] or q[3] or q[6] or q[5]:
                print("  %x %s %s jcc %d jumps %d uninit %s bad %s ptrs %d %s" % q)
        print("registers as arguments:", " ".join("%x(%s)" % (va, ",".join(sorted(f.uninit & set(SAVED)))) for va, f in sorted(S.R.items()) if f.uninit & set(SAVED)))
        print("no function:", " ".join("%x(%s)" % q for q in sorted(S.out.items())))
        print("new:", " ".join("%x(%s)" % q for q in sorted(S.new.items())))
        return
    if a.at:
        for x in a.at.split(","):
            va = int(x, 16)
            f = S.R[va]
            print("%x pops %s  notes %s  bad %s" % (va, w.purge.get(va), f.notes, S.bad.get(va)))
            for s, d in sorted(f.sites.items()):
                print("   %x pop %s %s  %s" % (s, d.get("pop") if d.get("pop") is not None else S.A.get(s, S.guess.get(s)), w.how.get(s), {k: v for k, v in d.items() if k != "pop"}))
            for l, q in S.E[va]:
                print("     0 =", l, q)
        return
    print("%s: %d functions, call sites through pointers: %s" % (a.target, len(S.R), dict(cnt.most_common())))
    B = [(va, f) for va, f in S.R.items() if S.bad.get(va) or f.notes]
    print("popped bytes of functions that end in a jump through a pointer:", " ".join("%x=%d(%s)" % (va, w.purge[va], h) for va, h in sorted(S.tailhow.items())))
    print("no popped bytes known:", " ".join("%x" % va for va in sorted(S.R) if w.purge.get(va) is None))
    print("functions that do not come out even, or were not followed: %d; imports without a known count: %s" % (len(B), dict(w.unkimp.most_common(12))))
    if a.dry:
        for va, f in B[:60]:
            print("  %x %s %s %s" % (va, w.names.get(va), S.bad[va][:3], f.notes[:2]))
        return
    d = os.path.join(IDA, a.target)
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, "pops.tsv"), "w") as o:
        o.write("site\tpop\thow\tshape\n" + "".join("%x\t%s\t%s\t%s\n" % r for r in sorted(rows)))
    with open(os.path.join(d, "funcs.tsv"), "w") as o:
        o.write("va\tpop\textents\torigin\n" + "".join("%x\t%s\t%s\t%s\n" % (va, w.purge.get(va, 0 if va in S.dead else "?"), ",".join("%x-%x" % tuple(e) for e in S.extents(f)), "gap" if S.new.get(va) == "gap" else "") for va, f in sorted(S.R.items())))
    with open(os.path.join(d, "spd.tsv"), "w") as o:
        n = 0
        for va, f in sorted(S.R.items()):
            q = S.depths(va, f)
            if q:
                n += 1
                o.write("%x\t%s\n" % (va, " ".join("%x:%d" % x for x in q)))
    print("stack depth known at every instruction of %d functions" % n)
    with open(os.path.join(d, "thunkargs.tsv"), "w") as o:
        o.write("va\targs\tall agree\tsites\tslot\tuses\n" + "".join("%x\t%s\t%d\t%d\t%x\t%d\n" % ((va,) + q) for va, q in sorted(S.thunk_args().items())))
    with open(os.path.join(d, "varargs.tsv"), "w") as o:
        o.write("site\tbytes\tcleaned up behind the call\n" + "".join("%x\t%d\t%d\n" % x for x in sorted({(s, n, f.cleaned(s)) for f in S.R.values() for s, n in f.va_bytes.items()})))
    with open(os.path.join(d, "eh.tsv"), "w") as o:
        o.write("va\tkind\n" + "".join("%x\t%s\n" % x for x in sorted(S.exceptions().items())))
    with open(os.path.join(d, "purge.tsv"), "w") as o:
        o.write("va\tpop\n" + "".join("%x\t%s\n" % (va, w.purge.get(va, "?")) for va in sorted(S.R)))
    with open(os.path.join(d, "spsolve.tsv"), "w") as o:
        o.write("va\tname\tbad\tnotes\n" + "".join("%x\t%s\t%s\t%s\n" % (va, w.names.get(va), S.bad[va][:6], f.notes[:6]) for va, f in B))


if __name__ == "__main__":
    main()
