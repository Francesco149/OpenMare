#!/usr/bin/env python3
"""Generate a derived port ledger for OpenMare.

The ledger maps every engine function (from the Ghidra export
``docs/decompiled/functions.csv`` — the decompile of ``Patrician3.exe``) to its
port status, derived purely from artifacts already in the tree, so it is
regenerated, never hand-maintained, and cannot drift:

  status     source of truth
  ------     ---------------
  tested     the VA appears as FUN_<va> in a src/ file whose module has a
             matching tests/test_<stem>.c  (port + host-suite coverage)
  ported     the VA appears as FUN_<va> in a src/ comment/provenance header
             but the module has no host test yet
  unported   present in the engine but never referenced from src/

OpenMare ports (and the analysis headers in src/) carry the Ghidra
``FUN_<va>`` token in a provenance comment (e.g. ``glcfg.c — port of retail's
FUN_004bc010``).  That token is the single machine-readable signal this
generator keys on (mirrors the openrecet / OpenLords2 sibling ledgers).

--- Two things that make OpenMare's denominator different from OpenLords2's ---

1. **Drop-in, not full reimpl.**  OpenMare links the host's CRT / MSVCP60 /
   MFC42 the same way retail does (see PLAN.md §2-3), so the long boilerplate
   tail of the function table (everything at/above ``ENGINE_PROPER_HI``, the
   CRT+STL+MFC region) is *never going to be ported* — it is linked.  We report
   both the full count and an "engine-proper" subset count (functions below
   that line) so ``% touched`` is not crushed by ~5k library functions we will
   never translate.

2. **Two binaries.**  The renderer lives in a separate DLL (``ddraw_Dll.dll``,
   the SGL engine — Ghidra project ``openmare-sgl``).  Its functions are at
   ``0x05xxxxxx`` and are NOT in this table (which is ``Patrician3.exe`` only,
   ImageBase 0x00400000).  src/ references to ``FUN_05xxxxxx`` therefore land in
   the ledger's ``orphan_refs`` bucket, split out as ``sgl_dll`` so they read as
   "RE'd in the other binary", not noise.

Outputs (all under docs/, all git-tracked — they contain no vendor bytes):
  docs/port-ledger.json   full per-VA map (machine-readable)
  docs/port-ledger.md     human-readable summary table + per-status VA lists
  docs/STATUS.md          60-second headline: counts, %, current phase, blocker

Run from the repo root:  python3 tools/gen_port_ledger.py
Add --check to fail (exit 3) if the on-disk ledger is stale (for the pre-commit
hook): it regenerates into memory and diffs against what's committed.
"""

from __future__ import annotations

import argparse
import csv
import json
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SRC = REPO / "src"
TESTS = REPO / "tests"
FUNCTIONS_CSV = REPO / "docs" / "decompiled" / "functions.csv"

LEDGER_JSON = REPO / "docs" / "port-ledger.json"
LEDGER_MD = REPO / "docs" / "port-ledger.md"
STATUS_MD = REPO / "docs" / "STATUS.md"

# Functions at/above this VA are the statically-linked CRT + MSVCP60 STL + MFC
# template/boilerplate tail (~5k functions).  The drop-in links these like
# retail rather than porting them, so they inflate the denominator without
# being real port targets.  The histogram (tools/gen_port_ledger.py was seeded
# from `functions.csv`) shows the band 0x630000+ jumps to 347/516/1919/2261
# functions per 0x10000 — that step is the library wall.  Keep this honest: it
# is a heuristic boundary, documented in STATUS, not ground truth.
ENGINE_PROPER_HI = 0x630000

# Kept out of band so STATUS stays a 60-second read.  Edit these two strings
# when the active front moves; everything else is derived.
CURRENT_PHASE = (
    "M3 world-tick RE campaign. (M2 render state: live 0.town terrain + "
    "vegetation + full in-game UI chrome and most dynamic panel widgets render "
    "in the drop-in at 1280x1024, user-confirmed 1:1; the sim-object layer "
    "(buildings/ships/NPCs) is RE-audited and composites correctly at 888 "
    "depth, but it replays a baked snapshot of one town-load capture, not a "
    "live sim — see ROADMAP.md M2, findings/ingame-ui-frame.md, "
    "ingame-minimap.md, ingame-sim-objects.md.) The tick core is PORTED and "
    "WIRED LIVE: src/worldtick.{c,h} implements GAME_WORLD (@0x006DE4A0), the "
    "fixed-timestep accumulator, and the catch-up loop (host-tested); main.c "
    "seeds it and steps it once per frame from SCREEN_INGAME, verified live "
    "in the mingw32 build (~468ms/tick, correct catch-up clamp). "
    "gameworld_date_from_tick() drives a genuinely live top-bar date "
    "(STARTJAHR 1345 epoch, quirk #60/#62). Full story: "
    "findings/game-world-tick.md, quirks #57-#71. Dispatcher-callee coverage "
    "(pm80-90): the case-0 daily quartet is fully shaped, and every "
    "case-1/3/4/6/7 callee now has at least a surface characterization; none "
    "of the unported ones are port-ready because five runtime data models are "
    "still missing (merchant/town/office arrays; the 0x6df270 per-town array; "
    "FUN_006127c0's timer-list + DAT_006cbb10 singleton; FUN_0052d7d0's "
    "+0xb10 15-slot array + tick-expiring list; FUN_006349f0's DAT_006ddbc0 "
    "category table; plus pm91's ship/convoy + ship-view records). "
    "FUN_00613da0 and FUN_004d85c0 are fully shaped (pm91/pm92, quirks "
    "#72/#73): the every-tick ship-view sub-tick interpolator (p3-lib "
    "ships/convoy layout confirmed byte-exact, resolving the cheat-sheet's "
    "suspect DAT_006dd7a4 row) and the scheduled-task queue pump (the "
    "engine's generic run-X-at-tick-T timer wheel, ~46-handler opcode table "
    "mapped). EVERY every-tick callee is now shaped (pm95): FUN_00506720 is "
    "the ship/convoy state machine + the every-8th-tick storm tick — storms "
    "are stationary, ships wear 1 HP per 4 ticks at sea (quirks #77/#78, "
    "findings/ships-convoys.md); the SHIPS container/ship/convoy layouts are "
    "byte-complete, making ships the best-specified missing data model. Next "
    "front, in rough order of appeal: (a) DONE (pm95b + pm98): src/ships.{c,h} "
    "— the at-sea core (alloc/order-list/speed/storms/movement) plus the "
    "cargo/load slice (ship_reweigh/add_cargo/mark_dirty); (b) FUN_00502110 "
    "(2271B, convoy movement — the "
    "last big at-sea black box); (c) map FUN_00535760's synced-action opcode "
    "table 0x0-0xc0 (five opcodes seen enqueued from the SHIPS tick: 0, 3, "
    "8, 0x16, 0x22); (d) small timer-wheel opcode handlers "
    "(0x4db330-0x4ecf64 band; opcode 0xd done, pm93/quirk #74); (e) the "
    "three standing deep-dive candidates FUN_006281f0 (6713B) / "
    "FUN_0051ba10 (927B) / FUN_004f7bb0 (2470B); (f) trace a singleton's "
    "class (DAT_006cbb10 / DAT_006e5558 / DAT_006cc3e8) — see the port plan "
    "in findings/game-world-tick.md. GAMEPLAY-TRACE campaign (pm96-97, the "
    "user's course change: drive the port from the trading loop): the "
    "trade window opens (Space, CTradeParchment, findings/trade-window.md) "
    "and the TOWN TRADE-PRICE MODEL is fully RE'd and PORTED — "
    "src/economy.{c,h} (FUN_0052e1d0 sell / FUN_0052e430 buy: gold = "
    "base_price[good] * integral of a piecewise-linear multiplier over the "
    "stock the trade moves; 20-good tables dumped; quirks #79/#80; "
    "host-tested), the engine's universal price oracle (25+39 call sites). "
    "The buy/sell TRANSACTION is now PORTED too (pm98): src/trade_op.{c,h} "
    "(op-1 sell FUN_00537340 / op-2 buy FUN_00537450) composes the price "
    "oracle + the new SHIPS cargo/load slice (ship_reweigh/add_cargo/"
    "mark_dirty = FUN_005182b0/517fe0/517770, x87-verified) + "
    "econ_solve_affordable (FUN_0052f3e0, the buy-price inverse-solver) over "
    "MINIMAL merchant (gold/embargo) and econ_town_t views, with seams for "
    "the town-side reputation bookkeeping (0x4f8690/0x4f8840); host-tested "
    "(quirks #81/#82). The standing M3 blocker narrows to the FULL runtime "
    "records — the 0x9f8 town + 0x650 merchant + a live SHIPS array + a "
    "world-load deserializer to populate the views these ports read — plus "
    "the op-queue that dispatches the transaction and the tick callees' "
    "remaining data models. That deserializer path is now ENTERED (pm108, "
    "findings/save-game-format.md): the load-save chain (FUN_004335b0 -> "
    "header FUN_00547be0 -> loader FUN_005476e0 -> the .pat/.pst record "
    "deserializers FUN_00549f40/FUN_0054da60) is mapped, and its KEYSTONE — "
    "the bitstream-LZSS container codec every save member (and every .rou) is "
    "packed with, FUN_006387e0 — is PORTED (src/savegame.{c,h}, quirk #90, "
    "host-tested vs the shipped missav\\* scenarios, the deterministic save "
    "fixtures a fresh RNG-seeded game can't provide). Next: port the record "
    "sub-deserializers (first FUN_0052fb60, the towns/economy block) over "
    "economy-records.md's field maps, decompressed-fixture-validated — the "
    "live economy data the ported trade loop finally reads. THAT WHOLE CHAIN "
    "LANDED (pm108-110): the .pat main state deserializes end-to-end "
    "(src/worldsave.{c,h}, quirks #90-#95) and worldstate.{c,h} maps it onto "
    "the runtime views, so --load-missav N boots the drop-in from a shipped "
    "mission scenario. And the tick now SIMULATES that loaded state, not just "
    "ticks the clock: the case-0 daily quartet's ECONOMY (FUN_005315c0 + 4 "
    "callees, src/econ_tick.{c,h}, pm111 quirk #96 — office income accrues to "
    "merchants) and its OFFICE-PRESENCE TRACKER (FUN_00535450 + FUN_00535630, "
    "src/mtrack.{c,h}, pm112 quirk #97 — per-(merchant,town) days-absent "
    "counters + a 16-day town history, over the loaded SUBOBJ/matrix) are both "
    "PORTED and wired live (worldtick_hooks_t) over missav\\1.pat; two of the "
    "four daily callees now run on real loaded records (fn_005310d0 date is a "
    "third, standalone). Remaining case-0 callee: FUN_0054de90 (the merchant "
    "news/logbook walk — still black-box sub-callees). Next: diff a mission "
    "day field-by-field vs a retail frida capture (the determinism goal; needs "
    "the capture), or wire the trade window's price rows to the loaded "
    "econ_town_t (the visible half). HARNESS ACTION-API + TRADE VALIDATION "
    "(pm115-118, the user's course change — drive gameplay by submitting engine "
    "ops, not pixel-clicking): the submit_op primitive pokes a 0x14-byte synced "
    "Operation and dispatches it through FUN_00535760 (pm116, verified via a "
    "single-session dispatch observer), and thin `trade` wrappers over it now "
    "cross-check the PORTED trade slice against the LIVE engine byte-for-byte. "
    "ALL SIX trade opcodes are now live-validated: office 0x58/0x59 + ship "
    "0x01/0x02 (pm117) and convoy 0x19/0x1a (pm118 — via a faithful moored "
    "player convoy created with the engine's own lone-ship wrapper FUN_005062f0), "
    "covering every price-curve/clamp/solver path incl. the office/ship 64-bit "
    "econ_solve_affordable AND the convoy-unique inline 32-bit shrink (quirk "
    "#83). tools/xcheck/ is the standing harness (findings/engine-actions.md)."
)
CURRENT_BLOCKER = (
    "None hard-blocking. Top fidelity item: the water palette loads "
    "desaturated gray vs retail teal (pm68b) — the entire per-tile draw path "
    "is exonerated (asset, modulate, clear, blit dispatch, kernel body; plus "
    "the terrain-offscreen resource-slot reuse ruled out, pm72-74), so the "
    "tint must be a pass outside the bake's per-tile loop or a global "
    "ambient/weather modulate, still unlocated "
    "(findings/water-desaturation.md). Awaiting human eyes (deferred, not "
    "forgotten): visual re-confirm of the post-565-fix 888 frames in a "
    "centered visible window (fix verified headless — "
    "findings/render-565-quantization.md), and the minimap's sim markers + "
    "viewport-box generalization + bevel alpha-mode upgrade. Known deliberate "
    "gap: the worldcam centre->scroll derivation lands row 44 vs live 48 "
    "(col matches), so framing is hardcoded to live town-0."
)

FUN_RE = re.compile(r"FUN_([0-9a-fA-F]{6,8})")


def load_engine_functions() -> dict[int, dict]:
    """All engine functions from the Ghidra export, keyed by entry VA."""
    funcs: dict[int, dict] = {}
    with FUNCTIONS_CSV.open() as fh:
        for row in csv.DictReader(fh):
            try:
                va = int(row["entry"], 16)
            except (KeyError, ValueError):
                continue
            funcs[va] = {
                "name": row.get("name", ""),
                "size": int(row.get("size") or 0),
                "is_thunk": (row.get("is_thunk") == "true"),
            }
    return funcs


def tested_modules() -> set[str]:
    """src module stems that have a matching tests/test_<stem>.c."""
    stems = set()
    for t in TESTS.glob("test_*.c"):
        stems.add(t.stem[len("test_"):])
    return stems


def scan_src(tested: set[str]) -> dict[int, dict]:
    """Map each FUN_<va> referenced in src/ to the files that reference it and
    whether any of those files is a test-covered module."""
    refs: dict[int, set[str]] = {}
    for path in sorted(SRC.rglob("*.c")) + sorted(SRC.rglob("*.h")):
        rel = str(path.relative_to(REPO))
        text = path.read_text(errors="replace")
        for m in FUN_RE.finditer(text):
            refs.setdefault(int(m.group(1), 16), set()).add(rel)
    out: dict[int, dict] = {}
    for va, files in refs.items():
        is_tested = any(Path(f).stem in tested for f in files)
        out[va] = {"src": sorted(files), "tested": is_tested}
    return out


def classify(funcs, refs):
    """Assign one status per engine VA, plus collect 'ported but not an engine
    function' VAs (SGL-DLL targets at 0x05xxxxxx or sub-helper labels)."""
    entries: dict[int, dict] = {}
    known = set(funcs)
    for va, info in funcs.items():
        ref = refs.get(va)
        if ref is None:
            status, files = "unported", []
        elif ref["tested"]:
            status, files = "tested", ref["src"]
        else:
            status, files = "ported", ref["src"]
        entries[va] = {
            "va": f"0x{va:06x}",
            "name": info["name"],
            "size": info["size"],
            "is_thunk": info["is_thunk"],
            "status": status,
            "src": files,
        }
    orphans = sorted(set(refs) - known)
    # Split orphans: 0x05xxxxxx are the SGL DLL (ddraw_Dll.dll), a separate
    # Ghidra project — RE'd, just not in *this* function table.
    orphan_split = {
        "sgl_dll": [f"0x{va:06x}" for va in orphans if 0x05000000 <= va < 0x06000000],
        "other": [f"0x{va:06x}" for va in orphans
                  if not (0x05000000 <= va < 0x06000000)],
    }
    return entries, orphans, orphan_split


def summarize(entries, funcs, orphans):
    real = {va: e for va, e in entries.items() if not e["is_thunk"]}
    proper = {va: e for va, e in real.items() if va < ENGINE_PROPER_HI}
    by = lambda s: sum(1 for e in real.values() if e["status"] == s)
    by_proper = lambda s: sum(1 for e in proper.values() if e["status"] == s)
    counts = {
        "engine_functions_total": len(funcs),
        "non_thunk_functions": len(real),
        "engine_proper_functions": len(proper),
        "library_tail_functions": len(real) - len(proper),
        "tested": by("tested"),
        "ported": by("ported"),
        "unported": by("unported"),
        "orphan_refs_not_in_function_table": len(orphans),
    }
    touched = counts["tested"] + counts["ported"]
    counts["touched"] = touched
    # Headline % is against engine-proper (below the CRT/MFC wall): the drop-in
    # links the library tail, so it isn't a port target.
    proper_touched = by_proper("tested") + by_proper("ported")
    counts["pct_touched"] = round(100.0 * proper_touched / max(1, len(proper)), 1)
    counts["pct_tested"] = round(100.0 * by_proper("tested") / max(1, len(proper)), 1)
    counts["engine_proper_touched"] = proper_touched
    # Bytes-covered: a better progress signal than function count, since the
    # engine has a long tail of tiny leaves and a few huge drivers.  Bytes are
    # also measured over engine-proper.
    tot_bytes = sum(e["size"] for e in proper.values())
    touched_bytes = sum(e["size"] for e in proper.values() if e["status"] != "unported")
    counts["bytes_total"] = tot_bytes
    counts["bytes_touched"] = touched_bytes
    counts["pct_bytes_touched"] = round(100.0 * touched_bytes / max(1, tot_bytes), 1)
    return counts


def render_json(entries, orphans, orphan_split, counts) -> str:
    payload = {
        "_generated_by": "tools/gen_port_ledger.py",
        "_note": "DERIVED FILE — do not edit by hand; run the generator. "
                 "Output is a pure function of src/ + tests/ + functions.csv, "
                 "so it is idempotent (safe for a pre-commit --check).",
        "counts": counts,
        "orphan_refs": [f"0x{va:06x}" for va in orphans],
        "orphan_refs_by_kind": orphan_split,
        "functions": [entries[va] for va in sorted(entries)],
    }
    return json.dumps(payload, indent=1) + "\n"


def render_status(counts, orphan_split) -> str:
    c = counts
    bar_n = round(c["pct_touched"] / 5)  # 20-cell bar
    bar = "█" * bar_n + "░" * (20 - bar_n)
    n_sgl = len(orphan_split["sgl_dll"])
    return f"""# OpenMare — status at a glance

> **DERIVED FILE** — regenerate with `python3 tools/gen_port_ledger.py`
> (also auto-regenerated by the pre-commit hook). Headline numbers only;
> narrative lives in `PROGRESS.md`, durable RE in `findings/`, full map in
> `port-ledger.md`.

## Port coverage (engine-proper functions of `Patrician3.exe`)

```
{bar}  {c['pct_touched']}% touched   ({c['pct_tested']}% host-tested, {c['pct_bytes_touched']}% of code bytes)
```

| status      | count | what it means                                          |
|-------------|------:|--------------------------------------------------------|
| tested      | {c['tested']:>5} | ported + module covered by the host unit suite       |
| ported      | {c['ported']:>5} | reimplemented in src/, no host test for that module  |
| **touched** | **{c['touched']:>3}** | tested + ported (FUN_ provenance ref in src/)    |
| unported    | {c['unported']:>5} | exists in engine, never referenced from src/         |

**Denominator note (read this before judging the %):** the headline % is over
**engine-proper** functions — the **{c['engine_proper_functions']}** below
`0x{ENGINE_PROPER_HI:06x}`. The other **{c['library_tail_functions']}** functions are the
statically-linked CRT / MSVCP60 STL / MFC42 boilerplate tail; OpenMare is a
**drop-in** that *links* those like retail rather than porting them
(PLAN.md §2-3), so counting them would bury real progress under ~5k functions
we never translate. Full table is **{c['non_thunk_functions']}** non-thunk
functions (of {c['engine_functions_total']} incl. thunks).

Code-byte coverage ({c['pct_bytes_touched']}% of engine-proper bytes) is the truer progress
signal: the engine has a long tail of tiny leaf helpers, so function count
understates how much actual instruction volume is ported.

The renderer lives in a **separate binary** — `ddraw_Dll.dll` (the SGL engine,
Ghidra project `openmare-sgl`). Its functions are at `0x05xxxxxx` and are not in
this table; src/ references to them ({n_sgl} VAs) show under `orphan_refs_by_kind.sgl_dll`
in `port-ledger.json`. A separate ledger for the SGL DLL is a TODO once its
decompile is exported (see harness-roadmap.md).

## Current front

- **Phase:** {CURRENT_PHASE}
- **Top blocker:** {CURRENT_BLOCKER}

## Where to read next

- `STATUS.md` (this file) — 60-second orientation.
- `port-ledger.md` / `.json` — per-function port status (derived).
- `port-frontier.md` — what to port next: unported fns reachable from ported
  code, zero-dep leaves ranked (derived; `tools/gen_frontier.py`).
- `ROADMAP.md` — next milestones + subsystem map with difficulty / target module.
- `PROGRESS.md` — dated narrative changelog.
- `findings/INDEX.md` — map of subsystem RE writeups.
- `findings/engine-quirks.md` — the running quirk log (cite in commits).
- `harness-roadmap.md` — verification/tooling phases.
- `AGENT-WORKFLOW.md` — how to work on this repo (read at session start).
- `PLAN.md` — goal, constraints, phased roadmap.
"""


def render_md(entries, orphans, orphan_split, counts) -> str:
    c = counts
    lines = [
        "# OpenMare — port ledger",
        "",
        "> **DERIVED FILE** — regenerate with `python3 tools/gen_port_ledger.py`.",
        "> See `STATUS.md` for the headline.",
        "",
        "Per-engine-function port status, derived from `functions.csv` (universe)",
        "and `FUN_<va>` provenance references in `src/` (each port carries a",
        "`FUN_<va>` comment). A function is **tested** when its src module",
        "has a matching `tests/test_<stem>.c`. This is the answer to",
        "*\"is FUN_x done?\"* at a glance.",
        "",
        "## Summary",
        "",
        f"- engine-proper functions (below `0x{ENGINE_PROPER_HI:06x}`): "
        f"**{c['engine_proper_functions']}** — the real port universe",
        f"- library tail (CRT/STL/MFC, linked not ported): "
        f"{c['library_tail_functions']}",
        f"- non-thunk engine functions total: {c['non_thunk_functions']} "
        f"(of {c['engine_functions_total']} incl. thunks)",
        f"- touched: **{c['touched']}** "
        f"({c['pct_touched']}% of engine-proper) — "
        f"tested {c['tested']}, ported {c['ported']}",
        f"- code bytes touched: **{c['pct_bytes_touched']}%** "
        f"({c['bytes_touched']:,} / {c['bytes_total']:,} B of engine-proper)",
        f"- unported: **{c['unported']}**",
        f"- orphan refs in src/ not in this table: "
        f"{c['orphan_refs_not_in_function_table']} "
        f"({len(orphan_split['sgl_dll'])} are SGL-DLL `0x05*`, "
        f"{len(orphan_split['other'])} other)",
        "",
    ]
    real = [entries[va] for va in sorted(entries) if not entries[va]["is_thunk"]]
    for status, blurb in (
        ("tested", "ported + host unit suite"),
        ("ported", "reimplemented, no host test yet"),
    ):
        rows = [e for e in real if e["status"] == status]
        lines.append(f"## {status} ({len(rows)}) — {blurb}")
        lines.append("")
        lines.append("| VA | name | size | src |")
        lines.append("|----|------|-----:|-----|")
        for e in rows:
            src = ", ".join(Path(s).name for s in e["src"][:3])
            if len(e["src"]) > 3:
                src += f" (+{len(e['src']) - 3})"
            lines.append(f"| {e['va']} | {e['name']} | {e['size']} | {src} |")
        lines.append("")
    if orphan_split["sgl_dll"]:
        lines.append(f"## SGL-DLL refs ({len(orphan_split['sgl_dll'])}) — "
                     "RE'd in `ddraw_Dll.dll`, not in this table")
        lines.append("")
        lines.append("These `0x05xxxxxx` VAs are referenced from src/ but belong to the")
        lines.append("separate SGL renderer DLL (Ghidra project `openmare-sgl`). Listed")
        lines.append("here so they read as progress, not as dangling references.")
        lines.append("")
        lines.append("`" + " ".join(orphan_split["sgl_dll"]) + "`")
        lines.append("")
    return "\n".join(lines) + "\n"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--check", action="store_true",
                    help="exit 3 if on-disk ledger differs from a fresh gen")
    args = ap.parse_args()

    funcs = load_engine_functions()
    refs = scan_src(tested_modules())
    entries, orphans, orphan_split = classify(funcs, refs)
    counts = summarize(entries, funcs, orphans)

    out = {
        LEDGER_JSON: render_json(entries, orphans, orphan_split, counts),
        LEDGER_MD: render_md(entries, orphans, orphan_split, counts),
        STATUS_MD: render_status(counts, orphan_split),
    }

    if args.check:
        stale = [p.name for p, txt in out.items()
                 if not p.exists() or p.read_text() != txt]
        if stale:
            print(f"port ledger stale: {', '.join(stale)} "
                  f"(run: python3 tools/gen_port_ledger.py)", file=sys.stderr)
            return 3
        print("port ledger up to date")
        return 0

    for path, txt in out.items():
        path.write_text(txt)
    print(f"wrote {LEDGER_JSON.name}, {LEDGER_MD.name}, {STATUS_MD.name}")
    print(f"  {counts['touched']}/{counts['engine_proper_functions']} engine-proper "
          f"touched ({counts['pct_touched']}%), {counts['tested']} tested, "
          f"{counts['unported']} unported, "
          f"{counts['pct_bytes_touched']}% of code bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
