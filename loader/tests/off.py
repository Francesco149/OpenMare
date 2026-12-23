#!/usr/bin/env python3
"""off.py: the loader with everything switched off leaves the game as it was.  The recorded games (tests/scenarios) with the loader's winmm.dll inside
rhost (rhost.py --attach), against pure retail in the same batch of the same build, on bunker (or wine).  Cases:

  a  [display] fps = 50, pace_clock = game, no mods: status, frame, random numbers, state, pictures and every file written are equal
     (a state hash that alone differs passes if the end dumps differ only in addresses of the host's memory)
  b  the same with the mods of loader/examples: equal too, and the mods ran
  c  [dev] host-ui = on (the settings pages): random numbers equal; files equal but for the heap addresses that the game writes into its saves (its
     buttons are objects on the game's heap, so the state's hash differs); pictures equal outside the loader's text and two buttons on 800x600 screens
  d  ten games at fps = 200, four turns for one (--turn-ms 5 --sim-rng): they end as the same games do without the loader at that pace, and write the same
     files (pictures: end_*.png of the runs kept).  The control is not the game at 50 turns: a picture that is no turn (loading) shifts the scaled input

  off.py [--cases a,b,c,d] [--only RE] [--target bunker|wine] [-j N] [--keep]
Exit 0 = every case passed.  The runs that did not pass stay, with summary.txt; the others are deleted.  Needs what rhost.py needs, and src/p3."""
import argparse
import filecmp
import io
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools", "rhost"))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import memcap  # noqa: E402
import rhost  # noqa: E402
import rhs  # noqa: E402

DLL = os.path.join(ROOT, "build", "loader", "winmm.dll")
# what the loader draws with its pages (800x600): "OpenMare x.y" on the title, the button "Enhancements" in the options screen (menu, running game)
MASKS = ["18,572,128,20", "133,430,152,39", "292,542,152,39"]
INI = "[display]\nfps = {}\npace_clock = game\n"
TEN = ["rh-newgame", "rd-views-survey", "rd-sweep-menus", "rd-sweep-town-windows", "rd-sweep-ships-map", "rd-battle-manual", "rd-town-raid-manual",
       "rd-save-load", "rd-tavern-people", "rd-storm"]
# bytes retail copies from its stack without ever setting them, which hold what ran there before: with mods, their Lua.  Scenario -> the heap words.
UNSET = {"rd-sweep-town-windows": {"2074c9ac"}}     # ui_dialog_parchment_open@0x41d9b0 keeps the whole 32-byte request (rep movsd at 0x41da05)
KEYS = ("status", "reason", "frame", "vclock", "rng", "state_sem", "state_cmp", "fb")
BAD_LOG = re.compile(r"error|switched off|not the bytes|\bhook [0-9a-f]+:|hooks: no|no import|does nothing|too much|Lua:|no memory", re.I)


def build():
    """the loader and its examples; the generated C that rhost.exe is built with (rhost.py builds that itself)"""
    r = subprocess.run(["nix", "develop", "--command", "make", "-C", "loader", "-j8", "all", "examples"], cwd=ROOT, capture_output=True, text=True)
    if r.returncode:
        raise SystemExit((r.stdout + r.stderr)[-4000:])
    if not os.path.exists(os.path.join(ROOT, "src", "p3", "port_rows.inc")):
        subprocess.run([sys.executable, os.path.join(ROOT, "tools", "port", "emit.py")], check=True, stdout=subprocess.DEVNULL)


def loader_folder(tmp, case):
    """→ the `openmare` folder of a case"""
    d = os.path.join(tmp, case)
    os.makedirs(d)
    open(os.path.join(d, "settings.ini"), "w").write(INI.format(200 if case == "d" else 50) + ("[dev]\nhost-ui = on\n" if case == "c" else ""))
    if case == "b":
        shutil.copytree(os.path.join(ROOT, "loader", "examples", "almanac"), os.path.join(d, "mods", "almanac"))
        shutil.copytree(os.path.join(ROOT, "build", "loader", "native-hello"), os.path.join(d, "mods", "native-hello"))
    return d


def batch(opt, runs, tag, attach=None, extra="", **kw):
    a = argparse.Namespace(target=opt.target, jobs=opt.jobs, wine_timeout=3 * 3600, fb_hash=True, extra=extra,
                           attach=DLL if attach else None, attach_dir=attach, **kw)
    _, bdir, res, out = rhost.run_batch(a, runs, tag, fetch=("rhost.log",))
    return bdir, res


def lzss(a):
    """a save file (docs/findings/save-game-format.md "Compression")"""
    n = struct.unpack_from("<i", a)[0]
    if n <= 0:
        return a[4:4 - n]
    bits, have, at, out = 0, 0, 4, bytearray()

    def get(k):
        nonlocal bits, have, at
        while have < k:
            bits |= int.from_bytes(a[at:at + 4], "little") << have
            have, at = have + 32, at + 4
        v = bits & ((1 << k) - 1)
        bits, have = bits >> k, have - k
        return v
    while len(out) < (n & 0x3fffffff):
        if not get(1):
            out.append(get(8))
            continue
        t = get(3)
        d = (2 << t) - 1 + get(t + 1)
        length, e = 2, 2
        while True:
            v = get(e)
            length += v
            if v != (1 << e) - 1:
                break
            e += 1
        for _ in range(length):
            out.append(out[-d])
    return bytes(out)


def heap_only(a, b):
    """two saves → the number of dwords that differ if each is an address in rhost's heap on both sides, else None"""
    a, b = lzss(a), lzss(b)
    if len(a) != len(b):
        return None
    i, n = 0, 0
    for k in (i for i in range(len(a)) if a[i] != b[i]):
        if k < i:
            continue
        for s in range(max(i, k - 3), k + 1):
            x, y = a[s:s + 4], b[s:s + 4]
            if len(x) == len(y) == 4 and 0x20 <= x[3] < 0x30 and 0x20 <= y[3] < 0x30 and abs(struct.unpack("<I", x)[0] - struct.unpack("<I", y)[0]) < 0x100000:
                i, n = s + 4, n + 1
                break
        else:
            return None
    return n


def files(d):
    return sorted(os.path.relpath(os.path.join(p, f), d) for p, _, fs in os.walk(d) for f in fs)


def disk_diff(ref, run, heap_ok):
    """what the two runs left on their disks → (what differs, the number of heap addresses in saves)"""
    a, b = files(ref), files(run)
    if a != b:
        return f"other files: {sorted(set(a) ^ set(b))}", 0
    addresses = 0
    for f in a:
        x, y = os.path.join(ref, f), os.path.join(run, f)
        if filecmp.cmp(x, y, shallow=False):
            continue
        n = heap_only(open(x, "rb").read(), open(y, "rb").read()) if heap_ok and f.lower().endswith((".pat", ".pst")) else None
        if n is None:
            return f"file {f} differs", addresses
        addresses += n
    return "", addresses


def fb_diff(ref, run):
    """→ (frames whose picture differs, what is wrong with them)"""
    n, bad = 0, []
    with open(ref) as A, open(run) as B:
        for x, y in zip(A, B):
            (f, all_a, m_a, size), (g, all_b, m_b, size_b) = x.split(), y.split()
            if f != g or size != size_b:
                return n, f"frame {f}/{g}: {size} and {size_b}"
            if all_a != all_b:
                n += 1
                if m_a != m_b or size != "800x600":
                    bad.append(int(f))
        if A.read(1) or B.read(1):
            return n, "not the same number of pictures"
    return n, f"{len(bad)} frames differ elsewhere, the first {bad[:5]}" if bad else ""


def log_of(rdir):
    try:
        return open(os.path.join(rdir, "loader", "openmare", "openmare.log"), errors="replace").read()
    except OSError:
        return ""


def loader_ran(rdir, mods, turns):
    log = log_of(rdir)
    wrong = [l for l in log.splitlines() if BAD_LOG.search(l)]
    if "start: called by a host" not in log or "the first frame" not in log:
        return "the loader did not run"
    if wrong:
        return "log: " + " | ".join(wrong[:3])
    if mods:                                             # "mods: N frames": once per turn of the main loop, as in the game
        m = re.search(r"mods: (\d+) frames", log)
        if not m or int(m[1]) < 0.9 * int(turns) or (int(turns) > 600 and "[native-hello]" not in log):
            return f"the mods did not run every turn ({m[1] if m else 'no'} of {turns})"
    return ""


def compare(case, n, ref, ref_res, run, res):
    """→ (problem or "", note)"""
    r, x = res.get(n), ref_res.get(n)
    if not r or not x:
        return f"no result ({'; '.join(res.get(n + '#notes', []) or ref_res.get(n + '#notes', []))[:300]})", ""
    keys = [k for k in KEYS if r.get(k) != x.get(k) and not (case == "c" and k in ("state_sem", "state_cmp", "fb"))]
    problem = ", ".join(f"{k} {x.get(k)} -> {r.get(k)}" for k in keys)
    rdir = os.path.join(run, n)
    d, addresses = disk_diff(os.path.join(ref, n, "disk"), os.path.join(rdir, "disk"), case == "c")
    problem = "; ".join(filter(None, (problem, d, loader_ran(rdir, case == "b", r.get("iter", 0)))))
    note = []
    if case == "c":
        frames, p = fb_diff(os.path.join(ref, n, "fb.txt"), os.path.join(rdir, "fb.txt"))
        problem = "; ".join(filter(None, (problem, p)))
        note.append(f"{frames} pictures differ in the rectangles, {addresses} heap addresses in saves, state_sem {'equal' if r.get('state_sem') == x.get('state_sem') else 'other'}")
    return problem, " ".join(note)


def host_words(opt, tmp, case, names):
    """state hashes that differ and nothing else: both runs again with their end dumps → {scenario: note} for those where every word that differs
    is one that says nothing about the game (rhs.py RESIDUE), an address of the host's memory on both sides (the DLL moves what lies behind it) or,
    with mods, one of UNSET"""
    runs = [(n, *rhost.scenario_inputs(n)) for n in names]
    a, _ = batch(opt, runs, "off-wref", extra="--dump-at end")
    b, _ = batch(opt, runs, f"off-w{case}", attach=os.path.join(tmp, case), extra="--dump-at end")
    out = {}
    for n in names:
        dumps = [os.path.join(d, n, "state_end.rhs") for d in (a, b)]
        if not all(map(os.path.exists, dumps)):
            continue
        said = io.StringIO()
        rhs.diff(*dumps, 100, out=said)                  # prints the words that could matter
        said = said.getvalue()
        kinds = dict((k, int(v)) for k, v in re.findall(r"([a-z-]+(?:\([a-z]+\))?)=(\d+)", said.split("\n  ")[0]))
        words = set(re.findall(r"^  ([0-9a-f]{8}) ", said, re.M))
        allowed = set(rhs.RESIDUE) | {"ext-ptr(both)"} | ({"value"} if case == "b" else set())
        if "layout differs" not in said and kinds and set(kinds) <= allowed and words <= UNSET.get(n, set()):
            out[n] = f"state: {kinds.get('ext-ptr(both)', 0)} word(s) holding a host address and {len(words)} holding a byte retail never set differ, else equal"
    shutil.rmtree(a)
    shutil.rmtree(b)
    return out


def scaled(tmp, name, k):
    """the scenario with k turns for each one → its trace"""
    tr, save = rhost.scenario_inputs(name)
    p = os.path.join(tmp, f"{name}.jsonl")
    with open(tr) as f, open(p, "w") as o:
        for line in f:
            if line.startswith("{"):
                e = json.loads(line)
                if "frame" in e:
                    e["frame"] *= k
                if save and "savefile" in e:
                    e["savefile"] = save
                line = json.dumps(e) + "\n"
            o.write(line)
    return (name, p, save)


def case_d(opt, tmp, names):
    runs = [scaled(tmp, n, 4) for n in names]
    rdir, rres = batch(opt, runs, "off-dref", extra="--turn-ms 5 --sim-rng", shot_at="end")
    bdir, res = batch(opt, runs, "off-d200", attach=loader_folder(tmp, "d"), extra="--turn-ms 5 --sim-rng", shot_at="end")
    rows = []
    for n in names:
        r, x = res.get(n, {}), rres.get(n, {})
        problem = loader_ran(os.path.join(bdir, n), False, 0)
        if r.get("status") != "ok" or r.get("complete") != x.get("complete") or r.get("reason") != x.get("reason"):
            problem = f"status {r.get('status')} {r.get('reason')} complete={r.get('complete')} {'; '.join(res.get(n + '#notes', []))[:300]}"
        elif "pace: 200 turns per second" not in log_of(os.path.join(bdir, n)):
            problem = "not at 200 turns"
        other = sorted(set(files(os.path.join(rdir, n, "disk"))) ^ set(files(os.path.join(bdir, n, "disk"))))
        problem = "; ".join(filter(None, (problem, f"other files written: {other}" if other else "")))
        note = f"pictures {x.get('frame')} / {r.get('frame')}, game ms {x.get('vclock')} / {r.get('vclock')}"
        rows.append((n, problem, note))
    return rows, [rdir, bdir]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--cases", default="a,b,c,d")
    ap.add_argument("--only", help="scenarios (regular expression)")
    ap.add_argument("--target", choices=("bunker", "wine"), default="bunker")
    ap.add_argument("-j", "--jobs", type=int, default=8)
    ap.add_argument("--keep", action="store_true", help="keep the runs that passed too")
    opt = ap.parse_args()
    cases = opt.cases.split(",")
    memcap.hard(4000)
    build()
    names = rhost.all_scenarios(opt.only)
    tmp = tempfile.mkdtemp(prefix="om-off-")
    failed, summary = 0, []
    masks = " ".join(f"--fb-mask {m}" for m in MASKS)
    ref = ref_res = None
    seen = 0
    todo, dirs = [c for c in cases if c in "abc"], []
    if todo:
        runs = [(n, *rhost.scenario_inputs(n)) for n in names]
        ref, ref_res = batch(opt, runs, "off-ref", extra=f"--fb-log {masks}")
        dirs.append(ref)
        for n in names:                                  # pure retail itself: what every host has in common with expected.json
            e = json.load(open(os.path.join(rhost.SCEN, n, "expected.json")))
            got = ref_res.get(n, {})
            bad = [k for k in ("status", "frame", "rng") if got.get(k) != e.get(k)]
            if bad:
                summary.append(f"ref {n}: pure retail differs from expected.json in {', '.join(bad)}")
                failed += 1
        summary.append(f"reference: {len(names)} scenarios, {sum(1 for n in names if ref_res.get(n, {}).get('status') == 'ok')} ran")
    for c in todo:
        run, res = batch(opt, runs, f"off-{c}", attach=loader_folder(tmp, c), extra=f"--fb-log {masks}")
        rows = [(n, *compare(c, n, ref, ref_res, run, res)) for n in names]
        odd = [n for n, p, _ in rows if p and c != "c" and re.fullmatch(r"state_(sem|cmp) \w+ -> \w+(, state_cmp \w+ -> \w+)?", p)]
        if odd:
            why = host_words(opt, tmp, c, odd)
            rows = [(n, "", why[n]) if n in why else (n, p, note) for n, p, note in rows]
            summary += [f"  {n}: passed, {why[n]}" for n in odd if n in why]
        bad = [r for r in rows if r[1]]
        failed += len(bad)
        summary.append(f"case {c}: {len(rows) - len(bad)}/{len(rows)} passed")
        summary += [f"  {n}: {p}  {note}" for n, p, note in bad]
        if c == "c":
            summary.append(f"  state_sem other than retail's in {sum('state_sem other' in r[2] for r in rows)} (the buttons on the game's heap)")
        open(os.path.join(run, "cases.tsv"), "w").write("".join(f"{n}\t{p or 'PASS'}\t{note}\n" for n, p, note in rows))
        print("\n".join(summary[seen:]), flush=True)
        seen = len(summary)
        dirs.append(run)
        if not (bad or opt.keep):
            shutil.rmtree(run)
            dirs.remove(run)
    if "d" in cases:
        ten = [n for n in TEN if n in names]
        rows, ds = case_d(opt, tmp, ten)
        bad = [r for r in rows if r[1]]
        failed += len(bad)
        summary.append(f"case d: {len(rows) - len(bad)}/{len(rows)} passed")
        summary += [f"  {n}: {p or 'ok'}  ({note})" for n, p, note in rows]
        dirs += ds
    shutil.rmtree(tmp, ignore_errors=True)
    if not (failed or opt.keep) and ref:
        shutil.rmtree(ref, ignore_errors=True)
        dirs.remove(ref)
    summary.append(f"{'PASS' if not failed else 'FAIL'}" + (f"; kept: {' '.join(dirs)}" if dirs else ""))
    out = os.path.join(rhost.EPHE, "loader-off.txt")
    open(out, "w").write("\n".join(summary) + "\n")
    print("\n".join(summary[seen:]) + f"\n({out})")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
