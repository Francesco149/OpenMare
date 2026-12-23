#!/usr/bin/env python3
"""evidence.py — what the gates said about each generated port function, in one tracked file: docs/port-evidence.tsv.

  python3 tools/port/evidence.py add BATCHDIR          a `rhost.py verify --port shadow:..` batch (its ports.tsv)
  python3 tools/port/evidence.py add-replace BATCHDIR  a `rhost.py corpus --check --port replace:all` batch
  python3 tools/port/evidence.py add-emu [RESULTS]     lockstep's results.tsv (default $OPENMARE_EPHE/lockstep/results.tsv)
  python3 tools/port/evidence.py add-coverage BATCHDIR a `rhost.py coverage` batch over the function entries
     common: --src DIR  the generated C that was tested (default: this checkout's src/p3, and src/sgl .. for the DLLs). Given more than once, when it
                        is not known which tree the run was built from: only functions with one key in all of them count
             --kb DIR   its knowledge base (default: DIR/../../kb, else this checkout's)
             --force    record it although that C was written after the run

A verdict is stored with the key of the function's C (tools/port/keys.py). tools/gen_port_ledger.py counts it only while
the key is still the function's key: renames keep it, a change of code or type voids it. A file of DIR that changed after
the run is not what ran, so its functions are skipped. Names, numbers and addresses only, no decompiled text."""
import argparse
import csv
import datetime
import functools
import glob
import importlib.util
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import keys as K

ROOT = K.ROOT
EPHE = os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare")
FILE = os.path.join(ROOT, "docs", "port-evidence.tsv")
DLLS = ("sgl", "archiver", "aim", "vto", "schnell")
COLS = ("va name reached shadow compares scenarios class diverged_in shadow_key shadow_date "
        "replace replace_scenarios replace_key replace_date emu emu_key emu_date").split()


def table(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))


def load(path=FILE):
    """{va: row}"""
    return {int(r["va"], 16): r for r in table(path)} if os.path.exists(path) else {}


def save(rows, path=FILE):
    names = {}
    p = os.path.join(ROOT, "kb", "names.tsv")
    for r in table(p):
        names[int(r["va"], 16)] = r["name"]
    with open(path + ".tmp", "w", encoding="utf-8") as f:
        f.write("\t".join(COLS) + "\n")
        for va in sorted(rows):
            r = rows[va]
            r["va"] = "%x" % va
            r["name"] = names.get(va) or r.get("name") or "f_%x" % va
            f.write("\t".join("" if r.get(c) is None else str(r[c]) for c in COLS) + "\n")
    os.replace(path + ".tmp", path)


def batch_start(bdir):
    m = re.match(r"(\d{8}-\d{6})", os.path.basename(os.path.normpath(bdir)))
    if not m:
        raise SystemExit("%s: a batch directory is named YYYYmmdd-HHMMSS-.." % bdir)
    return datetime.datetime.strptime(m.group(1), "%Y%m%d-%H%M%S")


def tested_keys(src, ran_at, force, kb=None):
    """{va: key} of the functions of `src` whose C is older than the run; the number left out"""
    keys = K.keys(src, kb)
    if force:
        return keys, 0
    t = ran_at.timestamp()
    if os.path.getmtime(os.path.join(src, "types.gen.h")) > t:
        out = {}
    else:
        newer = set()
        for p in glob.glob(os.path.join(src, "*.c")):
            if os.path.getmtime(p) > t:
                with open(p, encoding="utf-8", errors="replace") as f:
                    newer |= {int(v, 16) for v in K.FUNC.findall(f.read())}
        out = {va: k for va, k in keys.items() if va not in newer}
    return out, len(keys) - len(out)


@functools.lru_cache(None)
def rhost_cli():
    spec = importlib.util.spec_from_file_location("rhost_cli", os.path.join(ROOT, "tools", "rhost", "rhost.py"))
    m = importlib.util.module_from_spec(spec)
    sys.path.insert(0, os.path.dirname(spec.origin))
    spec.loader.exec_module(m)
    return m


def runs_of(bdir):
    """{scenario: rows of its ports.txt}"""
    return {os.path.basename(os.path.dirname(p)): table(p) for p in glob.glob(os.path.join(bdir, "*", "ports.txt"))}


def add_shadow(rows, bdir, keys, when):
    ran = sorted(os.path.basename(os.path.dirname(p)) for p in glob.glob(os.path.join(bdir, "*", "rhost.log")))
    where_of = {}
    for s, t in runs_of(bdir).items():
        for x in t:
            if int(x["diverged"] or 0):
                where_of.setdefault(int(x["va"], 16), set()).add(s)
    n = 0
    for p in table(os.path.join(bdir, "ports.tsv")):
        va = int(p["va"], 16)
        if va not in keys or not int(p["calls"] or 0):
            continue
        n += 1
        r = rows.setdefault(va, {"name": p["name"]})
        compared, diverged = int(p["compared"] or 0), int(p["diverged"] or 0)
        new = dict(shadow="diverged" if diverged else "clean" if compared else "never", compares=compared,
                   scenarios=int(p["scenarios"] or 0), shadow_key=keys[va], shadow_date=when)
        new["class"] = (p.get("class") or rhost_cli().div_class(p["first_divergence"])) if diverged else ""
        where = where_of.get(va) or {s for s in (p.get("diverged_in") or "").split(",") if s}
        new["diverged_in"] = ",".join(sorted(where)) if diverged else ""
        if r.get("shadow_key") == keys[va]:
            old = r.get("shadow")
            new["compares"] = max(compared, int(r.get("compares") or 0))
            new["scenarios"] = max(new["scenarios"], int(r.get("scenarios") or 0))
            # a divergence stands until a run of the same C covers the scenarios that showed it
            stands = old == "diverged" and new["shadow"] != "diverged" and (new["shadow"] == "never" or not set(r["diverged_in"].split(",")) <= set(ran))
            if stands or (old == "clean" and new["shadow"] == "never"):
                for c in ("shadow", "class", "diverged_in", "shadow_date"):
                    new[c] = r[c]
            elif old == "diverged" and diverged:
                new["diverged_in"] = ",".join(sorted(where | set(filter(None, r["diverged_in"].split(",")))))
        elif (r.get("shadow_date") or "") > when:
            continue
        r.update(new)
    return "%d functions reached in %d scenarios" % (n, len(ran))


def add_replace(rows, bdir, keys, when):
    summary = os.path.join(bdir, "summary.tsv")
    if not os.path.exists(summary):
        raise SystemExit("%s: no summary.tsv (not a `corpus --check` batch)" % bdir)
    with open(summary) as f:
        verdict = dict(l.rstrip("\n").split("\t", 1) for l in f if "\t" in l)
    passed = {s for s, v in verdict.items() if v == "PASS" or v.startswith("plays like retail\tstate equal")}
    called, name = {}, {}
    for s, t in runs_of(bdir).items():
        if s in passed:
            for x in t:
                if x["mode"] == "replace" and int(x["calls"] or 0):
                    called.setdefault(int(x["va"], 16), set()).add(s)
                    name[int(x["va"], 16)] = x["name"]
    n = 0
    for va, s in called.items():
        if va not in keys:
            continue
        r = rows.setdefault(va, {"name": name[va]})
        same = r.get("replace_key") == keys[va]
        if not same and (r.get("replace_date") or "") > when:
            continue
        r.update(replace="clean", replace_scenarios=max(len(s), int(r.get("replace_scenarios") or 0) if same else 0),
                 replace_key=keys[va], replace_date=when)
        n += 1
    return "%d of %d scenarios passed; %d functions replaced and called in them" % (len(passed), len(verdict), n)


def add_emu(rows, results, keys, when):
    n = 0
    for p in table(results):
        va = int(p["va"], 16)
        if va not in keys:
            continue
        v = p["verdict"] if p["verdict"] in ("pass", "mismatch") else "unsupported"
        rows.setdefault(va, {"name": p["name"]}).update(emu=v, emu_key=keys[va], emu_date=when)
        n += 1
    return "%d verdicts" % n


def add_coverage(rows, bdir):
    """`reached`: the number of scenarios that call the function in retail; 0 = trapped and never called; empty = not trapped"""
    traps, hit = set(), {}
    for p in glob.glob(os.path.join(bdir, "*", "coverage.txt")):
        s = os.path.dirname(p)
        with open(os.path.join(s, "coverage_in.txt")) as f:
            traps |= {int(l, 16) for l in f.read().split()}
        with open(p) as f:
            for l in f:
                if l.strip():
                    hit.setdefault(int(l.split()[0], 16), set()).add(s)
    p3 = os.path.join(os.environ.get("OPENMARE_IDA_LOCAL", os.path.join(EPHE, "decompiled-ida")), "p3", "functions_ida.tsv")
    funcs = {int(r["va"], 16) for r in table(p3)}
    mine = {v for v in traps if v < 0x1000000}
    if not mine or len(mine & funcs) < 0.9 * len(mine):
        raise SystemExit("%s: its trap list is not the function entries (a --list run)" % bdir)
    for va in mine & funcs:
        r = rows.setdefault(va, {})
        r["reached"] = max(len(hit.get(va, ())), int(r.get("reached") or 0))
    return "%d functions trapped, %d called" % (len(mine & funcs), len(mine & funcs & set(hit)))


def merge(ours, theirs, out):
    """git's merge driver for port-evidence.tsv (.gitattributes, tools/setup.sh): per function and per check the newer verdict; `reached` the larger number"""
    a, b, rows = load(ours), load(theirs), {}
    for va in set(a) | set(b):
        x, y = a.get(va), b.get(va)
        if not x or not y:
            rows[va] = x or y
            continue
        r = dict(x, name=y.get("name") or x.get("name"), reached=max((x.get("reached"), y.get("reached")), key=lambda v: int(v or -1)))
        for c in ("shadow", "replace", "emu"):
            date = c + "_date"
            src = x if (x.get(date) or "") >= (y.get(date) or "") else y
            i, j = COLS.index(c), COLS.index(date)
            r.update({k: src.get(k) for k in COLS[i:j + 1]})
        rows[va] = r
    save(rows, out)


def main():
    if sys.argv[1:2] == ["merge"]:
        return merge(sys.argv[2], sys.argv[3], sys.argv[2])
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    for n in ("add", "add-replace", "add-emu", "add-coverage"):
        p = sub.add_parser(n)
        p.add_argument("path", nargs="?" if n == "add-emu" else None, default=os.path.join(EPHE, "lockstep", "results.tsv"))
        p.add_argument("--src", action="append")
        p.add_argument("--kb")
        p.add_argument("--force", action="store_true")
    a = ap.parse_args()
    rows = load()
    if a.cmd == "add-coverage":
        said, skipped = add_coverage(rows, a.path), 0
    else:
        srcs = a.src or [os.path.join(ROOT, "src", "p3")]
        dlls = [] if a.src else [d for d in (os.path.join(ROOT, "src", t) for t in DLLS) if os.path.exists(os.path.join(d, "types.gen.h"))]
        for s in srcs:
            if not os.path.exists(os.path.join(s, "types.gen.h")):
                raise SystemExit("%s: no generated C (python3 tools/port/emit.py)" % s)
        if a.cmd == "add-emu":
            ran = datetime.datetime.fromtimestamp(os.path.getmtime(a.path)).replace(microsecond=0)
        else:
            ran = batch_start(a.path)
        keys, skipped = tested_keys(srcs[0], ran, a.force, a.kb)
        for s in srcs[1:]:
            other = tested_keys(s, ran, a.force, a.kb)[0]
            n = len(keys)
            keys = {va: k for va, k in keys.items() if other.get(va) == k}
            skipped += n - len(keys)
        for d in dlls:                       # other addresses (0x05000000 ..): the same table
            k, n = tested_keys(d, ran, a.force, a.kb)
            keys.update(k)
            skipped += n
        if not keys:
            raise SystemExit("%s was written after the run: give --src the tree it was built from, or --force if it is the same C" % srcs[0])
        f = {"add": add_shadow, "add-replace": add_replace, "add-emu": add_emu}[a.cmd]
        said = f(rows, a.path, keys, ran.strftime("%Y-%m-%d %H:%M"))
    save(rows)
    print("%s: %s" % (a.cmd, said))
    if skipped:
        print("%d functions left out: their C changed after the run, or differs between the --src trees" % skipped)
    print("→ %s (%d rows); now: python3 tools/gen_port_ledger.py" % (os.path.relpath(FILE, ROOT), len(rows)))


if __name__ == "__main__":
    main()
