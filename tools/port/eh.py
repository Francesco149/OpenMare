"""eh.py — C++ exception handling for the generated C (docs/findings/exceptions.md).

A function whose prologue registers a C++ frame handler (`push -1; push handler; fs:0`) keeps its whole stack frame at retail's offsets in one
struct, with a real registration node {previous, handler, state} at its end.  What the compiler made for the exception machinery, the unwind steps
and the catch blocks, works on that frame alone: here it is translated from the machine code to C, instruction by instruction, over
`bp` = the address retail's ebp would have.  The runtime (tools/port/rt/eh.c) reads the compiler's own tables from the module's data."""
import collections, functools, os, re, struct
import capstone

MAGIC = 0x19930520
R32 = ("eax", "ecx", "edx", "ebx", "esi", "edi")
LOW = {"al": "eax", "cl": "ecx", "dl": "edx", "bl": "ebx"}


class Info:
    """one function's tables"""
    def __init__(self, fi, ebp, states, unwind, tries):
        self.fi, self.ebp, self.states, self.unwind, self.tries = fi, ebp, states, unwind, tries      # tries: [(lo, hi, catch hi, [(type name, disp, address)])]

    @property
    def steps(self):
        return sorted({a for _t, a in self.unwind if a})

    def catches_at(self, eh):
        return {i.address for a in self.catches for i in eh.steps_of(a)}

    @property
    def catches(self):
        return sorted({c[2] for t in self.tries for c in t[3]})


class Eh:
    def __init__(self, db):
        self.db = db
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        self.md.detail = True

    def dw(self, va, n):
        b = self.db.code(va, 4 * n)
        return struct.unpack("<%dI" % n, b) if b and len(b) == 4 * n else None

    @functools.lru_cache(None)
    def info(self, va):
        d = self.db.delta
        b = self.db.code(va, min(48, self.db.F[va]["chunks"][0][1] - va)) or b""
        for m in re.finditer(rb"(?s)\x6a\xff\x68(?=(....))|\xb8(?=(....)\xe8)", b):
            h = struct.unpack("<I", m.group(1) or m.group(2))[0] + d
            t = self.db.code(h, 6) if self.db.in_code(h) else None
            if not t or t[0] != 0xb8 or t[5] != 0xe9:
                continue
            fi = struct.unpack("<I", t[1:5])[0] + d
            w = self.dw(fi, 5)
            if not w or w[0] != MAGIC:
                continue
            un = [self.dw(w[2] + d + 8 * i, 2) for i in range(w[1])]
            un = [(t - (1 << 32) if t >> 31 else t, a and a + d) for t, a in un]
            tries = []
            for i in range(w[3]):
                lo, hi, ch, n, ha = self.dw(w[4] + d + 20 * i, 5)
                hs = []
                for j in range(n):
                    adj, ty, disp, at = self.dw(ha + d + 16 * j, 4)
                    nm = (self.db.code(ty + d + 8, 64).split(b"\0")[0].decode("latin1") if ty else "") or "..."
                    hs.append((nm, disp - (1 << 32) if disp >> 31 else disp, at + d))
                tries.append((lo, hi, ch, hs))
            return Info(fi, b[:3] == b"\x55\x8b\xec" or m.group(1) is None, w[1], un, tries)
        return None

    def ins(self, va, n=600):
        return self.md.disasm(self.db.code(va, n) or b"", va)

    @functools.cached_property
    def spd(self):
        """{function: [(address, esp from here on, relative to the entry)]} (tools/port/spsolve.py)"""
        out = {}
        for l in open(os.path.join(self.db.dir, "spd.tsv")):
            a, b = l.rstrip("\n").split("\t")
            out[self.db.at(a)] = [(self.db.at(x.split(":")[0]), int(x.split(":")[1])) for x in b.split()]
        return out

    def bp(self, r, x):
        """where retail's ebp (of the exception tables) stands in the decompiler's stack offsets"""
        args = [v["stk"] for v in r["lvars"] if "stk" in v and v.get("arg")]
        ret = min(args) - 4 if args else max([-d for _a, d in self.spd.get(r["va"], [])] + [r["frsize"] + r["frregs"]])
        return ret - 4 if x.ebp else ret

    def stores(self, r, x):
        """retail's stores into its frame: [(address, offset from bp, instruction)]"""
        va, S, k, cur, out = r["va"], self.spd.get(r["va"], []), 0, 0, []
        for i in self.ins(va, r["chunks"][0][1] - va):
            while k < len(S) and S[k][0] <= i.address:
                cur = S[k][1]
                k += 1
            o = i.operands
            if i.mnemonic == "mov" and o[0].type == 3 and o[0].mem.base and not o[0].mem.index:
                b = self.md.reg_name(o[0].mem.base)
                if b == "esp":
                    out.append((i.address, cur + o[0].mem.disp + (4 if x.ebp else 0), i))
                elif b == "ebp" and x.ebp:
                    out.append((i.address, o[0].mem.disp, i))
        return out

    # ---- machine code of a step or a catch block → C
    def steps_of(self, va):
        """the instructions a block runs through, by address (every branch followed)"""
        out, todo = {}, [va]
        while todo:
            at = todo.pop()
            for i in self.ins(at):
                if i.address in out:
                    break
                out[i.address] = i
                if i.mnemonic in ("ret", "int3"):
                    break
                if i.mnemonic[0] == "j":
                    t = i.operands[0]
                    if t.type == capstone.x86.X86_OP_IMM and va <= t.imm < va + 0x400 and t.imm not in self.db.F:
                        todo.append(t.imm)
                    if i.mnemonic == "jmp":
                        break
                if i.mnemonic == "call" and self.noret(i):
                    break
        return [out[a] for a in sorted(out)]

    def noret(self, i):
        t = i.operands[0]
        return t.type == capstone.x86.X86_OP_IMM and "CxxThrowException" in self.db.F.get(t.imm, {}).get("name", "")


RETURN = "return"


class Untranslated(Exception):
    pass


class Block:
    """C text of one block: bp = retail's ebp, sp = a small stack of its own.  → self.lines, self.reads / self.writes (offsets from bp)"""
    def __init__(self, eh, va, catch, owner=0):
        self.owner = owner
        self.eh, self.va, self.catch, self.lines = eh, va, catch, []
        self.reads, self.writes, self.addrs, self.callees, self.cont = {}, set(), set(), set(), set()
        self.regs, self.args = set(), 0
        L = eh.steps_of(va)
        at = {i.address for i in L}
        labels = {i.operands[0].imm for i in L if i.mnemonic[0] == "j" and i.operands[0].type == 2 and i.operands[0].imm in at}
        self.flags, self.depth, self.known = None, 0, {}
        self.maxdepth = 0
        for k, i in enumerate(L):
            if i.address in labels:
                self.known = {}
                self.lines.append("l_%x: ;" % i.address)
            self.one(i, at)

    def r(self, n):
        self.regs.add(n)
        return n

    def ea(self, o):
        m = o.mem
        p = []
        b = self.eh.md.reg_name(m.base) if m.base else None
        x = self.eh.md.reg_name(m.index) if m.index else None
        if o.mem.segment and self.eh.md.reg_name(o.mem.segment) == "fs":
            raise Untranslated("fs")
        if b:
            p.append("sp" if b == "esp" else b if b == "ebp" else self.r(b))
        if x:
            p.append("%s * %d" % (self.r(x), m.scale) if m.scale > 1 else self.r(x))
        d = m.disp
        if not p:
            d &= 0xffffffff
            return "%#x" % (d + self.eh.db.delta), None
        return " + ".join(p) + (" + %#x" % d if d > 0 else " - %#x" % -d if d < 0 else ""), d if b == "ebp" and not x else None

    def imm(self, v, i):
        v &= 0xffffffff
        d = self.eh.db.delta
        if d and v in self.eh.db.reloc:
            v += d
        return "%#x" % v if v > 9 else str(v)

    def get(self, o, i):
        if o.type == 1:
            n = self.eh.md.reg_name(o.reg)
            if n == "esp":
                return "(int32_t)sp"
            if n == "ebp":
                return "bp"
            if n in LOW:
                return "(uint8_t)%s" % self.r(LOW[n])
            if n not in R32:
                raise Untranslated(n)
            return self.r(n)
        if o.type == 2:
            return self.imm(o.imm, i)
        a, d = self.ea(o)
        if d is not None and d not in self.writes:
            self.reads.setdefault(d, i.address)
        return "EH_M(%s, %s)" % ({1: "uint8_t", 2: "uint16_t", 4: "int32_t"}[o.size], a)

    def put(self, o, i, v):
        if o.type == 1:
            n = self.eh.md.reg_name(o.reg)
            if n in LOW:
                q = self.r(LOW[n])
                self.lines.append("%s = (%s & ~0xff) | (uint8_t)(%s);" % (q, q, v))
                return
            if n not in R32:
                raise Untranslated(n)
            self.r(n)
            self.lines.append("%s = %s;" % (n, v))
            return
        a, d = self.ea(o)
        if d is not None:
            self.writes.add(d)
        self.lines.append("EH_M(%s, %s) = %s;" % ({1: "uint8_t", 2: "uint16_t", 4: "int32_t"}[o.size], a, v))

    def one(self, i, at):
        db, m, o = self.eh.db, i.mnemonic, i.operands
        a = self.lines.append
        if m == "mov":
            if o[0].type == 1 and o[0].size == 4:
                self.known[i.op_str.split(",")[0]] = o[1].imm & 0xffffffff if o[1].type == 2 else None
            self.put(o[0], i, self.get(o[1], i))
        elif m == "lea":
            t, d = self.ea(o[1])
            if d is not None:
                self.addrs.add(d)
            self.put(o[0], i, "(int32_t)(%s)" % t if "sp" in t.split()[0:1] else t)
        elif m == "push":
            v = self.get(o[0], i)
            a("*--sp = %s;" % v)
            self.depth += 1
            self.maxdepth = max(self.maxdepth, self.depth)
        elif m == "pop":
            self.put(o[0], i, "*sp++")
            self.depth -= 1
        elif m in ("add", "sub", "xor", "or", "and"):
            if o[0].type == 1 and self.eh.md.reg_name(o[0].reg) == "esp":
                n = o[1].imm // 4 * (1 if m == "add" else -1)
                a("sp += %d;" % n)
                self.depth -= n
                self.maxdepth = max(self.maxdepth, self.depth)
                return
            if m in ("xor", "sub") and o[0].type == 1 and o[1].type == 1 and o[0].reg == o[1].reg:
                self.put(o[0], i, "0")
            else:
                self.put(o[0], i, "%s %s %s" % (self.get(o[0], i), {"add": "+", "sub": "-", "xor": "^", "or": "|", "and": "&"}[m], self.get(o[1], i)))
            self.flags = ("test", self.get(o[0], i), None, o[0].size)
        elif m in ("inc", "dec"):
            self.put(o[0], i, "%s %s 1" % (self.get(o[0], i), "+" if m == "inc" else "-"))
            self.flags = ("test", self.get(o[0], i), None, o[0].size)
        elif m == "neg":
            self.put(o[0], i, "-%s" % self.get(o[0], i))
            self.flags = None
        elif m == "test":
            x, y = self.get(o[0], i), self.get(o[1], i)
            self.flags = ("test", x if x == y else "(%s & %s)" % (x, y), None, o[0].size)
            a("fl = %s;" % self.flags[1])
            self.flags = ("test", "fl", None, 4)
        elif m == "cmp":
            a("fl = %s; fr = %s;" % (self.get(o[0], i), self.get(o[1], i)))
            self.flags = ("cmp", "fl", "fr", o[0].size)
        elif m[0] == "j" and m != "jmp":
            if not self.flags or o[0].imm not in at:
                raise Untranslated("%s at %x" % (m, i.address))
            f = self.flags
            op = {"je": "==", "jne": "!=", "jl": "<", "jge": ">=", "jg": ">", "jle": "<=", "jb": "<", "jae": ">=", "ja": ">", "jbe": "<="}.get(m)
            if not op:
                raise Untranslated(m)
            u = "(uint32_t)" if m in ("jb", "jae", "ja", "jbe") else ""
            a("if (%s%s %s %s%s) goto l_%x;" % (u, f[1], op, u, f[2] or "0", o[0].imm))
        elif m == "jmp":
            if o[0].type == 2 and o[0].imm in at:
                a("goto l_%x;" % o[0].imm)
            else:
                self.call(i, tail=True)
        elif m == "call":
            self.call(i)
        elif m == "ret":
            if self.catch:
                v = self.known.get("eax")
                if v is None:
                    raise Untranslated("where does it go on? %x" % i.address)
                v += db.delta
                self.cont.add(v)
                a("return %#x;" % v)
            else:
                a("return 0;")
            self.depth = 0
        elif m == "int3":
            a("__builtin_trap();")
        elif m in ("nop", "leave"):
            pass
        else:
            raise Untranslated("%s %s at %x" % (m, i.op_str, i.address))

    def call(self, i, tail=False):
        db, o = self.eh.db, i.operands[0]
        self.regs |= {"eax", "ecx", "edx"}
        self.known = {}
        f = None
        if o.type == 2:
            f = db.F.get(o.imm)
            if f is None:
                raise Untranslated("calls %x" % o.imm)
            if "CxxThrowException" in f["name"]:
                self.lines.append("eh_again(EH_TOP_%x + bp);" % self.owner)
                return
            t = db.T[f["type"]] if f.get("type", -1) >= 0 else {}
            if t.get("k") != "func":
                raise Untranslated("no type: %s" % f["name"])
            cc = t["cc"] & 0xf0
            nr = {0x80: 1, 0x70: 2}.get(cc, 0)
            n = sum((max(db.T[x["t"]].get("size", 4) if x["t"] >= 0 else 4, 4) + 3) // 4 for x in t["args"][nr:])
            if cc not in (0x30, 0x40, 0x20):
                n = max(f["argsize"], 0) // 4
            who = db.name[o.imm]
            self.callees.add(o.imm)
            void = False
        else:
            void, who, n = False, self.get(o, i), db.pops.get(i.address)
            if n is None:
                n = self.depth * 4
            n //= 4
            cc = 0x80 if o.type == 3 and o.mem.base else 0x50
            if o.type == 3 and not o.mem.base and (o.mem.disp & 0xffffffff) + db.delta not in db.IMP and (o.mem.disp & 0xffffffff) not in db.IMP:
                raise Untranslated("calls through %x" % o.mem.disp)
            nr = 1 if cc == 0x80 else 0
        if n > self.depth and not tail:
            raise Untranslated("%s takes %d words of %d at %x" % (who, n, self.depth, i.address))
        A = (["ecx", "edx"][:nr]) + ["sp[%d]" % k for k in range(n)]
        ty = "(%s (%s *)(%s))" % ("int32_t", {0x80: "THISCALL", 0x70: "FASTCALL", 0x50: "STDCALL"}.get(cc, "CDECL"), ", ".join(["int32_t"] * len(A)) or "void")
        self.lines.append("eax = (%s%s)(%s);" % (ty, who, ", ".join(A)))
        if cc in (0x80, 0x50, 0x70):
            if n:
                self.lines.append("sp += %d;" % n)
            self.depth -= n
        if tail:
            if n and cc not in (0x30, 0x40, 0x20):
                raise Untranslated("tail call with arguments")
            self.lines.append("return 0;")

    def text(self, name):
        R = [r for r in R32 if r in self.regs]
        L = ["static int32_t %s(int32_t ebp)" % name, "{"]
        if R:
            L.append("    int32_t %s;" % ", ".join("%s = 0" % r for r in R))
        if self.maxdepth:
            L.append("    int32_t st[%d], *sp = st + %d;" % (self.maxdepth + 1, self.maxdepth + 1))
        if any("fl = " in x for x in self.lines):
            L.append("    int32_t fl, fr = 0; (void)fr;")
        L += ["    " + re.sub(r"\bbp\b", "ebp", x) for x in self.lines]
        if not (self.lines and self.lines[-1].startswith(("return", "eh_again"))):
            L.append("    return 0;")
        return L + ["}"]


def eas(n, out):
    """every address below a node"""
    if isinstance(n, list):
        if len(n) >= 3 and isinstance(n[0], str) and isinstance(n[1], int) and n[1] > 0x1000:
            out.append(n[1])
        for c in n:
            eas(c, out)
    return out


def statements(n, out):
    if isinstance(n, list):
        if len(n) >= 3 and isinstance(n[0], str) and isinstance(n[2], int) and n[0] in ("expr", "if", "for", "while", "do", "switch", "return", "goto", "break", "continue"):
            out.append(n)
        for c in n:
            statements(c, out)
    return out


class Frame:
    """what Fn needs for a function with a frame handler (emit.py: Fn.escape, Fn.s, Fn.emit)"""
    REG = {8: "eax", 12: "edx", 16: "ecx", 20: "ebx", 28: "ebp", 32: "esi", 36: "edi"}       # the decompiler's numbers

    def __init__(self, eh, r, info, patch):
        self.eh, self.r, self.info, self.va = eh, r, info, r["va"]
        self.bp = eh.bp(r, info)
        self.blocks, self.notes = {}, []
        for a in info.steps + info.catches:
            try:
                self.blocks[a] = Block(eh, a, a in info.catches, self.va)
            except Untranslated as e:
                self.notes.append((a, str(e)))
        first = 8 if info.ebp else 4                     # the first argument, from bp
        self.touch = {d for b in self.blocks.values() for d in list(b.reads) + list(b.writes) + list(b.addrs)}
        self.withargs = any(d >= first for d in self.touch) or bool(info.catches)
        self.flags, self.shadow = set(), {}
        self.before, self.after, self.start = {}, {}, []     # statement (its id) -> lines
        self.patch = patch or {}
        self.kept()
        self.goes_on()

    def kept(self):
        """a register saved in the frame for the steps alone: the decompiler sees a store nobody reads, and drops it"""
        r, lv, W = self.r, self.r["lvars"], set()

        def walk(n):
            if isinstance(n, list):
                if len(n) >= 4 and n[0] == "var":
                    W.add(n[3])
                for c in n:
                    walk(c)
        walk(r["body"])
        disp = {h[1] for t in self.info.tries for h in t[3]}
        need = {d for a, b in self.blocks.items() for d in b.reads if not (a in self.info.catches and d in disp)}
        need = sorted(d for d in need if d < 0)
        used = {d for d in need if any("stk" in lv[i] and lv[i]["stk"] <= self.bp + d < lv[i]["stk"] + lv[i]["w"] for i in W)}
        if not need:
            return
        there = set(eas(r["body"], [])) | self.info.catches_at(self.eh)
        S, I = self.eh.stores(r, self.info), {i.address: i for i in self.eh.ins(self.va, r["chunks"][0][1] - self.va)}
        st = statements(r["body"], [])
        order = sorted(I)
        for d in need:
            L = [(at, i) for at, off, i in S if off == d and not (d in used and (at in there or i.operands[1].type == 1 and self.eh.md.reg_name(i.operands[1].reg) == "esp"))]
            if not L and d not in used:
                self.notes.append((self.va, "nothing stores at bp%+d" % d))        # retail reads a saved register there: its own bug; the step goes
                self.blocks = {a: b for a, b in self.blocks.items() if d not in b.reads}
            if L and d in used:
                # the place also holds a variable that lives in a register by now (the tree still reads it here): the steps get a word of their own
                k = self.shadow.setdefault(d, len(self.shadow))
                for s in st:
                    if s[0] == "expr" and any(off == d and at in eas(s, []) for at, off, i in S):
                        self.after.setdefault(id(s), []).append(("EH_SHADOW(%x, %d) = EH_M(int32_t, EH_BP %+d);" % (self.va, k, d), None))
                for a in self.info.steps:
                    if a in self.blocks:
                        b = self.blocks[a]
                        b.lines = [x.replace("EH_M(int32_t, ebp - %#x)" % -d, "EH_SHADOW_(%x, %d, ebp)" % (self.va, k)) for x in b.lines]
            for at, i in L:
                if i.operands[1].type == 2:
                    self.note_store(st, at, d, "%#x" % (i.operands[1].imm & 0xffffffff))
                    continue
                reg = self.eh.md.reg_name(i.operands[1].reg)
                arg = self.argument(I, S, order, at, reg)
                if arg is not None:
                    self.start.append((d, arg))
                    continue
                src, from_, plus = self.origin(order, I, at, reg)
                if src == "this" and r["argidx"] and lv[r["argidx"][0]].get("reg") == 16:
                    self.start.append((d, r["argidx"][0], plus))
                    continue
                self.note_store(st, at, d, None, from_, plus)

    def origin(self, order, I, at, reg):
        """who set the register that is stored at `at`: → ("this" or None, address of that instruction)"""
        k, plus = order.index(at) - 1, 0
        while k >= 0:
            i = I[order[k]]
            o = i.operands
            w = [self.eh.md.reg_name(x) for x in i.regs_access()[1]]
            if i.mnemonic == "call":
                w += ["eax"] if "EH_prolog" in self.eh.db.F.get(o[0].imm if o[0].type == 2 else 0, {}).get("name", "") else ["eax", "ecx", "edx"]
            if reg in w:
                if i.mnemonic == "lea" and o[1].mem.base and not o[1].mem.index and self.eh.md.reg_name(o[1].mem.base) not in ("esp", "ebp"):
                    reg = self.eh.md.reg_name(o[1].mem.base)
                    plus += o[1].mem.disp
                    k -= 1
                    continue
                if i.mnemonic == "add" and o[1].type == 2:
                    plus += o[1].imm
                    k -= 1
                    continue
                if i.mnemonic == "mov" and o[0].type == 1 and o[1].type == 1 and o[0].size == 4:
                    reg = self.eh.md.reg_name(o[1].reg)
                    k -= 1
                    continue
                return None, i.address, plus
            k -= 1
        return ("this" if reg == "ecx" else None), None, plus

    def argument(self, I, S, order, at, reg):
        """`mov esi, [an argument]; .. mov [slot], esi` → the argument's local"""
        k = order.index(at) - 1
        while k >= 0:
            i = I[order[k]]
            if i.mnemonic == "call" or i.mnemonic[0] == "j":
                return None
            if reg in [self.eh.md.reg_name(x) for x in i.regs_access()[1]]:
                o = i.operands
                if i.mnemonic != "mov" or o[1].type != 3 or not o[1].mem.base or o[1].mem.index:
                    return None
                b = self.eh.md.reg_name(o[1].mem.base)
                if b == "ebp" and self.info.ebp:
                    d = o[1].mem.disp
                elif b == "esp":
                    d = o[1].mem.disp + (4 if self.info.ebp else 0) + ([0] + [x for a, x in self.eh.spd.get(self.va, []) if a <= i.address])[-1]
                else:
                    return None
                return next((j for j in self.r["argidx"] if self.r["lvars"][j].get("stk") == self.bp + d), None)
            k -= 1
        return None

    def place(self, d):
        return "EH_SHADOW(%x, %d)" % (self.va, self.shadow[d]) if d in self.shadow else "EH_M(int32_t, EH_BP %+d)" % d

    def note_store(self, st, at, d, text, made=None, plus=0):
        """the store goes behind the statement that made the value (or, for a constant, in front of the first statement behind it)"""
        lv = self.r["lvars"]
        if text is None:
            for s in st:
                if s[0] == "expr" and s[3][0] == "asg" and made in eas(s, []):
                    q = s[3][3]
                    if q[0] == "var":
                        self.after.setdefault(id(s), []).append(("%s = (int32_t)%%s%s;" % (self.place(d), " + %d" % plus if plus else ""), q[3]))
                        return
            self.flags.add(d)       # "the result is built": set just before the end, when nothing throws any more
            return
        for s in st:
            e = eas(s, [])
            if e and min(e) >= at:
                self.before.setdefault(id(s), []).append("%s = %s;" % (self.place(d), text))
                return
        self.flags.add(d)

    def goes_on(self):
        """labels where the catch blocks go on"""
        st = statements(self.r["body"], [])
        self.conts = sorted({c for a in self.info.catches if a in self.blocks for c in self.blocks[a].cont})
        self.where, self.extra = {}, {}
        for c in self.conts:
            at, extra = self.patch.get(c, (None, ""))
            self.extra[c] = extra
            if at == RETURN:
                self.where[c] = 0
                continue
            best = None
            for s in st:
                e = eas(s, [])
                if at is not None and at in e or at is None and e and c <= min(e) and (best is None or min(e) < best[0]):
                    best = (min(e), s)
            if not best:
                self.notes.append((c, "nothing to go on at"))
                continue
            self.where[c] = best[1][1]
            self.before.setdefault(id(best[1]), []).append("eh_%x: ;" % c)
            if c not in self.patch:
                self.notes.append((c, "goes on at statement %x (%s): look at it" % (best[1][1], best[1][0])))

    def functions(self):
        """the C in front of the function"""
        L, n = [], "%x" % self.va
        for a in sorted(self.blocks):
            L += self.blocks[a].text("eh_%s_%x" % (n, a))
        L += ["static int32_t eh_%s(int32_t at, int32_t ebp)" % n, "{", "    switch (at) {"]
        L += ["    case %#x: return eh_%s_%x(ebp);" % (a, n, a) for a in sorted(self.blocks)]
        L += ["    /* %x: %s */" % x for x in self.notes if x[0] in self.info.steps + self.info.catches]
        L += ["    }", "    return 0;", "}"]
        L += ["static int32_t CDECL eh_on_%s(void *rec, void *node, void *ctx, void *disp)" % n, "{", "    (void)ctx; (void)disp;",
              "    return eh_frame(rec, node, %#x, eh_%s, %s);" % (self.info.fi, n, "EH_TOP_%s" % n if self.info.catches else "0"), "}"]
        return L
