#!/usr/bin/env python3
"""places.py: are the points of host/lua/places.lua where a player would click?  Marks them on a picture of the running game, moves the real mouse to each and compares what the game finds there.

  OM_LOADER_WORK=DIR OM_DISPLAY=N nix develop --command python3 loader/tests/places.py [town|sea|battle] [--zoom 50] [--town 9] [--click] [--name NAME]

Needs a game started by ml.py (with the same two variables, and without mods/gamepad: a pad that another program makes moves the pointer here too) with --ini 'dev.server=on; dev.patience=15000; display.pictures=original; ..' (the last two for zoom under wine) that shows the town, the sea map or a battle.  NAME.png in WORK/live/shots: green a public building, blue the player's, white others',
yellow a person, red an enemy; the square is what `r` promises.
Without --click: hover only.  town: the number of the tooltip the game has for its mouse; sea: the town it lights up.  With --click also a left click on each: town: town_view_command, or the creature that was
clicked; ships: what is selected afterwards (at sea press Pause first: under wine a zoomed ship has sailed on before the click comes).  Windows it opens are closed by a right click.  Exit 1: a miss."""
import argparse
import os
import re
import socket
import subprocess
import sys
import time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "loader", "tools"))
import ml  # noqa: E402

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("where", nargs="?", default="town", choices=["town", "sea", "battle"]); ap.add_argument("--zoom", type=int); ap.add_argument("--town", type=int); ap.add_argument("--at", help="X,Y: scroll there, in pixels of the map")
ap.add_argument("--click", action="store_true"); ap.add_argument("--name", default="places"); ap.add_argument("--people", action="store_true", help="people too"); ap.add_argument("--most", type=int, default=400)
a = ap.parse_args()
st = ml.live.json.load(open(ml.live.STATE))
ENV = ml.live.env(st["display"])
PORT = int(re.search(r"dev server on 127\.0\.0\.1:(\d+)", ml.log_text())[1])


def lua(code):
    with socket.create_connection(("127.0.0.1", PORT), 30) as s:
        s.sendall(b"lua " + code.encode().hex().encode() + b"\n")
        r = s.makefile("rb").readline().decode("latin1").rstrip("\n")
    ok, _, text = r.partition(" ")
    text = re.sub(r"\\(.)", lambda m: "\n" if m[1] == "n" else m[1], text)
    if ok != "ok":
        raise SystemExit(text)
    return text


SETUP = r"""
local ffi, mem = require 'ffi', mod.mem
pcall(ffi.cdef, 'int OpenMareZoom(int percent); int __stdcall QueryPerformanceCounter(int64_t *t); int __stdcall QueryPerformanceFrequency(int64_t *t);')
local ok, dll = pcall(ffi.load, 'openmare\\openmare.dll')
if not ok or not pcall(function() return dll.OpenMareZoom end) then dll = ffi.load('winmm') end
OM_ZOOM = function(z) return dll.OpenMareZoom(z) end
if not OM_HOOKED then
  OM_HOOKED = true
  mod.hook.entry(0x594dd0, function(c)                        -- town_view_command(view, point, cell, layer, event)
    if mem.read_i32(c.esp + 16) ~= -2 then return end
    local v, cell, layer = c.ecx, mem.read_u32(c.esp + 8), mem.read_i32(c.esp + 12)
    local at = mem.read_u32(v + 4 * (12482 + layer)) + 4 * (mem.read_i32(cell) + mem.read_i32(cell + 4) * mem.read_i32(v + 49940))
    local tile = ffi.cast('sprite_t *', mem.read_u32(mem.read_u32(v + 152) + 4 * mem.read_u16(at)))
    OM_HIT = tonumber(tile.vtbl.get_type(tile))
  end)
  mod.hook.entry(0x5956b0, function(c)                        -- the same for a creature: (view, id, 2, event)
    if mem.read_i32(c.esp + 12) ~= -2 then return end
    local o = ffi.cast('creature_t *', mem.read_u32(mem.read_u32(c.ecx + 1020) + 4 * mem.read_u16(c.esp + 4)))
    local kind = bit.band(o.vtbl.get_type(o), 0xff)
    OM_HIT = kind == 13 and 'ship ' .. mem.read_u16(mem.addr(ffi.cast('void *', o)) + 52) or 'person'
  end)
end
"""
lua(SETUP)
if a.town is not None:                                  # as a click on the sea map does it
    lua(f"local v = mod.mem.read_u32(0x6e51ac); mod.sym.call(0x58a4f0, 'char __thiscall (uint32_t, int, int, int, int, float)')(v, {a.town}, 0, 1, 1, 1)")
    time.sleep(3)
if a.zoom:
    lua(f"return OM_ZOOM({a.zoom})")
    was = None                                          # the glide
    while was != (was := lua("return OM_ZOOM(0)")) or lua("return mod.frame()") == "0":
        time.sleep(3)
if a.at:
    lua(f"mod.game.{'sea' if a.where == 'sea' else 'town'}_place({a.at})")
    time.sleep(1)
zoom = lua("return OM_ZOOM(0)")
gw, gh = map(int, lua("return mod.mem.read_i32(0x6dcce0)..' '..mod.mem.read_i32(0x6dcce4)").split())
sw, sh = map(int, st["screen"].split("x"))
k = min(sw / gw, sh / gh)


def real(x, y):
    return int((sw - gw * k) / 2 + (x + 0.5) * k), int((sh - gh * k) / 2 + (y + 0.5) * k)


def x11(*c):
    subprocess.run(["xdotool", *map(str, c)], env=ENV, check=True)


MOUSE = "local s = mod.mem.read_u32(mod.sym.va('g_ui_game_screen')) return mod.mem.read_i32(s + 160)..' '..mod.mem.read_i32(s + 164)"


def move(x, y):                                         # .. and until the game has heard of it: with zoom under wine it draws only some pictures a second
    x11("mousemove", *real(x, y))
    for _ in range(200):
        mx, my = map(int, lua(MOUSE).split())
        if abs(mx - x) <= 1 and abs(my - y) <= 1:
            break
        time.sleep(0.03)
    else:
        raise SystemExit(f"the pointer did not come to {x},{y}: the game has it at {mx},{my}")
    time.sleep(0.05)


def points():
    """x, y, r, kind, own, what, id, name"""
    t = lua(f"""local o, raw = {{}}, {{}}
      mod.game.places.{a.where}(function(x, y, r, kind, name, own) o[#o+1] = table.concat({{x, y, r, kind, tostring(own), tostring(name)}}, '|') end, {str(a.people).lower()})
      return table.concat(o, '\\n')""")
    return [(int(p[0]), int(p[1]), int(p[2]), p[3], p[4] == "true", None if p[5] == "nil" else p[5]) for p in (line.split("|", 5) for line in t.splitlines())]


HOVER = {"town": """local ffi = require 'ffi'
  local id = mod.sym.call(0x593cd0, 'int __thiscall (uint32_t)')(mod.mem.read_u32(0x6e51ac))
  local b = ffi.new('char[200]') local n = ffi.load('user32').LoadStringA(ffi.C.GetModuleHandleA(nil), id, b, 200) return n > 0 and ffi.string(b, n) or '-'""",
         "sea": """local t = mod.mem.read_u16(mod.mem.read_u32(0x6cbdd8) + 11012) return t < 40 and mod.mem.read_cstr(mod.mem.read_u32(0x6dda00 + 4 * t)) or t == 39 and 'hideout' or '-'""", "battle": "return '-'"}[a.where]
SELECTED = """local ffi = require 'ffi' local p = ffi.new('uint16_t *[1]') local s = mod.sym.ptr('g_ships')
  local n = mod.sym.call(0x4885a0, 'int __thiscall (uint32_t, uint16_t **, void *, int)')(mod.mem.read_u32(0x6ce6d0), p, nil, 0) local o = {}
  for i = 0, n - 1 do o[#o + 1] = ffi.string(s.ships[p[0][i]].name_text) end return table.concat(o, ',')"""

x11("mousemove", sw - 3, sh // 2)
time.sleep(0.4)
P = points()
ms = float(lua(f"""local ffi = require 'ffi' local t = ffi.new('int64_t[3]') ffi.C.QueryPerformanceFrequency(t + 2) ffi.C.QueryPerformanceCounter(t)
  for i = 1, 200 do mod.game.places.{a.where}(function() end, {str(a.people).lower()}) end ffi.C.QueryPerformanceCounter(t + 1) return tonumber(t[1] - t[0]) * 1000 / tonumber(t[2]) / 200"""))
shot = os.path.join(ml.live.S, "shots", a.name + ".png")
ml.do(argparse.Namespace(what="grab " + a.name))
from PIL import Image, ImageDraw  # noqa: E402
im = Image.open(shot).convert("RGB")
d = ImageDraw.Draw(im)
COLOUR = {"building": "lime", "own": "deepskyblue", "house": "white", "person": "yellow", "enemy": "red", "ship": "deepskyblue", "convoy": "deepskyblue", "town": "lime", "port": "cyan"}
for x, y, r, kind, own, name in P:
    (cx, cy), c, q = real(x, y), COLOUR.get(kind, "orange"), r * k
    d.rectangle((cx - q, cy - q, cx + q, cy + q), outline=c)
    d.ellipse((cx - 2, cy - 2, cx + 2, cy + 2), fill=c)
    if kind != "person":
        s = f"{name or kind}"
        w = d.textlength(s)
        d.rectangle((cx + 4, cy - 6, cx + 6 + w, cy + 6), fill="black")
        d.text((cx + 5, cy - 6), s, fill=c)
im.save(shot)

hover = click = 0
wrong = []
for x, y, r, kind, own, name in P[:a.most]:
    move(x, y)
    checks = kind in ("building", "own", "house") if a.where == "town" else kind in ("town", "hideout")
    if checks:
        got = lua(HOVER)
        want = "hideout" if kind == "hideout" else name
        hover += 1
        if got != want:
            wrong.append(f"hover {x},{y} {kind} {name}: the game has {got}")
    if not a.click or (a.where == "sea" and kind not in ("ship", "port", "convoy", "foreign", "enemy")):
        continue
    now = [p for p in points() if p[3] == kind and p[5] == name and abs(p[0] - x) + abs(p[1] - y) < 60]        # ships and people have moved on
    if not now:
        continue
    x, y = min(now, key=lambda p: abs(p[0] - x) + abs(p[1] - y))[:2]
    lua("OM_HIT = nil")
    move(x, y)
    frame = int(lua("return mod.frame()"))
    x11("click", 1)
    time.sleep(0.2)
    while int(lua("return mod.frame()")) < frame + 5:
        time.sleep(0.05)
    if kind == "port":                                  # one ship: chosen; several: a list to choose from
        got = lua("""local ffi = require 'ffi' if mod.game.window_open() then return 'list' end local p = ffi.new('uint16_t *[1]') local s = mod.sym.ptr('g_ships')
          local n = mod.sym.call(0x4885a0, 'int __thiscall (uint32_t, uint16_t **, void *, int)')(mod.mem.read_u32(0x6ce6d0), p, nil, 0)
          return n > 0 and mod.mem.read_cstr(mod.mem.read_u32(0x6dda00 + 4 * s.ships[p[0][0]].town)) or '-'""")
        good = got in ("list", name)
    elif a.where == "sea" or kind in ("ship", "foreign", "enemy"):
        got, want = lua(SELECTED), name
        good = want in got.split(",")
    else:
        got = lua("""local ffi = require 'ffi' if type(OM_HIT) ~= 'number' then return tostring(OM_HIT) end
          local b = ffi.new('char[200]') local n = ffi.load('user32').LoadStringA(ffi.C.GetModuleHandleA(nil), 30000 + OM_HIT, b, 200) return ffi.string(b, n)""")
        want = "person" if kind == "person" else name
        good = got == want
    click += 1
    if not good:
        wrong.append(f"click {x},{y} {kind} {name}: the game has {got}")
    for _ in range(4):                                  # close what has opened
        if lua("return tostring(mod.game.window_open())") == "false":
            break
        x11("click", 3)
        time.sleep(0.5)
print("\n".join(wrong + [f"{a.where} at {zoom} %: {len(P)} points ({', '.join(f'{n} {k}' for k, n in sorted({k: sum(p[3] == k for p in P) for k in {p[3] for p in P}}.items()))}); hover {hover}, click {click}, wrong {len(wrong)}; {ms:.3f} ms a call; {shot}"]))
raise SystemExit(bool(wrong))
