#!/usr/bin/env python3
"""dossier.py — one line per function of an address range, to name what kb/names.tsv does not name yet.

  python3 tools/kb/dossier.py FROM TO [--unnamed] [--min N]

va size =name <callers >callees S:strings G:globals D:the first mention in docs/ or src/. Then read the code:
`python3 tools/ida/show.py VA`. Vtable slots (kb/not_in_ida.tsv) have no callers in the export."""
import argparse, collections, glob, os, re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
IDA = os.path.join(os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare"), "decompiled-ida/p3")


def rows(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        next(f)
        for l in f:
            yield l.rstrip("\n").split("\t")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("lo")
    ap.add_argument("hi")
    ap.add_argument("--unnamed", action="store_true")
    ap.add_argument("--min", type=int, default=0)
    a = ap.parse_args()
    lo, hi = int(a.lo, 16), int(a.hi, 16)
    name = {p[0]: p[2] for p in rows(os.path.join(ROOT, "kb/names.tsv"))}
    nm = lambda x: name.get(x.lstrip("0"), x.lstrip("0"))
    want = collections.OrderedDict()
    for p in rows(f"{IDA}/functions_ida.tsv"):
        if lo <= int(p[0], 16) < hi and p[3] == "0" and int(p[1]) >= a.min and not (a.unnamed and p[0].lstrip("0") in name):
            want[p[0].lstrip("0")] = p
    strs, globs = collections.defaultdict(list), collections.defaultdict(list)
    for p in rows(f"{IDA}/strings_ida.tsv"):
        for f in p[3].split(",") if len(p) > 3 else []:
            strs[f.lstrip("0")].append(p[2][:20])
    for p in rows(f"{IDA}/data_xrefs.tsv"):
        f = p[2].lstrip("0")
        if f in want and int(p[0], 16) >= 0x692000 and nm(p[0]) not in globs[f]:
            globs[f].append(nm(p[0]))
    docs = {}
    for fn in glob.glob(f"{ROOT}/src/*.[ch]") + glob.glob(f"{ROOT}/docs/findings/*.md"):
        t = re.sub(r"\s*\n[\s*>]*", " ", open(fn, encoding="utf-8", errors="replace").read())
        for m in re.finditer(r"(?:FUN_00|0x)([4-6][0-9a-f]{5})\b", t):
            if m.group(1) in want:
                docs.setdefault(m.group(1), t[max(0, m.start() - 40):m.end() + 100])
    for v, p in want.items():
        cr, ce = [x for x in p[6].split(",") if x], [x for x in p[7].split(",") if x]
        s = f"{v} {p[1]}" + (f" ={name[v]}" if v in name else "")
        s += f" <{len(cr)}:" + ",".join(map(nm, cr[:3])) + " >" + ",".join(map(nm, ce[:7]))
        for k, x in (("S", strs[v][:3]), ("G", globs[v][:4])):
            s += f" {k}:" + ",".join(x) if x else ""
        print(s + (f" D:{docs[v]}" if v in docs else ""))


if __name__ == "__main__":
    main()
