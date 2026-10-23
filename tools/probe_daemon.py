#!/usr/bin/env python3
# RETIRED 2026-10-23 (owner decision): retail-side truth now comes from rhost — retail running inside our own process, hidden + deterministic (tools/rhost/README.md, docs/audits/2026-10-23-rhost-methodology.md). Kept for reference only; don't extend or run it for new work.
"""Live-probe daemon for retail Patrician 3 — the persistent interactive
session behind the openmare MCP server (tools/openmare_mcp.py).

Spawns + attaches to retail ONCE (via the remote frida-server, default
cutestation.soy:27042) and keeps the frida session alive, so game state
persists across many commands (unlike frida_capture, which spawns/reaps per
run). Drives the live game via the agent's probe RPC surface
(tools/frida/openmare-agent.js "live-probe layer"): mouse move/click/drag
through the SAME var_mouse_x/y-poke + Send/PostMessage path the proven trace
replay uses, keyboard, on-demand screenshots (the engine's own BMP grab),
typed memory reads/pokes, and engine-thread function calls. Optionally
bootstraps to a known state with an input trace first (e.g.
traces/new_game.seg.jsonl → INGAME), then hands control to the probe.

    # boot to the main menu, turbo, hidden window:
    nix develop --command python3 tools/probe_daemon.py &
    # boot INTO the game world via the proven new-game trace:
    nix develop --command python3 tools/probe_daemon.py \
        --trace traces/new_game.seg.jsonl --rng-seed 19937 &

Commands are line-delimited JSON over 127.0.0.1:<port> (control file
runs/probe/daemon.json). Mirrors openrecet's tools/probe_daemon.py, adapted
to Patrician 3's mouse-driven input model.

CAUTION: the game runs from the real GOG install (vendor/original →
/mnt/c/GOG Games/Patrician 3). There is no save sandbox yet — avoid driving
the in-game SAVE dialog onto slots you care about.
"""
from __future__ import annotations

import argparse
import json
import socket
import threading
import time
from pathlib import Path

# Reuse frida_capture's bootstrap (frida-server autostart, path xlate, consts).
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
import frida  # noqa: E402
import frida_capture as fc  # noqa: E402

ROOT = fc.ROOT
CONTROL_JSON = ROOT / "runs" / "probe" / "daemon.json"   # client auto-discovery

# Windows virtual-key names for the `key` command.
VK = {
    "esc": 0x1B, "enter": 0x0D, "space": 0x20, "tab": 0x09, "backspace": 0x08,
    "up": 0x26, "down": 0x28, "left": 0x25, "right": 0x27,
    "pgup": 0x21, "pgdn": 0x22, "home": 0x24, "end": 0x23, "del": 0x2E,
    "f1": 0x70, "f2": 0x71, "f3": 0x72, "f4": 0x73, "f5": 0x74, "f6": 0x75,
    "f7": 0x76, "f8": 0x77, "f9": 0x78, "f10": 0x79, "f11": 0x7A, "f12": 0x7B,
    "plus": 0xBB, "minus": 0xBD, "0": 0x30, "1": 0x31, "2": 0x32, "3": 0x33,
    "4": 0x34, "5": 0x35, "6": 0x36, "7": 0x37, "8": 0x38, "9": 0x39,
}

# DAT_006dfc14 (u8) — the local human player's merchant index (quirk: NOT 0;
# merchant 0 is an AI competitor). Used to default the convoy trade's `owner`.
PROBE_PLAYER_IDX_VA = 0x6dfc14

# The 20 tradeable goods (economy.h / findings/trade-window.md): id -> name.
GOODS = [
    "grain", "meat", "fish", "beer", "salt", "honey", "spices", "wine",
    "cloth", "skins", "whale_oil", "timber", "iron_goods", "leather", "wool",
    "pitch", "pig_iron", "hemp", "pottery", "bricks",
]
GOOD_ID = {name: i for i, name in enumerate(GOODS)}
GOOD_ID.update({"whaleoil": 10, "irongoods": 12, "pigiron": 16})   # spaceless aliases

# The six trade-family opcodes by (via, side) — the FUN_00535760 cases the
# ported handlers in src/trade_op.c cover (op_queue.h OP_SHIP/CONVOY/OFFICE_*;
# docs/findings/engine-actions.md). ship/office ignore `owner`; convoy reads it.
TRADE_OPCODE = {
    ("ship",   "sell"): 0x01, ("ship",   "buy"): 0x02,
    ("convoy", "sell"): 0x19, ("convoy", "buy"): 0x1a,
    ("office", "sell"): 0x58, ("office", "buy"): 0x59,
}


def _good_id(g):
    """Resolve a good to its 0..19 id — accepts an int, a name, or a hex/dec
    string."""
    if isinstance(g, int):
        return g
    s = str(g).strip().lower().replace(" ", "_")
    if s in GOOD_ID:
        return GOOD_ID[s]
    return int(s, 0)   # raises ValueError on a bad token — caller reports it


def op_make_trade(opcode, amount, good, partner, owner, town):
    """Pack a trade-family synced-Operation record into the 5-dword form the
    submit primitive wants: [opcode, w1, w2, w3, w4].

    This mirrors src/op_queue.c op_make_trade exactly — the layout EVERY trade
    handler reads (verified against FUN_00537340/00537450 ship, FUN_00539300
    convoy, FUN_0053d2b0/0053d3c0 office): amount@+4, good@+8, partner@+0xa,
    owner@+0xc, town@+0xe. `partner` is the ship id / convoy id / office-owning
    merchant id (per the opcode); `owner` is the acting merchant, read only by
    the convoy ops.
    """
    w1 = amount & 0xffffffff
    w2 = ((good & 0xffff) | ((partner & 0xffff) << 16)) & 0xffffffff
    w3 = ((owner & 0xffff) | ((town & 0xffff) << 16)) & 0xffffffff
    return [opcode & 0xffffffff, w1, w2, w3, 0]


def load_trace_ops(path: Path):
    """Parse an input trace JSONL into (flat_rows, seg_ops) — the same two
    shapes frida_capture hands the agent (flat absolute-frame trace vs
    anchor-gated segtrace, detected by content)."""
    recs = []
    is_seg = False
    for raw in path.read_text().splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        rec = json.loads(line)
        recs.append(rec)
        if isinstance(rec, dict) and isinstance(rec.get("wait"), str):
            is_seg = True
    flat, seg = [], []
    for rec in recs:
        if is_seg and isinstance(rec.get("wait"), str):
            seg.append({"wait": str(rec["wait"])})
            continue
        msg = rec.get("msg")
        if not isinstance(msg, int) or msg <= 0:
            continue
        row = {"frame": int(rec.get("frame", 0)), "msg": int(msg),
               "wparam": int(rec.get("wparam", 0)) & 0xffffffff,
               "lparam": int(rec.get("lparam", 0)) & 0xffffffff,
               "msg_name": str(rec.get("msg_name", ""))}
        (seg if is_seg else flat).append(row)
    if not is_seg:
        flat.sort(key=lambda r: r["frame"])
    return flat, seg


class ProbeDaemon:
    def __init__(self, args):
        self.args = args
        self.run_dir = ROOT / "runs" / "probe" / (args.run_id or "session")
        (self.run_dir / "shots").mkdir(parents=True, exist_ok=True)
        self.log = (self.run_dir / "daemon.log").open("w", buffering=1)
        self.device = None
        self.pid = None
        self.session = None
        self.script = None
        self._stop = threading.Event()
        self._shot_seq = 0
        self._shot_lock = threading.Lock()
        self._call_results = {}
        self._call_evt = threading.Event()
        self._anchors = []
        self._anchor_lock = threading.Lock()
        self._last_frame = 0
        self.grabs_dir = Path(args.cwd).resolve() / "grabs"

    def _logline(self, s: str):
        self.log.write(s + "\n")

    # ── frida message pump ─────────────────────────────────────────────────
    def _on_message(self, message, data):
        if message.get("type") == "error":
            self._logline(f"[frida-error] {message.get('description', '')}")
            return
        if message.get("type") != "send":
            return
        p = message.get("payload") or {}
        kind = p.get("kind")
        if kind == "frame_tick":
            self._last_frame = p.get("frame", 0)
            return
        if kind == "call_result":
            self._call_results[p.get("id")] = p
            self._call_evt.set()
            return
        if kind == "anchor":
            with self._anchor_lock:
                self._anchors.append(p)
            self._logline(f"[anchor] {json.dumps(p)}")
            return
        if kind in ("log", "error"):
            self._logline(f"[agent:{kind}] {p.get('where', '')} "
                          f"{p.get('msg', '')}")
            return
        if kind in ("probe_op", "screenshot_triggered", "input_seg_open",
                    "engine_shutdown", "rng_seed_pinned", "input_forced"):
            self._logline(f"[{kind}] {json.dumps(p)}")

    # ── lifecycle ──────────────────────────────────────────────────────────
    def start(self):
        a = self.args
        if not fc.ensure_frida_server(a.remote, fc.DEFAULT_FRIDA_SERVER_EXE):
            raise SystemExit(f"frida-server unreachable at {a.remote}")
        exe = Path(a.exe).resolve()
        cwd = Path(a.cwd).resolve()
        # /nointro skips Intro_*.bik / Trailer.bik playback. Bink intros run
        # in a SEPARATE process (binkplay.exe) that our window-hide hooks
        # can't catch, so without this they play FULLSCREEN on the host's
        # real monitor before the menu. The harness always wants it skipped
        # (mirrors frida_capture's default). --exe-arg overrides/extends.
        argv = [fc.wslpath_w(exe)] + list(a.exe_arg)
        win_cwd = fc.wslpath_w(cwd)
        self.device = frida.get_device_manager().add_remote_device(a.remote)
        # Reap any stray retail (a prior daemon that died without device.kill).
        try:
            for pr in self.device.enumerate_processes():
                if pr.name.lower() == exe.name.lower():
                    self._logline(f"[reap] killing stray {pr.name} pid={pr.pid}")
                    try:
                        self.device.kill(pr.pid)
                    except Exception:
                        pass
            time.sleep(0.5)
        except Exception as e:
            self._logline(f"[reap] enumerate failed: {e!r}")

        flat, seg = [], []
        if a.trace:
            tp = Path(a.trace)
            if not tp.is_absolute():
                tp = ROOT / tp
            flat, seg = load_trace_ops(tp.resolve())
            self._logline(f"[trace] {len(flat)} flat rows, {len(seg)} seg ops "
                          f"from {tp}")

        self._logline(f"[spawn] {argv} cwd={win_cwd}")
        self.pid = self.device.spawn(argv, cwd=win_cwd)
        self.session = self.device.attach(self.pid)
        self.script = self.session.create_script(fc.AGENT_JS.read_text())
        self.script.on("message", self._on_message)
        self.script.load()

        bootstrapping = bool(flat or seg)
        init_cfg = {
            "module_name": exe.name,
            "probe_mode": True,
            # Probe owns input from boot unless a human seat was requested.
            "probe_active": not a.interactive,
            # Window: hidden by default (screenshots via the engine grab);
            # --view shows it on the Windows host.
            "hide_window": not a.view,
            "force_windowed": True,
            "silent_audio": not a.audio,
            "turbo": not a.realtime,
            "turbo_step_ms": int(a.turbo_step_ms),
            "anchor_trace": True,
            # Bootstrap trace (flat or anchor-gated) — the proven replay path.
            "input_trace": flat,
            "input_segtrace": seg,
            "force_input": bootstrapping,
            "suppress_real_input": not a.interactive,
            "rng_seed": (int(a.rng_seed, 0) & 0xffffffff
                         if a.rng_seed is not None else None),
            "max_frames": 0,
        }
        self.script.exports_sync.init(init_cfg)
        self.device.resume(self.pid)
        self._logline(f"[ready] pid={self.pid} view={a.view} "
                      f"turbo={not a.realtime} trace={a.trace}")

    def _heartbeat_ok(self):
        try:
            self.script.exports_sync.probe_status()
            return True
        except Exception:
            return False

    def stop(self):
        self._stop.set()
        try:
            if self.pid is not None:
                self.device.kill(self.pid)
        except Exception:
            pass

    # ── screenshot (engine BMP grab → PNG) ──────────────────────────────────
    def _shot(self, path=None, timeout=8.0):
        with self._shot_lock:
            before = fc._snapshot_grabs(self.grabs_dir)
            try:
                frame = self.script.exports_sync.probe_shot(None)
            except Exception as e:
                return {"ok": False, "err": f"probe_shot rpc failed: {e!r}"}
            deadline = time.monotonic() + timeout
            new_paths = []
            while time.monotonic() < deadline:
                if self.grabs_dir.exists():
                    new_paths = [p for p in self.grabs_dir.iterdir()
                                 if p.suffix.lower() == ".bmp"
                                 and p not in before]
                    if new_paths:
                        # Give the engine a beat to finish the write (9p mount).
                        time.sleep(0.3)
                        break
                time.sleep(0.15)
            if not new_paths:
                return {"ok": False,
                        "err": "engine wrote no grab (is it presenting?)",
                        "frame": frame}
            src = sorted(new_paths, key=fc._grab_sort_key)[-1]
            if path:
                out = Path(path)
            else:
                self._shot_seq += 1
                out = self.run_dir / "shots" / f"shot_{self._shot_seq:04d}.png"
            out.parent.mkdir(parents=True, exist_ok=True)
            try:
                from PIL import Image
                img = Image.open(src)
                img.save(out)
                w, h = img.size
                src.unlink()   # keep grabs/ clean for the next diff
            except Exception as e:
                return {"ok": False, "err": f"BMP convert failed: {e!r}",
                        "src": str(src)}
            try:
                vals = self.script.exports_sync.probe_state()
            except Exception:
                vals = None
            return {"ok": True, "path": str(out), "w": w, "h": h,
                    "frame_idx": frame, "vals": vals}

    # ── engine-thread call ──────────────────────────────────────────────────
    def _await_call(self, cid, timeout):
        """Block until the agent reports the engine-thread call `cid` finished
        (call_result message), or timeout. Shared by _callq and submit_op."""
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if cid in self._call_results:
                r = self._call_results.pop(cid)
                return {"ok": r.get("err") is None, "ret": r.get("ret"),
                        "err": r.get("err"), "id": cid, "frame": r.get("frame")}
            self._call_evt.wait(0.2)
            self._call_evt.clear()
        return {"ok": False, "err": "call timed out (engine not ticking?)",
                "id": cid}

    def _callq(self, va, args, argt, ret, abi, timeout):
        self._call_evt.clear()
        cid = self.script.exports_sync.probe_enqueue_call(
            va, args or [], argt or [], ret or "int32", abi or "mscdecl")
        return self._await_call(cid, timeout)

    def _submit_words(self, words, timeout):
        """Submit a raw 5-dword synced-Operation record and wait for the submit
        call to drain (the gameplay effect materialises a few frames later —
        read state / op_trace to observe it). Shared by the submit_op and trade
        commands."""
        x = self.script.exports_sync
        self._call_evt.clear()
        sub = x.probe_submit_op(words)
        r = self._await_call(sub["id"], timeout)
        return {"ok": r["ok"], "id": sub["id"], "opcode": sub["opcode"],
                "record": sub["record"], "buf": sub["buf"],
                "submit_err": r.get("err"), "frame": r.get("frame")}

    @staticmethod
    def _vk(spec):
        """Accept a VK int, a hex string, a single char, or a VK name."""
        if isinstance(spec, int):
            return spec
        s = str(spec)
        if s.lower() in VK:
            return VK[s.lower()]
        if s.startswith("0x"):
            return int(s, 16)
        if len(s) == 1:
            return ord(s.upper())
        raise ValueError(f"unknown key {spec!r} (known: {sorted(VK)})")

    # ── command dispatch ─────────────────────────────────────────────────────
    def dispatch(self, req: dict) -> dict:
        cmd = req.get("cmd")
        try:
            x = self.script.exports_sync
            if cmd == "ping":
                return {"ok": True, "pid": self.pid,
                        "alive": self._heartbeat_ok()}
            if cmd == "status":
                return {"ok": True, "status": x.probe_status(),
                        "run_dir": str(self.run_dir), "pid": self.pid}
            if cmd == "state":
                return {"ok": True, "vals": x.probe_state()}
            if cmd == "shot":
                return self._shot(req.get("path"))
            if cmd == "move":
                n = x.probe_move(int(req["x"]), int(req["y"]),
                                 req.get("gap"))
                return {"ok": True, "queued": n}
            if cmd == "click":
                n = x.probe_click(int(req["x"]), int(req["y"]),
                                  req.get("button", "left"),
                                  bool(req.get("double")), req.get("gap"))
                return {"ok": True, "queued": n}
            if cmd == "drag":
                n = x.probe_drag(int(req["x0"]), int(req["y0"]),
                                 int(req["x1"]), int(req["y1"]),
                                 req.get("button", "left"),
                                 int(req.get("steps", 8)), req.get("gap"))
                return {"ok": True, "queued": n}
            if cmd == "wheel":
                n = x.probe_wheel(int(req["x"]), int(req["y"]),
                                  int(req.get("clicks", 1)), req.get("gap"))
                return {"ok": True, "queued": n}
            if cmd == "key":
                vk = self._vk(req["key"])
                ch = req.get("char")
                if ch is None and isinstance(req["key"], str) \
                        and len(req["key"]) == 1:
                    ch = ord(req["key"])
                n = x.probe_key(vk, ch, req.get("gap"))
                return {"ok": True, "vk": vk, "queued": n}
            if cmd == "text":
                n = x.probe_text(str(req["text"]), req.get("gap"))
                return {"ok": True, "queued": n}
            if cmd == "esc":
                x.probe_key(VK["esc"], None, 2)
                return {"ok": True}
            if cmd == "release":
                return {"ok": True, "dropped": x.probe_release()}
            if cmd == "input":        # active=True → probe owns (human LOCKED)
                on = bool(req["active"])
                x.probe_activate(on)
                turbo = None
                if not req.get("keep_turbo"):
                    # Handing to the human → 1× so it's playable; re-locking
                    # to the probe → restore turbo.
                    turbo = x.probe_set_turbo(on)
                return {"ok": True, "probe_active": on,
                        "human_input": "locked" if on else "enabled",
                        "turbo": turbo}
            if cmd == "turbo":
                return {"ok": True, "turbo": x.probe_set_turbo(bool(req["on"]))}
            if cmd == "read":
                va = int(req["va"], 0) if isinstance(req["va"], str) else req["va"]
                return {"ok": True,
                        "val": x.probe_read(va, req.get("type", "i32"))}
            if cmd == "reads":
                return {"ok": True, "vals": x.probe_reads(req["specs"])}
            if cmd == "read_bytes":
                va = int(req["va"], 0) if isinstance(req["va"], str) else req["va"]
                raw = x.probe_read_bytes(va, int(req["len"]))
                return {"ok": True, "hex": bytes(raw).hex(),
                        "len": len(bytes(raw))}
            if cmd == "read_chain":
                va = int(req["va"], 0) if isinstance(req["va"], str) else req["va"]
                offs = [int(o, 0) if isinstance(o, str) else o
                        for o in req.get("offsets", [])]
                v = x.probe_read_chain(va, offs, req.get("type", "i32"),
                                       int(req.get("len", 0)))
                if isinstance(v, (bytes, bytearray)):
                    return {"ok": True, "hex": bytes(v).hex(),
                            "len": len(bytes(v))}
                return {"ok": True, "val": v}
            if cmd == "poke":
                va = int(req["va"], 0) if isinstance(req["va"], str) else req["va"]
                if "bytes" in req:
                    return {"ok": True,
                            "n": x.probe_poke_bytes(va, req["bytes"])}
                x.probe_poke(va, req.get("type", "i32"), req["val"])
                return {"ok": True}
            if cmd == "callq":
                va = int(req["va"], 0) if isinstance(req["va"], str) else req["va"]
                return self._callq(va, req.get("args", []), req.get("argt", []),
                                   req.get("ret", "int32"),
                                   req.get("abi", "mscdecl"),
                                   float(req.get("timeout", 5.0)))
            if cmd == "setgold":
                return {"ok": True,
                        "gold": x.probe_set_gold(int(req["gold"]),
                                                 int(req.get("merchant", -1)))}
            if cmd == "mspertick":
                return {"ok": True,
                        "ms_per_tick": x.probe_set_ms_per_tick(int(req["ms"]))}
            if cmd == "submit_op":
                # Submit a synced-Operation record (docs/findings/engine-actions
                # .md). words = up to 5 dwords [opcode, w1, w2, w3, w4]; the
                # engine dispatches it through FUN_00535760 on the next world
                # step. We wait for the submit call's result to confirm it ran
                # (the gameplay effect materialises a few frames later — read
                # state / op_trace to see it).
                words = req.get("words")
                if not isinstance(words, list) or not words:
                    return {"ok": False,
                            "err": "submit_op needs words: [opcode, w1..w4]"}
                words = [(int(w, 0) if isinstance(w, str) else int(w)) & 0xffffffff
                         for w in words]
                return self._submit_words(words, float(req.get("timeout", 5.0)))
            if cmd == "trade":
                # Semantic trade wrapper over submit_op: pack the trade-family
                # record (op_make_trade) and submit it. via ∈ {ship,convoy,
                # office}; side ∈ {buy,sell}; partner = ship id / convoy id /
                # office-owning merchant id (per via); owner = acting merchant
                # (convoy only — defaults to the player idx); town = market town;
                # amount = INTERNAL units (barrel/200; 1 load = 2000). The six
                # opcodes drive the PORTED handlers, so a live trade cross-checks
                # src/trade_op.c against retail.
                try:
                    via  = str(req.get("via", "ship")).lower()
                    side = str(req.get("side", "buy")).lower()
                    good = _good_id(req.get("good", 0))
                    amount = int(req.get("amount", 0))
                    partner = int(req.get("partner", 0))
                    town = int(req.get("town", 0))
                    owner = req.get("owner")
                    if owner is None:
                        owner = (x.probe_read(PROBE_PLAYER_IDX_VA, "u8")
                                 if via == "convoy" else 0)
                    owner = int(owner)
                except (ValueError, KeyError, TypeError) as e:
                    return {"ok": False, "err": f"trade: bad args ({e})"}
                if (via, side) not in TRADE_OPCODE:
                    return {"ok": False,
                            "err": ("trade: via must be ship|convoy|office and "
                                    f"side buy|sell (got {via!r}/{side!r})")}
                opcode = TRADE_OPCODE[(via, side)]
                words = op_make_trade(opcode, amount, good, partner, owner, town)
                out = self._submit_words(words, float(req.get("timeout", 5.0)))
                out.update({"via": via, "side": side, "good": good,
                            "amount": amount, "partner": partner,
                            "owner": owner, "town": town, "words": words})
                return out
            if cmd == "op_trace":
                return {"ok": True,
                        "trace": x.probe_op_trace(bool(req.get("clear")))}
            if cmd == "arm_observer":
                return {"ok": True, "observer": x.probe_arm_op_observer()}
            if cmd == "anchors":
                with self._anchor_lock:
                    evs = list(self._anchors)
                    if req.get("clear"):
                        self._anchors = []
                return {"ok": True, "anchors": evs}
            if cmd == "sleep":
                time.sleep(float(req.get("ms", 200)) / 1000.0)
                return {"ok": True, "frame": self._last_frame}
            if cmd == "quit":
                return {"ok": True, "bye": True}
            return {"ok": False, "err": f"unknown cmd {cmd!r}"}
        except Exception as e:
            self._logline(f"[dispatch] {cmd} failed: {e!r}")
            return {"ok": False, "err": repr(e)}

    def serve(self, port: int):
        srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        srv.bind(("127.0.0.1", port))
        srv.listen(4)
        port = srv.getsockname()[1]
        CONTROL_JSON.parent.mkdir(parents=True, exist_ok=True)
        CONTROL_JSON.write_text(json.dumps(
            {"port": port, "pid": self.pid, "run_dir": str(self.run_dir)}))
        self._logline(f"[serve] listening on 127.0.0.1:{port}")
        print(f"[probe_daemon] ready on 127.0.0.1:{port} (pid={self.pid}); "
              f"run_dir={self.run_dir}", flush=True)
        try:
            while not self._stop.is_set():
                conn, _ = srv.accept()
                with conn:
                    buf = b""
                    while not buf.endswith(b"\n"):
                        chunk = conn.recv(65536)
                        if not chunk:
                            break
                        buf += chunk
                    if not buf:
                        continue
                    try:
                        req = json.loads(buf.decode())
                    except Exception as e:
                        conn.sendall((json.dumps(
                            {"ok": False, "err": f"bad json: {e}"}) +
                            "\n").encode())
                        continue
                    reply = self.dispatch(req)
                    conn.sendall((json.dumps(reply) + "\n").encode())
                    if reply.get("bye"):
                        break
        finally:
            try:
                CONTROL_JSON.unlink()
            except Exception:
                pass
            self.stop()


def main():
    ap = argparse.ArgumentParser(
        description=__doc__.splitlines()[0],
        formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--remote", default=fc.DEFAULT_REMOTE)
    ap.add_argument("--exe", default=str(fc.RETAIL_EXE))
    ap.add_argument("--cwd", default=str(fc.ASSET_CWD))
    ap.add_argument("--port", type=int, default=27200)
    ap.add_argument("--run-id", default="session")
    ap.add_argument("--trace", default=None,
                    help="bootstrap input trace (flat or .seg.jsonl) to reach "
                         "a known state first, e.g. traces/new_game.seg.jsonl")
    ap.add_argument("--rng-seed", default=None,
                    help="pin CRT srand (hex ok, e.g. 19937) — deterministic "
                         "bootstrap replays need this")
    ap.add_argument("--view", action="store_true",
                    help="show the game window on the Windows host "
                         "(default: hidden; screenshots always work)")
    ap.add_argument("--realtime", action="store_true",
                    help="run at 1× (default: turbo fast-forward)")
    ap.add_argument("--turbo-step-ms", type=int, default=17)
    ap.add_argument("--audio", action="store_true",
                    help="leave audio on (default: silenced)")
    ap.add_argument("--interactive", action="store_true",
                    help="leave real input to the human at boot (probe can "
                         "still read/poke/call; take input later via `input`)")
    ap.add_argument("--exe-arg", action="append", default=["/nointro"],
                    metavar="ARG",
                    help="extra retail argv token (repeatable). Defaults to "
                         "['/nointro'] — skips the fullscreen Bink intro that "
                         "otherwise plays on the host monitor.")
    args = ap.parse_args()

    d = ProbeDaemon(args)
    d.start()
    d.serve(args.port)


if __name__ == "__main__":
    main()
