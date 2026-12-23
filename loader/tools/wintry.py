#!/usr/bin/env python3
"""wintry.py: the real game with the loader on the Windows machine, where nobody sees or hears it.  What sshd starts lives in session 0, which has no
desktop; the loader's [dev] mute closes the sound.  The game is a copy of its own (C:\\om-try\\game), not the one the owner plays.

  wintry.py stage [--mods 'mods/*']      copies the game (once), the built winmm.dll and the mods
  wintry.py run [--seconds 120] [--ini 'display.size=1920x1080; ...'] [-- arguments]     blocks until the game ends, the time is over or `stop`: start it in the background; prints how it ran
  wintry.py lua 'return mod.sym.get("g_frame_count")'      (- = from stdin)
  wintry.py get FILE [TO]                a file of the game's folder
  wintry.py log | stop

The run ends the game when it takes more than 1200 MB, and refuses to start with less than 1500 MB left on the machine (exit 75)."""
import argparse
import glob
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
HOST = os.environ.get("RHOST_WIN", "win")
RUN = r"""param([int]$Seconds = 120, [string]$Arguments = '/nointro')
$ErrorActionPreference = 'Stop'
$d = 'C:\om-try\game'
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
STAGE = r"""$ErrorActionPreference = 'Stop'
if (Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -like 'C:\om-try\*' }) { 'a run is going on'; exit 2 }
if ((Get-PSDrive C).Free -lt 20GB) { 'DISK LOW'; exit 75 }
if (-not (Test-Path C:\om-try\game\Patrician3.exe)) { robocopy C:\om-rhost\game C:\om-try\game /E /NFL /NDL /NJH /NP /XD save grabs openmare | Out-Null; New-Item -ItemType Directory -Force C:\om-try\game\save | Out-Null }
Remove-Item -Recurse -Force C:\om-try\game\openmare -ErrorAction SilentlyContinue
Expand-Archive C:\om-try\in.zip C:\om-try\game -Force
Remove-Item C:\om-try\in.zip
'ready: ' + (Get-Item C:\om-try\game\winmm.dll).Length + ' bytes of loader'
"""


def ssh(*c, **k):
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
            for m in glob.glob(a.mods, root_dir=ROOT):
                for d, _, fs in os.walk(os.path.join(ROOT, m)):
                    for x in fs:
                        p = os.path.join(d, x)
                        f.write(p, "openmare/mods/" + os.path.relpath(p, os.path.dirname(os.path.join(ROOT, m.rstrip("/")))))
        ssh("cmd /c if not exist C:\\om-try mkdir C:\\om-try", check=True)
        subprocess.run(["scp", "-q", z, f"{HOST}:C:/om-try/in.zip"], check=True)
    return ps("stage.ps1", STAGE)


def run(a):
    sec = {"dev": ["mute = on", "server = on"]}
    for kv in filter(None, (x.strip() for x in (a.ini or "").split(";"))):
        k, v = kv.split("=", 1)
        s, k = k.strip().split(".", 1)
        sec.setdefault(s, []).append(f"{k} = {v.strip()}")
    with tempfile.TemporaryDirectory() as t:
        f = os.path.join(t, "settings.ini")
        open(f, "w").write("".join(f"[{s}]\n" + "\n".join(v) + "\n\n" for s, v in sec.items()))
        subprocess.run(["scp", "-q", f, f"{HOST}:C:/om-try/game/openmare/settings.ini"], check=True)
    return ps("run.ps1", RUN, "-Seconds", str(a.seconds), "-Arguments", '"' + (" ".join(a.args) or "/nointro") + '"')


def log_text():
    return ssh("cmd /c type C:\\om-try\\game\\openmare\\openmare.log", capture_output=True).stdout.decode("latin1")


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


def get(a):
    return subprocess.run(["scp", "-q", f"{HOST}:C:/om-try/game/{a.file}", a.to]).returncode


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sp = ap.add_subparsers(dest="c", required=True)
    p = sp.add_parser("stage"); p.set_defaults(fn=stage); p.add_argument("--mods", default="mods/*")
    p = sp.add_parser("run"); p.set_defaults(fn=run); p.add_argument("--seconds", type=int, default=120); p.add_argument("--ini"); p.add_argument("args", nargs="*")
    p = sp.add_parser("lua"); p.set_defaults(fn=lua); p.add_argument("code")
    p = sp.add_parser("get"); p.set_defaults(fn=get); p.add_argument("file"); p.add_argument("to", nargs="?", default=".")
    sp.add_parser("log").set_defaults(fn=lambda a: print(log_text()[-6000:]))
    sp.add_parser("stop").set_defaults(fn=lambda a: ssh("cmd /c echo.> C:\\om-try\\stop").returncode)
    a = ap.parse_args()
    raise SystemExit(a.fn(a))
