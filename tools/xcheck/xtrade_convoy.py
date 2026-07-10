#!/usr/bin/env python3
"""Live CONVOY trade cross-check — the last two of the six trade opcodes
(0x19 sell / 0x1a buy, handler FUN_00539300). Completes the pm117 trade-family
validation (office 0x58/0x59 + ship 0x01/0x02 were done there).

Same method as xtrade.py: read the retail pre-state, compute src/trade_op.c's
prediction (the ./xcheck host harness, op=convoy_buy|convoy_sell), submit the
trade through the daemon `trade` wrapper (via=convoy), read the post-state, and
compare. The holder-stock oracle is the SUM of the convoy's owner-member ship
holds — noise-free, since only the player's own ships touch it and the sim
leaves an idle in-port convoy alone.

The convoy trade opcodes need a MOORED convoy (handler gate: convoy.town @ +0x1c
== op.town). The player's fresh game has one LONE ship (109) and no convoy, so
this driver first wraps it into a convoy via the engine's own lone-ship→convoy
wrapper FUN_005062f0 (copies ship.town into convoy.town → moored at town 9;
does NOT send the ship to sea). See findings/engine-actions.md.
"""
import dctl, subprocess, json, time, sys

GOODS = ["grain","meat","fish","beer","salt","honey","spices","wine","cloth",
         "skins","whaleoil","timber","irongoods","leather","wool","pitch",
         "pigiron","hemp","pottery","bricks"]
SCARCITY_VA = 0x6de43c
PLAYER = 36
SHIP = 109                         # the player's sole ship
TOWN = 9                           # where the player's office + ship sit
BIG_CAP = 10_000_000               # spacious modeled hold so no free-hold clamp fires
FUN_WRAP = 0x5062f0                # FUN_005062f0 lone-ship -> convoy wrapper
CONVOY_HEAD = dctl.SHIPS + 0xec

def gid(name): return GOODS.index(name)

def town_state(town, good):
    return dict(tstock=dctl.town_stock(town, good), thr=dctl.town_thresholds(town, good),
                spec=dctl.town_specialty(town), flags=dctl.town_flags(town))

def find_or_make_convoy():
    """Return the id of a moored (town==TOWN) player convoy whose sole owner-member
    is SHIP, creating one from the lone ship if needed."""
    n = dctl.convoys_size()
    for c in range(n):
        if dctl.convoy_town(c) == TOWN and SHIP in dctl.convoy_member_ships(c, PLAYER):
            return c
    # not in a convoy yet — wrap the lone ship via the engine's own wrapper
    if dctl.ship_field(SHIP, 0x08, "u16") != 0xffff:
        raise SystemExit(f"ship {SHIP} already convoy'd ({dctl.ship_field(SHIP,0x08,'u16')}) "
                         f"but not moored at town {TOWN}")
    r = dctl.send({"cmd": "callq", "va": FUN_WRAP,
                   "args": [hex(dctl.SHIPS), hex(CONVOY_HEAD), SHIP],
                   "argt": ["pointer", "pointer", "int"],
                   "ret": "int32", "abi": "thiscall", "timeout": 8.0})
    if not r.get("ok"):
        raise SystemExit(f"convoy wrap call failed: {r}")
    cid = dctl.read(CONVOY_HEAD, "u16")
    if dctl.convoy_town(cid) != TOWN or SHIP not in dctl.convoy_member_ships(cid, PLAYER):
        raise SystemExit(f"wrap produced convoy {cid} town={dctl.convoy_town(cid)} "
                         f"members={dctl.convoy_member_ships(cid)} — not moored@{TOWN}")
    print(f"[setup] wrapped ship {SHIP} into fresh convoy {cid} "
          f"(town={dctl.convoy_town(cid)}, cap={dctl.convoy_field(cid,4,'u32')})")
    return cid

def holder_stock(cid, good):
    """Sum of the convoy's owner-member ship holds for `good` (the oracle)."""
    return sum(dctl.ship_ware(m, good) for m in dctl.convoy_member_ships(cid, PLAYER))

def predict(side, good, amount, ts, gold, scar, holder):
    args = ["./xcheck", f"op=convoy_{side}", f"good={good}", f"amount={amount}",
            f"town_stock={ts['tstock']}", f"thr0={ts['thr'][0]}", f"thr1={ts['thr'][1]}",
            f"thr2={ts['thr'][2]}", f"thr3={ts['thr'][3]}", f"specialty={ts['spec']}",
            f"flags={ts['flags']}", f"gold={gold}", f"scarcity={scar}",
            f"ship_cap={BIG_CAP}", f"ship_wares={holder}"]
    return json.loads(subprocess.check_output(args, text=True))

def run(cid, side, good_name, amount, stage_gold=None):
    good = gid(good_name)
    members = dctl.convoy_member_ships(cid, PLAYER)
    if len(members) != 1:
        print(f"  [warn] convoy {cid} has {len(members)} owner-members {members}; "
              f"the harness models one — skipping"); return None
    if stage_gold is not None:            # force an affordability scenario
        dctl.set_merchant_gold(PLAYER, stage_gold)
    scar = dctl.read(SCARCITY_VA, "f32")
    ts   = town_state(TOWN, good)
    gold = dctl.merchant_gold(PLAYER)
    holder = holder_stock(cid, good)

    pred = predict(side, good, amount, ts, gold, scar, holder)

    opcode = {"buy": 0x1a, "sell": 0x19}[side]
    dctl.send({"cmd": "op_trace", "clear": True})
    res = dctl.send({"cmd": "trade", "via": "convoy", "side": side, "good": good,
                     "amount": amount, "partner": cid, "owner": PLAYER,
                     "town": TOWN, "timeout": 8.0})
    dispatched = 0
    for _ in range(40):
        time.sleep(0.1)
        dispatched = dctl.send({"cmd": "op_trace"})["trace"]["counts"].get(str(opcode), 0)
        if dispatched:
            break
    post_town = dctl.town_stock(TOWN, good)
    post_gold = dctl.merchant_gold(PLAYER)
    post_hold = holder_stock(cid, good)

    live = dict(d_gold=post_gold - gold, d_town_stock=post_town - ts["tstock"],
                d_holder=post_hold - holder)
    ok = (live["d_gold"] == pred["d_gold"]
          and live["d_town_stock"] == pred["d_town_stock"]
          and live["d_holder"] == pred["d_ship_wares"])
    print(f"\n=== convoy_{side} {good_name}(g{good}) x{amount} @town{TOWN} "
          f"(convoy={cid}, members={members}) ===")
    print(f"  pre: town_stock={ts['tstock']} thr={ts['thr']} holder={holder} "
          f"gold={gold} scarcity={scar:.4f}")
    print(f"  submitted words={res.get('words')} opcode={hex(opcode)} dispatched={dispatched}")
    print(f"  PORT  predict: amount={pred['amount']} cost={pred['cost']}  "
          f"d_gold={pred['d_gold']} d_town={pred['d_town_stock']} d_holder={pred['d_ship_wares']}")
    print(f"  RETAIL actual:                    d_gold={live['d_gold']} "
          f"d_town={live['d_town_stock']} d_holder={live['d_holder']}")
    print(f"  MATCH: {'✅ ALL' if ok else '❌ MISMATCH'}")
    return ok

if __name__ == "__main__":
    cid = find_or_make_convoy()
    results = []
    # 1-2: common buy + sell over the real player gold
    results.append(run(cid, "buy",  "beer", 2000))   # op 0x1a: per-member buy + price-once
    results.append(run(cid, "sell", "beer", 5000))   # op 0x19: sell distribution + cargo clamp

    # 3: the convoy-unique affordability SHRINK (quirk #83 — the inline 32-bit
    # iterative shrink, distinct from the office/ship 64-bit econ_solve_affordable).
    # Stage low gold so a whole-town-stock buy costs more than the player has,
    # engaging the shrink loop; restore gold afterward.
    saved_gold = dctl.merchant_gold(PLAYER)
    try:
        results.append(run(cid, "buy", "beer", 1_000_000, stage_gold=500))
    finally:
        dctl.set_merchant_gold(PLAYER, saved_gold)
        print(f"[teardown] restored merchant {PLAYER} gold to {saved_gold}")

    results = [r for r in results if r is not None]
    print(f"\n==== {sum(results)}/{len(results)} convoy trades matched the port exactly ====")
