"""rd pilot — a trading autopilot for one ship: sell → plan → buy → sail → wait, leg after leg, through the real UI.

Every action is a click / key in the movie (the trace stays a plain input movie that replays); the decisions read
retail state (market.py). The LLM driver decides strategy (which ship, how much money to keep, where not to go); the
pilot does the clicking. See tools/drive/PLAYBOOK.md.

Sea map geometry (measured 2026-11-16, docs/findings/ui-map.md "Sea map geometry"):
- a town's DOT is the first coordinate pair of its static record (0x6ddb90 + 0x34 * row, row = u8 0x6de4b8[town]);
  screen = dot - S, S = the map's scroll. The view is x 0..996, y 41..1000 (the right column is the panel).
- every town's NAME LABEL is drawn each frame, even off-screen, at dot - S + LABEL_OFF[town] (the 2nd of the 5
  shadow copies = min + 1) → S from the labels (median over towns).
- a left click on the minimap at m scrolls to S = S0 + K * (m - m0), clamped at the map's edges.
"""
import json
import os
import statistics
import struct

import market as M

LABEL_OFF = {0: (-36, 14), 1: (-19, -9), 2: (-17, -11), 3: (16, -8), 4: (16, -5), 5: (17, -8), 6: (-15, -8),
             7: (-6, -32), 8: (-10, 16), 9: (-15, -8), 10: (16, -8), 11: (19, -9), 12: (1, -35), 13: (-3, 13),
             14: (14, -17), 15: (-18, -6), 16: (6, 16), 17: (-15, -6), 18: (20, 19), 19: (17, -4), 20: (17, -9),
             21: (20, 17), 22: (15, 6), 23: (-17, -10)}
MINI_M0, MINI_S0, MINI_K = (1150, 200), (690, 706), (9.233, 7.92)
MINI_BOX = (1032, 50, 1268, 255)
VIEW = (12, 60, 984, 990)              # where a dot may be clicked
VIEW_CENTRE = (498, 520)
TRADE_VT, POPUP_VT, MSG_VT = 0x66fea0, 0x66e7f0, 0x66bdd0
RIVER_TOWNS = {"Cologne", "Torun", "Novgorod", "Riga"}   # "Only snaikkas and crayers can sail on rivers." (fleet-build)
TRADE_ROWS = ["beer", "bricks", "cloth", "fish", "grain", "hemp", "honey", "iron goods", "leather", "meat", "pig iron",
              "pitch", "pottery", "salt", "skins", "spices", "timber", "whale oil", "wine", "wool"]
TRADE_QTY = {1: 444, 5: 478, 50: 512, "max": 553}


class Pilot:
    def __init__(self, r, read, screen_text, log=print):
        self.r, self.read, self.screen_text, self.log = r, read, screen_text, log
        self.state_p = os.path.join(r.dir, "pilot.json")
        self.st = json.load(open(self.state_p)) if os.path.exists(self.state_p) else {"basis": {}, "legs": []}
        self.mutiny = False
        self.reserve = {}          # (town, good) -> barrels / loads never bought below (--reserve)

    def save(self):
        json.dump(self.st, open(self.state_p, "w"), indent=1)

    def world(self):
        return M.World(self.read)

    def ev(self, e):
        return self.r.ev(e)[0]

    def play(self, spec, until=None):
        return self.r.play(spec, until=until, quiet=True)

    # ---------------------------------------------------------------- the sea map
    def dots(self):
        n = len(self.world().towns)          # 25+ once a town is founded (Alderman mission kind 0)
        rows = self.read(M.STATIC_ROW, n)
        td = self.read(M.TOWN_DATA, 0x34 * 40)
        return {t: struct.unpack_from("<II", td, 0x34 * rows[t]) for t in range(n)}

    def scroll(self):
        """S from the town labels; None when the sea map is not up"""
        rows, _ = self.screen_text(self.r, 3)
        w = self.world()
        D = self.dots()
        sx, sy = [], []
        for t in w.towns:
            c = sorted((x["x"], x["y"]) for x in rows if x["s"] == t.name)
            # the label is 5 shadow copies (x±1, y±1); the same name elsewhere (a panel, a message) is not
            cl = [p for p in c if sum(abs(p[0] - q[0]) <= 2 and abs(p[1] - q[1]) <= 2 for q in c) >= 4]
            if len(cl) < 4 or t.id not in LABEL_OFF:    # a founded town's label offset is not calibrated
                continue
            lx, ly = min(a for a, b in cl) + 1, min(b for a, b in cl) + 1
            ox, oy = LABEL_OFF[t.id]
            sx.append(D[t.id][0] - lx + ox)
            sy.append(D[t.id][1] - ly + oy)
        if len(sx) < 8:
            return None
        return int(statistics.median(sx)), int(statistics.median(sy))

    def sea_map(self):
        if self.scroll() is None:
            self.play("k:f8 .25")
        if self.scroll() is None:
            raise RuntimeError("the sea map did not come up (F8)")

    def mini_point(self, wx, wy):
        """the minimap point whose click centres the sea map on world (wx, wy)"""
        return (MINI_M0[0] + (wx - VIEW_CENTRE[0] - MINI_S0[0]) / MINI_K[0],
                MINI_M0[1] + (wy - VIEW_CENTRE[1] - MINI_S0[1]) / MINI_K[1])

    def town_on_screen(self, t):
        """scroll the sea map until town t's dot is clickable; returns its screen position.
        A minimap click ON a town's dot enters that town's view: the click is aimed beside every dot."""
        dots = self.dots()
        D = dots[t]
        for i in range(4):
            S = self.scroll()
            if S is None:
                self.play("k:f8 .25")          # a minimap click entered a town: back to the sea map
                S = self.scroll()
                if S is None:
                    raise RuntimeError("not on the sea map")
            x, y = D[0] - S[0], D[1] - S[1]
            if VIEW[0] <= x <= VIEW[2] and VIEW[1] <= y <= VIEW[3]:
                return x, y
            mx, my = self.mini_point(D[0] + 40, D[1] + 120)
            pts = [self.mini_point(*d) for d in dots.values()]
            for _ in range(8):
                if all(abs(mx - px) > 5 or abs(my - py) > 5 for px, py in pts):
                    break
                my += 4
            mx = int(min(max(mx, MINI_BOX[0]), MINI_BOX[2]))
            my = int(min(max(my, MINI_BOX[1]), MINI_BOX[3]))
            self.play(f"c:{mx},{my} .12")
        raise RuntimeError(f"could not scroll town {t} into view")

    # ---------------------------------------------------------------- popups and windows
    def close_windows(self):
        for _ in range(6):
            if self.ev("parch_open") != 1:
                return
            vt = self.ev("parch_vt")
            if vt == POPUP_VT:
                rows, _ = self.screen_text(self.r, 3)
                names = {t.name for t in self.world().towns}      # the sea map's town labels are drawn under the popup
                txt = " ".join(x["s"] for x in sorted(rows, key=lambda x: (x["y"], x["x"]))
                               if 300 < x["y"] < 740 and 250 < x["x"] < 760 and x["s"] not in names)
                self.log(f"    popup: {txt[:300]}")
                self.st.setdefault("popups", []).append([self.ev("date"), txt[:300]])
                self.play("c:680,724 .10")
            elif vt == MSG_VT:
                rows, _ = self.screen_text(self.r, 3)
                names = {t.name for t in self.world().towns}
                txt = " ".join(x["s"] for x in sorted(rows, key=lambda x: (x["y"], x["x"]))
                               if 300 < x["y"] < 700 and 250 < x["x"] < 760 and x["s"] not in names)
                self.log(f"    message: {txt[:300]}")
                self.st.setdefault("popups", []).append([self.ev("date"), txt[:300]])
                if "mutin" in txt.lower():
                    self.mutiny = True
                for xy in ("626,592", "628,576", "632,577"):     # sea battle (→ auto battle) / river / crew messages
                    self.play(f"c:{xy} .10")
                    if self.ev("parch_open") != 1:
                        break
            elif vt == TRADE_VT:
                self.play("c:649,772 .10")
            elif self.ev("speed_mode") == 1:
                return                          # the fast-forward map overlay counts as an open window
            else:
                self.play("rc:498,1010 .10")
        if self.ev("parch_open") == 1:
            raise RuntimeError(f"a window stays open (parch_vt 0x{self.ev('parch_vt'):x}) — handle it by hand")

    # ---------------------------------------------------------------- trading
    def click_orders(self, orders):
        spec, cur = [], None
        for side, g, n in orders:
            y = 352 + 20 * TRADE_ROWS.index(M.GOODS[g]) + 7
            x = 476 if side == "buy" else 532
            steps = [("max", 1)] if n == "max" else [(50, n // 50), (5, n % 50 // 5), (1, n % 5)]
            for q, k in steps:
                if not k:
                    continue
                if q != cur:
                    spec.append(f"c:{TRADE_QTY[q]},772 .3")
                    cur = q
                spec += [f"c:{x},{y} .3"] * k
        if spec:
            self.play(" ".join(spec) + " .8")

    def town_view(self, town):
        """the town view of `town` (left-click its dot on the sea map)"""
        if self.scroll() is None and self.ev("view_town") == town:
            return
        self.sea_map()
        x, y = self.town_on_screen(town)
        self.play(f"c:{x},{y} .30")
        if self.scroll() is not None or self.ev("view_town") != town:
            raise RuntimeError(f"left-clicking town {town}'s dot did not open its town view")

    def select(self, sid, town):
        """select ship sid (Tab cycles the ships in the town view; the selection persists on the sea map)"""
        if self.ev("sel_ship") == sid:
            return
        self.town_view(town)
        for _ in range(12):
            self.play("k:tab .12")
            if self.ev("sel_ship") == sid:
                return
        raise RuntimeError(f"Tab never selected ship {sid}")

    def open_trade(self, sid, town):
        self.close_windows()
        self.select(sid, town)
        if self.scroll() is not None:
            self.town_view(town)
        for _ in range(2):
            self.play("k:space .25")
            if self.ev("parch_vt") == TRADE_VT:
                return
            self.close_windows()
        raise RuntimeError("Space did not open the trade window")

    def ship(self, w, sid):
        return next(s for s in w.ships if s["id"] == sid)

    def sell_here(self, sid, margin):
        """sell each good down to the price where a unit no longer beats its cost basis * (1 + margin)"""
        w = self.world()
        s = self.ship(w, sid)
        t = w.towns[s["town"]]
        basis = self.st["basis"].setdefault(str(sid), {})
        orders = []
        for g in range(20):
            have = s["cargo"][g]
            if have < M.unit(g):
                continue
            floor = basis.get(str(g), 0) * (1 + margin)
            u, n = M.unit(g), 0
            while n * u < have and t.sell(g, u, n * u) >= floor:
                n += 1
            if n * u >= have:
                orders.append(("sell", g, "max"))
            elif n:
                orders.append(("sell", g, n))
        m0 = w.money
        self.click_orders(orders)
        w1 = self.world()
        s1 = self.ship(w1, sid)
        for g in range(20):
            if s1["cargo"][g] < M.unit(g):
                basis.pop(str(g), None)
        return w1.money - m0, [(M.GOODS[g], (s["cargo"][g] - s1["cargo"][g]) // M.unit(g)) for g in range(20)
                               if s1["cargo"][g] != s["cargo"][g]]

    def choose(self, w, sid, keep, avoid, prefer_back=True, home_bias=0.0):
        s = self.ship(w, sid)
        src = w.towns[s["town"]]
        best = None
        for dst in w.towns:
            if dst.id == src.id or not dst.trades or dst.id in avoid or dst.status & (0x8 | 0x10 | 0x200 | 0x4000000):
                continue
            if s["type"] >= 2 and dst.name in RIVER_TOWNS:      # cogs and hulks cannot sail up rivers
                continue
            q, c, rv = M.fill_plan(src, dst, s["free"], max(0, w.money - keep))
            # the goods already aboard count at the destination too
            aboard = M.cargo_value(dst, s["cargo"])
            back = 0
            if prefer_back:
                qb, cb, rb = M.fill_plan(dst, src, s["cap"] - s["pen"], max(0, w.money - keep - c + rv))
                back = (rb - cb) * 0.5      # a return leg is a forecast twice removed: half weight
            days = w.days(src.id, dst.id)
            score = (rv - c + aboard * 0.0 + back) / days
            if aboard:
                score += (aboard - M.cargo_value(src, s["cargo"])) / days
            if dst.id == w.home:
                # favour (reputation) grows with sales of goods the home town is short of (stock < 2nd breakpoint)
                short = sum(1 for g in q if dst.stock[g] < dst.thr[g][1]) + sum(1 for g in range(20) if s["cargo"][g] and dst.stock[g] < dst.thr[g][1])
                score *= 1 + home_bias * min(1.0, short / 3)
            if best is None or score > best[0]:
                best = (score, dst, q, c, rv)
        return best

    def buy(self, sid, q):
        w0 = self.world()
        s0 = self.ship(w0, sid)
        self.click_orders([("buy", g, v // M.unit(g)) for g, v in sorted(q.items())])
        w1 = self.world()
        s1 = self.ship(w1, sid)
        basis = self.st["basis"].setdefault(str(sid), {})
        spent = w0.money - w1.money
        # spread the spend over the goods by the forecast cost ratio; then the per-unit basis (average with what was aboard)
        src = w0.towns[s0["town"]]
        fc = {g: (src.buy(g, s1["cargo"][g] - s0["cargo"][g]) or 0) for g in range(20) if s1["cargo"][g] > s0["cargo"][g]}
        tot = sum(fc.values()) or 1
        for g, c in fc.items():
            got = (s1["cargo"][g] - s0["cargo"][g]) // M.unit(g)
            cost = spent * c / tot
            old_n = s0["cargo"][g] // M.unit(g)
            old_b = basis.get(str(g), cost / max(1, got))
            basis[str(g)] = (old_b * old_n + cost) / max(1, old_n + got)
        return spent, [(M.GOODS[g], (s1["cargo"][g] - s0["cargo"][g]) // M.unit(g)) for g in fc]

    def send(self, sid, dst):
        self.close_windows()
        self.sea_map()
        if self.ev("sel_ship") != sid:
            raise RuntimeError(f"ship {sid} is not selected (sel_ship {self.ev('sel_ship')})")
        x, y = self.town_on_screen(dst)
        self.play(f"rc:{x},{y} .20")
        if self.ev(f"u8(u32(0x6dd7a4) + {sid} * 0x180 + 0x38)") != dst:
            raise RuntimeError(f"ship {sid} was not sent to town {dst}")

    def docked_expr(self, sid):
        b = f"u32(0x6dd7a4) + {sid} * 0x180"
        return f"(u8({b} + 0x39) < 24 and u16({b} + 0x134) == 0)"

    def wait_any(self, sids, max_frames=40000):
        """fast-forward until one of `sids` lies docked (status 0 in a town) — popups are logged and closed"""
        f0 = self.r.movie.frame
        cond = " or ".join(self.docked_expr(s) for s in sids)
        while self.r.movie.frame - f0 < max_frames:
            if self.ev(f"{cond}"):
                break
            if self.ev("speed_mode") != 1:
                self.play("k:f12 .2")
            self.play(".20000", until=f"{cond} or parch_open == 1 or speed_mode != 1")
            self.close_windows()
        else:
            return []
        self.play(".5")
        if self.ev("speed_mode") == 1:
            self.play("k:f12 .5")
        return [s for s in sids if self.ev(self.docked_expr(s))]

    # ---------------------------------------------------------------- one ship's turn in port
    def turn(self, sid, keep, margin, avoid, to=None, home_bias=0.0):
        """in port: sell what pays, choose the next town, buy for it, send the ship. Returns the leg record."""
        w = self.world()
        s = self.ship(w, sid)
        if s["town"] >= w.ntowns:
            raise RuntimeError(f"ship {sid} is at sea")
        here = w.towns[s["town"]]
        arrived = self.st.setdefault("sailing", {}).pop(str(sid), None)
        self.open_trade(sid, here.id)
        got, sold = self.sell_here(sid, margin)
        w = self.world()
        inbound = self.st.setdefault("inbound", {})
        for d, cargo in inbound.items():         # other ships' cargo heading there: count it as already in stock
            if d.split(":")[0] != str(sid):
                for g, v in cargo.items():
                    w.towns[int(d.split(":")[1])].stock[int(g)] += v
        inbound.pop(next((k for k in inbound if k.split(":")[0] == str(sid)), ""), None)
        for (rt, g), n in self.reserve.items():   # shipyard materials etc.: plan as if that stock were not there
            if rt == here.id:
                w.towns[rt].stock[g] = max(0, w.towns[rt].stock[g] - n * M.unit(g))
        if to is not None:
            dst = w.town(to)
            q, c, rv = M.fill_plan(here, dst, self.ship(w, sid)["free"], max(0, w.money - keep))
        else:
            best = self.choose(w, sid, keep, avoid, home_bias=home_bias)
            if best is None:
                raise RuntimeError("no destination")
            _, dst, q, c, rv = best
        if not q and not any(c >= 200 for c in self.ship(w, sid)["cargo"]):
            self.log(f"  {w.datestr()} {s['name']} in {here.name}: sold {', '.join(f'{n} {g}' for g, n in sold) or 'nothing'} (+{got}); "
                     f"nothing worth buying with {w.money - keep} — parked here")
            self.close_windows()
            if arrived:
                self.st["legs"].append(dict(arrived, sold=got, arrived=w.datestr(), ticks=w.tick - arrived["t0"]))
            self.save()
            return "parked"
        spent, bought = self.buy(sid, q) if q else (0, [])
        s1 = self.ship(self.world(), sid)
        inbound[f"{sid}:{dst.id}"] = {str(g): s1["cargo"][g] for g in range(20) if s1["cargo"][g]}
        self.log(f"  {w.datestr()} {s['name']} in {here.name}: sold {', '.join(f'{n} {g}' for g, n in sold) or 'nothing'} (+{got}); "
                 f"bought {', '.join(f'{n} {g}' for g, n in bought) or 'nothing'} (-{spent}, forecast {rv}) → {dst.name}")
        if arrived:
            self.st["legs"].append(dict(arrived, sold=got, arrived=w.datestr(), ticks=w.tick - arrived["t0"]))
        self.mutiny = False
        try:
            self.send(sid, dst.id)
        except RuntimeError as e:
            self.close_windows()
            self.log(f"    {s['name']} did not sail ({'mutiny: give shore leave / more crew' if self.mutiny else e}) — left in port")
            self.save()
            return "stuck"
        self.st["sailing"][str(sid)] = dict(ship=sid, frm=here.name, to=dst.name, d=w.dist[here.id][dst.id], t0=w.tick,
                                           spent=spent, forecast=rv, left=w.datestr())
        self.save()
        return "sailed"
