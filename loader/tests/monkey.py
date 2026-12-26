#!/usr/bin/env python3
"""monkey.py [--minutes 15] [--seed 1]: the Deck's buttons pressed at random in a running game under wine (SteamDeck=1): does a mod stumble, does the game end?
Steps, A, B, the trade window, both maps, the overview, amounts, a few movements of the pointer.  Never Menu (options, quitting).  Exit 1: an error in the log, or the game is gone / stands still."""
import argparse, os, random, re, subprocess, sys, time
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ML = [sys.executable, os.path.join(ROOT, "loader", "tools", "ml.py")]
ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("--minutes", type=float, default=15); ap.add_argument("--seed", type=int, default=1); ap.add_argument("--ini", default="")
a = ap.parse_args()
os.environ["SteamDeck"] = "1"
R = random.Random(a.seed)
ml = lambda *c: subprocess.run([*ML, *c], capture_output=True, text=True, timeout=200).stdout.strip()
print(ml("start", "steam", "--manifest", "--screen", "1280x800", "--mods", os.path.join(ROOT, "mods/*"), "--ini", "dev.server=on; dev.mute=on; gamepad.help=off; " + a.ini).splitlines()[-1])
ml("do", "wait 13; g 800 600 330 288; wait 4; g 800 600 688 561; wait 20")
KEYS = ["Up", "Down", "Left", "Right"] * 6 + ["space"] * 7 + ["e"] * 5 + ["r", "f", "Tab", "1", "2", "3", "w", "a", "s", "d"]
t0, n, last, still, seen = time.time(), 0, None, 0, {}
bad = ""
while time.time() - t0 < a.minutes * 60 and not bad:
    act = []
    for _ in range(14):
        k = R.choice(KEYS)
        act.append(R.choice([f"x key {k}"] * 9 + [f"x keydown e; x key {R.choice(KEYS[:4])}; x keyup e", f"x keydown {k}; wait 0.6; x keyup {k}", f"x mousemove_relative -- {R.randrange(-200, 200)} {R.randrange(-150, 150)}", "x click 4", "x click 5"]))
        n += 1
    ml("do", "; wait 0.12; ".join(act))
    s = ml("lua", "return tostring(mod.sym.get('g_frame_count'))..' '..tostring(mod.game.running())..' '..#mod.ui.targets(true)")
    log = ml("log")
    m = re.match(r"(\d+) (\w+) (\d+)", s)
    e = re.search(r"^.*(error|\.lua:\d|switched off|CRASH|crash).*$", log, re.M)
    if e: bad = e[0]
    elif not m: bad = "the game does not answer: " + s
    else:
        still = still + 1 if m[1] == last else 0
        last = m[1]
        if still > 2: bad = "the game stands still"
        seen[m[2]] = seen.get(m[2], 0) + 1
        if m[2] == "false" and seen["false"] % 6 == 0: ml("do", "x key e; wait 1; x key e; wait 1; g 800 600 330 288; wait 4; g 800 600 688 561; wait 15")      # it has left the game: a new one
print(f"{n} buttons in {(time.time() - t0) / 60:.0f} minutes, screens (in the game: true) {seen}:", bad or "no error")
if bad: print(log[-2500:])
ml("do", "grab monkey"); ml("stop")
sys.exit(bool(bad))
