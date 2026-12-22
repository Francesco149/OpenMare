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
    for r in rows("this.tsv"):
        this[r["va"].lower()] = r["struct"]
    json.dump({"names": names, "protos": protos, "gtypes": gtypes, "this": this}, open(a.o, "w"), indent=0)
    print("kb: %d names, %d prototypes, %d typed globals, %d typed this" % (len(names), len(protos), len(gtypes), len(this)))


if __name__ == "__main__":
    main()
