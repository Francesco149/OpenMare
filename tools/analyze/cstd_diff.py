#!/usr/bin/env python3
"""cstd_diff.py — which port functions compile differently under two C standards?

Builds every src/*.c for i686 (the port's own CFLAGS, -ffunction-sections -fdata-sections so
each function / object sits in its own section at offset 0) once per -std, then compares
per-function disassembly and per-object data bytes. Identical code cannot behave differently;
only the listed functions need review. Written for the c11 -> gnu11 audit (2026-10-23:
-fexcess-precision=standard vs fast on x87, docs/findings/x87-float-semantics.md).

  python3 tools/analyze/cstd_diff.py [--a c11] [--b gnu11] [--show FN] [--tsv OUT]
Classes: ldbl-literal (c11 loads widened long double constants), round (c11 rounds at float/double
assignments, gnu11 keeps ST0), x87-other (scheduling), non-float (e.g. a builtin only gnu11 knows).
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC = os.path.join(ROOT, "src")
CC = "i686-w64-mingw32-gcc"
OBJDUMP = "i686-w64-mingw32-objdump"
FLAGS = ["-O2", "-g0", "-Wall", "-Wextra", "-Wno-unused-parameter", "-DUNICODE=0", "-D_UNICODE=0",
         "-DWINVER=0x0500", "-D_WIN32_WINNT=0x0500", "-ffunction-sections", "-fdata-sections"]


def build(std, out):
    warn = {}
    for f in sorted(os.listdir(SRC)):
        if not f.endswith(".c"):
            continue
        r = subprocess.run([CC, f"-std={std}", *FLAGS, "-c", "-o", os.path.join(out, f[:-2] + ".o"), os.path.join(SRC, f)],
                           capture_output=True, text=True)
        if r.returncode:
            sys.exit(f"{f} -std={std}: compile failed\n{r.stderr}")
        warn[f] = sum(1 for l in r.stderr.splitlines() if "warning:" in l)
    return warn


def sections(obj):
    """{section: normalized text}: code sections as disassembly (no addresses), data as hex bytes"""
    out = {}
    d = subprocess.run([OBJDUMP, "-d", "-r", "--no-show-raw-insn", obj], capture_output=True, text=True).stdout
    cur = None
    for line in d.splitlines():
        m = re.match(r"Disassembly of section (\S+):", line)
        if m:
            cur = m.group(1)
            out[cur] = []
            continue
        if cur is None or not line.strip() or re.match(r"^[0-9a-f]+ <", line):
            continue
        line = re.sub(r"^\s*[0-9a-f]+:\s*", "", line)          # drop the offset column
        out[cur].append(re.sub(r"\s+", " ", line).strip())
    s = subprocess.run([OBJDUMP, "-s", obj], capture_output=True, text=True).stdout
    cur = None
    for line in s.splitlines():
        m = re.match(r"Contents of section (\S+):", line)
        if m:
            cur = m.group(1)
            if cur.startswith(".text") or cur.startswith(".debug") or cur in (".eh_frame",):
                cur = None
            else:
                out["data:" + cur] = []
            continue
        if cur:
            out["data:" + cur].append(" ".join(line.split()[1:5]))
    return {k: "\n".join(v) for k, v in out.items()}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--a", default="c11")
    ap.add_argument("--b", default="gnu11")
    ap.add_argument("--show", help="print both disassemblies of one function (section suffix, e.g. econ_price_buy)")
    ap.add_argument("--tsv", help="also write the differing functions + class to this TSV")
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as ta, tempfile.TemporaryDirectory() as tb:
        wa, wb = build(a.a, ta), build(a.b, tb)
        n_fn = n_same = 0
        diffs = []
        for f in sorted(os.listdir(ta)):
            sa, sb = sections(os.path.join(ta, f)), sections(os.path.join(tb, f))
            for k in sorted(set(sa) | set(sb)):
                if k.startswith(".text"):
                    n_fn += 1
                if sa.get(k) == sb.get(k):
                    n_same += k.startswith(".text")
                    continue
                diffs.append((f, k, sa.get(k), sb.get(k)))
        if a.show:
            for f, k, x, y in diffs:
                if re.search(r"[.$]" + re.escape(a.show) + r"$", k) or k == a.show:
                    print(f"== {f} {k}  -std={a.a}\n{x}\n== -std={a.b}\n{y}")
            return
        print(f"{n_fn} functions; {n_same} identical; {len(diffs)} differing sections")
        rows = []
        for f, k, x, y in diffs:
            xa, xb = (x or "").splitlines(), (y or "").splitlines()
            cnt = lambda L, pat: sum(1 for l in L if re.match(pat, l))
            fp = cnt(xa, r"f[a-z]")
            lt = (cnt(xa, r"fldt"), cnt(xb, r"fldt"))                 # long double constant loads: widened literals
            st = (cnt(xa, r"fstp[sl] "), cnt(xb, r"fstp[sl] "))       # float/double stores: assignment rounding
            cls = ("data" if k.startswith("data:") else "non-float" if not fp else "ldbl-literal" if lt[0] > lt[1]
                   else "round" if st[0] != st[1] else "x87-other")
            rows.append((f, k.replace(".text$", ""), cls, len(xa), len(xb), *lt, *st))
            print(f"  {f:16s} {rows[-1][1]:30s} {cls:12s} {a.a}:{len(xa):4d} {a.b}:{len(xb):4d} insns  "
                  f"fldt {lt[0]}/{lt[1]}  fstp m32/m64 {st[0]}/{st[1]}")
        if a.tsv:
            with open(a.tsv, "w") as o:
                o.write(f"# tools/analyze/cstd_diff.py: functions whose i686 code differs between -std={a.a} and -std={a.b}\n")
                o.write(f"object\tfunction\tclass\tinsns_{a.a}\tinsns_{a.b}\tfldt_{a.a}\tfldt_{a.b}\tfstp_{a.a}\tfstp_{a.b}\n")
                for r in rows:
                    o.write("\t".join(str(v) for v in r) + "\n")
        ww = {f: (wa[f], wb[f]) for f in wa if wa[f] != wb[f]}
        if ww:
            print("warning counts differ:", ww)


if __name__ == "__main__":
    main()
