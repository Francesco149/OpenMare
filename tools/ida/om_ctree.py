# om_ctree.py — IDA 9.x headless: export the Hex-Rays SYNTAX TREE of every function (not its text) for tools/port/emit.py.
#
# Run through `python3 tools/ida/ida.py ctree [TARGET]` (idat -A -S<this> -Oom:<out>[;kb=<knowledge.json>][;types=<types.h>]).
# Outputs (<out>, derived from the user's binary, never committed):
#   ctree.jsonl     one object per function: va, name, proto, locals (type, register / stack offset), tree, warnings
#   ctypes.json     the type table the trees refer to by index (every struct with its members)
#   cglobals.json   named / typed data the trees refer to, import slots, strings' addresses
#   ctree_log.txt   counts, failures
# Two passes: the first decompiles everything and pins each function's OWN prototype (so callers decompiled in the second
# pass pass exactly what the callee takes: the text export guessed, and lost `this` pointers); the second exports.
import bisect, collections, json, os, time, traceback
import idaapi, ida_auto, ida_bytes, ida_funcs, ida_hexrays as hr, ida_nalt, ida_name, ida_pro, ida_segment, ida_typeinf, idautils, idc
import ida_frame, ida_ida, ida_ua, ida_idp

t0 = time.time()


def _opts():
    parts = (idaapi.get_plugin_options("om") or r"C:\om-ida\out").split(";")
    o = {"out": parts[0]}
    for p in parts[1:]:
        k, _, v = p.partition("=")
        o[k] = v or True
    return o


O = _opts()
OUT = O["out"]
os.makedirs(OUT, exist_ok=True)
LOG = open(os.path.join(OUT, "ctree_log.txt"), "w", encoding="utf-8", newline="\n")


def log(*a):
    LOG.write("%7.1f " % (time.time() - t0) + " ".join(str(x) for x in a) + "\n")
    LOG.flush()


ida_auto.auto_wait()
if not hr.init_hexrays_plugin():
    log("no hexrays")
    ida_pro.qexit(3)

IMG_LO, IMG_HI = ida_ida.inf_get_min_ea(), ida_ida.inf_get_max_ea()
SN = ida_name.SN_NOWARN | ida_name.SN_NOCHECK | ida_name.SN_FORCE

# ---------------------------------------------------------------- knowledge (names, prototypes, types)
if O.get("types"):
    txt = open(O["types"], encoding="utf-8").read()
    n = ida_typeinf.parse_decls(None, txt, None, ida_typeinf.HTI_DCL | ida_typeinf.HTI_PAK1)
    log("types: parse errors", n)
# ---------------------------------------------------------------- code IDA made no function of
def text_seg():
    x = ida_segment.get_segm_by_name(".text")
    return x.start_ea, x.end_ea


NOTCODE = {int(l.split("\t")[0], 16) for l in open(O["notcode"]) if l[0] in "0123456789"} if O.get("notcode") else set()


def find_functions():
    """virtual methods and callbacks reached only through a pointer in data, then aligned code after a function's end: IDA leaves
    both as loose instructions (Patrician3.exe: ~600 methods).  Returns how many functions were added."""
    lo, hi = text_seg()
    n0 = ida_funcs.get_func_qty()
    for rnd in range(4):
        cand, inner = set(), set()
        for i in range(ida_segment.get_segm_qty()):
            s = ida_segment.getnseg(i)
            if s.start_ea == lo or ida_segment.get_segm_name(s) not in (".rdata", ".data"):
                continue
            ea = (s.start_ea + 3) & ~3
            while ea + 4 <= s.end_ea:
                v = ida_bytes.get_dword(ea) if ida_bytes.is_loaded(ea) else 0
                if lo <= v < hi and ida_funcs.get_func(v) is None and (v & 15 == 0 or ida_bytes.is_code(ida_bytes.get_flags(v))):
                    cand.add(v)
                ea += 4
        # code operands: push offset f / mov [x], offset f
        for f in range(ida_funcs.get_func_qty()):
            fn = ida_funcs.getn_func(f)
            for h in idautils.FuncItems(fn.start_ea):
                for x in idautils.DataRefsFrom(h):
                    if lo <= x < hi and x & 15 == 0 and ida_funcs.get_func(x) is not None and ida_funcs.get_func(x).start_ea != x:
                        inner.add(x)
                    if lo <= x < hi and x & 15 == 0 and ida_funcs.get_func(x) is None and ida_bytes.get_byte(x) not in (0x90, 0xcc):
                        cand.add(x)
                for x in idautils.CodeRefsFrom(h, False):       # `call loc_X`: code outside any function
                    if lo <= x < hi and ida_funcs.get_func(x) is None and idc.print_insn_mnem(h) == "call":
                        cand.add(x)
        # gaps after a function: aligned, not padding, not a jump table (its dwords point into .text)
        prev = lo
        for f in range(ida_funcs.get_func_qty()):
            fn = ida_funcs.getn_func(f)
            ea = (prev + 15) & ~15
            while ea < fn.start_ea:
                if ida_funcs.get_func(ea) is None and ida_bytes.get_byte(ea) not in (0x90, 0xcc) and not lo <= ida_bytes.get_dword(ea) < hi \
                        and ida_bytes.get_byte(ea - 1) in (0x90, 0xcc, 0xc3, 0x00) and not ida_bytes.is_data(ida_bytes.get_flags(ea)):
                    cand.add(ea)
                ea += 16
            prev = max(prev, fn.end_ea)
        # a pointed-to entry IDA swallowed into the function before it (nothing falls into it)
        for v in sorted(inner):
            g = ida_funcs.get_func(v)
            if g and g.start_ea < v and v & 15 == 0:
                pv = idc.prev_head(v)
                if idc.print_insn_mnem(pv) in ("retn", "ret", "jmp", "nop", "int", "align") or not ida_bytes.is_code(ida_bytes.get_flags(pv)):
                    if ida_funcs.set_func_end(g.start_ea, v):
                        cand.add(v)
        cand -= NOTCODE
        k = 0
        for v in sorted(cand):
            if ida_funcs.get_func(v) is None:
                if not ida_bytes.is_code(ida_bytes.get_flags(v)):
                    ida_bytes.del_items(v, ida_bytes.DELIT_SIMPLE, 1)
                    idc.create_insn(v)
                k += bool(ida_funcs.add_func(v))
        ida_auto.auto_wait()
        log("find_functions round", rnd, "candidates", len(cand), "added", k)
        if not k:
            break
    return ida_funcs.get_func_qty() - n0


def patch_idioms():
    """two instruction pairs IDA cannot follow.  Hand-written x87 code drops a register with `ffree st` (+ `fincstp`), which the decompiler leaves as assembly.  `fstp st` does
    the same to every value: patched in this copy of the database"""
    n = 0
    lo, hi = text_seg()
    ea = lo
    while ea < hi:
        if ida_bytes.is_code(ida_bytes.get_flags(ea)) and ida_bytes.get_byte(ea) == 0x8b and ida_bytes.get_byte(ea + 1) & 0xc7 == 4 \
                and ida_bytes.get_byte(ea + 2) & 0xc7 == 0x85 and ida_bytes.get_word(ea + 7) == 0xe0ff | (ida_bytes.get_byte(ea + 1) >> 3 & 7) << 8:
            # mov r, [x*4+T] / jmp r (Intel's compiler): written as `jmp [eax*4+T]` IDA sees the switch
            t = ida_bytes.get_bytes(ea + 3, 4)
            sib = ida_bytes.get_byte(ea + 2)
            ida_bytes.patch_bytes(ea, bytes((0xff, 0x24, sib)) + t + b"\x66\x90")
            ida_bytes.del_items(ea, ida_bytes.DELIT_SIMPLE, 9)
            idc.create_insn(ea)
            T0 = int.from_bytes(t, "little")
            if not lo <= ida_bytes.get_dword(T0) < hi and lo <= ida_bytes.get_dword(T0 + 4) < hi:      # the index starts at 1, entry 0 is empty:
                ida_bytes.patch_dword(T0, ida_bytes.get_dword(T0 + 4))                                 # any case will do, it is never taken
            low = 0
            k = low
            while lo <= ida_bytes.get_dword(T0 + 4 * k) < hi and k < 512:
                k += 1
            si = ida_nalt.switch_info_t()
            si.flags |= ida_nalt.SWI_JMP32 if hasattr(ida_nalt, "SWI_JMP32") else 0
            si.set_jtable_element_size(4)
            si.jumps, si.ncases, si.lowcase, si.startea = T0 + 4 * low, k - low, low, ea
            si.set_expr(sib >> 3 & 7, ida_ua.dt_dword)
            ida_nalt.set_switch_info(ea, si)
            idaapi.create_switch_table(ea, si)
            n += 1
            ea += 9
        elif ida_bytes.is_code(ida_bytes.get_flags(ea)) and ida_bytes.get_word(ea) == 0xc0dd:
            two = ida_bytes.get_word(ea + 2) == 0xf7d9
            ida_bytes.patch_bytes(ea, b"\xdd\xd8\x66\x90" if two else b"\xdd\xd8")
            ida_bytes.del_items(ea, ida_bytes.DELIT_SIMPLE, 4 if two else 2)
            idc.create_insn(ea)
            if two:
                idc.create_insn(ea + 2)
            n += 1
            ea += 2
        else:
            ea = ida_bytes.next_head(ea, hi)
            if ea == idaapi.BADADDR:
                break
    return n


def apply_funcs(path):
    """tools/port/spsolve.py: the entries that really are functions, the bytes they pop and the code they reach.  IDA's list becomes this one"""
    L = {}
    for l in open(path):
        p = l.rstrip("\n").split("\t")
        if p[0][:1] in "0123456789abcdef" and len(p) > 2 and p[0] != "va":
            L[int(p[0], 16)] = (int(p[1]) if p[1].isdigit() else None, [tuple(int(x, 16) for x in e.split("-")) for e in p[2].split(",") if e])
    n = collections.Counter()
    owner = {a: va for va, (_, ext) in L.items() for a, b in ext if not a <= va < b}      # pieces away from their entry
    pieces = sorted(owner)
    lo, hi = text_seg()
    for rnd in range(2):
        for ea in [e for e in idautils.Functions(lo, hi) if e not in L]:
            log("not a function: %x %s" % (ea, ida_name.get_name(ea)))
            n["deleted"] += bool(ida_funcs.del_func(ea))
        for va, (pop, ext) in L.items():         # pieces IDA gave to a function that never gets there (the end many functions share)
            f = ida_funcs.get_func(va)
            if f is not None and f.start_ea == va:
                for a, b in list(idautils.Chunks(va)):
                    if a != va and not any(c < b and a < d for c, d in ext):
                        n["pieces removed"] += bool(ida_funcs.remove_func_tail(ida_funcs.get_func(va), a))
        for va, (pop, ext) in L.items():
            for a, b in ext:                      # code IDA left as data
                ea = a
                while ea < b:
                    k = ida_ua.decode_insn(ida_ua.insn_t(), ea)      # (an item that starts inside this instruction hides it: a number in data read as an address)
                    if not ida_bytes.is_code(ida_bytes.get_flags(ea)) or ida_bytes.get_item_head(ea) != ea or k > 0 and ida_bytes.get_item_size(ea) != k:
                        for x in range(ea + 1, ea + max(k, 1)):       # a name inside an instruction (a library signature that fits by chance) keeps it from being made
                            if ida_name.get_name(x):
                                ida_name.set_name(x, "", SN)
                        for x in range(ea, ea + max(k, 1)):       # (one by one: a range that starts at an unexplored byte is left as it is)
                            if not ida_bytes.is_unknown(ida_bytes.get_flags(x)):
                                ida_bytes.del_items(ida_bytes.get_item_head(x), ida_bytes.DELIT_SIMPLE, 1)
                        k = idc.create_insn(ea)
                        n["instructions"] += k > 0
                        ea += max(k, 1)
                    else:
                        ea = ida_bytes.get_item_end(ea)
            end = max([b for a, b in ext if a <= va < b] or [idaapi.BADADDR])
            f = ida_funcs.get_func(va)
            if f is not None and f.start_ea != va:      # swallowed by the function before it
                n["cut"] += 1
                if any(a == va for a, b in idautils.Chunks(f.start_ea)):
                    ida_funcs.remove_func_tail(f, va)
                else:
                    ida_funcs.set_func_end(f.start_ea, va)
                f = ida_funcs.get_func(va)
            if f is None:
                ok = ida_funcs.add_func(va) or ida_funcs.add_func(va, end)
                n["added" if ok else "not added"] += 1
                if not ok:
                    log("no function made at %x" % va)
                    continue
        ida_auto.auto_wait()
        for va, (pop, ext) in L.items():         # a handler in the middle of a function: IDA gives it the rest of that function
            f = ida_funcs.get_func(va)
            b = max([b for a, b in ext if a <= va < b] or [0])
            if f is not None and f.start_ea == va and b and f.end_ea > b and any(owner[a] != va for a in pieces[bisect.bisect_left(pieces, b):bisect.bisect_left(pieces, f.end_ea)]):
                n["trimmed"] += bool(ida_funcs.set_func_end(va, b))
        for va, (pop, ext) in L.items():
            f = ida_funcs.get_func(va)
            if f is None or f.start_ea != va:
                continue
            for a, b in ext:
                if a <= va < b:
                    if f.end_ea < b:
                        for c, d in list(idautils.Chunks(va)):      # its own later part, held as a piece of its own (0x654d8d)
                            if c != va and f.end_ea <= c < b:
                                ida_funcs.remove_func_tail(ida_funcs.get_func(va), c)
                        f = ida_funcs.get_func(va)
                        nx = ida_funcs.get_next_func(va)
                        n["extended"] += bool(ida_funcs.set_func_end(va, min(b, nx.start_ea) if nx else b))
                elif not any(c <= a < d for c, d in idautils.Chunks(va)):
                    n["tails"] += bool(ida_funcs.append_func_tail(ida_funcs.get_func(va), a, b))
            f = ida_funcs.get_func(va)
            if pop is not None and f.argsize != pop:
                log("pops: %x %d (IDA had %d)" % (va, pop, f.argsize))
                f.argsize = pop
                f.flags |= ida_funcs.FUNC_PURGED_OK
                ida_funcs.update_func(f)
                n["popped bytes"] += 1
        ida_auto.auto_wait()
    return dict(n)


def dump(tag):
    """--opt look=VA-VA: the database's items there"""
    a, b = (int(x, 16) for x in O["look"].split("-"))
    while a < b:
        fl, n, f = ida_bytes.get_flags(a), ida_bytes.get_item_size(a), ida_funcs.get_func(a)
        log("look", tag, "%x+%d %s %s in %s" % (a, n, "code" if ida_bytes.is_code(fl) else "data" if ida_bytes.is_data(fl) else "tail" if ida_bytes.is_tail(fl) else "?", idc.generate_disasm_line(a, 0), f and "%x" % f.start_ea))
        a += max(n, 1)


if O.get("look"):
    dump("before")
if O.get("funcs"):
    log("idioms patched:", patch_idioms())
    log("functions:", apply_funcs(O["funcs"]))
else:
    log("functions added", find_functions())


if O.get("look"):
    dump("after")


def float_formats():
    """the CRT's table of float formatters (__cfltcvt_init fills it): untyped, printf calls them without their arguments"""
    T = ["void (__cdecl *)(double *, char *, int, int, int)", "void (__cdecl *)(char *)", "void (__cdecl *)(int, char *, char *)", "void (__cdecl *)(char *)",
         "int (__cdecl *)(double *)", "void (__cdecl *)(double *, char *, int, int, int)"]
    done = []
    for ea in idautils.Functions():
        if "cfltcvt_init" not in ida_name.get_name(ea):
            continue
        slots = {idc.get_operand_value(h, 0) for h in idautils.FuncItems(ea)
                 if idc.print_insn_mnem(h) == "mov" and idc.get_operand_type(h, 0) == idc.o_mem}
        if slots and len(slots) >= 5 and max(slots) - min(slots) == 20:
            for i, t in enumerate(T):
                done.append("%x:%s" % (min(slots) + 4 * i, bool(idc.SetType(min(slots) + 4 * i, t.replace("*)(", "*f)(", 1) + ";"))))
    log("float formatters:", " ".join(done) or "no table")


def lost_switches():
    """`jmp [reg*4+T]` IDA made no switch of (the index comes out of a byte table in writable data, 0x4d685e): the cases are the entries of T
    that lead into the function"""
    n, regs = [], {"eax": 0, "ecx": 1, "edx": 2, "ebx": 3, "ebp": 5, "esi": 6, "edi": 7}
    for ea in list(idautils.Functions(*text_seg())):
        f = ida_funcs.get_func(ea)
        for h in list(idautils.FuncItems(ea)):
            if ida_bytes.get_word(h) != 0x24ff or idc.print_insn_mnem(h) != "jmp":
                continue
            old = ida_nalt.get_switch_info(h)
            if old is not None:
                # a byte table in data maps the value to a case: IDA takes it for the switch's own and the cases come out wrong (0x4d685e)
                vt = getattr(old, "values", idaapi.BADADDR) if old.is_indirect() else idaapi.BADADDR
                g = ida_segment.getseg(vt) if vt != idaapi.BADADDR else None
                if g is None or not g.perm & ida_segment.SEGPERM_WRITE:
                    continue
                ida_nalt.del_switch_info(h)
            sib = ida_bytes.get_byte(h + 2)
            r = next((k for k, v in regs.items() if v == (sib >> 3 & 7)), None)
            if sib & 0xc7 != 0x85 or r is None:
                continue
            T, k = ida_bytes.get_dword(h + 3), 0
            low = 0 if ida_funcs.func_contains(f, ida_bytes.get_dword(T)) else 1        # the index starts at 1: the first entry is another object's
            T += 4 * low
            while k < 256 and ida_bytes.is_loaded(T + 4 * k):
                v = ida_bytes.get_dword(T + 4 * k)
                if not ida_funcs.func_contains(f, v) or T <= v < T + 4 * k + 4 or k and list(idautils.DataRefsTo(T + 4 * k)):
                    break
                k += 1
            if k < 2:
                n.append("%x:none" % h)
                continue
            for x in range(k):
                ida_bytes.del_items(T + 4 * x, ida_bytes.DELIT_SIMPLE, 4)
                ida_bytes.create_dword(T + 4 * x, 4)
            si = ida_nalt.switch_info_t()
            si.flags |= ida_nalt.SWI_JMP32 if hasattr(ida_nalt, "SWI_JMP32") else 0
            si.set_jtable_element_size(4)
            si.jumps, si.ncases, si.lowcase, si.startea = T, k, low, h
            si.set_expr(regs[r], ida_ua.dt_dword)
            ida_nalt.set_switch_info(h, si)
            idaapi.create_switch_table(h, si)
            n.append("%x:%d" % (h, k))
    ida_auto.auto_wait()
    log("switches IDA missed:", len(n), " ".join(n[:60]))


MOVED = {}      # instruction boundaries flags_first shifted: old address → new (apply_spd)
PLAIN = ("mov", "movsx", "movzx", "lea", "add", "sub", "xor", "and", "or", "inc", "dec", "cmp", "test", "shl", "shr", "sar", "neg", "push", "pop")


def compare_last(L, i):
    """`fcomp a; mov ..; sub ..; fnstsw ax` → `mov ..; sub ..; fcomp a; fnstsw ax`: whole-number instructions leave the FPU's flags alone.
    Only where none of them changes a register or the place the compare names."""
    k = i - 1
    while k > max(i - 14, 0) and idc.print_insn_mnem(L[k]) in PLAIN:
        k -= 1
    c, mid, h = L[k], L[k + 1:i], L[i]
    if not mid or not idc.print_insn_mnem(c).startswith(("fcom", "fucom")):
        return False
    at = next((n for n in (0, 1) if idc.get_operand_type(c, n) in (idc.o_mem, idc.o_displ, idc.o_phrase)), None)      # (operand 0 may be the hidden st)
    arg = idc.print_operand(c, at) if at is not None else "-"
    regs = set()
    for x in mid:
        m, o = idc.print_insn_mnem(x), idc.print_operand(x, 0)
        if m in ("push", "pop"):
            regs.add("sp")
        if m not in ("push", "cmp", "test"):
            if idc.get_operand_type(x, 0) == idc.o_reg:
                regs.add(o[-2:] if o[-1] not in "lh" else o[0] + "x")
            elif o.split("[")[-1] == arg.split("[")[-1]:
                return False
    if at is not None and idc.get_operand_type(c, at) != idc.o_mem and any(r in arg for r in regs):
        return False
    if any(a + ida_bytes.get_item_size(a) != b for a, b in zip([c] + mid, mid + [h])) or any(list(idautils.CodeRefsTo(x, False)) for x in mid + [h]):
        return False
    n = ida_bytes.get_item_size(c)
    new = b"".join(ida_bytes.get_bytes(x, ida_bytes.get_item_size(x)) for x in mid + [c])
    for x in mid + [h]:
        MOVED[x] = x - n
    ida_bytes.del_items(c, ida_bytes.DELIT_SIMPLE, len(new))
    ida_bytes.patch_bytes(c, new)
    x = c
    while x < c + len(new):
        x += max(idc.create_insn(x), 1)
    return True


def flags_first():
    """`fcomp a; fld b; mov [c], eax; fnstsw ax` → `mov [c], eax; fcomp a; fnstsw ax; fld b`, in the database only: a load between the
    compare and `fnstsw` leaves the flags alone, the decompiler takes them for lost (0x446f20, 0x52a9e0).  Only for loads and moves to a
    place in the frame that the others do not name, in straight code."""
    n, left = 0, []
    for ea in list(idautils.Functions()):
        L = list(idautils.FuncItems(ea))
        for i, h in enumerate(L):
            if idc.print_insn_mnem(h) != "fnstsw" or idc.print_operand(h, 0) != "ax":
                continue
            k = i - 1
            while k > max(i - 6, 0) and idc.print_insn_mnem(L[k]) in ("fld", "fild", "mov"):
                k -= 1
            if k == i - 1 and idc.print_insn_mnem(L[k]) not in PLAIN:
                continue
            if compare_last(L, i):
                n += 1
                continue
            c = L[k]
            if not idc.print_insn_mnem(c).startswith(("fcom", "fucom")):
                left.append("%x" % h)
                continue
            mid = L[k + 1:i]
            movs = [x for x in mid if idc.print_insn_mnem(x) == "mov"]
            lds = [x for x in mid if x not in movs]
            named = [idc.print_operand(x, 0) for x in [c] + lds]
            ok = all(idc.get_operand_type(x, 0) in (idc.o_displ, idc.o_mem) and idc.get_operand_type(x, 1) == idc.o_reg and "[esp" in idc.print_operand(x, 0)
                     and idc.print_operand(x, 0) not in named for x in movs)
            ok = ok and all(a + ida_bytes.get_item_size(a) == b for a, b in zip([c] + mid, mid + [h])) and not any(list(idautils.CodeRefsTo(x, False)) for x in mid + [h])
            if not ok:
                left.append("%x" % h)
                continue
            new = b"".join(ida_bytes.get_bytes(x, ida_bytes.get_item_size(x)) for x in movs + [c, h] + lds)
            start = c
            ida_bytes.del_items(start, ida_bytes.DELIT_SIMPLE, len(new))
            ida_bytes.patch_bytes(start, new)
            x = start
            while x < start + len(new):
                x += max(idc.create_insn(x), 1)
            n += 1
    ida_auto.auto_wait()
    log("compare flags read behind a load: reordered", n, "left", len(left), " ".join(left[:40]))


def status_words():
    """`fnstsw ax; and eax, 4100h; jnz` → `fnstsw ax; test ah, 41h; jnz`, in the database only.  The decompiler knows the second form; of
    the first it keeps a test of a variable nobody set, and drops the compare.  Same flags; nobody reads what the `and` leaves in eax."""
    n, left = 0, []
    for ea in list(idautils.Functions()):
        L = [h for h in idautils.FuncItems(ea)]
        for i, h in enumerate(L):
            if idc.print_insn_mnem(h) != "fnstsw" or idc.print_operand(h, 0) != "ax":
                continue
            for k in range(i + 1, min(i + 8, len(L) - 1)):
                a, m = L[k], idc.print_insn_mnem(L[k])
                if m in ("test", "sahf") or m.startswith("j") or m in ("call", "retn"):
                    break
                if m == "and" and idc.print_operand(a, 0) == "eax":
                    v = idc.get_operand_value(a, 1) & 0xffffffff
                    j = k + 1                    # moves in front of the jump leave the CPU's flags alone
                    while j < len(L) - 1 and idc.print_insn_mnem(L[j]) in ("mov", "lea"):
                        j += 1
                    if ida_bytes.get_byte(a) == 0x25 and not v & ~0x4500 and v and idc.print_insn_mnem(L[j]) in ("jz", "jnz"):
                        ida_bytes.del_items(a, ida_bytes.DELIT_SIMPLE, 5)
                        ida_bytes.patch_bytes(a, bytes((0xf6, 0xc4, v >> 8, 0x66, 0x90)))      # test ah, v >> 8; a two-byte nop
                        idc.create_insn(a)
                        idc.create_insn(a + 3)
                        n += 1
                    else:
                        left.append("%x" % a)
                    break
    ida_auto.auto_wait()
    log("status words: rewritten", n, "left", len(left), " ".join(left[:40]))


float_formats()
lost_switches()
flags_first()
status_words()


PINNED, THIS = set(), {}
if O.get("kb"):
    kb = json.load(open(O["kb"], encoding="utf-8"))
    nn = np = nf = 0
    for va, nm in kb.get("names", {}).items():
        nn += bool(ida_name.set_name(int(va, 16), nm, SN))
    for k in ("gtypes", "protos"):
        for va, ty in kb.get(k, {}).items():
            if idc.SetType(int(va, 16), ty):
                np += 1
                PINNED.add(int(va, 16))
            else:
                nf += 1
                log("kb type fail", va, ty)
    THIS.update({int(k, 16): v for k, v in kb.get("this", {}).items()})
    log("kb names", nn, "types", np, "failed", nf)
    ida_auto.auto_wait()


def apply_icalls(path):
    """tools/port/icalls.py merge: call site → bytes the real callee pops (seen at run time).  IDA only guesses it."""
    n = fixed = 0
    touched = set()
    for l in open(path):
        p = l.split("\t")
        if len(p) < 2 or not p[1].isdigit():
            continue
        site, pop = int(p[0], 16), int(p[1])
        f = ida_funcs.get_func(site)
        if f is None:
            continue
        n += 1
        nxt = ida_bytes.get_item_end(site)
        if ida_frame.get_sp_delta(f, nxt) != pop:
            fixed += bool(ida_frame.add_user_stkpnt(nxt, pop))
            touched.add(f.start_ea)
            log("icall %x pops %d (IDA had %d) in %x" % (site, pop, ida_frame.get_sp_delta(f, nxt), f.start_ea))
    ida_auto.auto_wait()
    log("icalls: sites", n, "corrected", fixed, "in functions", len(touched))


if O.get("icalls"):
    apply_icalls(O["icalls"])


def apply_spd(path):
    """tools/port/spsolve.py: the stack depth of whole functions.  IDA's points (its own guesses among them) go, these come"""
    n = c = bad = 0
    for l in open(path):
        p = l.rstrip("\n").split("\t")
        f = ida_funcs.get_func(int(p[0], 16))
        if f is None or f.start_ea != int(p[0], 16):
            continue
        want = sorted((MOVED.get(int(x.split(":")[0], 16), int(x.split(":")[0], 16)), int(x.split(":")[1])) for x in p[1].split(" "))
        heads = sorted(idautils.FuncItems(f.start_ea))
        W, k, cur = {}, 0, 0
        for h in heads:
            while k < len(want) and want[k][0] <= h:
                cur = want[k][1]
                k += 1
            W[h] = cur
        n += 1
        if all(ida_frame.get_spd(f, h) == W[h] for h in heads):
            continue
        c += 1
        # points may lie anywhere: item ends too
        for h in heads:
            for e in (h, ida_bytes.get_item_end(h)):
                if ida_frame.get_sp_delta(f, e):
                    ida_frame.del_stkpnt(f, e)
        for e in MOVED:
            if ida_funcs.func_contains(f, e) and ida_frame.get_sp_delta(f, e):
                ida_frame.del_stkpnt(f, e)
        last = 0
        for h in heads:
            if W[h] != last:
                ida_frame.add_user_stkpnt(h, W[h] - last)
                last = W[h]
        w = [h for h in heads if ida_frame.get_spd(f, h) != W[h]]
        if w:
            bad += 1
            log("spd %x: %d instructions still differ, first %x: %d, should be %d" % (f.start_ea, len(w), w[0], ida_frame.get_spd(f, w[0]), W[w[0]]))
    ida_auto.auto_wait()
    log("stack depths: functions", n, "corrected", c, "still different", bad)


if O.get("spd"):
    apply_spd(O["spd"])


def uneven():
    """`retn`s where IDA's stack depth is not 0: what is still misjudged"""
    n = 0
    for ea in idautils.Functions():
        f = ida_funcs.get_func(ea)
        for h in idautils.FuncItems(ea):
            if idc.print_insn_mnem(h) in ("retn", "ret") and ida_frame.get_spd(f, h) != 0:
                n += 1
                log("uneven %x at %x: %d" % (ea, h, ida_frame.get_spd(f, h)))
                break
    log("uneven functions", n)


uneven()

# ---------------------------------------------------------------- the type table
TYPES, TKEY = [], {}


def tkey(t):
    s = t.dstr()
    return (s, t.get_size(), t.get_realtype())


def ty(t, depth=0):
    """a tinfo_t → its index in TYPES"""
    if t is None or t.empty():
        return -1
    k = tkey(t)
    if k in TKEY:
        return TKEY[k]
    i = len(TYPES)
    TKEY[k] = i
    d = {"s": k[0]}
    TYPES.append(d)
    sz = t.get_size()
    d["sz"] = sz if sz != ida_typeinf.BADSIZE else -1
    if t.is_ptr():
        d["k"] = "ptr"
        d["to"] = ty(t.get_pointed_object(), depth + 1)
    elif t.is_array():
        d["k"] = "arr"
        d["n"] = t.get_array_nelems()
        d["of"] = ty(t.get_array_element(), depth + 1)
    elif t.is_func():
        d["k"] = "func"
        ftd = ida_typeinf.func_type_data_t()
        if t.get_func_details(ftd):
            d["cc"] = ftd.get_cc() & 0xff if hasattr(ftd, "get_cc") else ftd.cc & 0xff
            d["ret"] = ty(ftd.rettype, depth + 1)
            d["args"] = [{"t": ty(a.type, depth + 1), "n": a.name, "loc": argloc(a.argloc)} for a in ftd]
            d["retloc"] = argloc(ftd.retloc)
    elif t.is_struct() or t.is_union():
        d["k"] = "union" if t.is_union() else "struct"
        d["name"] = (t.get_final_type_name() if hasattr(t, "get_final_type_name") else None) or t.get_type_name() or ""
        udt = ida_typeinf.udt_type_data_t()
        d["m"] = []
        if t.get_udt_details(udt):
            for m in udt:
                d["m"].append({"n": m.name, "o": m.offset // 8, "sz": m.size // 8, "t": ty(m.type, depth + 1),
                               "bo": m.offset % 8, "bs": m.size if m.is_bitfield() else 0, "vft": int(m.is_vftable())})
    elif t.is_enum():
        d["k"] = "enum"
        d["name"] = t.get_type_name() or ""
        ed = ida_typeinf.enum_type_data_t()
        if t.get_enum_details(ed):
            d["e"] = [[m.name, m.value] for m in ed][:400]
    elif t.is_void():
        d["k"] = "void"
    elif t.is_floating():
        d["k"] = "flt"
    elif t.is_bool():
        d["k"] = "bool"
    elif t.is_unknown():
        d["k"] = "unk"
    else:
        d["k"] = "int"
        d["u"] = int(t.is_unsigned())
        d["ch"] = int(t.is_char())
    return i


def argloc(l):
    if l.is_reg1():
        return ["r", l.reg1(), l.regoff()]
    if l.is_reg2():
        return ["r2", l.reg1(), l.reg2()]
    if l.is_stkoff():
        return ["s", l.stkoff()]
    if l.is_scattered():
        return ["x"] + [[argloc(p), p.off, p.size] for p in l.scattered()]
    return ["?", l.atype()]


# ---------------------------------------------------------------- the trees
OPN = {getattr(hr, k): k[4:] for k in dir(hr) if k.startswith(("cot_", "cit_")) and k not in ("cot_last", "cit_end")}
GLOBALS = {}


def note_global(ea):
    if ea in GLOBALS or ida_funcs.get_func(ea) and ida_funcs.get_func(ea).start_ea == ea:
        return
    s = ida_segment.getseg(ea)
    tif = ida_typeinf.tinfo_t()
    has = ida_nalt.get_tinfo(tif, ea) or ida_typeinf.guess_tinfo(tif, ea) > 0
    st = ida_nalt.get_str_type(ea) if ida_bytes.is_strlit(ida_bytes.get_flags(ea)) else None
    GLOBALS[ea] = {"n": ida_name.get_name(ea) or "", "t": ty(tif) if has else -1, "seg": ida_segment.get_segm_name(s) if s else "",
                   "x": int(bool(s) and s.type == ida_segment.SEG_XTRN), "str": st, "head": ida_bytes.get_item_head(ea),
                   "code": int(bool(ida_bytes.is_code(ida_bytes.get_flags(ea))))}


def fexact(v):
    try:
        return float(v.float if hasattr(v, "float") else v._get_float()).hex()
    except Exception:
        return None


def ex(e):
    op = e.op
    n = OPN.get(op, "op%d" % op)
    r = [n, e.ea if e.ea != idaapi.BADADDR else 0, ty(e.type)]
    if op == hr.cot_num:
        r.append(e.n._value)
    elif op == hr.cot_fnum:
        r += [e.fpc.nbytes, "%s" % e.fpc._print(), fexact(e.fpc.fnum)]
    elif op == hr.cot_str:
        r.append(e.string)
    elif op == hr.cot_obj:
        r.append(e.obj_ea)
        note_global(e.obj_ea)
    elif op == hr.cot_var:
        r.append(e.v.idx)
    elif op == hr.cot_helper:
        r.append(e.helper)
    elif op == hr.cot_call:
        r += [ex(e.x), [ex(a) for a in e.a], [int(a.is_vararg) for a in e.a], ty(e.a.functype), e.a.flags]
    elif op == hr.cot_memref:
        r += [ex(e.x), e.m]
    elif op == hr.cot_memptr:
        r += [ex(e.x), e.m, e.ptrsize]
    elif op == hr.cot_ptr:
        r += [ex(e.x), e.ptrsize]
    elif op == hr.cot_insn:
        r.append(st(e.insn))
    elif op == hr.cot_type:
        pass
    elif op == hr.cot_empty:
        pass
    elif op == hr.cot_tern:
        r += [ex(e.x), ex(e.y), ex(e.z)]
    elif hr.is_binary(op):
        r += [ex(e.x), ex(e.y)]
    elif hr.is_unary(op) or op in (hr.cot_cast, hr.cot_ref, hr.cot_sizeof):
        r.append(ex(e.x))
    else:
        r.append("?")
    return r


def st(s):
    op = s.op
    n = OPN.get(op, "op%d" % op)
    r = [n, s.ea if s.ea != idaapi.BADADDR else 0, s.label_num]
    if op == hr.cit_block:
        r.append([st(x) for x in s.cblock])
    elif op == hr.cit_expr:
        r.append(ex(s.cexpr))
    elif op == hr.cit_if:
        r += [ex(s.cif.expr), st(s.cif.ithen), st(s.cif.ielse) if s.cif.ielse else None]
    elif op == hr.cit_for:
        r += [ex(s.cfor.init), ex(s.cfor.expr), ex(s.cfor.step), st(s.cfor.body)]
    elif op == hr.cit_while:
        r += [ex(s.cwhile.expr), st(s.cwhile.body)]
    elif op == hr.cit_do:
        r += [st(s.cdo.body), ex(s.cdo.expr)]
    elif op == hr.cit_switch:
        r += [ex(s.cswitch.expr), [[[int(v) for v in c.values], st(c)] for c in s.cswitch.cases]]
    elif op == hr.cit_return:
        r.append(ex(s.creturn.expr))
    elif op == hr.cit_goto:
        r.append(s.cgoto.label_num)
    elif op == hr.cit_asm:
        r.append([[ea, idc.generate_disasm_line(ea, 0)] for ea in s.casm])
    elif n in ("try", "throw"):
        r.append("eh")
    return r


def lvar(v, i):
    d = {"n": v.name, "t": ty(v.type()), "w": v.width}
    if v.is_arg_var:
        d["arg"] = 1
    if v.is_stk_var():
        d["stk"] = v.get_stkoff()
    elif v.is_reg_var():
        d["reg"] = v.get_reg1()
        if v.is_reg2():
            d["reg2"] = v.get_reg2()
    else:
        d["loc"] = argloc(v.location)
    if v.is_result_var:
        d["ret"] = 1
    if v.is_byref_var() if callable(getattr(v, "is_byref_var", None)) else getattr(v, "is_byref_var", False):
        d["byref"] = 1
    if getattr(v, "is_floating_var", False) and v.is_floating_var:
        d["f"] = 1
    if v.cmt:
        d["c"] = v.cmt
    return d


def one(ea):
    hf = hr.hexrays_failure_t()
    try:
        cf = hr.decompile(ea, hf, hr.DECOMP_NO_WAIT)
    except hr.DecompilationFailure as e:
        return None, str(e)
    if not cf:
        return None, "%s @%x" % (hf.desc(), hf.errea)
    return cf, None


FUNCS = [ea for ea in idautils.Functions()]
THUNK = ida_funcs.FUNC_THUNK
LIB = ida_funcs.FUNC_LIB


def order():
    """callees first (iterative depth-first postorder over call references)"""
    seen, out = set(), []
    for root in FUNCS:
        if root in seen:
            continue
        stack = [(root, None)]
        seen.add(root)
        while stack:
            f, it = stack.pop()
            if it is None:
                it = iter({ida_funcs.get_func(x).start_ea for i in idautils.FuncItems(f) for x in idautils.CodeRefsFrom(i, 0)
                           if ida_funcs.get_func(x)})
            for c in it:
                if c not in seen:
                    seen.add(c)
                    stack.append((f, it))
                    stack.append((c, None))
                    break
            else:
                out.append(f)
    return out


R_CX, R_DX = 1, 2


def clean_proto(ea, f, tif):
    """retail is plain MSVC6: arguments live on the stack, in ecx (this) or ecx + edx (fastcall).  A Hex-Rays "register argument"
    in ebx / esi / edi / ebp is the read of a register nobody passed: dropped here (the tree then has an undefined local).
    Callee-popped bytes the arguments do not cover become dummy arguments, so the C function pops what `retn N` pops."""
    ftd = ida_typeinf.func_type_data_t()
    if not tif.get_func_details(ftd):
        return tif, None
    cc = ftd.get_cc() & 0xf0
    keep, drop, ecx, edx, stk = [], [], False, False, 0
    for a in ftd:
        l = a.argloc
        if l.is_stkoff():
            if (l.stkoff() >= f.argsize and f.argsize and cc in (ida_typeinf.CM_CC_STDCALL, ida_typeinf.CM_CC_THISCALL, ida_typeinf.CM_CC_FASTCALL)):
                drop.append("%s beyond the popped bytes" % a.name)       # `retn N` pops all there are
                continue
            keep.append(a)
            stk = max(stk, l.stkoff() + ((a.type.get_size() + 3) & ~3))
        elif l.is_reg1() and l.reg1() == R_CX:
            ecx = True
            keep.insert(0, a)
        elif l.is_reg1() and l.reg1() == R_DX:
            edx = True
            keep.insert(1 if ecx else 0, a)
        elif l.is_reg1() or l.is_reg2() or l.is_scattered():
            drop.append("%s@%d" % (a.name, l.reg1() if l.is_reg1() else -1))
        else:
            keep.append(a)
    pop = f.argsize
    special = cc in (0xd0, 0xe0, 0xf0)
    if edx and not ecx:
        keep = [a for a in keep if not (a.argloc.is_reg1() and a.argloc.reg1() == R_DX)]
        drop.append("edx")
        edx = False
    missing = pop - stk if pop > stk and cc != ida_typeinf.CM_CC_CDECL else 0
    if not special and not drop and not missing:
        return tif, None
    if f.flags & LIB or any(a.argloc.is_reg1() and a.argloc.reg1() > 7 or a.argloc.is_reg2() or a.argloc.is_scattered() for a in ftd):
        return tif, None     # the CRT's assembly helpers do take registers (__ftol: st0)
    n = ida_typeinf.func_type_data_t()
    n.rettype = ftd.rettype
    for a in keep:
        b = ida_typeinf.funcarg_t()
        b.type, b.name = a.type, a.name
        n.push_back(b)
    for i in range(missing // 4):
        b = ida_typeinf.funcarg_t()
        b.type, b.name = ida_typeinf.tinfo_t(ida_typeinf.BT_INT), "unused%d" % i
        n.push_back(b)
    if ecx and edx:
        ncc = ida_typeinf.CM_CC_FASTCALL
    elif ecx:
        ncc = ida_typeinf.CM_CC_THISCALL
    else:
        ncc = ida_typeinf.CM_CC_STDCALL if pop else ida_typeinf.CM_CC_CDECL
    if hasattr(n, "set_cc"):
        n.set_cc(ncc)
    else:
        n.cc = ncc
    t2 = ida_typeinf.tinfo_t()
    if not t2.create_func(n):
        return tif, "create_func failed"
    return t2, "dropped %s missing %d cc %x -> %x: %s" % (drop, missing, cc, ncc, t2.dstr())


def with_this(tif, sname):
    """the same prototype with `this` a pointer to the knowledge base's struct"""
    ftd = ida_typeinf.func_type_data_t()
    if not tif.get_func_details(ftd) or (ftd.get_cc() & 0xf0) != ida_typeinf.CM_CC_THISCALL or not ftd.size():
        return None
    st_t = ida_typeinf.tinfo_t()
    if not st_t.get_named_type(None, sname):
        return None
    pt = ida_typeinf.tinfo_t()
    pt.create_ptr(st_t)
    if ftd[0].type.dstr() == pt.dstr():
        return None
    ftd[0].type = pt
    ftd[0].name = "this"
    t2 = ida_typeinf.tinfo_t()
    return t2 if t2.create_func(ftd) else None


def with_result(tif, used):
    """a function whose callers read more of eax than its type returns (tools/port/retuse.py; 1 = al, 2 = ah, 4 = the upper half): a
    constructor that returns `this` and is void here, a word whose callers pass on all 32 bits (0x568a70)"""
    ftd = ida_typeinf.func_type_data_t()
    if not tif.get_func_details(ftd):
        return None
    r = ftd.rettype
    if not (r.is_void() or r.is_integral() and (r.get_size() == 1 and used & 6 or r.get_size() == 2 and used & 4)):
        return None
    ftd.rettype = ida_typeinf.tinfo_t(ida_typeinf.BT_INT)
    ftd.retloc = ida_typeinf.argloc_t()
    ftd.retloc.set_reg1(0)
    t2 = ida_typeinf.tinfo_t()
    return t2 if t2.create_func(ftd) else None


def with_spoils(tif, keep):
    """ecx / edx survive this function and its callers count on it (retuse.py, keeps.tsv): say so in its prototype"""
    ftd = ida_typeinf.func_type_data_t()
    if not tif.get_func_details(ftd):
        return None
    ftd.spoiled.clear()
    for i, n in enumerate(("eax", "ecx", "edx")):
        if n not in keep:
            r = ida_idp.reg_info_t()
            r.reg, r.size = i, 4
            ftd.spoiled.push_back(r)
    ftd.flags |= ida_typeinf.FTI_SPOILED
    t2 = ida_typeinf.tinfo_t()
    return t2 if t2.create_func(ftd) else None


KEEPS = {}
if O.get("keeps"):
    for l in open(O["keeps"]):
        c = l.split("\t")
        if c[0] != "va":
            KEEPS[int(c[0], 16)] = set(c[1].split(","))
    for ea in KEEPS:                    # the ones with a prototype of their own; the others get it with theirs, in pin_pass
        tif = ida_typeinf.tinfo_t()
        if ea in PINNED and ida_nalt.get_tinfo(tif, ea):
            t2 = with_spoils(tif, KEEPS[ea])
            log("keeps %x %s" % (ea, t2 and ida_typeinf.apply_tinfo(ea, t2, ida_typeinf.TINFO_DEFINITE) and t2.dstr()))

TAKES = {}
if O.get("takes"):
    for l in open(O["takes"]):
        c = l.split("\t")
        if c[0] != "va":
            TAKES[int(c[0], 16)] = int(c[1])


def without_edx(tif):
    """__fastcall for a function that gets nothing in edx: a caller that keeps something there made the decompiler think so"""
    ftd = ida_typeinf.func_type_data_t()
    if not tif.get_func_details(ftd) or ftd.get_cc() & 0xf0 != ida_typeinf.CM_CC_FASTCALL or len(ftd) < 2 or ftd[1].argloc.is_stkoff():
        return None
    n = ida_typeinf.func_type_data_t()
    n.rettype = ftd.rettype
    for i, a in enumerate(ftd):
        if i != 1:
            b = ida_typeinf.funcarg_t()
            b.type, b.name = a.type, a.name
            n.push_back(b)
    n.set_cc(ida_typeinf.CM_CC_THISCALL)
    t2 = ida_typeinf.tinfo_t()
    return t2 if t2.create_func(n) else None


NOEDX = {int(l, 16) for l in list(open(O["noedx"]))[1:]} if O.get("noedx") else set()      # retuse.py: reads nothing of edx before it writes to it


def with_ecx(tif, f):
    """the machine code uses ecx as it was at the entry (retuse.py, takes.tsv: a tail jump into a method), the tree has no `this`"""
    ftd = ida_typeinf.func_type_data_t()
    if not tif.get_func_details(ftd) or any(a.argloc.is_reg1() and a.argloc.reg1() == R_CX for a in ftd) or not all(a.argloc.is_stkoff() for a in ftd):
        return None
    n = ida_typeinf.func_type_data_t()
    n.rettype = ftd.rettype
    b = ida_typeinf.funcarg_t()
    b.type, b.name = ida_typeinf.tinfo_t(), "this"
    b.type.create_ptr(ida_typeinf.tinfo_t(ida_typeinf.BT_VOID))
    n.push_back(b)
    for a in ftd:
        b = ida_typeinf.funcarg_t()
        b.type, b.name = a.type, a.name
        n.push_back(b)
    if hasattr(n, "set_cc"):
        n.set_cc(ida_typeinf.CM_CC_THISCALL)
    else:
        n.cc = ida_typeinf.CM_CC_THISCALL
    t2 = ida_typeinf.tinfo_t()
    return t2 if t2.create_func(n) else None


RESULT = {}
if O.get("retuse"):
    for l in open(O["retuse"]):
        c = l.split("\t")
        if c[0] != "va" and int(c[1]):
            RESULT[int(c[0], 16)] = int(c[1])


def forget_guesses():
    """prototypes an earlier export guessed and saved with the database (a caller of 5020ba0 made it variadic, and then no caller could be
    decompiled): only the library's, the knowledge base's and what a mangled name says stay"""
    n = 0
    for ea in idautils.Functions():
        f = ida_funcs.get_func(ea)
        t = ida_typeinf.tinfo_t()
        if ea in PINNED or f.flags & LIB or not ida_name.get_name(ea).startswith(("sub_", "unknown")) or not ida_nalt.get_tinfo(t, ea):
            continue
        ida_nalt.del_tinfo(ea)
        n += 1
    return n


def pin_pass(tag):
    n = changed = failed = 0
    for ea in order():
        f = ida_funcs.get_func(ea)
        if f is None or f.flags & THUNK:
            continue
        cf, err = one(ea)
        if cf is None:
            failed += 1
            continue
        tif = ida_typeinf.tinfo_t()
        cf.get_func_type(tif)
        tif, why = clean_proto(ea, f, tif)
        if why and tag == "pin0":
            log("proto %x %s" % (ea, why))
        old = ida_typeinf.tinfo_t()
        had = ida_nalt.get_tinfo(old, ea)
        if ea in PINNED:
            continue
        if ea in TAKES and not f.flags & LIB:
            t3 = with_ecx(tif, f)
            if t3 is not None:
                if tag == "pin0":
                    log("takes ecx %x %s" % (ea, t3.dstr()))
                tif, why = t3, why or "ecx"
        if ea in THIS:
            t3 = with_this(tif, THIS[ea])
            if t3 is not None:
                tif, why = t3, why or "this"
        if ea in RESULT and not f.flags & LIB:
            t3 = with_result(tif, RESULT[ea])
            if t3 is not None:
                log("result %x %s" % (ea, t3.dstr()))
                tif, why = t3, why or "result"
        if ea in NOEDX:                  # `mov dx, ..` keeps the upper half: the decompiler takes that for an argument (0x550550)
            t3 = without_edx(tif)
            if t3 is not None:
                log("no edx %x %s" % (ea, t3.dstr()))
                tif, why = t3, why or "no edx"
        if ea in KEEPS:
            t3 = with_spoils(tif, KEEPS[ea])
            if t3 is not None:
                if tag == "pin0":
                    log("keeps %x %s" % (ea, t3.dstr()))
                tif, why = t3, why or "keeps"
        if not had or old.dstr() != tif.dstr():
            if ida_typeinf.apply_tinfo(ea, tif, ida_typeinf.TINFO_DEFINITE if why else ida_typeinf.TINFO_GUESSED):
                changed += 1
        n += 1
        if n % 1000 == 0:
            log(tag, n)
    hr.clear_cached_cfuncs()
    log(tag, "done: functions", n, "changed", changed, "failed", failed)
    return changed


if not O.get("nopin") and O.get("fresh"):
    log("guessed prototypes dropped:", forget_guesses())
if not O.get("nopin"):
    for p in range(int(O.get("pins", 3))):
        if pin_pass("pin%d" % p) < 20:
            break

FORCE = {}
if O.get("icalls"):
    for l in open(O["icalls"]):
        p = l.rstrip("\n").split("\t")
        if len(p) > 3 and p[1].isdigit() and p[3] and p[2] != "direct":
            FORCE[int(p[0], 16)] = (int(p[1]), p[3].split(" ")[0], p[1] == "0" and p[3].endswith(" n0 out0"))


VARARGS = {}         # spsolve.py: call of a function with `...` → bytes the caller passes
if O.get("varargs"):
    for l in list(open(O["varargs"]))[1:]:
        VARARGS[int(l.split("\t")[0], 16)] = tuple(int(x) for x in l.split("\t")[1:3])


def more_args(e):
    """a call whose format string the decompiler cannot see (it comes out of a table): it guesses where the arguments end, often too early
    (0x5e3b1b).  → the call's own prototype with all of them, or None"""
    n = VARARGS.get(e.ea, (0, 0))[0]      # (not the bytes cleaned up behind the call: the last slot may stay as room for the next one, 0x4e490e)
    if not n or e.x.op != hr.cot_obj:
        return None
    ftd = ida_typeinf.func_type_data_t()
    size = [8 if a.type.is_floating() else (max(a.type.get_size(), 1) + 3) & ~3 for a in e.a]      # (a float goes as a double)
    if sum(size) >= n or n > 80 or not e.a.functype.get_func_details(ftd):
        return None
    m = ida_typeinf.func_type_data_t()
    m.rettype = ftd.rettype
    for t in [ida_typeinf.tinfo_t(ida_typeinf.BTF_DOUBLE) if a.type.is_floating() else a.type for a in e.a] + [ida_typeinf.tinfo_t(ida_typeinf.BT_INT)] * ((n - sum(size)) // 4):
        b = ida_typeinf.funcarg_t()
        b.type = t
        m.push_back(b)
    m.set_cc(ida_typeinf.CM_CC_CDECL)
    t2 = ida_typeinf.tinfo_t()
    return t2 if t2.create_func(m) else None


class Wrong(hr.ctree_visitor_t):
    """the calls through a pointer that the decompiler reads otherwise than spsolve.py's table (popped bytes, `this` in ecx)"""
    def __init__(self):
        hr.ctree_visitor_t.__init__(self, hr.CV_FAST)
        self.found = []

    def visit_expr(self, e):
        if e.op == hr.cot_call and e.ea in VARARGS:
            t2 = more_args(e)
            if t2 is not None:
                self.found.append((e.ea, "%d arguments" % len(e.a), t2))
            return 0
        if e.op == hr.cot_call and e.x.op != hr.cot_helper and not (e.x.op == hr.cot_obj and ida_funcs.get_func(e.x.obj_ea)) and e.ea in FORCE:
            pop, conv, none = FORCE[e.ea]         # none: nothing lies on the stack that could be an argument
            ftd = ida_typeinf.func_type_data_t()
            t = e.a.functype
            if not t.get_func_details(ftd):
                return 0
            cc = ftd.get_cc() & 0xf0
            nreg = {ida_typeinf.CM_CC_THISCALL: 1, ida_typeinf.CM_CC_FASTCALL: 2}.get(cc, 0)
            stk = [a.type for a in list(e.a)[nreg:]]
            size = sum((max(q.get_size(), 1) + 3) & ~3 for q in stk)
            has = 0 if cc in (ida_typeinf.CM_CC_CDECL, ida_typeinf.CM_CC_ELLIPSIS) else size
            if has == pop and (conv != "this" or nreg) and not (none and stk):
                return 0
            if none:
                stk, size = [], 0
            m = ida_typeinf.func_type_data_t()
            m.rettype = ftd.rettype

            def add(ty_):
                b = ida_typeinf.funcarg_t()
                b.type = ty_
                m.push_back(b)
            this = conv == "this" or nreg
            if this:
                v = ida_typeinf.tinfo_t()
                v.create_ptr(ida_typeinf.tinfo_t(ida_typeinf.BT_VOID))
                add(e.a[0].type if nreg else v)
            if size == pop or not pop and not this:
                for q in stk:
                    add(q)
            else:
                for _ in range(pop // 4):
                    add(ida_typeinf.tinfo_t(ida_typeinf.BT_INT))
            m.set_cc(ida_typeinf.CM_CC_THISCALL if this else ida_typeinf.CM_CC_STDCALL if pop else ida_typeinf.CM_CC_CDECL)
            t2 = ida_typeinf.tinfo_t()
            if t2.create_func(m):
                self.found.append((e.ea, t.dstr(), t2))
        return 0


def force_in(ea, cf):
    """such calls of one function get their type by force: the arguments they have when they fill what the callee pops, dwords otherwise"""
    v = Wrong()
    v.apply_to(cf.body, None)
    for site, old, t2 in v.found:
        pt = ida_typeinf.tinfo_t()
        pt.create_ptr(t2)
        ok = ida_nalt.set_op_tinfo(site, 0, pt)
        ida_typeinf.apply_callee_tinfo(site, t2)
        log("call %x: %s -> %s%s" % (site, old, t2.dstr(), "" if ok else " (refused)"))
    if v.found:
        hr.mark_cfunc_dirty(ea)
    return len(v.found)


def force_calls():
    fs = sorted({ida_funcs.get_func(s).start_ea for s in list(FORCE) + list(VARARGS) if ida_funcs.get_func(s)})
    for rnd in range(8):                    # an argument taken from one call lands at the next
        left, n = [], 0
        for ea in fs:
            cf, err = one(ea)
            k = force_in(ea, cf) if cf is not None else 0
            if k:
                n += k
                left.append(ea)
        fs = left
        hr.clear_cached_cfuncs()
        log("calls forced, round", rnd, ":", n, "in functions", len(left))
        if not left:
            break


if O.get("icalls") and not O.get("only"):
    force_calls()

nok = 0
FAIL = []
if O.get("only"):        # a probe on a database that an earlier run has pinned (ida.py ctree --opt nopin --opt only=VA,VA)
    FUNCS = [int(x, 16) for x in O["only"].split(",")]
    KEEP_NOW = [ea for ea in KEEPS if ea not in PINNED]
    for ea in KEEP_NOW:
        tif = ida_typeinf.tinfo_t()
        if ida_nalt.get_tinfo(tif, ea):
            t2 = with_spoils(tif, KEEPS[ea])
            t2 and ida_typeinf.apply_tinfo(ea, t2, ida_typeinf.TINFO_DEFINITE)
with open(os.path.join(OUT, "ctree.jsonl"), "w", encoding="utf-8", newline="\n") as fo:
    for ea in FUNCS:
        f = ida_funcs.get_func(ea)
        rec = {"va": ea, "name": ida_name.get_name(ea), "size": sum(b - a for a, b in idautils.Chunks(ea)), "lib": int(bool(f.flags & LIB)),
               "thunk": int(bool(f.flags & THUNK)), "argsize": f.argsize, "frsize": f.frsize, "frregs": f.frregs,
               "chunks": [[a, b] for a, b in idautils.Chunks(ea)]}
        cf, err = one(ea)
        for _ in range(8):                  # a prototype that changed since brings some back
            if cf is None or not force_in(ea, cf):
                break
            cf, err = one(ea)
        if cf is None:
            rec["err"] = err
            tif = ida_typeinf.tinfo_t()
            if ida_nalt.get_tinfo(tif, ea) or ida_typeinf.guess_tinfo(tif, ea) > 0:
                rec["type"] = ty(tif)
            FAIL.append((ea, err))
        else:
            try:
                tif = ida_typeinf.tinfo_t()
                cf.get_func_type(tif)
                rec["type"] = ty(tif)
                lv = cf.get_lvars()
                rec["lvars"] = [lvar(v, i) for i, v in enumerate(lv)]
                rec["argidx"] = list(cf.argidx)
                rec["warn"] = [[w.id, w.ea, w.text] for w in cf.get_warnings()]
                rec["body"] = st(cf.body)
                nok += 1
            except Exception:
                rec["err"] = "export: " + traceback.format_exc()[-600:]
                FAIL.append((ea, rec["err"]))
        fo.write(json.dumps(rec, separators=(",", ":")) + "\n")
        if nok % 500 == 0:
            hr.clear_cached_cfuncs()
json.dump(TYPES, open(os.path.join(OUT, "ctypes.json"), "w", encoding="utf-8", newline="\n"), separators=(",", ":"))

imps = {}
for i in range(ida_nalt.get_import_module_qty()):
    dll = ida_nalt.get_import_module_name(i) or ""

    def cb(ea, name, ordn, dll=dll):
        tif = ida_typeinf.tinfo_t()
        has = ida_nalt.get_tinfo(tif, ea) or ida_typeinf.guess_tinfo(tif, ea) > 0
        imps[ea] = {"dll": dll, "n": name or "ord%d" % ordn, "ord": ordn, "t": ty(tif) if has else -1}
        return True
    ida_nalt.enum_import_names(i, cb)
json.dump({"globals": {"%x" % k: v for k, v in GLOBALS.items()}, "imports": {"%x" % k: v for k, v in imps.items()},
           "img": [IMG_LO, IMG_HI],
           "segs": [[s.start_ea, s.end_ea, ida_segment.get_segm_name(s), s.perm] for s in (ida_segment.getnseg(i) for i in range(ida_segment.get_segm_qty()))]},
          open(os.path.join(OUT, "cglobals.json"), "w", encoding="utf-8", newline="\n"), separators=(",", ":"))
json.dump(TYPES, open(os.path.join(OUT, "ctypes.json"), "w", encoding="utf-8", newline="\n"), separators=(",", ":"))
log("functions", len(FUNCS), "ok", nok, "failed", len(FAIL), "types", len(TYPES), "globals", len(GLOBALS))
for ea, e in FAIL:
    log("fail %x %s" % (ea, e.replace("\n", " | ")))
LOG.close()
ida_pro.qexit(0)
