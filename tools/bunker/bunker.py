#!/usr/bin/env python3
"""bunker: rhost HEADLESS under wine on the temporary NixOS box, inside ONE bounded pool (tools/bunker/README.md).
Ported from openrecet tools/bunker (2026-11-13) into OpenMare's own namespace (/var/lib/om-bunker, om-bunker-pool.service,
C:\\om-rhost): the siblings' pool on the same box is never touched.

    bunker.py setup              # work dir, nix GC roots (wine, bwrap, python, fontconfig), the headless prefix
    bunker.py stage              # rhost build (if stale) + game dir + this dir's scripts (cached by signature)
    bunker.py status             # the pool: rd sessions, memory; disk
    bunker.py teardown           # stop the pool (every om-bunker process), delete /var/lib/om-bunker

Used by `rd` (RD_HOST=bunker, or auto: win → bunker → wine) and `rhost.py … --target bunker`.
ssh: ONE multiplexed connection (ControlMaster, ControlPersist 2h) carries every command, rsync and session forward —
bunker's sshd refuses connections past `MaxStartups 10:30:100`. Host: RHOST_BUNKER (default root@10.0.10.58).
"""
import argparse
import fcntl
import hashlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools", "rhost"))
import rhost  # noqa: E402

HOST = os.environ.get("RHOST_BUNKER", "root@10.0.10.58")
W = "/var/lib/om-bunker"
PY = f"{W}/gcroots/python/bin/python3"
POOL = f"{PY} {W}/bin/pool.py"
LOCAL = os.environ.get("RHOST_BUNKER_RUNS", os.path.join(rhost.EPHE, "bunker-runs"))
NIX = {"wine-wow64-unstable": "wineWow64Packages.unstable", "bwrap": "bubblewrap", "python": "python3", "fontconfig": "fontconfig.out"}
WINE = "wine-wow64-unstable"
SCRIPTS = ("pool.py", "batch.py")
MAX_SESSIONS = int(os.environ.get("RD_BUNKER_MAX_SESSIONS", "4"))
FLOOR_MB = int(os.environ.get("RD_BUNKER_MEM_FLOOR_MB", "1024"))

CTL = os.path.join(os.environ.get("XDG_RUNTIME_DIR") or f"/tmp/om-{os.getuid()}", f"om-bunker-{re.sub(r'[^A-Za-z0-9.]', '_', HOST)}.ctl")
OPTS = ["-o", "BatchMode=yes", "-o", f"ControlPath={CTL}", "-o", "ControlMaster=no", "-o", "ServerAliveInterval=30", "-o", "ServerAliveCountMax=4"]
RSH = "ssh " + " ".join(OPTS)
PDEATH = ["setpriv", "--pdeathsig", "TERM"] if shutil.which("setpriv") else []


def master_up():
    return subprocess.run(["ssh"] + OPTS + ["-O", "check", HOST], capture_output=True).returncode == 0


def ensure_master(timeout=8):
    if master_up():
        return True
    os.makedirs(os.path.dirname(CTL), exist_ok=True)
    with open(CTL + ".lock", "w") as lk:
        fcntl.flock(lk, fcntl.LOCK_EX)
        if master_up():
            return True
        try:
            os.remove(CTL)
        except OSError:
            pass
        r = subprocess.run(["ssh", "-o", "BatchMode=yes", "-o", f"ConnectTimeout={timeout}", "-o", f"ControlPath={CTL}", "-o", "ControlMaster=yes",
                            "-o", "ControlPersist=2h", "-o", "ServerAliveInterval=30", "-o", "ServerAliveCountMax=4", "-fN", HOST],
                           stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, timeout=timeout + 10)
        return r.returncode == 0 and master_up()


def up(timeout=3):
    try:
        return ensure_master(timeout)
    except (subprocess.TimeoutExpired, OSError):
        return False


def ssh(cmd, check=True, capture=False, input=None, timeout=None):
    if not ensure_master():
        raise SystemExit(f"bunker ({HOST}) unreachable: no ssh master")
    # setpriv --pdeathsig: the ssh dies with this process (even a SIGKILL'd rhost.py) — an orphaned ssh keeps its channel,
    # so pool.py run never sees the client go and the batch runs on for hours
    r = subprocess.run(PDEATH + ["ssh"] + OPTS + [HOST, cmd], text=input is None or isinstance(input, str),
                       stdout=subprocess.PIPE if capture else None, input=input, timeout=timeout)
    if check and r.returncode:
        raise SystemExit(f"ssh {HOST}: exit {r.returncode}: {cmd[:200]}")
    return r.stdout if capture else r.returncode


def forward(lport, rport, cancel=False):
    return subprocess.run(["ssh"] + OPTS + ["-O", "cancel" if cancel else "forward", "-L", f"127.0.0.1:{lport}:127.0.0.1:{rport}", HOST],
                          capture_output=True).returncode == 0


def rsync(*args):
    if not ensure_master():
        raise SystemExit(f"bunker ({HOST}) unreachable: no ssh master")
    subprocess.run(["rsync", "-a", "--chown=root:root", "-e", RSH] + list(args), check=True)


def cmd_setup(a=None):
    links = " && ".join(f"nix build --out-link gcroots/{k} nixpkgs#{v}" for k, v in NIX.items())
    ssh(f"set -e; mkdir -p {W}/gcroots {W}/bin {W}/root/game {W}/root/bin {W}/root/runs/drive {W}/prefix-headless; cd {W}; "
        f"{links}; ln -sfn {WINE} gcroots/wine; readlink -f gcroots/*")
    stage_scripts()
    if ssh(f"test -e {W}/prefix-headless/system.reg", check=False):
        print("[creating the headless wine prefix (once)]")
        ssh(f"{POOL} run setup --rw-prefix python3 -c 'import subprocess as s; s.run([\"wineboot\", \"-i\"], capture_output=True); "
            f"s.run([\"wineserver\", \"-w\"])'")
    ssh(f"ln -sfn /om {W}/prefix-headless/drive_c/om-rhost")


def stage_scripts():
    rsync(*[os.path.join(HERE, f) for f in SCRIPTS], f"{HOST}:{W}/bin/")


def game_sig():
    h, g = hashlib.sha1(), os.path.join(rhost.WINE_ROOT, "game")
    for d, ds, fs in os.walk(g, followlinks=True):
        ds.sort()
        for f in sorted(fs):
            st = os.stat(os.path.join(d, f))
            h.update(f"{os.path.relpath(os.path.join(d, f), g)}\0{st.st_size}\0{int(st.st_mtime)}\n".encode())
    return h.hexdigest()[:16]


def scripts_sig():
    return hashlib.sha1(b"".join(open(os.path.join(HERE, f), "rb").read() for f in SCRIPTS)).hexdigest()[:16]


_staged, _stage_lock = {}, threading.Lock()


def stage():
    """rhost build (if stale) + bin\\<sha>\\om-rhost.exe + game + scripts on the bunker, each only when its stamp differs → the exe's Windows path"""
    with _stage_lock:
        rhost.wine_stage()                                   # build if stale + the local game copy the bunker mirrors
        sha = rhost.exe_sha12()
        if _staged.get("sha") == sha:
            return f"C:\\om-rhost\\bin\\{sha}\\{rhost.WINE_EXE}"
        if ssh(f"test -d {W}/gcroots/wine", check=False):
            print("[bunker: first use — setting up /var/lib/om-bunker]")
            cmd_setup()
        gs, ss = game_sig(), scripts_sig()
        have = (ssh(f"cat {W}/root/game/.om-staged 2>/dev/null; echo; cat {W}/bin/.om-staged 2>/dev/null; echo; "
                    f"test -f {W}/root/bin/{sha}/{rhost.WINE_EXE} && echo BIN || true", capture=True) or "").split("\n")
        if not any(l.strip() == "BIN" for l in have):
            ssh(f"mkdir -p {W}/root/bin/{sha}")
            rsync(os.path.join(rhost.BUILD, "rhost.exe"), f"{HOST}:{W}/root/bin/{sha}/{rhost.WINE_EXE}")
        if have[0].strip() != gs:
            rsync("-L", "--exclude=.om-staged", os.path.join(rhost.WINE_ROOT, "game") + "/", f"{HOST}:{W}/root/game/")
            ssh(f"echo {gs} > {W}/root/game/.om-staged")
        if len(have) < 2 or have[1].strip() != ss:
            stage_scripts()
            ssh(f"echo {ss} > {W}/bin/.om-staged; mkdir -p {W}/root/runs/drive")
        _staged["sha"] = sha
        return f"C:\\om-rhost\\bin\\{sha}\\{rhost.WINE_EXE}"


BUNKER_FREE_MIN_GB = float(os.environ.get("RHOST_BUNKER_FREE_MIN_GB", "3"))


def disk_check():
    """bunker: runs refuse to start when our pool's filesystem is short of disk (rhost.disk_refuse: the agent stops and
    reports to the orchestrator)"""
    out = ssh(f"df -Pk {W} | tail -1", capture=True, check=False)
    try:
        free = int(out.split()[3]) / 2 ** 20
    except (ValueError, IndexError):
        return
    if free < BUNKER_FREE_MIN_GB:
        rhost.disk_refuse("bunker", W, round(free, 1), BUNKER_FREE_MIN_GB)


def run_batch(b, runs, tag, fetch=None, keep=False):
    """rhost.run_batch for --target bunker: make_batch locally (the argv.json `--target wine` would run), push, run in one
    container in the pool (-j at a time), fetch the run dirs → (batch, local bdir, {name: RESULT}, out)"""
    disk_check()
    exe = stage()
    os.makedirs(LOCAL, exist_ok=True)
    saved, rhost.LOCAL_RUNS = rhost.LOCAL_RUNS, LOCAL
    try:
        batch, bdir = rhost.make_batch(b, runs, tag)
    finally:
        rhost.LOCAL_RUNS = saved
    os.remove(os.path.join(bdir, "go.ps1"))
    rsync(bdir + "/", f"{HOST}:{W}/root/runs/{batch}/")
    t0 = time.time()
    jobs = max(1, getattr(b, "jobs", 1) or 1)
    to = int(getattr(b, "wine_timeout", 0) or 4 * 3600)
    rc = ssh(f"{POOL} run {batch} python3 /bunker/batch.py /om/runs/{batch} '{exe}' -j {jobs} --timeout {to}", check=False)
    rsync(f"{HOST}:{W}/root/runs/{batch}/", bdir + "/")
    if not keep:
        ssh(f"rm -rf {W}/root/runs/{batch}")
    res, out_lines = {}, []
    for n, *_ in runs:
        out_lines.append(f"=== {n}")
        log = os.path.join(bdir, n, "rhost.log")
        lines = [l.rstrip("\n") for l in open(log, errors="replace") if re.search(r"^(RESULT|FATAL|DIVERGE|hook-result)", l)] if os.path.exists(log) else []
        out_lines += lines
        rl = [l for l in lines if l.startswith("RESULT")]
        if rl:
            res[n] = dict(kv.split("=", 1) for kv in rl[-1].split()[1:] if "=" in kv)
        notes = [l for l in lines if not l.startswith("RESULT")]
        if notes:
            res[n + "#notes"] = notes
    print(f"[bunker batch {batch}: {len(runs)} run(s) in {time.time() - t0:.0f}s, -j{jobs}, container rc {rc} → {bdir}]")
    return batch, bdir, res, "\n".join(out_lines)


def spawn_session(name, files, args, wait, cap=MAX_SESSIONS, floor_mb=FLOOR_MB):
    """FILES {relpath: bytes} → C:\\om-rhost\\runs\\drive\\NAME on the bunker; admitted + started detached in the pool
    → ("LIVE", pid, port) | ("NOADMIT", msg) | ("NOSTART", msg). One ssh round trip: the dir travels as a tar on stdin."""
    disk_check()
    exe = stage()
    files = dict(files, **{"spawn.json": json.dumps({"exe": exe, "args": args}).encode()})
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w") as t:
        for n, data in files.items():
            ti = tarfile.TarInfo(n)
            ti.size, ti.mtime, ti.mode = len(data), int(time.time()), 0o644
            t.addfile(ti, io.BytesIO(data))
    out = ssh(f"{POOL} spawn {name} --wait {wait} --max {cap} --floor-mb {floor_mb}", check=False, capture=True, input=buf.getvalue(), timeout=wait + 900)
    out = out.decode(errors="replace") if isinstance(out, bytes) else (out or "")
    m = re.search(r"^LIVE (\d+) (\d+)", out, re.M)
    if m:
        return "LIVE", int(m.group(1)), int(m.group(2))
    if "NOADMIT" in out:
        return "NOADMIT", out.split("NOADMIT", 1)[1].strip()
    return "NOSTART", out[-800:]


def session_alive(pid, name):
    try:
        return (ssh(f"{POOL} alive {int(pid)} {name}", check=False, capture=True, timeout=30) or "").strip() == "ALIVE"
    except (subprocess.TimeoutExpired, SystemExit):
        return False


def kill_session(pid, name):
    ssh(f"{POOL} kill {int(pid)} {name}", check=False, capture=True, timeout=60)


def session_file(name, f):
    """bytes of file F (a relative path; a directory comes back as a tar) in the session's run dir, None when absent"""
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]*", name) or not re.fullmatch(r"[A-Za-z0-9._/-]+", f) or ".." in f:
        return None
    p = f"{W}/root/runs/drive/{name}/{f}"
    r = subprocess.run(["ssh"] + OPTS + [HOST, f"if [ -d {p} ]; then tar -C {p} -cf - .; else cat {p}; fi"], capture_output=True)
    return r.stdout if r.returncode == 0 else None


def session_isdir(name, f):
    """True when F in the session's run dir is a directory (session_file then returns a tar of it)"""
    r = subprocess.run(["ssh"] + OPTS + [HOST, f"test -d {W}/root/runs/drive/{name}/{f}"], capture_output=True)
    return r.returncode == 0


def cmd_status(a):
    ssh(f"{POOL} stat; systemctl list-units --no-legend 'om-bunker-*'; du -sh {W} 2>/dev/null; free -m | head -2")


def cmd_teardown(a):
    ssh(f"for u in $(systemctl list-units --no-legend --plain 'om-bunker-*' | cut -d' ' -f1); do systemctl stop $u; done; "
        f"rm -rf {W}; find /nix/var/nix/gcroots/auto -lname '{W}/*' -print -delete")
    subprocess.run(["ssh"] + OPTS + ["-O", "exit", HOST], capture_output=True)
    print(f"[torn down: {W} removed]")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sp = p.add_subparsers(dest="cmd", required=True)
    sp.add_parser("setup").set_defaults(fn=cmd_setup)
    sp.add_parser("stage").set_defaults(fn=lambda a: print(stage()))
    sp.add_parser("status").set_defaults(fn=cmd_status)
    sp.add_parser("teardown").set_defaults(fn=cmd_teardown)
    a = p.parse_args()
    r = a.fn(a)
    sys.exit(r if isinstance(r, int) else 0)


if __name__ == "__main__":
    main()
