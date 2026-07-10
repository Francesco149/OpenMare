#!/usr/bin/env python3
"""Live trade cross-check: for each planned trade, read the retail pre-state,
compute src/trade_op.c's predicted deltas (the ./xcheck host harness over the
exact live numbers), submit the trade through the daemon `trade` wrapper, read
the post-state, and compare. The holder-stock delta (office warehouse / ship
hold) is a NOISE-FREE signal — only the player's own office/ship touches it;
merchant gold is clean between day boundaries. Covers four of the six trade
opcodes: office 0x58/0x59, ship 0x01/0x02 (convoy 0x19/0x1a needs a moored
convoy — see findings/engine-actions.md).
"""
import dctl, subprocess, json, time

GOODS = ["grain","meat","fish","beer","salt","honey","spices","wine","cloth",
         "skins","whaleoil","timber","irongoods","leather","wool","pitch",
         "pigiron","hemp","pottery","bricks"]
SCARCITY_VA = 0x6de43c
PLAYER = 36
SHIP_ARR_VA = 0x6dd7a4              # ptr -> ship-view array (stride 0x180)
OPCODE = {("office","buy"):0x59, ("office","sell"):0x58,
          ("ship","buy"):0x02,    ("ship","sell"):0x01}
BIG_CAP = 10_000_000               # model a spacious hold so no clamp fires (ship)

def gid(name): return GOODS.index(name)

def town_state(town, good):
    return dict(tstock=dctl.town_stock(town, good), thr=dctl.town_thresholds(town, good),
                spec=dctl.town_specialty(town), flags=dctl.town_flags(town))

def ship_ware(sid, good):
    base = dctl.read(SHIP_ARR_VA, "u32")
    return dctl.read(base + sid*0x180 + 0x54 + good*4, "i32")

def predict(via, side, good, amount, ts, gold, scar, holder_stock):
    op = f"{via}_{side}"
    args = ["./xcheck", f"op={op}", f"good={good}", f"amount={amount}",
            f"town_stock={ts['tstock']}", f"thr0={ts['thr'][0]}", f"thr1={ts['thr'][1]}",
            f"thr2={ts['thr'][2]}", f"thr3={ts['thr'][3]}", f"specialty={ts['spec']}",
            f"flags={ts['flags']}", f"gold={gold}", f"scarcity={scar}"]
    if via == "office":
        args += [f"office_stock={holder_stock}", "office_avg=0"]
    else:  # ship
        args += [f"ship_cap={BIG_CAP}", f"ship_wares={holder_stock}", "ship_town=0"]
    return json.loads(subprocess.check_output(args, text=True))

def run(via, side, good_name, amount, town, partner):
    good = gid(good_name)
    scar = dctl.read(SCARCITY_VA, "f32")
    ts   = town_state(town, good)
    gold = dctl.merchant_gold(PLAYER)
    if via == "office":
        optr = dctl.office_ptr(PLAYER, town)
        holder = dctl.office_stock(optr, good)
        read_holder = lambda: dctl.office_stock(optr, good)
    else:
        holder = ship_ware(partner, good)
        read_holder = lambda: ship_ware(partner, good)

    pred = predict(via, side, good, amount, ts, gold, scar, holder)

    opcode = OPCODE[(via, side)]
    dctl.send({"cmd": "op_trace", "clear": True})
    res = dctl.send({"cmd": "trade", "via": via, "side": side, "good": good,
                     "amount": amount, "partner": partner, "town": town, "timeout": 8.0})
    dispatched = 0
    for _ in range(40):
        time.sleep(0.1)
        dispatched = dctl.send({"cmd": "op_trace"})["trace"]["counts"].get(str(opcode), 0)
        if dispatched:
            break
    post_town = dctl.town_stock(town, good)
    post_gold = dctl.merchant_gold(PLAYER)
    post_hold = read_holder()

    live = dict(d_gold=post_gold - gold, d_town_stock=post_town - ts["tstock"],
                d_holder=post_hold - holder)
    pk = "d_office_stock" if via == "office" else "d_ship_wares"
    ok = (live["d_gold"] == pred["d_gold"]
          and live["d_town_stock"] == pred["d_town_stock"]
          and live["d_holder"] == pred[pk])
    print(f"\n=== {via}_{side} {good_name}(g{good}) x{amount} @town{town} "
          f"(partner={partner}) ===")
    print(f"  pre: town_stock={ts['tstock']} thr={ts['thr']} holder={holder} "
          f"gold={gold} scarcity={scar:.4f}")
    print(f"  submitted words={res.get('words')} opcode={hex(opcode)} dispatched={dispatched}")
    print(f"  PORT  predict: amount={pred['amount']} cost={pred['cost']}  "
          f"d_gold={pred['d_gold']} d_town={pred['d_town_stock']} d_holder={pred[pk]}")
    print(f"  RETAIL actual:                    d_gold={live['d_gold']} "
          f"d_town={live['d_town_stock']} d_holder={live['d_holder']}")
    print(f"  MATCH: {'✅ ALL' if ok else '❌ MISMATCH'}")
    return ok

if __name__ == "__main__":
    plan = [
        # via,   side,   good,    amount,  town, partner
        ("office", "buy",  "beer",   2000,   9, PLAYER),   # spans the T0 breakpoint
        ("office", "buy",  "skins",   400,   9, PLAYER),   # premium good, steep [0,T0]
        ("office", "sell", "beer",   2000,   9, PLAYER),   # sell curve + scarcity E64
        ("ship",   "buy",  "beer",   1000,   9, 109),      # op 0x02 + ship_add_cargo
        ("ship",   "sell", "beer",   5000,   9, 109),      # op 0x01 + cargo clamp (holds 1000)
    ]
    results = [run(*t) for t in plan]
    print(f"\n==== {sum(results)}/{len(results)} trades matched the port exactly ====")
