#!/usr/bin/env python3
"""targets.py: draws on a picture of the running game what host/lua/rows.lua (and the buttons) say can be clicked: every rectangle must sit on its row, dot, slider or word.

  OM_LOADER_WORK=DIR OM_DISPLAY=N python3 loader/tests/targets.py look NAME          the picture DIR/live/shots/NAME.png, and the list
  ..                                                         click INDEX [NAME]      a click in the middle of a target of the last list (r0, r1 .. = those that are no buttons); with NAME a new look after it

The game runs already: tools/ml.py start .. --ini 'dev.server=on'.  Needs Pillow (nix develop has it).  The first line: size of the game's picture, milliseconds for all rows of one turn.
Green = a row, blue = a button, orange = a slider (line: where the knob goes, cross: where it is), magenta = the rest, red = something lies on top of it."""
import json
import os
import subprocess
import sys
import time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
WORK = os.path.join(os.environ.get("OM_LOADER_WORK", "/mnt/ephemeral/openmare/loader-work"), "live")
ML = [sys.executable, os.path.join(ROOT, "loader", "tools", "ml.py")]
LAST = os.path.join(WORK, "targets.json")


def ml(*a, **k):
    r = subprocess.run(ML + list(a), capture_output=True, text=True, **k)
    if r.returncode:
        raise SystemExit(r.stdout + r.stderr)
    return r.stdout.strip()


def targets():
    rows = open(os.path.join(ROOT, "loader", "host", "lua", "rows.lua")).read()
    code = f"local ROWS = [==[\n{rows}]==]\n" + open(os.path.join(ROOT, "loader", "tests", "targets.lua")).read()
    head, *lines = ml("lua", "-", input=code).splitlines()
    head = head.split()
    out = []
    for l in lines:
        kind, *n = l.split()
        out.append(dict(kind=kind, box=[int(float(v)) for v in n[:4]], child=int(n[4]), cls=n[5], more=[int(float(v)) for v in n[6:]]))
    return (int(head[0]), int(head[1])), head[2] if len(head) > 2 else "-", out


def look(name):
    from PIL import Image, ImageDraw
    (gw, gh), ms, t = targets()
    os.makedirs(os.path.join(WORK, "shots"), exist_ok=True)
    f = ml("do", "grab " + name).splitlines()[-1]
    im = Image.open(f).convert("RGB")
    k = min(im.width / gw, im.height / gh)
    ox, oy = (im.width - gw * k) / 2, (im.height - gh * k) / 2
    d = ImageDraw.Draw(im)
    X, Y = lambda x: ox + x * k, lambda y: oy + y * k
    for i, e in enumerate(t):
        x0, y0, x1, y1 = e["box"]
        c = "red" if e["kind"].startswith("covered") else {"row": "lime", "button": "deepskyblue", "slider": "orange"}.get(e["kind"], "magenta")
        d.rectangle([X(x0), Y(y0), X(x1) - 1, Y(y1) - 1], outline=c)
        d.text((X(x0) + 2, Y(y0)), str(i), fill=c)
        if e["more"]:
            kx, ky, lo, hi, v = e["more"]
            d.line([X(kx), Y(lo), X(kx), Y(hi)] if v else [X(lo), Y(ky), X(hi), Y(ky)], fill=c)
            d.line([X(kx) - 8, Y(ky), X(kx) + 8, Y(ky)], fill="red"); d.line([X(kx), Y(ky) - 8, X(kx), Y(ky) + 8], fill="red")
    im.save(f)
    json.dump(dict(size=[gw, gh], t=t), open(LAST, "w"))
    print(f, f"{gw}x{gh}", ms, "ms")
    for i, e in enumerate(t):
        if e["kind"] != "button":
            print(i, e["kind"], *e["box"], e["cls"], *e["more"])
    print(sum(e["kind"] == "button" for e in t), "buttons")


def click(i):
    s = json.load(open(LAST))
    i = [k for k, e in enumerate(s["t"]) if e["kind"] != "button"][int(i[1:])] if i[0] == "r" else int(i)
    x0, y0, x1, y1 = s["t"][i]["box"]
    print(ml("do", "g %d %d %d %d" % (*s["size"], (x0 + x1) // 2, (y0 + y1) // 2)))


if __name__ == "__main__":
    if len(sys.argv) < 3 or sys.argv[1] not in ("look", "click"):
        raise SystemExit(__doc__)
    if sys.argv[1] == "look":
        look(sys.argv[2])
    else:
        click(sys.argv[2])
        if len(sys.argv) > 3:
            time.sleep(1)
            look(sys.argv[3])
