#!/usr/bin/env python3
"""live.py — openmare-standalone.exe under wine on an X display of its own (Xvfb), muted: nothing appears on the desktop.

  python3 tools/product/live.py start [--game DIR] [--display N] [--screen WxH] [--exe EXE] [-- the exe's arguments]
  python3 tools/product/live.py do 'shot a; click 400 300; wait 2; move 10 10; down; up; key Return; type Hans; shot b'
  python3 tools/product/live.py log | stop

DIR must be a copy of the game (`cp -r --reflink=auto`): saves and the log go there.  Coordinates are those of the X display.  LIVE_AUDIO=FILE at `start` records the sound.  Everything runs in
one memory-capped slice (tools/memcap.py).  GOG's ddraw.dll is used, or wine's own one while the file $OPENMARE_LIVE/wine-ddraw exists.  Exit 1 of `do` = the game is gone."""
import argparse
import json
import os
import shutil
import socket
import signal
import subprocess
import sys
import time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
S = os.environ.get("OPENMARE_LIVE", os.path.join(os.path.dirname(ROOT), "product-scratch"))
STATE = os.path.join(S, "live.json")
KEY = r"HKCU\Software\Ascaron\Patrizier 3"


def env(d, first=False):
    e = {k: v for k, v in os.environ.items() if k not in ("WAYLAND_DISPLAY", "PULSE_SERVER", "PIPEWIRE_REMOTE", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS")}
    rt = os.path.join(S, "run")
    os.makedirs(rt, mode=0o700, exist_ok=True)
    rec = os.environ.get("LIVE_AUDIO")           # a file: what would be heard, raw samples (watch its size)
    pcm = f'{{ type file slave.pcm "n" file "{rec}" format raw }}' if rec else "{ type null }"
    if first:
        open(os.path.join(S, "asound.conf"), "w").write(f"pcm.!default {pcm}\npcm.n {{ type null }}\nctl.!default {{ type null }}\n")
    e.update(DISPLAY=f":{d}", WINEPREFIX=os.path.join(S, "prefix"), WINEDEBUG=os.environ.get("WINEDEBUG", "-all"), WINEDLLOVERRIDES="mscoree,mshtml,winemenubuilder.exe=" + (";ddraw=b" if os.path.exists(os.path.join(S, "wine-ddraw")) else ";ddraw=n,b") + os.environ.get("LIVE_OVERRIDES", ""),
             ALSA_CONFIG_PATH=os.path.join(S, "asound.conf"), XDG_RUNTIME_DIR=rt, LIBGL_ALWAYS_SOFTWARE="1", GALLIUM_DRIVER="llvmpipe", LP_NUM_THREADS="4")
    return e


def alive(pid):
    try:
        return open(f"/proc/{pid}/stat").read().rsplit(")", 1)[1].split()[0] != "Z"
    except OSError:
        return False


def games(st):
    """the game's processes: ours by their WINEPREFIX"""
    out = []
    for p in filter(str.isdigit, os.listdir("/proc")):
        try:
            if ("WINEPREFIX=" + os.path.join(S, "prefix")).encode() in open(f"/proc/{p}/environ", "rb").read().split(b"\0"):
                c = open(f"/proc/{p}/cmdline", "rb").read().replace(b"\0", b" ").decode("latin1").strip()
                out.append((int(p), c))
        except OSError:
            pass
    return out


def start(a):
    if os.path.exists(STATE):
        stop(None)
    game = os.path.abspath(a.game or os.path.join(S, "game"))
    d, e = a.display, env(a.display, True)
    if os.path.exists(f"/tmp/.X11-unix/X{d}"):          # clicks would go to somebody else's program, and his pictures would show ours
        try:
            with socket.socket(socket.AF_UNIX) as s:
                s.connect(f"/tmp/.X11-unix/X{d}")
            raise SystemExit(f"display :{d} is in use: take another number")
        except OSError:
            pass                                        # left behind by a server that is gone
    x = subprocess.Popen(["python3", os.path.join(ROOT, "tools", "memcap.py"), "-m", "500", "--", "Xvfb", f":{d}", "-screen", "0", a.screen + "x24", "-nolisten", "tcp"],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
    time.sleep(1.5)
    if not os.path.exists(os.path.join(S, "prefix", "system.reg")):
        subprocess.run(["wineboot", "-i"], env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=200)
        subprocess.run(["wine", "reg", "add", r"HKCU\Software\Wine\Drivers", "/v", "Audio", "/d", "alsa", "/f"], env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.run(["wine", "reg", "add", r"HKCU\Software\Wine\X11 Driver", "/v", "EmulateModeset", "/d", "Y", "/f"], env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)    # Xvfb has one mode
        for r in ("640x480", "800x600", "1024x768", "1280x1024"):           # what GOG's installer writes: the modes the game may offer
            for b in ("16", "32"):
                subprocess.run(["wine", "reg", "add", KEY, "/v", f"{r}x{b}", "/d", "OK", "/f"], env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    exe = os.path.join(game, os.path.basename(a.exe))
    if os.path.exists(a.exe) and os.path.abspath(a.exe) != exe:
        shutil.copy(a.exe, exe)
    out = open(os.path.join(S, "wine.log"), "w")
    p = subprocess.Popen(["python3", os.path.join(ROOT, "tools", "memcap.py"), "-m", "2500", "--", "env", *(["-u", "WAYLAND_DISPLAY", "-u", "PULSE_SERVER", "-u", "DBUS_SESSION_BUS_ADDRESS"] + [f"{k}={v}" for k, v in e.items() if os.environ.get(k) != v]),
                          "wine", exe] + a.args, cwd=game, stdout=out, stderr=out, start_new_session=True)
    json.dump({"display": d, "x": x.pid, "pid": p.pid, "game": game, "exe": os.path.basename(exe)}, open(STATE, "w"))
    print(f"display :{d}, pid {p.pid}, {exe}")


def do(a):
    st = json.load(open(STATE))
    e = env(st["display"])
    x = lambda *c: subprocess.run(["xdotool", *map(str, c)], env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    shots = os.path.join(S, "shots")
    os.makedirs(shots, exist_ok=True)
    for c in filter(None, (c.strip() for c in a.what.split(";"))):
        w = c.split(" ", 1)[0]
        v = c.split(" ")[1:]
        if w == "shot":
            f = os.path.join(shots, v[0] + ".png")
            subprocess.run(["import", "-window", "root", *(["-crop", v[1]] if len(v) > 1 else []), f], env=e)
            print(f)
        elif w == "wait":
            time.sleep(float(v[0]))
        elif w == "move":
            x("mousemove", *v)
        elif w in ("click", "rclick", "dclick"):
            b = "3" if w == "rclick" else "1"
            if v:
                x("mousemove", *v[:2])
                time.sleep(0.25)
            for _ in range(2 if w == "dclick" else 1):
                x("mousedown", b)
                time.sleep(0.12)
                x("mouseup", b)
                time.sleep(0.12)
        elif w in ("down", "up"):                # hold the button in between: a drag, a pressed state
            x("mouse" + w, 1)
        elif w == "key":
            x("key", "--delay", 80, *v)
        elif w == "type":
            x("type", "--delay", 80, " ".join(v))
        else:
            raise SystemExit("what is " + c)
    g = [p for p in games(st) if st["exe"] in p[1]]
    print("the game is " + ("running" if g else "GONE"))
    return 0 if g else 1


def log(a):
    st = json.load(open(STATE))
    for f in ("openmare.log", "standalone_audit.txt"):
        p = os.path.join(st["game"], "openmare-standalone", f)
        if os.path.exists(p):
            print(f"== {p}")
            print("\n".join(l[:220] for l in open(p, encoding="latin1").read().splitlines()[-40:]))


def stop(a):
    if not os.path.exists(STATE):
        return
    st = json.load(open(STATE))
    for p, c in games(st):
        try:
            os.kill(p, signal.SIGKILL)
        except OSError:
            pass
    for k in ("pid", "x"):
        try:
            os.killpg(st[k], signal.SIGTERM)
        except OSError:
            pass
    os.remove(STATE)
    print("stopped")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sp = ap.add_subparsers(dest="c", required=True)
    p = sp.add_parser("start"); p.set_defaults(fn=start)
    p.add_argument("--game"); p.add_argument("--display", type=int, default=87); p.add_argument("--screen", default="1280x1024")
    p.add_argument("--exe", default=os.path.join(ROOT, "build", "rhost", "openmare-standalone.exe"))
    p.add_argument("args", nargs="*")
    p = sp.add_parser("do"); p.set_defaults(fn=do); p.add_argument("what")
    sp.add_parser("log").set_defaults(fn=log)
    sp.add_parser("stop").set_defaults(fn=stop)
    a = ap.parse_args()
    raise SystemExit(a.fn(a))
