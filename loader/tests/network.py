#!/usr/bin/env python3
"""network.py: a network game of two copies on this machine, one host and one guest, under wine, hidden and muted; both play, the game saves, the two saves are compared.

  network.py CASE [--keep] [--minutes N]      control | join | mixed | nofix | editions | zoom; --keep leaves the two games running
  network.py load CASE                        both load the save CASE has made, then save and compare again
  network.py compare A.pat B.pat              only the comparison (the .pst beside them too)

The games are ml.py's (the loader has to be built: `ml.py build`); their folders are $OM_NET_DIR/a and /b (default build/network: copies of the game, delete them
when done), displays $OM_NET_DISPLAYS (93,94).  Saves and pictures of a case land in $OM_NET_DIR/CASE/.  The guest joins by the address 127.0.0.1: nothing is searched for and nothing
leaves the machine (retail's host does listen on all interfaces while a game is on).  What the cases are and what came out: docs/findings/network-with-loader.md.

SAME means: the two saves of one moment differ only where two games without the loader differ too (as_originals below), and the statistics files are equal."""
import argparse
import collections
import os
import re
import shutil
import struct
import subprocess
import sys
import time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ML = os.path.join(ROOT, "loader", "tools", "ml.py")
DIR = os.environ.get("OM_NET_DIR", os.path.join(ROOT, "build", "network"))
DISPLAYS = dict(zip("ab", os.environ.get("OM_NET_DISPLAYS", "93,94").split(",")))


# ---------------------------------------------------------------- the two saves
def unpack(b):
    """the game's LZSS (docs/findings/save-game-format.md)"""
    n = struct.unpack_from("<i", b)[0]
    if n <= 0:
        return b[4:4 - n]
    out, data, acc, have, i = bytearray(), b[4:], 0, 0, 0

    def get(k):
        nonlocal acc, have, i
        while have < k:
            acc |= int.from_bytes(data[i:i + 4], "little") << have
            have += 32
            i += 4
        v = acc & ((1 << k) - 1)
        acc >>= k
        have -= k
        return v
    while len(out) < n:
        if not get(1):
            out.append(get(8))
            continue
        t = get(3)
        dist = (2 << t) - 2 + get(t + 1) + 1
        length, e = 2, 2
        while True:
            v = get(e)
            length += v
            if v != (1 << e) - 1:
                break
            e += 1
        for _ in range(length):
            out.append(out[-dist])
    return bytes(out)


BLOCKS = ["settings record", "world", "ships", "letters", "routes", "scheduler", "battles", "names", "end"]


def marks(u):
    return [i for i in range(len(u) - 3) if u[i:i + 4] == b"\xfe\xaf\0\0"]


BLOB_LETTERS = (0x29, 0x47, 0x63, 0x83)               # their text is a block of its own


def records(u):
    """-> (start, end, what, number) for every piece of the ships, letters and scheduler blocks"""
    m = marks(u)
    p = m[1] + 4
    head = struct.unpack_from("<17H", u, p)
    persons, ships, convoys = head[9], head[10], head[11]
    p += 34
    out = [(p, p + 16 * persons, "captains", 0)]
    p += 16 * persons
    for i in range(ships):
        if struct.unpack_from("<H", u, p)[0] >= 0x17:
            n = 5
            out.append((p, p + n, "free ship", i))
        else:
            n = 86
            if struct.unpack_from("<I", u, p + 38)[0] and u[p + 56]:          # the route belongs to the ship
                n += 2 + 4 * struct.unpack_from("<H", u, p + n)[0]
            n += 286
            out.append((p, p + n, "ship", i))
        p += n
    for i in range(convoys):
        out.append((p, p + 58, "convoy", i))
        p += 58
    out.append((p, p + 192, "storms", 0))
    out.append((p + 192, m[2], "pirate fleets", 0))
    p = m[2] + 4
    count = struct.unpack_from("<H", u, p + 4)[0]
    p += 12
    for i in range(count):
        code = u[p + 4]
        n = 16
        if code in BLOB_LETTERS:
            n += struct.unpack_from("<I", u, p + 12)[0]
        elif 0x3c <= code <= 0x40 or code == 0x71:
            n = 24 + struct.unpack_from("<I", u, p + 8)[0]
        out.append((p, p + n, "letter", i))
        p += n
    out.append((p, m[3], "after the letters", 0))
    p = m[4] + 4
    count = struct.unpack_from("<H", u, p + 4)[0]
    p += 6
    for i in range(count):
        out.append((p + 24 * i, p + 24 * i + 24, "event", i))
    out.append((p + 24 * count, m[5], "event extras", 0))
    return out


def free_convoy(a, b):
    """a free slot of the convoy pool (status 0xffff) that links to the same next one: what else is in it is leftover memory"""
    return a[18:20] == b[18:20] == b"\xff\xff" and a[8:10] == b[8:10]


def as_originals(what, rec_a, rec_b, off):
    """the name of the difference if two games without the loader show it too, else None.  Offsets are those in the record as saved."""
    if what == "ship":
        if 38 <= off < 42:
            return "ship: address of its route in memory (+0x24)"
        if 62 <= off < 64:
            return "ship: changes for this computer's view (+0x3c)"
        if 82 <= off < 86:                              # read in the code, 0x50dc50: only the ships of the player at this computer get them; not met between two originals
            return "ship: the two ships its own player sees from it (+0x50, +0x52)"
    if what == "convoy":
        if free_convoy(rec_a, rec_b):
            return "free convoy slot: leftover memory"
        if 24 <= off < 28:
            return "convoy: changes for this computer's view (+0x18)"
    if what == "letter" and rec_a[4] == rec_b[4] and rec_a[4] in BLOB_LETTERS and 8 <= off < 12:
        return "letter with a text of its own: the address of the text in memory"
    if what == "storms" and off % 12 >= 10:
        return "storm: countdown of its symbol, set by the computer that draws it (+0xa)"
    if what == "event":
        kind = struct.unpack_from("<H", rec_a, 6)[0]
        if kind == struct.unpack_from("<H", rec_b, 6)[0]:
            if kind == 27 and off < 16:
                return "mission event: two addresses in memory"
            if kind == 3 and off >= 12 or kind == 4 and off >= 10:
                return "event: unused bytes of its record"
            if kind == 25 and off >= 8:
                return "event 25 (loan offers): its cursor and unused bytes"
    return None


def free_stops(u, start):
    """the bytes of the trade route pool that belong to no route: a stop's town, marks and orders are only written when it is taken (0x4d4c90); its link, town and marks have to be equal all the same"""
    head, count = struct.unpack_from("<HH", u, start)
    out, k = set(), head
    while k < count and k not in out:
        out.add(k)
        k = struct.unpack_from("<H", u, start + 4 + 220 * k)[0]
    return {start + 4 + 220 * k + o for k in out for o in range(4, 220)}


def free_obstacles(u, start):
    """the same in the first running battle: two tables of 64 obstacles, 4 words each; the first word is -1 in a free one and the rest is never read then (0x604600).  A second battle is not looked into: its
    differences are reported"""
    if not u[start] or u[start + 1]:                    # none, or one in a town, which begins otherwise
        return set()
    p = start + 2
    sides, ships = u[p], sum(struct.unpack_from("<2H", u, p + 1))
    p += 39 + 4 * sides + 4 * min(sides, 2)
    p += 2 + 4 * struct.unpack_from("<H", u, p)[0] + 4 * ships
    return {p + 8 * k + o for k in range(128) if u[p + 8 * k:p + 8 * k + 2] == b"\xff\xff" for o in range(2, 8)}


def compare(pa, pb, say=print):
    """True: nothing but what two originals differ in too, or what the code shows to be no part of the common world"""
    a, b = (unpack(open(p, "rb").read()) for p in (pa, pb))
    same = True
    sa, sb = (os.path.splitext(p)[0] + ".pst" for p in (pa, pb))
    if os.path.exists(sa) and os.path.exists(sb):
        eq = open(sa, "rb").read() == open(sb, "rb").read()
        say(f"  .pst: {'equal byte by byte' if eq else 'DIFFERENT'}")
        same &= eq
    if len(a) != len(b):
        say(f"  .pat: DIFFERENT LENGTH unpacked, {len(a)} and {len(b)}")
        return False
    m = marks(a)
    recs = records(a)
    if [r[:4] for r in recs] != [r[:4] for r in records(b)]:
        say("  .pat: the records do not lie at the same places")
        return False
    known, other = collections.Counter(), []
    diffs = [i for i in range(len(a)) if a[i] != b[i]]
    r = 0
    start = m[BLOCKS.index("routes") - 1] + 4
    unused = free_stops(a, start) & free_stops(b, start)
    start = m[BLOCKS.index("battles") - 1] + 4
    obstacles = free_obstacles(a, start) & free_obstacles(b, start)
    for i in diffs:
        name = None
        if i < m[0]:
            name = "settings record: whose seat, his home town" if i == 17 or 0x2b <= i < 0x44 else None
            at = ("settings record", 0, i)
        else:
            while r < len(recs) and recs[r][1] <= i:
                r += 1
            if r < len(recs) and recs[r][0] <= i:
                s, e, what, n = recs[r]
                name = as_originals(what, a[s:e], b[s:e], i - s)
                at = (what, n, i - s)
            else:
                name = "trade route pool: leftover memory in stops of no route" if i in unused else "battle: leftover memory in free obstacles" if i in obstacles else None
                at = (BLOCKS[sum(1 for x in m if x < i)], 0, i)
        if name:
            known[name] += 1
        else:
            other.append((at, a[i], b[i]))
    say(f"  .pat: {len(a)} bytes unpacked, {len(diffs)} differ, {len(diffs) - len(other)} as between two originals")
    for k, v in sorted(known.items()):
        say(f"      {v:5}  {k}")
    if other:
        same = False
        say(f"      {len(other):5}  NOT SEEN BETWEEN ORIGINALS (what, number, offset, the two bytes):")
        for at, x, y in other[:40]:
            say(f"             {at}  {x:02x} {y:02x}")
    return same


# ---------------------------------------------------------------- two games
class Side:
    def __init__(self, key, edition="gog", screen="1280x1024", loader=True, ini="", mods="mods/*"):
        self.key, self.edition, self.screen, self.loader, self.ini, self.mods = key, edition, screen, loader, ini, mods
        self.work = os.path.join(DIR, key)
        self.sw, self.sh = map(int, screen.split("x"))
        self.gw, self.gh = 1280, 1024                       # what the game draws; read from the game where the loader is there

    def ml(self, *args, check=True):
        env = dict(os.environ, OM_LOADER_WORK=self.work, OM_DISPLAY=DISPLAYS[self.key])
        r = subprocess.run(["python3", ML, *args], cwd=ROOT, env=env, capture_output=True, text=True, timeout=230)
        if check and r.returncode:
            raise SystemExit(f"side {self.key}: ml.py {' '.join(args)[:200]}\n{r.stdout}{r.stderr}")
        return r.stdout

    def start(self):
        args = ["start", self.edition, "--screen", self.screen, "--wm"]
        if self.loader:
            args += ["--ini", "dev.server=on; " + self.ini, "--mods", self.mods]
        else:
            args += ["--without", "--mods", ""]
        self.ml(*args)

    def do(self, what):
        return self.ml("do", what)

    def lua(self, code):
        return self.ml("lua", code).strip()

    def log(self):
        p = os.path.join(self.work, self.edition, "openmare", "openmare.log")
        return open(p, encoding="latin1").read() if self.loader and os.path.exists(p) else ""

    def at(self, x, y, menu=False):
        """the screen's point for a point of the game's picture (menus draw 800x600)"""
        gw, gh = (800, 600) if menu else (self.gw, self.gh)
        k = min(self.sw / gw, self.sh / gh)
        return f"{int((self.sw - gw * k) / 2 + (x + .5) * k)} {int((self.sh - gh * k) / 2 + (y + .5) * k)}"

    def click(self, x, y, wait=1.0, menu=False, how="click"):
        self.do(f"{how} {self.at(x, y, menu)}; wait {wait}")

    def mid(self, dx=0, dy=0, **kw):
        """a click relative to the middle of the town's view or the sea map, where the parchment windows stand"""
        self.click((self.gw - 280) // 2 + dx, (self.gh + 42) // 2 + dy, **kw)

    def panel(self, x, y, wait=1.0):
        """a click in the right column; x as at 1280"""
        self.click(x + self.gw - 1280, y, wait)

    def shot(self, name, out):
        self.do(f"shot {name}")
        shutil.copy(os.path.join(self.work, "live", "shots", name + ".png"), os.path.join(out, f"{self.key}-{name}.png"))

    def saves(self):
        return os.path.join(self.work, self.edition, "save", "Mehr")

    def stop(self):
        self.ml("stop", check=False)


ALL_ON = "; ".join(f"fixes.{n}=on" for n in ("weapons hull_sides gun_mounts new_town beggars bribe_refused bribe_limit grudge mayor_vote feast "
                                            "expedition sailors winter_storms").split())
COMFORT_ON = "letters.windows=news; overview.everything=on; autosave.every=3; autosave.month=on; autosave.leave=on"
ALL_OFF = "; ".join(["display.fps=50", "display.scroll=original", "letters.windows=original", "letters.together=off", "letters.important=off",
                     "time.pause=off", "time.speeds=off", "time.notice=off", "camera.wasd=off", "camera.drag=off", "camera.edge=off",
                     "statistics.pages=off", "autosave.every=off"] +
                    [f"fixes.{n}=off" for n in ("siege events captain patrol cargo diet church convoy_route convoy_speed convoy_buy route_file "
                                                "weekly debt shading").split()])


def sides(case):
    full = f"display.fps=144; display.scroll=smooth; {COMFORT_ON}; {ALL_ON}"
    if case == "control":
        return Side("a", loader=False), Side("b", loader=False)
    if case == "join":
        return Side("a", loader=False), Side("b", ini=full)
    if case == "mixed":
        return Side("a", screen="1920x1080", ini=full), Side("b", ini=ALL_OFF)
    if case == "nofix":
        return Side("a", ini=full), Side("b", ini=full + "; mods.fixes=off")
    if case == "editions":
        return Side("a", ini=full), Side("b", "steam", ini=full)
    if case == "zoom":                                  # the graphics card is a program here: a few pictures a second, so it gets time
        slow = f"display.renderer=mirror; dev.patience=4000; {COMFORT_ON}"
        return Side("a", ini=slow), Side("b", ini=slow)
    raise SystemExit("no such case: " + case)


def game_size(s):
    if s.loader:
        s.gw, s.gh = (int(float(v)) for v in (s.lua("mod.sym.get('g_client_w')"), s.lua("mod.sym.get('g_client_h')")))


def to_menu(s):
    s.click(295, 323, 4, menu=True)                      # Multiplayer


def host_lobby(a, save=None):
    to_menu(a)
    a.click(198, 488, 1, menu=True)                      # Network
    if save:
        a.click(575, 235, 4, menu=True)                  # Load game
        a.click(450, 146, 1, menu=True)                  # the newest
        a.click(670, 542, 8, menu=True)
        a.click(568, 469, 4, menu=True)                  # the trader list: the host keeps his seat; only now he listens
    else:
        a.click(575, 135, 4, menu=True)                  # Create game
        for _ in range(4):
            a.click(726, 511, .5, menu=True)             # game speed: very fast
        a.click(686, 561, 6, menu=True)


def guest_join(b):
    to_menu(b)
    b.click(198, 530, 1, menu=True)                      # Internet: the address can be typed
    b.click(575, 185, 3, menu=True)                      # Join game
    b.click(400, 291, 1, menu=True)
    b.do("type 127.0.0.1; wait 1")
    b.click(300, 351, 12, menu=True)


def close_seats(a):
    for k in range(6):                                  # the open seats: else Start stays grey
        a.click(380, 168 + 28 * k, .5, menu=True)


def start_new(a, b, out):
    host_lobby(a)
    guest_join(b)
    b.click(214, 405, .5, menu=True)
    b.do("type Anna; wait .5")
    b.click(214, 433, .5, menu=True)
    b.do("type Berg; wait .5")
    b.click(190, 511, 3, menu=True)                      # home town: the host's, so that both find the goods to build with
    b.click(322, 439, 2, menu=True)
    b.click(190, 561, 3, menu=True)                      # Use
    b.click(656, 561, 3, menu=True)                      # Ready
    close_seats(a)
    a.shot("lobby", out)
    a.click(656, 561, 25, menu=True)                     # Start
    for s in (a, b):
        game_size(s)


def load_game(a, b, out):
    """the newest save, NET1: the host keeps his seat, the guest takes the one that was his (the last line of the trader list)"""
    host_lobby(a, save="NET1")                           # first: the guest's attempt would leave the port the host needs taken
    guest_join(b)
    b.click(218, 409, 1, menu=True)
    b.click(568, 469, 3, menu=True)
    for s in (a, b):
        s.shot("load-lobby", out)
    b.click(656, 561, 3, menu=True)                      # Ready
    close_seats(a)
    a.click(656, 561, 25, menu=True)                     # Start


def gold(s):
    return s.lua("return mod.mem.read_i32(mod.mem.addr(mod.sym.ptr('g_game_world').merchants + mod.sym.ptr('g_session')[0].local_merchant))") if s.loader else None


def trade(s, goods, times=2):
    s.do("key Tab; wait 4; key space; wait 3")          # the own ship in port, its trade window
    s.mid(-22, 238)                                     # 5 at a time
    for g in goods:
        for _ in range(times):
            s.mid(-24, -174 + 20 * g)                   # Buy: 0 beer .. 4 grain .. 16 timber
    s.mid(150, 238, wait=2)


DOT = {(1280, 1024): (-6, 13), (1920, 1080): (-7, 41)}     # the own town (Luebeck) on the sea map, from the view's middle


def sail(s, dx, dy):
    """dx, dy: the destination from the own town's dot"""
    x, y = DOT[s.gw, s.gh]
    s.do("key F8; wait 4")
    s.mid(x + dx, y + dy, wait=3, how="rclick")
    s.mid(x, y, wait=5, how="dclick")                    # back to the town's view


def green_spots(s, path):
    """up to five points of the screen, apart from each other, on free building places: the construction mode paints those green"""
    w, h = s.sw, s.sh
    px = subprocess.run(["magick", path, "-depth", "8", "rgb:-"], capture_output=True, check=True).stdout

    def green(x, y):
        r, g, b = px[3 * (y * w + x):3 * (y * w + x) + 3]
        return g > 80 and g > 2 * r and g > 2 * b          # plain or half through, the grass around is olive
    right = s.sw - int(290 * min(s.sw / s.gw, s.sh / s.gh))
    spots = [(x, y) for y in range(s.sh // 2, s.sh - 80, 8) for x in range(40, right, 8)
             if all(green(x + i, y + j) for i in (-10, 0, 10) for j in (-5, 0, 5))]     # a whole tile's middle
    apart = []
    for p in spots[len(spots) // 2:] + spots[:len(spots) // 2]:
        if all(abs(p[0] - q[0]) + abs(p[1] - q[1]) > 110 for q in apart):
            apart.append(p)
    return apart[:5]


def build(s, out):
    """a half-timbered house: the cheapest that needs materials"""
    s.click((s.gw - 280) // 2, (s.gh + 42) // 2, .5, how="rclick")
    s.panel(1145, 118, 2)                               # the town's middle
    close_films(s)                                       # a film over the town takes the clicks
    s.panel(1165, 285, 4)                               # construction menu
    s.panel(1150, 437, 4)                               # half-timbered house
    s.shot("places", out)
    spots = green_spots(s, os.path.join(out, f"{s.key}-places.png"))
    for x, y in spots:                                   # a place that is taken or too small takes nothing
        s.do(f"move {x} {y}; wait 2; click {x} {y}; wait 4")            # the game has to see the pointer there first
    s.shot("built", out)
    s.panel(1150, 572, 2)                               # back
    return len(spots)


def mods_at_work(s):
    """what the mods add, used in a network game: they have to step back or only look"""
    s.do("key Pause; wait 2; key Pause; wait 2; key plus; wait 1; key minus; wait 1")
    s.do("x keydown w; wait 1; x keyup w; x keydown s; wait 1; x keyup s; wait 1")
    s.do("key o; wait 3; shot overview; key o; wait 2")
    s.do("key F7; wait 3; shot news; key F7; wait 2")


def close_films(s):
    s.mid(182, 192, wait=1)                             # the X of an event's film; without one, a click on the town


def save(a, b, name, out, tries=20):
    a.panel(1248, 285, 4)                               # the gear
    a.click(368, 561, 4, menu=True)                      # Save game
    a.do("key End; key " + " ".join(["BackSpace"] * 13) + f"; type {name}; wait 1")
    a.click(670, 542, 6, menu=True)
    got = []
    for s in (a, b):
        p = os.path.join(s.saves(), name + ".pat")
        for _ in range(tries):
            if os.path.exists(p) and os.path.exists(p[:-1] + "st"):
                break
            time.sleep(2)
        time.sleep(3)
        for ext in (".pat", ".pst"):
            src = os.path.join(s.saves(), name + ext)
            if not os.path.exists(src):
                raise SystemExit(f"side {s.key}: {name}{ext} was not written")
            shutil.copy(src, os.path.join(out, f"{s.key}-{name}{ext}"))
        got.append(os.path.join(out, f"{s.key}-{name}.pat"))
    return got


# the bytes of the code, as the game runs it now: which of the fixes' places differ from the original's
PEEK = r"""local f, mem, bad, on, n = package.loaded['openmare.fixes'], mod.mem, {}, {}, 0
if not f then return 'no fixes mod' end
for name, list in pairs(f.P) do
  for _, p in ipairs(list) do
    local was = p.old:gsub('%s+', ''):gsub('%x%x', function(h) return string.char(tonumber(h, 16)) end)
    local va = p.dll and (mem.module(p.dll) or 0) + p.at or p.at
    n = n + 1
    if mem.read_bytes(va, #was) ~= was then if f.SIM[name] then bad[#bad + 1] = name else on[#on + 1] = name end end
  end
end
for _, h in ipairs { { 'convoy_release_member', 'convoy_route' }, { 'op_councillor_bribe', 'bribe_limit' } } do
  local va = mod.sym.fn(h[1])                                -- a removed hook stays as a jump: its piece looks at a count of listeners
  if mem.read_u8(va) == 0xe9 then
    local piece = (va + 5 + mem.read_i32(va + 1)) % 2 ^ 32
    if mem.read_u8(piece) == 0xff then piece = mem.read_u32(mem.read_u32(piece + 2)) end      -- MinHook's jump in between
    local live = mem.read_u32(piece + (mem.read_u8(piece) == 0x9c and 3 or 2))
    if mem.read_u32(live) ~= 0 then bad[#bad + 1] = h[2] .. ' (hook)' end
  end
end
table.sort(bad) table.sort(on)
return ('%d places; net fixes changed: %s; other fixes changed: %s'):format(n, bad[1] and table.concat(bad, ' ') or 'none', on[1] and table.concat(on, ' ') or 'none')"""


def peek(a, b, when, say):
    for s in (a, b):
        if s.loader:
            say(f"  side {s.key}, {when}: {s.lua(PEEK)}")


def logs(a, b, out, say):
    bad = False
    for s in (a, b):
        text = s.log()
        if not text:
            continue
        open(os.path.join(out, s.key + "-openmare.log"), "w").write(text)
        for line in text.splitlines():
            if re.search(r"network game|error|switched off|crash|stays off", line, re.I):
                say(f"  log {s.key}: {line[:200]}")
                bad |= bool(re.search(r"error|crash|stays off", line, re.I))
    for s in (a, b):
        other = [f for f in os.listdir(s.saves()) if f.lower().startswith(("netzwerk", "network"))]
        if other:
            say(f"  side {s.key}: THE GAME REPORTS A PLAYER OUT OF STEP: it has written {other}")
            bad = True
    return not bad


def zoom(s, percent):
    s.lua(f"local f = require('ffi') pcall(f.cdef, 'int OpenMareZoom(int);') return f.load('winmm.dll').OpenMareZoom({percent})")
    time.sleep(6)


def zoomed(a, b, minutes, out, say):
    """the host on the sea map, the guest in his town, both at changing zooms; the host gives an order on the zoomed map"""
    a.do("key F8; wait 4")
    end, n = time.time() + 60 * minutes, 0
    while time.time() < end or n < 3:
        za, zb = ((70, 50), (200, 150), (300, 80))[n % 3]
        zoom(a, za), zoom(b, zb)
        if n < 3:
            x, y = ((a.gw - 280) // 2, (a.gh + 42) // 2)
            a.click(x, y, 2)
            a.click(x + 60, y - 40, 2, how="rclick")
            a.shot(f"zoom{za}", out), b.shot(f"zoom{zb}", out)
        say(f"  zoom: host {a.lua('mod.game.sea_place()')} at {za}, guest {b.lua('mod.game.town_place()')} at {zb}")
        n += 1
        time.sleep(15)
    zoom(a, 100), zoom(b, 100)
    x, y = DOT[a.gw, a.gh]
    a.lua("return mod.sym.call('ui_nav_map_set_visible', 'char __thiscall (void *, char)')(mod.sym.ptr('g_ui_nav_map')[0], 1)")      # the own town's middle again
    time.sleep(2)
    a.mid(x, y, wait=5, how="dclick")


def play(a, b, minutes, out, say, case=""):
    for s, goods in ((a, (16, 0, 4)), (b, (1, 16, 0))):     # cheap goods: there has to be money left to build
        trade(s, goods)
    say("  traded")
    for s in (a, b):
        before = gold(s)
        n = build(s, out)
        say(f"  side {s.key}: clicked {n} building places" + (f", gold {before} -> {gold(s)}" if s.loader else ""))
    sail(a, 265, 45)                                    # Stettin
    sail(b, -77, 43)                                    # Hamburg
    for s in (a, b):
        s.shot("sailed", out)
    for s in (a, b):
        mods_at_work(s)
    peek(a, b, "in the game", say)
    if case == "zoom":
        zoomed(a, b, minutes, out, say)
    end = time.time() + (0 if case == "zoom" else 60 * minutes)
    while time.time() < end:
        time.sleep(30)
        for s in (a, b):
            close_films(s)
    for s in (a, b):
        trade(s, (1, 12), 1)
        s.shot("late", out)


def run(case, minutes, keep, load=False):
    out = os.path.join(DIR, case)
    os.makedirs(out, exist_ok=True)
    lines = []

    def say(t):
        print(t, flush=True)
        lines.append(t)
    a, b = sides(case)
    say(f"== {case}{' (loaded again)' if load else ''}: host {a.edition} {a.screen} {'loader' if a.loader else 'original'}, guest {b.edition} {b.screen} {'loader' if b.loader else 'original'}")
    ok = True
    try:
        for s in (a, b):
            s.start()
        time.sleep(22)
        for s in (a, b):                                # a clean folder of saves; to load, both get the host's save of the run before
            shutil.rmtree(s.saves(), ignore_errors=True)
            os.makedirs(s.saves())
            if load:
                for ext in (".pat", ".pst"):
                    shutil.copy(os.path.join(out, "a-NET1" + ext), os.path.join(s.saves(), "NET1" + ext))
        peek(a, b, "in the menu", say)
        if load:
            load_game(a, b, out)
            for s in (a, b):
                game_size(s)
                s.shot("loaded", out)
            peek(a, b, "in the loaded game", say)
            for s in (a, b):
                trade(s, (16, 4), 1)
            time.sleep(60 * minutes)
            for s in (a, b):
                close_films(s)
        else:
            start_new(a, b, out)
            for s in (a, b):
                s.shot("start", out)
            play(a, b, minutes, out, say, case)
        name = "NET2" if load else "NET1"
        pa, pb = save(a, b, name, out)
        say(f"  {name}:")
        ok &= compare(pa, pb, say)
        for s in (a, b):
            s.shot("end", out)
        auto = [os.path.join(s.saves(), "AUTO.pat") for s in (a, b)]
        if all(map(os.path.exists, auto)):              # the original's own autosave, another moment
            for s, p in zip((a, b), auto):
                for ext in (".pat", ".pst"):
                    shutil.copy(p[:-4] + ext, os.path.join(out, f"{s.key}-{'L' if load else ''}AUTO{ext}"))
            say("  AUTO (the original's timer):")
            ok &= compare(os.path.join(out, f"a-{'L' if load else ''}AUTO.pat"), os.path.join(out, f"b-{'L' if load else ''}AUTO.pat"), say)
        ok &= logs(a, b, out, say)
        say(f"== {case}: {'SAME' if ok else 'NOT THE SAME'}")
    finally:
        open(os.path.join(out, "result-load.txt" if load else "result.txt"), "w").write("\n".join(lines) + "\n")
        if not keep:
            for s in (a, b):
                s.stop()
    return 0 if ok else 1


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", nargs="+")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--minutes", type=float, default=2.0)
    o = ap.parse_args()
    if o.what[0] == "compare":
        raise SystemExit(0 if compare(o.what[1], o.what[2]) else 1)
    if o.what[0] == "load":
        raise SystemExit(run(o.what[1], o.minutes, o.keep, load=True))
    raise SystemExit(run(o.what[0], o.minutes, o.keep))
