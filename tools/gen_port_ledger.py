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
    "M2 in-game render — live 0.town terrain+vegetation renders in the drop-in "
    "(--render-town) at 1280x1024, with the static in-game UI frame chrome "
    "(42px top bar + right 284px panel, terrain clipped to the map viewport); "
    "user-confirmed terrain layout AND chrome placement 1:1 (pm28). Most of the "
    "dynamic panel widgets are ALSO done now (pm38-46, found stale-vs-ROADMAP.md "
    "pm73): top-bar text/coin/hourglass, tool-button row, detail square+lip+shadow, "
    "minimap terrain+frame are ported and several user-confirmed (findings/"
    "ingame-ui-frame.md, ingame-minimap.md). Genuinely open in that area: the "
    "minimap's sim markers + viewport-box generalization + its bevel's alpha-mode "
    "upgrade (deferred pending human re-confirm, not unilateral). The sim-object "
    "render layer (buildings/ships/NPCs, pm58-66) is RE-AUDITED (pm74): host "
    "suite 837/837, and a fresh visual check confirms it renders correctly "
    "post-565-fix (buildings/creatures/shadows/terrain all composite right at "
    "888 depth) — see ROADMAP.md M2. It's a baked-snapshot replay of one "
    "town-load capture, not a live sim; the real remaining scope there is M3's "
    "tick (below), not the render layer itself. M3's tick mechanism was fully "
    "mapped pm75-77 (GAME_WORLD @0x006DE4A0, fixed-address struct, ticked by "
    "FUN_00530e80 through a generic per-'Operation' dispatcher, self-enqueued "
    "by a fixed-timestep accumulator FUN_00546620 — findings/game-world-tick.md, "
    "quirks #57/#58) and its CORE IS NOW PORTED (pm78): src/worldtick.{c,h} — "
    "gameworld_t/static_operations_t structs, the accumulator, and the catch-up "
    "loop (8-way per-tick stagger, day/week boundaries, treasury clamp), all "
    "host-tested (72 checks) and calling the catch-up loop directly per frame "
    "instead of replicating retail's generic Operation queue. A byte-level "
    "re-read while porting corrected a doc bug (the treasury clamp is "
    "success-path-only, not either-exit) and found an unrelated 'AUTO' "
    "heartbeat riding the same enqueue call, deliberately not ported — quirk "
    "#59. The tick's absolute epoch (pm78's open question) is RESOLVED and "
    "WIRED LIVE (pm79): GAME_WORLD.tick's ~125.7M start is the Single-Game "
    "settings dialog's STARTJAHR default (1345, a GetPrivateProfileIntA "
    "fallback in FUN_00497130 — quirk #60), confirmed three independent ways "
    "with zero discrepancy. main.c now seeds gameworld_t/static_operations_t "
    "and flips ticking_enabled on the moment Start reaches SCREEN_INGAME, and "
    "calls worldtick_step() once per frame from there — confirmed live "
    "against the port's own mingw32 build (steady ~468ms/tick, correct "
    "cap-clamp on the first catch-up, no drift, no crash), not just host "
    "tests. The full case-0 (once/day) quartet is now shaped out "
    "(pm80-83): FUN_0054de90 (daily merchant walk) cross-confirmed "
    "GAME_WORLD+0xa/+0x78 as the merchant count/array (exact match vs "
    "p3-lib's get_merchant, quirk #61) but isn't port-ready (no merchant "
    "data model exists yet); FUN_005310d0 (tick->calendar) is fully RE'd "
    "AND PORTED (quirk #62) — gameworld_date_from_tick() replaces "
    "worldrender.c's hardcoded TOPBAR_DATE, so the in-game top-bar date "
    "is genuinely live for the first time (verified byte-identical at "
    "the new-game tick, no regression, pushed to the llm-feed). "
    "FUN_005315c0 (monthly-per-town + daily/weekly-per-office walk, "
    "pm82) shaped out the same way — not port-ready either (no "
    "town/office data model), but every GAME_WORLD offset it touches "
    "matched p3-lib exactly (+0x8 offices_count, +0x68 towns array, "
    "+0x74 offices array), resolving the long-flagged entity_count/"
    "town_count naming discrepancy: GAME_WORLD+0x10 is confirmed the "
    "town count, renamed throughout (quirk #63). FUN_00535450 (pm83, "
    "quirk #64) closes out the quartet: a 40-town/16-day rolling history "
    "plus an 8-slot merchant office-presence tracker (per-town 'days with "
    "no office' counters), and its own FUN_00530400 callee cross-confirms "
    "the +0x74/+0x8 offices fields a second, independent way. FUN_00535450's "
    "own callee FUN_00535630 (pm84, quirk #65) is shaped too: a proximity-"
    "decay + 15-ceiling saturation pass over the merchant-tracker buffer, "
    "closing pm83's 'why 15, not 0' baseline mystery and turning up a new, "
    "p3-lib-unconfirmed GAME_WORLD+0x6c inter-town byte matrix (no producer "
    "located yet). pm85 pivoted off the now-exhausted case-0 quartet to the "
    "every-tick block: FUN_00633a90 (quirk #66) is a tiny per-town "
    "sub-object lifecycle wrapper (tick/keep-alive/free), but its real "
    "work is one level down in FUN_006281f0 (6713 bytes, ~12x the tick "
    "dispatcher itself, deliberately deferred as its own future target) "
    "and it surfaced a second, p3-lib-unconfirmed per-town array at "
    "0x6df270. pm86 shaped FUN_006127c0 ('Class11 tick', quirk #67) too: "
    "p3-lib independently hooks this exact call site but its own inferred "
    "name for the callee ('calculate_game_time') doesn't survive a "
    "byte-level read — it's a countdown-timer-list GC plus a UI-readiness "
    "gate through a fourth new singleton, DAT_006cbb10 (unidentified). "
    "Bonus: confirmed FUN_00535740 (quirk #59) builds a blank Operation "
    "record, cross-matched against p3-lib's own layout. pm87 shaped "
    "FUN_0052d7d0 (case 4, quirk #68) too: a 15-slot GAME_WORLD sub-array "
    "at +0xb10 that, independently, starts on the exact byte quirk #64's "
    "SUBOBJ ends on (0xe8+0xa28=0xb10) — two sub-object sizes derived in "
    "different sessions from unrelated call sites, agreeing to the byte. "
    "Each slot sums a per-town field across all towns into a type-scaled "
    "growth/decay pair and sweeps a tick-expiring linked list, optionally "
    "notifying the UI through a fifth new singleton, DAT_006e5558. Bonus: "
    "fixed a doc-only imprecision in the FUN_00530e80 pseudocode (the "
    "case-1/3/4/6/7 guards mask tick&0xff before shifting — worldtick.h's "
    "own dispatch comment already had this right). pm88 shaped "
    "FUN_006349f0 (case 7's second callee, quirk #69) too: a single "
    "confirmed call site (r2 /r) proves it can never run for town "
    "indices 32+, even though GAME_WORLD supports up to 40 — a retail "
    "dispatch gap, not a port bug. The callee itself touches six prior "
    "findings in one function (FUN_00633a90's slot+0x8, the first-ever "
    "*read* of GAME_WORLD's day-of-month/year fields, a third receiver "
    "for the blank-Operation helper, a second use of FUN_0052d7d0's own "
    "town+0x2d4 field, the recurring elided-this-pointer Ghidra gap, and "
    "a same-category anti-clustering scan) before enqueueing a real "
    "Operation — opcode 0x8e, not in p3-lib's enum — through the "
    "already-identified INSERT_INTO_PENDING_OPERATIONS helper. Next "
    "front: RE'ing FUN_006281f0 (a multi-session effort) or a cheaper "
    "case-1/3/6/7 callee instead, or building a runtime data model — "
    "five are now missing: merchant/town/office (blocks FUN_0054de90/"
    "FUN_005315c0/FUN_00535450/FUN_00535630/FUN_0052d7d0's town+0x2d4 "
    "sum), the 0x6df270 array + its embedded-Operation header (blocks "
    "FUN_00633a90/FUN_006349f0), whatever FUN_006127c0's two mechanisms "
    "need, FUN_0052d7d0's own 15-slot array + tick-expiring list, and "
    "FUN_006349f0's DAT_006ddbc0 category table. pm89 surface-"
    "characterized FUN_0051ba10 (case 3/7's shared callee, 927 bytes, "
    "quirk #70) rather than fully shaping it — ~23 unread callees put it "
    "in FUN_006281f0's league, not a quick follow-up. One clean confirmed "
    "find: a per-town harbor ice-season flag (GAME_WORLD's month byte, "
    "Nov-Jan) that independently corroborates ROADMAP.md's pre-existing, "
    "unrelated-session citation of FUN_004e4984 as 'ice/sailing-season' "
    "logic. Also reuses FUN_006349f0's exact closing gate (GAME_WORLD+"
    "0x8a/DAT_006df31c), reinforcing it as a general sim-live check. Next "
    "front: FUN_006281f0, FUN_0051ba10, or FUN_004f7bb0 (all three now "
    "real multi-session efforts, not quick follow-ups). pm90 surface-"
    "characterized FUN_004f7bb0 (case 1/6, 2470B, quirk #71) too — same "
    "deferred-callees discipline, but the real find was a documentation "
    "correction: engine-quirks.md's 2026-05-29-survey struct-stride "
    "cheat sheet had 'merchant/ship records (via 0x530400)' at stride "
    "0x650 the whole time, even though this campaign had ALREADY "
    "byte-confirmed FUN_00530400 as the offices accessor (0x44c stride) "
    "three separate times (quirks #63/#64, and again inside pm89's own "
    "FUN_0051ba10). Took a fourth, unrelated function calling a neighbor "
    "of the REAL merchant accessor (FUN_005303c0, quirk #61) to notice "
    "the mismatch — corrected in place, two more rows flagged suspect "
    "but not re-derived. Next front: FUN_006281f0/FUN_0051ba10/"
    "FUN_004f7bb0 (three deep-dive candidates now) or the two remaining "
    "untouched every-tick callees (FUN_004d85c0/FUN_00613da0/"
    "FUN_00506720), or building a runtime data model — see the findings "
    "doc's port plan."
)
CURRENT_BLOCKER = (
    "None hard-blocking. The port-wide 565 is FIXED (pm70): windowed mode now "
    "passes sgl_InitScreen fullscreen=1 so the GOG wrapper hands the SGL a 32-bit "
    "DirectDraw surface — in-game grab 100%->1.0% 565-sig (retail 0.9%), menu "
    "content 0.4%; --sgl-coop-windowed reverts (findings/render-565-quantization.md). "
    "Open items: human visual re-confirm of the 888 frames + a centered VISIBLE "
    "window is deferred (fix verified headless via grab + ddsurf probe); the water "
    "palette loads desaturated gray vs retail teal (pm68b, top fidelity item) — "
    "pm72/pm73 exonerated the ENTIRE per-tile draw path (asset, constant-color "
    "modulate, CPU clear, blit dispatch case, and the case-12 kernel body all "
    "checked faithful — water statically proven to dispatch the identical case "
    "land uses); pm74 found the terrain offscreen is a REUSED resource slot "
    "(shares a heap object with a never-identified 516x558 lock one frame "
    "earlier) and ruled out a stale per-surface palette-pointer leak from that "
    "reuse (findings/water-desaturation.md), so the tint must be a pass outside "
    "the bake's per-tile loop or "
    "a global ambient/weather modulate, still unlocated (findings/"
    "water-desaturation.md); the dynamic panel widgets are MOSTLY ported, see "
    "Phase above (corrects this line's old 'unported' claim, found stale pm73); "
    "the worldcam centre->scroll derivation lands row 44 vs live 48 (col "
    "matches), so framing is hardcoded to live town-0."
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
