#!/usr/bin/env python3
"""Live convoy-MOVEMENT cross-check — validate the pm119 port of
FUN_00502110 (src/ships.c convoy_move_step) against retail tick-by-tick.

Method (the byte-exact oracle pattern, movement edition): slow the sim to
--ms per tick so between-tick reads are coherent, pick an AI convoy at sea
(status 0xf/0x16), and each tick bracket-read a full snapshot (convoy record
+ every member ship record + the leader's route + the game tick, re-reading
the tick after to prove nothing advanced mid-read). For every pair of
consecutive-tick snapshots, feed the PRE snapshot to the ./xmove host
predictor (the real src/ships.c convoy_move_step) with tick = the POST
snapshot's tick, and diff the prediction against the POST snapshot field by
field.

What retail also touches that the step doesn't own (excluded or tracked
separately): the x-order links (resorts), `dirty` (the view consumes it every
frame), vx/vy/eta on waypoint-advance ticks (retail's nav singleton computes
them behind the nav_aim seam — the predictor logs the aim args instead), and
any tick where a storm sits within +-0x30 of the convoy (storm stall/damage
is ships_storm_tick's turf). Ticks where the step returns 0 (arrival) get
the pump's same-tick composition on top — reported, not counted.

Usage:  nix develop --command python3 tools/xcheck/xmove_convoy.py \
            [--ticks 150] [--ms 500] [--cid N]
"""
import argparse, os, struct, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dctl

HERE = os.path.dirname(os.path.abspath(__file__))

TICK_VA   = 0x6de4b4
PLAYER_VA = 0x6dfc14
TRCNT_VA  = 0x6dd72a
SHIPS     = dctl.SHIPS
GW        = dctl.GW
SHIP_SZ, CONVOY_SZ = 0x180, 0x3c


def read_bytes(va, n):
    r = dctl.send({"cmd": "read_bytes", "va": va, "len": n})
    if not r.get("ok"):
        raise RuntimeError(f"read_bytes {va:#x} failed: {r}")
    return bytes.fromhex(r["hex"])


def u8(b, o):  return b[o]
def u16(b, o): return struct.unpack_from("<H", b, o)[0]
def i16(b, o): return struct.unpack_from("<h", b, o)[0]
def u32(b, o): return struct.unpack_from("<I", b, o)[0]
def i32(b, o): return struct.unpack_from("<i", b, o)[0]


def parse_ship(b):
    return dict(
        owner=u8(b, 0), anim_kind=u8(b, 1), avoid=u16(b, 2), nextm=u16(b, 4),
        next=u16(b, 6), convoy=u16(b, 8), oprev=u16(b, 0xa), onext=u16(b, 0xc),
        type=u8(b, 0xe), cap=u32(b, 0x10), maxhp=u32(b, 0x14), hp=i32(b, 0x18),
        x=u32(b, 0x1c), y=u32(b, 0x20), route_ptr=u32(b, 0x24),
        vx=i32(b, 0x28), vy=i32(b, 0x2c), anim=u32(b, 0x30), wp=u16(b, 0x34),
        needsfree=u8(b, 0x36), prevtown=u8(b, 0x37), desttown=u8(b, 0x38),
        town=u8(b, 0x39), follow=u16(b, 0x3a), dirty=u16(b, 0x3c),
        idleage=i16(b, 0x3e), crew=u16(b, 0x40), siderecord=u16(b, 0x42),
        depart=u32(b, 0x44), eta=u32(b, 0x48),
        wares=[i32(b, 0x54 + i * 4) for i in range(24)],
        load=u32(b, 0x118), holdpen=i32(b, 0x11c), crewneed=i32(b, 0x120),
        voyages=u16(b, 0x130), traderoute=u16(b, 0x132), status=u16(b, 0x134),
        flags136=u8(b, 0x136), flags137=u8(b, 0x137), counter=u16(b, 0x138),
        auxhold=u16(b, 0x154), pax=u8(b, 0x156), autoroute=u8(b, 0x15c),
        lossarg=u16(b, 0x15e))


def parse_convoy(b):
    return dict(
        owner=u8(b, 0), typemask=u8(b, 1), cap=u32(b, 4), next=u16(b, 8),
        members=u16(b, 0xa), speed=u32(b, 0xc), leader=u16(b, 0x10),
        status=u16(b, 0x12), flags=u16(b, 0x14), counter=u16(b, 0x16),
        flags32=u32(b, 0x18), town=u16(b, 0x1c), prevtown=u8(b, 0x1e),
        desttown=u8(b, 0x1f), payout=i32(b, 0x20), word24=u16(b, 0x24))


class World:
    """Static-ish context read once."""
    def __init__(self):
        hdr = read_bytes(SHIPS, 0x108)
        self.ships_ptr = u32(hdr, 4)
        self.convoys_ptr = u32(hdr, 8)
        self.nships = u16(hdr, 0xf4)
        self.nconvoys = u16(hdr, 0xf6)
        self.player = dctl.read(PLAYER_VA, "u8")
        self.merchants = dctl.read(GW + 0xa, "u8")
        self.towns = dctl.read(GW + 0x10, "u8")
        self.trcount = dctl.read(TRCNT_VA, "u16")
        marr = dctl.read(dctl.GW_MERCHANTS, "u32")
        self.ai = [1 if dctl.read(marr + m * dctl.MERCH_STRIDE + 8, "i32") else 0
                   for m in range(self.merchants)]
        tarr = dctl.read(dctl.GW_TOWNS, "u32")
        self.townflags = [dctl.read(tarr + t * dctl.TOWN_STRIDE + 0x2c8, "u32")
                          for t in range(self.towns)]

    def container_line(self, hdr):
        return (f"container nships={self.nships} nconvoys={self.nconvoys} "
                f"sidecount={u16(hdr, 0xf2)} freeside={u16(hdr, 0xe0)} "
                f"freeships={u16(hdr, 0xe2)} freeconvoys={u16(hdr, 0xe4)} "
                f"freeshipsalt={u16(hdr, 0xe6)} porthead={u16(hdr, 0xe8)} "
                f"seahead={u16(hdr, 0xea)} convoyhead={u16(hdr, 0xec)}")


def snapshot(w, cid, max_tries=40):
    """Bracket-read (tick, convoy, member ships, route, container hdr);
    retry until the tick doesn't advance mid-read."""
    for _ in range(max_tries):
        t0 = dctl.read(TICK_VA, "u32")
        hdr = read_bytes(SHIPS, 0x108)
        cb = read_bytes(w.convoys_ptr + cid * CONVOY_SZ, CONVOY_SZ)
        conv = parse_convoy(cb)
        ships, m, guard = {}, conv["members"], 0
        while m < w.nships and guard < 64:
            sb = read_bytes(w.ships_ptr + m * SHIP_SZ, SHIP_SZ)
            ships[m] = parse_ship(sb)
            m = ships[m]["next"]
            guard += 1
        route = None
        lid = conv["leader"]
        if lid in ships and ships[lid]["route_ptr"]:
            rp = ships[lid]["route_ptr"]
            rb = read_bytes(rp, 8)
            pts_ptr, rlen = u32(rb, 0), i32(rb, 4)
            if 0 < rlen < 512:
                pb = read_bytes(pts_ptr, rlen * 4)
                route = [(i16(pb, i * 4), i16(pb, i * 4 + 2)) for i in range(rlen)]
        # storm proximity (registry SHIPS+0x20, 16 slots x 0xc)
        storm_near = False
        def hi16(v):
            h = (v >> 16) & 0xffff
            return h - 0x10000 if h >= 0x8000 else h
        lx = hi16(ships[lid]["x"]) if lid in ships else 0
        ly = hi16(ships[lid]["y"]) if lid in ships else 0
        for s in range(16):
            se = u16(hdr, 0x20 + s * 0xc)
            if se < w.nships:
                sx = i16(hdr, 0x20 + s * 0xc + 4)
                sy = i16(hdr, 0x20 + s * 0xc + 6)
                if abs(sx - lx) <= 0x30 and abs(sy - ly) <= 0x30:
                    storm_near = True
        t1 = dctl.read(TICK_VA, "u32")
        if t0 == t1:
            return dict(tick=t0, hdr=hdr, conv=conv, ships=ships, route=route,
                        storm_near=storm_near)
    raise RuntimeError("could not get a coherent snapshot")


def feed_lines(w, cid, snap, tick):
    """Serialize a snapshot into the ./xmove stdin format."""
    L = [w.container_line(snap["hdr"]),
         f"env player={w.player} merchants={w.merchants} towns={w.towns} "
         f"tick={tick} trcount={w.trcount} simlive=1",
         "ai v=" + ",".join(map(str, w.ai)),
         "townflags v=" + ",".join(hex(f) for f in w.townflags)]
    for idx, e in snap["ships"].items():
        L.append(
            f"ship idx={idx} owner={e['owner']} anim_kind={e['anim_kind']} "
            f"avoid={e['avoid']} nextm={e['nextm']} next={e['next']} "
            f"convoy={e['convoy']} oprev={e['oprev']} onext={e['onext']} "
            f"type={e['type']} cap={e['cap']} maxhp={e['maxhp']} hp={e['hp']} "
            f"x={e['x']} y={e['y']} vx={e['vx']} vy={e['vy']} anim={e['anim']} "
            f"wp={e['wp']} needsfree={e['needsfree']} prevtown={e['prevtown']} "
            f"desttown={e['desttown']} town={e['town']} follow={e['follow']} "
            f"dirty={e['dirty']} idleage={e['idleage']} crew={e['crew']} "
            f"siderecord={e['siderecord']} depart={e['depart']} eta={e['eta']} "
            f"load={e['load']} holdpen={e['holdpen']} crewneed={e['crewneed']} "
            f"voyages={e['voyages']} traderoute={e['traderoute']} "
            f"status={e['status']} flags136={e['flags136']} "
            f"flags137={e['flags137']} counter={e['counter']} "
            f"auxhold={e['auxhold']} pax={e['pax']} autoroute={e['autoroute']} "
            f"lossarg={e['lossarg']}")
        L.append(f"wares idx={idx} v=" + ",".join(map(str, e["wares"])))
    if snap["route"]:
        lid = snap["conv"]["leader"]
        pts = ",".join(f"{x}:{y}" for x, y in snap["route"])
        L.append(f"route idx={lid} pts={pts}")
        # pre-resolve nav_pos_to_town for the route endpoint via live retail —
        # only needed (and only paid: it's an engine-thread callq that waits
        # for the frame-limiter drain) when the leader is on the last segment
        if snap["ships"][lid]["wp"] >= len(snap["route"]) - 1:
            fx, fy = snap["route"][-1]
            try:
                town = dctl.call(0x517260, [fx & 0xffff, fy & 0xffff],
                                 ["int", "int"], abi="mscdecl")
                L.append(f"postown x={fx} y={fy} "
                         f"town={town if town < 0x80000000 else -1}")
            except RuntimeError:
                pass
    c = snap["conv"]
    L.append(
        f"convoy idx={cid} owner={c['owner']} typemask={c['typemask']} "
        f"cap={c['cap']} next={c['next']} members={c['members']} "
        f"speed={c['speed']} leader={c['leader']} status={c['status']} "
        f"flags={c['flags']} counter={c['counter']} flags32={c['flags32']} "
        f"town={c['town']} prevtown={c['prevtown']} desttown={c['desttown']} "
        f"payout={c['payout']} word24={c['word24']}")
    L.append(f"step cid={cid}")
    return "\n".join(L) + "\n"


def predict(feed):
    out = subprocess.run([os.path.join(HERE, "xmove")], input=feed,
                         capture_output=True, text=True)
    if out.returncode != 0:
        raise RuntimeError(f"xmove failed: {out.stderr}")
    pred = {"ships": {}, "conv": None, "seams": [], "ret": None}
    for line in out.stdout.splitlines():
        tok = line.split()
        kv = {p.split("=", 1)[0]: p.split("=", 1)[1]
              for p in tok[1:] if "=" in p}
        if tok[0] == "seam":
            pred["seams"].append(line[5:])
        elif tok[0].startswith("ret="):
            pred["ret"] = int(tok[0][4:])
        elif tok[0] == "ship":
            pred["ships"][int(kv["idx"])] = {k: int(v, 0) for k, v in kv.items()}
        elif tok[0] == "convoy":
            pred["conv"] = {k: int(v, 0) for k, v in kv.items()}
    return pred


# per-ship fields the step owns (dirty/order links excluded — see docstring)
SHIP_CMP = ["hp", "x", "y", "vx", "vy", "wp", "status", "town", "desttown",
            "prevtown", "counter", "idleage", "eta", "anim", "next", "convoy",
            "needsfree", "anim_kind"]
# convoy.flags32 is EXCLUDED like ship.dirty: it's a view-consumed dirty
# aggregate — retail's resync sets the same 0x20 the port does (501be0.c:35)
# but the view clears it before the post-snapshot lands.
CONV_CMP = ["status", "town", "prevtown", "desttown", "speed",
            "cap", "typemask", "leader", "members", "counter", "payout",
            "flags", "word24"]
# retail nav_aim (FUN_00517410) owns these on advance ticks: it re-aims
# vx/vy, recomputes eta, AND rewrites anim_kind (+0x01, the heading
# selector — 1/5/9/0xd quadrants &0xf; 517410.c:54-105).
NAV_EXCLUDE = {"vx", "vy", "eta", "anim_kind"}


def diff_tick(pred, post, aim_fired):
    diffs = []
    for idx, pe in pred["ships"].items():
        ge = post["ships"].get(idx)
        if ge is None:
            diffs.append(("ship", idx, "GONE-FROM-MEMBERLIST", None, None))
            continue
        for f in SHIP_CMP:
            if aim_fired and f in NAV_EXCLUDE:
                continue
            pv = pe[f] & 0xffffffff
            gv = ge[f] & 0xffffffff
            if pv != gv:
                diffs.append(("ship", idx, f, pv, gv))
    if pred["conv"]:
        for f in CONV_CMP:
            pv = pred["conv"][f] & 0xffffffff
            gv = post["conv"][f] & 0xffffffff
            if pv != gv:
                diffs.append(("convoy", "", f, pv, gv))
    return diffs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ticks", type=int, default=150)
    ap.add_argument("--ms", type=int, default=500)
    ap.add_argument("--cid", type=int, default=-1)
    args = ap.parse_args()

    dctl.send({"cmd": "turbo", "on": False})
    dctl.send({"cmd": "mspertick", "ms": args.ms})
    w = World()
    print(f"[env] player={w.player} merchants={w.merchants} towns={w.towns} "
          f"ships={w.nships} convoys={w.nconvoys}")

    cid = args.cid
    if cid < 0:  # pick the at-sea convoy with the most members
        best = (-1, -1)
        for c in range(w.nconvoys):
            cb = read_bytes(w.convoys_ptr + c * CONVOY_SZ, CONVOY_SZ)
            cv = parse_convoy(cb)
            if cv["status"] in (0xf, 0x16):
                nm, m, g = 0, cv["members"], 0
                while m < w.nships and g < 64:
                    nm += 1
                    m = u16(read_bytes(w.ships_ptr + m * SHIP_SZ + 6, 2), 0)
                    g += 1
                if nm > best[1]:
                    best = (c, nm)
        cid = best[0]
        if cid < 0:
            raise SystemExit("no at-sea convoy found")
        print(f"[pick] convoy {cid} ({best[1]} members)")

    prev = snapshot(w, cid)
    checked = skipped = 0
    events = {"aim": 0, "every32": 0, "wear": 0, "arrival": 0, "storm": 0}
    fielderr = {}
    while checked + skipped < args.ticks:
        # wait for the next tick
        for _ in range(2000):
            t = dctl.read(TICK_VA, "u32")
            if t != prev["tick"]:
                break
            time.sleep(args.ms / 1000 / 10)
        cur = snapshot(w, cid)
        left_sea = cur["conv"]["status"] not in (0xf, 0x16)
        if cur["tick"] != prev["tick"] + 1:
            if left_sea:
                print(f"[stop] convoy left the sea (status="
                      f"{cur['conv']['status']:#x}) at tick {cur['tick']} "
                      f"(tick gap — transition not diffable)")
                break
            skipped += 1
            prev = cur
            continue
        if left_sea:
            # the departure-from-sea tick IS diffable: predict from prev and
            # report (the pump composes extra work on top — reported, not
            # counted, like the ret==0 arrival path)
            pred = predict(feed_lines(w, cid, prev, cur["tick"]))
            aim = any(s.startswith("nav_aim") for s in pred["seams"])
            print(f"[tick {cur['tick']}] LEFT SEA (retail status="
                  f"{cur['conv']['status']:#x}, port ret={pred['ret']} "
                  f"status={pred['conv']['status']:#x}) — pump-composed "
                  f"transition; diffs reported, not counted:")
            for d in diff_tick(pred, cur, aim):
                print(f"    {d[0]} {d[1]} {d[2]}: port={d[3]} retail={d[4]}")
            for s in pred["seams"]:
                print(f"    seam: {s}")
            events["arrival"] += 1
            break
        if prev["storm_near"] or cur["storm_near"]:
            events["storm"] += 1
            skipped += 1
            prev = cur
            continue
        pred = predict(feed_lines(w, cid, prev, cur["tick"]))
        aim = any(s.startswith("nav_aim") for s in pred["seams"])
        if aim:
            events["aim"] += 1
        if (cur["tick"] & 0x1f) == 0:
            events["every32"] += 1
        ph = cur["tick"] & 0x7f
        if (cur["tick"] & 3) == 0 or ph in (0x28, 0x50, 0x78):
            events["wear"] += 1
        if pred["ret"] == 0:
            events["arrival"] += 1
            print(f"[tick {cur['tick']}] ARRIVAL (ret=0) — pump composes this "
                  f"tick; diffs reported, not counted:")
            for d in diff_tick(pred, cur, aim):
                print(f"    {d[0]} {d[1]} {d[2]}: port={d[3]} retail={d[4]}")
            skipped += 1
            prev = cur
            continue
        diffs = diff_tick(pred, cur, aim)
        checked += 1
        for d in diffs:
            key = f"{d[0]}.{d[2]}"
            fielderr[key] = fielderr.get(key, 0) + 1
        if diffs:
            print(f"[tick {cur['tick']}] {len(diffs)} MISMATCH(ES) "
                  f"(every32={(cur['tick'] & 0x1f) == 0} aim={aim}):")
            for d in diffs:
                print(f"    {d[0]} {d[1]} {d[2]}: port={d[3]} retail={d[4]}")
        elif checked % 25 == 0:
            print(f"[tick {cur['tick']}] {checked} ticks clean so far "
                  f"(aim={events['aim']} every32={events['every32']} "
                  f"wear={events['wear']})")
        prev = cur

    print(f"\n=== VERDICT: {checked} consecutive-tick pairs checked, "
          f"{sum(fielderr.values())} field mismatches ===")
    print(f"    events: {events}; skipped={skipped}")
    if fielderr:
        for k, v in sorted(fielderr.items(), key=lambda kv: -kv[1]):
            print(f"    {k}: {v}")
        sys.exit(1)
    print("    convoy_move_step matches retail on every checked field.")


if __name__ == "__main__":
    main()
