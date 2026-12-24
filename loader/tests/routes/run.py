#!/usr/bin/env python3
"""run.py CASE ..: the window of mods/routes in the running game, under wine, hidden and muted (ml.py; $OM_LOADER_WORK, $OM_DISPLAY; $OM_EDITION gog or steam).  Each case starts its own game.

  same   a route built with clicks in the original's panel and one built with clicks in our window: the stops equal byte by byte, and the player's last prices too
  sail   a ship sails two rounds of a proposed route: every purchase and sale is one the window shows, within its amount, the money of each stop within the price limits; stops marked `pass by` are passed
  save   a game with a route of ours is saved and loaded without any mod: the same stops, and pictures of the original's panel
  off    the mod switched off: its key does nothing, nothing of it is loaded
  fleet  offices, a big ship, a copied route, a convoy (needs $OM_SAVE, see there)
  look   pictures of all pages at 800x600 and 1920x1080, with 12 stops -> $OM_LOADER_WORK/pictures"""
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
ML = os.path.join(ROOT, "loader", "tools", "ml.py")
WORK = os.environ.get("OM_LOADER_WORK", os.path.join(ROOT, "build", "loader-live"))
PICTURES = os.path.join(WORK, "pictures")
KIT = open(os.path.join(HERE, "kit.lua")).read()
EDITION = os.environ.get("OM_EDITION", "gog")            # or steam
W, H = 1920, 1080
bad = 0


def ml(*a, feed=None):
    r = subprocess.run([sys.executable, ML, *a], input=feed, capture_output=True, text=True, timeout=220)
    if r.returncode:
        raise SystemExit(f"ml.py {a[0]}: {(r.stdout + r.stderr)[-600:]}")
    return "\n".join(x for x in r.stdout.splitlines() if x != "the game is running")


def do(what):
    return ml("do", what)


def lua(code):
    return ml("lua", "-", feed=code).strip()


def check(name, ok, more=""):
    global bad
    bad += not ok
    print("ok   " if ok else "FAIL ", name, more, flush=True)


def menu(*clicks):
    k = min(W / 800, H / 600)
    for x, y, wait in clicks:
        do(f"click {int((W - 800 * k) / 2 + (x + .5) * k)} {int((H - 600 * k) / 2 + (y + .5) * k)}; wait {wait}")


def start(w=1920, h=1080, mods="mods/*", ini="", new=True):
    global W, H
    W, H = w, h
    subprocess.run([sys.executable, ML, "stop"], capture_output=True)
    time.sleep(4)                                        # the display has to be free again
    ml("start", EDITION, "--screen", f"{w}x{h}", "--wm", "--mods", mods, "--ini", "dev.server=on; dev.patience=4000; " + ini)
    time.sleep(13)
    if new:
        menu((330, 288, 4), (688, 561, 18))
        assert lua(KIT) == "ready"
        lua("captain(SHIP)")


def at(what, *a, how="click", wait=.6):
    p = lua("return place(" + ", ".join(repr(x) if isinstance(x, str) else str(x) for x in (what, *a)) + ")")
    if p == "none":
        raise SystemExit(f"the window has no {what} {a}")
    if how == "wheel":
        do(f"move {p}; wait .3")
    else:
        do(f"{how} {p}; wait {wait}")


def wheel(good, col, notches):
    at("row", good, col, how="wheel")
    for _ in range(abs(notches)):
        do(f"x click {4 if notches > 0 else 5}; wait .15")


def shot(name):
    os.makedirs(PICTURES, exist_ok=True)
    do("grab " + name)
    shutil.copy(os.path.join(WORK, "live", "shots", name + ".png"), PICTURES)


def stops(*towns):
    for t in towns:
        at("row", t)


# ---------------------------------------------------------------- the original's panel at 1920 x 1080
GOODS = ["beer", "bricks", "cloth", "fish", "grain", "hemp", "honey", "iron goods", "leather", "meat", "pig iron", "pitch", "pottery", "salt", "skins", "spices", "timber", "whale oil", "wine", "wool"]
TOWNS = ["Aalborg", "Bergen", "Bremen", "Bruges", "Cologne", "Edinburgh", "Gdansk", "Groningen", "Hamburg", "Ladoga", "London", "Luebeck", "Malm\xf6", "Novgorod", "Oslo", "Reval", "Riga", "Ripen", "Rostock", "Scarborough", "Stettin"]


def their_order(good, clicks, amount=0, price=0):
    """clicks on the button of the action; clicks on + of the amount, `None` = Max; clicks on + of the price"""
    y = 360 + 20 * GOODS.index(good)
    do(f"click 746 {y}; wait .4; " * clicks)
    if amount is None:
        do("click 808 800; wait .4")
    else:
        do(f"click 876 {y}; wait .4; " * amount)
    do(f"click 1002 {y}; wait .4; " * price)


def same():
    route = ("Luebeck", "Rostock", "Stettin")
    start()
    do("key Tab; wait 4; click 1890 320; wait 2")
    do("click 1740 472; wait 1.5; click 1520 349; wait 1.5; click 1825 472; wait 1.5; click 985 800; wait 1; click 1740 472; wait 1.5; click 1520 757; wait 1.5")
    # ^ the first opening of the goods window presses its own `Undo`, once in a game: on a stop that is removed again
    for n, t in enumerate(route):
        do(f"click 1740 {472 + 20 * n}; wait 1.5; click 1520 {349 + 17 * TOWNS.index(t)}; wait 1.5")
    do("click 1825 472; wait 2")
    their_order("iron goods", 2, None, 0)                # sell all; Max sets every order of the page, so the one with an amount comes last
    their_order("pitch", 1, None, 0)
    their_order("cloth", 3, None)                        # from the office
    their_order("wool", 4, None)                         # into it
    their_order("beer", 1, 7, 3)                         # buy 7 at most 34 + 3
    do("click 985 800; wait 1; click 1825 492; wait 2")
    # the same five goods at every stop: the original's window writes a limit of 0 for a good that had an order on the page before and has none here
    their_order("beer", 2, None, 5)
    their_order("iron goods", 1, None)
    their_order("cloth", 1, None)
    their_order("wool", 2, None)
    their_order("pitch", 2, 2, 1)
    do("click 985 800; wait 1; click 1825 512; wait 2")
    for g in ("iron goods", "pitch", "cloth", "wool"):
        their_order(g, 2, None)
    their_order("beer", 1, 12, 0)
    do("click 985 800; wait 1; click 1880 492; wait 1; click 1880 512; wait .7; click 1880 512; wait 1")
    shot("same-original")
    theirs, last = lua("return ring(SHIP)"), lua("return limits()")
    start()
    do("key r; wait 1.5")
    stops(*route)
    at("button", 1)
    amount, limit = (lambda n: 3 * n), (lambda n: 3 * n + 1)          # the columns of stop n

    def ours(good, stop, kind, amount_=None, price=0, digits=None):
        at("row", good, amount(stop))
        at("item", kind)
        if amount_:
            do(" ; ".join(f"key {c}" for c in str(amount_)) + "; wait .4")
        if price:
            wheel(good, limit(stop), price)
        if digits:
            at("row", good, limit(stop))
            do(" ; ".join(f"key {c}" for c in str(digits)) + "; wait .4")
    ours("beer", 1, "buy", 7, 3)
    ours("iron goods", 1, "sell", digits=255)            # we propose a margin, the original the usual price
    ours("pitch", 1, "buy")
    ours("cloth", 1, "load")
    ours("wool", 1, "unload")
    ours("beer", 2, "sell", digits=39)
    ours("iron goods", 2, "buy")
    ours("cloth", 2, "buy")
    ours("wool", 2, "sell", digits=880)
    ours("pitch", 2, "sell", 2, digits=56)
    for g, l in (("iron goods", 255), ("pitch", 56), ("cloth", 206), ("wool", 880)):      # pitch: its last price, 56, comes back in both
        ours(g, 3, "sell", digits=l)
    ours("beer", 3, "buy", 12)
    at("head", amount(2))
    at("item", "repair and trade") if lua("return ROUTES.stops[1].town < 40 and mem.read_u8(mem.addr(WORLD.towns + ROUTES.stops[1].town) + 0x76c) % 128 >= 64") == "true" else at("item", "pass by")
    at("head", amount(3))
    at("item", "pass by")
    shot("same-ours")
    mine, mylast = lua("return ring(SHIP)"), lua("return limits()")
    ok = mine == theirs and mine.count(":") == 3
    check("same: three stops of 220 bytes", ok)
    if not ok:
        for a, b in zip(theirs.split(), mine.split()):
            print("   ", [(i // 2, a.split(":")[1][i:i + 2], b.split(":")[1][i:i + 2]) for i in range(0, 440, 2) if a.split(":")[1][i:i + 2] != b.split(":")[1][i:i + 2]])
    # the prices used last: ours has none of the original's steps in between (a price sold at while clicking through the actions)
    diff = [(i // 4, int.from_bytes(bytes.fromhex(last[2 * i:2 * i + 4]), "little"), int.from_bytes(bytes.fromhex(mylast[2 * i:2 * i + 4]), "little")) for i in range(0, 80, 2) if last[2 * i:2 * i + 4] != mylast[2 * i:2 * i + 4]]
    print("     the player's last prices that differ (good, original, ours):", diff or "none")


def sail():
    start()
    lua("WORLD.merchants[me].gold = 200000")
    do("key r; wait 1.5")
    stops("Luebeck", "Rostock", "Gdansk", "Visby")
    at("button", 3)
    at("row", "Trade between the towns", wait=3)
    at("head", 6)
    at("item", "pass by")                                # Rostock
    shot("sail-start")
    orders = lua("""local t = {} for k = 0, 3 do local s = ROUTES.stops[k] for g = 0, 19 do if s.quantity[g] ~= 0 then t[#t + 1] = k .. ' ' .. g .. ' ' .. s.quantity[g] .. ' ' .. s.price_limit[g] end end end return table.concat(t, ';')""")
    want = {(int(a), int(b)): (int(c), int(d)) for a, b, c, d in (x.split() for x in orders.split(";"))}
    barrels = [int(x) for x in lua("local t = {} for g = 0, 19 do t[#t + 1] = mem.read_u8(0x672c14 + g) ~= 0 and 200 or 2000 end return table.concat(t, ' ')").split()]
    at("button", 4, wait=3)
    check("sail: it runs", lua("return SHIPS.ships[SHIP].flags") == "1")
    guess = lua("""local d = {} for _, e in ipairs(package.loaded['openmare.routes'].window.blocks[2].line) do d[#d + 1] = e.text or '' end return table.concat(d, ' ')""")
    do("key r; wait 1; " + "key plus; wait .3; " * 12)
    log = []
    for _ in range(50):
        time.sleep(4)
        log = [x.split() for x in lua("return table.concat(LOG, ';')").split(";") if x]
        if len(log) >= 8 or lua("return SHIPS.ships[SHIP].flags") == "0":
            break
    lua(KIT)
    seen, moved, wrong, dear = [], 0, [], []
    for tick, k, town, a, b, before, after in log:
        a, b, k = [int(x) for x in a.split(",")], [int(x) for x in b.split(",")], int(k)
        seen.append(k)
        least = 0                                        # what the money changes by if every barrel goes at its limit: no purchase may be dearer, no sale cheaper
        for g in range(20):
            d = b[g] - a[g]
            if not d:
                continue
            moved += 1
            q, l = want.get((k, g), (0, 0))
            if l == 0 or (d > 0) != (l < 0) or abs(d) > q + barrels[g]:
                wrong.append((k, g, d, q, l))
            least += (abs(d) * l if l > 0 else -d * -l) / barrels[g] - 1            # -1: rounding
        if int(after) - int(before) < least:
            dear.append((k, int(after) - int(before), round(least)))
    print("     the window said:", guess)
    print("     stops:", seen, "days of the trades:", [round((int(x[0]) - int(log[0][0])) / 256, 1) for x in log], "money:", [int(x[6]) - int(x[5]) for x in log])
    check("sail: two rounds, the stop that is passed by left out", len(seen) >= 6 and 1 not in seen and seen[:6] == [seen[0], seen[1], seen[2]] * 2, "")
    check(f"sail: {moved} purchases and sales, all as shown", moved > 3 and not wrong, str(wrong[:5] or ""))
    check("sail: at every stop the money is at least what the limits promise", not dear, str(dear[:5] or ""))
    do("key r; wait 1.5")
    shot("sail-later")


def off():
    start(ini="mods.routes=off")
    do("key Tab; wait 3; key r; wait 1.5")
    check("off: no window, no word of it", lua("return tostring(package.loaded['openmare.routes']) .. ' ' .. tostring(mod.game.window_open())") == "nil false")
    do("key o; wait 1.5")
    shot("off-overview")
    code = lua("return ('%02x'):format(mem.read_u8(mod.sym.fn 'route_trade_at_stop'))")
    print("     (the overview's own hook and the test's stay:", code + ")")


def saves():
    return next(os.path.join(WORK, EDITION, d) for d in os.listdir(os.path.join(WORK, EDITION)) if d.lower() == "save") + "/Ein"


def load():
    """the newest save"""
    menu((290, 370, 4), (450, 146, 1), (670, 542, 14))


def panel(name):
    """the original's panel with the route of the first ship, and the goods of its first two stops"""
    do("key Tab; wait 4; click 1890 320; wait 2")
    shot(name)
    do("click 1825 472; wait 2")
    shot(name + "-goods")


def save():
    start()
    do("key r; wait 1.5")
    stops("Luebeck", "Rostock", "Stettin")
    at("button", 3)
    at("row", "Trade between the towns", wait=3)
    at("head", 6)
    at("item", "pass by")
    at("row", "cloth", 3)
    at("item", "load")
    shot("save-ours")
    before = lua("return ring(SHIP)")
    do("key r; wait 1")
    f = os.path.join(saves(), "ROUTES.pat")
    for x in (f, f[:-3] + "pst"):
        if os.path.exists(x):
            os.remove(x)
    do(f"click {W - 32} 285; wait 4")
    menu((368, 561, 4))
    do("key End; key " + " ".join(["BackSpace"] * 13) + "; type ROUTES; wait 1")
    menu((670, 542, 8))
    check("save: written", os.path.exists(f))
    start(mods="", new=False)                            # the loader alone, for the questions; no mod
    load()
    assert lua(KIT) == "ready"
    after = lua("return ring(SHIP)")
    check("save: loaded without any mod, the stops are the same byte by byte", before == after and before.count(":") == 3)
    panel("save-original")
    print("     look at save-ours, save-original, save-original-goods in", PICTURES)


def look():
    for w, h in ((800, 600), (1920, 1080)):
        start(w, h)
        do("key r; wait 1.5")
        stops("Luebeck", "Rostock", "Gdansk", "Riga", "Reval", "London", "Novgorod", "Aalborg", "Oslo", "Bergen", "Edinburgh", "Cologne")
        shot(f"look-{w}-stops")
        at("button", 3)
        shot(f"look-{w}-proposals")
        at("row", "Trade between the towns", wait=4)
        do("move 5 5; wait 1")
        shot(f"look-{w}-goods")
        at("row", "iron goods", 3)
        do("move 5 5; wait 1")
        shot(f"look-{w}-order")
        at("head", 3)
        do("move 5 5; wait 1")
        shot(f"look-{w}-stop")
        at("button", 1)
        shot(f"look-{w}-ships")
        do("key r; wait 1; key o; wait 1")
        do(f"click {int(place_of_tab(4, w, h)[0])} {int(place_of_tab(4, w, h)[1])}; wait 1.5")
        shot(f"look-{w}-overview")


def place_of_tab(n, w, h):
    return (w - 284) / 2 + (n - 3) * 134 if w > 800 else 368 + (n - 3) * 134, 121


def fleet():
    """$OM_SAVE: a save (.pat) of a trader from Luebeck with three docked ships there, one of them a cog or a holk"""
    d, src = saves(), os.environ["OM_SAVE"]
    for f in os.listdir(d):
        os.remove(os.path.join(d, f))
    for e in ("pat", "pst"):
        shutil.copy(src[:-3] + e, os.path.join(d, "fleet." + e))
    start(new=False)
    load()
    assert lua(KIT) == "ready"
    names = lua("""
      HOME, BIG, SMALL = town 'Luebeck', nil, {}
      local i = WORLD.merchants[me].ship_head
      while i < SHIPS.ship_count do
        local s = SHIPS.ships[i]
        if s.town == HOME and s.status == 0 and s.convoy >= SHIPS.convoy_count then
          captain(i) if s.type >= 2 then BIG = BIG or i else SMALL[#SMALL + 1] = i end
          s.crew, s.weapon_strength, s.health = math.max(s.crew, 20), 1000, s.max_health
        end
        i = s.next_of_merchant
      end
      SHIP = BIG
      local lead = SHIPS.ships[SMALL[1]]
      for n = 0, 23 do if lead.weapon_slots[n] ~= 7 then lead.weapon_slots[n] = 3 end end      -- the strength is worked out from these
      local find = mod.sym.call(0x5308a0, 'office_t *__thiscall (void *, int32_t merchant, int32_t town, int32_t create)')
      for n, name in ipairs { 'Rostock', 'Gdansk', 'Cologne', 'Visby' } do find(ffi.cast('void *', mod.sym.var 'g_game_world'), me, town(name), 1) end
      for i = 0, WORLD.office_count - 1 do                      -- Rostock makes honey and uses timber, Gdansk has beer lying there; Visby has nothing
        local o = WORLD.offices[i]
        if o.owner == me or o.merchant == me then end
      end
      ROSTOCK, GDANSK = find(ffi.cast('void *', mod.sym.var 'g_game_world'), me, town 'Rostock', 0), find(ffi.cast('void *', mod.sym.var 'g_game_world'), me, town 'Gdansk', 0)
      GDANSK.storage.stock[3] = 200 * 90
      WORLD.merchants[me].gold = 500000
      local n = function(i) return ffi.string(SHIPS.ships[i].name_text) end
      return n(BIG) .. '|' .. n(SMALL[1]) .. '|' .. n(SMALL[2]) .. '|' .. SMALL[1] .. '|' .. SMALL[2]""".replace("""      for i = 0, WORLD.office_count - 1 do                      -- Rostock makes honey and uses timber, Gdansk has beer lying there; Visby has nothing
        local o = WORLD.offices[i]
        if o.owner == me or o.merchant == me then end
      end
""", ""))
    print("    ", names)
    big, one, two, i1, i2 = names.split("|")
    # what the businesses of Rostock do is set again before every question: the game works it out anew each day
    work = "for g = 0, 23 do ROSTOCK.storage.production[g], ROSTOCK.storage.consumption[g] = 0, 0 end ROSTOCK.storage.production[5], ROSTOCK.storage.consumption[11] = 200 * 6, 2000 * 2 return 1"
    orders = """local t, k = {}, SHIPS.ships[SHIP].route_stop local first = k
      repeat local s = ROUTES.stops[k] local o = {} for g = 0, 19 do if s.quantity[g] ~= 0 then o[#o + 1] = g .. ':' .. s.quantity[g] .. ':' .. s.price_limit[g] end end
        t[#t + 1] = mem.read_cstr(mem.read_u32(0x6dda00 + 4 * s.town)) .. '=' .. table.concat(o, ',') k = s.next until k == first
      return table.concat(t, ' ')"""
    do("key r; wait 1.5")
    if lua("return package.loaded['openmare.routes'].window.title").startswith("Stops"):
        at("button", 1)
    at("row", big)
    river = lua("return place('row', 'Cologne') .. ' ' .. place('row', 'Novgorod')")
    check("fleet: a big ship is not offered the towns at rivers", river == "none none", river)
    at("button", 2)
    at("row", "Collect in one office ..")
    shot("fleet-hub")
    lua(work)
    at("row", "Luebeck", wait=3)
    got = lua(orders)
    check("fleet: collect", got.startswith("Luebeck=3:-1000000000:0,5:-1000000000:0 ") and "Rostock=5:1000000000:0" in got and "Gdansk=3:1000000000:0" in got and "Cologne" not in got, got)
    shot("fleet-collect")
    at("button", 3)
    at("row", "Supply from one office ..")
    lua(work)
    at("row", "Luebeck", wait=3)
    got = lua(orders)
    n = re.search(r"Luebeck=11:(\d+):0", got)
    check("fleet: supply", bool(n) and f"Rostock=11:-{n[1]}:0" in got, got)
    before = lua(orders)
    at("button", 1)
    at("row", one)
    at("button", 2)
    at("row", "As another ship ..")
    at("row", big, wait=3)
    lua(f"SHIP = {i1}")
    check("fleet: the route of another ship", lua(orders) == before)
    # a convoy of the two smaller ships: its route is the leader's
    print("     convoy:", lua(f"""local g = ffi.cast('void *', mod.sym.var 'g_ships')
      mod.sym.call('convoy_form', 'char __thiscall (void *, uint32_t, int32_t, int32_t, int32_t)')(g, {i1}, 1, 0, HOME)
      mod.sym.call('convoy_attach_ship', 'char __thiscall (void *, uint32_t, uint32_t)')(g, {i1}, {i2})
      local c = SHIPS.ships[{i1}].convoy
      return c .. ' ' .. SHIPS.ships[{i2}].convoy .. ' leader ' .. SHIPS.convoys[c].leader"""))
    do("key r; wait 1; key r; wait 1.5")
    if not lua("return package.loaded['openmare.routes'].window.title").startswith("Whose"):
        at("button", 1)
    shot("fleet-ships")
    lead = lua(f"local i = SHIPS.convoys[SHIPS.ships[{i1}].convoy].leader SHIP = i return ffi.string(SHIPS.ships[i].name_text) .. ' (2)'")
    at("row", lead)
    at("button", 2)
    if lua("return package.loaded['openmare.routes'].window.title").startswith("Stops"):
        at("button", 1, wait=.5)
    at("button", 3)
    at("row", "Trade between the towns", wait=3)
    at("button", 4, wait=3)
    shot("fleet-convoy")
    do("key r; wait 1; " + "key plus; wait .3; " * 12)
    for _ in range(12):
        time.sleep(3)
        n = int(lua("return #LOG"))
        if n >= 7:
            break
    towns = lua("local t = {} for i, x in ipairs(LOG) do t[i] = x:match('^%S+ %S+ (%S+)') end return table.concat(t, ' ')").split()
    check("fleet: the convoy sails, both ships trade at every stop", n >= 6 and towns[0] == towns[1] and towns[2] == towns[3] != towns[0], str(towns))
    do("key r; wait 1; key r; wait 1.5")
    title = lua("return package.loaded['openmare.routes'].window.title")
    print("     window:", title)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    for c in sys.argv[1:]:
        {"same": same, "sail": sail, "off": off, "save": save, "look": look, "fleet": fleet}[c]()
    raise SystemExit(bad > 0)
