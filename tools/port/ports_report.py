#!/usr/bin/env python3
"""ports_report.py BATCHDIR|ports.tsv [-n N] — group the diverging functions of a `rhost.py verify --port shadow:..` batch by symptom.

The same symptom usually has one cause in emit.py or kb/; then look at the smallest function of a group first. Also lists why functions that
were reached were never compared."""
import argparse, collections, csv, os, re

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("batch"); ap.add_argument("-n", type=int, default=40, help="rows per group")
a = ap.parse_args()
p = os.path.join(a.batch, "ports.tsv") if os.path.isdir(a.batch) else a.batch
R = list(csv.DictReader(open(p, errors="replace"), delimiter="\t", quoting=csv.QUOTE_NONE))
n = lambda r, k: int(r.get(k) or 0)
D = [r for r in R if n(r, "diverged")]
C = [r for r in R if n(r, "compared")]
print("%d functions, %d reached, %d compared, %d clean, %d diverged" % (len(R), sum(n(r, "calls") > 0 for r in R), len(C), len(C) - len(D), len(D)))


def kind(f):
    m = re.search(r"fault \w+ at (\w+) \(([^)]*)\)", f)
    if m:
        return "fault at %s (%s)" % (m.group(1), "in the port itself" if m.group(2).startswith("port") else m.group(2)[:50])
    if "ended early" in f:
        return "ended early: " + re.sub(r".*ended early: ", "", f)[:60]
    regs = "callee-saved" in f
    if regs and not re.search(r"(^|[ :])(ret |[0-9a-f]{8} r)", f):
        return "a callee-saved register only"
    if re.search(r": ret r", f):
        return "return value"
    return "state + callee-saved register" if regs else "state"


g = collections.defaultdict(list)
for r in D:
    g[kind(r["first_divergence"])].append(r)
for k, v in sorted(g.items(), key=lambda x: -len(x[1])):
    print("## %s: %d" % (k, len(v)))
    for r in v[:a.n]:
        print("  ", r["va"], r["name"], "%s/%s" % (r["diverged"], r["compared"]), re.sub(r"^[^:]*: ", "", r["first_divergence"])[:190])
w = collections.Counter(re.sub(r"\(\d+\)|\d+", "", r.get("not_compared") or "?").strip()[:90] for r in R if n(r, "calls") and not n(r, "compared"))
print("## reached, never compared:", dict(w.most_common(20)))
