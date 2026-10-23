#!/usr/bin/env python3
# RETIRED 2026-10-23 (owner decision): retail-side truth now comes from rhost — retail running inside our own process, hidden + deterministic (tools/rhost/README.md, docs/audits/2026-10-23-rhost-methodology.md). Kept for reference only; don't extend or run it for new work.
"""Minimal client for the live-probe daemon control socket (line-delimited
JSON over 127.0.0.1:<port from runs/probe/daemon.json>). Importable helpers
for the trade cross-check driver, plus a CLI: `dctl.py '<json>'`."""
import json, socket, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]   # repo root (tools/xcheck/ -> ../..)
CTRL = ROOT / "runs" / "probe" / "daemon.json"

GW      = 0x6de4a0
GW_TOWNS     = GW + 0x68     # ptr -> town[0x9f8]
GW_OFFICES   = GW + 0x74     # ptr -> office[0x44c]
GW_MERCHANTS = GW + 0x78     # ptr -> merchant[0x650]
TOWN_STRIDE, OFFICE_STRIDE, MERCH_STRIDE = 0x9f8, 0x44c, 0x650


def _port():
    return int(json.loads(CTRL.read_text())["port"])


def send(req, timeout=30.0):
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.settimeout(timeout)
    s.connect(("127.0.0.1", _port()))
    s.sendall((json.dumps(req) + "\n").encode())
    buf = b""
    while not buf.endswith(b"\n"):
        chunk = s.recv(65536)
        if not chunk:
            break
        buf += chunk
    s.close()
    return json.loads(buf.decode()) if buf else {"ok": False, "err": "no reply"}


def read(va, typ="i32"):
    r = send({"cmd": "read", "va": va, "type": typ})
    if not r.get("ok"):
        raise RuntimeError(f"read {va:#x} failed: {r}")
    return r["val"]


def poke(va, val, typ="i32"):
    r = send({"cmd": "poke", "va": va, "type": typ, "val": val})
    if not r.get("ok"):
        raise RuntimeError(f"poke {va:#x} failed: {r}")
    return r


def set_merchant_gold(mid, val):
    """Poke a merchant's gold (merchant[mid]+0x00) — used to stage the
    affordability scenarios (retail matches the port over whatever pre-gold it
    reads, so a poked value is a valid cross-check pre-state)."""
    arr = read(GW_MERCHANTS, "u32")
    poke(arr + mid * MERCH_STRIDE + 0x00, val, "i32")


def read_chain(va, offsets, typ="i32"):
    r = send({"cmd": "read_chain", "va": va, "offsets": offsets, "type": typ})
    if not r.get("ok"):
        raise RuntimeError(f"read_chain {va:#x} {offsets} failed: {r}")
    return r["val"]


def call(va, args, argt, ret="int32", abi="thiscall", timeout=8.0):
    r = send({"cmd": "callq", "va": va, "args": args, "argt": argt,
              "ret": ret, "abi": abi, "timeout": timeout})
    if not r.get("ok"):
        raise RuntimeError(f"call {va:#x} failed: {r}")
    return r["ret"]


def office_ptr(merchant, town):
    """FUN_005308a0(GW, merchant, town, alloc=0) — the (merchant,town) office
    record ptr, or 0. Pure read (alloc=0 never mutates)."""
    return call(0x5308a0, [hex(GW), merchant, town, 0],
                ["pointer", "int", "int", "int"]) & 0xffffffff


def merchant_gold(mid):
    return read_chain(GW_MERCHANTS, [mid * MERCH_STRIDE + 0x000], "i32")


def town_stock(town, good):
    return read_chain(GW_TOWNS, [town * TOWN_STRIDE + 0x4 + good * 4], "i32")


def town_thresholds(town, good):
    base = town * TOWN_STRIDE + 0x4f0 + good * 0x10
    return [read_chain(GW_TOWNS, [base + i * 4], "i32") for i in range(4)]


def town_specialty(town):
    return read_chain(GW_TOWNS, [town * TOWN_STRIDE + 0x6f0], "u8")


def town_flags(town):
    return read_chain(GW_TOWNS, [town * TOWN_STRIDE + 0x76c], "u32")


def office_field(optr, off, typ="i32"):
    return read(optr + off, typ)


def office_stock(optr, good):
    return read(optr + 0x4 + good * 4, "i32")


def office_avg(optr, good):
    return read(optr + 0x3b8 + good * 4, "f32")


# ── SHIPS container (0x6dd7a0) — convoys + member ships ──────────────────────
SHIPS = 0x6dd7a0
SHIP_STRIDE, CONVOY_STRIDE = 0x180, 0x3c


def ships_arr_ptr():   return read(SHIPS + 0x04, "u32")   # entity/ship array
def convoys_arr_ptr(): return read(SHIPS + 0x08, "u32")   # convoy array
def ships_size():      return read(SHIPS + 0xf4, "u16")
def convoys_size():    return read(SHIPS + 0xf6, "u16")


def ship_field(sid, off, typ="i32"):
    return read(ships_arr_ptr() + sid * SHIP_STRIDE + off, typ)


def ship_ware(sid, good):
    return ship_field(sid, 0x54 + good * 4, "i32")        # +0x54 wares[24]


def convoy_field(cid, off, typ="i32"):
    return read(convoys_arr_ptr() + cid * CONVOY_STRIDE + off, typ)


def convoy_town(cid):    return convoy_field(cid, 0x1c, "u16")   # moored town, 0xffff at sea
def convoy_members(cid): return convoy_field(cid, 0x0a, "u16")   # member list head (ship.next chain)


def convoy_member_ships(cid, owner=None):
    """Walk the convoy's member list (via ship->next @ +0x06), returning member
    ship indices — filtered to `owner` if given (the trade handler only touches
    members owned by the op's `owner`)."""
    n = ships_size()
    out, m, guard = [], convoy_members(cid), 0
    while m < n and guard < 128:
        if owner is None or ship_field(m, 0x00, "u8") == owner:
            out.append(m)
        m = ship_field(m, 0x06, "u16")
        guard += 1
    return out


if __name__ == "__main__":
    print(json.dumps(send(json.loads(sys.argv[1])), indent=2))
