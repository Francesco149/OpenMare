#!/usr/bin/env python3
# RETIRED 2026-10-23 (owner decision): retail-side truth now comes from rhost — retail running inside our own process, hidden + deterministic (tools/rhost/README.md, docs/audits/2026-10-23-rhost-methodology.md). Kept for reference only; don't extend or run it for new work.
"""OpenMare MCP server — let an LLM PLAY and PROBE live retail Patrician 3.

A stdlib-only Model-Context-Protocol server (stdio / newline-delimited JSON-RPC
2.0, no SDK dependency) that sits on the live-probe daemon
(tools/probe_daemon.py) and exposes the running retail game as MCP tools:

  session   launch · game_status · set_interactive · set_turbo · quit
  observe   game_state · screenshot · read_memory · read_bytes · read_chain · anchors
  act       click · move · drag · wheel · key · text · esc · wait
  advanced  poke_memory · call_function · set_gold · set_sim_speed

The daemon holds ONE persistent game; this MCP is a thin, LLM-friendly skin
over it. `launch` spawns the daemon as a detached process (so the game
survives across tool calls) and — crucially for the RE workflow — can
BOOTSTRAP to a known state via an input trace (e.g.
traces/new_game.seg.jsonl → INGAME) with the RNG pinned.

Patrician 3 is mouse-driven: the screen is LOGICAL 800×600 regardless of
window size, and every screenshot is that exact surface — so coordinates you
read off a screenshot are exactly the coordinates you click.

Registered as the `openmare` MCP (stdio) in .mcp.json, launched via a
GC-pinned raw python interpreter (NOT `nix develop -c python3`, whose devshell
banner corrupts the JSON-RPC stream).

Self-test without an MCP client:
    tools/openmare_mcp.py --selftest
"""
from __future__ import annotations

import base64
import json
import socket
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CTRL = ROOT / "runs" / "probe" / "daemon.json"
DAEMON = ROOT / "tools" / "probe_daemon.py"


# ── daemon client ────────────────────────────────────────────────────────────
class DaemonError(RuntimeError):
    pass


def _port():
    if CTRL.exists():
        try:
            return int(json.loads(CTRL.read_text())["port"])
        except Exception as e:
            raise DaemonError(f"daemon.json unreadable: {e}") from e
    raise DaemonError("no daemon — call launch first (or start probe_daemon.py).")


def dsend(req, timeout=40.0):
    try:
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
    except (OSError, DaemonError) as e:
        raise DaemonError(f"daemon unreachable: {e}") from e
    return json.loads(buf.decode()) if buf else {"ok": False, "err": "no reply"}


def _daemon_alive():
    if not CTRL.exists():
        return False
    try:
        return bool(dsend({"cmd": "ping"}, timeout=5).get("alive"))
    except DaemonError:
        return False


def _text(s):
    return {"type": "text", "text": s}


# ── curated state formatting ─────────────────────────────────────────────────
def _fmt_state(v):
    lines = [
        f"screen={v.get('screen')}  frame={v.get('frame')}  "
        f"turbo={v.get('turbo')}  probe_active={v.get('probe_active')}",
        f"mouse=({v.get('mouse_x')},{v.get('mouse_y')})  "
        f"game_mode={v.get('game_mode')}  subscreen={v.get('subscreen')}",
    ]
    if v.get("gold") is not None or v.get("town_count") is not None:
        lines.append(
            f"world: gold={v.get('gold')} tick={v.get('tick')} "
            f"day_abs={v.get('day_abs')} day_of_year={v.get('day_of_year')} "
            f"week_phase={v.get('week_phase')}")
        lines.append(
            f"  towns={v.get('town_count')} offices={v.get('office_count')} "
            f"merchants={v.get('merchant_count')}")
    return "\n".join(lines)


# ── tool implementations ─────────────────────────────────────────────────────
def tool_launch(args):
    if _daemon_alive():
        st = dsend({"cmd": "status"}).get("status", {})
        return [_text("A game is already running (daemon alive). "
                      f"frame={st.get('frame')} anchor={st.get('anchor')}. "
                      "Call quit first to relaunch.")]
    nix_cmd = ["nix", "develop", str(ROOT), "--command",
               "python3", str(DAEMON)]
    if args.get("view"):
        nix_cmd.append("--view")
    if args.get("realtime"):
        nix_cmd.append("--realtime")
    if args.get("audio"):
        nix_cmd.append("--audio")
    if args.get("interactive"):
        nix_cmd.append("--interactive")
    if args.get("rng_seed") is not None:
        nix_cmd += ["--rng-seed", str(args["rng_seed"])]
    if args.get("trace"):
        tp = Path(args["trace"])
        if not tp.is_absolute():
            tp = ROOT / tp
        nix_cmd += ["--trace", str(tp)]
    logf = ROOT / "runs" / "probe" / "daemon.boot.log"
    logf.parent.mkdir(parents=True, exist_ok=True)
    lf = open(logf, "w")
    try:
        CTRL.unlink()
    except FileNotFoundError:
        pass
    subprocess.Popen(nix_cmd, cwd=str(ROOT), stdout=lf,
                     stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                     start_new_session=True)
    deadline = time.monotonic() + 120
    while time.monotonic() < deadline:
        if _daemon_alive():
            st = dsend({"cmd": "status"}).get("status", {})
            return [_text(
                "Game launched, daemon up.\n"
                f"frame={st.get('frame')} turbo={st.get('turbo')} "
                f"anchor={st.get('anchor')} replay={st.get('replay')}\n"
                "(If a bootstrap trace was given, watch game_status until "
                "replay.done, then the probe owns input.)")]
        time.sleep(1.0)
    tail = ""
    try:
        tail = "\n".join(logf.read_text().splitlines()[-15:])
    except Exception:
        pass
    return [_text(f"Launch timed out after 120s. daemon.boot.log tail:\n{tail}")]


def tool_game_status(_):
    if not _daemon_alive():
        return [_text("No game running. Call launch.")]
    r = dsend({"cmd": "status"})
    return [_text(json.dumps(r.get("status", {}), indent=2))]


def tool_game_state(_):
    r = dsend({"cmd": "state"})
    if not r.get("ok"):
        return [_text(f"state failed: {r.get('err')}")]
    return [_text(_fmt_state(r["vals"]))]


def tool_screenshot(args):
    r = dsend({"cmd": "shot", "path": args.get("path")}, timeout=30)
    if not r.get("ok"):
        return [_text(f"screenshot FAILED: {r.get('err')}")]
    out = [_text(f"frame {r.get('frame_idx')} ({r['w']}×{r['h']}) → {r['path']}"
                 + (f"\nstate: {json.dumps(r['vals'])}" if r.get("vals") else ""))]
    if args.get("inline", True):
        try:
            data = base64.b64encode(Path(r["path"]).read_bytes()).decode()
            out.append({"type": "image", "data": data, "mimeType": "image/png"})
        except Exception as e:
            out.append(_text(f"(inline image failed: {e})"))
    return out


def tool_click(args):
    r = dsend({"cmd": "click", "x": args["x"], "y": args["y"],
               "button": args.get("button", "left"),
               "double": args.get("double", False),
               "gap": args.get("gap")})
    return [_text(json.dumps(r))]


def tool_move(args):
    return [_text(json.dumps(dsend({"cmd": "move", "x": args["x"],
                                    "y": args["y"], "gap": args.get("gap")})))]


def tool_drag(args):
    r = dsend({"cmd": "drag", "x0": args["x0"], "y0": args["y0"],
               "x1": args["x1"], "y1": args["y1"],
               "button": args.get("button", "left"),
               "steps": args.get("steps", 8)})
    return [_text(json.dumps(r))]


def tool_wheel(args):
    r = dsend({"cmd": "wheel", "x": args["x"], "y": args["y"],
               "clicks": args.get("clicks", 1)})
    return [_text(json.dumps(r))]


def tool_key(args):
    return [_text(json.dumps(dsend({"cmd": "key", "key": args["key"],
                                    "char": args.get("char")})))]


def tool_text(args):
    return [_text(json.dumps(dsend({"cmd": "text", "text": args["text"]})))]


def tool_esc(_):
    return [_text(json.dumps(dsend({"cmd": "esc"})))]


def tool_wait(args):
    return [_text(json.dumps(dsend({"cmd": "sleep",
                                    "ms": int(args.get("ms", 500))})))]


def tool_read_memory(args):
    va = args["va"]
    r = dsend({"cmd": "read", "va": va, "type": args.get("type", "i32")})
    return [_text(json.dumps(r))]


def tool_read_bytes(args):
    r = dsend({"cmd": "read_bytes", "va": args["va"], "len": args["len"]})
    return [_text(json.dumps(r))]


def tool_read_chain(args):
    r = dsend({"cmd": "read_chain", "va": args["va"],
               "offsets": args.get("offsets", []),
               "type": args.get("type", "i32"), "len": args.get("len", 0)})
    return [_text(json.dumps(r))]


def tool_poke_memory(args):
    req = {"cmd": "poke", "va": args["va"]}
    if "bytes" in args:
        req["bytes"] = args["bytes"]
    else:
        req["type"] = args.get("type", "i32")
        req["val"] = args["val"]
    return [_text(json.dumps(dsend(req)))]


def tool_call_function(args):
    req = {"cmd": "callq", "va": args["va"], "args": args.get("args", []),
           "argt": args.get("argt", []), "ret": args.get("ret", "int32"),
           "abi": args.get("abi", "mscdecl"),
           "timeout": args.get("timeout", 5.0)}
    return [_text(json.dumps(dsend(req)))]


def tool_set_gold(args):
    return [_text(json.dumps(dsend({"cmd": "setgold", "gold": args["gold"],
                                    "merchant": args.get("merchant", -1)})))]


def tool_set_sim_speed(args):
    return [_text(json.dumps(dsend({"cmd": "mspertick", "ms": args["ms"]})))]


def tool_submit_op(args):
    words = args.get("words")
    if not words:
        # friendly form: opcode + up to four dwords → the raw 5-dword record
        words = [args.get("opcode", 0), args.get("w1", 0), args.get("w2", 0),
                 args.get("w3", 0), args.get("w4", 0)]
    r = dsend({"cmd": "submit_op", "words": words,
               "timeout": args.get("timeout", 5.0)})
    return [_text(json.dumps(r))]


def tool_trade(args):
    req = {"cmd": "trade",
           "via": args.get("via", "ship"), "side": args.get("side", "buy"),
           "good": args.get("good", 0), "amount": args.get("amount", 0),
           "partner": args.get("partner", 0), "town": args.get("town", 0),
           "timeout": args.get("timeout", 5.0)}
    if args.get("owner") is not None:
        req["owner"] = args["owner"]
    return [_text(json.dumps(dsend(req)))]


def tool_op_trace(args):
    r = dsend({"cmd": "op_trace", "clear": bool(args.get("clear"))})
    return [_text(json.dumps(r.get("trace", r), indent=2))]


def tool_anchors(args):
    r = dsend({"cmd": "anchors", "clear": bool(args.get("clear"))})
    evs = r.get("anchors", [])
    return [_text(json.dumps(evs, indent=2) if evs else
                  "(no anchors captured yet)")]


def tool_set_interactive(args):
    on = bool(args["enabled"])
    r = dsend({"cmd": "input", "active": not on})   # probe_active = not human
    return [_text(json.dumps(r))]


def tool_set_turbo(args):
    return [_text(json.dumps(dsend({"cmd": "turbo", "on": bool(args["on"])})))]


def tool_quit(_):
    if not _daemon_alive():
        return [_text("No game running.")]
    dsend({"cmd": "quit"})
    return [_text("Game + daemon shut down.")]


# ── tool registry ────────────────────────────────────────────────────────────
VA_DESC = ("Ghidra VA (preferred ImageBase 0x400000), int or '0x…' string. "
           "GAME_WORLD=0x6de4a0 (quirk #57).")
TOOLS = [
    ("launch", "Start the game: spawn the live-probe daemon (detached, "
     "survives across calls). Runs HIDDEN + turbo + muted by default; the "
     "probe owns input. Optionally BOOTSTRAP to a known state via an input "
     "trace — traces/new_game.seg.jsonl reaches INGAME (new game, Hamburg "
     "merchant) deterministically with rng_seed=19937.",
     {"type": "object", "properties": {
         "view": {"type": "boolean", "description": "show the game window on the Windows host (default hidden)"},
         "realtime": {"type": "boolean", "description": "run at 1× instead of turbo"},
         "audio": {"type": "boolean", "description": "leave audio on (default silenced)"},
         "interactive": {"type": "boolean", "description": "leave input to the human at boot"},
         "rng_seed": {"type": ["integer", "string", "null"], "description": "pin CRT srand (e.g. 19937) for deterministic replays"},
         "trace": {"type": "string", "description": "bootstrap input trace, e.g. traces/new_game.seg.jsonl"}}},
     tool_launch),
    ("game_status", "Daemon/agent status: frame, anchor (MAIN_MENU/SUBSCREEN/"
     "INGAME), turbo, input lock, op queue depth, bootstrap replay progress.",
     {"type": "object", "properties": {}}, tool_game_status),
    ("game_state", "Curated live game state: screen, frame, mouse, and once "
     "in-game: tick/day, gold, town/office/merchant counts, sim speed.",
     {"type": "object", "properties": {}}, tool_game_state),
    ("screenshot", "Capture the current frame via the engine's own 800×600 "
     "BMP grab (pixel-exact logical surface — coordinates you see are "
     "coordinates you click) and inline it as PNG.",
     {"type": "object", "properties": {
         "path": {"type": "string"},
         "inline": {"type": "boolean", "description": "embed the image (default true)"}}},
     tool_screenshot),
    ("click", "Move the logical cursor to (x,y) and click. 800×600 logical "
     "space, matching screenshots 1:1. Drives the exact engine input path a "
     "real mouse does (cursor globals + WM_*BUTTON messages).",
     {"type": "object", "properties": {
         "x": {"type": "integer"}, "y": {"type": "integer"},
         "button": {"type": "string", "enum": ["left", "right", "middle"]},
         "double": {"type": "boolean", "description": "send a double-click (enter towns etc.)"},
         "gap": {"type": "integer", "description": "frames between sub-events (default 2)"}},
      "required": ["x", "y"]}, tool_click),
    ("move", "Move the logical cursor to (x,y) without clicking (hover — "
     "tooltips, hit-test probing).",
     {"type": "object", "properties": {
         "x": {"type": "integer"}, "y": {"type": "integer"},
         "gap": {"type": "integer"}}, "required": ["x", "y"]}, tool_move),
    ("drag", "Press at (x0,y0), drag to (x1,y1), release (map scrolling, "
     "sliders).",
     {"type": "object", "properties": {
         "x0": {"type": "integer"}, "y0": {"type": "integer"},
         "x1": {"type": "integer"}, "y1": {"type": "integer"},
         "button": {"type": "string"}, "steps": {"type": "integer"}},
      "required": ["x0", "y0", "x1", "y1"]}, tool_drag),
    ("wheel", "Mouse wheel at (x,y); clicks>0 scrolls up/zooms in, <0 down/out.",
     {"type": "object", "properties": {
         "x": {"type": "integer"}, "y": {"type": "integer"},
         "clicks": {"type": "integer"}}, "required": ["x", "y"]}, tool_wheel),
    ("key", "Press a key: a VK name (esc/enter/space/f1..f12/up/down/…), a "
     "single character, or a VK code. Single chars also deliver WM_CHAR "
     "(text fields).",
     {"type": "object", "properties": {
         "key": {"type": ["string", "integer"]},
         "char": {"type": ["integer", "null"], "description": "explicit WM_CHAR code"}},
      "required": ["key"]}, tool_key),
    ("text", "Type a string into the focused text field (WM_CHAR per char — "
     "save names, merchant name).",
     {"type": "object", "properties": {"text": {"type": "string"}},
      "required": ["text"]}, tool_text),
    ("esc", "Press ESC (back out of screens/menus).",
     {"type": "object", "properties": {}}, tool_esc),
    ("wait", "Let the game run for a wall-clock interval (ms). Use between "
     "actions so screens/animations/the sim advance before you screenshot. "
     "Under turbo, sim time advances much faster than wall time.",
     {"type": "object", "properties": {"ms": {"type": "integer"}}}, tool_wait),
    ("anchors", "Screen-state transitions captured since launch "
     "(MAIN_MENU/SUBSCREEN/INGAME with frames) — the raw material for "
     "setting up deterministic traces. clear=true to drain.",
     {"type": "object", "properties": {"clear": {"type": "boolean"}}},
     tool_anchors),
    ("set_interactive", "enabled=true hands game input to the HUMAN at the "
     "Windows machine (also drops to 1× so it's playable); false re-locks "
     "input to the probe (and restores turbo).",
     {"type": "object", "properties": {"enabled": {"type": "boolean"}},
      "required": ["enabled"]}, tool_set_interactive),
    ("set_turbo", "Toggle turbo fast-forward at runtime (on=true fast, "
     "on=false 1×).",
     {"type": "object", "properties": {"on": {"type": "boolean"}},
      "required": ["on"]}, tool_set_turbo),
    ("read_memory", "ADVANCED: read a typed value at a game VA. " + VA_DESC,
     {"type": "object", "properties": {
         "va": {"type": ["integer", "string"]},
         "type": {"type": "string", "description": "u8/i8/u16/i16/u32/i32/f32/f64/ptr"}},
      "required": ["va"]}, tool_read_memory),
    ("read_bytes", "ADVANCED: read N raw bytes at a game VA (hex dump). "
     + VA_DESC,
     {"type": "object", "properties": {
         "va": {"type": ["integer", "string"]}, "len": {"type": "integer"}},
      "required": ["va", "len"]}, tool_read_bytes),
    ("read_chain", "ADVANCED: pointer-chase — read ptr at va, add offset, "
     "repeat per offsets[]; read the final value (type) or len bytes "
     "(type='bytes'). For heap objects behind globals (GAME_WORLD arrays: "
     "towns +0x68 stride 0x9f8, offices +0x74 stride 0x44c, merchants +0x78 "
     "stride 0x650 with gold at +0).",
     {"type": "object", "properties": {
         "va": {"type": ["integer", "string"]},
         "offsets": {"type": "array", "items": {"type": ["integer", "string"]}},
         "type": {"type": "string"}, "len": {"type": "integer"}},
      "required": ["va", "offsets"]}, tool_read_chain),
    ("poke_memory", "ADVANCED: write a typed value (or raw bytes[]) to a "
     "game VA. " + VA_DESC,
     {"type": "object", "properties": {
         "va": {"type": ["integer", "string"]}, "type": {"type": "string"},
         "val": {"type": "number"}, "bytes": {"type": "array"}},
      "required": ["va"]}, tool_poke_memory),
    ("call_function", "ADVANCED: call a game function on the ENGINE thread "
     "(safe — runs at the pre-pump frame point, never races the sim). "
     "va + args[] + argt[] (frida types; 'pointer' args accept VAs or "
     "'0x…' absolute strings) + ret + abi (mscdecl/stdcall/thiscall/"
     "fastcall). For __thiscall pass `this` as the first arg with "
     "abi='thiscall'.",
     {"type": "object", "properties": {
         "va": {"type": ["integer", "string"]}, "args": {"type": "array"},
         "argt": {"type": "array"}, "ret": {"type": "string"},
         "abi": {"type": "string"}, "timeout": {"type": "number"}},
      "required": ["va"]}, tool_call_function),
    ("set_gold", "CHEAT: set a merchant's gold. Default (merchant omitted) = the "
     "human PLAYER (DAT_006dfc14, NOT merchant 0 — that's an AI competitor). "
     "World must be built (INGAME).",
     {"type": "object", "properties": {
         "gold": {"type": "integer"}, "merchant": {"type": "integer"}},
      "required": ["gold"]}, tool_set_gold),
    ("set_sim_speed", "CHEAT: set the in-game ms-per-tick (default 2; lower "
     "= faster sim per wall ms; 256 ticks per game day). Combine with "
     "set_turbo for maximum warp.",
     {"type": "object", "properties": {"ms": {"type": "integer"}},
      "required": ["ms"]}, tool_set_sim_speed),
    ("submit_op", "ADVANCED/MUTATING: submit one synced-Operation record — the "
     "universal 'do a thing' transport. Every gameplay mutation (trade, ship "
     "order, town/merchant poke, …) is a 0x14-byte record [opcode, w1, w2, w3, "
     "w4]; the engine dispatches it through FUN_00535760 on the next world "
     "step (no UI/clicking needed). Pass words[] (raw dwords) OR opcode+w1..w4. "
     "Opcode catalog + field layouts: docs/findings/engine-actions.md, "
     "src/op_queue.h. E.g. {opcode:0x27, w1:town, w2:dcoffers, w3:d+0x30, "
     "w4:d+0x34} adds to a town record; 0x02=ship buy, 0x59=office buy. "
     "Confirm arrival with op_trace.",
     {"type": "object", "properties": {
         "words": {"type": "array", "items": {"type": ["integer", "string"]},
                   "description": "raw record [opcode, w1, w2, w3, w4]"},
         "opcode": {"type": "integer"}, "w1": {"type": "integer"},
         "w2": {"type": "integer"}, "w3": {"type": "integer"},
         "w4": {"type": "integer"}, "timeout": {"type": "number"}}},
     tool_submit_op),
    ("trade", "MUTATING: do a trade by NAME — the thin wrapper over submit_op "
     "that packs the trade-family record and submits it (no UI). via ∈ "
     "{ship,convoy,office}; side ∈ {buy,sell}; good = 0..19 or a name "
     "(grain,beer,skins,…); amount = INTERNAL units (barrel=200, load=2000); "
     "partner = ship id / convoy id / office-owning merchant id (per via); "
     "town = market town; owner = acting merchant (convoy only, defaults to the "
     "player). The six opcodes drive the PORTED handlers, so a live trade "
     "cross-checks src/trade_op.c vs retail. Read town/office stock + merchant "
     "gold before & after (+ op_trace) to see the deltas. e.g. "
     "{via:office, side:buy, good:beer, amount:200, partner:36, town:0}.",
     {"type": "object", "properties": {
         "via": {"type": "string", "enum": ["ship", "convoy", "office"]},
         "side": {"type": "string", "enum": ["buy", "sell"]},
         "good": {"type": ["integer", "string"]},
         "amount": {"type": "integer"},
         "partner": {"type": "integer"}, "owner": {"type": "integer"},
         "town": {"type": "integer"}, "timeout": {"type": "number"}},
      "required": ["via", "side", "good", "amount", "partner", "town"]},
     tool_trade),
    ("op_trace", "ADVANCED: read the op-dispatch observer — proves a submitted "
     "opcode reached the action switch FUN_00535760. counts = per-opcode "
     "dispatch totals since arm (dispositive); recent = the last executed op "
     "records. clear=true resets. Armed automatically on the first submit_op.",
     {"type": "object", "properties": {"clear": {"type": "boolean"}}},
     tool_op_trace),
    ("quit", "Shut down the game + daemon.",
     {"type": "object", "properties": {}}, tool_quit),
]
HANDLERS = {name: fn for name, _d, _s, fn in TOOLS}


# ── MCP JSON-RPC (stdio, newline-delimited) ──────────────────────────────────
def _log(msg):
    print(f"[openmare-mcp] {msg}", file=sys.stderr, flush=True)


def handle(msg):
    mid = msg.get("id")
    method = msg.get("method")
    if method == "initialize":
        return {"jsonrpc": "2.0", "id": mid, "result": {
            "protocolVersion": msg.get("params", {}).get("protocolVersion",
                                                         "2024-11-05"),
            "capabilities": {"tools": {}},
            "serverInfo": {"name": "openmare", "version": "0.1.0"}}}
    if method in ("notifications/initialized", "initialized"):
        return None
    if method == "ping":
        return {"jsonrpc": "2.0", "id": mid, "result": {}}
    if method == "tools/list":
        return {"jsonrpc": "2.0", "id": mid, "result": {
            "tools": [{"name": n, "description": d, "inputSchema": s}
                      for n, d, s, _ in TOOLS]}}
    if method == "tools/call":
        params = msg.get("params", {})
        name = params.get("name")
        args = params.get("arguments", {}) or {}
        fn = HANDLERS.get(name)
        if not fn:
            return {"jsonrpc": "2.0", "id": mid,
                    "error": {"code": -32601, "message": f"no tool {name}"}}
        try:
            content = fn(args)
            return {"jsonrpc": "2.0", "id": mid, "result": {"content": content}}
        except DaemonError as e:
            return {"jsonrpc": "2.0", "id": mid, "result": {
                "content": [_text(f"GAME NOT REACHABLE: {e}")],
                "isError": True}}
        except Exception as e:  # noqa: BLE001
            return {"jsonrpc": "2.0", "id": mid, "result": {
                "content": [_text(f"tool error: {e!r}")], "isError": True}}
    if mid is not None:
        return {"jsonrpc": "2.0", "id": mid,
                "error": {"code": -32601, "message": f"unknown method {method}"}}
    return None


def serve_stdio():
    _log("ready (stdio); tools connect to the probe daemon on demand")
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            msg = json.loads(line)
        except json.JSONDecodeError:
            continue
        resp = handle(msg)
        if resp is not None:
            sys.stdout.write(json.dumps(resp) + "\n")
            sys.stdout.flush()


def selftest():
    for req in [
        {"jsonrpc": "2.0", "id": 1, "method": "initialize",
         "params": {"protocolVersion": "2024-11-05"}},
        {"jsonrpc": "2.0", "id": 2, "method": "tools/list"},
        {"jsonrpc": "2.0", "id": 3, "method": "tools/call",
         "params": {"name": "game_status", "arguments": {}}},
    ]:
        resp = handle(req)
        print(f"\n>>> {req.get('method')} {req.get('params', {}).get('name', '')}")
        if resp and "result" in resp:
            res = resp["result"]
            if "content" in res:
                for c in res["content"]:
                    if c.get("type") == "text":
                        print(c["text"])
                    else:
                        print(f"[{c.get('type')} content]")
            elif "tools" in res:
                print("tools:", ", ".join(t["name"] for t in res["tools"]))
        elif resp:
            print(resp)


if __name__ == "__main__":
    if "--selftest" in sys.argv:
        selftest()
    else:
        serve_stdio()
