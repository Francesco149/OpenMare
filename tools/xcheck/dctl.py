#!/usr/bin/env python3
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


if __name__ == "__main__":
    print(json.dumps(send(json.loads(sys.argv[1])), indent=2))
