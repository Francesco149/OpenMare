"""rd market — the whole Hanse's markets read out of retail RAM, priced with retail's own formulas.

The price model is retail's (FUN_0052e1d0 sell / FUN_0052e430 buy; src/economy.c, rhost-verified): gold =
base[good] * the integral of a piecewise-linear multiplier over the stock range the trade moves the town through.
This mirror runs in double precision (retail spills float32): quotes can be off by a gold or two, never more.

Everything here is a snapshot: stocks move every day (consumption, production, AI traders), so a plan made in
Lübeck is a forecast for the destination. Re-run `rd market` on arrival before selling.
"""
import struct

GW = 0x6de4a0
NAMES_TAB = 0x6dda00           # char *[], indexed by town id (DAT_006dda00, the top bar's table)
STATIC_ROW = GW + 0x18         # u8[towns]: town id -> static row (names / coords)
TOWN_DATA = 0x6ddb90           # stride 0x34; +0x20/+0x24 = harbour approach x / y
E64_VA = 0x6de43c              # sell scarcity multiplier (difficulty)
TOWN_STRIDE, MERCH_STRIDE, OFFICE_STRIDE, SHIP_STRIDE = 0x9f8, 0x650, 0x44c, 0x180

GOODS = ["grain", "meat", "fish", "beer", "salt", "honey", "spices", "wine", "cloth", "skins", "whale oil",
         "timber", "iron goods", "leather", "wool", "pitch", "pig iron", "hemp", "pottery", "bricks"]
BASE = [0.0550000034, 0.478550017, 0.220050007, 0.173999995, 0.142499998, 0.550000012, 1.39999998, 1.10000002,
        1.03400004, 3.38249993, 0.412499994, 0.0275000017, 1.278, 1.12, 0.440000027, 0.277999997, 0.440000027,
        0.220000014, 0.854999959, 0.0399000049]
BARREL = [0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0]   # 1: barrel/bale (200 units), 0: load (2000)
SHIP_TYPES = ["snaikka", "crayer", "cog", "hulk"]


def unit(g):
    return 200 if BARREL[g] else 2000


def uname(g):
    return "bbl" if BARREL[g] else "load"


# ------------------------------------------------------------------ the price model (src/economy.c, in double)
def _walk(T, L, k, pos, end):
    area = 0.0
    while True:
        last = k >= 4 or end <= T[k]
        seg_end = end if last else T[k]
        if k == 0:
            slope, icpt = (L[1] - L[0]) / T[0], L[0]
        elif k < 4:
            slope = (L[k + 1] - L[k]) / (T[k] - T[k - 1])
            icpt = L[k] - T[k - 1] * slope
        else:
            slope, icpt = 0.0, L[4]
        k += 1
        area += (seg_end - pos) * ((seg_end + pos) * slope * 0.5 + icpt)
        pos = seg_end
        if last:
            return area


def _band(T, pos):
    for k in range(4):
        if pos < T[k]:
            return k
    return 4


class Town:
    def __init__(self, tid, name, raw, x, y):
        self.id, self.name, self.x, self.y = tid, name, x, y
        self.stock = list(struct.unpack_from("<20i", raw, 4))
        self.thr = [struct.unpack_from("<4i", raw, 0x4f0 + 0x10 * g) for g in range(20)]
        self.specialty = raw[0x6f0]
        self.flags = struct.unpack_from("<I", raw, 0x76c)[0]
        self.status = struct.unpack_from("<I", raw, 0x2c8)[0]
        self.pop = struct.unpack_from("<i", raw, 0x2d4)[0]
        self.trades = bool(self.flags & 0x100)
        self.e64 = 2.0

    def sell(self, g, amount, extra=0):
        """gold received selling `amount` units of g (after `extra` units already sold in this visit)"""
        if not self.trades or amount < 1:
            return 0
        pos = self.stock[g] + extra
        end = pos + amount
        pos = max(pos, 0)
        T = self.thr[g]
        k = _band(T, pos)
        if k == 4:
            return int((end - pos) * BASE[g] * 0.5)
        return int(_walk(T, (self.e64, 1.4, 1.0, 0.7, 0.5), k, pos, end) * BASE[g])

    def buy(self, g, amount, extra=0):
        """gold paid buying `amount` units of g (after `extra` units already bought in this visit); None = refused"""
        if not self.trades:
            return None
        stock = self.stock[g] - extra
        if stock < unit(g):
            return None
        pos, over = stock - amount, 0.0
        if pos < 0:
            over, pos = (amount - stock) * 4.0, 0
        T = self.thr[g]
        k = _band(T, pos)
        if k == 4:
            return int((stock - pos) * BASE[g] * 0.6)
        cost = (over + _walk(T, (4.0, 1.5, 1.0, 0.8, 0.6), k, pos, stock)) * BASE[g]
        if self.specialty == g:
            cost *= 1.15
        return int(cost)

    def level(self, g):
        """the stock against the price breakpoints: 'none' < T0 'scarce' < T1 'low' < T2 'normal' < T3 'plenty' """
        s, T = self.stock[g], self.thr[g]
        if s < unit(g):
            return "none"
        return ("scarce", "low", "normal", "plenty", "glut")[_band(T, s)]


# ------------------------------------------------------------------ reading the world
class World:
    def __init__(self, read):
        self.read = read
        u32 = lambda va: struct.unpack("<I", read(va, 4))[0]
        hdr = read(GW, 0x80)
        self.date = struct.unpack_from("<I", hdr, 0)[0]
        self.tick = struct.unpack_from("<I", hdr, 0x14)[0]
        self.ntowns = struct.unpack_from("<I", hdr, 0x10)[0]
        self.nmerch = struct.unpack_from("<H", hdr, 0xa)[0]
        tbase, obase, mbase = (struct.unpack_from("<I", hdr, o)[0] for o in (0x68, 0x74, 0x78))
        self.obase, self.mbase = obase, mbase
        self.sentinel = struct.unpack_from("<H", hdr, 0x8)[0]
        mat = read(struct.unpack_from("<I", hdr, 0x6c)[0], self.ntowns * self.ntowns)
        self.dist = [[mat[a * self.ntowns + b] for b in range(self.ntowns)] for a in range(self.ntowns)]
        rows = read(STATIC_ROW, self.ntowns)
        names = struct.unpack("<40I", read(NAMES_TAB, 160))
        e64 = struct.unpack("<f", read(E64_VA, 4))[0]
        traw = read(tbase, TOWN_STRIDE * self.ntowns)
        tdata = read(TOWN_DATA, 0x34 * 40)
        self.towns = []
        for t in range(self.ntowns):
            r = rows[t]
            name = read(names[t], 24).split(b"\0")[0].decode("cp1252", "replace")
            x, y = struct.unpack_from("<II", tdata, 0x34 * r + 0x20)
            tw = Town(t, name, traw[TOWN_STRIDE * t:TOWN_STRIDE * (t + 1)], x, y)
            tw.e64 = e64
            tw.office_head = struct.unpack_from("<H", traw, TOWN_STRIDE * t + 0x784)[0]
            self.towns.append(tw)
        self.me = u32(0x6dfc14)
        mrec = read(mbase + MERCH_STRIDE * self.me, MERCH_STRIDE)
        self.money = struct.unpack_from("<i", mrec, 0)[0]
        self.first_ship = struct.unpack_from("<H", mrec, 0xe)[0]
        self.home = mrec[0x19]                      # merchant +0x19: the home town
        self.rep = struct.unpack_from("<f", mrec, 0x2fc + 4 * self.home)[0] if self.home < self.ntowns else 0.0
        self.value = struct.unpack_from("<i", mrec, 0x46c)[0]
        self.rank = mrec[0x39c + self.home] if self.home < self.ntowns else 0
        self._offices()
        self._ships()

    def town(self, key):
        if isinstance(key, int) or str(key).isdigit():
            return self.towns[int(key)]
        norm = lambda n: n.lower().replace("ü", "ue").replace("ö", "o").replace("oe", "o").replace("ue", "u")
        k = norm(str(key))
        for t in self.towns:
            if norm(t.name).startswith(k):
                return t
        raise SystemExit(f"rd market: no town {key!r} (towns: {', '.join(t.name for t in self.towns)})")

    def _offices(self):
        self.offices = {}
        for t in self.towns:
            o, n = t.office_head, 0
            while o < 0x1000 and o != self.sentinel and n < 64:
                raw = self.read(self.obase + OFFICE_STRIDE * o, OFFICE_STRIDE)
                owner = struct.unpack_from("<H", raw, 0x2c4)[0]
                if owner == self.me:
                    self.offices[t.id] = dict(idx=o, stock=list(struct.unpack_from("<20i", raw, 4)),
                                              cap=struct.unpack_from("<H", raw, 0x2ec)[0] * 2000)
                o = struct.unpack_from("<H", raw, 0x2ca)[0]
                n += 1

    def _ships(self):
        self.ships = []
        sbase = struct.unpack("<I", self.read(0x6dd7a4, 4))[0]
        s, n = self.first_ship, 0
        while s < 0x180 and n < 64:
            raw = self.read(sbase + SHIP_STRIDE * s, SHIP_STRIDE)
            cargo = list(struct.unpack_from("<20i", raw, 0x54))
            cap = struct.unpack_from("<i", raw, 0x10)[0]
            pen = struct.unpack_from("<i", raw, 0x11c)[0]
            self.ships.append(dict(
                id=s, name=raw[0x160:0x170].split(b"\0")[0].decode("cp1252", "replace"),
                type=raw[0xe], town=raw[0x39], dest=raw[0x38], status=struct.unpack_from("<H", raw, 0x134)[0],
                cap=cap, pen=pen, cargo=cargo, free=cap - pen - sum(cargo),
                captain=struct.unpack_from("<H", raw, 0x42)[0], convoy=struct.unpack_from("<H", raw, 8)[0],
                crew=struct.unpack_from("<H", raw, 0x40)[0], hp=struct.unpack_from("<i", raw, 0x18)[0],
                hpmax=struct.unpack_from("<i", raw, 0x14)[0], auto=raw[0x136] & 1))
            s = struct.unpack_from("<H", raw, 4)[0]
            n += 1

    def datestr(self):
        d = self.date
        return f"{d & 0xff} {['Jan','Feb','Mar','Apr','May','Jun','Jul','Aug','Sep','Oct','Nov','Dec'][(d >> 8) & 0xff]} {d >> 16}"

    def days(self, a, b):
        """travel estimate in game days, docking included (calibrated: see sea_days())"""
        return sea_days(self.dist[a][b])


def sea_days(d):
    """the distance matrix byte (GAME_WORLD+0x6c) -> game days per port call (docking + the trading time included). A
    crayer under rd pilot, 50 legs (2026-11-16): d1 1.09, d2 1.78, d3 2.53, d4 3.43, d5 3.96 days (means). A cog / hulk
    is slower, a snaikka faster."""
    return 0.3 + 0.75 * d


# ------------------------------------------------------------------ planning
def fill_plan(src, dst, space, money, goods=None, min_margin=0.03):
    """greedy cargo for src -> dst: one barrel / load at a time, the best marginal profit per unit of hold first.
    Returns ({good: units}, cost, revenue). Stops when no step earns min_margin over its cost."""
    goods = range(20) if goods is None else goods
    q = {g: 0 for g in goods}
    cost = rev = 0
    while True:
        best = None
        for g in goods:
            u = unit(g)
            if u > space:
                continue
            c = src.buy(g, u, q[g])
            if c is None or c > money - cost:
                continue
            r = dst.sell(g, u, q[g])
            gain = r - c
            if gain <= c * min_margin:
                continue
            score = gain / u
            if best is None or score > best[0]:
                best = (score, g, c, r, u)
        if best is None:
            break
        _, g, c, r, u = best
        q[g] += u
        cost += c
        rev += r
        space -= u
    return {g: v for g, v in q.items() if v}, cost, rev


def cargo_value(town, cargo):
    return sum(town.sell(g, cargo[g]) for g in range(20) if cargo[g] > 0)


# ------------------------------------------------------------------ reports
def fmt_q(g, units):
    return f"{units // unit(g)} {uname(g)} {GOODS[g]}"


def report_prices(w, towns, goods):
    gs = goods if goods else list(range(20))
    print(f"{w.datestr()}  — price for ONE {'/'.join(['bbl', 'load'])} (buy here / sell here), stock in bbl|load, "
          f"level vs the price breakpoints")
    for t in towns:
        flag = "" if t.trades else "  (no trade)"
        st = []
        if t.status & 0x8: st.append("PLAGUE")
        if t.status & 0x10: st.append("SIEGE")
        if t.status & 0x1000: st.append("FAMINE")
        if t.status & 0x4000000: st.append("FROZEN")
        if t.status & 0x200: st.append("BLOCKADE")
        print(f"\n{t.name} (town {t.id}, pop {t.pop}){flag}{'  ' + ' '.join(st) if st else ''}")
        print(f"  {'good':11s} {'stock':>7s} {'level':7s} {'buy':>6s} {'sell':>6s}")
        for g in gs:
            u = unit(g)
            b = t.buy(g, u)
            print(f"  {GOODS[g]:11s} {t.stock[g] // u:7d} {t.level(g):7s} {('-' if b is None else b):>6} {t.sell(g, u):>6}"
                  + ("  *specialty" if t.specialty == g else ""))


def report_best(w, goods, n=25):
    """per good: the cheapest place to buy and the dearest place to sell (one unit), the spread"""
    gs = goods if goods else list(range(20))
    print(f"{w.datestr()}  — per good, one {', '.join(['bbl', 'load'])}: cheapest buy, best sell (dist = sea steps)")
    rows = []
    for g in gs:
        u = unit(g)
        buys = sorted(((t.buy(g, u), t) for t in w.towns if t.buy(g, u) is not None), key=lambda x: x[0])
        sells = sorted(((t.sell(g, u), t) for t in w.towns if t.trades), key=lambda x: -x[0])
        if not buys:
            continue
        b, bt = buys[0]
        s, st = sells[0]
        rows.append((s - b, g, b, bt, s, st, buys[:3], sells[:3]))
    rows.sort(key=lambda r: -r[0] / max(1, r[2]))
    for spread, g, b, bt, s, st, buys, sells in rows:
        print(f"  {GOODS[g]:11s} /{uname(g):4s} buy {b:6d} {bt.name:11s} sell {s:6d} {st.name:11s} "
              f"spread {spread:+6d} ({100 * spread / max(1, b):+4.0f}%)  dist {w.dist[bt.id][st.id]}")
        print(f"  {'':11s}       cheap: " + ", ".join(f"{t.name} {p}" for p, t in buys)
              + "   dear: " + ", ".join(f"{t.name} {p}" for p, t in sells))


def report_plan(w, src, space, money, top=8, goods=None, back=True, legs=None):
    """best single voyages out of src (fill the hold, sell everything at dst), optionally with the best return
    cargo dst -> src. Profit per day ranks them."""
    out = []
    dsts = legs if legs else [t for t in w.towns if t.id != src.id and t.trades]
    for dst in dsts:
        q, c, r = fill_plan(src, dst, space, money, goods)
        d1 = w.days(src.id, dst.id)
        p_back = 0
        qb = {}
        if back:
            qb, cb, rb = fill_plan(dst, src, space, money + (r - c), goods)
            p_back = rb - cb
        days = d1 * (2 if back else 1)
        out.append(((r - c + p_back) / days, dst, q, c, r, qb, p_back, days))
    out.sort(key=lambda x: -x[0])
    print(f"{w.datestr()}  from {src.name}: hold {space // 200} bbl free, money {money}"
          f"{'  (round trips: out + back)' if back else ''}. Snapshot prices — re-check on arrival.")
    for per_day, dst, q, c, r, qb, pb, days in out[:top]:
        print(f"\n  → {dst.name:11s} profit {r - c:+7d} out" + (f" {pb:+7d} back" if back else "")
              + f"  ~{days:.1f} d  = {per_day:+.0f}/day")
        if q:
            print(f"      buy in {src.name}: " + ", ".join(fmt_q(g, v) for g, v in sorted(q.items(), key=lambda x: -x[1]))
                  + f"  (cost {c}, sells for {r})")
        if back and qb:
            print(f"      buy in {dst.name}: " + ", ".join(fmt_q(g, v) for g, v in sorted(qb.items(), key=lambda x: -x[1])))


def report_cargo(w, ship):
    """where the ship's cargo sells best (whole cargo, no hold limit)"""
    cargo = ship["cargo"]
    if not any(cargo):
        print("  hold empty")
        return
    print("  aboard: " + ", ".join(fmt_q(g, cargo[g]) for g in range(20) if cargo[g] > 0))
    here = ship["town"]
    vals = sorted(((cargo_value(t, cargo), t) for t in w.towns if t.trades), key=lambda x: -x[0])
    for v, t in vals[:6]:
        d = "" if here == 0xff else f"  {w.days(here, t.id):.1f} d"
        print(f"    sell all in {t.name:11s} {v:7d}{d}")
    for g in range(20):
        if cargo[g] > 0:
            best = sorted(((t.sell(g, cargo[g]), t) for t in w.towns if t.trades), key=lambda x: -x[0])[:3]
            print(f"    {GOODS[g]:11s}: " + ", ".join(f"{t.name} {v}" for v, t in best))


def report_me(w):
    home = w.towns[w.home].name if w.home < w.ntowns else "?"
    print(f"{w.datestr()}  money {w.money}  company value {w.value}  home {home}: rank {w.rank}, reputation {w.rep:.2f}")
    for s in w.ships:
        where = w.towns[s["town"]].name if s["town"] < w.ntowns else f"at sea → {w.towns[s['dest']].name}" if s["dest"] < w.ntowns else "at sea"
        print(f"  ship {s['id']} {s['name']!r} {SHIP_TYPES[s['type']] if s['type'] < 4 else s['type']}: {where}, "
              f"hold {s['free'] // 200}/{s['cap'] // 200} bbl free, crew {s['crew']}, hp {100 * s['hp'] // max(1, s['hpmax'])}%"
              + (", captain" if s["captain"] != 0xffff else "") + (", AUTO" if s["auto"] else "")
              + (f", convoy {s['convoy']}" if s["convoy"] != 0xffff else ""))
        report_cargo(w, s)
    for t, o in w.offices.items():
        st = o["stock"]
        print(f"  office {w.towns[t].name}: " + (", ".join(fmt_q(g, st[g]) for g in range(20) if st[g] >= unit(g)) or "empty"))
