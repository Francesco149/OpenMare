#!/usr/bin/env python3
"""run.py [--crash] [NAME ..]: the fixes of mods/fixes in the running game, each without and with it (cases.lua).  First, with a game of its own:
  ml.py start gog --mods 'mods/fixes' --ini 'dev.server=on'; ml.py do 'click 501 483; wait 4; click 1104 931; wait 14'
  (with --screen 1920x1080: 'click 780 505; wait 5; click 1478 1012')
--crash NAME: runs a case marked ! without its fix; the game must die or hang (then: ml.py stop, start)."""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ML = os.path.join(HERE, "..", "..", "tools", "ml.py")


def lua(code, timeout=30):
    try:
        r = subprocess.run([sys.executable, ML, "lua", "-"], input=code, capture_output=True, text=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        return "no answer"
    return (r.stdout + r.stderr).strip().splitlines()[-1] if (r.stdout + r.stderr).strip() else "no answer"


args = sys.argv[1:]
crash = "--crash" in args
names = [a for a in args if a != "--crash"]
if (k := lua(open(os.path.join(HERE, "kit.lua")).read())) != "ready":
    sys.exit("kit.lua: " + k)
bad = 0
for name, want, code in re.findall(r"^--- (\S+) \| (.*)\n((?:(?!---).*\n)*)", open(os.path.join(HERE, "cases.lua")).read(), re.M):
    if names and name.lstrip("!") not in names or crash and name[0] != "!":
        continue
    if crash:
        code, want = code.replace(", true)", ")"), "the game is gone"
        lua(code, 12)
        got = "the game is gone" if lua("return 1", 8) != "1" else "still there"
    else:
        got = lua(code)
    print("ok   " if got == want else "FAIL ", name.lstrip("!"), "|", got, "" if got == want else f"  (expected {want})")
    bad += got != want
    if crash:
        break
sys.exit(bad > 0)
