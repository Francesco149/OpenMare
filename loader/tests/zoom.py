#!/usr/bin/env python3
"""zoom.py: windows open while the zoom begins, glides and ends, in the town and on the sea map (zoom_windows.lua), with every picture of the graphics card compared with the CPU's: none may differ.

  OM_LOADER_WORK=DIR OM_DISPLAY=N python3 loader/tests/zoom.py [--edition gog] [--turns 12]       under wine, about 15 minutes
  .. --card       on the Windows machine with its graphics card, never shown (tools/wintry.py run --card), about 1 minute

Exit 1: a difference (the step stands before it), a step that has not done what it should, or nothing compared."""
import argparse
import os
import re
import subprocess
import sys
import time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("--edition", default="gog", choices=["gog", "steam"]); ap.add_argument("--turns", type=int, default=8); ap.add_argument("--card", action="store_true")
a = ap.parse_args()
TOOL = [sys.executable, os.path.join(ROOT, "loader", "tools", "wintry.py" if a.card else "ml.py")] + (["--steam"] if a.card and a.edition == "steam" else [])
INI = "display.renderer=check; display.stats=on; "


def tool(*c, **k):
    return subprocess.run(TOOL + list(c), capture_output=True, text=True, **k).stdout.strip()


job = None
if a.card:
    if subprocess.run(TOOL + ["stage"]).returncode:
        raise SystemExit("the folder on the Windows machine is not to be had")
    job = subprocess.Popen(TOOL + ["run", "--card", "--seconds", "170", "--ini", INI], stdout=subprocess.PIPE, text=True)
    time.sleep(25); tool("click", "800", "600", "330", "288"); time.sleep(4); tool("click", "800", "600", "688", "561"); time.sleep(20)
else:
    tool("start", a.edition, "--screen", "1024x768", "--wm", "--mods", os.path.join(ROOT, "mods", "*"), "--ini", INI + "dev.server=on; dev.patience=15000")
    tool("do", "wait 13; g 800 600 330 288; wait 4; g 800 600 688 561; wait 18")
print(tool("lua", "-", input=open(os.path.join(ROOT, "loader", "tests", "zoom_windows.lua")).read().replace("= ...", f"= {a.turns * (4 if a.card else 1)}", 1)), flush=True)
t0, s = time.time(), ""
while time.time() - t0 < (100 if a.card else 2400) and "END" not in s:
    time.sleep(5)
    s = tool("lua", "return OM_ZOOM_TEST()")
time.sleep(11)                                          # one more line of the statistics
if a.card:
    log = tool("log", "--all")
else:
    log = open(os.path.join(os.environ.get("OM_LOADER_WORK", "/mnt/ephemeral/openmare/loader-work"), a.edition, "openmare", "openmare.log"), encoding="latin1").read()
tool("stop")
if job:
    print(job.communicate()[0].strip())
step, wrong = "", []
for l in log.splitlines():
    if "zoom test: " in l:
        step = l.split("zoom test: ")[1]
        if step.startswith("NOT DONE"):
            wrong.append(step)
    elif "pixels differ" in l or "did not keep up" in l or "does not take part" in l:
        wrong.append(f"{step}: {l.strip()}")
n = sum(int(x) for x in re.findall(r"compared so far (\d+)", log)[-1:])
print("\n".join(wrong + [f"{s}; {n} pictures compared, {len(wrong)} complaints"]))
raise SystemExit(bool(wrong) or "END" not in s or n < 100)
