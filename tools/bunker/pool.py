#!/usr/bin/env python3
"""Runs ON bunker as root (gcroots python): the one bounded pool every bunker process lives in (tools/bunker/README.md).

The pool = the transient unit `om-bunker-pool.service` (`sleep infinity` holding a cgroup: MemoryMax=6G
MemorySwapMax=0 CPUQuota=800% AllowedCPUs=0-3,6-9). Batches and live rd sessions JOIN it (the launcher writes its
pid to the pool's cgroup.procs before it execs bwrap), so the bound holds over ALL bunker processes together.
Each container is its own bwrap (user / pid / mount namespaces, network shared) over a copy-on-write view of the
wine prefix (`--overlay-src prefix-headless --tmp-overlay /prefix`): one wineserver per container, the prefix never
written by two at once.

    pool.py ensure                                    # the pool unit (idempotent)
    pool.py run NAME [--rw-prefix] CMD..              # CMD in a container, foreground (batches; setup's wineboot)
    pool.py spawn NAME --wait S --max N --floor-mb M  # stdin = tar of the session dir → C:\\om-rhost\\runs\\drive\\NAME;
                                                      #   admitted, started detached → "LIVE <pid> <port>" | NOADMIT .. | NOSTART ..
    pool.py alive PID NAME | kill PID NAME | stat | free
Env: OM_MEM (6G) OM_CPUS (0-3,6-9) OM_QUOTA (800%) OM_WINE (gcroots link name) OM_HOST_FLOOR_MB (1024).
"""
import fcntl
import json
import os
import re
import subprocess
import sys
import tarfile
import time

W = "/var/lib/om-bunker"
UNIT = "om-bunker-pool"
CG = f"/sys/fs/cgroup/system.slice/{UNIT}.service"
LOCK = f"{W}/root/.admit.lock"           # shared with batch.py inside the containers (/om/.admit.lock)
SESS = f"{W}/root/runs/drive"
NAME_RE = re.compile(r"[A-Za-z0-9][A-Za-z0-9._-]*")
HOST_FLOOR = int(os.environ.get("OM_HOST_FLOOR_MB", "1024")) << 20
STARTING_MB = 700                        # a session still replaying to its head (no live.port yet) will grow by ~this


def gc(n):
    return os.path.realpath(f"{W}/gcroots/{n}")


def ensure():
    with open(f"{W}/.pool.lock", "w") as lk:
        fcntl.flock(lk, fcntl.LOCK_EX)
        if subprocess.run(["systemctl", "is-active", "--quiet", f"{UNIT}.service"]).returncode == 0 and cg_ready():
            return
        subprocess.run(["systemctl", "reset-failed", f"{UNIT}.service"], stderr=subprocess.DEVNULL)
        subprocess.run(["systemd-run", "--quiet", "--collect", f"--unit={UNIT}",
                        "-p", f"MemoryMax={os.environ.get('OM_MEM', '6G')}", "-p", "MemorySwapMax=0",
                        "-p", f"CPUQuota={os.environ.get('OM_QUOTA', '800%')}", "-p", f"AllowedCPUs={os.environ.get('OM_CPUS', '0-3,6-9')}",
                        "sleep", "infinity"], check=True)
        for _ in range(50):
            if cg_ready():
                return
            time.sleep(0.1)
        raise SystemExit("pool unit did not come up")


def cg_ready():
    """the unit's cgroup is up WITH its memory controller files (cgroup.procs appears a moment before memory.max: a
    pool_free in that window crashed two wave-17 verifies with FileNotFoundError)"""
    return all(os.path.exists(f"{CG}/{f}") for f in ("cgroup.procs", "memory.max", "memory.current", "memory.stat"))


def pool_free():
    """bytes the pool can still take (see _pool_free); re-ensures the unit and retries if its cgroup files are missing
    (the unit restarting / not yet up), and reports 'no room' rather than crashing if they stay missing"""
    for _ in range(3):
        try:
            return _pool_free()
        except OSError:
            ensure()
            time.sleep(0.2)
    host = next(int(l.split()[1]) << 10 for l in open("/proc/meminfo") if l.startswith("MemAvailable:"))
    return 0, host


def _pool_free():
    """bytes the pool can still take: MemoryMax − (current − reclaimable page cache); and the host's MemAvailable"""
    mx = int(open(CG + "/memory.max").read().split()[0])
    cur = int(open(CG + "/memory.current").read())
    st = dict(l.split() for l in open(CG + "/memory.stat"))
    used = cur - (int(st["file"]) - int(st["shmem"]))       # shmem (the overlays' tmpfs) is not reclaimable: no swap
    host = next(int(l.split()[1]) << 10 for l in open("/proc/meminfo") if l.startswith("MemAvailable:"))
    return mx - used, host


def bwrap_argv(rw_prefix=False, chdir=None):
    wp, bw, py, fc = gc(os.environ.get("OM_WINE", "wine")), gc("bwrap") + "/bin/bwrap", gc("python") + "/bin/python3", \
        gc("fontconfig") + "/etc/fonts/fonts.conf"
    pre = ["--bind", f"{W}/prefix-headless", "/prefix"] if rw_prefix else \
        ["--overlay-src", f"{W}/prefix-headless", "--tmp-overlay", "/prefix"]
    return [bw, "--unshare-all", "--share-net", "--uid", "1000", "--gid", "1000", "--die-with-parent", "--new-session",
            "--cap-drop", "ALL", "--ro-bind", "/nix/store", "/nix/store", "--proc", "/proc", "--dev", "/dev", "--tmpfs", "/tmp",
            "--dir", "/home/om", "--bind", f"{W}/root", "/om"] + pre + \
           ["--ro-bind", f"{W}/bin", "/bunker", "--ro-bind", CG, "/pool"] + (["--chdir", chdir] if chdir else []) + \
           ["--clearenv", "--setenv", "PATH", f"{wp}/bin:{os.path.dirname(py)}", "--setenv", "HOME", "/home/om",
            "--setenv", "USER", "orc", "--setenv", "XDG_RUNTIME_DIR", "/tmp", "--setenv", "FONTCONFIG_FILE", fc,
            "--setenv", "WINEPREFIX", "/prefix", "--setenv", "WINEDEBUG", "-all", "--setenv", "WINEDLLOVERRIDES", "mscoree,mshtml="]


def join():
    open(CG + "/cgroup.procs", "w").write(str(os.getpid()))


def sessions():
    """{session name: [host pids]} of the live rd sessions in the pool (their argv holds C:\\om-rhost\\runs\\drive\\NAME)"""
    out = {}
    try:
        pids = open(CG + "/cgroup.procs").read().split()
    except OSError:
        return out
    for p in pids:
        try:
            cl = open(f"/proc/{p}/cmdline", "rb").read().decode(errors="replace")
        except OSError:
            continue
        m = re.search(r"\\runs\\drive\\([A-Za-z0-9._-]+)", cl)
        if m:
            out.setdefault(m.group(1), []).append(int(p))
    return out


def cmd_run(argv):
    name, rw = argv[0], False
    argv = argv[1:]
    if argv and argv[0] == "--rw-prefix":
        rw, argv = True, argv[1:]
    ensure()
    pid = os.fork()
    if pid == 0:
        join()
        os.execv(gc("bwrap") + "/bin/bwrap", bwrap_argv(rw) + argv)
    # sshd leaves a non-tty command running when the client is gone (measured 2026-11-16). Two signs: a plain connection's
    # sshd-session exits (ppid -> 1); under a ControlMaster it stays, but the channel's close closes our stdout pipe
    # (POLLERR on fd 1). Either = rhost.py died / was interrupted → end the container (bwrap --die-with-parent: wine too)
    import select
    import threading
    ppid0 = os.getppid()
    po = select.poll()
    po.register(1, 0)                                  # no events requested: POLLERR / POLLHUP are always reported

    def watch():
        while True:
            time.sleep(2)
            gone = os.getppid() != ppid0 or any(ev & (select.POLLERR | select.POLLHUP | select.POLLNVAL) for _, ev in po.poll(0))
            if gone:
                try:
                    print(f"[bunker {name}] client gone: stopping the container", file=sys.stderr, flush=True)
                except OSError:
                    pass
                try:
                    os.kill(pid, 9)
                except ProcessLookupError:
                    pass
                return
    threading.Thread(target=watch, daemon=True).start()
    _, st = os.waitpid(pid, 0)
    rc = os.waitstatus_to_exitcode(st)
    try:
        f, h = _pool_free()
        print(f"[bunker {name}] pool memory.peak {int(open(CG + '/memory.peak').read()) >> 20} MB, free in the bound "
              f"{f >> 20} MB (MemoryMax {open(CG + '/memory.max').read().strip()})", flush=True)
    except OSError:
        pass
    sys.exit(rc)


def opt(argv, k, d):
    return type(d)(argv[argv.index(k) + 1]) if k in argv else d


def cmd_spawn(argv):
    name = argv[0]
    if not NAME_RE.fullmatch(name):
        raise SystemExit(f"bad session name {name!r}")
    wait, cap, floor = opt(argv, "--wait", 60.0), opt(argv, "--max", 6), opt(argv, "--floor-mb", 1024) << 20
    rd = f"{SESS}/{name}"
    os.makedirs(rd)
    with tarfile.open(fileobj=sys.stdin.buffer, mode="r|") as t:
        t.extractall(rd, filter="data")
    for d, _, fs in os.walk(rd):                       # the container's uid 1000 is host root: root-owned = writable inside
        for x in [d] + [os.path.join(d, f) for f in fs]:
            os.chown(x, 0, 0)
    spec = json.load(open(f"{rd}/spawn.json"))       # {"exe": C:\..\om-rhost.exe, "args": [...]}
    ensure()
    deadline = time.time() + wait
    with open(LOCK, "a") as lk:
        while True:
            fcntl.flock(lk, fcntl.LOCK_EX)
            ss = sessions()
            starting = sum(1 for n in ss if not os.path.exists(f"{SESS}/{n}/live.port"))
            free, host = pool_free()
            if len(ss) < cap and free - starting * (STARTING_MB << 20) >= floor and host >= HOST_FLOOR:
                break
            fcntl.flock(lk, fcntl.LOCK_UN)
            if time.time() >= deadline:
                print(f"NOADMIT {len(ss)} rd sessions (cap {cap}, {starting} starting), {free >> 20} MB free in the 6G bound "
                      f"(floor {floor >> 20} + {STARTING_MB}/starting), host MemAvailable {host >> 20} MB (floor {HOST_FLOOR >> 20})")
                subprocess.run(["rm", "-rf", rd])
                return
            time.sleep(0.5)
        so = open(f"{rd}/stdout.txt", "w")
        pid = os.fork()
        if pid == 0:                                   # detached: own session, joined to the pool, outlives this ssh command
            os.setsid()
            join()
            os.dup2(os.open("/dev/null", os.O_RDONLY), 0)
            os.dup2(so.fileno(), 1)
            os.dup2(os.open("/dev/null", os.O_WRONLY), 2)
            # sh stays bwrap's parent (`; :` = no exec): --die-with-parent would otherwise end the session with this
            # pool.py; killing the sh (pool.py kill) takes bwrap and its pid namespace (wine, wineserver) down with it
            os.execv("/bin/sh", ["/bin/sh", "-c", '"$@"; :', "sh"] + bwrap_argv(chdir=f"/om/runs/drive/{name}") +
                     ["wine", spec["exe"]] + spec["args"])
        so.close()
        time.sleep(0.3)
        fcntl.flock(lk, fcntl.LOCK_UN)
    t0 = time.time()
    while not os.path.exists(f"{rd}/live.port"):
        if not os.path.exists(f"/proc/{pid}") or open(f"/proc/{pid}/stat").read().split(") ")[1][0] == "Z" or time.time() - t0 > 300:
            tail = open(f"{rd}/rhost.log", errors="replace").read()[-600:] if os.path.exists(f"{rd}/rhost.log") else ""
            print(f"NOSTART pid {pid}\n{tail}")
            return
        time.sleep(0.05)
    print(f"LIVE {pid} {open(f'{rd}/live.port').read().split()[0]} ")


def ours(pid, name):
    """PID is this session's container (its argv names the session's run dir)"""
    t = f"C:\\om-rhost\\runs\\drive\\{name}".encode()
    try:
        args = open(f"/proc/{pid}/cmdline", "rb").read().split(b"\0")
    except OSError:
        return False
    return any(a == t or a.startswith(t + b"\\") for a in args)


def cmd_alive(argv):
    pid, name = int(argv[0]), argv[1]
    print("ALIVE" if NAME_RE.fullmatch(name) and ours(pid, name) else "DEAD")


def cmd_kill(argv):
    pid, name = int(argv[0]), argv[1]
    if not NAME_RE.fullmatch(name):
        raise SystemExit(f"bad session name {name!r}")
    if ours(pid, name):
        try:
            os.kill(pid, 9)                            # bwrap --die-with-parent: its pid namespace (wine, wineserver) goes with it
        except ProcessLookupError:
            pass
        for _ in range(100):
            if name not in sessions():
                break
            time.sleep(0.05)
        for p in sessions().get(name, []):             # stragglers outside the namespace's reach (none expected)
            if ours(p, name):
                try:
                    os.kill(p, 9)
                except ProcessLookupError:
                    pass
    subprocess.run(["rm", "-rf", f"{SESS}/{name}"])
    print("KILLED")


def cmd_stat(argv):
    try:
        free, host = _pool_free()
        peak = int(open(CG + "/memory.peak").read()) >> 20
    except OSError:
        print("pool: down")
        return
    ss = sessions()
    print(f"pool: {len(ss)} rd session(s), {free >> 20} MB free in the bound (peak {peak} MB), host MemAvailable {host >> 20} MB")
    for n in sorted(ss):
        print(f"  {n}  pids {' '.join(map(str, ss[n]))}" + ("" if os.path.exists(f"{SESS}/{n}/live.port") else "  (starting)"))


def main():
    cmd, argv = sys.argv[1], sys.argv[2:]
    {"ensure": lambda a: ensure(), "run": cmd_run, "spawn": cmd_spawn, "alive": cmd_alive, "kill": cmd_kill,
     "stat": cmd_stat, "free": lambda a: print(*[x >> 20 for x in pool_free()])}[cmd](argv)


if __name__ == "__main__":
    main()
