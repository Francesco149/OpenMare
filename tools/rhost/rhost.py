#!/usr/bin/env python3
"""rhost.py — driver for the in-process retail host (tools/rhost) on the Windows box.

  rhost.py build                          build build/rhost/rhost.exe (mingw)
  rhost.py stage                          upload om-rhost.exe + runner scripts + canonical configs to C:\\om-rhost
  rhost.py setup                          one-time: stage + install the runner task + copy the game data
  rhost.py boot [--frames N]              no input: boot → intro (stubbed) → main menu (smoke test)
  rhost.py run SCEN|TRACE.jsonl [..]      replay scenario(s) (tests/scenarios/<SCEN>/trace.jsonl)
  rhost.py det SCEN|boot [-n N] [--calibrate]   N runs, dump at end, diff (the determinism gate)
  rhost.py corpus [--only RE] [--check [--bless-missing]|--bless]   every scenario; expected.json gate
  rhost.py verify [--only RE]             every scenario × every shadow hook → evidence table
  rhost.py verify --port shadow:all       src/p3's port functions shadowed, all at once → ports.tsv in the batch dir
  rhost.py corpus --check --port replace:all      ... replacing retail: every scenario must end like pure retail
  rhost.py standalone [SCEN..] | standalone-survey [SCEN..]   no retail code but the ports: how far / what is missing (rh_sa.c)
  rhost.py hookbisect SCEN [--port SPEC]  the minimal set of replaced rows that makes SCEN end differently
  rhost.py oracle NAME|all [-n N]         retail's function called directly on N crafted inputs vs the port
  rhost.py endsave SCEN [--refresh]       replay SCEN (hidden), store the disk state it ends with (its saves +
                                          P2.CFG) content-addressed in tests/scenarios/_saves → its path
                                          (cached by the trace's sha256 in _saves/endsaves.json)
  rhost.py record NAME [--save S | --from SCEN]   HUMAN PLAY on the Windows desktop (visible, realtime) → trace;
                                          --save BLOB|SAVEDIR|SHA-prefix|SCEN (the disk SCEN starts from),
                                          --from SCEN = the disk SCEN ENDS with (cached, else replayed)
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
import collections
import datetime
import glob
import gzip
import hashlib
import io
import itertools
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
BUILD = os.environ.get("RHOST_BUILD_DIR") or os.path.join(ROOT, "build", "rhost")     # (its flags go with it: unset_build)
EPHE = os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare")
LOCAL_RUNS = os.environ.get("RHOST_RUNS", os.path.join(EPHE, "rhost-runs"))
IDA_DIR = os.environ.get("OPENMARE_IDA_LOCAL", os.path.join(EPHE, "decompiled-ida"))
WIN = os.environ.get("RHOST_WIN", "win")
WROOT = "C:\\om-rhost"
WEXE = os.environ.get("RHOST_WEXE", "om-rhost.exe")   # distinct process name from the siblings' rhost / oss- / ol2- / de-rhost
VOLATILE = os.path.join(HERE, "volatile.txt")
# a run's disk state (<rundir>\disk: the game's own files — save\<profile>\*.pat/.pst, P2.CFG) as a
# content-addressed blob; user data → gitignored, never pushed
def _saves_dir():
    """the save blobs (gitignored user data): $RHOST_SAVES, else this checkout's, else — in a git worktree whose own
    copy is missing — the MAIN checkout's (so a worktree never needs a link under the ignored path; a committed
    link once replaced master's real _saves/ on merge)."""
    if os.environ.get("RHOST_SAVES"):
        return os.environ["RHOST_SAVES"]
    own = os.path.join(SCEN, "_saves")
    if os.path.isdir(own) and not os.path.islink(own) and os.listdir(own):
        return own
    try:
        common = subprocess.run(["git", "-C", ROOT, "rev-parse", "--path-format=absolute", "--git-common-dir"],
                                capture_output=True, text=True, check=True).stdout.strip()
        main = os.path.join(os.path.dirname(common), "tests", "scenarios", "_saves")
        if os.path.isdir(main) and os.path.realpath(main) != os.path.realpath(own):
            return main
    except (OSError, subprocess.CalledProcessError):
        pass
    return own


SAVES = _saves_dir()
ENDSAVES = os.path.join(SAVES, "endsaves.json")   # trace sha256 → the blob a replay of that trace ends with
# TRACKED (unlike the blobs): blob name → the scenario whose replay ends with it, so a lost blob is rebuilt by
# replaying its producer (recursively) even when the trace's savefile line names no "from" (rd file's don't)
SAVES_INDEX = os.path.join(SCEN, "saves-index.json")


def saves_index():
    return json.load(open(SAVES_INDEX)) if os.path.exists(SAVES_INDEX) else {}


def saves_index_put(blob, producer):
    """blob name → "SCEN" (its replay ends with it) or "SCEN@F" (holds it at frame F); keeps a live entry"""
    idx = saves_index()
    old = idx.get(blob)
    if old == producer or (old and os.path.isdir(os.path.join(SCEN, old.split("@")[0]))):
        return
    idx[blob] = producer
    json.dump(idx, open(SAVES_INDEX + ".tmp", "w"), indent=1, sort_keys=True)
    os.replace(SAVES_INDEX + ".tmp", SAVES_INDEX)
BLOB_SUFFIX = ".disk.tgz"
SSH_NOISE = re.compile(r"post-quantum|pq\.html|may need to be upgraded|store now, decrypt later")
# hooks every `verify` / `corpus --hybrid` exercises (rh_hooks.c rows)
VERIFY_HOOKS = ["econ_price_sell", "econ_price_buy", "econ_favour_decay", "trade_op_sell", "trade_op_buy", "econ_solve_affordable",
                "trade_op_office_sell", "trade_op_office_buy",
                "ship_autotrade_step", "econ_tick_town_monthly", "trade_op_convoy",
                "convoy_route_continue", "convoy_move_step", "ship_move_step", "ships_tick", "econ_tick_case0", "mtrack_daily", "stats_daily", "career_hanse_score", "career_held_mission", "career_pirate_defeated", "career_merchant_title", "career_diet_candidates", "career_town_placeholder_ranks", "career_hanse_day", "career_diet", "career_alderman_mission", "career_accept_setup", "career_offer_valid", "career_rank_review", "career_hanse_followup", "career_town_event", "career_extra_tax", "career_trial", "career_debt", "career_immigrants", "career_election_sched", "career_ai_turn", "career_ai_offer", "career_reminder", "career_world_tick10", "career_feast", "career_agreement", "career_ai_bid", "career_daily13", "career_yards_monthly", "career_pirate_spawn", "career_time_scale", "career_ai_fleet", "career_ai_office", "career_loan_offers", "career_delivery", "career_shortages", "career_marriage_broker", "career_siege", "career_siege_start", "career_council_vote", "career_office_raid", "career_plague", "career_demolish", "career_teardown", "career_auction",
                "ww_pat", "ww_pat_size", "ww_gw", "ww_gw_size", "ww_ships", "ww_ships_size", "ww_pendops", "ww_pendops_size", "ww_ring", "ww_ring_size", "ww_sched", "ww_sched_size", "ww_aimgr", "ww_aimgr_size", "ww_names", "ww_names_size", "ww_pst", "ww_pst_size", "ww_town", "ww_townext", "ww_office", "ww_merchant", "ww_ship"]
# hooks verify shadows but --hybrid does NOT replace: their port leaves call-depth residue (a main-stack pointer) in a
# HEAP word, which the semantic hash masks only in module data (rh_state.c). career_plague: the first-day popup
# 0x469af0 keeps a stack address in the arena (rd-siege-live f6157: 0x2156b47c r58fff670 / p58fff3bc). Open: mask
# main-stack values in the arena too (a corpus re-bless) or run the seam at retail's stack depth.
REPLACE_EXCLUDE = ["career_plague"]
# shadow-only compare-after checks (no replace wrapper): verify runs them, --hybrid does not
CHECK_HOOKS = ["ws_pat", "ws_gw", "ws_ships", "ws_pendops", "ws_blk4", "ws_timerops", "ws_aiplayers", "ws_names", "ws_pst"]
sys.path.insert(0, HERE)

# ---- targets: win (the Windows box, real devices or --headless), wine (maximus, headless: no X server, rh_dev9.c's
# fake D3D9), bunker (tools/bunker: wine on the temporary NixOS box). A wine prefix's drive_c/om-rhost -> WINE_ROOT,
# so retail sees the SAME Windows paths (C:\om-rhost\game, ...\runs\<batch>\<run>) as on the Windows box.
WINE_ROOT = os.environ.get("RHOST_WINE_ROOT", os.path.join(EPHE, "rhost-wine"))
WINE_PREFIX_HL = os.environ.get("RHOST_WINEPREFIX_HL", os.path.join(WINE_ROOT, "prefix-headless"))
GOG_LOCAL = os.environ.get("OPENMARE_GOG", "/mnt/ephemeral/gog/Patrician 3")
# the pristine game copy excludes what stage-game.ps1 excludes (Frida-era leftovers, the owner's config, saves)
GAME_SKIP = re.compile(r"^(openmare-debug\.exe|ddraw_Dll_orig\.dll|.*\.seg\.jsonl|unins000\..*|goglog\.ini|P2\.cfg|dxcfg\.ini|gl\.cfg|grabs|save)$", re.I)
WINE_EXE = "om-rhost.exe"


def wine_env():
    env = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}   # headless: wine's null driver
    env.update(WINEPREFIX=WINE_PREFIX_HL, WINEDEBUG="-all", WINEDLLOVERRIDES="mscoree,mshtml=")
    if os.environ.get("RHOST_DISPLAY"):         # an X display, for an attached DLL that needs Direct3D (loader: [dev] mirror)
        env.update(DISPLAY=os.environ["RHOST_DISPLAY"], LIBGL_ALWAYS_SOFTWARE="1", GALLIUM_DRIVER="llvmpipe")
    return env


def wine_prefix():
    if not os.path.exists(os.path.join(WINE_PREFIX_HL, "system.reg")):
        print(f"[creating the headless wine prefix {WINE_PREFIX_HL} (once)]")
        subprocess.run(["wineboot", "-i"], env=wine_env(), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=600)
        subprocess.run(["wineserver", "-w"], env=wine_env(), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=600)
    link = os.path.join(WINE_PREFIX_HL, "drive_c", "om-rhost")
    if not os.path.islink(link):
        os.symlink(WINE_ROOT, link)
    return WINE_PREFIX_HL


def exe_sha12():
    return hashlib.sha256(open(os.path.join(BUILD, "rhost.exe"), "rb").read()).hexdigest()[:12]


def wine_stage():
    """build if stale; rhost.exe → WINE_ROOT/bin/<sha12>/om-rhost.exe (content-addressed: running sessions keep theirs);
    the game: a pristine copy of the local GOG install + rhost's canonical configs (= stage-game.ps1)"""
    if rhost_stale():
        cmd_build()
    d = os.path.join(WINE_ROOT, "bin", exe_sha12())
    exe = os.path.join(d, WINE_EXE)
    if not os.path.exists(exe):
        os.makedirs(d, exist_ok=True)
        shutil.copy2(os.path.join(BUILD, "rhost.exe"), exe + ".new")
        os.replace(exe + ".new", exe)
    game = os.path.join(WINE_ROOT, "game")
    stamp = os.path.join(game, ".om-staged")
    if not os.path.exists(stamp):
        if not os.path.isdir(GOG_LOCAL):
            raise SystemExit(f"no local game install at {GOG_LOCAL} (OPENMARE_GOG)")
        os.makedirs(game, exist_ok=True)
        for n in os.listdir(GOG_LOCAL):
            if GAME_SKIP.match(n):
                continue
            src = os.path.join(GOG_LOCAL, n)
            (shutil.copytree(src, os.path.join(game, n), dirs_exist_ok=True) if os.path.isdir(src) else shutil.copy2(src, game))
        os.makedirs(os.path.join(game, "save"), exist_ok=True)
        for f in os.listdir(os.path.join(HERE, "cfg")):
            shutil.copy2(os.path.join(HERE, "cfg", f), os.path.join(game, f))
        open(stamp, "w").close()
    for f in os.listdir(os.path.join(HERE, "cfg")):        # the canonical configs follow the repo
        if not filecmp_same(os.path.join(HERE, "cfg", f), os.path.join(game, f)):
            shutil.copy2(os.path.join(HERE, "cfg", f), os.path.join(game, f))
    os.makedirs(os.path.join(WINE_ROOT, "runs"), exist_ok=True)
    wine_prefix()
    return exe


def filecmp_same(a, b):
    import filecmp
    return os.path.exists(b) and filecmp.cmp(a, b, shallow=False)


# ---- admission on maximus: every local rhost process (a wine batch run, an `rd` session, a search worker) starts
# through admit_local() — openrecet's lesson (2026-11-11: seven drivers' searches + a batch ran the box out of memory).
# Counted machine-wide: ours (om-rhost.exe) and the siblings' (rhost.exe) share the box.
LOCAL_MAX_PROCS = int(os.environ.get("RHOST_MAX_PROCS", "10"))
LOCAL_MEM_FLOOR_GB = float(os.environ.get("RHOST_MEM_FLOOR_GB", "8"))


def local_rhost_procs():
    n = 0
    for d in os.listdir("/proc"):
        if d.isdigit():
            try:
                c = open(f"/proc/{d}/comm").read().strip()
                n += c in ("rhost.exe", WINE_EXE) or (c.startswith("wine") and c != "wineserver" and any(
                    x.endswith((b"rhost.exe",)) for x in open(f"/proc/{d}/cmdline", "rb").read().split(b"\0")))
            except OSError:
                continue
    return n


def reap_wine_orphans(prefix=None, min_age=30.0, quiet=False):
    """kill (by PID) processes of OUR wine prefix whose wineserver is gone. A killpg(9) of a run / an rd session can
    take the wineserver while wineboot's system processes (services, winedevice, plugplay, svchost, explorer, rpcss —
    started outside our process group) stay alive forever: the sibling OpenSummoners found 5-day-old ones on
    2026-11-16. Only processes whose environ carries WINEPREFIX == our prefix are touched, and only those older than
    MIN_AGE s (a starting `wine` runs briefly before it spawns its wineserver)."""
    prefix = prefix or WINE_PREFIX_HL
    # the env carries the path as given (/mnt/ephemeral is a symlink): match it raw and resolved, with or without '/'
    want = {b"WINEPREFIX=" + f.encode() + t for f in {prefix, os.path.realpath(prefix)} for t in (b"", b"/")}
    try:
        hz, boot = os.sysconf("SC_CLK_TCK"), float(open("/proc/uptime").read().split()[0])
    except (OSError, ValueError):
        return 0
    procs, server = [], False
    for d in os.listdir("/proc"):
        if not d.isdigit() or int(d) == os.getpid():
            continue
        try:
            env = open(f"/proc/{d}/environ", "rb").read().split(b"\0")
            if want.isdisjoint(env):
                continue
            comm = open(f"/proc/{d}/comm").read().strip()
            start = int(open(f"/proc/{d}/stat").read().rsplit(")", 1)[1].split()[19]) / hz
        except (OSError, ValueError, IndexError):
            continue
        if comm.startswith("wineserver"):
            server = True
            break
        procs.append((int(d), comm, boot - start))
    if server:
        return 0
    n = 0
    for pid, comm, age in procs:
        if age >= min_age:
            try:
                os.kill(pid, 9)
                n += 1
                if not quiet:
                    print(f"[reaped wine orphan pid {pid} ({comm}, {age / 3600:.1f} h old, no wineserver for {prefix})]")
            except (ProcessLookupError, PermissionError):
                pass
    return n


def cmd_reap(a=None):
    n = reap_wine_orphans()
    print(f"reaped {n} wine orphan(s) of {WINE_PREFIX_HL}")


def mem_avail_gb():
    for l in open("/proc/meminfo"):
        if l.startswith("MemAvailable:"):
            return int(l.split()[1]) / 1048576
    return 0.0


class admit_local:
    """`with admit_local(wait): Popen(..)` — a machine-wide lock while ONE rhost process starts, after waiting (up to
    WAIT s) for a free slot and MemAvailable above the floor"""
    def __init__(self, wait=600, what="rhost"):
        self.wait, self.what = wait, what

    def __enter__(self):
        import fcntl
        os.makedirs(WINE_ROOT, exist_ok=True)
        self.f = open(os.path.join(WINE_ROOT, "admit.lock"), "w")
        local_disk_check()
        t0 = time.time()
        while True:
            fcntl.flock(self.f, fcntl.LOCK_EX)
            reap_wine_orphans()
            n, gb = local_rhost_procs(), mem_avail_gb()
            if n < LOCAL_MAX_PROCS and gb >= LOCAL_MEM_FLOOR_GB:
                return self
            fcntl.flock(self.f, fcntl.LOCK_UN)
            if time.time() - t0 >= self.wait:
                self.f.close()
                raise SystemExit(f"{self.what}: not admitted — {n} rhost processes on this box (cap {LOCAL_MAX_PROCS}), "
                                 f"{gb:.1f} GB available (floor {LOCAL_MEM_FLOOR_GB:g}). Stop idle sessions (`./rd ls`, `./rd stop R`).")
            time.sleep(2)

    def __exit__(self, *exc):
        time.sleep(0.3)
        self.f.close()
        return False


def sh(cmd, check=True):
    r = subprocess.run(cmd, shell=isinstance(cmd, str), text=True)
    if check and r.returncode:
        raise SystemExit(f"command failed ({r.returncode}): {cmd}")
    return r


def _die_with_parent():
    """preexec: the child gets SIGTERM when rhost.py dies (even by SIGKILL) — an orphaned ssh would keep a Windows
    batch's lease alive"""
    import ctypes
    try:
        ctypes.CDLL(None).prctl(1, 15)     # PR_SET_PDEATHSIG, SIGTERM
    except (OSError, AttributeError):
        pass


# EVERY ssh / scp client to the Windows box uses these options. Win32-OpenSSH orphans a session whose client goes away
# mid-command and the orphan spins a core; a loaded box then stalls new sessions, whose clients give up too — a
# self-feeding loop that wedged the box twice on 2026-11-17 (33 orphans in the morning: lease-beat kills; 21 in the
# afternoon: scp's ServerAliveCountMax=4 gave up after 60 s of stall, then retried, about once a minute). So a client
# NEVER ends a session on its own: no ServerAlive* (off), no subprocess timeout, no kill; ConnectTimeout only bounds a
# connect that never reached the server (no session exists yet). A truly dead link ends through TCP keepalive (hours).
SSH_OPTS = ["-o", "BatchMode=yes", "-o", "ConnectTimeout=15", "-o", "ServerAliveInterval=0", "-o", "TCPKeepAlive=yes"]

# a connection refused before the session started (sshd's MaxStartups throttling, a flaky wifi link): the remote
# command never ran, so retrying is safe
SSH_PRECONNECT = re.compile(r"kex_exchange_identification|Connection reset by peer|Connection closed by \S+ port|"
                            r"Connection timed out during banner|ssh_exchange_identification")


def _retrying(cmd, attempts=6, **kw):
    for i in range(attempts):
        r = subprocess.run(cmd, **kw)
        if r.returncode != 255 or not SSH_PRECONNECT.search(r.stderr or "") or i == attempts - 1:
            return r
        time.sleep(1.5 * (i + 1))


def ssh_win(ps, timeout=None):
    """run a PowerShell command on the box. NEVER kill the client mid-command (Win32-OpenSSH orphans the session and it
    spins a core: 2026-11-17) — no subprocess timeout, no pdeathsig, its own process group (Ctrl-C reaches rhost.py
    only). Every remote command we send ends on its own (win_job's wait ends at .done / JOB VANISHED, stop_batch is
    bounded); a dead link ends through TCP keepalive (SSH_OPTS). `timeout` is accepted and ignored."""
    r = _retrying(["ssh"] + SSH_OPTS + [WIN, ps],
                  text=True, capture_output=True, start_new_session=True)
    err = "\n".join(l for l in r.stderr.splitlines() if not SSH_NOISE.search(l))
    if r.returncode != 0:
        raise SystemExit(f"ssh win failed ({r.returncode}): {ps[:300]}\n{err}")
    return r.stdout


def scp(src, dst, recursive=False, check=True):
    """one copy to / from the box. Retried ONLY when the connection failed before a session existed (SSH_PRECONNECT);
    a copy that failed mid-transfer is NOT retried — a retry loop against a stalled box is what fed the 2026-11-17
    afternoon wedge (each give-up left a spinning session, each retry opened another). Never killed, no keepalive
    abort (SSH_OPTS)."""
    cmd = ["scp", "-q"] + SSH_OPTS + ["-o", "LogLevel=ERROR"] + (["-r"] if recursive else []) + [src, dst]
    r = _retrying(cmd, text=True, capture_output=True)
    if check and r.returncode != 0:
        raise SystemExit(f"scp failed: {' '.join(cmd)}\n{r.stderr}")
    return r.returncode == 0


def win_job(job_id, ps_path_win, timeout=14400, headless=False):
    """run C:\\...\\x.ps1 in the INTERACTIVE session through the om-rhost queue runner (one batch at a time: FIFO); a
    HEADLESS batch needs no desktop and starts at once in session 0 (WMI, like rd's sessions), beside whatever runs"""
    q = WROOT + "\\queue"
    if headless:
        # the runner's life cycle for one job: <id>.running.ps1 → .out + .done (stop_batch and the wait below know it)
        wrap = (f"$p = Start-Process powershell.exe -ArgumentList '-NoProfile','-ExecutionPolicy','Bypass','-File','{q}\\{job_id}.running.ps1' "
                f"-WindowStyle Hidden -Wait -PassThru -RedirectStandardOutput '{q}\\{job_id}.out' -RedirectStandardError '{q}\\{job_id}.out.err'; "
                f"Get-Content '{q}\\{job_id}.out.err' | Add-Content '{q}\\{job_id}.out'; Set-Content '{q}\\{job_id}.done' $p.ExitCode; "
                f"Remove-Item '{q}\\{job_id}.running.ps1'")
        ps = (f"Set-Content '{q}\\{job_id}.alive' ''; Copy-Item '{ps_path_win}' '{q}\\{job_id}.running.ps1'; "
              f"Set-Content '{q}\\{job_id}.wrap.ps1' '{wrap.replace(chr(39), chr(39) * 2)}'; "
              f"$r = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{{ CommandLine = "
              f"'powershell.exe -NoProfile -ExecutionPolicy Bypass -File {q}\\{job_id}.wrap.ps1' }}; if ($r.ReturnValue) {{ 'WMI start failed'; exit 3 }}; "
              f"while (!(Test-Path '{q}\\{job_id}.done')) {{ Start-Sleep -Milliseconds 200; "
              f"if (!(Test-Path '{q}\\{job_id}.done') -and !(Test-Path '{q}\\{job_id}.running.ps1')) {{ 'JOB VANISHED'; exit 5 }} }}; "
              f"Get-Content '{q}\\{job_id}.out'; Remove-Item '{q}\\{job_id}.*'")
        return ssh_win(ps, timeout=timeout)
    ps = (f"if (!(Get-ScheduledTask -TaskName om-rhost-runner -ErrorAction SilentlyContinue)) {{ 'NO RUNNER: rhost.py setup'; exit 3 }}; "
          f"Set-Content '{q}\\{job_id}.alive' ''; "
          f"Copy-Item '{ps_path_win}' '{q}\\{job_id}.tmp'; Move-Item '{q}\\{job_id}.tmp' '{q}\\{job_id}.job.ps1'; "
          # Windows' sshd leaves this loop running when the client dies: it must end on its own once the job is gone
          # (stop_batch deletes <id>.* — .done included — so waiting for .done alone looped forever)
          f"while (!(Test-Path '{q}\\{job_id}.done')) {{ Start-Sleep -Milliseconds 200; "
          f"if (!(Test-Path '{q}\\{job_id}.done') -and !(Test-Path '{q}\\{job_id}.job.ps1') -and "
          f"!(Test-Path '{q}\\{job_id}.running.ps1')) {{ 'JOB VANISHED'; exit 5 }} }}; "
          f"Get-Content '{q}\\{job_id}.out'; Remove-Item '{q}\\{job_id}.*'")
    return ssh_win(ps, timeout=timeout)


def stop_batch(batch):
    """stop THIS batch's processes (our exe path + the batch id in the command line — never by name: the siblings'
    rhosts run on the same box), let the queue runner finish the job, and clear its queue files"""
    q = WROOT + "\\queue"
    # the job script first: it launches the batch's remaining runs as slots free (stopping only the exes let it
    # start the next ones — a Ctrl-C'd verify kept running for an hour, 2026-11-14)
    # (exclude $PID: THIS command's own powershell carries '<batch>.running.ps1' in its command line too — matching it
    # killed the stop before it reached the exes, the 2026-11-14 "Ctrl-C'd batch kept running" bug)
    ps = (f"Get-CimInstance Win32_Process | Where-Object {{ $_.Name -eq 'powershell.exe' -and $_.ProcessId -ne $PID -and "
          f"$_.CommandLine -like '*-File*\\queue\\{batch}.running.ps1*' }} | ForEach-Object {{ Stop-Process -Id $_.ProcessId -Force; "
          f"\"stopped job pid $($_.ProcessId)\" }}; "
          f"Get-CimInstance Win32_Process | Where-Object {{ $_.ExecutablePath -like '{WROOT}\\bin\\*\\{WEXE}' -and "
          f"$_.CommandLine -like '*\\runs\\{batch}\\*' }} | ForEach-Object {{ Stop-Process -Id $_.ProcessId -Force; "
          f"\"stopped pid $($_.ProcessId)\" }}; Remove-Item '{q}\\{batch}.job.ps1' -ErrorAction SilentlyContinue; "
          f"$t = 0; while ((Test-Path '{q}\\{batch}.running.ps1') -and $t -lt 150) {{ Start-Sleep -Milliseconds 200; $t++ }}; "
          f"Remove-Item '{q}\\{batch}.*' -ErrorAction SilentlyContinue; 'queue clear'")
    return ssh_win(ps, timeout=120)


# ---------------------------------------------------------------- build/stage
def cmd_build(a=None):
    sh(["bash", os.path.join(HERE, "build.sh")] + (["--product"] if a and a.product else []))


def cmd_stage(a=None):
    ssh_win(f"New-Item -ItemType Directory -Force {WROOT}\\bin\\cfg,{WROOT}\\runs,{WROOT}\\queue,{WROOT}\\game | Out-Null; exit 0")
    # content-addressed (bin\\<sha12>\\om-rhost.exe): a running batch or live session locks its exe, a new build goes beside it
    # (uploaded under a temporary name, then renamed: another checkout staging the same build never sees half a file)
    sha = exe_sha12()
    d, new = f"{WROOT}\\bin\\{sha}", f"new-{os.getpid()}.exe"
    if "HAVE" not in ssh_win(f"New-Item -ItemType Directory -Force {d} | Out-Null; if (Test-Path '{d}\\{WEXE}') {{ 'HAVE' }}; exit 0"):
        scp(os.path.join(BUILD, "rhost.exe"), f"{WIN}:C:/om-rhost/bin/{sha}/{new}")
        ssh_win(f"if (Test-Path '{d}\\{WEXE}') {{ Remove-Item '{d}\\{new}' }} else {{ Move-Item '{d}\\{new}' '{d}\\{WEXE}' }}; exit 0")
    for f in os.listdir(os.path.join(HERE, "cfg")):
        scp(os.path.join(HERE, "cfg", f), f"{WIN}:C:/om-rhost/bin/cfg/{f}")
    for f in ("runner.ps1", "install-runner.ps1", "stage-game.ps1"):
        scp(os.path.join(HERE, "win", f), f"{WIN}:C:/om-rhost/{f}")
    print("staged", BUILD, "->", WROOT)


def staged_shas():
    """the builds some checkout of this repo (any git worktree) staged last: never pruned"""
    out = subprocess.run(["git", "-C", ROOT, "worktree", "list", "--porcelain"], capture_output=True, text=True).stdout
    keep = set()
    for d in [l[9:] for l in out.splitlines() if l.startswith("worktree ")] + [ROOT]:
        try:
            keep.add(open(os.path.join(d, "build", "rhost", ".staged")).read().strip())
        except OSError:
            pass
    return {k for k in keep if re.fullmatch(r"[0-9a-f]{12}", k)}


BIN_KEEP_H = float(os.environ.get("RHOST_BIN_KEEP_H", "48"))


def prune_bins(hours=BIN_KEEP_H):
    """drop C:\\om-rhost\\bin\\<sha12> builds not used for HOURS (every batch start touches its build's dir). Kept: the
    build each checkout staged last; one a live process runs from cannot be deleted (the exe is locked)."""
    keep = ",".join(f"'{k}'" for k in sorted(staged_shas() | ({exe_sha12()} if os.path.exists(os.path.join(BUILD, "rhost.exe")) else set())))
    return ssh_win(f"$keep = @({keep}); $c = (Get-Date).AddHours(-{hours}); $n = 0; Get-ChildItem {WROOT}\\bin -Directory | "
                   f"Where-Object {{ $_.Name -match '^[0-9a-f]{{12}}$' -and $keep -notcontains $_.Name -and $_.LastWriteTime -lt $c }} | "
                   f"ForEach-Object {{ $e = Join-Path $_.FullName '{WEXE}'; try {{ if (Test-Path $e) {{ [IO.File]::Delete($e) }}; "
                   f"Remove-Item -Recurse -Force $_.FullName -ErrorAction Stop; $n++ }} catch {{ }} }}; \"pruned $n build(s)\"").strip()


def cmd_setup(a):
    cmd_build()
    cmd_stage()
    print(ssh_win(f"powershell -NoProfile -ExecutionPolicy Bypass -File {WROOT}\\install-runner.ps1"))
    print(ssh_win(f"powershell -NoProfile -ExecutionPolicy Bypass -File {WROOT}\\stage-game.ps1"))
    open(os.path.join(BUILD, ".staged"), "w").close()


def unset_build():
    """from here on this process runs a second build, beside the usual one: every local that the port's C never sets holds fe fe fe fe, so what an
    unset local leaves in the game's state can be told from what the code computed (rhs.py "unset")"""
    global BUILD
    BUILD = os.path.join(ROOT, "build", "rhost-unset")
    os.makedirs(BUILD, exist_ok=True)
    os.environ["RHOST_BUILD_DIR"], os.environ["RHOST_P3_CFLAGS"] = BUILD, "-ftrivial-auto-var-init=pattern"
    for m in ("rhost", "__main__"):             # (bunker.py imports this file under its own name)
        if hasattr(sys.modules.get(m), "rhost_stale"):
            sys.modules[m].BUILD = BUILD


def rhost_stale():
    exe = os.path.join(BUILD, "rhost.exe")
    if not os.path.exists(exe):
        return True
    t = os.path.getmtime(exe)
    return any(os.path.getmtime(os.path.join(HERE, f)) > t for f in os.listdir(HERE) if f.endswith((".c", ".h", ".sh", ".x")) or f == "build.py") or \
        any(os.path.getmtime(f) > t for f in glob.glob(os.path.join(ROOT, "src", "*.[ch]")) +
            [f for t in ("p3", "sgl", "archiver", "aim", "vto", "schnell") for f in glob.glob(os.path.join(ROOT, "src", t, "**", "*.*"), recursive=True)] + [os.path.join(ROOT, "tools", "port", "link_syms.py")])


def ensure_staged():
    """build if stale; stage when the build (by sha) or the runner / cfg files changed since the last stage"""
    exe = os.path.join(BUILD, "rhost.exe")
    stamp = os.path.join(BUILD, ".staged")
    if rhost_stale():
        cmd_build()
    newest = max([os.path.getmtime(exe)] + [os.path.getmtime(os.path.join(HERE, d, f)) for d in ("win", "cfg")
                                            for f in os.listdir(os.path.join(HERE, d))])
    if not os.path.exists(stamp) or os.path.getmtime(stamp) < newest or open(stamp).read().strip() != exe_sha12():
        cmd_stage()
        open(stamp, "w").write(exe_sha12())


# ---------------------------------------------------------------- scenarios
def trace_meta(tr):
    meta = {}
    for line in open(tr):
        line = line.strip()
        if line.startswith("{") and '"meta"' in line:
            meta.update(json.loads(line)["meta"])
    return meta


def scenario_trace(name):
    """→ (trace path, its dir)"""
    if name.endswith(".jsonl") and os.path.exists(name):
        tr = os.path.abspath(name)
        return tr, os.path.dirname(tr)
    d = os.path.join(SCEN, name)
    return os.path.join(d, "trace.jsonl"), d


def scenario_inputs(name):
    """→ (trace path, the disk blob / save dir it starts from, or None). A missing blob whose savefile line names
    the scenario it came from ({"savefile": ..., "from": SCEN}) is rebuilt by replaying SCEN (blobs are gitignored)."""
    tr, d = scenario_trace(name)
    if not os.path.exists(tr):
        raise SystemExit(f"no trace: {tr}")
    save = None
    for line in open(tr):
        line = line.strip()
        if line.startswith("{") and '"savefile"' in line:
            ref = json.loads(line)
            save = None if ref["savefile"] == "@fresh" else os.path.normpath(os.path.join(d, ref["savefile"]))
            if save and not os.path.exists(save) and os.path.exists(os.path.join(SAVES, os.path.basename(save))):
                save = os.path.join(SAVES, os.path.basename(save))   # a worktree: the blobs live in the main checkout
            if save and not os.path.exists(save):
                if not ref.get("from"):
                    ref["from"] = saves_index().get(os.path.basename(save))
                if not ref.get("from"):
                    raise SystemExit(f"{name}: its save {save} is missing (and neither the trace nor "
                                     f"{os.path.relpath(SAVES_INDEX, ROOT)} names a scenario to rebuild it from)")
                print(f"[{name} starts from a save {ref['from']} ends with; not in {os.path.relpath(SAVES, ROOT)}: rebuilding]")
                got = end_save(ref["from"])
                if os.path.basename(got) != os.path.basename(save):
                    raise SystemExit(f"{name}: {ref['from']} now ends with {os.path.basename(got)}, not the recorded "
                                     f"{os.path.basename(save)} (its replay changed: rerecord, or restore the blob)")
                save = got
    return tr, save


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def store_disk(src, prefix=""):
    """the files under SRC (a run's disk dir; prefix "save/" for a bare save dir) → the blob in _saves holding them,
    None when SRC has no file. The blob is a canonical .tgz (members sorted, no times / owners), named by the sha256
    of its tar bytes, so the same disk state is one file whichever run produced it."""
    entries = []
    for dp, dns, fns in os.walk(src):
        for n in dns + fns:
            full = os.path.join(dp, n)
            entries.append((prefix + os.path.relpath(full, src).replace(os.sep, "/"), full))
    if not any(os.path.isfile(f) for _, f in entries):
        return None
    raw = io.BytesIO()
    with tarfile.open(fileobj=raw, mode="w", format=tarfile.USTAR_FORMAT) as t:
        for rel, full in sorted(entries, key=lambda e: e[0].lower()):
            ti = tarfile.TarInfo(rel)
            ti.mtime, ti.uid, ti.gid, ti.uname, ti.gname = 0, 0, 0, "", ""
            if os.path.isdir(full):
                ti.type, ti.mode = tarfile.DIRTYPE, 0o755
                t.addfile(ti)
            else:
                ti.mode, ti.size = 0o644, os.path.getsize(full)
                with open(full, "rb") as f:
                    t.addfile(ti, f)
    data = raw.getvalue()
    blob = os.path.join(SAVES, hashlib.sha256(data).hexdigest() + BLOB_SUFFIX)
    if not os.path.exists(blob):
        os.makedirs(SAVES, exist_ok=True)
        open(blob + ".tmp", "wb").write(gzip.compress(data, mtime=0))
        os.replace(blob + ".tmp", blob)
    return blob


def blob_files(blob):
    """'save/Kam/AUTO.pat 193236, ...' — what a blob holds"""
    with tarfile.open(blob) as t:
        return ", ".join(f"{m.name} {m.size}" for m in t.getmembers() if m.isfile())


def save_arg(s):
    """--save S → a blob: a .disk.tgz path, a save dir (the game's save\\: stored as a blob), a scenario name (the disk
    it starts from) or a unique sha prefix of a blob in _saves"""
    if os.path.isdir(s):
        blob = store_disk(s, prefix="save/")
        if not blob:
            raise SystemExit(f"--save {s}: no files in that save dir")
        return blob
    if os.path.isfile(s):
        return os.path.abspath(s)
    if os.path.exists(scenario_trace(s)[0]):
        save = scenario_inputs(s)[1]
        if not save:
            raise SystemExit(f"--save {s}: that scenario starts fresh (use --from {s} for the disk it ends with)")
        return save
    hits = [f for f in (os.listdir(SAVES) if os.path.isdir(SAVES) else []) if f.startswith(s) and f.endswith(BLOB_SUFFIX)]
    if len(hits) != 1:
        raise SystemExit(f"--save {s}: not a path, scenario or _saves sha" + (f" ({len(hits)} blobs match)" if hits else ""))
    return os.path.join(SAVES, hits[0])


def endsave_db():
    return json.load(open(ENDSAVES)) if os.path.exists(ENDSAVES) else {}


def end_save(name, refresh=False):
    """the disk state scenario NAME ends with (its saves + P2.CFG): replayed hidden in rhost, or cached by the trace's
    sha256 (the trace includes its savefile line, so its start state too) → the blob's path"""
    cut = None
    if "@" in name:                       # "SCEN@F": the disk SCEN's replay holds at frame F (an rd endsave taken
        name, f = name.rsplit("@", 1)     # mid-movie: the filed scenario runs on past it)
        cut = int(f)
    tr, start = scenario_inputs(name)
    key = sha256_file(tr) + (f"@{cut}" if cut else "")
    e = endsave_db().get(key)
    if e and not refresh and os.path.exists(os.path.join(SAVES, e["save"])):
        print(f"[{name} ends with {e['save'][:16]} (f{e['frame']}; cached in {os.path.relpath(ENDSAVES, ROOT)})]")
        return os.path.join(SAVES, e["save"])
    print(f"[replaying {name} (hidden) for the disk state it ends with]", flush=True)
    a = argparse.Namespace(jobs=1, frames=cut)
    batch, bdir, res, out = run_batch(a, [(name, tr, start)], "endsave-" + name, fetch=("rhost.log", "disk/"))
    r = res.get(name, {})
    if r.get("status") != "ok":
        raise SystemExit(f"{name}: the replay did not finish ok ({r or out[-2000:]})")
    blob = store_disk(os.path.join(bdir, name, "disk"))
    if not blob:
        raise SystemExit(f"{name} leaves no file on disk: nothing to start from")
    if cut:
        if r.get("frame") != cut:
            raise SystemExit(f"{name}@{cut}: the replay stopped at f{r.get('frame')}")
        db = endsave_db()
        db[key] = {"save": os.path.basename(blob), "frame": cut, "scenario": f"{name}@{cut}"}
        json.dump(db, open(ENDSAVES + ".tmp", "w"), indent=1, sort_keys=True)
        os.replace(ENDSAVES + ".tmp", ENDSAVES)
        print(f"[{name}@{cut} holds {os.path.basename(blob)[:16]}: {blob_files(blob)}]")
        return blob
    remember_end_save(tr, blob, r.get("frame"), name)
    rec = trace_meta(tr).get("disk")
    if rec:
        same = rec == os.path.basename(blob).split(".")[0]
        print(f"[the recording itself ended with {rec[:16]}: {'the replay matches it' if same else 'the replay DIFFERS'}]")
    print(f"[{name} ends with {os.path.basename(blob)[:16]} (f{r.get('frame')}): {blob_files(blob)}]")
    return blob


def remember_end_save(trace, blob, frame, name):
    db = endsave_db()
    db[sha256_file(trace)] = {"save": os.path.basename(blob), "frame": frame, "scenario": name}
    os.makedirs(SAVES, exist_ok=True)
    json.dump(db, open(ENDSAVES + ".tmp", "w"), indent=1, sort_keys=True)
    os.replace(ENDSAVES + ".tmp", ENDSAVES)
    b = os.path.basename(blob)
    starts = None
    for line in open(trace):
        if '"savefile"' in line:
            starts = os.path.basename(json.loads(line)["savefile"])
            break
        if line.startswith('{"frame"'):
            break
    # a scenario that ends with the blob it started from (no in-game save) is no producer: it would recurse
    if name and starts != b and os.path.isdir(os.path.join(SCEN, name)):
        idx = saves_index()
        if idx.get(b) != name and (b not in idx or not os.path.isdir(os.path.join(SCEN, idx[b]))):
            idx[b] = name
            json.dump(idx, open(SAVES_INDEX + ".tmp", "w"), indent=1, sort_keys=True)
            os.replace(SAVES_INDEX + ".tmp", SAVES_INDEX)


def capture_end_saves(a, runs, bdir, res):
    """every pure retail replay that ran its whole trace stores the disk state it ended with (_saves + the endsaves
    cache, so `record --from` needs no extra replay) → {run: blob}. Hybrid (replace:), --attach, other-pace and --frames-cut runs don't."""
    if "replace" in (getattr(a, "hook", None) or "") + (getattr(a, "port", None) or "") or getattr(a, "frames", None) or getattr(a, "attach", None) \
            or re.search(r"--(attach|turn-ms|sim-rng)\b", getattr(a, "extra", None) or ""):
        return {}
    got = {}
    for name, trace, save, *over in runs:
        r = res.get(name, {})
        if not trace or over or r.get("status") != "ok" or r.get("complete") != "1":
            continue
        blob = store_disk(os.path.join(bdir, name, "disk"))
        if blob:
            remember_end_save(trace, blob, r.get("frame"), name)
            got[name] = blob
    return got


def stage_save(save, rdir):
    """a run's starting disk → <rundir>\\disk: a blob (game-relative members) or a bare save dir (→ disk\\save)"""
    dst = os.path.join(rdir, "disk")
    if os.path.isdir(save):
        shutil.copytree(save, os.path.join(dst, "save"))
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
                    ("shot_range", "--shot-range"),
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
    if getattr(a, "headless", False) or getattr(a, "target", "win") != "win":   # wine / bunker are always headless
        args += ["--headless"]
    if getattr(a, "extra", None):
        args += shlex.split(a.extra)
    return args


LEASE_S = int(os.environ.get("RHOST_LEASE_S", "180"))
BEAT_S = 20


class lease_beat:
    """`with lease_beat(batch):` — renew C:\\om-rhost\\queue\\<batch>.alive from THIS process every BEAT_S s. The
    renewal must come from here: Windows' sshd leaves a remote command running after its client is gone (measured
    2026-11-16), so a loop on the box would renew forever. rhost.py dies → the lease lapses → go.ps1 stops its runs."""
    def __init__(self, batch):
        self.alive = f"{WROOT}\\queue\\{batch}.alive"

    def __enter__(self):
        import threading
        self.stop = threading.Event()
        self.t = threading.Thread(target=self.beat, daemon=True)
        self.t.start()
        return self

    # One SHORT command per beat, never killed and never overlapping. (2026-11-17: the old beat killed its ssh after 40 s;
    # on a loaded box PowerShell took longer and every kill orphaned a Win32-OpenSSH session process spinning a core — 33
    # of them, ssh down. A stdin-fed single session doesn't work either: PowerShell over Win32-OpenSSH sees stdin lines
    # only at EOF, and didn't exit on EOF.) A beat still running when the next is due is simply skipped; one in flight
    # when rhost.py dies finishes on its own (own process group, no pdeathsig) — it renews once more at most.
    def beat(self):
        self.p = None
        ps = f"if (Test-Path '{self.alive}') {{ [IO.File]::SetLastWriteTime('{self.alive}', (Get-Date)) }}"
        while not self.stop.wait(BEAT_S):
            if self.p is not None and self.p.poll() is None:
                continue
            try:
                self.p = subprocess.Popen(["ssh"] + SSH_OPTS + [WIN, ps],
                                          stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                          stderr=subprocess.DEVNULL, start_new_session=True)
            except OSError:
                self.p = None

    def __exit__(self, *exc):
        self.stop.set()                         # an in-flight beat is left to finish (never kill an ssh client)
        return False


EXCLUDE = os.path.join(ROOT, "tools", "port", "exclude.tsv")


def port_spec(spec):
    """a --port spec → what the run's port.txt holds: @FILEs of this machine inlined, and, when it selects wholesale (all /
    a range), tools/port/exclude.tsv's rows left out (a function asked for by name or in a file always runs)"""
    if not spec:
        return ""
    out, whole, mode = [], False, "replace:"
    for tok in re.split(r"[,\s]+", spec.strip()):
        tok = re.sub(r"^(shadow):(.*?)@([\d/]+)$", r"\1@\3:\2", tok)       # shadow:all@8/40 = shadow@8/40:all
        m = re.match(r"(!?)((?:replace|shadow)(?:@[\d/]+)?:)?(.*)$", tok)
        neg, md, sel = m.group(1), m.group(2) or "", m.group(3)
        if not neg and md:
            mode = md
        if sel.startswith("@"):
            for l in open(sel[1:]):
                if l.strip() and not l.startswith("#"):
                    out.append(f"{neg}{md if neg else mode}{l.split()[0]}")
            continue
        whole |= not neg and (sel == "all" or sel in MODULES or bool(re.fullmatch(r"(0x)?[0-9a-fA-F]+-(0x)?[0-9a-fA-F]+", sel)))
        out.append(tok)
    if whole and os.path.exists(EXCLUDE):
        for l in open(EXCLUDE):
            c = l.rstrip("\n").split("\t")
            if len(c) >= 2 and not l.startswith(("#", "va\t")):
                out.append(f"!{'' if c[1] == 'both' else c[1] + ':'}{c[0]}")
    return "\n".join(out) + "\n"


# IDA target → (its .text there, bytes, how far rhost's fixed slot (rh_load.c) is from the listing's base)
# name: .text, its size, what to add to the IDA export's addresses (rh_port.c MT; tools/port/emit.py REBASE)
MODULES = {"p3": (0x401000, 0x2682C5, 0), "sgl": (0x05001000, 0x4E2F2, 0), "archiver": (0x05101000, 0x15000, 0x05100000 - 0x10000000),
           "aim": (0x05142000, 0x16000, 0x05140000 - 0x10000000), "vto": (0x05181000, 0x11000, 0x05180000 - 0x10000000),
           "schnell": (0x05201000, 0x114EE0, 0x05200000 - 0x10000000)}


def lib_starts():
    """{target: where its static MFC / CRT begins} (rh_port.c MT)"""
    s = open(os.path.join(HERE, "rh_port.c")).read()
    return {t: int(l, 16) for t, l in re.findall(r'\{ "\w+\.\w+", "(\w+)", 0x\w+u, 0x\w+u, (0x\w+?)u \}', s)}


def module_of(va):
    """the module a function lies in, whatever the section (the SGL's hand-written one lies behind its data)"""
    return "p3" if va < 0x1000000 else next((t for t, (lo, n, _) in MODULES.items() if t != "p3" and lo & ~0xffff <= va < (lo & ~0xffff) + {"sgl": 0xb0000, "schnell": 0x150000}.get(t, 0x40000)), "?")


def ida_funcs(targets=("p3",)):
    """[(va, size, name, flirt)] (the IDA export), at rhost's addresses"""
    out = []
    for t in targets:
        p = os.path.join(IDA_DIR, t, "functions_ida.tsv")
        if not os.path.exists(p):
            raise SystemExit(f"{p} is missing: tools/ida/ida.py export")
        out += [(int(c[0], 16) + MODULES[t][2], int(c[1]), c[2], c[3] == "1") for c in (l.split("\t") for l in open(p).read().splitlines()[1:])]
    return out


def funcs_txt(path):
    with open(path, "w") as f:
        f.writelines(f"{va:08x} {size} {re.sub(r'[^!-~]', '_', name)[:120]}\n" for va, size, name, _ in ida_funcs(MODULES))


def keeps_txt(path):
    """the functions whose callers count on ecx (1) / edx (2) surviving the call (tools/port/retuse.py) → "va mask" at rhost's addresses"""
    with open(path, "w") as f:
        for t in MODULES:
            p = os.path.join(IDA_DIR, t, "keeps.tsv")
            if not os.path.exists(p):
                print(f"note: no {p} (tools/port/retuse.py --target {t}): ports of {t} may destroy ecx / edx their retail callers count on")
                continue
            for c in (l.split("\t") for l in open(p).read().splitlines()[1:]):
                f.write(f"{int(c[0], 16) + MODULES[t][2]:08x} {sum({'ecx': 1, 'edx': 2}[r] for r in c[1].split(','))}\n")


def code_from(entries, t="p3"):
    """the instructions of a module reached from these addresses (where it was linked) without a call"""
    sys.path.insert(0, os.path.join(ROOT, "tools", "port"))
    import retuse
    code, seen, todo = retuse.Code(retuse.Image(os.path.join(retuse.spsolve.GAME, retuse.spsolve.FILE[t]))), set(), list(entries)
    while todo:
        va = todo.pop()
        while va not in seen:
            i = code.ins(va)
            if i is None:
                break
            seen.add(va)
            if i.kind in ("jmp", "jcc") and i.target is not None and i.target not in entries:
                todo.append(i.target)
            if i.kind in ("jmp", "ret", "stop"):
                break
            va += i.size
    return seen


def insn_bin(t="p3"):
    """one bit per byte of the module's .text: an instruction starts there (from the IDA listing; cached beside the run batches)"""
    asm, out = os.path.join(IDA_DIR, t, "all_ida.asm"), os.path.join(LOCAL_RUNS, f"insn-{t}.bin")
    more = os.path.join(ROOT, "src", t, "port_rows.inc")
    more = more if os.path.exists(more) else asm
    if os.path.exists(out) and os.path.getmtime(out) >= max(os.path.getmtime(asm), os.path.getmtime(more), os.path.getmtime(__file__)):
        return out
    lo, n, delta = MODULES[t]
    lo -= delta
    bits = bytearray(n // 8 + 1)
    with open(asm, errors="replace") as f:
        for m in re.finditer(r"^([0-9a-f]{8})  (\w+)", f.read(), re.M):
            o = int(m.group(1), 16) - lo
            if 0 <= o < n and m.group(2) not in ("db", "dw", "dd", "dq", "align"):
                bits[o >> 3] |= 1 << (o & 7)
    if more != asm:                         # ported functions the listing leaves as bytes (deleting destructors, message handlers): without them neither they
        with open(more) as f:               # nor what they call are shadowed
            entries = [int(m[1], 16) - delta for m in re.finditer(r"^PORT_ROW(?:_C)?\((0x[0-9a-f]+),", f.read(), re.M)]
        for va in code_from([v for v in entries if lo <= v < lo + n and not bits[v - lo >> 3] >> (v - lo & 7) & 1], t):
            if not lo <= va < lo + n:
                continue
            bits[va - lo >> 3] |= 1 << (va - lo & 7)
    os.makedirs(LOCAL_RUNS, exist_ok=True)
    open(out + ".tmp", "wb").write(bits)
    os.replace(out + ".tmp", out)
    return out


def stage_loader(a, rdir):
    """--attach: the mod loader's winmm.dll (a file of this machine) and --attach-dir as its `openmare` folder → <rundir>\\loader, which rhost.exe
    attaches by itself.  A folder per run: its log, its settings and what its mods write are its own"""
    if not getattr(a, "attach", None):
        if getattr(a, "attach_dir", None):
            raise SystemExit("--attach-dir needs --attach DLL")
        return
    d = os.path.join(rdir, "loader")
    os.makedirs(d)
    shutil.copy(a.attach, os.path.join(d, "winmm.dll"))
    if a.attach_dir:
        shutil.copytree(a.attach_dir, os.path.join(d, "openmare"))


def make_batch(a, runs, tag):
    """runs: list of (run_name, trace_path|None, save|None)"""
    batch = f"{datetime.datetime.now():%Y%m%d-%H%M%S}-{tag}-{os.getpid()}"         # the pid: two batches of one second, from two checkouts, shared one remote folder
    bdir = os.path.join(LOCAL_RUNS, batch)
    os.makedirs(bdir)
    lines = ["$ErrorActionPreference = 'Continue'", f"$J = {max(1, a.jobs)}", "$procs = @()",
             # the lease (lease_beat renews <batch>.alive every BEAT_S s from rhost.py): a client that died without
             # stopping the batch (SIGKILL, a dropped link, a crashed agent) lets it run on — stop our runs and exit
             f"$alive = '{WROOT}\\queue\\{batch}.alive'",
             "function Check-Lease { if ((Test-Path $alive) -and ((Get-Date) - (Get-Item $alive).LastWriteTime).TotalSeconds "
             f"-gt {LEASE_S}) {{ $procs | Where-Object {{ !$_.HasExited }} | ForEach-Object {{ Stop-Process -Id $_.Id -Force }}; "
             "Write-Output 'LEASE EXPIRED: the client is gone, batch stopped'; exit 4 } }"]
    names, port_used = [], bool(getattr(a, "need_funcs", False) or "--alloc-log" in (getattr(a, "extra", "") or ""))
    for name, trace, save, *over in runs:      # over: [hook spec[, port spec]] — a per-run --hook / --port
        rdir = os.path.join(bdir, name)
        os.makedirs(rdir)
        if os.path.exists(VOLATILE):
            shutil.copy(VOLATILE, os.path.join(rdir, "volatile.txt"))
        if save:
            stage_save(save, rdir)
        stage_loader(a, rdir)
        run_win = f"{WROOT}\\runs\\{batch}\\{name}"
        trace_win = None
        if trace:
            shutil.copy(trace, os.path.join(rdir, "trace.jsonl"))
            trace_win = f"{run_win}\\trace.jsonl"
        if getattr(a, "coverage_file", None):
            shutil.copy(a.coverage_file, os.path.join(rdir, "coverage_in.txt"))
        saved_hook = getattr(a, "hook", None)
        if over and over[0] is not None:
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
        ps = port_spec(over[1] if len(over) > 1 else getattr(a, "port", None))
        if ps:                                 # no option: rhost.exe finds the file (the command line stays the same)
            open(os.path.join(rdir, "port.txt"), "w").write(ps)
            port_used = True
        args += ["--hook", f"@{run_win}\\hooks.txt"]
        open(os.path.join(rdir, "argv.json"), "w").write(json.dumps(args))
        ps_args = ",".join("'" + x.replace("'", "''") + "'" for x in args)
        lines.append(f"while (@($procs | Where-Object {{ !$_.HasExited }}).Count -ge $J) {{ Check-Lease; Start-Sleep -Milliseconds 50 }}")
        lines.append(f"$procs += Start-Process -FilePath '{WROOT}\\bin\\{exe_sha12()}\\{WEXE}' -ArgumentList @({ps_args}) -PassThru "
                     f"-WindowStyle Hidden -RedirectStandardOutput '{run_win}\\stdout.txt' -RedirectStandardError '{run_win}\\stderr.txt'")
        names.append(name)
    if port_used:
        funcs_txt(os.path.join(bdir, "funcs.txt"))
        keeps_txt(os.path.join(bdir, "keeps.txt"))
        for t in MODULES:
            shutil.copy(insn_bin(t), os.path.join(bdir, f"insn-{t}.bin"))
    lines.append("while (@($procs | Where-Object { !$_.HasExited }).Count -gt 0) { Check-Lease; Start-Sleep -Milliseconds 200 }")
    for name in names:
        run_win = f"{WROOT}\\runs\\{batch}\\{name}"
        lines.append(f"Write-Output '=== {name}'")
        lines.append(f"if (Test-Path '{run_win}\\rhost.log') {{ Select-String -Path '{run_win}\\rhost.log' -Pattern 'RESULT|FATAL|DIVERGE|hook-result|port-total|oracle-result|MessageBox|STALL|STANDALONE' | ForEach-Object {{ $_.Line }} }}")
        lines.append(f"if (Test-Path '{run_win}\\stderr.txt') {{ Get-Content '{run_win}\\stderr.txt' -TotalCount 5 }}")
    open(os.path.join(bdir, "go.ps1"), "w").write("\r\n".join(lines) + "\r\n")
    return batch, bdir


PRUNE_HOURS = float(os.environ.get("RHOST_PRUNE_HOURS", "12"))
_pruned = False


def prune(hours):
    """drop C:\\om-rhost\\runs\\* older than `hours` (record runs and `drive`, rd's live sessions, kept): every batch
    leaves its run dirs there"""
    ps = (f"$c = (Get-Date).AddHours(-{hours}); $n = 0; Get-ChildItem {WROOT}\\runs -Directory -ErrorAction SilentlyContinue | "
          f"Where-Object {{ $_.LastWriteTime -lt $c -and $_.Name -notmatch '-record-' -and $_.Name -ne 'drive' }} | "
          f"ForEach-Object {{ Remove-Item -Recurse -Force $_.FullName -ErrorAction SilentlyContinue; $n++ }}; \"pruned $n\"")
    return ssh_win(ps).strip()


def log_tail(p, n=4096):
    with open(p, "rb") as f:
        f.seek(max(0, os.path.getsize(p) - n))
        return f.read()


def run_batch_wine(a, runs, tag, fetch=()):
    """the same batch layout, run on this host under wine, headless (no X server), -j at a time"""
    import concurrent.futures
    global LOCAL_RUNS
    exe = wine_stage()
    saved, LOCAL_RUNS = LOCAL_RUNS, os.path.join(WINE_ROOT, "runs")
    try:
        batch, bdir = make_batch(a, runs, tag)
    finally:
        LOCAL_RUNS = saved
    env = wine_env()
    import threading
    stop, live = threading.Event(), {}
    # a run dies with its worker thread (rhost.py killed, even by SIGKILL): its session would otherwise run on for hours
    pdeath = ["setpriv", "--pdeathsig", "TERM"] if shutil.which("setpriv") else []

    def one(i):
        name = runs[i][0]
        if stop.is_set():
            return f"=== {name}\ninterrupted"
        rdir = os.path.join(bdir, name)
        argv = json.load(open(os.path.join(rdir, "argv.json")))
        log, so_path = os.path.join(rdir, "rhost.log"), os.path.join(rdir, "stdout.txt")
        with open(so_path, "w") as so, admit_local(wait=4 * 3600, what=f"wine run {name}"):
            if stop.is_set():
                return f"=== {name}\ninterrupted"
            p = subprocess.Popen(pdeath + ["wine", exe] + argv, stdout=so, stderr=subprocess.DEVNULL, env=env, cwd=rdir,
                                 start_new_session=True)
            live[i] = p
        # a finished run can hang in wine's process teardown: RESULT in its log is the end — 20 s, then kill the group
        t0, done_at = time.time(), None
        while p.poll() is None:
            time.sleep(0.5)
            if done_at is None and os.path.exists(log) and b"\nRESULT " in log_tail(log):
                done_at = time.time()
            if stop.is_set() or (done_at and time.time() - done_at > 20) or time.time() - t0 > getattr(a, "wine_timeout", 14400):
                try:
                    os.killpg(p.pid, 9)
                except ProcessLookupError:
                    pass
                p.wait()
                reap_wine_orphans(min_age=5, quiet=True)   # the group kill can take the wineserver, not its children
                break
        out = [f"=== {name}"]
        if os.path.exists(log):
            out += [l.rstrip("\n") for l in open(log, errors="replace")
                    if re.search(r"RESULT|FATAL|DIVERGE|hook-result|port-total|oracle-result|MessageBox|STALL|STANDALONE", l)]
        return "\n".join(out)

    t0 = time.time()
    import signal

    def as_interrupt(sig, frame):
        raise KeyboardInterrupt(f"signal {sig}")
    old = {sg: signal.signal(sg, as_interrupt) for sg in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP)}
    ex = concurrent.futures.ThreadPoolExecutor(max_workers=max(1, a.jobs))
    try:
        out = "\n".join(ex.map(one, range(len(runs))))
    except KeyboardInterrupt:
        for sg in old:
            signal.signal(sg, signal.SIG_IGN)
        stop.set()
        for p in list(live.values()):
            try:
                os.killpg(p.pid, 9)
            except ProcessLookupError:
                pass
        ex.shutdown(wait=True, cancel_futures=True)
        reap_wine_orphans(min_age=5, quiet=True)
        print(f"\ninterrupted: wine batch {batch} stopped ({len(live)} run(s) started)", flush=True)
        raise SystemExit(130)
    finally:
        for sg, h in old.items():
            signal.signal(sg, h)
    ex.shutdown(wait=True)
    results, cur = {}, None
    for line in out.splitlines():
        if line.startswith("=== "):
            cur = line[4:].strip()
        elif cur and line.startswith("RESULT"):
            results[cur] = dict(kv.split("=", 1) for kv in line.split()[1:] if "=" in kv)
        elif cur and line.strip():
            results.setdefault(cur + "#notes", []).append(line.strip())
    print(f"[wine batch {batch}: {len(runs)} run(s) in {time.time() - t0:.1f}s (-j{a.jobs}, headless) → {bdir}]")
    return batch, bdir, results, out


def bunker():
    """tools/bunker/bunker.py: --target bunker (headless under wine on the temporary NixOS box, one bounded pool)"""
    sys.path.insert(0, os.path.join(ROOT, "tools", "bunker"))
    import bunker as bk
    return bk


def run_batch(a, runs, tag, fetch=("rhost.log",)):
    global _pruned
    local_disk_check()                  # every target writes its results here (wine runs here too)
    if getattr(a, "target", "win") == "wine":
        return run_batch_wine(a, runs, tag, fetch)
    if getattr(a, "target", "win") == "bunker":
        return bunker().run_batch(a, runs, tag, fetch)
    ensure_staged()
    if not _pruned and PRUNE_HOURS > 0:
        prune(PRUNE_HOURS)
        prune_bins()
        _pruned = True
    sshd_breaker()
    if "HAVE" not in ssh_win(f"$d = '{WROOT}\\bin\\{exe_sha12()}'; if (Test-Path \"$d\\{WEXE}\") {{ (Get-Item $d).LastWriteTime = Get-Date; 'HAVE' }}; exit 0"):
        cmd_stage()                     # the box lost this build (pruned by hand, a new box)
    batch, bdir = make_batch(a, runs, tag)
    scp(bdir, f"{WIN}:C:/om-rhost/runs/", recursive=True)
    t0 = time.time()
    import signal

    def as_interrupt(sig, frame):
        raise KeyboardInterrupt(f"signal {sig}")
    # SIGINT too: a background `&` job starts with SIGINT ignored, and Python inherits that
    old = {sg: signal.signal(sg, as_interrupt) for sg in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP)}
    try:
        with lease_beat(batch):
            out = win_job(batch, f"{WROOT}\\runs\\{batch}\\go.ps1", headless=getattr(a, "headless", False) and not getattr(a, "show", False) and not os.environ.get("RHOST_QUEUE"))
    except KeyboardInterrupt:
        for sg in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
            signal.signal(sg, signal.SIG_IGN)
        print(f"\ninterrupted: stopping batch {batch} on the Windows box ...", flush=True)
        print(stop_batch(batch).strip(), flush=True)
        raise SystemExit(130)
    finally:
        for sg, h in old.items():
            signal.signal(sg, h)
    results, cur = {}, None
    for line in out.splitlines():
        if line.startswith("=== "):
            cur = line[4:].strip()
        elif cur and line.startswith("RESULT"):
            results[cur] = dict(kv.split("=", 1) for kv in line.split()[1:] if "=" in kv)
        elif cur and line.strip():
            results.setdefault(cur + "#notes", []).append(line.strip())
    fetch_batch(batch, bdir, [r[0] for r in runs], fetch)
    print(f"[batch {batch}: {len(runs)} run(s) in {time.time() - t0:.1f}s (-j{a.jobs}) → {bdir}]")
    return batch, bdir, results, out


SSHD_MAX = int(os.environ.get("RHOST_SSHD_MAX", "12"))
C_FREE_MIN_GB = float(os.environ.get("RHOST_C_FREE_MIN_GB", "4"))       # the Windows box's C:
LOCAL_FREE_MIN_GB = float(os.environ.get("RHOST_LOCAL_FREE_MIN_GB", "5"))  # maximus (wine runs, rd wine sessions)
DISK_LOW_EXIT = 75


def disk_refuse(host, where, free_gb, need_gb):
    """a run must not start on a host short of disk (2026-11-17: the Windows box's C: filled up and wedged it). Exits
    with DISK_LOW_EXIT and a message for the AGENT that hit it: stop and hand it to the orchestrator."""
    print(f"""
DISK LOW — {host}: {where} has {free_gb:g} GB free (< {need_gb:g} GB). Runs refuse to start on it.
If you are an agent (a driver / subagent): STOP your task here. Do NOT retry, do NOT delete files anywhere, do NOT
raise the limit (RHOST_*_FREE_MIN_GB) and do NOT switch hosts (RD_HOST) to get around it. Report to the orchestrator,
verbatim:  "DISK LOW on {host} ({where}, {free_gb:g} GB free): fix disk space before I continue."  and end your turn;
the orchestrator resumes you once space is back.
Orchestrator: free OUR space (`rhost.py prune --hours 0` for the Windows runs dir, `offload park` for local run
batches, `python3 tools/bunker/bunker.py status`), ask the owner for anything that is not ours, then resume the agent.
""", file=sys.stderr, flush=True)
    raise SystemExit(DISK_LOW_EXIT)


def local_disk_check():
    """maximus: the wine runs and rd's local sessions write under WINE_ROOT / LOCAL_RUNS"""
    for d in (WINE_ROOT, LOCAL_RUNS):
        os.makedirs(d, exist_ok=True)
        free = shutil.disk_usage(d).free / 2 ** 30
        if free < LOCAL_FREE_MIN_GB:
            disk_refuse("maximus", d, round(free, 1), LOCAL_FREE_MIN_GB)


def sshd_breaker():
    """refuse to start Windows work on a box that is wedging. 2026-11-17 afternoon: C: filled up, and from then EVERY new
    Win32-OpenSSH session spun a core from birth (CPU time = age; sessions born after space was freed: ~0) — the
    client gave up, retried, and each retry added a spinning session. So: C: free space ≥ C_FREE_MIN_GB and no sshd
    pile-up (every sshd.exe of every project counts: the listener + 2 per live session) before any work starts."""
    out = ssh_win("'{0} {1}' -f @(Get-Process -Name sshd -ErrorAction SilentlyContinue).Count, "
                  "[math]::Round((Get-PSDrive C).Free / 1GB, 1)")
    try:
        n, free = out.strip().splitlines()[-1].split()
        n, free = int(n), float(free)
    except (ValueError, IndexError):
        raise SystemExit(f"{WIN}: could not read the sshd count / C: free space ({out.strip()[:200]!r}) — NOT starting")
    if free < C_FREE_MIN_GB:      # sessions started on a full C: spin forever
        disk_refuse(f"the Windows box ({WIN})", "C:", free, C_FREE_MIN_GB)
    why = []
    if n > SSHD_MAX:
        why.append(f"{n} sshd.exe processes (> {SSHD_MAX}): orphaned sessions are piling up")
    if why:
        raise SystemExit(f"{WIN}: " + "; ".join(why) + " — NOT starting. Agents: stop and report this to the orchestrator; "
                         "orchestrator: ask the owner to look at the box (a reboot if sshd processes spin); never kill ssh "
                         "clients here. "
                         "RHOST_SSHD_MAX overrides (the owner's call, never an agent's).")


def fetch_batch(batch, bdir, names, fetch):
    """bring a batch's result files back in ONE archive: the box tars them (PowerShell collects the paths, bsdtar
    `tar.exe` packs), one scp copies it, tar unpacks here — 2 connections for the whole batch instead of ~6 per run
    (the per-file scp loop opened ~500 sessions for a corpus run: 2026-11-17). A `dir/` entry replaces the staged
    local copy."""
    pats = [f[:-1] if f.endswith("/") else f for f in fetch]
    rb = f"{WROOT}\\runs\\{batch}"
    ps = (f"$b = '{rb}'; $names = @({', '.join(repr(n) for n in names)}); $pats = @({', '.join(repr(x) for x in pats)}); "
          "$l = New-Object System.Collections.Generic.List[string]; "
          "foreach ($n in $names) { foreach ($p in $pats) { Get-Item -Path (Join-Path (Join-Path $b $n) $p) "
          "-ErrorAction SilentlyContinue | ForEach-Object { $l.Add($n + '/' + $_.Name) } } }; "
          "[IO.File]::WriteAllLines(\"$b\\fetch.lst\", $l); "
          "tar.exe -cf \"$b\\fetch.tar\" -C $b -T \"$b\\fetch.lst\" 2>&1 | Out-Null; 'n=' + $l.Count")
    out = ssh_win(ps)
    for n in names:
        for f in fetch:
            if f.endswith("/"):
                shutil.rmtree(os.path.join(bdir, n, f), ignore_errors=True)
    tarp = os.path.join(bdir, "fetch.tar")
    if not scp(f"{WIN}:C:/om-rhost/runs/{batch}/fetch.tar", tarp, check=False):
        print(f"[fetch: the result archive did not copy ({out.strip()}) — NOT retried (a stalled box). Fetch it later by hand: "
              f"scp {WIN}:C:/om-rhost/runs/{batch}/fetch.tar {tarp}]", flush=True)
        return
    sh(["tar", "-xf", tarp, "-C", bdir])
    os.remove(tarp)
    # fetched → the batch dir on the box has served its purpose: drop it now (C: filled up 2026-11-17; the 12-hour prune
    # stays as the backstop for batches that never got fetched); record runs are the human's — kept
    if "-record-" not in batch:
        ssh_win(f"Remove-Item -Recurse -Force '{rb}' -ErrorAction SilentlyContinue; exit 0")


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


FETCH = ("rhost.log", "ports.txt", "shot_*.png", "stdout.txt", "stderr.txt", "ddraw_*.txt")


# ---------------------------------------------------------------- commands
def cmd_run(a):
    runs = resolve_runs(a.scenarios)
    fetch = FETCH + (("state_*.rhs",) if a.dump_at else ()) + ("disk/",)
    batch, bdir, res, out = run_batch(a, runs, "run", fetch=fetch)
    print_results(res, [r[0] for r in runs])
    for n, blob in capture_end_saves(a, runs, bdir, res).items():
        print(f"    {n} ends with {os.path.basename(blob)[:16]}: {blob_files(blob)}")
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
    batch, bdir, res, out = run_batch(a, runs, "det-" + os.path.basename(a.scenario), fetch=("rhost.log", "state_*.rhs", "disk/"))
    print_results(res, [r[0] for r in runs])
    disks = {r[0]: store_disk(os.path.join(bdir, r[0], "disk")) for r in runs}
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
    blobs = set(disks.values())
    if len(blobs) > 1:      # the saves / P2.CFG a run leaves are state too
        print("--- disk state differs: " + ", ".join(f"{n} {os.path.basename(b or 'none')[:16]}" for n, b in disks.items()))
        bad += 1
    elif None not in blobs:
        print(f"--- disk state identical in all {a.n} runs: {os.path.basename(next(iter(blobs)))[:16]} ({blob_files(next(iter(blobs)))})")
        capture_end_saves(a, runs[:1], bdir, res)
        # an `rd endsave` blob that names this scenario as its producer must BE its replay's end disk: other
        # scenarios start from it, and a live session's disk once differed from the clean replay's (2026-11-14: the
        # lost blobs could not be rebuilt byte-equal; their dependents had to be re-pointed)
        end = os.path.basename(next(iter(blobs)))
        for blob, prod in saves_index().items():
            if prod == a.scenario and blob != end:
                print(f"--- ENDSAVE MISMATCH: the index's {blob[:16]} (rd endsave) is not the replay's end disk "
                      f"{end[:16]}: start dependents from save:{end[:12]} (re-point their savefile line)")
                bad += 1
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


# ---- lanes: rng / frame of a scenario are the same everywhere (fb on Windows); state_sem is blessed in the Windows box's
# interactive session. Session 0 (--headless there), wine and bunker number the stock cursors / brushes MFC keeps
# differently, and session 0's themes send no WM_NCUAHDRAWCAPTION (MFC's last-message slot): a dozen words that say nothing
# about the port. So a --port run in such a lane is held against PURE RETAIL IN THE SAME LANE, run once per trace.
LANE_REFS = os.path.join(LOCAL_RUNS, "lane-refs.json")


def lane(a):
    t = getattr(a, "target", "win")
    return t if t != "win" else "win-s0" if getattr(a, "headless", False) and not os.environ.get("RHOST_QUEUE") else None


def lane_key(run):
    """the trace (it names its save by content) + what is masked"""
    return sha256_file(run[1])[:16] + sha256_file(VOLATILE)[:8] + "-cmp"      # (-cmp: the reference has state_cmp)


def lane_dump(a, run):
    """where pure retail's end state of this trace in this lane is kept"""
    return os.path.join(LOCAL_RUNS, "lane-dumps", lane(a) or "win", lane_key(run) + ".rhs.gz")


def lane_refs(a, runs, fresh=False, dumps=False):
    """→ {scenario: pure retail's {status, frame, rng, state_sem, fb}} in this lane, the missing ones replayed now (dumps: those without an end dump too)"""
    ln = lane(a) or "win"
    db = json.load(open(LANE_REFS)) if os.path.exists(LANE_REFS) else {}
    have = db.setdefault(ln, {})
    todo = [r for r in runs if fresh or lane_key(r) not in have or dumps and not os.path.exists(lane_dump(a, r))]
    if todo:
        print(f"[pure retail in lane {ln}: {len(todo)} reference run(s)]", flush=True)
        ap = argparse.Namespace(**vars(a))
        ap.port = ap.hook = ap.frames = ap.extra = None
        ap.attach = ap.attach_dir = None                    # .. and no loader
        ap.shot_at = ap.shot_every = ap.shot_range = None   # a reference needs no pictures
        ap.fb_hash = True
        ap.dump_at = "end" if dumps else None
        _, bdir, res, _ = run_batch(ap, todo, "ref", fetch=("rhost.log",) + (("state_end.rhs",) if dumps else ()))
        db = json.load(open(LANE_REFS)) if os.path.exists(LANE_REFS) else {}      # (another process may have added some)
        have = db.setdefault(ln, {})
        for r in todo:
            got = {k: res.get(r[0], {}).get(k) for k in GATE}
            if got["status"] == "ok":
                exp_p = os.path.join(SCEN, r[0], "expected.json")
                exp = json.load(open(exp_p)) if os.path.exists(exp_p) else {}
                # (wine draws GDI text its own way: fb is Windows' only)
                bad = [k for k in ("frame", "rng") + (("fb",) if ln in ("win", "win-s0") else ()) if exp.get(k) and exp[k] != got[k]]
                if bad:
                    print(f"  {r[0]}: PURE retail differs from expected.json in {', '.join(bad)} — not a reference")
                    continue
                have[lane_key(r)] = got
                d = os.path.join(bdir, r[0], "state_end.rhs")
                if dumps and os.path.exists(d):
                    p = lane_dump(a, r)
                    os.makedirs(os.path.dirname(p), exist_ok=True)
                    with open(d, "rb") as f, gzip.open(p + ".tmp", "wb", 3) as g:
                        shutil.copyfileobj(f, g, 1 << 20)
                    os.replace(p + ".tmp", p)
                    os.remove(d)
        json.dump(db, open(LANE_REFS + ".tmp", "w"), indent=1, sort_keys=True)
        os.replace(LANE_REFS + ".tmp", LANE_REFS)
    return {r[0]: have.get(lane_key(r)) for r in runs}


GATE = ("status", "frame", "rng", "state_sem", "fb", "state_cmp")
PLAYS = ("status", "frame", "rng", "fb")


def alloc_diff(pa, pb):
    """the first allocation of two runs (--alloc-log) that is not the same → one line"""
    def rec(l):
        c = l.rstrip("\n").split(" ", 4)
        return c[:3], " ".join(c[3:])
    moved, i = None, 0
    with open(pa, errors="replace") as A, open(pb, errors="replace") as B:
        # small blocks are logged where retail's __heap_alloc calls retail's allocator: a run whose CRT is a port has fewer of those lines
        big = sum(l[0] == "s" for l in open(pa, errors="replace")) != sum(l[0] == "s" for l in open(pb, errors="replace"))
        A, B = ((l for l in f if not big or l[0] != "s") for f in (A, B))
        for i, (x, y) in enumerate(zip(A, B)):
            (kx, wx), (ky, wy) = rec(x), rec(y)
            if kx[:2] != ky[:2]:
                kind = {"a": "alloc", "f": "free", "s": "small alloc"}
                return (f"first other allocation, #{i}: retail {kind[kx[0]]} {kx[1]} bytes {wx}\n        port   {kind[ky[0]]} {ky[1]} bytes {wy}"
                        + (f"\n        (addresses already differ from #{moved[0]}: {moved[1]})" if moved else ""))
            if kx[2] != ky[2] and moved is None:
                moved = (i, f"{kx[1]} bytes at {kx[2]} / {ky[2]} {wx}")
    if moved:
        return f"the same allocations at other addresses from #{moved[0]} on, so an earlier small free differs: {moved[1]}"
    return f"the same {i + 1} {'large ' if big else ''}allocations at the same addresses: only contents differ"


def end_diff(pure, port, unset):
    """two end dumps → (the same blocks of memory?, is all that differs residue?, line)"""
    import rhs
    buf = io.StringIO()
    c = collections.Counter(k for _, _, _, k in rhs.diff(pure, port, 6, out=buf, unset=unset))
    layout = "range layout differs" not in buf.getvalue()
    real = sum(v for k, v in c.items() if k not in rhs.RESIDUE)
    return layout, layout and not real, "dwords that differ: " + (", ".join(f"{k} {v}" for k, v in c.most_common()) or "none") + \
        ("" if not real else "\n" + "\n".join("      " + l for l in buf.getvalue().splitlines() if l.startswith("  ")))


def why_state(a, runs, dumps, spec, unset):
    """scenarios whose state is not retail's → {scenario: (is all of it residue (rhs.py RESIDUE), line)}.  The end dumps say it where both runs hold the
    same blocks of memory; the others are replayed, pure and with the ports, with the allocation log: where do they part?"""
    out, apart = {}, []
    for r in runs:
        d = dumps(r)
        if not all(map(os.path.exists, d)):
            out[r[0]] = (False, "no end dump")
            continue
        layout, same, line = end_diff(*d, unset)
        out[r[0]] = (same, line)
        if not layout:
            apart.append(r)
        elif same:
            os.remove(d[1])                 # 60 MB each; one that says something stays
    if apart:
        ap = argparse.Namespace(**vars(a))
        ap.extra = ((a.extra or "") + " --alloc-log").strip()
        ap.need_funcs, ap.jobs, ap.dump_at = True, min(a.jobs, 2), None
        both = [(r[0] + s, r[1], r[2], a.hook if s else "", spec if s else "") for r in apart for s in ("", "~port")]
        _, bdir, _, _ = run_batch(ap, both, "allocs", fetch=("rhost.log", "allocs.txt"))
        for r in apart:
            p = [os.path.join(bdir, r[0] + s, "allocs.txt") for s in ("", "~port")]
            out[r[0]] = (False, (alloc_diff(*p) if all(map(os.path.exists, p)) else "no allocation log") + "; " + out[r[0]][1])
    return out


def cmd_corpus(a):
    if (a.bless or a.bless_missing) and (a.hybrid or a.port or lane(a)):
        raise SystemExit("--bless takes pure retail in the Windows box's interactive session only (no --hybrid / --port / --headless)")
    names = all_scenarios(a.only)
    if not names:
        raise SystemExit("no scenarios (tests/scenarios/<name>/trace.jsonl)")
    if a.hybrid:
        # "?": from the default list — a --port row at the same VA wins
        a.hook = ",".join(f"replace?:{h}" for h in VERIFY_HOOKS if h not in REPLACE_EXCLUDE)
    a.fb_hash = True
    runs = resolve_runs(names)
    # (a pure run in another lane is compared with expected.json but for state_sem)
    ports = bool(a.port or a.hybrid)
    dumps = bool(a.check and ports)
    unset = dumps and bool(a.port) and not a.as_built
    if unset:
        unset_build()
    refs = lane_refs(a, runs, dumps=dumps) if a.check and (lane(a) or ports) else {}
    if dumps:
        a.dump_at = "end"
    batch, bdir, res, out = run_batch(a, runs, "corpus", fetch=FETCH + ("disk/",) + (("state_end.rhs",) if dumps else ()))
    print_results(res, names)
    capture_end_saves(a, runs, bdir, res)
    rows, bad, moved, odd = [], 0, 0, []
    for n in names:
        r = res.get(n, {})
        exp_p = os.path.join(SCEN, n, "expected.json")
        got = {k: r.get(k) for k in ("status", "frame", "rng", "state_sem", "fb")}       # (what expected.json holds)
        if (a.bless or (a.bless_missing and not os.path.exists(exp_p))) and (got["status"] != "ok" or not got["frame"]):
            # never bless a run that did not finish (a stalled device at frame 0 once blessed 5 scenarios)
            rows.append(f"{n}\tNOT blessed: status={got['status']} frame={got['frame']}")
            bad += 1
            continue
        if a.bless:
            json.dump(got, open(exp_p, "w"), indent=1)
            rows.append(f"{n}\tblessed")
        elif a.check:
            if not os.path.exists(exp_p):
                if a.bless_missing and not a.hybrid and not a.port:     # a new scenario joins the corpus (pure retail only)
                    json.dump(got, open(exp_p, "w"), indent=1)
                    rows.append(f"{n}\tblessed (new)")
                    continue
                rows.append(f"{n}\tno expected.json")
                bad += 1
                continue
            exp = refs.get(n) or json.load(open(exp_p))
            if ports and not refs.get(n):
                rows.append(f"{n}\tno pure run of this lane to compare with (see above)")
                bad, moved = bad + 1, moved + 1
                continue
            if ports:              # two verdicts: does it play like retail, is the state the same
                got["state_cmp"] = r.get("state_cmp")
                diff = {k: (exp.get(k), got.get(k)) for k in PLAYS if exp.get(k) != got.get(k)}
                same = exp["state_cmp"] == got["state_cmp"]
                rows.append(f"{n}\t{'plays like retail' if not diff else 'PLAYS DIFFERENTLY ' + json.dumps(diff)}\t{'state equal' if same else 'STATE DIFFERS'}")
                bad += bool(diff)
                moved += not same
                if not same and not diff:
                    odd.append(n)
                d = os.path.join(bdir, n, "state_end.rhs")
                if same and os.path.exists(d):
                    os.remove(d)
                continue
            diff = {k: (exp.get(k), r.get(k)) for k in exp if exp.get(k) != r.get(k)}     # (a lane's reference has state_cmp too)
            rows.append(f"{n}\t{'PASS' if not diff else 'FAIL ' + json.dumps(diff)}")
            bad += bool(diff)
    if odd:                  # (one that plays differently allocates differently for that reason)
        why = why_state(a, [r for r in runs if r[0] in odd], lambda r: (lane_dump(a, r), os.path.join(bdir, r[0], "state_end.rhs")), a.port, unset)
        for i, r in enumerate(rows):
            same, line = why.get(r.split("\t")[0], (False, None))
            if line:
                rows[i] = (r.replace("STATE DIFFERS", "state equal but for residue") if same else r) + "\n      " + line
            moved -= same
        left = [n for n in odd if not why.get(n, (False,))[0]]
        if left:
            rows.append(f"  who: rhost.py hookbisect {left[0]} --on state_cmp" + (f" --port '{a.port}'" if a.port and len(a.port) < 200 else ""))
    open(os.path.join(bdir, "summary.tsv"), "w").write("\n".join(rows) + "\n")
    for r in rows:
        print(r)
    if a.check and ports:
        print(f"CORPUS {'PASS' if not bad and not moved else 'FAIL'}: plays like retail {len(names) - bad}/{len(names)}, state equal {len(names) - moved}/{len(names)}")
    elif a.check:
        print(f"CORPUS {'PASS' if not bad else 'FAIL'}: {len(names) - bad}/{len(names)}")
    return 1 if bad or moved else 0


def modules_tsv():
    """kb/modules.tsv (VA range → module) when it exists: [(lo, hi, name)]"""
    p = os.path.join(ROOT, "kb", "modules.tsv")
    out = []
    for l in open(p) if os.path.exists(p) else []:
        c = re.split(r"\t", l.rstrip("\n"))
        try:
            out.append((int(c[0], 16), int(c[1], 16), c[2]))
        except (ValueError, IndexError):
            pass
    return out


def read_ports(bdir, names):
    """the runs' ports.txt, summed: {va: row dict}"""
    tot = {}
    for n in names:
        p = os.path.join(bdir, n, "ports.txt")
        if not os.path.exists(p):
            continue
        for l in open(p, errors="replace").read().splitlines()[1:]:
            c = l.split("\t")
            if len(c) < 11:
                continue
            t = tot.setdefault((c[0], c[1]), dict(va=c[0], name=c[1], mode=c[2], calls=0, compared=0, diverged=0, skipped=0, us=0, scen=0, bad=[], why={}, first="", ret_only=0, ret_bytes=0))
            for k, i in (("calls", 3), ("compared", 4), ("diverged", 5), ("skipped", 6), ("us", 7)):
                t[k] += int(c[i])
            t["scen"] += int(c[3]) > 0
            if c[9]:
                t["why"][c[9]] = t["why"].get(c[9], 0) + int(c[6])
            if int(c[5]):
                t["bad"].append(n)
                t["first"] = t["first"] or f"{n}: {c[10]}"
                if len(c) > 12:
                    t["ret_only"] += int(c[11])
                    t["ret_bytes"] |= int(c[12], 16)
    return tot


def div_class(first):
    """what kind of divergence: crash | hang | effect (the port did something external retail did not) | ret (ONLY the return
    register differs: often a void function listed with a return kind) | regs | x87 | stack (the caller's frame) | state"""
    if not first:
        return ""
    b = first.split(" call ", 1)[-1].split(":", 1)[-1]
    if "ended early" in b:
        return "hang" if "no return after" in b else "effect" if "it reached" in b else "crash"
    addr = [int(x, 16) for x in re.findall(r" ([0-9a-f]{8}) r[0-9a-f]{8}/p", b)]
    if any(not 0x58000000 <= x < 0x59000000 for x in addr):
        return "state"
    return "stack" if addr else "regs" if "callee-saved" in b or " pops " in b else "x87" if " st0 " in b or " x87 " in b else "ret" if " ret" in b else "other"


def unset_results(tot):
    """a function whose result differed in nothing but bytes of eax that retail's code leaves unset (tools/port/retbytes.py) did not diverge"""
    sys.path.insert(0, os.path.join(ROOT, "tools", "port"))
    import retbytes
    by = {}
    for t in [t for t in tot.values() if t["diverged"] and t["diverged"] == t["ret_only"]]:
        va = int(t["va"], 16)
        mod = "p3" if va < 0x800000 else "sgl" if 0x05000000 <= va < 0x050a8000 else None        # (the others are not where they were linked)
        if not mod:
            continue
        if mod not in by:
            by[mod] = retbytes.Bytes(mod)
        m = by[mod].of(va)
        if not t["ret_bytes"] & ~m:
            print(f"UNSET RESULT {t['va']} {t['name']}: retail leaves the bytes {m:x} of eax unset, all {t['diverged']} differences are in {t['ret_bytes']:x}")
            t.update(diverged=0, bad=[], first="")


def verify_ports(a):
    """verify --port shadow:..: every scenario, all the selected rows shadowed → ports.tsv in the batch dir (diverged first)"""
    a.fb_hash = True
    if "shadow" not in a.port:
        raise SystemExit("verify --port wants a shadow spec (shadow:all, shadow:all@8/40, shadow:NAME ..); replace is corpus --check --port")
    # a load compares thousands of functions within one frame (compares count as progress; a long run of retail does not)
    if "--stall-wall" not in (a.extra or ""):
        a.extra = ((a.extra or "") + " --stall-wall 600000").strip()
    names = a.scenarios or all_scenarios(a.only)
    runs = resolve_runs(names)
    batch, bdir, res, out = run_batch(a, runs, "verify", fetch=("rhost.log", "ports.txt"))
    tot = read_ports(bdir, names)
    # a function only ever called inside another one's compare gets none of its own: the next pass shadows just those
    mode = re.search(r"shadow(@[\d/]+)?:?", a.port)
    mode = "shadow" + (mode.group(1) or "") + ":"
    for k in range(2, a.passes + 1):
        never = [t for t in tot.values() if t["calls"] and not t["compared"] and not t["why"]]
        if not never:
            break
        seen = {t["name"] for t in never}
        sub = [r for r in runs if any(t["name"] in seen for t in read_ports(bdir, [r[0]]).values() if t["calls"])]
        print(f"[pass {k}: {len(never)} functions were called only inside other compares: {len(sub)} scenario(s) again, shadowing just them]", flush=True)
        ap = argparse.Namespace(**vars(a))
        ap.port = mode + " ".join(sorted(seen))
        if len(never) <= 400:               # what is called once and draws gets its compare only this way
            ap.extra = ((a.extra or "") + " --shadow-dev").strip()
        _, bd2, _, _ = run_batch(ap, sub, f"verify-pass{k}", fetch=("rhost.log", "ports.txt"))
        new = 0
        for key, t in read_ports(bd2, [r[0] for r in sub]).items():
            if key in tot and (t["compared"] or t["why"]):
                new += 1
                for f in ("compared", "diverged", "skipped", "us", "bad", "why", "first", "ret_only", "ret_bytes"):
                    tot[key][f] = t[f]
        if not new:
            break
    unset_results(tot)
    mods = modules_tsv()
    rows = sorted(tot.values(), key=lambda t: (-(t["diverged"] > 0), -len(t["bad"]), t["va"]))
    with open(os.path.join(bdir, "ports.tsv"), "w") as f:
        f.write("va\tname\tmodule\tcalls\tcompared\tdiverged\tskipped\tscenarios\tclass\tdiverged_in\tfirst_divergence\tnot_compared\n")
        for t in rows:
            va = int(t["va"], 16)
            mod = next((m for lo, hi, m in mods if lo <= va < hi), "")
            why = "; ".join(f"{k} ({v})" for k, v in sorted(t["why"].items(), key=lambda x: -x[1]))
            f.write("\t".join(map(str, (t["va"], t["name"], mod, t["calls"], t["compared"], t["diverged"], t["skipped"], t["scen"], div_class(t["first"]),
                                        ",".join(t["bad"][:8]), t["first"], why))) + "\n")
    # a shadow keeps retail's results: the run itself must end like pure retail (state_sem aside: a thunk's address may
    # linger in padding bytes)
    refs = lane_refs(a, runs) if lane(a) and not a.frames else {}
    off = []
    for n in names:
        r, p = res.get(n, {}), os.path.join(SCEN, n, "expected.json")
        exp = refs.get(n) or (json.load(open(p)) if os.path.exists(p) else {})
        d = [k for k in ("status", "frame", "rng", "fb") if exp.get(k) and exp[k] != r.get(k) and not (a.frames and k != "status")]
        if not r or d:
            off.append(f"{n}: {r.get('status', 'no result')} {', '.join(f'{k} {exp.get(k)} -> {r.get(k)}' for k in d)} {' | '.join(results_notes(res, n)[:2])}")
    for l in off:
        print("RUN DISTURBED", l)
    for t in rows[:40]:
        if t["diverged"]:
            print(f"DIVERGED [{div_class(t['first'])}] {t['va']} {t['name']}: {t['diverged']}/{t['compared']} compares in {len(t['bad'])} scenario(s) | {t['first'][:260]}")
    ncmp = [t for t in rows if t["compared"]]
    bad = [t for t in rows if t["diverged"]]
    never = [t for t in rows if t["calls"] and not t["compared"]]
    from collections import Counter
    print("diverged by class: " + (", ".join(f"{k} {v}" for k, v in Counter(div_class(t["first"]) for t in bad).most_common()) or "none"))
    print(f"rhost shadow (generic): {len(rows)} functions, {sum(t['calls'] > 0 for t in rows)} reached, {len(ncmp)} compared "
          f"({sum(t['compared'] for t in rows)} compares / {len(names)} scenarios, {sum(t['us'] for t in rows) / 1e6:.0f} s), "
          f"{len(ncmp) - len(bad)} clean, {len(bad)} diverged, {len(never)} reached but never compared → {bdir}/ports.tsv")
    return 1 if bad or off else 0


def results_notes(res, n):
    return res.get(n + "#notes", [])


def cmd_rngdiff(a):
    """the first random number that SCEN draws differently with the ports (--port, default replace:all) than in pure retail, and who drew
    it: one pair of runs per scenario instead of a hookbisect. A draw = the CRT's rand (c), rng_next (g), battle_rand (b)"""
    a.extra, a.need_funcs, a.fb_hash = ((a.extra or "") + " --rng-log").strip(), True, False
    spec, runs = a.port or "replace:all", resolve_runs(a.scenarios)
    _, bdir, res, _ = run_batch(a, [(r[0] + x, r[1], r[2], a.hook or "", spec if x else "") for r in runs for x in ("", "~port")],
                              "rngdiff", fetch=("rhost.log", "rng.txt", "ports.txt"))
    va = {}
    for f in glob.glob(os.path.join(ROOT, "src", "p3", "**", "*rows.inc"), recursive=True):
        va.update((n, int(v, 16)) for v, n in re.findall(r"^PORT_ROW\w*\((0x\w+), *(\w+)", open(f).read(), re.M))
    names = {v: n for n, v in va.items()}
    for l in open(os.path.join(bdir, "funcs.txt")):
        c = l.split()
        if len(c) > 2:
            va[c[2]] = int(c[0], 16)

    def rec(l):
        """-> (kind, frame, state), [(is port, va or name, offset) ..]"""
        head, *who = l.rstrip("\n").split(" < ")
        w = [re.fullmatch(r"(port|retail|no function|rhost code) ?(\S*?)(?:\+(\w+))?", x) for x in who]
        return tuple(head.split()), [(m[1] == "port", va.get(m[2], m[2]), m[3]) for m in w if m]

    def text(l):
        k, w = rec(l)
        return " ".join(k) + "".join(" < %s%s+%s" % ("" if p else "R:", "%x %s" % (v, names.get(v, "")) if isinstance(v, int) else v, o) for p, v, o in w)
    bad = 0
    for r in runs:
        P = [os.path.join(bdir, r[0] + x, "rng.txt") for x in ("", "~port")]
        if not all(map(os.path.exists, P)):
            print(f"{r[0]}: no rng.txt")
            bad += 1
            continue
        memo = {}

        def key(l):                      # millions of lines, a few hundred callers
            h, _, w = l.partition(" < ")
            w = w.split(" < ", 1)[0]
            if w not in memo:
                memo[w] = [x[1] for x in rec("h < " + w)[1]]
            return h.rstrip(), memo[w]
        n, h, last = 0, 0, [collections.deque(maxlen=a.context), collections.deque(maxlen=a.context)]
        with open(P[0], errors="replace") as A, open(P[1], errors="replace") as B:      # up to 1 GB each: never whole in memory
            if a.no_gen:                 # rng_next objects made for one picture: a redraw more or less is no other game
                A, B = ((l for l in f if l[0] != "g") for f in (A, B))
            for x, y in itertools.zip_longest(A, B):
                if x is None or y is None or key(x) != key(y):
                    break
                last[0].append(x), last[1].append(y)
                n, h = n + (x[0] != "h"), h + (x[0] == "h")
            else:
                x = y = None
            after = [[l for l in (v, *itertools.islice(f, a.context - 1)) if l] for v, f in ((x, A), (y, B))]
        if not after[0] and not after[1]:
            end = [(res.get(r[0] + x, {}).get("frame"), res.get(r[0] + x, {}).get("rng")) for x in ("", "~port")]
            print(f"{r[0]}: the same {n} draws" + (f" and {h} hashes of 100,000 more each" if h else "") + (", the same end" if end[0] == end[1] else f", ANOTHER END: {end}"))
            bad += end[0] != end[1]
            continue
        bad += 1
        print(f"{r[0]}: draw #{n + h * 100000} is the first that differs" + (" (or one of the 100,000 before it)" if h else ""))
        for tag, L, M in (("retail", last[0], after[0]), ("port", last[1], after[1])):
            for l in L:
                print(f"  {tag:6}   {text(l)[:330]}")
            for k, l in enumerate(M or ["(no more)"]):
                print(f"  {tag:6} {' ' if k else '>'} {text(l)[:330]}")
    if not a.keep:                       # up to 1 GB per run
        for p in glob.glob(os.path.join(bdir, "*", "rng.txt")):
            os.remove(p)
    print(bdir + ("" if a.keep else " (the draws are deleted; --keep leaves them)"))
    return 1 if bad else 0


def cmd_hookbisect(a):
    """which replaced rows make SCEN end differently from pure retail? The rows the run reaches are the candidates; ddmin over
    them: each round runs groups of them (alone, then everything but the group) in parallel, until no smaller set diverges.
    Port code calls engine functions at retail's VAs, so a row left out is retail for its port callers too."""
    run = resolve_runs([a.scenario])[0]
    a.fb_hash = True
    keys = tuple((a.on or "status,frame,rng,fb").split(","))
    spec = a.port or "replace:all"
    pure, full = None, None
    hash_every = 500 if not a.frames else None
    a.hash_every = a.hash_every or hash_every
    hook = a.hook or ""

    def batch(specs, tag):
        runs = [(f"g{i}", run[1], run[2], hook, sp) for i, sp in enumerate(specs)]
        _, bdir, res, _ = run_batch(a, runs, tag, fetch=("rhost.log", "ports.txt"))
        ends.append([res.get(f"g{i}", {}).get("status") for i in range(len(specs))])
        return bdir, [{k: res.get(f"g{i}", {}).get(k) for k in keys} for i in range(len(specs))]
    ends = []
    bdir, (pure, full) = batch(["", spec], "bisect0-" + a.scenario)
    if pure.get("status", "ok") != "ok":
        raise SystemExit(f"pure retail did not finish: {pure}")
    lives = ends[-1][1] == "ok"
    if pure == full:
        print(f"{a.scenario}: {spec} ends like pure retail in {', '.join(keys)}: nothing to bisect")
        return 0
    print(f"{a.scenario}: pure {pure}\n  {spec}: {full}")

    def series(d):
        keep = [k for k, on in (("sem", "state_sem"), ("cmp", "state_cmp"), ("fb", "fb")) if on in keys]
        return {int(m.group(1)): re.findall(r"\b(?:%s)=\w+" % "|".join(keep), m.group(2)) if keep else m.group(2) for m in re.finditer(r"^hash f(\d+) full=\w+ (sem=\w+.*)$", open(os.path.join(bdir, d, "rhost.log"), errors="replace").read(), re.M)}
    sp, sf = series("g0"), series("g1")
    first = next((f for f in sorted(sp) if f in sf and sp[f] != sf[f]), None)
    if first is None:
        first = min((f for f in sp if f not in sf), default=None)
    if first and first + 1 < int(pure.get("frame") or 1 << 30) and not a.frames and ("state_sem" in keys or "state_cmp" in keys):
        a.frames, a.hash_every = first + 1, None        # the shortest run that shows it
        print(f"  first difference at a hashed frame: f{first} → bisecting with --frames {a.frames}")
        bdir, (pure, full) = batch(["", spec], "bisect0b-" + a.scenario)
        if pure == full:                                 # it was transient: back to whole runs
            a.frames = None
            bdir, (pure, full) = batch(["", spec], "bisect0c-" + a.scenario)
    mode = "replace"
    if not os.path.exists(os.path.join(bdir, "g1", "ports.txt")):      # died without a word: a shadow run says which rows are reached
        mode = "shadow"
        bdir, _ = batch(["", re.sub(r"\breplace:", "shadow:", spec)], "bisect0s-" + a.scenario)
    cand = [t["name"] for t in read_ports(bdir, ["g1"]).values() if t["calls"] and t["mode"] == mode]
    print(f"  {len(cand)} replaced rows are reached")
    rnd, n = 0, max(2, a.jobs)

    def div(sets):
        nonlocal rnd
        rnd += 1
        _, got = batch(["replace:" + " ".join(x) if x else "" for x in sets], f"bisect{rnd}-" + a.scenario)
        # a part of the rows can kill a run that all of them survive (retail and port halves of one mechanism): that is not the difference looked for
        dead = [lives and e != "ok" for e in ends[-1]]
        out = [g != pure and not d for g, d in zip(got, dead)]
        print(f"  round {rnd}: {len(cand)} candidates; " + ", ".join(f"{len(x)}{'!' if d else ' (died: not counted)' if k else ''}" for x, d, k in zip(sets, out, dead)), flush=True)
        return out
    if not div([cand])[0]:
        print("  the reached rows alone do not reproduce it (a row reached only later?): taking all of the spec's rows")
        cand = [t["name"] for t in read_ports(bdir, ["g1"]).values() if t["mode"] == mode]
        if not div([cand])[0]:
            print("NOT REPRODUCED row by row")
            return 1
    while len(cand) > 1:
        n = min(n, len(cand))
        groups = [cand[i::n] for i in range(n)]
        r = div(groups)
        if any(r):
            cand, n = groups[r.index(True)], max(2, a.jobs)
            continue
        rest = [[c for c in cand if c not in set(g)] for g in groups] if n > 2 else []
        r = div(rest) if rest else []
        if any(r):
            cand, n = rest[r.index(True)], max(2, n - 1)
            continue
        if n >= len(cand):
            break
        n = min(len(cand), n * 2)
    rows = {t["name"]: t for t in read_ports(bdir, ["g1"]).values()}
    print(f"CULPRIT{'S (only together)' if len(cand) > 1 else ''}: " + ", ".join(f"{rows[c]['va']} {c}" for c in cand))
    print(f"  look closer: rhost.py verify --only '^{a.scenario}$' --port shadow@1000/1000:{','.join(cand)}" + (f" --frames {a.frames}" if a.frames else ""))
    return 1


def cmd_survey(a):
    """a hybrid run in which every function without a port traps once per call (capped), counted and armed again → worklist.tsv:
    what a standalone would still have to run"""
    names = a.scenarios or all_scenarios(a.only)
    a.port, a.need_funcs = a.port or "replace:all", True
    a.extra = ((a.extra or "") + f" --standalone-survey --survey-cap {a.cap}").strip()
    batch, bdir, res, _ = run_batch(a, resolve_runs(names), "survey", fetch=("rhost.log", "survey.txt"))
    lib, start = {va: fl for va, _, _, fl in ida_funcs(MODULES)}, lib_starts()
    tot = {}
    for n in names:
        p = os.path.join(bdir, n, "survey.txt")
        for l in open(p, errors="replace").read().splitlines()[1:] if os.path.exists(p) else []:
            c = l.split("\t")
            t = tot.setdefault(int(c[0], 16), [c[1], c[2], 0, 0, 0, 0, 0, 0, 0])
            for k, i in enumerate((3, 4, 5, 6, 7)):
                t[2 + k] += int(c[i])
            t[7] += 1
            t[8] |= int(c[10])
    with open(os.path.join(bdir, "worklist.tsv"), "w") as f:
        f.write("va\tmodule\tsize\tname\tlib\tcalls\tfrom_retail\tfrom_port\tfrom_dll\tfrom_other\tscenarios\tcapped\n")
        for va, t in sorted(tot.items(), key=lambda x: (-x[1][4], -x[1][2])):      # wanted by port code first
            f.write("\t".join(map(str, [f"{va:08x}", module_of(va), t[0], t[1], int(lib.get(va, False) or va >= start.get(module_of(va), 0))] + t[2:])) + "\n")
    print_results(res, names)
    by = collections.Counter((module_of(va), va >= start.get(module_of(va), 0)) for va in tot)
    print(f"standalone-survey: {len(tot)} functions without a port reached ("
          + ", ".join(f"{t} {by[t, False]} + {by[t, True]} static library" for t in MODULES) + "), "
          f"{sum(t[4] > 0 for t in tot.values())} of them from port code → {bdir}/worklist.tsv")
    return 0 if all(res.get(n, {}).get("status") == "ok" for n in names) else 1


SA_KEEP = os.path.join(ROOT, "tools", "port", "sa_keep.tsv")


def cmd_standalone(a):
    """run a scenario (default: boot) with the exe's code INT3 but for the ported rows: how far does it get?"""
    a.port, a.need_funcs = a.port or "replace:all", True
    a.extra = ((a.extra or "") + " --standalone").strip()
    if a.all:
        keep = [l.split("\t")[0] for l in open(SA_KEEP) if l[:1] in "0123456789abcdef"]
        a.extra += " --standalone-all --sa-keep " + ",".join(keep)
    a.fb_hash = True
    runs = resolve_runs(a.scenarios) if a.scenarios else [("boot", None, None)]
    a.frames = a.frames or (None if a.scenarios else 600)
    _, bdir, res, out = run_batch(a, runs, "standalone", fetch=("rhost.log", "shot_*.png"))
    print_results(res, [r[0] for r in runs])
    if not a.scenarios:
        return 0 if res.get("boot", {}).get("status") == "ok" else 1
    a.port = a.extra = None
    refs, bad = lane_refs(a, runs), 0         # the verdict: status, frame, rng and pixels of pure retail (not the state: other block addresses)
    for n, *_ in runs:
        diff = {k: (refs.get(n, {}).get(k), res.get(n, {}).get(k)) for k in PLAYS if refs.get(n, {}).get(k) != res.get(n, {}).get(k)}
        if diff:
            bad += 1
            print(f"{n}\tPLAYS DIFFERENTLY {json.dumps(diff)}")
    print(f"STANDALONE {'PASS' if not bad else 'FAIL'}: plays like retail {len(runs) - bad}/{len(runs)}")
    return 1 if bad else 0


def cmd_verify(a):
    if a.port:
        return verify_ports(a)
    if not VERIFY_HOOKS:
        raise SystemExit("no hooks yet (rh_hooks.c HOOKS + VERIFY_HOOKS)")
    names = all_scenarios(a.only)
    a.hook = ",".join(f"shadow:{h}" for h in (a.hooks.split(",") if a.hooks else VERIFY_HOOKS + CHECK_HOOKS))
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
    if a.list:                                    # any addresses: basic blocks, `call r/m32` sites (their targets are logged)
        vas = [l.split()[0] for l in open(a.list) if l.strip()]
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
    if a.save and a.from_:
        raise SystemExit("--save and --from: pick one")
    save = end_save(a.from_) if a.from_ else save_arg(a.save) if a.save else None
    if save:
        print(f"[starting from {os.path.basename(save)[:16]}: {blob_files(save) if not os.path.isdir(save) else save}]")
    ensure_staged()
    a.show = True
    a.extra = ((a.extra or "") + " --record trace.jsonl").strip()
    a.jobs = 1
    a.frames = a.frames or None
    if "--show-at" not in (a.extra or ""):
        print("recording: a 'Patrician 3' window opens at the top centre of the Windows desktop (its taskbar button\n"
              "flashes). Click into it once — that click only focuses it — then play. Alt+F4 or Pause ends the\n"
              "recording; Ctrl-C here aborts it (and stops the run on the Windows box).", flush=True)
    batch, bdir, res, out = run_batch(a, [(a.name, None, save)], "record-" + a.name, fetch=("rhost.log", "trace.jsonl", "disk/"))
    print_results(res, [a.name])
    src = os.path.join(bdir, a.name, "trace.jsonl")
    if not os.path.exists(src):
        raise SystemExit("no trace recorded")
    os.makedirs(out_dir, exist_ok=True)
    meta = {"recorded": datetime.datetime.now().isoformat(timespec="seconds"), "frames": res.get(a.name, {}).get("frame")}
    disk = store_disk(os.path.join(bdir, a.name, "disk"))
    if disk:       # what the recording itself left on disk; `endsave` checks its replay against it
        meta["disk"] = os.path.basename(disk).split(".")[0]
    with open(os.path.join(out_dir, "trace.jsonl"), "w") as f:
        f.write(json.dumps({"meta": meta}) + "\n")
        if save:
            ref = {"savefile": os.path.relpath(save, out_dir).replace(os.sep, "/")}
            if a.from_:
                ref["from"] = a.from_
            f.write(json.dumps(ref) + "\n")
        f.write(open(src).read())
    print(f"recorded → {out_dir}/trace.jsonl (verify: rhost.py det {a.name})")
    if disk:
        print(f"it left on disk: {blob_files(disk)} (continue from it: rhost.py record NEXT --from {a.name})")


def cmd_endsave(a):
    blob = end_save(a.scenario, refresh=a.refresh)
    print(blob)


def cmd_prune(a):
    print(prune(a.hours), "run dir(s);", prune_bins(max(a.hours, 1)))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    def common(p):
        p.add_argument("--frames", type=int)
        p.add_argument("--seed")
        p.add_argument("--hook")
        p.add_argument("--port", help="src/p3's port functions: replace:all, shadow:all[@N/CAP], names, VAs, ranges, @FILE, !exclusions (rh_port.c)")
        p.add_argument("--dump-at")
        p.add_argument("--shot-at")
        p.add_argument("--shot-every", type=int)
        p.add_argument("--shot-range", help="A:B:N[,..]: a PNG of every Nth frame from A to B inclusive")
        p.add_argument("--hash-every", type=int)
        p.add_argument("--log-every", type=int)
        p.add_argument("--fb-hash", action="store_true", help="chain a hash of every present's back buffer (RESULT fb=)")
        p.add_argument("--show", action="store_true", help="a visible window (default: hidden off-screen)")
        p.add_argument("-j", "--jobs", type=int, default=6)
        p.add_argument("--extra", help="raw rhost.exe args, e.g. --extra=--log-files")
        p.add_argument("--attach", metavar="DLL", help="the mod loader's winmm.dll (a local file) inside every run")
        p.add_argument("--attach-dir", metavar="DIR", help="--attach: its `openmare` folder (settings.ini, mods\\NAME)")
        p.add_argument("--target", choices=("win", "wine", "bunker"), default=os.environ.get("RHOST_TARGET", "win"),
                       help="win: the Windows box (default); wine: headless under wine on this host; bunker: headless on bunker")
        p.add_argument("--headless", action="store_true", help="retail on rhost's fake D3D9 (rh_dev9.c); always on for wine / bunker")
        p.add_argument("--wine-timeout", type=int, default=14400, help="seconds per wine run")
    p = sub.add_parser("build"); p.add_argument("--product", action="store_true", help="openmare-standalone.exe (docs/standalone.md) instead of rhost.exe"); p.set_defaults(fn=cmd_build)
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
    p.add_argument("--as-built", action="store_true", help="--check --port: the usual build, not the one whose unset locals hold fe fe fe fe")
    p.add_argument("--bless-missing", action="store_true", help="--check: bless scenarios that have no expected.json yet")
    common(p); p.set_defaults(fn=cmd_corpus)
    p = sub.add_parser("verify"); p.add_argument("--only"); p.add_argument("--hooks"); p.add_argument("scenarios", nargs="*")
    p.add_argument("--passes", type=int, default=2, help="--port: shadow again, alone, what was called only inside other compares")
    common(p); p.set_defaults(fn=cmd_verify)
    p = sub.add_parser("hookbisect", help=cmd_hookbisect.__doc__); p.add_argument("scenario")
    p.add_argument("--on", help="what counts as different: a comma list of status, frame, rng, fb, state_sem, state_cmp = state_sem without stack addresses in the heap (default: all but state_sem, which stack leftovers change)")
    common(p); p.set_defaults(fn=cmd_hookbisect)
    p = sub.add_parser("rngdiff", help=cmd_rngdiff.__doc__); p.add_argument("scenarios", nargs="+")
    p.add_argument("--context", type=int, default=5); p.add_argument("--no-gen", action="store_true", help="leave out rng_next (g): only the CRT's rand and battle_rand"); p.add_argument("--keep", action="store_true", help="leave the lists of draws (rng.txt)"); common(p); p.set_defaults(fn=cmd_rngdiff)
    p = sub.add_parser("standalone-survey", help=cmd_survey.__doc__); p.add_argument("scenarios", nargs="*"); p.add_argument("--only")
    p.add_argument("--cap", type=int, default=200); common(p); p.set_defaults(fn=cmd_survey)
    p = sub.add_parser("standalone", help=cmd_standalone.__doc__); p.add_argument("scenarios", nargs="*"); p.add_argument("--all", action="store_true", help="the game DLLs' code too; what tools/port/sa_keep.tsv names stays retail's"); common(p); p.set_defaults(fn=cmd_standalone)
    p = sub.add_parser("coverage"); p.add_argument("--only"); p.add_argument("scenarios", nargs="*")
    p.add_argument("--list", help="coverage over these addresses instead of the function entries (tools/port/icalls.py, blocks)")
    common(p); p.set_defaults(fn=cmd_coverage)
    p = sub.add_parser("diff"); p.add_argument("a"); p.add_argument("b"); p.add_argument("--show", type=int, default=40); p.set_defaults(fn=cmd_diff)
    p = sub.add_parser("endsave"); p.add_argument("scenario"); p.add_argument("--refresh", action="store_true"); p.set_defaults(fn=cmd_endsave)
    p = sub.add_parser("record"); p.add_argument("name"); p.add_argument("--save"); p.add_argument("--from", dest="from_")
    p.add_argument("--force", action="store_true")
    common(p); p.set_defaults(fn=cmd_record)
    p = sub.add_parser("prune"); p.add_argument("--hours", type=float, default=12); p.set_defaults(fn=cmd_prune)
    sub.add_parser("reap").set_defaults(fn=cmd_reap)
    a = ap.parse_args()
    if not hasattr(a, "jobs"):
        a.jobs = 1
    sys.exit(a.fn(a) or 0)


if __name__ == "__main__":
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import memcap
    memcap.hard(4000)      # its wine runs included
    main()
