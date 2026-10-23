#!/usr/bin/env python3
"""Derive the *port frontier*: the unported engine functions that are already
reachable from ported code — i.e. the natural next chips.

Two artifacts already in the tree make this a pure derivation (no drift):

  - the IDA 9.4 export's functions_ida.tsv (tools/ida/ida.py export p3) — every
    function's callers / callees and FLIRT library flag.
  - docs/port-ledger.json — which VAs are already touched (run
    gen_port_ledger.py first; this script reads its output).

A function is on the **frontier** when it is unported + non-thunk + below the
CRT/MFC library wall and at least one *touched* (ported/tested) function calls
it. It is a **leaf** of the frontier when every function IT calls is already
ported (or in the library tail) — so it can be ported today with zero new
engine dependencies. Leaves, sorted by how many ported callers want them, are
the recommended porting order.

Because OpenMare's src/ is still a thin drop-in shell, the touched set — and
therefore the frontier — is small today; it grows as ports land. The value now
is that it answers "given what we've already touched, what's the immediate next
ring?" mechanically, instead of re-deriving it by eye each session.

Output (git-tracked, no vendor bytes):
  docs/port-frontier.md   ranked frontier table + leaf shortlist, by address band

Run:  python3 tools/gen_port_ledger.py && python3 tools/gen_frontier.py
"""

from __future__ import annotations

import json
import os
import re
import sys
from collections import defaultdict
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
IDA_DIR = Path(os.environ.get("OPENMARE_IDA_LOCAL", "/mnt/ephemeral/openmare/decompiled-ida"))
FUNCTIONS_TSV = IDA_DIR / "p3" / "functions_ida.tsv"
LEDGER_JSON = REPO / "docs" / "port-ledger.json"
OUT_MD = REPO / "docs" / "port-frontier.md"

# Matches gen_port_ledger.py — functions at/above this are the linked CRT/MFC
# tail, not port targets, so they don't count as unported dependencies.
ENGINE_PROPER_HI = 0x630000

FUN_RE = re.compile(r"FUN_([0-9a-fA-F]{6,8})")

# Address-band → subsystem labels, from the openmare-subsystem-survey workflow
# (2026-05-29; see ROADMAP.md "Subsystem map" for the full breakdown + VAs).
# Bands are approximate and group the table only; they don't assert ground truth.
BANDS = [
    (0x401000, 0x410000, "class ctors + arc CPR file-IO + adapter enum + screen renderers"),
    (0x410000, 0x420000, "city/cargo/route/Kontor UI + dialog/string formatting"),
    (0x420000, 0x430000, "CGameScreen + dialog dispatch + game init (0x42ecc0)"),
    (0x430000, 0x440000, "game-screen setup + frame logic + save/load + title->menu dispatch"),
    (0x440000, 0x450000, "menu/UI framework + AIL audio + NPC sim + pathfinding"),
    (0x450000, 0x460000, "harbor/convoy UI + scripting eval + viewport/dirty-rect + Miles"),
    (0x460000, 0x480000, "CWinApp/CMainFrame bootstrap + text render + sprite/blit + string pool"),
    (0x480000, 0x4a0000, "UI render dispatcher + unit sprite anim + fleet inventory overlay"),
    (0x4a0000, 0x4b0000, "screen dispatcher + world view + archive load + SGL thunks"),
    (0x4b0000, 0x4c0000, "main loop + frame limiter + SGL init + cfg (gl.cfg/P2.cfg) + arc loader"),
    (0x4c0000, 0x4e0000, "window/input init + vec/matrix math + sim economy + mem/list utils"),
    (0x4e0000, 0x510000, "contract bytecode VM + town economy + char mgmt + world tick + ships"),
    (0x510000, 0x560000, "settlement data + caravan logistics + diplomacy + building + naval ops"),
    (0x560000, 0x5c0000, "NPC AI + hex pathfinding + map tile render + melee"),
    (0x5c0000, 0x630000, "game-mechanics engine + town screens + sea battle + commodities"),
]


def band_of(va: int) -> str:
    for lo, hi, name in BANDS:
        if lo <= va < hi:
            return name
    return "other"


def main() -> int:
    if not FUNCTIONS_TSV.exists():
        print(f"gen_frontier: {FUNCTIONS_TSV} missing — run `python3 tools/ida/ida.py export p3`; "
              f"port-frontier.md NOT regenerated", file=sys.stderr)
        return 0
    funcs = {}
    callees: dict[int, set[int]] = defaultdict(set)
    callers: dict[int, set[int]] = defaultdict(set)
    with FUNCTIONS_TSV.open() as fh:
        next(fh)
        for line in fh:
            c = line.rstrip("\n").split("\t")
            va = int(c[0], 16)
            funcs[va] = {"name": c[2], "size": int(c[1] or 0),
                         "thunk": c[2].startswith("j_"), "lib": c[3] == "1"}
            for x in filter(None, c[7].split(",")):
                cv = int(x, 16)
                if cv != va:
                    callees[va].add(cv)
                    callers[cv].add(va)

    ledger = json.loads(LEDGER_JSON.read_text())
    touched = {int(e["va"], 16) for e in ledger["functions"] if e["status"] != "unported"}

    def is_thunkish(va: int, f: dict) -> bool:
        # FLIRT library code is linked, not ported. And the engine's import jump
        # table — the 6-byte `jmp dword [slot]` stubs into the SGL DLL, the
        # FUN_004bbXXX family documented in src/sgl.h — isn't tagged. A 6-byte
        # x86 function is a single `jmp`/`ret` stub with no portable body; the
        # port handles those structurally (it links the DLL), so they are not
        # port targets and must not pollute the frontier.
        return f["thunk"] or f["size"] <= 6 or f["lib"]

    def is_dep(c: int) -> bool:
        # A callee counts as an unported dependency only if it is an
        # engine-proper, non-thunk, untouched function with a real body.
        if c in touched or c >= ENGINE_PROPER_HI:
            return False
        f = funcs.get(c)
        if f is None or is_thunkish(c, f):
            return False
        return True

    rows = []
    for va, info in funcs.items():
        if is_thunkish(va, info) or va in touched or va >= ENGINE_PROPER_HI:
            continue
        pc = callers.get(va, set()) & touched
        if not pc:
            continue
        cs = callees.get(va, set())
        deps = [c for c in cs if is_dep(c)]
        rows.append({
            "va": va, "name": info["name"], "size": info["size"],
            "ported_callers": len(pc), "n_callees": len(cs),
            "unported_deps": len(deps),
            "leaf": not deps, "band": band_of(va),
        })

    rows.sort(key=lambda r: (-r["ported_callers"], r["size"]))
    leaves = [r for r in rows if r["leaf"]]

    L = []
    L.append("# OpenMare — port frontier (what to port next)")
    L.append("")
    L.append("> **DERIVED FILE** — `python3 tools/gen_port_ledger.py && "
             "python3 tools/gen_frontier.py`.")
    L.append("")
    L.append("The unported, non-thunk, engine-proper functions already **called "
             "by ported code** — the natural next chips. A **leaf** has all of its")
    L.append("own engine callees ported, so it can land today with zero new "
             "dependencies. Sorted by how many ported callers want it.")
    L.append("")
    L.append("OpenMare's src/ is still a thin drop-in shell, so this set is small "
             "today and grows as ports land. For the *forward* port path "
             "(WinMain → title → menu → campaign) that isn't yet reachable from")
    L.append("ported code, see `ROADMAP.md`.")
    L.append("")
    L.append(f"- frontier functions: **{len(rows)}**")
    L.append(f"- of those, zero-dependency **leaves: {len(leaves)}** "
             f"(recommended order below)")
    L.append("")
    L.append("## Leaf shortlist — portable today (top 40 by ported-caller count)")
    L.append("")
    L.append("| VA | size | ported callers | band |")
    L.append("|----|-----:|---------------:|------|")
    for r in leaves[:40]:
        L.append(f"| 0x{r['va']:06x} | {r['size']} | {r['ported_callers']} | {r['band']} |")
    if not leaves:
        L.append("| — | — | — | (none yet — touched set too small) |")
    L.append("")
    L.append("## Full frontier by address band")
    L.append("")
    by_band: dict[str, list] = defaultdict(list)
    for r in rows:
        by_band[r["band"]].append(r)
    for lo, hi, name in BANDS:
        br = by_band.get(name, [])
        if not br:
            continue
        L.append(f"### {name} ({len(br)})")
        L.append("")
        L.append("| VA | size | ported callers | unported deps | leaf |")
        L.append("|----|-----:|---------------:|--------------:|:----:|")
        for r in sorted(br, key=lambda r: (-r["ported_callers"], r["size"])):
            L.append(f"| 0x{r['va']:06x} | {r['size']} | {r['ported_callers']} | "
                     f"{r['unported_deps']} | {'✓' if r['leaf'] else ''} |")
        L.append("")

    OUT_MD.write_text("\n".join(L) + "\n")
    print(f"wrote {OUT_MD.relative_to(REPO)}: {len(rows)} frontier, {len(leaves)} leaves")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
