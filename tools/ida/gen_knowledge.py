#!/usr/bin/env python3
"""gen_knowledge.py — the repo's RE knowledge as an IDA "knowledge pack" (JSON) for
tools/ida/om_ida_export.py (kb=...).

  python3 tools/ida/gen_knowledge.py -o knowledge.p3.json [--target p3|sgl]

Sources, strongest last (a later source overrides an earlier one at the same VA):
  1. GLOBALS below: engine globals established in docs/findings (cite the finding).
  2. PORT   src/*.c + src/*.h provenance: a C function whose doc comment (the comment block right
     above its prototype or definition) names exactly one `FUN_<va>` → that C name. A VA claimed
     by two different port functions is skipped.
Every applied name keeps the VA suffix so grep-by-address still works. The Ghidra-era names in
docs/findings are leads, not evidence: only port provenance (code that exists) is applied.
"""
import argparse
import json
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC = os.path.join(ROOT, "src")
RANGES = {"p3": (0x400000, 0x6f9000), "sgl": (0x05000000, 0x050a8000)}

# Established engine globals: va -> (name, C type or None, finding that proves it)
GLOBALS = {
    0x006de4a0: ("g_game_world", None, "findings/game-world-tick.md: GAME_WORLD"),
    0x006bbc28: ("g_sgl_import_table", None, "findings/sgl-renderer.md: 180 x {slot*, name[64]}"),
    0x006dccf8: ("g_frame_total_ms", None, "findings/determinism.md §3: var_total_ms"),
    0x006dccf0: ("g_frame_last_elapsed_ms", None, "findings/determinism.md §3"),
}


def sanitize(s):
    return re.sub(r"[^A-Za-z0-9_]", "_", s.replace("::", "__"))


def port_names():
    """VA -> port C function name, from the doc comment block directly above a prototype /
    definition (one FUN_ in the block = a claim)"""
    decl = re.compile(r"^(?:static\s+|extern\s+|inline\s+)*[A-Za-z_][\w\s\*]*?\b([a-z_][a-z0-9_]*)\s*\(")
    fun = re.compile(r"\bFUN_([0-9a-fA-F]{8})\b")
    claims = {}
    if not os.path.isdir(SRC):
        return {}
    for fn in sorted(os.listdir(SRC)):
        if not fn.endswith((".c", ".h")):
            continue
        comment, in_c = [], False
        for line in open(os.path.join(SRC, fn), encoding="utf-8", errors="replace"):
            s = line.strip()
            if in_c or s.startswith(("/*", "//")):
                comment.append(s)
                in_c = in_c or (s.startswith("/*") and "*/" not in s)
                if in_c and "*/" in s:
                    in_c = False
                continue
            m = decl.match(line) if not line[:1].isspace() else None
            if m and comment and not m.group(1).endswith("_t") and \
                    m.group(1) not in ("if", "while", "for", "switch", "return", "sizeof"):
                vas = set(fun.findall(" ".join(comment)))
                if len(vas) == 1:
                    claims.setdefault(int(vas.pop(), 16), set()).add(m.group(1))
            if s:
                comment = []
    return {va: next(iter(n)) for va, n in claims.items() if len(n) == 1}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-o", "--out", required=True)
    ap.add_argument("--target", default="p3", choices=list(RANGES) + ["archiver", "aim", "vto"])
    a = ap.parse_args()
    lo, hi = RANGES.get(a.target, (0, 0))
    names, cmts, gtypes = {}, {}, {}
    for va, (nm, ty, why) in GLOBALS.items():
        if lo <= va < hi:
            names[va], cmts[va] = nm, why
            if ty:
                gtypes[va] = ty
    n_port = 0
    for va, nm in port_names().items():
        if lo <= va < hi:
            names[va] = "%s_%X" % (sanitize(nm), va)
            cmts[va] = "port: src/ %s" % nm
            n_port += 1
    kb = {"names": {"%x" % k: v for k, v in sorted(names.items())},
          "cmts": {"%x" % k: v for k, v in sorted(cmts.items())},
          "gtypes": {"%x" % k: v for k, v in sorted(gtypes.items())},
          "protos": {}, "decls": ""}
    with open(a.out, "w", encoding="utf-8") as f:
        json.dump(kb, f, indent=0)
    print("knowledge[%s]: %d names (%d port provenance), %d comments, %d typed globals -> %s" % (
        a.target, len(names), n_port, len(cmts), len(gtypes), a.out))


if __name__ == "__main__":
    main()
