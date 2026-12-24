#!/usr/bin/env python3
"""wintry.py: the real game with the loader on the Windows machine, where nobody sees or hears it.  What sshd starts lives in session 0, which has no
desktop; the loader's [dev] mute closes the sound.  The game is a copy of its own (C:\\om-try\\gog), not the one the owner plays.  `--steam` before the command: C:\\om-try\\steam, Steam's program
with its wrapper taken off, as in ml.py (the wrapped one would call Steam onto the desktop).

  wintry.py stage [--mods 'mods/*']      copies the game (once), the built winmm.dll and the mods
  wintry.py run [--seconds 120] [--ini 'display.size=1920x1080; ...'] [-- arguments]     blocks until the game ends, the time is over or `stop`: start it in the background; prints how it ran
  wintry.py run --card ..                in the owner's session, for the graphics card: on a Windows desktop of its own that is never shown (hide.c), through rhost's queue
  wintry.py lua 'return mod.sym.get("g_frame_count")'      (- = from stdin)
  wintry.py click W H X Y                on the game's pixel X,Y while it draws W x H (as `g` of ml.py)
  wintry.py key 0x4f                     a key by its Windows number
  wintry.py shot TO.png                  the game's own picture (sgl_GrabScreen): right also where no window can be seen
  wintry.py get FILE [TO]                a file of the game's folder
  wintry.py log | stop | free            free: somebody else may use the folder now (else ten minutes after your last command)

The run ends the game when it takes more than 1200 MB, and refuses to start with less than 1500 MB left on the machine (exit 75)."""
import argparse
import fcntl
import glob
import json
import os
import re
import subprocess
import sys
import tempfile
import time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
HOST = os.environ.get("RHOST_WIN", "win")
ED = "gog"
RUN = r"""param([string]$Edition = 'gog', [int]$Seconds = 120, [string]$Arguments = '/nointro')
$ErrorActionPreference = 'Stop'
$d = "C:\om-try\$Edition"
if ((Get-Process -Id $PID).SessionId -ne 0) { 'this is a session with a desktop: refused'; exit 2 }
$left = [int]((Get-CimInstance Win32_OperatingSystem).FreeVirtualMemory / 1024)
if ($left -lt 1500) { "LOW MEMORY: $left MB left"; exit 75 }
if (Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -like 'C:\om-try\*' }) { 'a run is going on'; exit 2 }
Remove-Item C:\om-try\stop -ErrorAction SilentlyContinue
$p = Start-Process "$d\Patrician3.exe" -ArgumentList $Arguments -WorkingDirectory $d -PassThru
$h = $p.Handle
$t = Get-Date; $most = 0; $why = 'it ended by itself'
while (-not $p.WaitForExit(500)) {
    $p.Refresh()
    $mb = [int]($p.PrivateMemorySize64 / 1MB); if ($mb -gt $most) { $most = $mb }
    if (Test-Path C:\om-try\stop) { $why = 'stopped' } elseif ($mb -gt 1200) { $why = 'more than 1200 MB' } elseif (((Get-Date) - $t).TotalSeconds -gt $Seconds) { $why = 'time over' } else { continue }
    $p.Kill(); $p.WaitForExit(); break
}
"$why after $([int]((Get-Date) - $t).TotalSeconds) s, exit code $('{0:x8}' -f $p.ExitCode), processor $([int]$p.TotalProcessorTime.TotalSeconds) s, at most $most MB"
"""
CARD = r"""if ((Get-Process -Id $PID).SessionId -eq 0) {{ 'not the session with the card'; exit 2 }}
$left = [int]((Get-CimInstance Win32_OperatingSystem).FreeVirtualMemory / 1024)
if ($left -lt 1500) {{ "LOW MEMORY: $left MB left"; exit 75 }}
if (Get-CimInstance Win32_Process | Where-Object {{ $_.ExecutablePath -like 'C:\om-try\*' }}) {{ 'a run is going on'; exit 2 }}
Remove-Item C:\om-try\stop -ErrorAction SilentlyContinue
& C:\om-try\hide.exe {seconds} 1200 C:\om-try\stop "C:\om-try\{edition}\Patrician3.exe" "{arguments}"
"""
STAGE = r"""param([string]$Edition = 'gog')
$ErrorActionPreference = 'Stop'
if (Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -like 'C:\om-try\*' }) { 'a run is going on'; exit 2 }
if ((Get-PSDrive C).Free -lt 20GB) { 'DISK LOW'; exit 75 }
$d = "C:\om-try\$Edition"
if (-not (Test-Path "$d\Patrician3.exe")) {
    robocopy C:\om-rhost\game $d /E /NFL /NDL /NJH /NP /XD save grabs openmare | Out-Null
    New-Item -ItemType Directory -Force "$d\save" | Out-Null
    if ($Edition -eq 'steam') { Remove-Item "$d\ddraw.dll", "$d\dxcfg.exe", "$d\dxcfg.ini" }
}
Remove-Item -Recurse -Force "$d\openmare" -ErrorAction SilentlyContinue
Expand-Archive C:\om-try\in.zip $d -Force
Remove-Item C:\om-try\in.zip
'ready: ' + $Edition + ', ' + (Get-Item "$d\winmm.dll").Length + ' bytes of loader, exe ' + (Get-Item "$d\Patrician3.exe").Length
"""


def ours(c):
    """C:\\om-try has one user at a time: this checkout ($OM_WIN_USER or its path) from its first command until `free`, or until ten minutes after its last command or run.
    Everybody else is refused (exit 3): a `stop` or `stage` would hit the wrong game (2026-12-24, twice in a night)."""
    me, path = os.environ.get("OM_WIN_USER", ROOT), os.path.join(tempfile.gettempdir(), "om-try-user.json")
    with open(path + ".lock", "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        try:
            o = json.load(open(path))
        except (OSError, ValueError):
            o = {}
        busy = any(os.path.exists(f"/proc/{p}") for p in o.get("runs", []))
        left = 600 - (time.time() - o.get("at", 0))
        if o and o["who"] != me and (busy or left > 0):
            print(f"IN USE by {os.path.basename(o['who'])}: " + ("a run is going on" if busy else f"free in {left / 60:.0f} minutes at the latest"))
            raise SystemExit(3)
        if c == "free":
            if os.path.exists(path):
                os.remove(path)
            return print("free")
        runs = [p for p in o.get("runs", []) if o.get("who") == me and os.path.exists(f"/proc/{p}")] + ([os.getpid()] if c == "run" else [])
        json.dump({"who": me, "at": time.time(), "runs": runs}, open(path, "w"))


def ssh(*c, **k):
    k.setdefault("stdin", subprocess.DEVNULL)           # else it eats what `lua -` is to read
    return subprocess.run(["ssh", HOST, *c], **k)


def ps(name, text, *args):
    with tempfile.TemporaryDirectory() as t:
        f = os.path.join(t, name)
        open(f, "w", newline="\r\n").write(text)
        ssh("cmd /c if not exist C:\\om-try mkdir C:\\om-try", check=True)
        subprocess.run(["scp", "-q", f, f"{HOST}:C:/om-try/{name}"], check=True)
    return ssh(f"powershell -NoProfile -ExecutionPolicy Bypass -File C:\\om-try\\{name}", *args).returncode


def stage(a):
    import zipfile
    with tempfile.TemporaryDirectory() as t:
        z = os.path.join(t, "in.zip")
        with zipfile.ZipFile(z, "w", zipfile.ZIP_DEFLATED) as f:
            f.write(os.path.join(ROOT, "build", "loader", "winmm.dll"), "winmm.dll")
            f.write(os.path.join(ROOT, "build", "loader", "pictures.dat"), "openmare/pictures.dat")
            if a.manifest:                              # as in the player's zip: core/winmm.c, om_manifest_tidy
                f.write(os.path.join(ROOT, "build", "loader", "winmm.dll"), "openmare/openmare.dll")
                f.write(os.path.join(ROOT, "loader", "core", "Patrician3.exe.manifest"), "Patrician3.exe.manifest")
            for m in glob.glob(a.mods, root_dir=ROOT):
                for d, _, fs in os.walk(os.path.join(ROOT, m)):
                    for x in fs:
                        p = os.path.join(d, x)
                        f.write(p, "openmare/mods/" + os.path.relpath(p, os.path.dirname(os.path.join(ROOT, m.rstrip("/")))))
            if ED == "steam":
                src = os.environ.get("OM_STEAM", "/mnt/ephemeral/openmare/editions/steam")
                for x, y in (("ddraw_Dll.dll",) * 2, ("AIM.dll",) * 2, ("gl.cfg",) * 2, ("P2.cfg",) * 2, ("Patrician3.exe.unpacked.exe", "Patrician3.exe")):
                    f.write(os.path.join(src, x), y)
        ssh("cmd /c if not exist C:\\om-try mkdir C:\\om-try", check=True)
        subprocess.run(["scp", "-q", z, f"{HOST}:C:/om-try/in.zip"], check=True)
    return ps("stage.ps1", STAGE, "-Edition", ED)


def run(a):
    sec = {"dev": ["mute = on", "server = on"]}
    for kv in filter(None, (x.strip() for x in (a.ini or "").split(";"))):
        k, v = kv.split("=", 1)
        s, k = k.strip().split(".", 1)
        sec.setdefault(s, []).append(f"{k} = {v.strip()}")
    with tempfile.TemporaryDirectory() as t:
        f = os.path.join(t, "settings.ini")
        open(f, "w").write("".join(f"[{s}]\n" + "\n".join(v) + "\n\n" for s, v in sec.items()))
        subprocess.run(["scp", "-q", f, f"{HOST}:C:/om-try/{ED}/openmare/settings.ini"], check=True)
    if a.card:
        with tempfile.TemporaryDirectory() as t:
            exe, job = os.path.join(t, "hide.exe"), os.path.join(t, "card.ps1")
            subprocess.run(["i686-w64-mingw32-gcc", "-O2", "-static-libgcc", "-s", "-o", exe, os.path.join(ROOT, "loader", "tools", "hide.c")], check=True)
            open(job, "w", newline="\r\n").write(CARD.format(seconds=a.seconds, edition=ED, arguments=" ".join(a.args) or "/nointro"))
            subprocess.run(["scp", "-q", exe, job, f"{HOST}:C:/om-try/"], check=True)
        sys.path.insert(0, os.path.join(ROOT, "tools", "rhost"))
        import rhost
        r = rhost.win_job(f"om-try-{os.getpid()}", "C:\\om-try\\card.ps1")
        print(r if isinstance(r, str) else getattr(r, "stdout", r))
        return 0
    return ps("run.ps1", RUN, "-Edition", ED, "-Seconds", str(a.seconds), "-Arguments", '"' + (" ".join(a.args) or "/nointro") + '"')


def log_text():
    return ssh(f"cmd /c type C:\\om-try\\{ED}\\openmare\\openmare.log", capture_output=True).stdout.decode("latin1")


def lua(a):
    port = re.search(r"dev server on 127\.0\.0\.1:(\d+)", log_text())
    if not port:
        raise SystemExit("no dev server in the log: is the game running?")
    code = sys.stdin.read() if a.code == "-" else a.code
    p = subprocess.Popen(["ssh", "-W", f"127.0.0.1:{port[1]}", HOST], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    p.stdin.write(b"lua " + code.encode().hex().encode() + b"\n")
    p.stdin.flush()
    r = p.stdout.readline().decode("utf-8", "replace").rstrip("\n")
    p.stdin.close()
    p.wait()
    ok, _, text = r.partition(" ")
    print(re.sub(r"\\(.)", lambda m: "\n" if m[1] == "n" else m[1], text))
    return ok != "ok"


IN = """local ffi = require('ffi')
pcall(ffi.cdef, [[int __stdcall PostMessageA(void*, unsigned, unsigned, int); int __stdcall GetClientRect(void*, int*); void* __stdcall FindWindowExA(void*, void*, const char*, const char*);
  unsigned __stdcall GetWindowThreadProcessId(void*, unsigned*); unsigned __stdcall GetCurrentProcessId(void); int __stdcall GetClassNameA(void*, char*, int); void* __stdcall GetModuleHandleA(const char*);
  void* __stdcall GetProcAddress(void*, const char*); int __stdcall CreateDirectoryA(const char*, void*);]])
local u, k = ffi.load('user32'), ffi.load('kernel32')
local h, pid, cls = nil, ffi.new('unsigned[1]'), ffi.new('char[64]')
repeat h = u.FindWindowExA(nil, h, nil, nil); if h ~= nil then u.GetWindowThreadProcessId(h, pid); u.GetClassNameA(h, cls, 64) end
until h == nil or (pid[0] == k.GetCurrentProcessId() and ffi.string(cls):sub(1, 4) == 'Afx:')
"""


def click(a):
    return lua(argparse.Namespace(code=IN + f"""local r = ffi.new('int[4]'); u.GetClientRect(h, r)
local s = math.min(r[2] / {a.w}, r[3] / {a.h})
local p = math.floor((r[2] - {a.w} * s) / 2 + ({a.x} + 0.5) * s) + 65536 * math.floor((r[3] - {a.h} * s) / 2 + ({a.y} + 0.5) * s)
u.PostMessageA(h, 0x200, 0, p); u.PostMessageA(h, 0x201, 1, p); u.PostMessageA(h, 0x202, 0, p)
return 'window ' .. r[2] .. ' x ' .. r[3]"""))


def key(a):
    return lua(argparse.Namespace(code=IN + f"u.PostMessageA(h, 0x100, {a.vk}, 1); u.PostMessageA(h, 0x101, {a.vk}, -1073741823) return 'sent'"))


def shot(a):
    rc = lua(argparse.Namespace(code=IN + """k.CreateDirectoryA('grabs', nil)
return ffi.cast('int (__cdecl *)(int, const char *)', k.GetProcAddress(k.GetModuleHandleA('ddraw_dll.dll'), 'sgl_GrabScreen'))(2, 'grabs/try')"""))
    n = ssh(f"cmd /c dir /b /o-d C:\\om-try\\{ED}\\grabs", capture_output=True, text=True).stdout.split()
    if rc or not n:
        return 1
    with tempfile.TemporaryDirectory() as t:
        subprocess.run(["scp", "-q", f"{HOST}:C:/om-try/{ED}/grabs/{n[0]}", t], check=True)
        return subprocess.run(["magick", os.path.join(t, n[0]), a.to]).returncode


def get(a):
    return subprocess.run(["scp", "-q", f"{HOST}:C:/om-try/{ED}/{a.file}", a.to]).returncode


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--steam", action="store_true")
    sp = ap.add_subparsers(dest="c", required=True)
    p = sp.add_parser("stage"); p.set_defaults(fn=stage); p.add_argument("--mods", default="mods/*"); p.add_argument("--manifest", action="store_true")
    p = sp.add_parser("run"); p.set_defaults(fn=run); p.add_argument("--seconds", type=int, default=120); p.add_argument("--ini"); p.add_argument("--card", action="store_true"); p.add_argument("args", nargs="*")
    p = sp.add_parser("lua"); p.set_defaults(fn=lua); p.add_argument("code")
    p = sp.add_parser("click"); p.set_defaults(fn=click)
    for v in "whxy":
        p.add_argument(v, type=int)
    p = sp.add_parser("key"); p.set_defaults(fn=key); p.add_argument("vk", type=lambda v: int(v, 0))
    p = sp.add_parser("shot"); p.set_defaults(fn=shot); p.add_argument("to")
    p = sp.add_parser("get"); p.set_defaults(fn=get); p.add_argument("file"); p.add_argument("to", nargs="?", default=".")
    p = sp.add_parser("log"); p.set_defaults(fn=lambda a: print(log_text()[0 if a.all else -6000:])); p.add_argument("--all", action="store_true")
    sp.add_parser("stop").set_defaults(fn=lambda a: ssh("cmd /c echo.> C:\\om-try\\stop").returncode)
    sp.add_parser("free").set_defaults(fn=lambda a: 0)
    a = ap.parse_args()
    ED = "steam" if a.steam else "gog"
    if a.c != "log":
        ours(a.c)
    r = a.fn(a)
    if a.c == "run":
        ours("ended")
    raise SystemExit(r)
