#!/usr/bin/env python3
"""rhost.py — driver for the in-process retail host (tools/rhost) on the Windows box.

  rhost.py build                          build build/rhost/rhost.exe (mingw)
  rhost.py stage                          upload om-rhost.exe + runner scripts + canonical configs to C:\\om-rhost
  rhost.py setup                          one-time: stage + install the runner task + copy the game data
  rhost.py boot [--frames N]              no input: boot → intro (stubbed) → main menu (smoke test)
  rhost.py run SCEN|TRACE.jsonl [..]      replay scenario(s) (tests/scenarios/<SCEN>/trace.jsonl)
  rhost.py det SCEN|boot [-n N] [--calibrate]   N runs, dump at end, diff (the determinism gate)
  rhost.py corpus [--only RE] [--check|--bless] every scenario; expected.json gate
  rhost.py verify [--only RE]             every scenario × every shadow hook → evidence table
  rhost.py oracle NAME|all [-n N]         retail's function called directly on N crafted inputs vs the port
  rhost.py record NAME [--save DIR|TGZ]   HUMAN PLAY on the Windows desktop (visible, realtime) → trace
  rhost.py coverage [SCEN..]              first-hit coverage of every IDA function (p3 + sgl)
  rhost.py diff A.rhs B.rhs               classify the differences between two dumps
  rhost.py prune [--hours H]              drop Windows run dirs older than H hours

Common opts: --frames N --seed S --hook SPEC --dump-at F,..|end --shot-at F,..|end --shot-every N
             --hash-every N --fb-hash --show -j J --extra "raw rhost args"
Windows: `ssh win` (OpenSSH, PowerShell) + the interactive-session queue runner `om-rhost-runner`
(C:\\om-rhost\\queue) — separate from the siblings' orc-/oss-/ol2-/de-rhost runners, so all can run
batches at the same time. The game window never appears on the desktop (rh_display.c) except in
`record` / `--show`. Results: /mnt/ephemeral/openmare/rhost-runs/<batch>/<run>/.
"""
import argparse
import datetime
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tarfile
import time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
HERE = os.path.join(ROOT, "tools", "rhost")
SCEN = os.path.join(ROOT, "tests", "scenarios")
BUILD = os.path.join(ROOT, "build", "rhost")
EPHE = os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare")
LOCAL_RUNS = os.environ.get("RHOST_RUNS", os.path.join(EPHE, "rhost-runs"))
IDA_DIR = os.environ.get("OPENMARE_IDA_LOCAL", os.path.join(EPHE, "decompiled-ida"))
WIN = os.environ.get("RHOST_WIN", "win")
WROOT = "C:\\om-rhost"
WEXE = os.environ.get("RHOST_WEXE", "om-rhost.exe")   # distinct process name from the siblings' rhost / oss- / ol2- / de-rhost
VOLATILE = os.path.join(HERE, "volatile.txt")
SSH_NOISE = re.compile(r"post-quantum|pq\.html|may need to be upgraded|store now, decrypt later")
# hooks every `verify` / `corpus --hybrid` exercises (rh_hooks.c rows)
VERIFY_HOOKS = ["econ_price_sell", "econ_price_buy", "econ_favour_decay"]
sys.path.insert(0, HERE)


def sh(cmd, check=True):
    r = subprocess.run(cmd, shell=isinstance(cmd, str), text=True)
    if check and r.returncode:
        raise SystemExit(f"command failed ({r.returncode}): {cmd}")
    return r


def ssh_win(ps, timeout=7200):
    r = subprocess.run(["ssh", "-o", "BatchMode=yes", WIN, ps], text=True, capture_output=True, timeout=timeout)
    err = "\n".join(l for l in r.stderr.splitlines() if not SSH_NOISE.search(l))
    if r.returncode != 0:
        raise SystemExit(f"ssh win failed ({r.returncode}): {ps[:300]}\n{err}")
    return r.stdout


def scp(src, dst, recursive=False, check=True):
    cmd = ["scp", "-q", "-o", "BatchMode=yes", "-o", "LogLevel=ERROR"] + (["-r"] if recursive else []) + [src, dst]
    r = subprocess.run(cmd, text=True, capture_output=True)
    if check and r.returncode != 0:
        raise SystemExit(f"scp failed: {' '.join(cmd)}\n{r.stderr}")
    return r.returncode == 0


def win_job(job_id, ps_path_win, timeout=14400):
    """run C:\\...\\x.ps1 in the INTERACTIVE session through the om-rhost queue runner"""
    q = WROOT + "\\queue"
    ps = (f"if (!(Get-ScheduledTask -TaskName om-rhost-runner -ErrorAction SilentlyContinue)) {{ 'NO RUNNER: rhost.py setup'; exit 3 }}; "
          f"Copy-Item '{ps_path_win}' '{q}\\{job_id}.tmp'; Move-Item '{q}\\{job_id}.tmp' '{q}\\{job_id}.job.ps1'; "
          f"while (!(Test-Path '{q}\\{job_id}.done')) {{ Start-Sleep -Milliseconds 200 }}; "
          f"Get-Content '{q}\\{job_id}.out'; Remove-Item '{q}\\{job_id}.*'")
    return ssh_win(ps, timeout=timeout)


def stop_batch(batch):
    """stop THIS batch's processes (our exe path + the batch id in the command line — never by name: the siblings'
    rhosts run on the same box), let the queue runner finish the job, and clear its queue files"""
    q = WROOT + "\\queue"
    ps = (f"Get-CimInstance Win32_Process | Where-Object {{ $_.ExecutablePath -eq '{WROOT}\\bin\\{WEXE}' -and "
          f"$_.CommandLine -like '*\\runs\\{batch}\\*' }} | ForEach-Object {{ Stop-Process -Id $_.ProcessId -Force; "
          f"\"stopped pid $($_.ProcessId)\" }}; Remove-Item '{q}\\{batch}.job.ps1' -ErrorAction SilentlyContinue; "
          f"$t = 0; while ((Test-Path '{q}\\{batch}.running.ps1') -and $t -lt 150) {{ Start-Sleep -Milliseconds 200; $t++ }}; "
          f"Remove-Item '{q}\\{batch}.*' -ErrorAction SilentlyContinue; 'queue clear'")
    return ssh_win(ps, timeout=120)


# ---------------------------------------------------------------- build/stage
def cmd_build(a=None):
    sh(["bash", os.path.join(HERE, "build.sh")])


def cmd_stage(a=None):
    ssh_win(f"New-Item -ItemType Directory -Force {WROOT}\\bin\\cfg,{WROOT}\\runs,{WROOT}\\queue,{WROOT}\\game | Out-Null; exit 0")
    scp(os.path.join(BUILD, "rhost.exe"), f"{WIN}:C:/om-rhost/bin/{WEXE}")
    for f in os.listdir(os.path.join(HERE, "cfg")):
        scp(os.path.join(HERE, "cfg", f), f"{WIN}:C:/om-rhost/bin/cfg/{f}")
    for f in ("runner.ps1", "install-runner.ps1", "stage-game.ps1"):
        scp(os.path.join(HERE, "win", f), f"{WIN}:C:/om-rhost/{f}")
    print("staged", BUILD, "->", WROOT)


def cmd_setup(a):
    cmd_build()
    cmd_stage()
    print(ssh_win(f"powershell -NoProfile -ExecutionPolicy Bypass -File {WROOT}\\install-runner.ps1"))
    print(ssh_win(f"powershell -NoProfile -ExecutionPolicy Bypass -File {WROOT}\\stage-game.ps1"))
    open(os.path.join(BUILD, ".staged"), "w").close()


def rhost_stale():
    exe = os.path.join(BUILD, "rhost.exe")
    if not os.path.exists(exe):
        return True
    t = os.path.getmtime(exe)
    return any(os.path.getmtime(os.path.join(HERE, f)) > t for f in os.listdir(HERE) if f.endswith((".c", ".h", ".sh", ".x"))) or \
        any(os.path.getmtime(os.path.join(ROOT, "src", f)) > t for f in os.listdir(os.path.join(ROOT, "src")) if f.endswith((".c", ".h")))


def ensure_staged():
    exe = os.path.join(BUILD, "rhost.exe")
    stamp = os.path.join(BUILD, ".staged")
    if rhost_stale():
        cmd_build()
    newest = max([os.path.getmtime(exe)] + [os.path.getmtime(os.path.join(HERE, d, f)) for d in ("win", "cfg")
                                            for f in os.listdir(os.path.join(HERE, d))])
    if not os.path.exists(stamp) or os.path.getmtime(stamp) < newest:
        cmd_stage()
        open(stamp, "w").close()


# ---------------------------------------------------------------- scenarios
def trace_meta(tr):
    meta = {}
    for line in open(tr):
        line = line.strip()
        if line.startswith("{") and '"meta"' in line:
            meta.update(json.loads(line)["meta"])
    return meta


def scenario_inputs(name):
    """→ (trace path, save dir/tgz or None)"""
    if name.endswith(".jsonl") and os.path.exists(name):
        tr = os.path.abspath(name)
        d = os.path.dirname(tr)
    else:
        d = os.path.join(SCEN, name)
        tr = os.path.join(d, "trace.jsonl")
    if not os.path.exists(tr):
        raise SystemExit(f"no trace: {tr}")
    save = None
    for line in open(tr):
        line = line.strip()
        if line.startswith("{") and '"savefile"' in line:
            ref = re.search(r'"savefile"\s*:\s*"([^"]*)"', line).group(1)
            save = None if ref == "@fresh" else os.path.normpath(os.path.join(d, ref))
    return tr, save


def stage_save(save, rdir):
    """a save = the game's save\\ dir: a directory or a .tar.gz of one → <rundir>\\save"""
    dst = os.path.join(rdir, "save")
    if os.path.isdir(save):
        shutil.copytree(save, dst)
    else:
        os.makedirs(dst)
        with tarfile.open(save) as t:
            t.extractall(dst, filter="data")


def rhost_args(a, run_win, trace_win):
    gd = f"{WROOT}\\game"
    args = ["--exe", f"{gd}\\Patrician3.exe", "--game", gd, "--run", run_win]
    if trace_win:
        args += ["--trace", trace_win]
    for k, flag in (("frames", "--frames"), ("seed", "--seed"), ("hook", "--hook"), ("dump_at", "--dump-at"),
                    ("hash_every", "--hash-every"), ("shot_at", "--shot-at"), ("shot_every", "--shot-every"),
                    ("log_every", "--log-every")):
        v = getattr(a, k, None)
        if v is not None and v != "":
            args += [flag, str(v)]
    if getattr(a, "fb_hash", False):
        args += ["--fb-hash"]
    if getattr(a, "coverage_file", None):
        args += ["--coverage", f"{run_win}\\coverage_in.txt"]
    if getattr(a, "show", False) is True:   # a visible window only on an explicit --show / record (never a stray truthy value)
        args += ["--show"]
    if getattr(a, "extra", None):
        args += shlex.split(a.extra)
    return args


def make_batch(a, runs, tag):
    """runs: list of (run_name, trace_path|None, save|None)"""
    batch = datetime.datetime.now().strftime("%Y%m%d-%H%M%S") + "-" + tag
    bdir = os.path.join(LOCAL_RUNS, batch)
    os.makedirs(bdir)
    lines = ["$ErrorActionPreference = 'Continue'", f"$J = {max(1, a.jobs)}", "$procs = @()"]
    names = []
    for name, trace, save, *over in runs:      # over: [hook spec] — a per-run --hook
        rdir = os.path.join(bdir, name)
        os.makedirs(rdir)
        if os.path.exists(VOLATILE):
            shutil.copy(VOLATILE, os.path.join(rdir, "volatile.txt"))
        if save:
            stage_save(save, rdir)
        run_win = f"{WROOT}\\runs\\{batch}\\{name}"
        trace_win = None
        if trace:
            shutil.copy(trace, os.path.join(rdir, "trace.jsonl"))
            trace_win = f"{run_win}\\trace.jsonl"
        if getattr(a, "coverage_file", None):
            shutil.copy(a.coverage_file, os.path.join(rdir, "coverage_in.txt"))
        saved_hook = getattr(a, "hook", None)
        if over:
            a.hook = over[0]
        args = rhost_args(a, run_win, trace_win)
        a.hook = saved_hook
        # the hook spec always through a file (empty for a pure run): the command line's length must not
        # differ between pure and hybrid runs (it lands in the CRT's heap)
        spec = ""
        if "--hook" in args:
            k = args.index("--hook")
            spec = args[k + 1]
            del args[k:k + 2]
        open(os.path.join(rdir, "hooks.txt"), "w").write(spec)
        args += ["--hook", f"@{run_win}\\hooks.txt"]
        open(os.path.join(rdir, "argv.json"), "w").write(json.dumps(args))
        ps_args = ",".join("'" + x.replace("'", "''") + "'" for x in args)
        lines.append(f"while (@($procs | Where-Object {{ !$_.HasExited }}).Count -ge $J) {{ Start-Sleep -Milliseconds 50 }}")
        lines.append(f"$procs += Start-Process -FilePath '{WROOT}\\bin\\{WEXE}' -ArgumentList @({ps_args}) -PassThru "
                     f"-WindowStyle Hidden -RedirectStandardOutput '{run_win}\\stdout.txt' -RedirectStandardError '{run_win}\\stderr.txt'")
        names.append(name)
    lines.append("$procs | ForEach-Object { $_.WaitForExit() }")
    for name in names:
        run_win = f"{WROOT}\\runs\\{batch}\\{name}"
        lines.append(f"Write-Output '=== {name}'")
        lines.append(f"if (Test-Path '{run_win}\\rhost.log') {{ Select-String -Path '{run_win}\\rhost.log' -Pattern 'RESULT|FATAL|DIVERGE|hook-result|oracle-result|MessageBox|STALL' | ForEach-Object {{ $_.Line }} }}")
        lines.append(f"if (Test-Path '{run_win}\\stderr.txt') {{ Get-Content '{run_win}\\stderr.txt' -TotalCount 5 }}")
    open(os.path.join(bdir, "go.ps1"), "w").write("\r\n".join(lines) + "\r\n")
    return batch, bdir


PRUNE_HOURS = float(os.environ.get("RHOST_PRUNE_HOURS", "12"))
_pruned = False


def prune(hours):
    """drop C:\\om-rhost\\runs\\* older than `hours` (record runs kept): every batch leaves its run dirs there"""
    ps = (f"$c = (Get-Date).AddHours(-{hours}); $n = 0; Get-ChildItem {WROOT}\\runs -Directory -ErrorAction SilentlyContinue | "
          f"Where-Object {{ $_.LastWriteTime -lt $c -and $_.Name -notmatch '-record-' }} | "
          f"ForEach-Object {{ Remove-Item -Recurse -Force $_.FullName -ErrorAction SilentlyContinue; $n++ }}; \"pruned $n\"")
    return ssh_win(ps).strip()


def run_batch(a, runs, tag, fetch=("rhost.log",)):
    global _pruned
    ensure_staged()
    if not _pruned and PRUNE_HOURS > 0:
        prune(PRUNE_HOURS)
        _pruned = True
    batch, bdir = make_batch(a, runs, tag)
    scp(bdir, f"{WIN}:C:/om-rhost/runs/", recursive=True)
    t0 = time.time()
    try:
        out = win_job(batch, f"{WROOT}\\runs\\{batch}\\go.ps1")
    except KeyboardInterrupt:
        print(f"\ninterrupted: stopping batch {batch} on the Windows box ...", flush=True)
        print(stop_batch(batch).strip())
        raise SystemExit(130)
    results, cur = {}, None
    for line in out.splitlines():
        if line.startswith("=== "):
            cur = line[4:].strip()
        elif cur and line.startswith("RESULT"):
            results[cur] = dict(kv.split("=", 1) for kv in line.split()[1:] if "=" in kv)
        elif cur and line.strip():
            results.setdefault(cur + "#notes", []).append(line.strip())
    for name, *_ in runs:
        for f in fetch:
            dst = os.path.join(bdir, name) if "*" in f else os.path.join(bdir, name, f)
            scp(f"{WIN}:C:/om-rhost/runs/{batch}/{name}/{f}", dst, check=False)
    print(f"[batch {batch}: {len(runs)} run(s) in {time.time() - t0:.1f}s (-j{a.jobs}) → {bdir}]")
    return batch, bdir, results, out


def resolve_runs(names):
    return [(os.path.splitext(os.path.basename(n))[0] if n.endswith(".jsonl") else n, *scenario_inputs(n)) for n in names]


def all_scenarios(only=None):
    names = sorted(d for d in os.listdir(SCEN) if os.path.exists(os.path.join(SCEN, d, "trace.jsonl")))
    return [n for n in names if not only or re.search(only, n)]


def print_results(results, names):
    for n in names:
        r = results.get(n)
        if not r:
            print(f"{n:32s} NO RESULT  {' | '.join(results.get(n + '#notes', [])[:4])}")
            continue
        print(f"{n:32s} {r.get('status', '?'):7s} {r.get('reason', ''):12s} f={r.get('frame', '?'):>6s} "
              f"rng={r.get('rng')} sem={r.get('state_sem')} {r.get('fps', '?')}fps complete={r.get('complete', '?')}")
        for note in results.get(n + "#notes", [])[:6]:
            print("    " + note)


FETCH = ("rhost.log", "shot_*.png", "stdout.txt", "stderr.txt")


# ---------------------------------------------------------------- commands
def cmd_run(a):
    runs = resolve_runs(a.scenarios)
    fetch = FETCH + (("state_*.rhs",) if a.dump_at else ())
    batch, bdir, res, out = run_batch(a, runs, "run", fetch=fetch)
    print_results(res, [r[0] for r in runs])
    return 0 if all(res.get(r[0], {}).get("status") == "ok" for r in runs) else 1


def cmd_boot(a):
    a.frames = a.frames or 600
    fetch = FETCH + (("state_*.rhs",) if a.dump_at else ())
    batch, bdir, res, out = run_batch(a, [("boot", None, None)], "boot", fetch=fetch)
    print_results(res, ["boot"])
    if not res.get("boot"):
        print(out[-3000:])
    return 0 if res.get("boot", {}).get("status") == "ok" else 1


def cmd_oracle(a):
    """call retail's function directly on N crafted inputs vs the port (rh_hooks.c ORACLES) — for functions the
    corpus rarely reaches (a monthly tick); evidence: `rhost oracle NAME: N inputs, 0 mismatches`"""
    a.frames = 10
    a.extra = ((a.extra or "") + f" --oracle {a.name}:{a.n}").strip()
    batch, bdir, res, out = run_batch(a, [("oracle", None, None)], "oracle-" + a.name, fetch=("rhost.log",))
    lines = [l for l in out.splitlines() if l.startswith("oracle-result")]
    print("\n".join(lines) or out[-3000:])
    bad = [l for l in lines if not re.search(r"mismatches=0\b", l)]
    return 0 if lines and not bad else 1


def cmd_det(a):
    import rhs
    if a.scenario == "boot":
        tr, save = None, None
        a.frames = a.frames or 600
    else:
        tr, save = scenario_inputs(a.scenario)
    a.dump_at = (a.dump_at + ",end") if a.dump_at else "end"
    runs = [(f"r{i}", tr, save) for i in range(a.n)]
    batch, bdir, res, out = run_batch(a, runs, "det-" + os.path.basename(a.scenario), fetch=("rhost.log", "state_*.rhs"))
    print_results(res, [r[0] for r in runs])
    labels = sorted(f for f in os.listdir(os.path.join(bdir, "r0")) if f.startswith("state_") and f.endswith(".rhs")) \
        if os.path.isdir(os.path.join(bdir, "r0")) else []
    bad, learned = 0, set()
    for lab in labels or ["state_end.rhs"]:
        base = os.path.join(bdir, "r0", lab)
        for i in range(1, a.n):
            other = os.path.join(bdir, f"r{i}", lab)
            if not (os.path.exists(base) and os.path.exists(other)):
                print(f"--- r0 vs r{i} {lab}: dump missing")
                bad += 1
                continue
            print(f"--- r0 vs r{i} {lab}")
            rows = rhs.diff(base, other, show=a.show_rows)
            real = [r for r in rows if r[3] not in ("ext-ptr(both)", "ext-ptr(stale)", "volatile-addr", "handle")]
            bad += len(real)
            learned |= {r[0] for r in rows if r[3] in ("ext-ptr(both)", "ext-ptr(stale)", "handle")}
    sems = {res.get(r[0], {}).get("state_sem") for r in runs}
    print(f"DETERMINISM {'PASS' if not bad else 'FAIL'}: {bad} non-pointer differing dwords; "
          f"semantic hashes: {len(sems)} distinct; external-pointer slots seen: {len(learned)}")
    if a.calibrate and learned:
        old = set()
        if os.path.exists(VOLATILE):
            old = {int(l.split()[0], 16) for l in open(VOLATILE) if l.strip() and not l.startswith("#")}
        new = sorted(old | learned)
        with open(VOLATILE, "w") as f:
            f.write("# rhost volatile addresses: slots that hold system-DLL/COM pointers or session-numbered USER/GDI\n"
                    "# handles (masked in state_sem).\n"
                    "# Learned by `rhost.py det SCEN --calibrate` (only diffs that are external pointers in BOTH runs).\n")
            for v in new:
                f.write(f"{v:08x}\n")
        print(f"calibrated {VOLATILE}: {len(old)} → {len(new)} addresses")
    return 0 if not bad else 1


def cmd_corpus(a):
    names = all_scenarios(a.only)
    if not names:
        raise SystemExit("no scenarios (tests/scenarios/<name>/trace.jsonl)")
    if a.hybrid:
        a.hook = ",".join(f"replace:{h}" for h in VERIFY_HOOKS)
    a.fb_hash = True
    runs = resolve_runs(names)
    batch, bdir, res, out = run_batch(a, runs, "corpus", fetch=FETCH)
    print_results(res, names)
    rows, bad = [], 0
    for n in names:
        r = res.get(n, {})
        exp_p = os.path.join(SCEN, n, "expected.json")
        got = {k: r.get(k) for k in ("status", "frame", "rng", "state_sem", "fb")}
        if a.bless:
            json.dump(got, open(exp_p, "w"), indent=1)
            rows.append(f"{n}\tblessed")
        elif a.check:
            if not os.path.exists(exp_p):
                rows.append(f"{n}\tno expected.json")
                bad += 1
                continue
            exp = json.load(open(exp_p))
            diff = {k: (exp.get(k), got.get(k)) for k in exp if exp.get(k) != got.get(k)}
            rows.append(f"{n}\t{'PASS' if not diff else 'FAIL ' + json.dumps(diff)}")
            bad += bool(diff)
    open(os.path.join(bdir, "summary.tsv"), "w").write("\n".join(rows) + "\n")
    for r in rows:
        print(r)
    if a.check:
        print(f"CORPUS {'PASS' if not bad else 'FAIL'}: {len(names) - bad}/{len(names)}")
    return 1 if bad else 0


def cmd_verify(a):
    if not VERIFY_HOOKS:
        raise SystemExit("no hooks yet (rh_hooks.c HOOKS + VERIFY_HOOKS)")
    names = all_scenarios(a.only)
    a.hook = ",".join(f"shadow:{h}" for h in (a.hooks.split(",") if a.hooks else VERIFY_HOOKS))
    batch, bdir, res, out = run_batch(a, resolve_runs(names), "verify", fetch=("rhost.log",))
    tot = {}
    for n in names:
        log = os.path.join(bdir, n, "rhost.log")
        for m in re.finditer(r"^hook-result (\S+) mode=\S+ calls=(\d+) diverged=(\d+) skipped=(\d+)(.*)$",
                             open(log, errors="replace").read() if os.path.exists(log) else "", re.M):
            t = tot.setdefault(m.group(1), [0, 0, 0, 0, ""])
            t[0] += int(m.group(2)); t[1] += int(m.group(3)); t[2] += int(m.group(4))
            t[3] += int(m.group(2)) > 0
            if int(m.group(3)) and not t[4]:
                t[4] = f"{n}:{m.group(5).strip()}"
    print_results(res, names)
    for h, (c, d, s, k, first) in sorted(tot.items()):
        print(f"rhost shadow {h}: {c} calls / {k} scenarios, {d} divergences, {s} skipped {first}")
    return 1 if any(t[1] for t in tot.values()) else 0


def cmd_coverage(a):
    vas = []
    for t in ("p3", "sgl"):
        p = os.path.join(IDA_DIR, t, "functions_ida.tsv")
        if os.path.exists(p):
            vas += [l.split("\t")[0] for l in open(p).read().splitlines()[1:]]
    cf = os.path.join(LOCAL_RUNS, "coverage_in.txt")
    os.makedirs(LOCAL_RUNS, exist_ok=True)
    open(cf, "w").write("\n".join(vas) + "\n")
    a.coverage_file = cf
    names = a.scenarios or all_scenarios(a.only) or []
    runs = resolve_runs(names) if names else [("boot", None, None)]
    if not names:
        a.frames = a.frames or 600
    batch, bdir, res, out = run_batch(a, runs, "coverage", fetch=("rhost.log", "coverage.txt"))
    print_results(res, [r[0] for r in runs])
    hit = set()
    for r in runs:
        p = os.path.join(bdir, r[0], "coverage.txt")
        if os.path.exists(p):
            hit |= {l.split()[0] for l in open(p) if l.strip()}
    print(f"coverage: {len(hit)}/{len(vas)} functions hit → {bdir}")


def cmd_diff(a):
    import rhs
    rows = rhs.diff(a.a, a.b, show=a.show)
    print(f"{len(rows)} differing dwords")


def cmd_record(a):
    """human play: a visible window on the Windows desktop, realtime, real mouse + keyboard. Alt+F4 / Pause
    (or closing the window) ends it; the trace replays to the identical state (`rhost.py det NAME`)."""
    out_dir = os.path.join(SCEN, a.name)
    if os.path.exists(os.path.join(out_dir, "trace.jsonl")) and not a.force:
        raise SystemExit(f"{out_dir}/trace.jsonl exists (use --force)")
    ensure_staged()
    a.show = True
    a.extra = ((a.extra or "") + " --record trace.jsonl").strip()
    a.jobs = 1
    a.frames = a.frames or None
    if "--show-at" not in (a.extra or ""):
        print("recording: a 'Patrician 3' window opens at the top centre of the Windows desktop (its taskbar button\n"
              "flashes). Click into it once — that click only focuses it — then play. Alt+F4 or Pause ends the\n"
              "recording; Ctrl-C here aborts it (and stops the run on the Windows box).", flush=True)
    batch, bdir, res, out = run_batch(a, [(a.name, None, a.save)], "record-" + a.name, fetch=("rhost.log", "trace.jsonl"))
    print_results(res, [a.name])
    src = os.path.join(bdir, a.name, "trace.jsonl")
    if not os.path.exists(src):
        raise SystemExit("no trace recorded")
    os.makedirs(out_dir, exist_ok=True)
    meta = {"recorded": datetime.datetime.now().isoformat(timespec="seconds"), "frames": res.get(a.name, {}).get("frame")}
    with open(os.path.join(out_dir, "trace.jsonl"), "w") as f:
        f.write(json.dumps({"meta": meta}) + "\n")
        if a.save:
            f.write(f'{{"savefile": "{os.path.relpath(a.save, out_dir)}"}}\n')
        f.write(open(src).read())
    print(f"recorded → {out_dir}/trace.jsonl (verify: rhost.py det {a.name})")


def cmd_prune(a):
    print(prune(a.hours))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    def common(p):
        p.add_argument("--frames", type=int)
        p.add_argument("--seed")
        p.add_argument("--hook")
        p.add_argument("--dump-at")
        p.add_argument("--shot-at")
        p.add_argument("--shot-every", type=int)
        p.add_argument("--hash-every", type=int)
        p.add_argument("--log-every", type=int)
        p.add_argument("--fb-hash", action="store_true", help="chain a hash of every present's back buffer (RESULT fb=)")
        p.add_argument("--show", action="store_true", help="a visible window (default: hidden off-screen)")
        p.add_argument("-j", "--jobs", type=int, default=6)
        p.add_argument("--extra", help="raw rhost.exe args, e.g. --extra=--log-files")
    sub.add_parser("build").set_defaults(fn=cmd_build)
    sub.add_parser("stage").set_defaults(fn=cmd_stage)
    sub.add_parser("setup").set_defaults(fn=cmd_setup)
    p = sub.add_parser("boot"); common(p); p.set_defaults(fn=cmd_boot)
    p = sub.add_parser("oracle"); p.add_argument("name"); p.add_argument("-n", type=int, default=1000000)
    common(p); p.set_defaults(fn=cmd_oracle)
    p = sub.add_parser("run"); p.add_argument("scenarios", nargs="+"); common(p); p.set_defaults(fn=cmd_run)
    p = sub.add_parser("det"); p.add_argument("scenario"); p.add_argument("-n", type=int, default=3)
    p.add_argument("--calibrate", action="store_true"); p.add_argument("--show-rows", type=int, default=30)
    common(p); p.set_defaults(fn=cmd_det)
    p = sub.add_parser("corpus"); p.add_argument("--only"); p.add_argument("--bless", action="store_true")
    p.add_argument("--check", action="store_true"); p.add_argument("--hybrid", action="store_true")
    common(p); p.set_defaults(fn=cmd_corpus)
    p = sub.add_parser("verify"); p.add_argument("--only"); p.add_argument("--hooks"); common(p); p.set_defaults(fn=cmd_verify)
    p = sub.add_parser("coverage"); p.add_argument("--only"); p.add_argument("scenarios", nargs="*"); common(p); p.set_defaults(fn=cmd_coverage)
    p = sub.add_parser("diff"); p.add_argument("a"); p.add_argument("b"); p.add_argument("--show", type=int, default=40); p.set_defaults(fn=cmd_diff)
    p = sub.add_parser("record"); p.add_argument("name"); p.add_argument("--save"); p.add_argument("--force", action="store_true")
    common(p); p.set_defaults(fn=cmd_record)
    p = sub.add_parser("prune"); p.add_argument("--hours", type=float, default=12); p.set_defaults(fn=cmd_prune)
    a = ap.parse_args()
    if not hasattr(a, "jobs"):
        a.jobs = 1
    sys.exit(a.fn(a) or 0)


if __name__ == "__main__":
    main()
