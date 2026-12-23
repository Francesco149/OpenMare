#!/usr/bin/env python3
"""gen_port_ledger.py — the derived status pages: how far the generated port is, and how much of it is checked.

  python3 tools/gen_port_ledger.py [--check]     (--check: exit 3 if the pages on disk differ)

Writes docs/STATUS.md (headline + the front of docs/FRONT.md), docs/port-ledger.md (by module) and docs/port-ledger.json
(per function). Never edit them by hand; the pre-commit hook regenerates and stages them.

Inputs
  the universe     $OPENMARE_IDA_LOCAL/<target>/ctree.jsonl, the IDA export of the syntax trees (never committed);
                   the engine = Patrician3.exe below 0x638a16 without kb/notcode.tsv
  emitted, keys    src/p3/ (tools/port/emit.py, gitignored): run emit.py first, or the numbers are those of the old C
  evidence         docs/port-evidence.tsv (tools/port/evidence.py), counted only while the function's key is unchanged
  documentation    kb/names.tsv, kb/this.tsv, kb/modules.tsv
  hand-written     FUN_<va> provenance comments in src/ (without src/p3)
A clone without the export or without src/p3 carries the universe, the emitted state and the keys over from the committed
port-ledger.json and says so."""
from __future__ import annotations

import argparse
import collections
import csv
import glob
import json
import os
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools" / "port"))
import evidence  # noqa: E402
import keys  # noqa: E402

SRC, P3 = REPO / "src", REPO / "src" / "p3"
IDA = Path(os.environ.get("OPENMARE_IDA_LOCAL", "/mnt/ephemeral/openmare/decompiled-ida"))
DOCS = REPO / "docs"
LEDGER_JSON, LEDGER_MD, STATUS_MD = DOCS / "port-ledger.json", DOCS / "port-ledger.md", DOCS / "STATUS.md"
README = REPO / "README.md"
ENGINE_HI = 0x638A16          # from here on: the statically linked MSVC6 CRT / STL / MFC42
DLLS = [("sgl", "ddraw_Dll.dll (SGL renderer)"), ("archiver", "Archiver.dll"), ("aim", "AIM.dll"), ("vto", "Vto.dll")]
COLS = ["va", "name", "size", "state", "key", "reached", "shadow", "class", "replace", "emu", "hand", "doc"]


def tsv(path):
    if not path.exists():
        return []
    with path.open(encoding="utf-8") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))


def export(target):
    """{va: (size, name, has a tree)} of a target's export, cached in build/; None without one"""
    p = IDA / target / "ctree.jsonl"
    if not p.exists():
        return None
    st = p.stat()
    stamp = "%d.%d" % (st.st_mtime_ns, st.st_size)
    cache = REPO / "build" / ("port-universe-%s.json" % target)
    if cache.exists():
        c = json.loads(cache.read_text())
        if c["stamp"] == stamp:
            return {int(k): v for k, v in c["f"].items()}
    out = {}
    head = re.compile(rb'\{"va":(\d+),"name":"((?:\\.|[^"\\])*)","size":(\d+),')
    with p.open("rb") as f:           # one record per line, hundreds of KB each: only its head is parsed
        for line in f:
            m = head.match(line)
            if m:
                out[int(m[1])] = [int(m[3]), json.loads(b'"%s"' % m[2]), b'"body":[' in line]
            else:
                r = json.loads(line)
                out[r["va"]] = [r["size"], r["name"], r.get("body") is not None]
    cache.parent.mkdir(exist_ok=True)
    cache.write_text(json.dumps({"stamp": stamp, "f": out}))
    return out


def rows_of(path):
    return {int(v, 16) for v in re.findall(r"^PORT_ROW(?:_C)?\((0x[0-9a-f]+),", path.read_text(), re.M)}


def generated():
    """(state per VA of src/p3, {va: key}) or None"""
    if not (P3 / "port_rows.inc").exists():
        return None
    state = {va: "emitted" for va in rows_of(P3 / "port_rows.inc")}
    for p in glob.glob(str(P3 / "manual" / "*rows.inc")):
        state.update({va: "manual" for va in rows_of(Path(p))})
    try:
        k = keys.keys(str(P3))
    except (OSError, RuntimeError) as e:
        print("gen_port_ledger: no keys (%s); keys carried over" % str(e).split("\n")[0], file=sys.stderr)
        return None
    return state, k


DLL_COLS = ["functions", "code bytes", "emitted", "compared in shadow", "… clean", "clean under replace"]


def dll_counts(target, ev):
    """[emitted, compared, clean, clean under replace] of a DLL's own code (src/<target>); None without its sources"""
    src = SRC / target
    if not (src / "port_rows.inc").exists():
        return None
    try:
        k = keys.keys(str(src))
    except (OSError, RuntimeError):
        return None
    lib = re.search(r'"%s", 0x\w+u, 0x\w+u, (0x\w+?)u' % target, (REPO / "tools" / "rhost" / "rh_port.c").read_text())
    rows = {va for va in rows_of(src / "port_rows.inc") if va < int(lib[1], 16)}         # without its static MFC / CRT (emit.py --hi)
    good = lambda va, col, kc: ev.get(va, {}).get(col) if k.get(va) and ev.get(va, {}).get(kc) == k[va] else ""
    sh = [good(va, "shadow", "shadow_key") for va in rows]
    return [len(rows), sum(s in ("clean", "diverged") for s in sh), sh.count("clean"), sum(good(va, "replace", "replace_key") == "clean" for va in rows)]


def hand_refs():
    """{va: 'tested' | 'ported'} from the provenance comments of the hand-written modules"""
    tested = {t.stem[len("test_"):] for t in (REPO / "tests").glob("test_*.c")}
    out = {}
    for p in sorted(SRC.rglob("*.[ch]")):
        if P3 in p.parents:
            continue
        for m in re.finditer(r"FUN_([0-9a-fA-F]{6,8})", p.read_text(errors="replace")):
            va = int(m.group(1), 16)
            out[va] = "tested" if p.stem in tested else out.get(va, "ported")
    return out


def gather():
    """→ (functions {va: row}, other binaries {label: [n, bytes]}, what is carried over, counts of voided verdicts)"""
    old = json.loads(LEDGER_JSON.read_text()) if LEDGER_JSON.exists() else {}
    before = {int(f[0], 16): dict(zip(old.get("columns", []), f)) for f in old.get("functions", []) if isinstance(f, list)}
    ex, gen = export("p3"), generated()
    ev, hand = evidence.load(), hand_refs()
    carried = []
    if ex is None:
        if not before:
            return None
        ex = {va: (r["size"], r["name"], r["state"] != "no tree") for va, r in before.items()}
        other = old["other"]
        carried.append("the universe (no IDA export here)")
    else:
        other = {"tail": [0, 0]}
        for va, (size, _, _) in ex.items():
            if va >= ENGINE_HI:
                other["tail"][0] += 1
                other["tail"][1] += size
        for t, _ in DLLS:
            d = export(t)
            if d is not None:
                other[t] = [len(d), sum(v[0] for v in d.values())] + (dll_counts(t, ev) or old.get("other", {}).get(t, [])[2:])
            elif t in old.get("other", {}):
                other[t] = old["other"][t]
    if gen is None:
        carried.append("emitted / held back and the keys (no src/p3 here)")
    notcode = {int(l.split("\t")[0], 16) for l in (REPO / "kb" / "notcode.tsv").read_text().splitlines() if l[:1] in "0123456789"}
    names = {int(r["va"], 16): r for r in tsv(REPO / "kb" / "names.tsv")}
    this = {int(r["va"], 16) for r in tsv(REPO / "kb" / "this.tsv")}
    voided = collections.Counter()
    funcs = {}
    for va, (size, idaname, tree) in ex.items():
        if va >= ENGINE_HI or va in notcode:
            continue
        if gen:
            state = gen[0].get(va) or ("held back" if tree else "no tree")
            key = gen[1].get(va, "")
        else:
            state = before.get(va, {}).get("state", "unknown")
            key = before.get(va, {}).get("key", "")
        n, e = names.get(va), ev.get(va, {})
        r = {"va": va, "name": (n or {}).get("name") or idaname, "size": size, "state": state, "key": key,
             "reached": e.get("reached", ""), "hand": hand.get(va, ""), "class": "",
             "doc": "".join(c for c, on in (("n", n), ("d", n and n.get("doc")), ("t", va in this)) if on)}
        for col, kc in (("shadow", "shadow_key"), ("replace", "replace_key"), ("emu", "emu_key")):
            good = bool(e.get(col)) and bool(key) and e.get(kc) == key
            r[col] = e[col] if good else ""
            if e.get(col) and not good:
                voided[col] += 1
        if r["shadow"] == "diverged":
            r["class"] = e.get("class", "")
        funcs[va] = r
    return funcs, other, carried, voided


def front_block() -> str:
    """docs/FRONT.md between its FRONT:BEGIN / FRONT:END markers — the one hand-edited status block."""
    p = DOCS / "FRONT.md"
    if not p.exists():
        return "_(docs/FRONT.md missing)_"
    t = p.read_text()
    m = re.search(r"<!-- FRONT:BEGIN -->\n(.*?)<!-- FRONT:END -->", t, re.S)
    return (m.group(1) if m else t).strip()


def emitted(r):
    return r["state"] in ("emitted", "manual")


MEASURES = [                  # label, predicate
    ("engine functions", lambda r: True),
    ("emitted as C", emitted),
    ("held back: retail's code runs", lambda r: r["state"] == "held back"),
    ("no syntax tree from the decompiler", lambda r: r["state"] == "no tree"),
    ("reached by the corpus (retail coverage)", lambda r: str(r["reached"]) not in ("", "0")),
    ("compared with retail in shadow", lambda r: r["shadow"] in ("clean", "diverged")),
    ("… clean", lambda r: r["shadow"] == "clean"),
    ("… diverged", lambda r: r["shadow"] == "diverged"),
    ("reached in shadow, never compared", lambda r: r["shadow"] == "never"),
    ("clean under replace", lambda r: r["replace"] == "clean"),
    ("passes in the emulator (lockstep)", lambda r: r["emu"] == "pass"),
    ("mismatches in the emulator", lambda r: r["emu"] == "mismatch"),
    ("unsupported by the emulator", lambda r: r["emu"] == "unsupported"),
    ("named in kb/", lambda r: "n" in r["doc"]),
    ("with a doc line", lambda r: "d" in r["doc"]),
    ("`this` typed", lambda r: "t" in r["doc"]),
]


def measure(rows, pred):
    s = [r for r in rows if pred(r)]
    return len(s), sum(r["size"] for r in s)


def table(funcs):
    rows = list(funcs.values())
    total = sum(r["size"] for r in rows) or 1
    out = ["| | functions | code bytes | of the bytes |", "|---|---:|---:|---:|"]
    for label, pred in MEASURES:
        n, b = measure(rows, pred)
        out.append("| %s | %d | %s | %.1f %% |" % (label, n, f"{b:,}", 100.0 * b / total))
    return "\n".join(out)


def notes(funcs, carried, voided):
    out = []
    if carried:
        out.append("Not available in this checkout, carried over from the last ledger: %s." % "; ".join(carried))
    untrapped = sum(str(r["reached"]) == "" for r in funcs.values())
    out.append("Coverage did not trap %d of these functions (they are newer than its list): they count as not reached." % untrapped)
    out.append("A verdict counts only for the C that exists now. Left out because the C changed since: shadow %d, replace %d, emulator %d."
               % (voided["shadow"], voided["replace"], voided["emu"]))
    if not any(r["replace"] for r in funcs.values()):
        out.append("No passing `corpus --check --port replace:all` batch is on record yet.")
    return "\n\n".join(out)


def others(other):
    out = ["| other code (not in the numbers above) | %s |" % " | ".join(DLL_COLS), "|---|" + "---:|" * len(DLL_COLS),
           "| static MFC / STL / CRT tail of the exe (from 0x%x) | %d | %s | | | | |" % (ENGINE_HI, other["tail"][0], f"{other['tail'][1]:,}")]
    for t, label in DLLS:
        if t in other:
            more = (other[t][2:] + [""] * 4)[:4]
            out.append("| %s | %d | %s | %s |" % (label, other[t][0], f"{other[t][1]:,}", " | ".join(map(str, more))))
    return "\n".join(out)


def render_status(funcs, other, carried, voided):
    rows = list(funcs.values())
    total = sum(r["size"] for r in rows) or 1
    pick = dict(MEASURES)
    em, cl, dv, rp, lk = (measure(rows, pick[k]) for k in
                          ("emitted as C", "… clean", "… diverged", "clean under replace", "passes in the emulator (lockstep)"))
    head = ("**Emitted: %d of %d engine functions. Clean in shadow: %d (%.1f %% of the code bytes), diverged: %d. "
            "Clean under replace: %d. Passing in the emulator: %d (%.1f %%).**"
            % (em[0], len(rows), cl[0], 100.0 * cl[1] / total, dv[0], rp[0], lk[0], 100.0 * lk[1] / total))
    hand = collections.Counter(r["hand"] for r in rows if r["hand"])
    return f"""# OpenMare — status at a glance

> **DERIVED FILE** — `python3 tools/gen_port_ledger.py` (the pre-commit hook runs it). Do not edit.

{head}

## The generated port (`Patrician3.exe`, engine = below 0x{ENGINE_HI:x})

Emitted and checked are different numbers. Shadow: the port is compared with retail call by call. Replace: it runs instead
of retail and the scenario ends like retail. Emulator: it matches retail's machine code on made-up states.

{table(funcs)}

{notes(funcs, carried, voided)}

{others(other)}

Hand-written modules in `src/`: {sum(hand.values())} engine functions referenced ({hand["tested"]} in a module with a host test):
hand-written, verified where `rhost.py` has a hook, superseded function by function.

## Current front

{front_block()}

## Where to read next

- [`plans/mass-port.md`](plans/mass-port.md) — the plan of record.
- [`AGENT-WORKFLOW.md`](AGENT-WORKFLOW.md) — the porting loop.
- [`port-ledger.md`](port-ledger.md) — these numbers by module, the diverging and held-back functions.
- [`PROGRESS.md`](PROGRESS.md) — dated narrative, newest at the top.
- [`findings/INDEX.md`](findings/INDEX.md) — subsystem writeups; [`game/README.md`](game/README.md) — the game itself.
"""


def render_md(funcs, other, carried, voided):
    mods = [(int(r["va_start"], 16), int(r["va_end"], 16), r["module"]) for r in tsv(REPO / "kb" / "modules.tsv")]
    by = collections.OrderedDict()
    for lo, hi, m in mods:
        rows = [r for va, r in funcs.items() if lo <= va < hi]
        if rows:
            by[m] = rows
    pick = dict(MEASURES)
    cols = [("fns", "engine functions"), ("emitted", "emitted as C"), ("held", "held back: retail's code runs"),
            ("reached", "reached by the corpus (retail coverage)"), ("compared", "compared with retail in shadow"),
            ("clean", "… clean"), ("diverged", "… diverged"), ("replace", "clean under replace"),
            ("emu", "passes in the emulator (lockstep)"), ("named", "named in kb/"), ("doc", "with a doc line"), ("this", "`this` typed")]
    out = ["# OpenMare — port ledger", "",
           "> **DERIVED FILE** — `python3 tools/gen_port_ledger.py`. Headline: [`STATUS.md`](STATUS.md). Per function:",
           "> `port-ledger.json`; the recorded verdicts and their keys: `port-evidence.tsv`.", "",
           table(funcs), "", notes(funcs, carried, voided), "", others(other), "",
           "## By module (`kb/modules.tsv`)", "",
           "Counts of functions; KB = code bytes / 1000.", "",
           "| module | KB | " + " | ".join(c for c, _ in cols) + " |",
           "|---|---:|" + "---:|" * len(cols)]
    for m, rows in by.items():
        out.append("| %s | %.0f | %s |" % (m, sum(r["size"] for r in rows) / 1000,
                                           " | ".join(str(measure(rows, pick[k])[0]) for _, k in cols)))
    mod_of = {r["va"]: m for m, rows in by.items() for r in rows}
    div = [r for va, r in sorted(funcs.items()) if r["shadow"] == "diverged"]
    out += ["", "## Diverged in shadow (%d)" % len(div), "", "| va | function | module | class |", "|---|---|---|---|"]
    out += ["| %x | %s | %s | %s |" % (r["va"], r["name"], mod_of.get(r["va"], ""), r["class"]) for r in div]
    held = [r for va, r in sorted(funcs.items()) if r["state"] in ("held back", "no tree")]
    out += ["", "## Not emitted (%d)" % len(held), "", "| va | function | module | why |", "|---|---|---|---|"]
    out += ["| %x | %s | %s | %s |" % (r["va"], r["name"], mod_of.get(r["va"], ""), r["state"]) for r in held]
    return "\n".join(out) + "\n"


def render_json(funcs, other):
    head = {"_generated_by": "tools/gen_port_ledger.py", "_note": "DERIVED FILE, do not edit",
            "other": other, "columns": COLS}
    lines = []
    for va in sorted(funcs):
        r = dict(funcs[va], va="%x" % va)
        lines.append(json.dumps([r[c] for c in COLS]))
    return json.dumps(head)[:-1] + ', "functions": [\n' + ",\n".join(lines) + "\n]}\n"


def render_readme(funcs):
    """README.md with the table between its STATUS markers written again"""
    rows = list(funcs.values())
    total = sum(r["size"] for r in rows) or 1
    pick = dict(MEASURES)
    m = lambda k: measure(rows, pick[k])
    of = lambda nb: "%s of %s (%.1f %% of the code)" % (f"{nb[0]:,}", f"{len(rows):,}", 100.0 * nb[1] / total)
    bad, no, ok = (m(k)[0] for k in ("mismatches in the emulator", "unsupported by the emulator", "passes in the emulator (lockstep)"))
    games = len(list((REPO / "tests" / "scenarios").glob("*/trace.jsonl")))
    lines = ["| | |", "|---|---|",
             "| engine functions translated to C | %s |" % of(m("emitted as C")),
             "| run beside the original on the same data in recorded games, always equal | %s; %d differ |" % (of(m("… clean")), m("… diverged")[0]),
             "| equal to the original's machine code in an emulator, on made-up data | %s of %s |" % (f"{ok:,}", f"{ok + bad + no:,}"),
             "| recorded games used as tests: same frames, random numbers and pixels as the original | %d |" % games,
             "| functions with a name and an explanation in `kb/` | %s |" % of(m("with a doc line"))]
    text = README.read_text()
    new, n = re.subn(r"(<!-- STATUS:BEGIN[^\n]*-->\n).*?(<!-- STATUS:END -->)", lambda g: g[1] + "\n".join(lines) + "\n" + g[2], text, flags=re.S)
    if n != 1:
        print("gen_port_ledger: README.md has no STATUS markers; left as it is", file=sys.stderr)
    return new


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true", help="exit 3 if the pages on disk differ from a fresh generation")
    args = ap.parse_args()
    got = gather()
    if got is None:
        print("gen_port_ledger: no IDA export and no committed ledger — derived docs NOT regenerated", file=sys.stderr)
        return 0
    funcs, other, carried, voided = got
    if carried:
        print("gen_port_ledger: carried over from the committed ledger: " + "; ".join(carried), file=sys.stderr)
    out = {LEDGER_JSON: render_json(funcs, other), LEDGER_MD: render_md(funcs, other, carried, voided),
           STATUS_MD: render_status(funcs, other, carried, voided), README: render_readme(funcs)}
    if args.check:
        stale = [p.name for p, txt in out.items() if not p.exists() or p.read_text() != txt]
        if stale:
            print(f"port ledger stale: {', '.join(stale)} (run: python3 tools/gen_port_ledger.py)", file=sys.stderr)
            return 3
        print("port ledger up to date")
        return 0
    for path, txt in out.items():
        path.write_text(txt)
    n = collections.Counter(r["state"] for r in funcs.values())
    print(f"wrote {', '.join(p.name for p in out)}: {len(funcs)} engine functions, {dict(n)}, "
          f"shadow {dict(collections.Counter(r['shadow'] for r in funcs.values() if r['shadow']))}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
