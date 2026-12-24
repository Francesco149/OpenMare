#!/usr/bin/env python3
"""ml.py: build the loader and try it in the real game under wine, on an X display of its own, muted: nothing appears on the desktop.

  ml.py build
  ml.py start [gog|steam] [--screen WxH] [--ini 'display.mode=window; ...'] [--without | --manifest] [--wm] [--mods 'loader/examples/* ...'] [-- arguments of the game]
  ml.py do 'wait 5; shot a; click 400 300; key Return'      (tools/product/live.py; pictures land in WORK/live/shots)
                      its own words: `grab NAME` a picture with the pointer in it, `x ...` any xdotool command, `g W H X Y` a click on the game's pixel X,Y while it draws W x H, `other` opens a second program (notepad), `win` lists the windows
  ml.py lua 'return mod.sym.get("g_frame_count")'       (runs in the game; needs a start with --ini 'dev.server=on'; - = from stdin)
  ml.py log | stop

--manifest: the way in that Proton takes, Patrician3.exe.manifest, instead of WINEDLLOVERRIDES.

WORK = $OM_LOADER_WORK or /mnt/ephemeral/openmare/loader-work; two people at once: each a WORK and an $OM_DISPLAY (default 88) of his own.  WORK/gog and WORK/steam are copies of the player's folder, made on first use.  The steam
one runs the exe with Steam's wrapper taken off (/mnt/ephemeral/openmare/editions/steam: wine here has no Steam); its code is Steam's."""
import argparse
import contextlib
import glob
import io
import os
import re
import shutil
import socket
import subprocess
import sys
import time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
WORK = os.environ.get("OM_LOADER_WORK", "/mnt/ephemeral/openmare/loader-work")
GOG = os.environ.get("OM_GOG", "/mnt/ephemeral/gog/Patrician 3")
STEAM = os.environ.get("OM_STEAM", "/mnt/ephemeral/openmare/editions/steam")
DLL = os.path.join(ROOT, "build", "loader", "winmm.dll")
os.environ.setdefault("OPENMARE_LIVE", os.path.join(WORK, "live"))
os.environ["LIVE_OVERRIDES"] = ";winmm=n,b"
sys.path.insert(0, os.path.join(ROOT, "tools", "product"))
import live  # noqa: E402


def stage(ed):
    d = os.path.join(WORK, ed)
    if os.path.exists(os.path.join(d, "Patrician3.exe")):
        return d
    os.makedirs(WORK, exist_ok=True)
    subprocess.run(["cp", "-r", "--reflink=auto", GOG, d], check=True)
    for f in ("openmare-debug.exe", "ddraw_Dll_orig.dll", "new_game.seg.jsonl", "webcache.zip"):
        if os.path.exists(os.path.join(d, f)):
            os.remove(os.path.join(d, f))
    if ed == "steam":
        for f in ("ddraw_Dll.dll", "AIM.dll", "gl.cfg", "P2.cfg"):
            shutil.copy(os.path.join(STEAM, f), d)
        shutil.copy(os.path.join(STEAM, "Patrician3.exe.unpacked.exe"), os.path.join(d, "Patrician3.exe"))
        for f in ("ddraw.dll", "dxcfg.exe", "dxcfg.ini"):
            os.remove(os.path.join(d, f))
    return d


def build(a):
    r = subprocess.run(["nix", "develop", "--command", "make", "-C", "loader", "-j8"], cwd=ROOT, capture_output=True, text=True)
    if r.returncode:
        print("\n".join(l for l in (r.stdout + r.stderr).splitlines() if "error:" in l or "warning:" in l or "undefined" in l or "***" in l)[:6000])
    else:
        print(f"{DLL}: {os.path.getsize(DLL)} bytes")
    return r.returncode


def start(a):
    d = stage(a.edition)
    os.makedirs(live.S, exist_ok=True)
    if os.path.exists(live.STATE):
        live.stop(None)
    dst = os.path.join(d, "winmm.dll")
    if a.without:
        if os.path.exists(dst):
            os.remove(dst)
    else:
        shutil.copy(DLL, dst)
        os.makedirs(os.path.join(d, "openmare"), exist_ok=True)
        shutil.copy(os.path.join(os.path.dirname(DLL), "pictures.dat"), os.path.join(d, "openmare"))
    ini = os.path.join(d, "openmare", "settings.ini")
    way = os.path.join(d, "Patrician3.exe.manifest"), os.path.join(d, "openmare", "openmare.dll")          # as under Proton: core/winmm.c
    for f in filter(os.path.exists, way):
        os.remove(f)
    if a.manifest:
        os.makedirs(os.path.dirname(way[1]), exist_ok=True)
        shutil.copy(os.path.join(ROOT, "loader", "core", "Patrician3.exe.manifest"), way[0])
        shutil.move(dst, way[1])
        os.environ["LIVE_OVERRIDES"] = ""
    if a.ini is not None:
        os.makedirs(os.path.dirname(ini), exist_ok=True)
        sec = {}
        for kv in filter(None, (x.strip() for x in a.ini.split(";"))):
            k, v = kv.split("=", 1)
            s, k = k.split(".", 1)
            sec.setdefault(s, []).append(f"{k} = {v}")
        open(ini, "w").write("".join(f"[{s}]\n" + "\n".join(v) + "\n\n" for s, v in sec.items()))
    if a.mods is not None:                      # exactly these folders
        mods = os.path.join(d, "openmare", "mods")
        shutil.rmtree(mods, ignore_errors=True)
        os.makedirs(mods)
        for p in a.mods.split():
            for m in glob.glob(p):
                shutil.copytree(m, os.path.join(mods, os.path.basename(m.rstrip("/"))))
    live.start(argparse.Namespace(game=d, display=int(os.environ.get("OM_DISPLAY", "88")), screen=a.screen, exe=os.path.join(d, "Patrician3.exe"), args=a.args or ["/nointro"]))
    st = live.json.load(open(live.STATE))
    live.json.dump(dict(st, screen=a.screen), open(live.STATE, "w"))
    if a.wm:
        time.sleep(0.5)
        subprocess.Popen(["nix", "shell", "nixpkgs#openbox", "-c", "openbox"], env=live.env(int(os.environ.get("OM_DISPLAY", "88"))), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)


def do(a):
    st = live.json.load(open(live.STATE))
    e, rc = live.env(st["display"]), 0
    for c in filter(None, (c.strip() for c in a.what.split(";"))):
        w, _, v = c.partition(" ")
        if w == "grab":                                 # `import` leaves the pointer out
            f = os.path.join(live.S, "shots", v + ".png")
            subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "x11grab", "-draw_mouse", "1", "-i", e["DISPLAY"], "-frames:v", "1", f], env=e, stdin=subprocess.DEVNULL)
            print(f)
        elif w == "x":
            print(subprocess.run(["xdotool", *v.split()], env=e, capture_output=True, text=True).stdout, end="")
        elif w == "g":                                  # g W H X Y: a click on the game's pixel X,Y when it draws W x H, borderless, filter not integer
            gw, gh, gx, gy = map(int, v.split())
            sw, sh = map(int, st["screen"].split("x"))
            k = min(sw / gw, sh / gh)
            live.do(argparse.Namespace(what=f"click {int((sw - gw * k) / 2 + (gx + 0.5) * k)} {int((sh - gh * k) / 2 + (gy + 0.5) * k)}"))
        elif w == "other":
            subprocess.Popen(["wine", "notepad"], env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        elif w == "win":
            print("\n".join(l.strip() for l in subprocess.run(["xwininfo", "-root", "-tree"], env=e, capture_output=True, text=True).stdout.splitlines() if '"' in l and "10x10+" not in l))
        else:
            with contextlib.redirect_stdout(io.StringIO()) as o:
                rc = live.do(argparse.Namespace(what=c))
            print("".join(l + "\n" for l in o.getvalue().splitlines() if "is running" not in l), end="")
        if rc:
            break
    return rc


def log_text():
    st = live.json.load(open(live.STATE))
    return open(os.path.join(st["game"], "openmare", "openmare.log"), encoding="latin1").read()


def log(a):
    print(log_text()[-6000:])


def lua(a):
    port = re.search(r"dev server on 127\.0\.0\.1:(\d+)", log_text())
    if not port:
        raise SystemExit("the game's dev server is off: start with --ini 'dev.server=on'")
    code = sys.stdin.read() if a.code == "-" else a.code
    with socket.create_connection(("127.0.0.1", int(port[1])), 30) as s:
        s.sendall(b"lua " + code.encode().hex().encode() + b"\n")
        r = s.makefile("rb").readline().decode("utf-8", "replace").rstrip("\n")
    ok, _, text = r.partition(" ")
    print(re.sub(r"\\(.)", lambda m: "\n" if m[1] == "n" else m[1], text))
    return ok != "ok"


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sp = ap.add_subparsers(dest="c", required=True)
    sp.add_parser("build").set_defaults(fn=build)
    p = sp.add_parser("start"); p.set_defaults(fn=start)
    p.add_argument("edition", nargs="?", default="gog", choices=["gog", "steam"]); p.add_argument("--screen", default="1280x1024")
    p.add_argument("--ini"); p.add_argument("--without", action="store_true"); p.add_argument("--manifest", action="store_true"); p.add_argument("--wm", action="store_true"); p.add_argument("--mods"); p.add_argument("args", nargs="*")
    p = sp.add_parser("do"); p.set_defaults(fn=do); p.add_argument("what")
    p = sp.add_parser("lua"); p.set_defaults(fn=lua); p.add_argument("code")
    sp.add_parser("log").set_defaults(fn=log)
    sp.add_parser("stop").set_defaults(fn=live.stop)
    a = ap.parse_args()
    raise SystemExit(a.fn(a))
