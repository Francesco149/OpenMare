#!/usr/bin/env python3
"""retbytes.py — the bytes of eax that a function of retail leaves unset at its return: whatever its caller, or a callee, had in the register.

  python3 tools/port/retbytes.py VA[,VA..]      one line per function: the mask (1 = al, 2 = ah, 4 and 8 = the upper half) and where it comes from

A result of 8 or 16 bits (`mov ax, [..]; ret`), or none at all, still leaves something in the whole register, and the shadow (tools/rhost/rh_shx.c)
compares the whole register when the decompiler says `int`.  This walks retail's machine code on all paths with one bit per byte of every register:
unset at the entry, set by a load, an immediate or a computation with set bytes only; ecx, edx and the unset bytes of eax are unset after a call
(of a callee listed with no result: all of eax).  The mask = the bytes that every return leaves unset which leaves any unset.  Values that go through memory count as set,
and so does the result of a call nobody has seen the target of: the mask errs to the strict side.  `rhost.py verify` calls a divergence of nothing but
such bytes no divergence."""
import csv, functools, glob, os, re, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import retuse
from retuse import capstone, X

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FULL = [X.X86_REG_EAX, X.X86_REG_ECX, X.X86_REG_EDX, X.X86_REG_EBX, X.X86_REG_ESP, X.X86_REG_EBP, X.X86_REG_ESI, X.X86_REG_EDI]
PART = {r: (i, 0, 4) for i, r in enumerate(FULL)}
for i, r in enumerate([X.X86_REG_AX, X.X86_REG_CX, X.X86_REG_DX, X.X86_REG_BX, X.X86_REG_SP, X.X86_REG_BP, X.X86_REG_SI, X.X86_REG_DI]):
    PART[r] = (i, 0, 2)
for i, r in enumerate([X.X86_REG_AL, X.X86_REG_CL, X.X86_REG_DL, X.X86_REG_BL]):
    PART[r] = (i, 0, 1)
for i, r in enumerate([X.X86_REG_AH, X.X86_REG_CH, X.X86_REG_DH, X.X86_REG_BH]):
    PART[r] = (i, 1, 1)


class Bytes:
    def __init__(self, target="p3"):
        d = os.path.join(retuse.IDA, target)
        self.img = retuse.Image(os.path.join(retuse.spsolve.GAME, retuse.spsolve.FILE[target]))
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        self.md.detail = True
        with open(os.path.join(d, "functions_ida.tsv")) as f:
            self.size = {int(r["va"], 16): int(r["size"]) for r in csv.DictReader(f, delimiter="\t")}
        self.calls, self.void, self.memo, self.code = {}, set(), {}, {}
        p = os.path.join(d, "icalls.tsv")
        if os.path.exists(p):
            with open(p) as f:
                self.calls = {int(r["site"], 16): [int(x, 16) for x in re.findall(r"[0-9a-f]{5,8}", r["targets"])] for r in csv.DictReader(f, delimiter="\t")}
        for p in glob.glob(os.path.join(ROOT, "src", target, "port_rows.inc")) if target == "p3" else ():
            with open(p) as f:
                self.void = {int(m[1], 16) for m in re.finditer(r"PORT_ROW(?:_C)?\((0x[0-9a-f]+), \w+, \d+, PR_VOID\)", f.read())}

    def ins(self, va):
        if va not in self.code:
            self.code[va] = next(self.md.disasm(self.img.at(va, 16), va, 1), None)
        return self.code[va]

    def after_call(self, site, target):
        """eax's unset bytes after a call"""
        t = [target] if target is not None else self.calls.get(site, [])
        return functools.reduce(lambda a, b: a | b, (15 if x in self.void else self.of(x) for x in t), 0)

    def of(self, va):
        if va in self.memo:
            return self.memo[va]
        self.memo[va] = 0                                  # a recursive call adds nothing
        if va not in self.size:
            return 0
        lo, hi = va, va + self.size[va]
        seen, todo, out, saved = {}, [(va, (15,) * 8)], {}, None
        while todo:
            a, s = todo.pop()
            while True:
                old = seen.get(a)
                if old is not None:
                    s = tuple(x | y for x, y in zip(s, old))
                    if s == old:
                        break
                seen[a] = s
                q = self.ins(a)
                if q is None or not self.inside(a, lo, hi):
                    break
                m, ops = q.mnemonic, q.operands
                if m.startswith("ret"):
                    out[a] = s[0]
                    break
                if m == "call" or m == "jmp" or q.group(capstone.CS_GRP_JUMP):
                    t = ops[0].imm & 0xffffffff if ops[0].type == X.X86_OP_IMM else None
                    if m == "call":
                        s = (self.after_call(a, t), 15, 15) + s[3:]
                    elif t is not None:
                        if self.inside(t, lo, hi):
                            todo.append((t, s))
                        elif m == "jmp":                   # a tail call
                            out[a] = self.after_call(a, t)
                        if m == "jmp":
                            break
                    else:
                        o = ops[0]
                        k, tab = 0, o.mem.disp & 0xffffffff if o.type == X.X86_OP_MEM and o.mem.index else None
                        while tab and k < 512:
                            t = self.img.u32(tab + 4 * k)
                            if t is None or not self.inside(t, lo, hi):
                                break
                            todo.append((t, s))
                            k += 1
                        if not k:
                            out[a] = self.after_call(a, None)
                        break
                elif m == "pushal":
                    saved = s
                elif m == "popal" and saved:               # hand-written code gives every register back
                    s = saved
                else:
                    s = self.step(q, m, ops, s)
                a += q.size
        self.memo[va] = functools.reduce(lambda a, b: a & b, [x for x in out.values() if x], 15) if any(out.values()) else 0
        return self.memo[va]

    def inside(self, a, lo, hi):
        return lo <= a < hi

    def step(self, q, m, ops, s):
        def get(o):
            if o.type == X.X86_OP_REG and o.reg in PART:
                r, at, n = PART[o.reg]
                return s[r] >> at & (1 << n) - 1
            return 0
        w = [o for o in q.regs_access()[1] if o in PART]
        new = list(s)

        def put(reg, v):
            r, at, n = PART[reg]
            k = (1 << n) - 1 << at
            new[r] = new[r] & ~k | v << at & k
        if m in ("mov", "xchg") and len(ops) == 2:
            if ops[0].type == X.X86_OP_REG and ops[0].reg in PART:
                put(ops[0].reg, get(ops[1]))
            if m == "xchg" and ops[1].type == X.X86_OP_REG and ops[1].reg in PART:
                put(ops[1].reg, get(ops[0]))
        elif len(ops) == 2 and ops[0].type == X.X86_OP_REG and ops[0].reg in PART and m in ("and", "or", "xor", "add", "sub", "adc", "sbb") and not (
                ops[1].type == X.X86_OP_REG and ops[1].reg == ops[0].reg):
            v = get(ops[0]) | get(ops[1])
            if m == "and" and ops[1].type == X.X86_OP_IMM:
                v &= functools.reduce(lambda a, i: a | (1 << i if ops[1].imm >> 8 * i & 0xff else 0), range(4), 0)
            if m in ("add", "sub", "adc", "sbb") and v:    # a carry out of an unset byte
                v = 15 & ~((v & -v) - 1)
            put(ops[0].reg, v)
        elif m in ("push", "cmp", "test", "nop"):
            pass
        else:                                              # any other result: set if its source registers are
            v = any(get(o) for o in ops[1:]) and m not in ("lea",)
            for r in w:
                if m in ("inc", "dec", "neg", "not", "shl", "shr", "sar", "rol", "ror") and get(ops[0]):
                    v = True
                put(r, 15 if v else 0)
        return tuple(new)


def main():
    b = Bytes()
    for v in sys.argv[1].split(","):
        print("%s %x" % (v, b.of(int(v, 16))))


if __name__ == "__main__":
    main()
