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
    base = os.path.join(os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare"), "decompiled-ida")

    def at(*q):                      # the scratch export's file, else the shared one
        return next((x for x in (os.path.join(d, *q), os.path.join(base, *q)) if os.path.exists(x)), "")
    exe = open(os.path.join(os.environ.get("OPENMARE_GAME", "/mnt/ephemeral/gog/Patrician 3"), "Patrician3.exe"), "rb").read()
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
    for l in open(at("sgl", "functions_ida.tsv")):
        c = l.rstrip("\n").split("\t")
        proto[c[2]] = c[-1]
    # what the tree export found: better than the text export's list where that has no arguments
    ct = {}
    p = at("sgl", "ctree.jsonl")
    if p:
        T = json.load(open(os.path.join(os.path.dirname(p), "ctypes.json")))
        for l in open(p):
            m = re.match(r'\{"va":\d+,"name":"(sgl_\w+)"', l)
            if m:
                ty = json.loads(l).get("type", -1)
                if ty >= 0 and T[ty]["k"] == "func" and T[ty].get("args"):
                    word = lambda i: "void *" if T[i]["k"] == "ptr" else {4: "float", 8: "double"}.get(T[i]["sz"], "int") if T[i]["k"] == "flt" else "int" if T[i]["sz"] <= 4 else "__int64"
                    r = T[T[ty]["ret"]]["k"] if T[ty]["ret"] >= 0 else "int"
                    ct[m.group(1)] = ({"void": "void", "ptr": "void *", "flt": "double"}.get(r, "int"), [word(x["t"]) for x in T[ty]["args"]], T[ty]["cc"] & 0xf0)
    pushes, more, uses = {}, [], {}
    p = at("p3", "thunkargs.tsv")
    for l in open(p) if p else ():
        c = l.split("\t")
        if c[1].isdigit():
            pushes[int(c[0], 16)] = int(c[1])
        if c[0] != "va":
            uses[int(c[0], 16)] = int(c[5])
            more.append((int(c[0], 16), int(c[4], 16)))       # a wrapper that rearranges its arguments in place, then jumps
    out, bad = {}, []
    text = exe[4096:4096 + 2527232]
    k, jumps = -1, dict(more)
    while True:
        k = text.find(b"\xff\x25", k + 1)
        if k < 0:
            break
        if not k & 15:
            jumps[0x401000 + k] = struct.unpack("<I", text[k + 2:k + 6])[0]
    for va, s in sorted(jumps.items()):
        if s not in slot:
            continue
        n = slot[s]
        m = re.match(r"^(.*?)\b(__cdecl|__stdcall)?\s*%s\((.*)\)$" % re.escape(n), proto.get(n, ""))
        if not m or (not m.group(3) and not m.group(2)):
            np = pushes.get(va)
            if n in ct and (np is None or np >= len(ct[n][1])):
                r, args, cc = ct[n]
            elif np is not None:                     # its callers say how many
                r, args, cc = "int", ["int"] * np, 0x30
            elif uses.get(va):                       # the wrapper itself copies so many
                r, args, cc = "int", ["int"] * uses[va], 0x30
            else:
                bad.append(n)
                continue
            args = args + ["int"] * (uses.get(va, 0) - len(args))        # it moves more arguments than the DLL's tree names
            out["%x" % va] = "%s %s %s(%s);" % (r, "__stdcall" if cc == 0x50 else "__cdecl", names.get("%x" % va, n), ", ".join("%s a%d" % (t, i + 1) for i, t in enumerate(args)) or "void")
            continue
        args = []
        for a in ([] if m.group(3) in ("", "void") else m.group(3).split(",")):
            a = a.strip()
            args.append("void *" if "*" in a or re.match(r"^(LP|P[A-Z]|H[A-Z])", a) else "..." if a == "..." else "float" if re.match(r"float\b", a) else
                        "double" if re.match(r"double\b", a) else re.match(r"^((?:(?:const|unsigned|signed|struct|enum)\s+)*\w+)", a).group(1))
        if "..." not in args:
            args += ["int"] * (uses.get(va, 0) - len(args))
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
