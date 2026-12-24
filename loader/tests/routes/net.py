#!/usr/bin/env python3
"""net.py [--minutes N] [--keep]: a network game of two copies (../network.py: its folders and displays, $OM_NET_DIR, $OM_NET_DISPLAYS) in which the host and the guest each build a trade route
with the window of mods/routes and let a ship sail it; the host takes his apart and builds it again, puts a proposal over the running one and changes orders with the wheel.  Then the game saves on
both sides, and the two worlds are compared as network.py does; the routes of all players are printed.

The captains are put aboard in the same turn on both sides: a new game has none, and a route needs one."""
import argparse
import os
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
import network as net  # noqa: E402

KIT = open(os.path.join(HERE, "kit.lua")).read()
# at the turn T, before it runs: every human player's first ship gets a captain, the same one on every computer
CAPTAINS = """local at = %d
mod.hook.entry(0x530e80, function()
  if at and WORLD.tick >= at then
    if WORLD.tick > at then LATE = true end
    at = nil
    for m = 0, WORLD.merchant_count - 1 do
      local s = WORLD.merchants[m].ship_head
      if mem.read_u16(mem.addr(WORLD.merchants + m) + 8) == 0 and s < SHIPS.ship_count then
        local i = SHIPS.captain_free
        local c = SHIPS.captains[i]
        SHIPS.captain_free = c.next
        c.next, c.first_name, c.surname, c.birth_tick, c.kind, c.wage, c.f_e, c.owner = 0xffff, 3, 5, WORLD.tick - 30 * 365 * 256, 0, 20, 0, m      -- 30 years old: one without a birthday retires after some days
        for k = 0, 2 do c.skills[k] = 60 end
        SHIPS.ships[s].captain = i
      end
    end
    DONE = WORLD.tick
  end
end)
return WORLD.tick"""


def at(s, what, *a, wait=1.0, wheel=0):
    args = ", ".join(repr(x) if isinstance(x, str) else str(x) for x in (what, *a))
    p = s.lua(f"return place({args})")
    if p == "none":
        s.shot("none", os.path.join(net.DIR, "routes"))
        raise SystemExit(f"side {s.key}: the window has no {what} {a}: " + s.lua("local w = package.loaded['openmare.routes'].window return w.title .. ' ' .. tostring(w:is_open()) .. ' ' .. #w.area.rows .. ' ' .. ring(SHIP):gsub(':%x+', '')"))
    x, y = map(int, p.split())
    if wheel:
        s.do(f"move {s.at(x, y)}; wait .4; " + f"x click {4 if wheel > 0 else 5}; wait .1; " * abs(wheel) + f"wait {wait}")
    else:
        s.click(x, y, wait)


def route(s, towns):
    s.do("key r; wait 2")
    for t in towns:
        at(s, "row", t)
    at(s, "button", 3)
    at(s, "row", "Trade between the towns", wait=4)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--minutes", type=float, default=2)
    ap.add_argument("--keep", action="store_true")
    o = ap.parse_args()
    out = os.path.join(net.DIR, "routes")
    os.makedirs(out, exist_ok=True)
    a, b = net.Side("a"), net.Side("b")
    ok = True
    try:
        for s in (a, b):
            s.start()
        time.sleep(22)
        for s in (a, b):
            shutil.rmtree(s.saves(), ignore_errors=True)
            os.makedirs(s.saves())
        net.start_new(a, b, out)
        for s in (a, b):
            assert s.lua(KIT) == "ready"
        turn = max(int(s.lua("return WORLD.tick")) for s in (a, b)) + 600
        for s in (a, b):
            s.lua(CAPTAINS % turn)
        for _ in range(60):
            done = [s.lua("return tostring(DONE) .. tostring(LATE)") for s in (a, b)]
            if "nilnil" not in done:
                break
            time.sleep(1)
        print("captains aboard at turn", done, "of", turn, flush=True)
        ok &= done[0] == done[1] and "true" not in done[0]
        for s in (a, b):
            s.lua("me = mem.read_u32(0x6dfc14) SHIP = WORLD.merchants[me].ship_head")
        route(a, ("Rostock", "Luebeck", "Stettin", "Gdansk"))
        route(b, ("Luebeck", "Rostock", "Visby"))
        for s in (a, b):
            at(s, "button", 4, wait=4)                   # Start
            s.shot("routes-running", out)
        for good in ("beer", "salt"):
            at(a, "row", good, 4, wheel=6)
            at(b, "row", good, 4, wheel=-3)
        at(a, "head", 6)                                 # its second stop: later, and passed by
        at(a, "item", "later")
        at(a, "button", 3)
        at(a, "row", "Undo", wait=5)                     # all stops go ..
        for _ in range(20):
            if a.lua("return ring(SHIP)") == "":
                break
            time.sleep(1)
        for t in ("Luebeck", "Stettin", "Gdansk"):       # .. and other ones come, in the places of the pool that have become free
            at(a, "row", t)
        at(a, "button", 3)
        at(a, "row", "Trade between the towns", wait=5)
        at(a, "button", 4, wait=4)
        for s in (a, b):
            s.shot("routes-later", out)
            s.do("key r; wait 1")
        time.sleep(60 * o.minutes)
        for s in (a, b):
            net.close_films(s)
            print(f"side {s.key}: its ship has traded", s.lua("return #LOG"), "times; the route runs:", s.lua("return SHIPS.ships[SHIP].flags"))
        rings = [s.lua("local t = {} for m = 0, WORLD.merchant_count - 1 do local s = WORLD.merchants[m].ship_head if s < SHIPS.ship_count then local r = ring(s) if r ~= '' then t[#t + 1] = m .. ' ' .. r end end end return table.concat(t, '|')") for s in (a, b)]
        stops = [sum(1 for x in r.split() if ":" in x) for r in rings]
        print("stops of all players:", stops)
        ok &= stops == [6, 6]
        pa, pb = net.save(a, b, "NET1", out)
        ok &= net.compare(pa, pb)
        ok &= net.logs(a, b, out, print)
        for s in (a, b):
            s.shot("routes-end", out)
        print("== routes:", "SAME" if ok else "NOT THE SAME")
    finally:
        if not o.keep:
            for s in (a, b):
                s.stop()
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
