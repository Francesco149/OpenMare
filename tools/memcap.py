"""memcap.py — the heavy tools cap themselves.  `import memcap; memcap.hard(4000)` as the first thing a tool does: it runs itself again
inside its own cgroup with a hard MemoryMax and no swap (children included), so a runaway kills the tool, not the desktop and every other
session (2026-12-22: one uncapped python reached 17.9 GB and took all sessions down).  $OM_MEMCAP_MIB overrides the size."""
import os, shutil, sys, time


def hard(mib):
    if os.environ.get("OM_MEMCAPPED") or not sys.platform.startswith("linux"):
        return
    mib = int(os.environ.get("OM_MEMCAP_MIB", mib))
    os.environ["OM_MEMCAPPED"] = str(mib)
    # its own unit name: systemd-run names a scope after the PID, which a caller's own systemd-run (tools/job) already used
    if shutil.which("systemd-run"):
        sys.stdout.flush()
        os.execvp("systemd-run", ["systemd-run", "--user", "--quiet", "--scope", "--unit=memcap-%d-%d" % (os.getpid(), time.time_ns()), "-p", "MemoryMax=%dM" % mib, "-p", "MemorySwapMax=0", "--",
                                  sys.executable] + sys.orig_argv[1:])
    import resource
    resource.setrlimit(resource.RLIMIT_AS, (mib << 20, mib << 20))
