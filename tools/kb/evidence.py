#!/usr/bin/env python3
"""evidence.py — which offsets of the engine's records does retail's machine code touch, with which width?

  python3 tools/kb/evidence.py [-o evidence.tsv]      whole engine, ~2.5 min (run it as a job)
  python3 tools/kb/evidence.py --at STRUCT OFF        the instructions that touch STRUCT+OFF

A linear, flow-insensitive type propagation over the instructions of every function: a register becomes "pointer to
record R" when it is loaded from / added to R's array pointer, returned by an accessor, or passed in ecx by callers
that agree. Good enough to check a field's offset and width by majority; a single hit proves nothing on its own.
Output: struct  off  width  kind(i|f)  sx(count of sign extensions)  zx  reads  writes  example VAs
"""
import argparse, collections, os, struct, sys
import capstone
from capstone import x86 as X

GAME = os.environ.get("OPENMARE_GAME", "/mnt/ephemeral/gog/Patrician 3")
EPHE = os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare")
BASE = 0x400000
# array pointer global -> (record, stride)
ARRAYS = {0x6dd7a4: ("ship_t", 0x180), 0x6dd7a8: ("convoy_t", 0x3c), 0x6dd7a0: ("captain_t", 0x10),
          0x6de508: ("town_t", 0x9f8), 0x6de514: ("office_t", 0x44c), 0x6de518: ("merchant_t", 0x650),
          0x6de510: ("business_t", 0x14), 0x6dd73c: ("sched_rec_t", 0x18), 0x6dd72c: ("route_stop_t", 0xdc),
          0x6dd730: ("chronicle_rec_t", 0x10), 0x6df270: ("town_side_t", 0x1024)}
SINGLE = {0x6dd7a0: "ships_t", 0x6de4a0: "game_world_t", 0x6dd73c: "sched_t", 0x6df2f0: "session_t",
          0x6e55d0: "battle_mgr_t", 0x6dd730: "chronicle_t", 0x6dd728: "routes_t", 0x6de3d8: "price_model_t",
          0x6ddaa0: "names_t", 0x6dfc90: "stats_t", 0x6cc3e8: None}
RET = {0x5303c0: "merchant_t", 0x5303b0: "merchant_t", 0x530400: "office_t", 0x5308a0: "office_t", 0x51f1f0: "building_t"}
FIELDPTR = {("game_world_t", 0x68): "town_t", ("game_world_t", 0x74): "office_t", ("game_world_t", 0x78): "merchant_t",
            ("game_world_t", 0x70): "business_t", ("ships_t", 0): "captain_t", ("ships_t", 4): "ship_t", ("ships_t", 8): "convoy_t",
            ("sched_t", 0): "sched_rec_t", ("town_t", 0x75c): "building_t", ("chronicle_t", 0): "chronicle_rec_t",
            ("routes_t", 4): "route_stop_t", ("town_side_t", 8): "siege_t"}
FIXED = {"captain_t"}


def functions():
    out = []
    for l in open(os.path.join(EPHE, "decompiled-ida/p3/functions_ida.tsv"), encoding="utf-8", errors="replace"):
        p = l.split("\t")
        if p[0] != "va" and p[3] == "0" and int(p[0], 16) < 0x638000:
            out.append((int(p[0], 16), int(p[1])))
    return sorted(out)


REG32 = {}
for a in ("eax ax al ah", "ebx bx bl bh", "ecx cx cl ch", "edx dx dl dh", "esi si", "edi di", "ebp bp", "esp sp"):
    r = a.split()
    for x in r:
        REG32[x] = r[0]


class Scan:
    def __init__(self, img, seeds):
        self.img, self.seeds = img, seeds
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        self.md.detail = True
        self.ev = collections.defaultdict(lambda: [0, 0, 0, 0, []])
        self.this = collections.defaultdict(collections.Counter)

    def hit(self, st, off, w, kind, ins, wr):
        e = self.ev[(st, off, w, kind)]
        m = ins.mnemonic
        e[0] += m == "movsx"; e[1] += m == "movzx"; e[2] += not wr; e[3] += wr
        if len(e[4]) < 6 or self.want == (st, off):
            e[4].append(ins.address)

    want = None

    def run(self, va, size):
        md, reg = self.md, {}
        name = lambda r: REG32.get(md.reg_name(r), md.reg_name(r))
        reg["ecx"] = self.seeds.get(va)
        stack = {}
        for ins in md.disasm(self.img[va - BASE:va - BASE + size], va):
            m, ops = ins.mnemonic, ins.operands
            # classify memory operands
            loaded = None
            for i, o in enumerate(ops):
                if o.type != X.X86_OP_MEM or m == "lea":
                    continue
                b = name(o.mem.base) if o.mem.base else None
                x = name(o.mem.index) if o.mem.index else None
                d = o.mem.disp
                if b is None and x is None:
                    a = d & 0xffffffff
                    if a in ARRAYS and o.size == 4:
                        loaded = ARRAYS[a][0]
                    continue
                if b in ("esp", "ebp") and x is None:
                    if m == "mov" and i == 1:
                        loaded = stack.get((b, d))
                    continue
                st = reg.get(b) or (reg.get(x) if o.mem.scale == 1 else None)
                if st and 0 <= d < 0x3000:
                    kind = "f" if m in ("fld", "fstp", "fst", "fmul", "fadd", "fsub", "fsubr", "fdiv", "fdivr", "fcomp", "fcom") else "i"
                    if not (reg.get(b) and x and o.mem.scale != 1 and False):
                        self.hit(st, d, o.size, kind, ins, i == 0 and m not in ("cmp", "test", "push", "fld", "fmul", "fadd", "fild",
                                 "fsub", "fdiv", "fcomp", "fcom", "fidiv", "fimul", "fiadd", "fisub", "call"))
                    if o.size == 4 and (st, d) in FIELDPTR:
                        loaded = FIELDPTR[(st, d)]
            # transfer
            if m == "call":
                if ops and ops[0].type == X.X86_OP_IMM:
                    t = ops[0].imm & 0xffffffff
                    if reg.get("ecx"):
                        self.this[t][reg["ecx"]] += 1
                    else:
                        self.this[t][None] += 1
                    r = RET.get(t)
                else:
                    r = None
                reg["eax"], reg["ecx"], reg["edx"] = r, None, None
                continue
            if not ops or ops[0].type != X.X86_OP_REG:
                if m == "mov" and ops and ops[0].type == X.X86_OP_MEM and ops[0].mem.base and name(ops[0].mem.base) in ("esp", "ebp") \
                        and not ops[0].mem.index and ops[1].type == X.X86_OP_REG:
                    stack[(name(ops[0].mem.base), ops[0].mem.disp)] = reg.get(name(ops[1].reg)) if ops[1].size == 4 else None
                if m == "push" or m == "pop":
                    stack = {k: v for k, v in stack.items() if k[0] != "esp"}
                continue
            dst = name(ops[0].reg)
            if m == "mov" and ops[0].size == 4:
                s = ops[1]
                if s.type == X.X86_OP_REG:
                    reg[dst] = reg.get(name(s.reg))
                elif s.type == X.X86_OP_IMM:
                    reg[dst] = SINGLE.get(s.imm & 0xffffffff)
                else:
                    reg[dst] = loaded
            elif m == "add" and ops[0].size == 4:
                s = ops[1]
                if s.type == X.X86_OP_REG:
                    reg[dst] = reg.get(dst) or reg.get(name(s.reg))
                elif s.type == X.X86_OP_MEM:
                    reg[dst] = loaded or reg.get(dst)
                else:
                    if reg.get(dst):
                        reg[dst] = None          # moved inside the record: give up
            elif m == "lea":
                o = ops[1].mem
                b = name(o.base) if o.base else None
                x = name(o.index) if o.index else None
                st = (reg.get(b) if b else None) or (reg.get(x) if x and o.scale == 1 else None)
                reg[dst] = st if o.disp == 0 else None
            elif m in ("cmp", "test", "push"):
                pass
            elif ops[0].size == 4 or m in ("movsx", "movzx", "xor", "pop", "sub", "and", "or", "shl", "sar", "shr", "imul", "inc", "dec", "neg", "sbb", "adc"):
                reg[dst] = None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-o", default=os.path.join(EPHE, "kb-evidence.tsv"))
    ap.add_argument("--rounds", type=int, default=4)
    ap.add_argument("--at", nargs=2)
    a = ap.parse_args()
    img = open(os.path.join(GAME, "Patrician3.exe"), "rb").read()
    fns = functions()
    seeds = {}
    for r in range(a.rounds):
        s = Scan(img, seeds)
        if a.at:
            s.want = (a.at[0], int(a.at[1], 16))
        for va, size in fns:
            s.run(va, size)
        new = {}
        for t, c in s.this.items():
            typed = {k: n for k, n in c.items() if k}
            if typed:
                k, n = max(typed.items(), key=lambda x: x[1])
                if n >= 0.6 * sum(typed.values()) and n * 4 >= c.get(None, 0):
                    new[t] = k
        print("round", r, "seeds", len(new), "keys", len(s.ev), file=sys.stderr)
        if new == seeds:
            break
        seeds = new
    if a.at:
        for k, e in s.ev.items():
            if (k[0], k[1]) == s.want:
                print(k, "sx %d zx %d r %d w %d" % tuple(e[:4]), " ".join("%x" % v for v in e[4][:200]))
        return
    with open(a.o, "w") as f:
        f.write("struct\toff\twidth\tkind\tsx\tzx\treads\twrites\texamples\n")
        for k in sorted(s.ev):
            e = s.ev[k]
            f.write("%s\t%x\t%d\t%s\t%d\t%d\t%d\t%d\t%s\n" % (*k, *e[:4], " ".join("%x" % v for v in e[4])))
    with open(a.o + ".this", "w") as f:
        for t in sorted(seeds):
            f.write("%x\t%s\n" % (t, seeds[t]))


if __name__ == "__main__":
    main()
