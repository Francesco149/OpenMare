#!/usr/bin/env python3
"""kb_ida.py — kb/ → the JSON tools/ida/om_ctree.py applies before it decompiles (names, prototypes, typed globals, `this` types)."""
import argparse, csv, json, os, re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def rows(fn):
    p = os.path.join(ROOT, "kb", fn)
    return list(csv.DictReader(open(p, encoding="utf-8"), delimiter="\t", quoting=csv.QUOTE_NONE)) if os.path.exists(p) else []


def declare(ty, name):
    """`int32_t[20]` + x → `int32_t x[20];`"""
    m = re.match(r"^(.*?)((?:\[[^\]]*\])*)$", ty.strip())
    return "%s %s%s;" % (m.group(1).strip(), name, m.group(2))


def sgl_protos(names):
    """the engine calls the renderer DLL through `jmp [slot]` thunks, where the decompiler sees no arguments.  Slot → export name is
    the engine's own import table 0x6bbc28 (180 x {slot*, name[64]}); the DLL's export has the prototype."""
    import struct
    d = os.path.join(os.environ.get("OPENMARE_IDA_LOCAL", os.path.join(os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare"), "decompiled-ida")))
    base = "/mnt/ephemeral/openmare/decompiled-ida"
    d = d if os.path.exists(os.path.join(d, "sgl", "functions_ida.tsv")) else base
    exe = open("/mnt/ephemeral/gog/Patrician 3/Patrician3.exe", "rb").read()
    secs = [(0x401000, 2527232, 4096), (0x66a000, 163840, 2531328), (0x692000, 237568, 2695168)]

    def rd(va, n):
        for a, sz, o in secs:
            if a <= va < a + sz:
                return exe[o + va - a:o + va - a + n]
        return b""
    slot = {}
    for i in range(180):
        e = rd(0x6bbc28 + 68 * i, 68)
        slot[struct.unpack("<I", e[:4])[0]] = e[4:].split(b"\0")[0].decode("latin1")
    proto = {}
    for l in open(os.path.join(d, "sgl", "functions_ida.tsv")):
        c = l.rstrip("\n").split("\t")
        proto[c[2]] = c[-1]
    out, bad = {}, []
    text = exe[4096:4096 + 2527232]
    k = -1
    while True:
        k = text.find(b"\xff\x25", k + 1)
        if k < 0:
            break
        s = struct.unpack("<I", text[k + 2:k + 6])[0]
        # some wrappers first copy each argument onto itself (`mov eax, [esp+4]; mov [esp+4], eax; jmp [slot]`)
        a = k & ~15
        copies = []
        for a in range(k & ~15, max((k & ~15) - 48, -1), -16):
            b, i, copies = text[a:k], 0, []
            while re.match(rb"[\x8b\x89][\x44\x4c\x54]\x24.", b[i:i + 4], re.S):
                copies.append(b[i + 3])
                i += 4
            if i == len(b) and (not a or text[a - 1] in (0x90, 0xcc, 0xc3, 0)):      # padding or a `jmp [..]` in front: its first byte
                break
        else:
            continue
        if s not in slot:
            continue
        va, n = 0x401000 + a, slot[s]
        m = re.match(r"^(.*?)\b(__cdecl|__stdcall)?\s*%s\((.*)\)$" % re.escape(n), proto.get(n, ""))
        if copies and (not m or not m.group(3)):           # the DLL's export has no arguments either: as many as are copied
            out["%x" % va] = "int __cdecl %s(%s);" % (names.get("%x" % va, n), ", ".join("int a%d" % (i + 1) for i in range(max(copies) // 4)))
            continue
        if not m or (not m.group(3) and not m.group(2)):
            bad.append(n)
            continue
        args = []
        for a in ([] if m.group(3) in ("", "void") else m.group(3).split(",")):
            a = a.strip()
            args.append("void *" if "*" in a or re.match(r"^(LP|P[A-Z]|H[A-Z])", a) else "..." if a == "..." else "float" if re.match(r"float\b", a) else
                        "double" if re.match(r"double\b", a) else re.match(r"^((?:(?:const|unsigned|signed|struct|enum)\s+)*\w+)", a).group(1))
        r = m.group(1).strip()
        r = "void *" if "*" in r else r or "int"
        out["%x" % va] = "%s %s %s(%s);" % (r, m.group(2) or "__cdecl", names.get("%x" % va, n), ", ".join("%s a%d" % (t, i + 1) if t != "..." else t for i, t in enumerate(args)) or "void")
    print("renderer thunks: %d prototypes, unknown: %s" % (len(out), " ".join(bad)))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-o", required=True)
    a = ap.parse_args()
    names, protos, gtypes, this = {}, {}, {}, {}
    seen = {}
    for r in rows("names.tsv"):
        va, n = r["va"].lower(), r["name"]
        if n in seen:
            raise SystemExit("kb/names.tsv: %s names both %s and %s" % (n, seen[n], va))
        seen[n] = va
        names[va] = n
        t = (r.get("type") or "").strip().rstrip(";")
        if t:
            if r["kind"] == "func":
                protos[va] = t + ";"
            else:
                gtypes[va] = declare(t, n)
    for va, t in sgl_protos(names).items():
        protos.setdefault(va, t)
    for r in rows("this.tsv"):
        this[r["va"].lower()] = r["struct"]
    json.dump({"names": names, "protos": protos, "gtypes": gtypes, "this": this}, open(a.o, "w"), indent=0)
    print("kb: %d names, %d prototypes, %d typed globals, %d typed this" % (len(names), len(protos), len(gtypes), len(this)))


if __name__ == "__main__":
    main()
