#!/usr/bin/env python3
"""soak.py: hours of the real game with all mods, at one second a day, under wine on a hidden display: does the memory grow, does it end by itself?

  OM_LOADER_WORK=DIR OM_DISPLAY=N python3 loader/tests/soak.py [--hours 2] [--edition gog] [--ini '...'] [--seed 1] [--mods 'mods/*' | ''] [--quick]

Once a minute it does what a player does (clicks into the town, the overview, the sea map, scrolling) and writes a line to DIR/soak.tsv: minutes, what it did, game running, speed, KB of
private memory, pictures.  Exit 1: the game is gone, stands still, or a text was released too often (core/strings.c).  A crash is in the log (`ml.py log`).
--card: on the Windows machine with its graphics card, never shown (tools/wintry.py run --card; one run at a time there): the game plays itself (soak_card.lua), zoomed in and out too."""
import argparse
import os
import random
import re
import subprocess
import sys
import time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ML = os.path.join(ROOT, "loader", "tools", "ml.py")
ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("--hours", type=float, default=2); ap.add_argument("--edition", default="gog"); ap.add_argument("--ini", default=""); ap.add_argument("--seed", type=int, default=1)
ap.add_argument("--mods", default="mods/*"); ap.add_argument("--quick", action="store_true", help="one thing after the other, no waiting between")
ap.add_argument("--card", action="store_true"); ap.add_argument("--sizes", action="store_true", help="with --card: the options again and again (another size of the screen) while the card has no time for the finer pictures ([dev] busy-card)")
a = ap.parse_args()
W = os.environ.get("OM_LOADER_WORK", "/mnt/ephemeral/openmare/loader-work")
R = random.Random(a.seed)


def ml(*c, timeout=120):
    return subprocess.run([sys.executable, ML, *c], capture_output=True, text=True, timeout=timeout).stdout.strip()


def lua(code):
    return ml("lua", code)


STATE = """local ffi = require('ffi')
pcall(ffi.cdef, 'typedef struct { unsigned cb, faults, peak_ws, ws, a, b, c, d, pagefile, peak_pagefile, private; } om_mem; int __stdcall K32GetProcessMemoryInfo(void*, om_mem*, unsigned);')
local k = ffi.load('kernel32')
local m = ffi.new('om_mem[1]')
k.K32GetProcessMemoryInfo(ffi.cast('void *', -1), m, ffi.sizeof('om_mem'))
local s = mod.sym.ptr('g_session')[0]
return table.concat({ tostring(mod.game.running()), s.ms_per_tick, m[0].pagefile / 1024, mod.sym.get('g_frame_count') }, ' ')"""
FAST = """local ffi = require('ffi')
local op = ffi.new('op_t[1]')
mod.sym.call('op_init')(op)
op[0].code = ffi.C.OP_SPEED_SET
ffi.fill(op[0].data, 16, 0xff)
op[0].data.dwords[0] = 3
mod.sym.call('op_submit')(mod.sym.ptr('g_session'), op)
return 'fast'"""

def card():
    tool = [sys.executable, os.path.join(ROOT, "loader", "tools", "wintry.py")] + (["--steam"] if a.edition == "steam" else [])
    win = lambda *c, **k: subprocess.run(tool + list(c), capture_output=True, text=True, **k).stdout.strip()
    print(win("stage", "--mods", a.mods))
    job = subprocess.Popen(tool + ["run", "--card", "--seconds", str(int(a.hours * 3600) + 120), "--ini", "dev.check_strings=on; display.stats=on; autosave.every=5; " + ("dev.busy-card=14; " if a.sizes else "") + a.ini], stdout=subprocess.PIPE, text=True)
    time.sleep(25); win("click", "800", "600", "330", "288"); time.sleep(4); win("click", "800", "600", "688", "561"); time.sleep(20)
    code = open(os.path.join(ROOT, "loader", "tests", "soak_card.lua")).read().replace("3, ...", f"{1.2 if a.sizes else 3}, {a.seed}")
    if a.sizes:
        code = re.sub(r"local PLAY = \{.*?\}", "local PLAY = { 'zoom', 'corner', 'map', 'escape', 'escape' }", code)
    print(win("lua", "-", input=code), flush=True)
    t0, last, bad, was = time.time(), "", "", 0
    with open(os.path.join(W, f"soak-card-{a.edition}.tsv"), "w") as f:
        while not bad and time.time() - t0 < a.hours * 3600 and job.poll() is None:
            time.sleep(60)
            s = win("lua", "return OM_SOAK()")
            print(s, file=f, flush=True)
            m = re.search(r"frame (\d+)", s)
            text = win("log", "--all")
            bad = ("NO ANSWER" if not m else "STANDS STILL" if int(m[1]) == was else "A TEXT WAS RELEASED TOO OFTEN" if "STRINGS:" in text
                   else "THE CARD'S PICTURE DIFFERS" if "pixels differ" in text else "NO ZOOM" if "does not take part" in text else "")
            was, last = int(m[1]) if m else 0, s if m else last
    log = win("log")
    win("stop")
    print(job.communicate()[0].strip())
    print(bad or "the end", "\n" + last + "\n" + "\n".join(log.splitlines()[-12:]))
    raise SystemExit(bool(bad))


if a.card:
    card()
print(ml("start", a.edition, "--screen", "1920x1080", "--wm", "--mods", os.path.join(ROOT, a.mods) if a.mods else "", "--ini", "dev.server=on; dev.check_strings=on; display.stats=on; autosave.every=5; " + a.ini, timeout=300))
ml("do", "wait 13; g 800 600 330 288; wait 4; g 800 600 688 561; wait 18")
t0, last, still = time.time(), None, 0
f = open(os.path.join(W, "soak.tsv"), "w")
while time.time() - t0 < a.hours * 3600:
    x, y = R.randrange(120, 1500), R.randrange(120, 950)
    act = R.choice([f"click {x} {y}; wait 2; key Escape", "key o; wait 3; key Escape", "key o; wait 2; click 880 120; wait 2; key Escape", f"x mousemove {R.choice((0, 1919))} {y}; wait 3; x mousemove 900 500",
                    f"x click 3; wait 1; click {x} {y}; wait 1; x click 3", "x keydown d; wait 2; x keyup d", "x keydown w; wait 2; x keyup w"])
    ml("do", act)
    lua(FAST)
    s = lua(STATE)
    m = re.match(r"(\w+) (\d+) ([\d.]+) (\d+)", s)
    line = f"{(time.time() - t0) / 60:.1f}\t{act}\t{s}"
    print(line, file=f, flush=True)
    if not m:
        print("NO ANSWER after", line)
        print(ml("log")[-3000:])
        sys.exit(1)
    still = still + 1 if m[4] == last else 0
    last = m[4]
    if still > 2:
        print("STANDS STILL", line)
        sys.exit(1)
    if "STRINGS:" in ml("log"):
        print("A TEXT WAS RELEASED TOO OFTEN after", line)
        print(ml("log")[-5000:])
        sys.exit(1)
    if not a.quick:
        time.sleep(R.choice((20, 40, 55)))
print("the end:", line)
print(ml("log")[-1500:])
ml("stop")
