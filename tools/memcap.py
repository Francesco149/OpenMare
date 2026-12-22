#!/usr/bin/env python3
"""memcap.py — the heavy tools cap themselves.  `import memcap; memcap.hard(4000)` as the first thing a tool does: it runs itself again
inside its own cgroup with a hard MemoryMax and no swap (children included), so a runaway kills the tool, not the desktop and every other
session (2026-12-22: two uncapped pythons, 17.9 and 25.8 GB, another project's, took all sessions down twice in one morning).

All of them sit in one slice, `openmare.slice` ($OM_SLICE_MIB, default 10000): the project's own limit, however many agents run tools at
once.  A tool does not start while the machine has less than $OM_FLOOR_MIB (default 4000) available, or the slice less than 700 MiB: it waits
up to $OM_MEM_WAIT seconds (default 150), then ends with exit 75 `LOW MEMORY` (like `DISK LOW`: report it, do not work around it).

    python3 tools/memcap.py [-m MIB] -- CMD ARG..      # any other command (a script of your own that loads trees, a compile), default 2000

$OM_MEMCAP_MIB overrides a tool's own size."""
import os, shutil, subprocess, sys, time

SLICE = "openmare.slice"


def _slice_mib():
    return int(os.environ.get("OM_SLICE_MIB", 10000))


def free():
    """(what the machine has available, what the slice may still take) in MiB; page cache that can go does not count as used"""
    avail = next(int(l.split()[1]) // 1024 for l in open("/proc/meminfo") if l.startswith("MemAvailable:"))
    cg = f"/sys/fs/cgroup/user.slice/user-{os.getuid()}.slice/user@{os.getuid()}.service/{SLICE}"
    try:
        st = dict(l.split() for l in open(cg + "/memory.stat"))
        used = int(open(cg + "/memory.current").read()) - int(st["inactive_file"]) - int(st["active_file"])
    except (OSError, KeyError, ValueError):
        used = 0            # no process in it yet
    return avail, _slice_mib() - (used >> 20)


def _admit():
    floor, t0, said = int(os.environ.get("OM_FLOOR_MIB", 4000)), time.time(), False
    while True:
        avail, left = free()
        if avail >= floor and left >= 700:
            return
        if time.time() - t0 > float(os.environ.get("OM_MEM_WAIT", 150)):
            print(f"LOW MEMORY: {avail} MiB available on the machine (floor {floor}), {left} MiB left in {SLICE}: not starting", file=sys.stderr)
            sys.exit(75)
        if not said:
            print(f"[memcap: waiting for memory: {avail} MiB available (floor {floor}), {left} MiB left in {SLICE}]", file=sys.stderr, flush=True)
            said = True
        time.sleep(2 + os.getpid() % 3)


def _enter(mib, argv):
    subprocess.run(["systemctl", "--user", "set-property", "--runtime", SLICE, f"MemoryMax={_slice_mib()}M", "MemorySwapMax=0"], check=True)
    os.environ["OM_MEMCAPPED"], os.environ["CAP_SLICE"] = str(mib), SLICE       # CAP_SLICE: cap-run.sh of a child stays in the slice
    sys.stdout.flush()
    # its own unit name: systemd-run names a scope after the PID, which a caller's own systemd-run (tools/job) already used
    os.execvp("systemd-run", ["systemd-run", "--user", "--quiet", "--scope", f"--slice={SLICE}", "--unit=memcap-%d-%d" % (os.getpid(), time.time_ns()),
                              "-p", "MemoryMax=%dM" % mib, "-p", "MemorySwapMax=0", "--"] + argv)


def hard(mib, admit=True):
    """admit=False: a small tool that must not wait (rd: a game is up already)"""
    if os.environ.get("OM_MEMCAPPED") or not sys.platform.startswith("linux"):
        return
    mib = int(os.environ.get("OM_MEMCAP_MIB", mib))
    if shutil.which("systemd-run"):
        if admit:
            _admit()
        _enter(mib, [sys.executable] + sys.orig_argv[1:])
    import resource
    os.environ["OM_MEMCAPPED"] = str(mib)
    resource.setrlimit(resource.RLIMIT_AS, (mib << 20, mib << 20))


def main():
    a, mib = sys.argv[1:], 2000
    if a[:1] == ["-m"]:
        mib, a = int(a[1]), a[2:]
    if a[:1] == ["--"]:
        a = a[1:]
    if not a or a[0].startswith("-"):
        sys.exit(__doc__)
    if os.environ.get("OM_MEMCAPPED") or not shutil.which("systemd-run"):
        os.execvp(a[0], a)
    _admit()
    _enter(mib, a)


if __name__ == "__main__":
    main()
