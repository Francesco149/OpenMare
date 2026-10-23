# om_ida_export.py — IDA 9.x headless: (optional) apply the repo knowledge pack, recover
# MSVC RTTI classes/vtables, then export pseudocode / disasm / call+data xref index /
# per-function fingerprints for one OpenMare target (Patrician3.exe, ddraw_Dll.dll, ...).
#
# Run (Windows, via tools/ida/run_ida.ps1):
#   idat -A -L<log> -Oom:<out_dir>[;kb=<knowledge.json>][;noasm] -S<this> <exe|i64>
#
# Outputs (<out_dir>, all derived from the user's binary — never committed):
#   all_ida.c            Hex-Rays pseudocode, every function, "/* ===== name @ 0xVA ..." headers
#   all_ida.asm          disassembly per function (address-prefixed lines)
#   functions_ida.tsv    va size name flirt_lib cc nargs callers callees proto
#   data_xrefs.tsv       target_va target_name func_va insn_va kind(r|w|o)
#   strings_ida.tsv      va len text(escaped) referencing funcs
#   rtti_ida.tsv         MSVC RTTI: vtable_va class offset nslots bases slots
#   vtables_ida.tsv      non-RTTI function-pointer tables in .rdata (slot runs with a code ref)
#   imports_ida.tsv      iat_va dll name (rhost patches these slots)
#   fingerprints.jsonl   one object per function (crosswalk input: masked-bytes hash,
#                        mnemonic hash, cfg shape, string refs, imm consts, callees)
#   export_summary.txt   counts + timings
import os, json, time, hashlib, re
import idaapi, ida_auto, ida_hexrays, ida_funcs, ida_pro, idautils, ida_name, idc
import ida_bytes, ida_ua, ida_segment, ida_gdl, ida_xref, ida_typeinf, ida_nalt, ida_lines


def _opts():
    raw = idaapi.get_plugin_options("om") or r"C:\om-ida\out"
    parts = raw.split(";")
    o = {"out": parts[0]}
    for p in parts[1:]:
        if "=" in p:
            k, v = p.split("=", 1)
            o[k] = v
        elif p:
            o[p] = True
    return o


O = _opts()
OUT = O["out"]
os.makedirs(OUT, exist_ok=True)
LOG = open(os.path.join(OUT, "export_log.txt"), "w", encoding="utf-8", newline="\n")


def log(*a):
    LOG.write(" ".join(str(x) for x in a) + "\n")
    LOG.flush()


t0 = time.time()
ida_auto.auto_wait()
t_auto = time.time() - t0
log("auto_wait %.1fs" % t_auto)


def seg(name):
    s = ida_segment.get_segm_by_name(name)
    return (s.start_ea, s.end_ea) if s else (0, 0)


TEXT_LO, TEXT_HI = seg(".text")
RDATA_LO, RDATA_HI = seg(".rdata")
IMG_LO = idaapi.inf_get_min_ea()
IMG_HI = idaapi.inf_get_max_ea()
SN = ida_name.SN_NOWARN | ida_name.SN_NOCHECK | ida_name.SN_FORCE


def in_image(v):
    return IMG_LO <= v < IMG_HI


def in_text(v):
    return TEXT_LO <= v < TEXT_HI


def is_auto_name(n):
    return not n or n.startswith(("sub_", "off_", "dword_", "unk_", "byte_", "word_", "loc_", "nullsub_", "j_sub_"))


def sanitize(s):
    return re.sub(r"[^A-Za-z0-9_]", "_", s.replace("::", "__"))


# ---------------------------------------------------------------- knowledge pack
# kb JSON (tools/ida/gen_knowledge.py): {"decls": "<C text>", "names": {va: name},
#   "protos": {va: "C prototype"}, "cmts": {va: text}, "gtypes": {va: "C type"}}
n_kb = {"decl_err": 0, "names": 0, "inside": 0, "protos": 0, "proto_fail": 0, "cmts": 0, "gtypes": 0}
kb = {}
skip = set()
if O.get("kb"):
    kb = json.load(open(O["kb"], encoding="utf-8", newline="\n"))
    if kb.get("decls"):
        n_kb["decl_err"] = ida_typeinf.parse_decls(None, kb["decls"], None, ida_typeinf.HTI_DCL | ida_typeinf.HTI_PAKDEF)
    for va, nm in kb.get("names", {}).items():
        ea = int(va, 16)
        if in_text(ea):
            f = ida_funcs.get_func(ea)
            if f and f.start_ea != ea:
                # a lead VA inside one of IDA's functions (a stale Ghidra-era cut): never
                # split IDA's function on a lead's word
                n_kb["inside"] += 1
                skip.add(va)
                log("kb inside %s %s (func %x)" % (va, nm, f.start_ea))
                continue
            if not f:
                ida_funcs.add_func(ea)
        if ida_name.set_name(ea, nm, SN):
            n_kb["names"] += 1
    for va, ty in kb.get("gtypes", {}).items():
        if idc.SetType(int(va, 16), ty):
            n_kb["gtypes"] += 1
    for va, pr in kb.get("protos", {}).items():
        ea = int(va, 16)
        if not ida_funcs.get_func(ea):
            ida_funcs.add_func(ea)
        if idc.SetType(ea, pr):
            n_kb["protos"] += 1
        else:
            n_kb["proto_fail"] += 1
            log("proto fail %s: %s" % (va, pr))
    for va, c in kb.get("cmts", {}).items():
        if va in skip:
            continue
        ea = int(va, 16)
        f = ida_funcs.get_func(ea)
        if f and f.start_ea == ea:
            ida_funcs.set_func_cmt(f, c, True)
        else:
            idc.set_cmt(ea, c, 1)
        n_kb["cmts"] += 1
    ida_auto.auto_wait()
    log("kb applied", n_kb)

# ---------------------------------------------------------------- tail-dispatched states
# A class update that hands off by state with a tail jump through a table (`jmp ds:[eax*4+tab]`,
# or through `jmp rel32` stubs — first seen in the Ys VI sibling) gets every state folded in
# as TAIL chunks: one huge pseudocode with a broken signature, the states absent from
# functions_ida.tsv (size = the main chunk only). A switch target (after one `jmp rel32` stub) that
# is a tail chunk of a dispatcher whose main chunk is <= 0x100 bytes becomes its own function,
# named state<N>_of_<dispatcher>_<VA> while auto-named. Logged as "split".
import ida_allins
n_split = {"tables": 0, "split": 0, "fail": 0, "named": 0}


def tail_states():
    out = []
    for fea in list(idautils.Functions()):
        f = ida_funcs.get_func(fea)
        if f is None or f.end_ea - f.start_ea > 0x100:
            continue
        for item in idautils.Heads(f.start_ea, f.end_ea):
            si = ida_nalt.get_switch_info(item)
            if not si or si.get_jtable_element_size() != 4:
                continue
            rows = []
            for i in range(si.get_jtable_size()):
                t = rd(si.jumps + 4 * i)
                insn = ida_ua.insn_t()
                if ida_ua.decode_insn(insn, t) and insn.itype == ida_allins.NN_jmp and insn.ops[0].type == ida_ua.o_near:
                    t = insn.ops[0].addr
                ch = ida_funcs.get_fchunk(t)
                g = ida_funcs.get_func(t)
                tail = ch is not None and (ch.flags & ida_funcs.FUNC_TAIL) and g is not None and g.start_ea == fea
                if tail or (g is not None and g.start_ea == t and t != fea):
                    rows.append((i, t, bool(tail)))
            if rows and any(r[2] for r in rows) or len(rows) == si.get_jtable_size() > 1:
                out.append((fea, item, si.jumps, rows))
    return out


rd = ida_bytes.get_dword
for fea, jea, tab, rows in tail_states():
    n_split["tables"] += 1
    f = ida_funcs.get_func(fea)
    for ch_ea in sorted({ida_funcs.get_fchunk(t).start_ea for _, t, tail in rows if tail}):
        ida_funcs.remove_func_tail(f, ch_ea)
    for i, t, tail in rows:
        if tail:
            if ida_funcs.add_func(t):
                n_split["split"] += 1
                log("split %x case %d of %x (jmp %x, table %x)" % (t, i, fea, jea, tab))
            else:
                n_split["fail"] += 1
                log("split FAIL %x case %d of %x" % (t, i, fea))
    ida_auto.auto_wait()
    for i, t, _ in rows:
        g = ida_funcs.get_func(t)
        if g is None or g.start_ea != t:
            continue
        if is_auto_name(ida_name.get_name(t)) and ida_name.set_name(t, "state%d_of_%X_%X" % (i, fea, t), SN):
            n_split["named"] += 1
        c = ida_funcs.get_func_cmt(g, True) or ""
        if "tail dispatch" not in c:
            ida_funcs.set_func_cmt(g, ("%s\n" % c if c else "") + "case %d of the tail dispatch at 0x%x (table 0x%x)" % (i, jea, tab), True)
log("tail states", n_split)

# ---------------------------------------------------------------- MSVC RTTI (x86)
# CompleteObjectLocator {sig 0, offset, cdOffset, TypeDescriptor*, ClassHierarchyDescriptor*}
# in .rdata; the vtable starts one dword after a .rdata dword pointing at the COL.
# TypeDescriptor {type_info vtbl*, spare, ".?AVName@@"}; CHD {sig, attr, nBases, BaseClassArray*};
# BaseClassDescriptor {TypeDescriptor*, ...}.  Slot functions still named sub_ are named
# <Class>__vf<off> by the MOST BASE class that holds them (classes visited by base count).
rd = ida_bytes.get_dword


def td_name(td):
    if not in_image(td):
        return None
    s = ida_bytes.get_strlit_contents(td + 8, -1, ida_nalt.STRTYPE_C)
    if not s or not s.startswith(b".?A"):
        return None
    return s.decode("latin-1")


def demangle_td(raw):
    s = raw[4:] if raw[:4] in (".?AV", ".?AU") else raw[3:]
    if s.endswith("@@"):
        s = s[:-2]
    if "?" in s or "$" in s:
        return s            # template / special: keep the mangled tail
    return "::".join(reversed(s.split("@")))


rdata_refs = {}
for a in range(RDATA_LO, RDATA_HI - 3, 4):
    rdata_refs.setdefault(rd(a), []).append(a)

rtti = []
seen_vt = set()
for col in range(RDATA_LO, RDATA_HI - 20, 4):
    if rd(col) != 0:
        continue
    raw = td_name(rd(col + 12))
    chd = rd(col + 16)
    if not raw or not (RDATA_LO <= chd < RDATA_HI) or rd(chd) != 0:
        continue
    cls = demangle_td(raw)
    bases = []
    nb, bca = rd(chd + 8), rd(chd + 12)
    if 0 < nb < 64 and in_image(bca):
        for i in range(1, nb):
            b = td_name(rd(rd(bca + 4 * i)))
            if b:
                bases.append(demangle_td(b))
    for ref in rdata_refs.get(col, []):
        vt = ref + 4
        if vt in seen_vt:
            continue
        slots = []
        p = vt
        while p < RDATA_HI:
            t = rd(p)
            # the next vtable is preceded by its COL pointer (not code) — that ends this one
            if not in_text(t):
                break
            if p != vt and any(True for _ in idautils.DataRefsTo(p)):
                break
            slots.append(t)
            p += 4
        if not slots:
            continue
        seen_vt.add(vt)
        rtti.append({"vt": vt, "cls": cls, "off": rd(col + 4), "bases": bases, "slots": slots})

n_vf = 0
for r in sorted(rtti, key=lambda r: (len(r["bases"]), r["cls"])):
    vtn = "vtbl_%s%s" % (sanitize(r["cls"]), ("_o%X" % r["off"]) if r["off"] else "")
    if is_auto_name(ida_name.get_name(r["vt"])) or ida_name.get_name(r["vt"]).startswith("??_7"):
        ida_name.set_name(r["vt"], vtn, SN)
    for i, t in enumerate(r["slots"]):
        if not ida_funcs.get_func(t):
            ida_funcs.add_func(t)
        if is_auto_name(ida_name.get_name(t)):
            ida_name.set_name(t, "%s__vf%X" % (sanitize(r["cls"]), i * 4), SN)
            n_vf += 1
log("rtti vtables=%d classes=%d vf_named=%d" % (len(rtti), len({r["cls"] for r in rtti}), n_vf))
ida_auto.auto_wait()

# ---------------------------------------------------------------- non-RTTI function tables
# a run of >=2 .rdata dwords pointing at function starts whose first slot is referenced
# from code (dispatch tables, the jump-free state machines).  Named ftab_<VA> when unnamed.
ftabs = []


def is_func_start(v):
    f = ida_funcs.get_func(v)
    return f is not None and f.start_ea == v


ea = RDATA_LO
while ea < RDATA_HI - 8:
    if ea in seen_vt or not is_func_start(rd(ea)):
        ea += 4
        continue
    refs = [x for x in idautils.DataRefsTo(ea) if in_text(x)]
    if not refs:
        ea += 4
        continue
    slots = []
    p = ea
    while p < RDATA_HI and is_func_start(rd(p)) and p not in seen_vt:
        if p != ea and any(in_text(x) for x in idautils.DataRefsTo(p)):
            break
        slots.append(rd(p))
        p += 4
    if len(slots) >= 2:
        ftabs.append({"va": ea, "slots": slots,
                      "refs": sorted({ida_funcs.get_func(x).start_ea for x in refs if ida_funcs.get_func(x)})})
        if is_auto_name(ida_name.get_name(ea)):
            ida_name.set_name(ea, "ftab_%X" % ea, SN)
        ea = p
    else:
        ea += 4
log("ftabs=%d" % len(ftabs))

# ---------------------------------------------------------------- imports
imports = []


def _imp_cb(dll):
    def cb(ea, name, ordinal):
        imports.append((ea, dll, name or ("#%d" % ordinal)))
        return True
    return cb


for i in range(ida_nalt.get_import_module_qty()):
    ida_nalt.enum_import_names(i, _imp_cb(ida_nalt.get_import_module_name(i) or "?"))

# ---------------------------------------------------------------- helpers


def fn_cc(ea):
    tif = ida_typeinf.tinfo_t()
    if not ida_nalt.get_tinfo(tif, ea):
        if not ida_typeinf.guess_tinfo(tif, ea):
            return "", -1, ""
    try:
        ccv = tif.get_cc() & ida_typeinf.CM_CC_MASK
    except Exception:
        ccv = -1
    cc = {ida_typeinf.CM_CC_CDECL: "cdecl", ida_typeinf.CM_CC_STDCALL: "stdcall",
          ida_typeinf.CM_CC_THISCALL: "thiscall", ida_typeinf.CM_CC_FASTCALL: "fastcall",
          ida_typeinf.CM_CC_PASCAL: "pascal"}.get(ccv, "cc%x" % (ccv & 0xff))
    try:
        nargs = tif.get_nargs()
    except Exception:
        nargs = -1
    return cc, nargs, ida_typeinf.print_tinfo("", 0, 0, ida_typeinf.PRTYPE_1LINE, tif, ida_name.get_name(ea), "") or ""


def esc(s):
    return s.replace("\\", "\\\\").replace("\t", "\\t").replace("\n", "\\n").replace("\r", "\\r")


STRS = {}
for s in idautils.Strings():
    try:
        STRS[s.ea] = str(s)
    except Exception:
        pass


def insn_masked_bytes(insn):
    b = bytearray(ida_bytes.get_bytes(insn.ea, insn.size) or b"")
    for op in insn.ops:
        if op.type == ida_ua.o_void:
            break
        addr_like = op.type in (ida_ua.o_mem, ida_ua.o_near, ida_ua.o_far) or \
            (op.type == ida_ua.o_imm and in_image(op.value)) or \
            (op.type == ida_ua.o_displ and in_image(op.addr))
        if addr_like:
            off = op.offb if op.type != ida_ua.o_displ else op.offo
            if off and off + 4 <= len(b):
                b[off:off + 4] = b"\0\0\0\0"
            elif op.offb and op.offb < len(b):
                for k in range(op.offb, len(b)):
                    b[k] = 0
    return bytes(b)


# ---------------------------------------------------------------- export
ida_hexrays.init_hexrays_plugin()
nf = 0
fails = []
t1 = time.time()
fc = open(os.path.join(OUT, "all_ida.c"), "w", encoding="utf-8", newline="\n")
fa = None if O.get("noasm") else open(os.path.join(OUT, "all_ida.asm"), "w", encoding="utf-8", newline="\n")
ft = open(os.path.join(OUT, "functions_ida.tsv"), "w", encoding="utf-8", newline="\n")
fx = open(os.path.join(OUT, "data_xrefs.tsv"), "w", encoding="utf-8", newline="\n")
fp = open(os.path.join(OUT, "fingerprints.jsonl"), "w", encoding="utf-8", newline="\n")
ft.write("va\tsize\tname\tflirt_lib\tcc\tnargs\tcallers\tcallees\tproto\n")
fx.write("target_va\ttarget_name\tfunc_va\tinsn_va\tkind\n")
str_refs = {}
for ea in idautils.Functions():
    f = ida_funcs.get_func(ea)
    name = ida_name.get_name(ea)
    lib = 1 if f.flags & ida_funcs.FUNC_LIB else 0
    thunk = 1 if f.flags & ida_funcs.FUNC_THUNK else 0
    size = f.end_ea - f.start_ea
    callers = sorted({ida_funcs.get_func(x).start_ea for x in idautils.CodeRefsTo(ea, 0) if ida_funcs.get_func(x)})
    callees = set()
    mn = []
    mbytes = hashlib.sha1()
    consts = set()
    srefs = set()
    grefs = set()
    ninsn = 0
    for item in idautils.FuncItems(ea):
        insn = ida_ua.insn_t()
        if not ida_ua.decode_insn(insn, item):
            continue
        ninsn += 1
        mn.append(insn.itype)
        mbytes.update(insn_masked_bytes(insn))
        for op in insn.ops:
            if op.type == ida_ua.o_void:
                break
            if op.type == ida_ua.o_imm and not in_image(op.value) and op.value not in (0, 1, 0xffffffff):
                consts.add(op.value & 0xffffffff)
        for x in idautils.CodeRefsFrom(item, 0):
            g = ida_funcs.get_func(x)
            if g and g.start_ea != ea and x == g.start_ea:
                callees.add(x)
        for xr in idautils.XrefsFrom(item, ida_xref.XREF_DATA):
            to = xr.to
            if not in_image(to) or (in_text(to) and ida_funcs.get_func(to)):
                continue
            kind = {ida_xref.dr_R: "r", ida_xref.dr_W: "w"}.get(xr.type, "o")
            fx.write("%08x\t%s\t%08x\t%08x\t%s\n" % (to, ida_name.get_name(to), ea, item, kind))
            if to in STRS:
                srefs.add(STRS[to])
                str_refs.setdefault(to, set()).add(ea)
            else:
                grefs.add(to)
        if fa is not None:
            fa.write("%08x  %s\n" % (item, ida_lines.tag_remove(idc.generate_disasm_line(item, 0) or "")))
    cc, nargs, proto = fn_cc(ea)
    ft.write("%08x\t%d\t%s\t%d\t%s\t%d\t%s\t%s\t%s\n" % (ea, size, name, lib, cc, nargs,
             ",".join("%x" % c for c in callers), ",".join("%x" % c for c in sorted(callees)), proto))
    nb = ne = 0
    try:
        for bb in ida_gdl.FlowChart(f):
            nb += 1
            ne += sum(1 for _ in bb.succs())
    except Exception:
        pass
    fp.write(json.dumps({"va": ea, "name": name, "size": size, "lib": lib, "thunk": thunk,
                         "ninsn": ninsn, "nb": nb, "ne": ne,
                         "mhash": hashlib.sha1(bytes(json.dumps(mn), "ascii")).hexdigest()[:16],
                         "bhash": mbytes.hexdigest()[:16],
                         "callees": sorted(callees), "ncallers": len(callers),
                         "strs": sorted(srefs)[:32], "consts": sorted(consts)[:64], "nglob": len(grefs)}) + "\n")
    if fa is not None:
        fa.write("\n")
    fc.write("/* ===== %s @ 0x%08x (%d bytes)%s ===== */\n" % (name, ea, size, " [FLIRT lib]" if lib else ""))
    try:
        hf = ida_hexrays.hexrays_failure_t()
        cfunc = ida_hexrays.decompile(ea, hf)
        if cfunc is None:   # Hex-Rays fails some functions transiently (the set varies run to run): once more, uncached
            cfunc = ida_hexrays.decompile(ea, hf, ida_hexrays.DECOMP_NO_CACHE)
        if cfunc is None:
            raise RuntimeError("decompile returned None: %s (code %d at %x)" % (hf.desc(), hf.code, hf.errea))
        fc.write(str(cfunc) + "\n\n")
    except Exception as e:
        fails.append(ea)
        fc.write("/* decompile failed: %r */\n\n" % e)
    nf += 1
for h in (fc, ft, fx, fp):
    h.close()
if fa is not None:
    fa.close()
with open(os.path.join(OUT, "strings_ida.tsv"), "w", encoding="utf-8", newline="\n") as fs:
    fs.write("va\tlen\ttext\tfuncs\n")
    for va in sorted(STRS):
        fs.write("%08x\t%d\t%s\t%s\n" % (va, len(STRS[va]), esc(STRS[va]),
                                         ",".join("%x" % x for x in sorted(str_refs.get(va, ())))))
with open(os.path.join(OUT, "rtti_ida.tsv"), "w", encoding="utf-8", newline="\n") as fr:
    fr.write("vtable_va\tclass\toffset\tnslots\tbases\tslots\n")
    for r in sorted(rtti, key=lambda r: r["vt"]):
        fr.write("%08x\t%s\t%x\t%d\t%s\t%s\n" % (r["vt"], r["cls"], r["off"], len(r["slots"]),
                                                 ",".join(r["bases"]), ",".join("%x" % x for x in r["slots"])))
with open(os.path.join(OUT, "vtables_ida.tsv"), "w", encoding="utf-8", newline="\n") as fv:
    fv.write("tab_va\tnslots\trefs\tslots\n")
    for t in ftabs:
        fv.write("%08x\t%d\t%s\t%s\n" % (t["va"], len(t["slots"]), ",".join("%x" % x for x in t["refs"]),
                                         ",".join("%x" % x for x in t["slots"])))
with open(os.path.join(OUT, "imports_ida.tsv"), "w", encoding="utf-8", newline="\n") as fi:
    fi.write("iat_va\tdll\tname\n")
    for ea_, dll, nm in sorted(imports):
        fi.write("%08x\t%s\t%s\n" % (ea_, dll, nm))
with open(os.path.join(OUT, "export_summary.txt"), "w", newline="\n") as fh:
    fh.write("input=%s md5=%s\n" % (ida_nalt.get_root_filename(), ida_nalt.retrieve_input_file_md5().hex()))
    fh.write("functions=%d failed=%d auto_s=%.1f export_s=%.1f rtti_vtables=%d ftabs=%d imports=%d kb=%s\n" % (
        nf, len(fails), t_auto, time.time() - t1, len(rtti), len(ftabs), len(imports), json.dumps(n_kb)))
    fh.write("failed_vas=%s\n" % ",".join("%x" % x for x in fails))
log("done")
LOG.close()
ida_pro.qexit(0)
