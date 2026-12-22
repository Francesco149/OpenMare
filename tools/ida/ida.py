#!/usr/bin/env python3
"""ida.py — drive headless IDA 9.x on the Windows box (`ssh win`) for the Patrician 3 binaries.

  python3 tools/ida/ida.py export [TARGET ...] [--kb] [--noasm] [--fresh]   # analyse/re-export, fetch
  python3 tools/ida/ida.py fetch  [TARGET ...]                              # re-fetch outputs only
  python3 tools/ida/ida.py ctree  [TARGET ...] [--kb] [--fresh]             # the syntax trees for tools/port/emit.py (om_ctree.py)
  python3 tools/ida/ida.py status

TARGETs (default: p3 sgl): p3 = Patrician3.exe (the engine, MSVC6 + static MFC/CRT, ImageBase
0x400000), sgl = ddraw_Dll.dll (Ascaron's SGL renderer, ImageBase 0x05000000 — the VAs the port's
sgl_* references use), archiver / aim / vto = the smaller game DLLs (CPR archives, image decode,
SKDN video), gogddraw = GOG's DirectDraw-on-D3D9 wrapper (ddraw.dll, 0x18000000; not retail — rhost
sandboxes it).
Windows layout: C:\\om-ida\\<tgt>\\<file> (+ the cached .i64 next to it), outputs
C:\\om-ida\\out\\<tgt>\\ → fetched to $OPENMARE_EPHE/decompiled-ida/<tgt>/ (derived from the
user's binary: never commit). Separate from the siblings' C:\\orc-ida / C:\\oss-ida / C:\\de-ida
(own dirs, own DBs), so all can run at once.
--kb builds tools/ida/gen_knowledge.py's pack (port provenance names) and applies it before export.
"""
import argparse, os, subprocess, sys, concurrent.futures as cf

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EPHE = os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare")
LOCAL = os.environ.get("OPENMARE_IDA_LOCAL", os.path.join(EPHE, "decompiled-ida"))
WIN = r"C:\om-ida"
GAME = r"C:\GOG Games\Patrician 3"
TARGETS = {
    # tag: (file name in the GOG dir, expected sha256 — docs/reference/vendor-binaries.md)
    "p3": ("Patrician3.exe", "fe436dc5f8addc4d3aa437eb48a8bc6415d9ba5577c1027d06db9bb915eddece"),
    "sgl": ("ddraw_Dll.dll", "694497deddb53faa915007cf088ad1cd119dcf45068f04498cfe1b1d4292901c"),
    "archiver": ("archiver.dll", None),
    "aim": ("AIM.dll", None),
    "vto": ("Vto.dll", None),
    "schnell": ("Schnelltransfer.dll", None),       # the network layer
    "gogddraw": ("ddraw.dll", "0d96ff5701edcd98d5dd90988cb545c0649fe64b25fe008ab119a651510f1a0f"),
}
CT_FILES = ["ctree.jsonl", "ctypes.json", "cglobals.json", "ctree_log.txt", "ida.log"]
FILES = ["all_ida.c", "all_ida.asm", "functions_ida.tsv", "data_xrefs.tsv", "strings_ida.tsv",
         "vtables_ida.tsv", "rtti_ida.tsv", "imports_ida.tsv", "fingerprints.jsonl",
         "export_summary.txt", "export_log.txt", "ida.log"]


def ssh(cmd, check=True):
    r = subprocess.run(["ssh", "-o", "BatchMode=yes", "-o", "LogLevel=ERROR", "win", cmd],
                       capture_output=True, text=True)
    if check and r.returncode:
        sys.exit("ssh failed (%d): %s\n%s" % (r.returncode, cmd[:200], (r.stderr or "")[-2000:]))
    return r.stdout


def gate():
    """the box is shared: no run starts with more than 10 sshd processes (exit 75, nothing started) or with C: nearly full"""
    n, free = ssh("(Get-Process sshd).Count; [int]((Get-PSDrive C).Free/1GB)").split()
    if int(n) > 10:
        print("BUSY: %s sshd processes on the Windows box (limit 10); nothing started" % n)
        sys.exit(75)
    if int(free) < 4:
        print("DISK LOW: %s GB free on C:" % free)
        sys.exit(75)


def scp_to(local, remote):
    subprocess.run(["scp", "-q", "-o", "BatchMode=yes", "-o", "LogLevel=ERROR", local,
                    "win:" + remote.replace("\\", "/")], check=True)


def stage(tgts):
    ssh(r"New-Item -ItemType Directory -Force C:\om-ida\out | Out-Null")
    for f in ("om_ida_export.py", "run_ida.ps1"):       # om_ctree.py: per database copy, see main
        scp_to(os.path.join(ROOT, "tools/ida", f), WIN + "\\" + f)
    for t in tgts:
        fn, sha = TARGETS[t]
        dst = "%s\\%s\\%s" % (WIN, t, fn)
        ps = ("New-Item -ItemType Directory -Force '%s\\%s' | Out-Null; "
              "if (-not (Test-Path '%s')) { Copy-Item '%s\\%s' '%s' }; "
              "(Get-FileHash '%s').Hash.ToLower()") % (WIN, t, dst, GAME, fn, dst, dst)
        got = ssh(ps).strip()
        if sha and got != sha:
            sys.exit("[%s] %s sha256 %s != expected %s (docs/reference/vendor-binaries.md)" % (t, dst, got, sha))


def export_one(t, kb_win, noasm):
    f = "%s\\%s\\%s" % (WIN, t, TARGETS[t][0])
    i64 = f + ".i64"
    inp = i64 if "True" in ssh("Test-Path '%s'" % i64) else f
    opts = []
    if kb_win:
        opts.append("kb=" + kb_win)
    if noasm:
        opts.append("noasm")
    cmd = "powershell -NoProfile -ExecutionPolicy Bypass -File %s\\run_ida.ps1 -Exe '%s' -Out '%s\\out\\%s'" % (WIN, inp, WIN, t)
    if opts:
        cmd += " -Opts '%s'" % ";".join(opts)
    return t, ssh(cmd).strip()


def ctree_fetch(t, d):
    """the export's files, compressed on the box"""
    dst = os.path.join(LOCAL, t)
    os.makedirs(dst, exist_ok=True)
    for f in CT_FILES:
        ssh("tar -C '%s\\out' -czf '%s\\out\\%s.tgz' '%s'" % (d, d, f, f), check=False)
        subprocess.run(["scp", "-q", "-o", "BatchMode=yes", "-o", "LogLevel=ERROR", "win:%s/out/%s.tgz" % (d.replace("\\", "/"), f), dst + "/"], check=False)
        if os.path.exists(dst + "/" + f + ".tgz"):
            subprocess.run(["tar", "-C", dst, "-xzf", dst + "/" + f + ".tgz"], check=False)
            os.remove(dst + "/" + f + ".tgz")
            os.path.exists(dst + "/" + f) and os.chmod(dst + "/" + f, 0o644)


def ctree_one(t, opts, fresh, ct="ct"):
    """om_ctree.py on its own copy of the database (C:\\om-ida\\ct\\<t>): it pins prototypes, which the text export must not see"""
    fn = TARGETS[t][0]
    src, d = "%s\\%s\\%s.i64" % (WIN, t, fn), "%s\\%s\\%s" % (WIN, ct, t)
    ps = ("New-Item -ItemType Directory -Force '%s' | Out-Null; " % d +
          ("Remove-Item -ErrorAction SilentlyContinue '%s\\%s.i64'; " % (d, fn) if fresh else "") +
          "if (-not (Test-Path '%s\\%s.i64')) { Copy-Item '%s' '%s\\%s.i64' }" % (d, fn, src, d, fn))
    ssh(ps)
    cmd = ("powershell -NoProfile -ExecutionPolicy Bypass -File %s\\run_ida.ps1 -Exe '%s\\%s.i64' -Out '%s\\out' -Script '%s\\%s\\in\\om_ctree.py'"
           % (WIN, d, fn, d, WIN, ct))
    if opts:
        cmd += " -Opts '%s'" % ";".join(opts)
    out = ssh(cmd).strip()
    ctree_fetch(t, d)
    return t, out


def fetch(t):
    dst = os.path.join(LOCAL, t)
    os.makedirs(dst, exist_ok=True)
    src = "win:C:/om-ida/out/%s/" % t
    for f in FILES:
        subprocess.run(["scp", "-q", "-o", "BatchMode=yes", "-o", "LogLevel=ERROR", src + f, dst + "/"], check=False)
        p = os.path.join(dst, f)
        if os.path.exists(p):   # LF + readable (an older export, or a Windows-written log, has CRLF / NTFS modes)
            os.chmod(p, 0o644)
            b = open(p, "rb").read()
            if b"\r\n" in b:
                open(p, "wb").write(b.replace(b"\r\n", b"\n"))
    s = os.path.join(dst, "export_summary.txt")
    return open(s).read().strip() if os.path.exists(s) else "(no summary)"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", choices=["export", "fetch", "ctree", "status"])
    ap.add_argument("targets", nargs="*")
    ap.add_argument("--kb", action="store_true", help="apply tools/ida/gen_knowledge.py's pack first")
    ap.add_argument("--noasm", action="store_true")
    ap.add_argument("--fresh", action="store_true", help="re-analyse from the binary (drop the cached .i64)")
    ap.add_argument("--fetch-only", action="store_true", help="ctree: only fetch the files of a finished export")
    ap.add_argument("--db", default="ct", help="ctree: the database copy's directory under C:\\\\om-ida")
    ap.add_argument("--nosolve", action="store_true", help="ctree: use the funcs.tsv / pops.tsv that are there")
    ap.add_argument("--opt", action="append", help="ctree: a raw om_ctree.py option (pins=N, nopin)")
    a = ap.parse_args()
    tgts = a.targets or ["p3", "sgl"]
    for t in tgts:
        if t not in TARGETS:
            sys.exit("unknown target %s (have: %s)" % (t, ", ".join(TARGETS)))
    if a.cmd == "status":
        print(ssh(r"Get-ChildItem C:\om-ida -Recurse -Include *.i64,export_summary.txt | "
                  r"Select FullName,Length,LastWriteTime | ft -AutoSize | Out-String -Width 200"))
        return
    if a.cmd == "ctree" and a.fetch_only:       # an export that finished after its client went away
        for t in tgts:
            ctree_fetch(t, "%s\\%s\\%s" % (WIN, a.db, t))
            print(open(os.path.join(LOCAL, t, "ctree_log.txt")).read()[-1500:])
        return
    if a.cmd == "ctree":
        gate()
        stage(tgts)
        IN = "%s\\%s\\in" % (WIN, a.db)       # the inputs of this database copy: two exports with different --db do not share a file
        ssh("New-Item -ItemType Directory -Force '%s' | Out-Null" % IN)
        scp_to(os.path.join(ROOT, "tools/ida/om_ctree.py"), IN + "\\om_ctree.py")
        for t in tgts:
            opts = []
            if a.kb and t == "p3":
                kbl = os.path.join(LOCAL, "ctree_kb.%s.json" % t)
                subprocess.run([sys.executable, os.path.join(ROOT, "tools/port/kb_ida.py"), "-o", kbl], check=True)
                scp_to(kbl, IN + "\\ctree_kb.%s.json" % t)
                scp_to(os.path.join(ROOT, "kb/types.h"), IN + "\\types.%s.h" % t)
                opts += ["kb=%s\\ctree_kb.%s.json" % (IN, t), "types=%s\\types.%s.h" % (IN, t)]
            if not a.nosolve:                    # the functions and what every call pops, solved from the machine code
                subprocess.run([sys.executable, os.path.join(ROOT, "tools/port/spsolve.py"), "--target", t], check=True)
            for o, f in (("funcs", "funcs.tsv"), ("icalls", "pops.tsv"), ("spd", "spd.tsv")):
                scp_to(os.path.join(LOCAL, t, f), "%s\\%s.%s" % (IN, t, f))
                opts.append("%s=%s\\%s.%s" % (o, IN, t, f))
            for k in ("retuse", "keeps", "takes", "noedx", "varargs"):                   # tools/port/retuse.py: whose result is read, who leaves ecx / edx alone
                ru = os.path.join(LOCAL, t, k + ".tsv")
                if os.path.exists(ru):
                    scp_to(ru, IN + "\\%s.%s.tsv" % (k, t))
                    opts.append("%s=%s\\%s.%s.tsv" % (k, IN, k, t))
            if a.fresh:
                opts.append("fresh=1")
            opts += a.opt or []
            print("[%s] %s" % ctree_one(t, opts, a.fresh, a.db))
            print(open(os.path.join(LOCAL, t, "ctree_log.txt")).read()[-1500:])
        return
    if a.cmd == "export":
        gate()
        stage(tgts)
        kb_win = {}
        if a.kb:
            os.makedirs(LOCAL, exist_ok=True)
            for t in tgts:
                kbl = os.path.join(LOCAL, "knowledge.%s.json" % t)
                subprocess.run([sys.executable, os.path.join(ROOT, "tools/ida/gen_knowledge.py"),
                                "-o", kbl, "--target", t], check=True)
                kb_win[t] = WIN + "\\knowledge.%s.json" % t
                scp_to(kbl, kb_win[t])
        if a.fresh:
            for t in tgts:
                ssh("Remove-Item -ErrorAction SilentlyContinue '%s\\%s\\%s.i64'; exit 0" % (WIN, t, TARGETS[t][0]))
        with cf.ThreadPoolExecutor(len(tgts)) as ex:
            for t, out in ex.map(lambda x: export_one(x, kb_win.get(x), a.noasm), tgts):
                print("[%s] %s" % (t, out))
    for t in tgts:
        print("[%s] %s" % (t, fetch(t)))


if __name__ == "__main__":
    main()
