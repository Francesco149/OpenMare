#!/usr/bin/env python3
"""rd — drive retail Patrician 3 live, at savestate speed, and turn what you did into a verified trace.

One command per call; the run directory is the state. Behind a run sits a LIVE rhost process (retail on the
headless fake D3D9, `rhost --live`): it steps main-loop iterations on demand, reads memory, takes in-process
savestates, draws real frames and runs the exploration search. That process is only a cache — a run is its MOVIE
(every window message the game was given since boot, a flat rhost trace); a dead session is rebuilt by replaying it.

    rd new R --from fresh | SCENARIO[@F] | end:SCENARIO | save:SHA | RUN[:CK|@F]   [--force]
    rd play R "c:640,512 .20 k:esc .10"  [--until EXPR] [--avoid EXPR] [--watch EXPR,..] [--every N]
    rd click R X Y [--game] [--right] [--wait N]          rd key R KEY [--wait N]        rd type R TEXT
    rd status R | rd text R [--last] [--grep RE] | rd look R [--at F] [--zoom X,Y,W,H] | rd strip R --from F --to T [--every N]
    rd eval R EXPR.. | rd ram R list | read VA [N] | dwords VA [N] | str VA | define NAME --addr HEX [--type T] | --expr E
                     | mark | diff [--lo VA --hi VA] [--save NAME] [--minus NAME]
    rd ck R save NAME | load NAME | list        rd undo R
    rd search R --goal EXPR [--avoid EXPR] [--cell TUPLE] [--actions SPEC ..] [--score EXPR] [--apply|--apply-best] [--time-limit S]
    rd check R TASK.md     rd verify R     rd lint TASK.md --on RUN     rd movie R
    rd endsave R           rd file R NAME  rd stop R   rd ls

Input SPEC (`play`, `search --actions`): space-separated tokens, shlex quoting.
    c:X,Y    left click at window-client (X, Y) of the 1280x1024 desktop (move, down, 1 tick, up, 1 tick)
    rc:X,Y   right click            dc:X,Y  double click        m:X,Y  move only
    cg:X,Y / rcg:X,Y / mg:X,Y      the same at GAME coordinates (the SGL's: `rd text` prints them; 800x600 menus scale)
    ld: lu: rd: ru:X,Y             button down / up alone (drags: ld:A,B m:C,D .2 lu:C,D)
    k:KEY    a key press (down, char if printable, up): esc enter space tab back del f1..f12 up down left right
             pgup pgdn home end a..z 0..9 or a number (VK)        kd:KEY / ku:KEY   down / up alone
    t:TEXT   type TEXT (quote it: t:"Georg Stromberg")
    .N / w:N wait N ticks (a tick = one main-loop iteration ≈ one frame; 50 per game second)   .   one tick
    (A B)xN  repeat a group      X / Y may be {EXPR}: a position read from state each time
Method + reference: tools/drive/README.md; the driving agent's card: tools/drive/DRIVER.md.
"""
import argparse
import ast
import fcntl
import json
import math
import os
import re
import shlex
import shutil
import signal
import socket
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
if __name__ == "__main__":
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import memcap
    memcap.hard(5000, admit=False)      # a build it needs and a wine session it starts included
sys.path.insert(0, os.path.join(ROOT, "tools", "rhost"))
import rhost as RH  # noqa: E402

RUNS = os.environ.get("RD_RUNS", os.path.join(RH.EPHE, "drive", "runs"))
SESS = os.path.join(RH.WINE_ROOT, "runs", "drive")
VARS = os.path.join(HERE, "vars.json")
WIN_SESS = "C:\\om-rhost\\runs\\drive"
MAX_PROG_TOKENS, MAX_STACK, EVAL_CHUNK, MAX_SAMPLED = 598, 64, 48, 32
# the SGL's screen size (game coordinates): 800x600 in the menus, 1280x1024 in game; the GOG wrapper fits it 4:3 into
# the 1280x1024 desktop: client = game * scale + (0, (1024 - 600 * scale) / 2) with scale = 1280 / width
VA_SCREEN_W, VA_SCREEN_H = 0x6dab4c, 0x6dab44

# ------------------------------------------------------------------ expressions (openrecet's compiler, P3 names)
_BINARY = {"+", "-", "*", "/", "//", "%", "&", "|", "^", "<<", ">>", "<", "<=", ">", ">=", "==", "!=", "and", "or", "min", "max", "atan2", "hypot", "pow"}
_ARITY = {"r8": 1, "r16": 1, "r32": 1, "s8": 1, "s16": 1, "s32": 1, "f32": 1, "f64": 1, "~": 1, "not": 1, "neg": 1, "abs": 1, "sqrt": 1,
          "sin": 1, "cos": 1, "sel": 3}
TYPES = {"u8": "r8", "s8": "s8", "u16": "r16", "s16": "s16", "u32": "r32", "s32": "s32", "i32": "s32", "f32": "f32", "f64": "f64"}
BINOP = {ast.Add: "+", ast.Sub: "-", ast.Mult: "*", ast.Div: "/", ast.FloorDiv: "//", ast.Mod: "%", ast.BitAnd: "&",
         ast.BitOr: "|", ast.BitXor: "^", ast.LShift: "<<", ast.RShift: ">>"}
CMPOP = {ast.Lt: "<", ast.LtE: "<=", ast.Gt: ">", ast.GtE: ">=", ast.Eq: "==", ast.NotEq: "!="}


def stack_depth(tokens):
    sp = hi = 0
    for t in tokens:
        if t in _BINARY:
            sp -= 1
        elif t in _ARITY:
            sp += 1 - _ARITY[t]
        else:
            sp += 1
        hi = max(hi, sp)
    return hi


def prog_check(tokens, what="expression"):
    if len(tokens) > MAX_PROG_TOKENS:
        raise SystemExit(f"{what}: {len(tokens)} postfix tokens > {MAX_PROG_TOKENS} (the live server's limit): simplify it")
    if stack_depth(tokens) > MAX_STACK:
        raise SystemExit(f"{what}: needs a stack of {stack_depth(tokens)} > {MAX_STACK}")
    return tokens


def split_top(s, sep=","):
    out, depth, cur = [], 0, []
    for ch in s or "":
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
        if ch == sep and depth == 0:
            out.append("".join(cur)); cur = []
        else:
            cur.append(ch)
    out.append("".join(cur))
    return [x.strip() for x in out if x.strip()]


class Vars:
    """named state: tools/drive/vars.json (shared, committed) + <run>/vars.json (the run's own)"""

    def __init__(self, run_dir=None):
        self.defs, self.local_path = {}, run_dir and os.path.join(run_dir, "vars.json")
        for p in [VARS, self.local_path]:
            if p and os.path.exists(p):
                self.defs.update({k: v for k, v in json.load(open(p)).items() if not k.startswith("_")})

    def define(self, name, d):
        cur = json.load(open(self.local_path)) if os.path.exists(self.local_path) else {}
        cur[name] = d
        json.dump(cur, open(self.local_path + ".tmp", "w"), indent=1)
        os.replace(self.local_path + ".tmp", self.local_path)
        self.defs[name] = d

    def compile(self, expr, depth=0):
        try:
            tree = ast.parse(expr.strip(), mode="eval").body
        except SyntaxError as e:
            raise SystemExit(f"bad expression {expr!r}: {e.msg}")
        return self._c(tree, depth, expr)

    def _c(self, n, depth, src):
        c = lambda x: self._c(x, depth, src)
        if isinstance(n, ast.Constant) and isinstance(n.value, (int, float, bool)):
            return [repr(float(n.value)) if isinstance(n.value, float) else str(int(n.value))]
        if isinstance(n, ast.Name):
            if n.id in ("frame", "rng"):
                return [n.id]
            if n.id == "pi" and "pi" not in self.defs:
                return [repr(math.pi)]
            if n.id not in self.defs:
                raise SystemExit(f"unknown name {n.id!r} in {src!r} — `rd ram R list`, or define it (`rd ram R define`)")
            if depth > 12:
                raise SystemExit(f"variable definitions recurse at {n.id!r}")
            d = self.defs[n.id]
            if "expr" in d:
                return self.compile(d["expr"], depth + 1)
            return [str(int(str(d["addr"]), 16)), TYPES[d.get("type", "s32")]]
        if isinstance(n, ast.Call) and isinstance(n.func, ast.Name):
            f = n.func.id
            if f in TYPES and len(n.args) == 1:
                return c(n.args[0]) + [TYPES[f]]
            if f in ("min", "max") and len(n.args) >= 2:
                out = c(n.args[0])
                for a in n.args[1:]:
                    out += c(a) + [f]
                return out
            if f == "sum":
                terms = n.args[0].elts if len(n.args) == 1 and isinstance(n.args[0], (ast.Tuple, ast.List)) else n.args
                out = c(terms[0]) if terms else ["0"]
                for t in terms[1:]:
                    out += c(t) + ["+"]
                return out
            if f == "abs" and len(n.args) == 1:
                return c(n.args[0]) + ["abs"]
            if f == "int" and len(n.args) == 1:
                return c(n.args[0]) + ["1", "//"]
            if f in ("sqrt", "sin", "cos") and len(n.args) == 1:
                return c(n.args[0]) + [f]
            if f in ("atan2", "hypot", "pow") and len(n.args) == 2:
                return c(n.args[0]) + c(n.args[1]) + [f]
            raise SystemExit(f"unknown function {f}() in {src!r} (u8 s8 u16 s16 u32 s32 f32 f64 min max abs int sqrt sin cos atan2 hypot pow sum)")
        if isinstance(n, ast.BinOp) and isinstance(n.op, ast.Pow):
            return c(n.left) + c(n.right) + ["pow"]
        if isinstance(n, ast.BinOp) and type(n.op) in BINOP:
            return c(n.left) + c(n.right) + [BINOP[type(n.op)]]
        if isinstance(n, ast.UnaryOp):
            if isinstance(n.op, ast.USub):
                return c(n.operand) + ["neg"]
            if isinstance(n.op, ast.Not):
                return c(n.operand) + ["not"]
            if isinstance(n.op, ast.Invert):
                return c(n.operand) + ["~"]
            if isinstance(n.op, ast.UAdd):
                return c(n.operand)
        if isinstance(n, ast.BoolOp):
            out = c(n.values[0])
            for v in n.values[1:]:
                out += c(v) + ["and" if isinstance(n.op, ast.And) else "or"]
            return out
        if isinstance(n, ast.IfExp):
            return c(n.test) + c(n.body) + c(n.orelse) + ["sel"]
        if isinstance(n, ast.Compare):
            out, left = None, n.left
            for op, right in zip(n.ops, n.comparators):
                if isinstance(op, (ast.In, ast.NotIn)):
                    if not isinstance(right, (ast.Tuple, ast.List)) or not right.elts:
                        raise SystemExit(f"`in` needs a tuple of values in {src!r}")
                    one = None
                    for e in right.elts:
                        t = c(left) + c(e) + ["=="]
                        one = t if one is None else one + t + ["or"]
                    if isinstance(op, ast.NotIn):
                        one += ["not"]
                elif type(op) in CMPOP:
                    one = c(left) + c(right) + [CMPOP[type(op)]]
                else:
                    raise SystemExit(f"unsupported comparison in {src!r}")
                out = one if out is None else out + one + ["and"]
                left = right
            return out
        raise SystemExit(f"unsupported syntax in {src!r}: {ast.dump(n)[:80]}")

    def program(self, expr, what=None):
        return prog_check(self.compile(expr), what or repr(expr))

    def compile_tuple(self, expr):
        tree = ast.parse(expr.strip(), mode="eval").body
        elts = tree.elts if isinstance(tree, ast.Tuple) else [tree]
        return [prog_check(self._c(e, 0, expr)) for e in elts]


# ------------------------------------------------------------------ input specs → server ops
VK = {"esc": 0x1b, "escape": 0x1b, "enter": 0x0d, "return": 0x0d, "space": 0x20, "tab": 0x09, "back": 0x08, "backspace": 0x08,
      "del": 0x2e, "delete": 0x2e, "ins": 0x2d, "insert": 0x2d, "up": 0x26, "down": 0x28, "left": 0x25, "right": 0x27,
      "pgup": 0x21, "pgdn": 0x22, "home": 0x24, "end": 0x23, "shift": 0x10, "ctrl": 0x11, "alt": 0x12, "pause": 0x13,
      "plus": 0xbb, "minus": 0xbd, "add": 0x6b, "subtract": 0x6d}
VK.update({f"f{i}": 0x6f + i for i in range(1, 13)})


def vk_of(k):
    k = k.lower()
    if k in VK:
        return VK[k]
    if len(k) == 1 and (k.isalpha() or k.isdigit()):
        return ord(k.upper())
    try:
        return int(k, 0)
    except ValueError:
        raise SystemExit(f"unknown key {k!r} (esc enter space tab back del up down left right pgup pgdn home end f1..f12 a..z 0..9, or a VK number)")


class Spec:
    """an input SPEC → the live server's OPS (comma-separated); {EXPR} coordinates become programs (prog_fn(expr) → id)"""

    def __init__(self, prog_fn=None, screen=None):
        self.prog_fn, self.screen = prog_fn, screen

    def coord(self, s):
        s = s.strip()
        if s.startswith("{") and s.endswith("}"):
            if not self.prog_fn:
                raise SystemExit(f"{s}: a computed coordinate needs a live session")
            return f"p{self.prog_fn(s[1:-1])}"
        try:
            return str(int(round(float(s))))
        except ValueError:
            raise SystemExit(f"bad coordinate {s!r}")

    def xy(self, arg, game):
        parts = split_top(arg, ",")
        if len(parts) != 2:
            raise SystemExit(f"bad position {arg!r} (X,Y)")
        if game:
            w, h = self.screen or (1280, 1024)
            sc = 1280.0 / w
            oy = (1024 - h * sc) / 2
            if any(p.startswith("{") for p in parts):
                exprs = [p[1:-1] if p.startswith("{") else p for p in parts]
                return self.coord("{(%s) * %r}" % (exprs[0], sc)), self.coord("{(%s) * %r + %r}" % (exprs[1], sc, oy))
            return str(int(round(float(parts[0]) * sc))), str(int(round(float(parts[1]) * sc + oy)))
        return self.coord(parts[0]), self.coord(parts[1])

    def tokens(self, spec):
        """→ list of op strings (waits as w:N)"""
        toks = shlex.split(spec)
        return self._seq(toks)

    def _seq(self, toks):
        out, i = [], 0
        while i < len(toks):
            t = toks[i]
            if t.startswith("("):            # a group: (A B)xN — tokens up to the matching ")xN"
                depth, j, inner = 0, i, []
                while j < len(toks):
                    depth += toks[j].count("(") - toks[j].count(")")
                    inner.append(toks[j])
                    if depth == 0:
                        break
                    j += 1
                txt = " ".join(inner)
                m = re.fullmatch(r"\((.*)\)(?:x(\d+))?", txt, re.S)
                if not m:
                    raise SystemExit(f"bad group {txt!r}: (A B)xN")
                body = self._seq(shlex.split(m.group(1)))
                out += body * int(m.group(2) or 1)
                i = j + 1
                continue
            out += self.one(t)
            i += 1
        return out

    def one(self, t):
        if t == ".":
            return ["w:1"]
        m = re.fullmatch(r"\.(\d+)", t)
        if m:
            return [f"w:{m.group(1)}"]
        if ":" not in t:
            raise SystemExit(f"bad token {t!r} (c:X,Y rc:X,Y m:X,Y k:KEY t:TEXT .N …)")
        k, arg = t.split(":", 1)
        if k == "w":
            return [f"w:{int(arg)}"]
        game = k.endswith("g") and k[:-1] in ("c", "rc", "dc", "m", "ld", "lu", "rd", "ru")
        base = k[:-1] if game else k
        if base in ("c", "rc", "dc", "m", "ld", "lu", "rd", "ru"):
            x, y = self.xy(arg, game)
            if base == "c":
                return [f"mv:{x}:{y}", f"ld:{x}:{y}", "w:1", f"lu:{x}:{y}", "w:1"]
            if base == "rc":
                return [f"mv:{x}:{y}", f"rd:{x}:{y}", "w:1", f"ru:{x}:{y}", "w:1"]
            if base == "dc":
                return [f"mv:{x}:{y}", f"ld:{x}:{y}", f"lu:{x}:{y}", f"raw:203:1:{(int(y) << 16 | int(x)) & 0xffffffff:x}" if x.lstrip('-').isdigit() and y.lstrip('-').isdigit()
                        else f"ld:{x}:{y}", f"lu:{x}:{y}", "w:1"]
            return [f"{'mv' if base == 'm' else base}:{x}:{y}"]
        if k == "k":
            v = vk_of(arg)
            ops = [f"kd:{v}"]
            if len(arg) == 1 and arg.isprintable():
                ops.append(f"ch:{ord(arg)}")
            elif v in (0x0d, 0x1b, 0x20, 0x08, 0x09):
                ops.append(f"ch:{v}")
            return ops + [f"ku:{v}", "w:1"]
        if k in ("kd", "ku"):
            return [f"{k}:{vk_of(arg)}"]
        if k == "t":
            ops = []
            for ch in arg:
                # punctuation needs its OEM key-down too: the name fields read WM_KEYDOWN ('-' was dropped; k:189 typed
                # it — wave 15 / 17 asks)
                v = vk_of(ch) if (ch.isalnum() and ch.isascii()) else {" ": 0x20, "-": 0xBD, ".": 0xBE, ",": 0xBC}.get(ch, 0)
                if v:
                    ops.append(f"kd:{v}")
                ops.append(f"ch:{ord(ch)}")
                if v:
                    ops.append(f"ku:{v}")
                ops.append("w:1")
            return ops
        if k == "raw":
            return [f"raw:{arg}"]
        raise SystemExit(f"bad token {t!r}")

    def ops(self, spec):
        o = self.tokens(spec)
        if not any(x.startswith("w:") for x in o):
            o.append("w:1")
        return ",".join(o)


# ------------------------------------------------------------------ the movie
class Movie:
    """a run's input: the save it starts from + every message (frame, msg, wparam, lparam) since boot; `frame` = its head"""

    def __init__(self, save=None, ops=None, frame=0):
        self.save, self.ops, self.frame = save, list(ops or []), frame

    @staticmethod
    def from_server(text, save):
        k = Live.kv(text)
        ops = []
        for o in filter(None, k.get("ops", "").split(",")):
            f, m, w, l = o.split(":")
            ops.append((int(f), int(m, 16), int(w, 16), int(l, 16)))
        return Movie(save, ops, int(k["frame"]))

    @staticmethod
    def load(path):
        mv, d = Movie(), os.path.dirname(path)
        for line in open(path):
            line = line.strip()
            if not line.startswith("{"):
                continue
            j = json.loads(line)
            if "savefile" in j:
                mv.save = None if j["savefile"] == "@fresh" else os.path.normpath(os.path.join(d, j["savefile"]))
            elif "m" in j:
                for m, w, l in j["m"]:
                    mv.ops.append((j["frame"], m, w & 0xffffffff, l & 0xffffffff))
            if "head" in j:
                mv.frame = j["head"]
        return mv

    def write(self, path, comment="", rel_to=None):
        d = rel_to or os.path.dirname(path)
        lines = [f"# {comment}" if comment else "# rd movie", json.dumps({"meta": {"author": "rd", "head": self.frame}})]
        lines.append(json.dumps({"savefile": os.path.relpath(self.save, d) if self.save else "@fresh"}))
        cur, group = None, []
        for f, m, w, l in self.ops + [(None, 0, 0, 0)]:
            if f != cur and group:
                lines.append(json.dumps({"frame": cur, "m": group}, separators=(",", ":")))
                group = []
            if f is None:
                break
            cur = f
            group.append([m, w, l - (1 << 32) if l >= 1 << 31 else l])
        lines.append(json.dumps({"frame": self.frame, "end": 1, "head": self.frame}))
        open(path + ".tmp", "w").write("\n".join(lines) + "\n")
        os.replace(path + ".tmp", path)

    def truncated(self, frame):
        return Movie(self.save, [o for o in self.ops if o[0] < frame], frame)


# ------------------------------------------------------------------ the live client
class SessionEnded(Exception):
    """the rhost process went away mid-command (the game exited, or crashed)"""


class Live:
    def __init__(self, port, timeout=3600):
        last = None
        for _ in range(150):
            try:
                self.s = socket.create_connection(("127.0.0.1", port), timeout=5)
                break
            except OSError as e:
                last = e
                time.sleep(0.1)
        else:
            raise OSError(f"cannot connect to the live session on port {port}: {last}")
        self.s.settimeout(timeout)
        self.s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.f = self.s.makefile("rwb")
        self.nprog = 0

    def cmd(self, line, check=True):
        self.f.write(line.encode() + b"\n")
        self.f.flush()
        r = self.f.readline().decode(errors="replace").rstrip("\n")
        if not r:
            raise SessionEnded()
        if check and not r.startswith("ok"):
            raise SystemExit(f"live: {r}\n  (command: {line[:200]})")
        return r

    @staticmethod
    def kv(r):
        return dict(t.split("=", 1) for t in r.split()[1:] if "=" in t)

    def prog(self, tokens):
        prog_check(tokens, "program " + " ".join(tokens[:8]))
        if self.nprog >= 250:
            self.nprog = 0
        pid = self.nprog
        self.nprog += 1
        self.cmd(f"prog {pid} " + " ".join(tokens))
        return pid

    def close(self):
        try:
            self.s.close()
        except OSError:
            pass


def num(v):
    return int(v) if v == int(v) and abs(v) < 1e15 else v


def fmt(v):
    if isinstance(v, float) and v != int(v):
        return f"{v:.4f}".rstrip("0").rstrip(".")
    return str(int(v))


def eval_exprs(lv, V, exprs):
    vals = []
    for c in range(0, len(exprs), EVAL_CHUNK):
        ids = [lv.prog(V.program(e)) for e in exprs[c:c + EVAL_CHUNK]]
        vals += [num(float(x)) for x in Live.kv(lv.cmd("eval " + ",".join(map(str, ids))))["v"].split(":")]
    return vals


# ------------------------------------------------------------------ hosts and sessions
RD_HOST = os.environ.get("RD_HOST", "auto")     # auto: win → bunker → wine (the first that answers and admits)
WIN_MAX_SESSIONS = int(os.environ.get("RD_WIN_MAX_SESSIONS", "8"))
_up, _up_lock = {"wine": True}, threading.Lock()


class NotAdmitted(SystemExit):
    pass


def win_up(timeout=4):
    """sshd's banner over TCP: no ssh session (killing a session's client mid-command orphans a spinning sshd.exe on
    the Windows box, 2026-11-17)"""
    import socket
    host, port = RH.WIN, 22
    try:
        cfg = subprocess.run(["ssh", "-G", RH.WIN], capture_output=True, text=True, timeout=5).stdout
        for l in cfg.splitlines():
            k, _, v = l.partition(" ")
            if k == "hostname":
                host = v
            elif k == "port":
                port = int(v)
        with socket.create_connection((host, port), timeout=timeout) as c:
            c.settimeout(timeout)
            return c.recv(64).startswith(b"SSH-")
    except (OSError, subprocess.SubprocessError, ValueError):
        return False


def bunker_mod():
    sys.path.insert(0, os.path.join(ROOT, "tools", "bunker"))
    import bunker as BK
    return BK


def host_up(h):
    with _up_lock:
        if h not in _up:
            if h == "win":
                _up[h] = win_up(3)
            elif h == "bunker":
                try:
                    _up[h] = bunker_mod().up(timeout=3)
                except Exception:
                    _up[h] = False
        return _up[h]


def free_local_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def local_listening(port):
    for f in ("/proc/net/tcp", "/proc/net/tcp6"):
        try:
            for l in open(f).readlines()[1:]:
                p = l.split()
                if p[3] == "0A" and int(p[1].rsplit(":", 1)[1], 16) == port:
                    return True
        except OSError:
            pass
    return False


def win_ps(ps, timeout=600):
    for attempt in range(4):
        # never kill the client mid-command (Win32-OpenSSH orphans the session, spinning a core: 2026-11-17); every
        # command sent here ends on its own; `timeout` is ignored, no keepalive abort (RH.SSH_OPTS: 2026-11-17)
        r = subprocess.run(["ssh"] + RH.SSH_OPTS + [RH.WIN, ps], text=True, capture_output=True,
                           start_new_session=True)
        if r.returncode == 255 and attempt < 3:
            time.sleep(2 + 3 * attempt)
            continue
        return r.returncode, r.stdout
    return r.returncode, r.stdout


def win_spawn(name, ld, args, wait, tag):
    """the session dir LD → C:\\om-rhost\\runs\\drive\\NAME; rhost started detached (WMI, outside sshd's job) in session 0
    (fine for --headless) under the machine-wide admission mutex → (windows pid, its live port)"""
    RH.sshd_breaker()                              # no new work on a box with an sshd pile-up (2026-11-17)
    RH.ensure_staged()                             # cfg / runner / the game copy / bin\<sha>\om-rhost.exe (content-addressed)
    exe = f"{RH.WROOT}\\bin\\{RH.exe_sha12()}\\{RH.WEXE}"
    rd = f"{WIN_SESS}\\{name}"
    win_ps(f"New-Item -ItemType Directory -Force '{WIN_SESS}' | Out-Null")
    RH.scp(ld, f"{RH.WIN}:{WIN_SESS.replace(chr(92), '/')}/", recursive=True)
    cl = " ".join([exe] + [f'"{x}"' if " " in x else x for x in args])
    ps = ("$ErrorActionPreference = 'Stop'\n"
          f"$rd = '{rd}'; $cl = '{cl.replace(chr(39), chr(39) * 2)}'\n"
          "$m = New-Object System.Threading.Mutex($false, 'Global\\om-rhost-admit')\n"
          f"$deadline = (Get-Date).AddSeconds({wait}); $wpid = 0\n"
          "while ($true) {\n"
          "  try { [void]$m.WaitOne() } catch [System.Threading.AbandonedMutexException] {}\n"
          f"  $mine = @(Get-CimInstance Win32_Process -Filter \"Name='{RH.WEXE}'\" | Where-Object {{ $_.CommandLine -like '*\\runs\\drive\\*' }}).Count\n"
          "  $free = (Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory\n"
          f"  if ($mine -lt {WIN_MAX_SESSIONS} -and $free -gt 1500000) {{\n"
          "    $r = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{ CommandLine = $cl; CurrentDirectory = $rd }\n"
          "    $wpid = $r.ProcessId; Start-Sleep -Milliseconds 300; $m.ReleaseMutex(); break }\n"
          "  $m.ReleaseMutex()\n"
          f"  if ((Get-Date) -gt $deadline) {{ \"NOADMIT $mine rd sessions (cap {WIN_MAX_SESSIONS}), $([int]($free / 1024)) MB free (floor 1465)\"; Remove-Item $rd -Recurse -Force -ErrorAction SilentlyContinue; exit 0 }}\n"
          "  Start-Sleep -Milliseconds 500 }\n"
          "$t0 = Get-Date\n"
          "while (!(Test-Path \"$rd\\live.port\")) {\n"
          "  if (!(Get-Process -Id $wpid -ErrorAction SilentlyContinue) -or ((Get-Date) - $t0).TotalSeconds -gt 600) {\n"
          "    \"NOSTART pid $wpid\"; if (Test-Path \"$rd\\rhost.log\") { Get-Content \"$rd\\rhost.log\" -Tail 8 }; exit 0 }\n"
          "  Start-Sleep -Milliseconds 50 }\n"
          "\"LIVE $wpid \" + (Get-Content \"$rd\\live.port\" -TotalCount 1)\n")
    rc, out = win_ps(ps, timeout=wait + 900)
    m = re.search(r"^LIVE (\d+) (\d+) ", out, re.M)
    if not m:
        if "NOADMIT" in out:
            raise NotAdmitted(f"live session {tag} on {RH.WIN}: not admitted — " + out.split("NOADMIT", 1)[1].strip())
        raise SystemExit(f"the live session did not start on {RH.WIN} ({rd}, rc {rc})\n{out[-800:]}")
    return int(m.group(1)), int(m.group(2))


def win_forward(wpid, wport):
    for attempt in range(4):
        lp = free_local_port()
        f = subprocess.Popen(["ssh"] + RH.SSH_OPTS + ["-o", "ExitOnForwardFailure=yes",
                              "-L", f"127.0.0.1:{lp}:127.0.0.1:{wport}", RH.WIN,
                              f"Wait-Process -Id {wpid} -ErrorAction SilentlyContinue"],
                             stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        t0 = time.time()
        while f.poll() is None and time.time() - t0 < 60:
            if local_listening(lp):
                return f.pid, lp
            time.sleep(0.05)
        # not listening: abandon it, never kill it (its remote Wait-Process ends with the session's rhost; a kill
        # would orphan a spinning sshd.exe on the box — 2026-11-17)
        time.sleep(1 + 2 * attempt)
    raise SystemExit(f"no ssh forward to the live session (pid {wpid}, port {wport}) on {RH.WIN}")


def session_args(rundir_win, trace_win=None, until=None, idle=1800, keep_trace=False):
    a = ["--exe", f"{RH.WROOT}\\game\\Patrician3.exe", "--game", f"{RH.WROOT}\\game", "--run", rundir_win, "--headless",
         "--live", "0", "--live-idle", str(idle)]
    if trace_win:
        a += ["--trace", trace_win]
        if until is not None:
            a += ["--live-until", str(until)]
        if keep_trace:
            a += ["--live-keep-trace"]
    return a + shlex.split(os.environ.get("RD_EXTRA", ""))      # raw rhost arguments, e.g. --game-size 1920x1080


def spawn_live(tag, movie, upto=None, idle=1800, wait=300, host=None, src_trace=None, keep_trace=False):
    """a live rhost (headless) that replays MOVIE (or SRC_TRACE) to frame UPTO first → the session dict
    {host, pid, port, rundir[, fwd, wport]}; `port` is always local (win: the ssh forward's)"""
    order = [host] if host else ([RD_HOST] if RD_HOST != "auto" else ["win", "bunker", "wine"])
    last = None
    for h in order:
        if h != "wine" and not host_up(h):
            continue
        try:
            return _spawn_on(h, tag, movie, upto, idle, wait if h == "wine" or len(order) == 1 else min(wait, 60), src_trace, keep_trace)
        except NotAdmitted as e:
            print(f"[{e} — trying the next host]")
            last = e
    if last:
        raise last
    raise SystemExit("no host for a live session (RD_HOST)")


def _spawn_on(host, tag, movie, upto, idle, wait, src_trace, keep_trace=False):
    name = f"{tag}-{os.getpid()}-{int(time.time() * 1000) % 10 ** 9}"
    if host == "wine":
        exe = RH.wine_stage()
        os.makedirs(SESS, exist_ok=True)
        ld = os.path.join(SESS, name)
    else:
        ld = os.path.join(RUNS, ".stage", name)
    os.makedirs(ld)
    win = f"{WIN_SESS}\\{name}"
    if os.path.exists(RH.VOLATILE):
        shutil.copy(RH.VOLATILE, ld)
    if movie.save:
        RH.stage_save(movie.save, ld)
    upto = movie.frame if upto is None else upto
    trace_win = None
    if src_trace:
        shutil.copy(src_trace, os.path.join(ld, "trace.jsonl"))
        trace_win = win + "\\trace.jsonl"
    elif movie.ops or upto:
        movie.write(os.path.join(ld, "trace.jsonl"))
        trace_win = win + "\\trace.jsonl"
    args = session_args(win, trace_win, upto if trace_win else None, idle, keep_trace)
    open(os.path.join(ld, "hooks.txt"), "w").write("")
    args += ["--hook", f"@{win}\\hooks.txt"]
    if host == "win":
        try:
            wpid, wport = win_spawn(name, ld, args, wait, tag)
        finally:
            shutil.rmtree(ld, ignore_errors=True)
        s = {"host": "win", "pid": wpid, "wport": wport, "rundir": win, "name": name}
        try:
            s["fwd"], s["port"] = win_forward(wpid, wport)
        except BaseException:
            kill_session(s)
            raise
        return s
    if host == "bunker":
        BK = bunker_mod()
        try:
            files = {}
            for dp, _, fns in os.walk(ld):
                for f in fns:
                    files[os.path.relpath(os.path.join(dp, f), ld)] = open(os.path.join(dp, f), "rb").read()
        finally:
            shutil.rmtree(ld, ignore_errors=True)
        r = BK.spawn_session(name, files, args, wait)
        if r[0] == "NOADMIT":
            raise NotAdmitted(f"live session {tag} on bunker: not admitted — {r[1]}")
        if r[0] != "LIVE":
            raise SystemExit(f"the live session did not start on bunker ({win})\n{r[1]}")
        s = {"host": "bunker", "pid": r[1], "wport": r[2], "rundir": win, "name": name}
        for attempt in range(4):
            lp = free_local_port()
            if BK.forward(lp, r[2]):
                s["port"] = lp
                return s
            time.sleep(0.5 + attempt)
        kill_session(s)
        raise SystemExit(f"no forward to the live session on bunker (pid {r[1]})")
    try:
        with RH.admit_local(wait=wait, what=f"live session {tag}"):
            p = subprocess.Popen(["wine", exe] + args, stdout=open(os.path.join(ld, "stdout.txt"), "w"), stderr=subprocess.DEVNULL,
                                 env=RH.wine_env(), start_new_session=True, cwd=ld)
    except SystemExit:
        shutil.rmtree(ld, ignore_errors=True)
        raise
    pf = os.path.join(ld, "live.port")
    t0 = time.time()
    while not os.path.exists(pf):
        if p.poll() is not None or time.time() - t0 > 900:
            tail = open(os.path.join(ld, "rhost.log"), errors="replace").read()[-800:] if os.path.exists(os.path.join(ld, "rhost.log")) else ""
            raise SystemExit(f"the live session did not start ({ld})\n{tail}")
        time.sleep(0.05)
    return {"host": "wine", "pid": p.pid, "port": int(open(pf).read().split()[0]), "rundir": ld, "name": name}


def kill_session(s):
    """end OUR session (never by name)"""
    if not s:
        return
    if s.get("host") == "bunker":
        BK = bunker_mod()
        if s.get("port") and s.get("wport"):
            BK.forward(s["port"], s["wport"], cancel=True)
        BK.kill_session(s["pid"], s["name"])
        return
    if s.get("host") == "win":
        # the rhost first: the forward's remote Wait-Process then returns and its ssh exits by itself — killing the
        # forward's client mid-command orphaned a spinning sshd.exe on the box (2026-11-17)
        rd = s.get("rundir", "")
        if rd.startswith(WIN_SESS + "\\") and s.get("pid"):
            win_ps(f"$p = Get-CimInstance Win32_Process -Filter 'ProcessId={int(s['pid'])}'; "
                   f"if ($p -and $p.Name -eq '{RH.WEXE}' -and $p.CommandLine -like '*{rd}*') {{ Stop-Process -Id {int(s['pid'])} -Force; "
                   f"Wait-Process -Id {int(s['pid'])} -Timeout 10 -ErrorAction SilentlyContinue }}; "
                   f"Remove-Item '{rd}' -Recurse -Force -ErrorAction SilentlyContinue; exit 0", timeout=120)
        if s.get("fwd"):
            t0 = time.time()
            while time.time() - t0 < 30:
                try:
                    os.kill(s["fwd"], 0)
                except (ProcessLookupError, PermissionError):
                    break
                time.sleep(0.2)
        return
    try:
        os.killpg(s["pid"], signal.SIGKILL)
    except (ProcessLookupError, PermissionError):
        pass
    time.sleep(0.5)
    RH.reap_wine_orphans(min_age=5, quiet=True)   # the group kill can take the wineserver but not wineboot's children
    rundir = s.get("rundir")
    if rundir and os.path.realpath(rundir).startswith(os.path.realpath(SESS) + os.sep):
        shutil.rmtree(rundir, ignore_errors=True)


def pid_alive(pid):
    try:
        os.kill(pid, 0)
        return True
    except (ProcessLookupError, PermissionError):
        return False


def sess_alive(s):
    if s and s.get("host") == "bunker":
        return bool(s.get("port")) and local_listening(s["port"]) and bunker_mod().session_alive(s["pid"], s["name"])
    return bool(s) and pid_alive(s["fwd"] if s.get("host") == "win" else s["pid"])


def sess_path(s, rel):
    """a path inside the session's run dir as the SESSION sees it (Windows syntax)"""
    return s["rundir"] + "\\" + rel.replace("/", "\\") if s.get("host") != "wine" else \
        f"{WIN_SESS}\\{s['name']}\\" + rel.replace("/", "\\")


def sess_fetch(s, rel, dst):
    """copy the session-dir file REL to DST → True when it exists"""
    if s.get("host") == "bunker":
        BK = bunker_mod()
        data = BK.session_file(s["name"], rel)
        if data is None:
            return False
        if BK.session_isdir(s["name"], rel):
            import io, tarfile
            os.makedirs(dst, exist_ok=True)
            with tarfile.open(fileobj=io.BytesIO(data)) as t:
                t.extractall(dst, filter="data")
        else:
            open(dst, "wb").write(data)
        return True
    if s.get("host") == "win":
        return subprocess.run(["scp", "-q", "-r", f"{RH.WIN}:{s['rundir'].replace(chr(92), '/')}/{rel}", dst], capture_output=True).returncode == 0
    src = os.path.join(s["rundir"], rel)
    if not os.path.exists(src):
        return False
    (shutil.copytree(src, dst, dirs_exist_ok=True) if os.path.isdir(src) else shutil.copy(src, dst))
    return True


# ------------------------------------------------------------------ a run
class Run:
    def __init__(self, name, create=False, lock=True):
        if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]*", name):
            raise SystemExit(f"bad run name {name!r}")
        self.name, self.dir = name, os.path.join(RUNS, name)
        if create:
            os.makedirs(self.dir, exist_ok=True)
        elif not os.path.exists(os.path.join(self.dir, "meta.json")):
            raise SystemExit(f"no run {name!r} (rd ls; rd new {name} --from ..)")
        self.lock = None
        if lock:
            self.lock = open(os.path.join(self.dir, ".lock"), "w")
            try:
                fcntl.flock(self.lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except OSError:
                self.lock.close()
                raise SystemExit(f"run {name} is busy: another rd command is working on it — wait for it")
        self.meta_p, self.sess_p, self.movie_p = (os.path.join(self.dir, f) for f in ("meta.json", "session.json", "movie.jsonl"))
        self.meta = json.load(open(self.meta_p)) if os.path.exists(self.meta_p) else {"checkpoints": {}, "poked": False}
        self.movie = Movie.load(self.movie_p) if os.path.exists(self.movie_p) else Movie()
        self.vars = Vars(self.dir)
        self.live, self.sess = None, None

    def save_meta(self):
        self.meta["frame"] = self.movie.frame
        json.dump(self.meta, open(self.meta_p + ".tmp", "w"), indent=1)
        os.replace(self.meta_p + ".tmp", self.meta_p)

    def save_sess(self):
        json.dump(self.sess, open(self.sess_p + ".tmp", "w"))
        os.replace(self.sess_p + ".tmp", self.sess_p)

    def sync_movie(self):
        r = self.live.cmd("movie")
        self.movie = Movie.from_server(r, self.movie.save)
        self.movie.write(self.movie_p, comment=self.name, rel_to=self.dir)
        if "poked=1" in r:
            self.meta["poked"] = True
        self.save_meta()

    def attach(self, src_trace=None, upto=None):
        if self.live:
            return self.live
        if RH.rhost_stale():
            RH.cmd_build()
        s = json.load(open(self.sess_p)) if os.path.exists(self.sess_p) else None
        if s and sess_alive(s) and s.get("bin") == RH.exe_sha12():
            try:
                lv = Live(s["port"])
                if int(Live.kv(lv.cmd("ping"))["frame"]) == self.movie.frame:
                    self.live, self.sess = lv, s
                    return lv
                lv.close()
            except (OSError, SessionEnded):
                pass
        if s:
            kill_session(s)
            if s.get("snaps") or s.get("mark") is not None:
                print("[the session was rebuilt (it ended, or rhost was rebuilt): its savestates are gone — checkpoints load by replay]")
        t0 = time.time()
        if RH.rhost_stale():
            RH.cmd_build()
        h = spawn_live(self.name, self.movie, upto=upto, src_trace=src_trace)
        try:
            self.live = Live(h["port"])
            k = Live.kv(self.live.cmd("ping"))
        except BaseException:
            kill_session(h)
            raise
        want = upto if upto is not None else self.movie.frame
        if not src_trace and int(k["frame"]) != want:
            raise SystemExit(f"the replayed session is at frame {k['frame']}, the movie at {want} (see {h['rundir']}/rhost.log on {h['host']})")
        self.sess = dict(h, epoch=int(k["epoch"]), snaps={}, mark=None, bin=RH.exe_sha12())
        self.save_sess()
        if time.time() - t0 > 5:
            print(f"[session on {h['host']}: replayed to frame {k['frame']} in {time.time() - t0:.1f}s]")
        return self.live

    def stop(self):
        s = json.load(open(self.sess_p)) if os.path.exists(self.sess_p) else None
        if s:
            kill_session(s)
            os.remove(self.sess_p)

    def epoch_check(self, r):
        e = Live.kv(r).get("epoch")
        if e and int(e) != self.sess["epoch"]:
            self.sess.update(epoch=int(e), snaps={}, mark=None)

    def snap(self):
        r = self.live.cmd("snap", check=False)
        if not r.startswith("ok"):
            return None
        self.epoch_check(r)
        return int(Live.kv(r)["id"])

    def sid_ok(self, u):
        return bool(self.sess and u.get("sid") is not None and u.get("pid") == self.sess["pid"] and u.get("epoch") == self.sess["epoch"])

    def push_undo(self, tail=False):
        u = {"sid": self.snap() if self.live else None, "pid": self.sess and self.sess["pid"], "epoch": self.sess and self.sess["epoch"],
             "frame": self.movie.frame, "cks": dict(self.meta.get("checkpoints", {})), "tail": None}
        if tail:
            os.makedirs(os.path.join(self.dir, "undo"), exist_ok=True)
            u["tail"] = f"undo/{int(time.time() * 1000)}-f{self.movie.frame}.jsonl"
            self.movie.write(os.path.join(self.dir, u["tail"]), comment=self.name + " (undo copy)", rel_to=self.dir)
        stack = self.meta.setdefault("undo", [])
        stack.append(u)
        while len(stack) > 8:
            old = stack.pop(0)
            if self.sid_ok(old):
                self.live.cmd(f"free {old['sid']}", check=False)
            if old.get("tail") and os.path.exists(os.path.join(self.dir, old["tail"])):
                os.remove(os.path.join(self.dir, old["tail"]))
        self.save_meta()

    def screen(self):
        w, h = self.ev("u32(%d)" % VA_SCREEN_W, "u32(%d)" % VA_SCREEN_H)
        return (w, h) if (w in (800, 1024, 1280) and h in (600, 768, 1024)) or f"--game-size {w}x{h}" in os.environ.get("RD_EXTRA", "") else (1280, 1024)

    def ev(self, *exprs):
        return eval_exprs(self.attach(), self.vars, list(exprs))

    def status_line(self):
        lv = self.attach()
        k = Live.kv(lv.cmd("ping"))
        names = [n for n, d in self.vars.defs.items() if d.get("status")]
        vals = self.ev(*names) if names else []
        s = f"frame {k['frame']}  iter {k['iter']}  rng {k['rng']}  mouse {k['mouse']}  " + "  ".join(f"{n}={fmt(v)}" for n, v in zip(names, vals))
        if k.get("busy") == "1":
            s += "  [a retail worker thread is alive: no savestates until it ends]"
        if self.meta.get("poked"):
            s += "  [POKED: memory was written by hand — this run's movie does not reproduce it]"
        return s

    def play(self, spec, until=None, avoid=None, watch=(), every=0, quiet=False, rows=40, undo=True):
        lv = self.attach()
        ops = Spec(lambda e: lv.prog(self.vars.program(e)), self.screen()).ops(spec)
        if undo:
            self.push_undo()
        cmd = f"run {ops}"
        if until:
            cmd += f" u={lv.prog(self.vars.program(until))}"
        if avoid:
            cmd += f" a={lv.prog(self.vars.program(avoid))}"
        ev_names = [n for n, d in self.vars.defs.items() if d.get("event")][:MAX_SAMPLED - len(watch)]
        cols = list(watch) + ev_names
        if cols:
            ids = [lv.prog(self.vars.program(e)) for e in cols]
            cmd += " s=" + ",".join(map(str, ids)) + f" e={every if (every and watch) else 1}"
        r = lv.cmd(cmd)
        k = Live.kv(r)
        self.sync_movie()
        self.save_sess()
        out = {"ran": int(k["ran"]), "stop": k["stop"], "frame": int(k["frame"]), "rows": [], "events": []}
        if cols and k.get("samples"):
            prev = None
            for row in filter(None, k["samples"].split(";")):
                p = row.split(":")
                f, vals = int(p[0]), [num(float(x)) for x in p[1:]]
                if watch:
                    out["rows"].append((f, vals[:len(watch)]))
                evs = vals[len(watch):]
                if prev is not None:
                    for n, a, b in zip(ev_names, prev, evs):
                        if a != b:
                            out["events"].append((f, n, a, b))
                prev = evs
        if not quiet:
            print(f"ran {out['ran']} ticks ({out['stop']})  " + self.status_line())
            for f, n, a, b in out["events"][:60]:
                print(f"  f{f}: {n} {fmt(a)} → {fmt(b)}")
            if len(out["events"]) > 60:
                print(f"  … {len(out['events']) - 60} more events")
            if watch:
                print("  frame  " + "  ".join(watch))
                for f, vals in out["rows"][-rows:]:
                    print(f"  {f:6d} " + "  ".join(fmt(v) for v in vals))
        return out

    def load_frame(self, frame, sid=None, movie=None):
        if sid is not None and self.live:
            r = self.live.cmd(f"restore {sid}", check=False)
            if r.startswith("ok") and int(Live.kv(r)["frame"]) == frame:
                self.sync_movie()
                return "savestate"
        if self.live:
            self.live.close()
        self.stop()
        self.live = None
        self.movie = (movie or self.movie).truncated(frame)
        self.movie.write(self.movie_p, comment=self.name, rel_to=self.dir)
        self.save_meta()
        self.attach()
        return "replay"

    def close(self):
        if self.live:
            self.live.close()
            self.live = None
        if self.lock:
            self.lock.close()
            self.lock = None


# ------------------------------------------------------------------ commands
def resolve_start(src):
    """--from → (movie, trace to replay or None, frame to replay to or None)"""
    if src == "fresh":
        return Movie(None, [], 0), None, None
    if src.startswith("end:"):
        return Movie(RH.end_save(src[4:]), [], 0), None, None
    if src.startswith("save:"):
        return Movie(RH.save_arg(src[5:]), [], 0), None, None
    m = re.fullmatch(r"([A-Za-z0-9._-]+)(?::([A-Za-z0-9._-]+)|@(\d+))?", src)
    if not m:
        raise SystemExit(f"--from {src!r}: fresh | SCENARIO[@F] | end:SCENARIO | save:SHA | RUN[:CK|@F]")
    name, ck, at = m.group(1), m.group(2), m.group(3)
    if os.path.exists(os.path.join(RUNS, name, "meta.json")):
        other = Run(name, lock=False)
        f = other.meta["checkpoints"][ck][0] if ck else int(at) if at else other.movie.frame
        if ck and ck not in other.meta.get("checkpoints", {}):
            raise SystemExit(f"run {name} has no checkpoint {ck!r}")
        return other.movie.truncated(f), None, None
    if os.path.exists(os.path.join(RH.SCEN, name, "trace.jsonl")):
        tr, save = RH.scenario_inputs(name)
        last = max([json.loads(l).get("frame", 0) for l in open(tr) if l.strip().startswith("{") and '"frame"' in l] or [0])
        return Movie(save, [], 0), tr, int(at) if at else last
    raise SystemExit(f"--from {src!r}: no run or scenario of that name")


def cmd_new(a):
    d = os.path.join(RUNS, a.run)
    if os.path.exists(os.path.join(d, "meta.json")):
        if not a.force:
            raise SystemExit(f"run {a.run} exists (--force replaces it)")
        old = Run(a.run)
        old.stop()
        old.close()
        shutil.rmtree(d)
    movie, tr, upto = resolve_start(a.from_)
    r = Run(a.run, create=True)
    r.movie = movie
    r.meta = {"from": a.from_, "checkpoints": {}, "poked": False, "created": time.strftime("%Y-%m-%d %H:%M:%S")}
    r.movie.write(r.movie_p, comment=a.run, rel_to=r.dir)
    r.save_meta()
    r.attach(src_trace=tr, upto=upto)
    r.sync_movie()
    print(f"run {a.run}: from {a.from_}  " + r.status_line())
    r.close()


def cmd_play(a):
    r = Run(a.run)
    r.play(a.spec, until=a.until, avoid=a.avoid, watch=split_top(a.watch) if a.watch else (), every=a.every, rows=a.rows)
    r.close()


def cmd_click(a):
    k = ("rc" if a.right else "c") + ("g" if a.game else "")
    r = Run(a.run)
    r.play(f"{k}:{a.x},{a.y} .{a.wait}", until=a.until)
    r.close()


def cmd_key(a):
    r = Run(a.run)
    r.play(f"k:{a.key} .{a.wait}", until=a.until)
    r.close()


def cmd_type(a):
    r = Run(a.run)
    r.play(f"t:{shlex.quote(a.text)} .{a.wait}")
    r.close()


def screen_text(r, age=0):
    lv = r.attach()
    k = Live.kv(lv.cmd(f"text {age}"))
    w, h = r.screen()
    sc = 1280.0 / w
    oy = (1024 - h * sc) / 2
    rows = []
    for row in filter(None, k.get("rows", "").split(";")):
        x, y, wd, font, mode, it, hx = row.split(":", 6)
        s = bytes.fromhex(hx).decode("cp1252", errors="replace")
        rows.append({"x": int(x), "y": int(y), "w": int(wd), "cx": int(round(int(x) * sc)), "cy": int(round(int(y) * sc + oy)), "font": font, "mode": int(mode),
                     "iter": int(it), "s": s})
    return rows, (w, h)


def cmd_text(a):
    r = Run(a.run)
    rows, (w, h) = screen_text(r, 0 if a.all else a.age)
    it = int(Live.kv(r.live.cmd("ping"))["iter"])
    rows.sort(key=lambda t: (t["y"], t["x"]))
    print(f"screen {w}x{h} (game coords; click with cg:X,Y — or c: at the client coords in [ ])")
    try:
        rx = re.compile(a.grep, re.I) if a.grep else None
    except re.error as e:
        raise SystemExit(f"--grep: bad regex {a.grep!r}: {e}")
    for t in rows:
        if rx and not rx.search(t["s"]):
            continue
        al = {2: " right", 3: " centre"}.get(t["mode"], "")
        age = it - t["iter"]
        print(f"  ({t['x']:4d},{t['y']:4d}) [{t['cx']:4d},{t['cy']:4d}]{al:7s} {t['s']}" + (f"   (drawn {age} ticks ago)" if age > 2 else ""))
    if not rows:
        print(f"  (no text drawn in the last {a.age} ticks — sprite-only screens: `rd look`; panels drawn once: --age 200 / --all)")
    r.close()


def cmd_status(a):
    r = Run(a.run)
    print(r.status_line())
    r.close()


def cmd_eval(a):
    r = Run(a.run)
    for e, v in zip(a.exprs, r.ev(*a.exprs)):
        print(f"{e} = {fmt(v)}" + (f"  (0x{int(v) & 0xffffffff:x})" if isinstance(v, int) and abs(v) > 9 else ""))
    r.close()


def png_crop(src, dst, box, scale):
    try:
        from PIL import Image
    except ImportError:
        shutil.copy(src, dst)
        return
    im = Image.open(src)
    if box:
        x, y, w, h = box
        im = im.crop((x, y, x + w, y + h))
    if scale != 1:
        im = im.resize((max(1, int(im.width * scale)), max(1, int(im.height * scale))), Image.NEAREST if scale > 1 else Image.BILINEAR)
    im.save(dst)


def shot_now(r, tag):
    lv = r.attach()
    rel = f"view_{tag}.png"
    lv.cmd(f"shot {sess_path(r.sess, rel)}")
    os.makedirs(os.path.join(r.dir, "view"), exist_ok=True)
    dst = os.path.join(r.dir, "view", f"{tag}.png")
    if not sess_fetch(r.sess, rel, dst):
        raise SystemExit("the session wrote no picture (no back buffer yet?)")
    return dst


def cmd_look(a):
    r = Run(a.run)
    if a.at is not None:                       # an earlier frame: a side session replays to it
        side = Run.__new__(Run)
        side.__dict__.update(name=f"{a.run}-look", dir=r.dir, movie=r.movie.truncated(a.at), vars=r.vars, live=None, sess=None,
                             sess_p=os.path.join(r.dir, ".look-session.json"), meta=r.meta, lock=None, movie_p=os.path.join(r.dir, ".look-movie.jsonl"))
        try:
            side.attach()
            path = shot_now(side, f"f{a.at:06d}")
        finally:
            side.stop()
    else:
        path = shot_now(r, f"f{r.movie.frame:06d}")
    if a.zoom or a.scale != 1:
        box = tuple(int(x) for x in a.zoom.split(",")) if a.zoom else None
        out = path.replace(".png", "_zoom.png")
        png_crop(path, out, box, a.scale if a.scale != 1 else (3 if box else 1))
        path = out
    print(path)
    r.close()


def cmd_strip(a):
    """shots of this movie at frames FROM..TO every N, in a side session, as one contact sheet"""
    r = Run(a.run)
    frames = list(range(a.from_, a.to + 1, a.every))
    side = Run.__new__(Run)
    side.__dict__.update(name=f"{a.run}-strip", dir=r.dir, movie=r.movie.truncated(frames[0]), vars=r.vars, live=None, sess=None,
                         sess_p=os.path.join(r.dir, ".strip-session.json"), meta=r.meta, lock=None, movie_p=os.path.join(r.dir, ".strip-movie.jsonl"))
    paths = []
    try:
        lv = side.attach()
        # the rest of the movie's messages are replayed from the trace the side session got: give it the whole movie
        side.stop()
        side.live = None
        h = spawn_live(side.name, r.movie, upto=frames[0], keep_trace=True)   # the movie keeps replaying past FROM
        side.sess, side.live = h, Live(h["port"])
        for f in frames:
            k = Live.kv(side.live.cmd("ping"))
            cur = int(k["frame"])
            if f > cur:
                side.live.cmd(f"run w:{f - cur}")
            paths.append(shot_now(side, f"s{f:06d}"))
    finally:
        kill_session(side.sess)
    try:
        from PIL import Image
        ims = [Image.open(p).resize((320, 256)) for p in paths]
        cols = min(4, len(ims))
        sheet = Image.new("RGB", (320 * cols, 256 * ((len(ims) + cols - 1) // cols)))
        for i, im in enumerate(ims):
            sheet.paste(im, ((i % cols) * 320, (i // cols) * 256))
        out = os.path.join(r.dir, "view", f"strip_{a.from_}_{a.to}.png")
        sheet.save(out)
        print(out)
    except ImportError:
        print("\n".join(paths))
    r.close()


def ram_addr(t):
    """a VA in hex ('2123520c', '0x2123520c'); refuses what is not a 32-bit hex number instead of sending it on"""
    try:
        va = int(t, 16)
    except ValueError:
        raise SystemExit(f"rd ram: {t!r} is not a hex address (addresses are hex: 0x... or bare hex)")
    if not 0 <= va <= 0xffffffff:
        raise SystemExit(f"rd ram: {t!r} = 0x{va:x} is past 32 bits (a decimal number read as hex? addresses are hex)")
    return va


def ram_bytes(lv, va, n):
    h = lv.cmd(f"r {va:x} {n}")
    if not h.startswith("ok"):
        raise SystemExit(f"rd ram: {h.strip()}")
    return bytes.fromhex(h[3:])


def cmd_ram(a):
    r = Run(a.run)
    lv = r.attach() if a.sub != "list" else None
    if a.sub == "list":
        for n, d in sorted(r.vars.defs.items()):
            src = d.get("expr") or f"{d.get('type', 's32')} @ {d['addr']}"
            print(f"  {n:18s} {src:40s} {d.get('note', '')}")
    elif a.sub == "read":
        va, n = ram_addr(a.args[0]), int(a.args[1], 0) if len(a.args) > 1 else 64
        b = ram_bytes(lv, va, n)
        for i in range(0, len(b), 16):
            ch = b[i:i + 16]
            print(f"  {va + i:08x}  {ch.hex(' '):48s}  {''.join(chr(c) if 32 <= c < 127 else '.' for c in ch)}")
    elif a.sub == "dwords":
        va, n = ram_addr(a.args[0]), int(a.args[1], 0) if len(a.args) > 1 else 16
        b = ram_bytes(lv, va, 4 * n)
        import struct
        for i in range(n):
            v = struct.unpack_from("<I", b, 4 * i)[0]
            f = struct.unpack_from("<f", b, 4 * i)[0]
            print(f"  {va + 4 * i:08x}  {v:08x}  {v if v < 1 << 31 else v - (1 << 32):12d}  {f:.6g}")
    elif a.sub == "str":
        va = ram_addr(a.args[0])
        b = ram_bytes(lv, va, 256)
        print(b.split(b"\0")[0].decode("cp1252", errors="replace"))
    elif a.sub == "define":
        name = a.args[0]
        if a.expr and a.addr:
            raise SystemExit("define: --expr or --addr, not both")
        if a.expr and a.type != "s32":
            raise SystemExit("define: --type applies to --addr; with --expr write the read in it, e.g. --expr \"f32(0x6de4a0 + 8)\"")
        d = {"expr": a.expr} if a.expr else {"addr": a.addr, "type": a.type}
        if a.note:
            d["note"] = a.note
        if a.status:
            d["status"] = True
        if a.event:
            d["event"] = True
        r.vars.define(name, d)
        print(f"{name} = {fmt(r.ev(name)[0])}  (this run's vars.json)")
    elif a.sub == "mark":
        sid = r.snap()
        if sid is None:
            raise SystemExit("no savestate now (a retail worker thread is alive?) — step on and mark again")
        r.sess["mark"] = sid
        r.save_sess()
        print(f"marked (savestate {sid}, frame {r.movie.frame})")
    elif a.sub == "diff":
        if r.sess.get("mark") is None:
            raise SystemExit("no mark (rd ram R mark first)")
        cmd = f"diff {r.sess['mark']} max=20000" + (f" lo={a.lo}" if a.lo else "") + (f" hi={a.hi}" if a.hi else "")
        k = Live.kv(lv.cmd(cmd))
        rows = [tuple(int(x, 16) for x in t.split(":")) for t in filter(None, k.get("d", "").split(","))]
        noise = set()
        if a.minus:
            p = os.path.join(r.dir, f"diff_{a.minus}.json")
            noise = set(json.load(open(p))) if os.path.exists(p) else set()
        rows = [x for x in rows if x[0] not in noise]
        if a.save:
            json.dump([x[0] for x in rows], open(os.path.join(r.dir, f"diff_{a.save}.json"), "w"))
        import struct
        print(f"{len(rows)} dwords changed (of n={k.get('n')}){' minus ' + a.minus if a.minus else ''}")
        for va, was, now in rows[:a.show]:
            f0, f1 = struct.unpack("<f", struct.pack("<I", was))[0], struct.unpack("<f", struct.pack("<I", now))[0]
            sv = lambda v: v if v < 1 << 31 else v - (1 << 32)
            print(f"  {va:08x}  {was:08x} → {now:08x}   {sv(was):11d} → {sv(now):<11d}  {f0:.5g} → {f1:.5g}")
    else:
        raise SystemExit("rd ram R list | read VA [N] | dwords VA [N] | str VA | define NAME .. | mark | diff")
    r.close()


SCHED_NAMES = {1: "loan", 2: "election", 3: "child lottery", 5: "trial", 6: "weekly", 7: "feast",
               10: "auction", 13: "weather (daily)", 17: "contract", 18: "expedition return", 22: "broker",
               26: "merchant walk", 27: "mission script", 32: "Diet", 33: "Hanse Day", 35: "boycott", 36: "blockade",
               46: "council motion", 48: "Hanse Day event", 49: "motion decided", 50: "Alderman mission",
               52: "pirate-hunt fleet", 53: "port reopen", 54: "building auction", 56: "re-election notice"}


def cmd_sched(a):
    """the scheduler pool [0x6dd73c] (24-byte records: +0 due tick, +4 next u16, +6 type u16, +8.. payload), the due
    list in order. Header: +0 base, +8 due head u16, +0xa free head u16, +0xc size u16 (game-world-tick.md quirk #73)"""
    import struct
    r = Run(a.run)
    lv = r.attach()
    hdr = ram_bytes(lv, 0x6dd73c, 16)
    base, head, free, size = struct.unpack_from("<I", hdr, 0)[0], *struct.unpack_from("<HHH", hdr, 8)
    tick = struct.unpack("<I", ram_bytes(lv, 0x6de4b4, 4))[0]
    pool = ram_bytes(lv, base, 24 * size)
    rows, seen, i = [], set(), head
    while i < size and i not in seen:
        seen.add(i)
        due, nxt, typ = struct.unpack_from("<IHH", pool, 24 * i)
        rows.append((i, due, typ, pool[24 * i + 8:24 * i + 24]))
        i = nxt
    want = set(a.type or [])
    if a.all:  # records off the due list that still carry a type (none expected: the pump recycles to 0xffff)
        rows += [(j, *struct.unpack_from("<I2xH", pool, 24 * j), pool[24 * j + 8:24 * j + 24]) for j in range(size)
                 if j not in seen and struct.unpack_from("<H", pool, 24 * j + 6)[0] != 0xffff]
    print(f"scheduler: {len(seen)} due of {size} slots (free head {free}), tick 0x{tick:x} = day {tick >> 8}")
    for i, due, typ, pl in rows:
        if want and typ not in want:
            continue
        dd = (due - tick) / 256 if due >= tick else -(tick - due) / 256
        print(f"  [{i:4d}] type {typ:3d} {SCHED_NAMES.get(typ, ''):18s} due 0x{due:08x} ({dd:+8.1f} d)  {pl.hex(' ')}"
              + ("" if i in seen else "  (off list)"))
    r.close()


def cmd_ck(a):
    r = Run(a.run)
    cks = r.meta.setdefault("checkpoints", {})
    if a.op == "list":
        for n, (f, sid, pid, ep) in sorted(cks.items(), key=lambda x: x[1][0]):
            print(f"  {n:16s} f{f}")
    elif a.op == "save":
        r.attach()
        sid = r.snap()
        cks[a.name] = [r.movie.frame, sid, r.sess["pid"], r.sess["epoch"]]
        r.save_meta()
        r.save_sess()
        print(f"checkpoint {a.name} = frame {r.movie.frame}" + ("" if sid else " (no savestate now: loads by replay)"))
    elif a.op == "load":
        if a.name not in cks:
            raise SystemExit(f"no checkpoint {a.name!r}")
        f, sid, pid, ep = cks[a.name]
        r.attach()
        r.push_undo(tail=True)
        how = r.load_frame(f, sid if (r.sess and pid == r.sess["pid"] and ep == r.sess["epoch"]) else None)
        r.meta["checkpoints"] = {k: v for k, v in cks.items() if v[0] <= f}
        r.save_meta()
        print(f"at checkpoint {a.name} (frame {f}, by {how})  " + r.status_line())
    r.close()


def cmd_undo(a):
    r = Run(a.run)
    stack = r.meta.get("undo", [])
    if not stack:
        raise SystemExit("nothing to undo")
    u = stack.pop()
    r.attach()
    mv = Movie.load(os.path.join(r.dir, u["tail"])) if u.get("tail") else None
    how = r.load_frame(u["frame"], u["sid"] if r.sid_ok(u) else None, movie=mv)
    r.meta["checkpoints"] = u["cks"]
    r.save_meta()
    print(f"undone (frame {u['frame']}, by {how})  " + r.status_line())
    r.close()


def cmd_search(a):
    r = Run(a.run)
    lv = r.attach()
    V = r.vars
    spec = Spec(lambda e: lv.prog(V.program(e)), r.screen())
    acts = a.actions or [".10"]
    act_ops = "|".join(spec.ops(s).replace(",", "+") for s in acts)
    goal = lv.prog(V.program(a.goal, "--goal"))
    cells = [lv.prog(t) for t in V.compile_tuple(a.cell or "(frame // 50,)")]
    cmd = f"explore g={goal} c={','.join(map(str, cells))} acts={act_ops} t={int(a.time_limit * 1000)} refine={int(a.refine * 1000)} maxlen={a.maxlen}"
    if a.avoid:
        cmd += f" a={lv.prog(V.program(a.avoid, '--avoid'))}"
    if a.score:
        cmd += f" score={lv.prog(V.program(a.score, '--score'))} greed={a.greed}"
    if a.hold:
        cmd += f" hold={a.hold}" + (" hacts=" + "|".join(spec.ops(s).replace(",", "+") for s in a.hold_actions) if a.hold_actions else "")
    if a.seed is not None:
        cmd += f" seed={a.seed}"
    apply = a.apply or a.apply_best
    if apply:
        r.push_undo()
    t0 = time.time()
    res = lv.cmd(cmd, check=False)
    k = Live.kv(res)
    if not res.startswith("ok"):
        raise SystemExit(f"search: {res}")
    found = k.get("found") == "1"
    print(f"found: {'yes' if found else 'no'}  ticks={k.get('ticks_to_goal')} cells={k.get('cells')} searched={k.get('ticks')} ticks in {time.time() - t0:.1f}s"
          + (f"  newest={k.get('newest')}" if not found else ""))
    path = k.get("path") if found else (k.get("bpath") if a.apply_best else None)
    if found or path:
        if a.save:
            open(a.save, "w").write(path or "")
        if apply and path:
            r.live.cmd(f"run {path}")
            print(("applied the path" if found else f"applied the best-scored path (score {k.get('bscore')})") + ".  " + r.status_line())
    if apply:
        r.sync_movie()
        if not path:
            r.meta["undo"].pop()
            r.save_meta()
    r.save_sess()
    r.close()


def load_task(path):
    """tasks/*.md: `start:` line, `steps:` list of predicates (one per line, `- `), `forbid:` lines"""
    t = {"start": None, "steps": [], "forbid": []}
    cur = None
    for line in open(path):
        s = line.strip()
        m = re.match(r"^(start|steps|forbid):\s*(.*)$", s)
        if m:
            cur = m.group(1)
            if cur == "start":
                t["start"] = m.group(2).strip().strip("`")
            elif m.group(2):
                t[cur].append(m.group(2).strip().strip("`"))
            continue
        if cur in ("steps", "forbid") and s.startswith("- "):
            t[cur].append(s[2:].split("  #")[0].strip().strip("`"))
        elif s.startswith("#") or (s and not s.startswith("- ")):
            cur = None if not s.startswith("- ") else cur
    return t


def cmd_check(a):
    """the movie replayed in a FRESH session: every step must hold in order (each after the previous), no forbid ever"""
    r = Run(a.run, lock=False)
    task = load_task(a.task)
    h = spawn_live_queued(f"{a.run}-check", r.movie, "CHECK", upto=0, keep_trace=True)
    try:
        lv = Live(h["port"])
        V = r.vars
        k = Live.kv(lv.cmd("ping"))
        at = int(k["frame"])
        forbid = " or ".join(f"({x})" for x in task["forbid"]) if task["forbid"] else None
        fid = lv.prog(V.program(forbid)) if forbid else None
        ok = True
        for i, st in enumerate(task["steps"]):
            sid = lv.prog(V.program(st))
            hit = None
            while at < r.movie.frame:
                n = min(4000, r.movie.frame - at)
                res = Live.kv(lv.cmd(f"run w:{n} u={sid}" + (f" a={fid}" if fid is not None else "")))
                at = int(res["frame"])
                if res["stop"] == "until":
                    hit = at
                    break
                if res["stop"] == "avoid":
                    print(f"FAIL: forbid holds at frame {at} ({forbid})")
                    return 1
            if hit is None and float(Live.kv(lv.cmd(f"eval {sid}"))["v"]) != 0:
                hit = at
            if hit is None:
                print(f"FAIL: step {i + 1} `{st}` never holds (movie ends at {r.movie.frame})")
                ok = False
                break
            print(f"  step {i + 1} at frame {hit}: {st}")
        if ok and fid is not None and at < r.movie.frame:
            res = Live.kv(lv.cmd(f"run w:{r.movie.frame - at} a={fid}"))
            if res["stop"] == "avoid":
                print(f"FAIL: forbid holds at frame {res['frame']}")
                ok = False
        print("PASS" if ok else "FAIL")
        return 0 if ok else 1
    finally:
        kill_session(h)


def spawn_live_queued(tag, movie, what, **kw):
    """spawn_live, but when the host's pool is full (other agents' sessions) wait for a slot (20 × 15 s) rather than
    ending without a verdict — check and verify both (wave 13 / 17 asks: check said "not admitted")"""
    for attempt in range(20):
        try:
            return spawn_live(tag, movie, **kw)
        except NotAdmitted as e:
            if attempt == 19:
                raise SystemExit(f"{what} NOT RUN: {e}")
            print(f"[pool full — waiting for a slot ({attempt + 1}/20)]", flush=True)
            time.sleep(15)


def cmd_verify(a):
    """a fresh session replays the movie to its head: frame, rng and the semantic state hash must equal the live session's.
    A session that took savestates (any play / ck / mark does) runs under write tracking: a write fault's exception
    frame lands on the game stack below ESP and retail code reading an uninitialised local sees it (openrecet's
    "tracking residue"). When only the hash differs, a second clean replay decides: clean = clean → the movie is right."""
    r = Run(a.run)
    lv = r.attach()
    mine = Live.kv(lv.cmd("hash"))
    host = r.sess["host"]
    t0 = time.time()
    hs = []
    def replay_hash(tag):
        # the replay must run on the session's host
        h = spawn_live_queued(f"{a.run}-{tag}", r.movie, "VERIFY", host=host)
        try:
            return Live.kv(Live(h["port"]).cmd("hash"))
        finally:
            kill_session(h)
    theirs = replay_hash("verify")
    keys = ("frame", "rng", "sem")
    same = all(mine.get(x) == theirs.get(x) for x in keys)
    line = "  ".join(f"{x} {mine.get(x)}{'' if mine.get(x) == theirs.get(x) else ' / replay ' + str(theirs.get(x))}" for x in keys)
    if same:
        print(f"MATCH on {host} (replay {time.time() - t0:.1f}s): {line}")
    elif mine.get("frame") == theirs.get("frame") and mine.get("rng") == theirs.get("rng"):
        second = replay_hash("verify2")
        if second.get("sem") == theirs.get("sem"):
            print(f"MATCH on {host} (replays {time.time() - t0:.1f}s): two clean replays agree (frame {theirs['frame']} rng {theirs['rng']} "
                  f"sem {theirs['sem']}); the live session's hash ({mine.get('sem')}) carries write-tracking residue of its savestates")
            same = True
        else:
            print(f"DIFFER: two clean replays disagree ({theirs.get('sem')} / {second.get('sem')}) — nondeterminism: report it with the run name")
    else:
        print(f"DIFFER on {host}: {line}")
    if r.meta.get("poked"):
        print("  (the run was POKED: memory written by hand is not in the movie)")
    r.close()
    return 0 if same else 1


def cmd_movie(a):
    r = Run(a.run, lock=False)
    print(f"{r.movie_p}  ({len(r.movie.ops)} messages, head frame {r.movie.frame}, starts from {r.movie.save or 'fresh'})")


def cmd_endsave(a):
    """the disk state the session has now (its saves + P2.CFG) → a content-addressed blob (start other runs from it)"""
    r = Run(a.run)
    r.attach()
    tmp = os.path.join(r.dir, ".disk")
    shutil.rmtree(tmp, ignore_errors=True)
    if not sess_fetch(r.sess, "disk", tmp):
        raise SystemExit("the session has no disk dir")
    blob = RH.store_disk(tmp)
    shutil.rmtree(tmp, ignore_errors=True)
    if not blob:
        raise SystemExit("the disk is empty")
    sha = os.path.basename(blob)[:12]
    print(f"save:{sha}  {RH.blob_files(blob)}")
    r.meta.setdefault("endsaves", {})[str(r.movie.frame)] = os.path.basename(blob)
    r.save_meta()
    r.close()


def cmd_file(a):
    """the movie → tests/scenarios/NAME/trace.jsonl (frame-absolute, the run's start save as its savefile)"""
    r = Run(a.run, lock=False)
    if r.meta.get("poked"):
        raise SystemExit("a POKED run cannot be filed: its movie does not reproduce it")
    d = os.path.join(RH.SCEN, a.name)
    if os.path.exists(os.path.join(d, "trace.jsonl")) and not a.force:
        raise SystemExit(f"{d} exists (--force)")
    os.makedirs(d, exist_ok=True)
    r.movie.write(os.path.join(d, "trace.jsonl"), comment=f"{a.name} — rd run {a.run} (from {r.meta.get('from')})", rel_to=d)
    # the blobs this run's endsaves made: name their producer in the tracked saves index, so a lost blob is rebuilt
    # by replay (rhost.py scenario_inputs) — "NAME" when the endsave is the movie's end, else "NAME@F"
    for f, blob in sorted((r.meta.get("endsaves") or {}).items(), key=lambda kv: int(kv[0])):
        RH.saves_index_put(blob, a.name if int(f) >= r.movie.frame else f"{a.name}@{f}")
    print(f"filed {os.path.relpath(d, ROOT)}/trace.jsonl ({len(r.movie.ops)} messages, {r.movie.frame} frames) — "
          f"then: rhost.py det {a.name} -n 3; rhost.py corpus --check --bless-missing")


def cmd_market(a):
    """the Hanse's markets out of RAM, priced with retail's formulas (tools/drive/market.py)"""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import market as M
    r = Run(a.run)
    lv = r.attach()
    cache = {}
    def rd(va, n):
        k = (va, n)
        if k not in cache:
            cache[k] = ram_bytes(lv, va, n)
        return cache[k]
    w = M.World(rd)
    goods = []
    for g in (a.good or []):
        m = [i for i, n in enumerate(M.GOODS) if n.startswith(g.lower())]
        if not m:
            raise SystemExit(f"rd market: no good {g!r} (goods: {', '.join(M.GOODS)})")
        goods.append(m[0])
    view = a.view
    if view == "me":
        M.report_me(w)
    elif view == "prices":
        M.report_prices(w, [w.town(t) for t in a.town] if a.town else w.towns, goods)
    elif view == "best":
        M.report_best(w, goods)
    elif view == "plan":
        ship = None
        if a.ship is not None:
            ship = next((s for s in w.ships if s["id"] == a.ship), None)
        elif w.ships:
            ship = next((s for s in w.ships if s["town"] < w.ntowns), w.ships[0])
        src = w.town(a.town[0]) if a.town else (w.towns[ship["town"]] if ship and ship["town"] < w.ntowns else None)
        if src is None:
            raise SystemExit("rd market plan: the ship is at sea — name the town: --town NAME")
        space = a.space * 200 if a.space else (ship["free"] if ship else 36000)
        money = a.money if a.money is not None else w.money
        legs = [w.town(t) for t in a.to] if a.to else None
        M.report_plan(w, src, space, money, top=a.top, goods=goods or None, back=not a.oneway, legs=legs)
    elif view == "dist":
        ts = [w.town(t) for t in a.town] if a.town else w.towns
        print("sea steps (GAME_WORLD+0x6c) ~ days: " + f"{M.sea_days(1):.1f} d per 1, {M.sea_days(5):.1f} per 5")
        print(" " * 12 + " ".join(f"{t.name[:4]:>4s}" for t in w.towns))
        for t in ts:
            print(f"{t.name:12s}" + " ".join(f"{w.dist[t.id][u.id]:4d}" for u in w.towns))
    r.close()


def cmd_trade(a):
    """click a trade-window plan: 'buy iron:42 wine:35', 'sell all', 'sell fish:max', 'plan Malmo' (fill_plan).
    Works in any mode of the open trade window: buy = the left price / '<' column (x 476), sell = the right / '>' (532)."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import market as M
    r = Run(a.run)
    lv = r.attach()
    if r.ev("parch_vt")[0] != 0x66fea0:
        raise SystemExit("rd trade: the trade window is not open (Space in town; Tab first for the ship)")
    def world():
        return M.World(lambda va, n: ram_bytes(lv, va, n))
    w0 = world()
    def good(name):
        m = [g for g in range(20) if M.GOODS[g].startswith(name.lower())]
        if not m:
            raise SystemExit(f"rd trade: no good {name!r}")
        return m[0]
    want = a.ship if a.ship is not None else r.ev("sel_ship")[0]       # the window trades with the SELECTED ship
    ship = next((s for s in w0.ships if s["town"] < w0.ntowns and s["id"] == want), None)
    orders = []       # (side, good, count | 'max')
    toks = a.orders
    i = 0
    side = None
    while i < len(toks):
        t = toks[i]
        if t in ("buy", "sell"):
            side = t
        elif t == "plan":
            i += 1
            src = w0.towns[ship["town"]] if ship else w0.town(a.town)
            dst = w0.town(toks[i])
            space = ship["free"] if ship else 10 ** 9
            q, c, rv = M.fill_plan(src, dst, space, w0.money - a.keep)
            print(f"plan {src.name} -> {dst.name}: " + ", ".join(M.fmt_q(g, v) for g, v in q.items()) + f"  cost ~{c}, sells ~{rv}")
            orders += [("buy", g, v // M.unit(g)) for g, v in q.items()]
        elif t == "all" and side == "sell":
            if not ship:
                raise SystemExit("rd trade: sell all needs a docked ship")
            orders += [("sell", g, "max") for g in range(20) if ship["cargo"][g] > 0]
        elif ":" in t and side:
            gname, n = t.rsplit(":", 1)
            orders.append((side, good(gname.replace("_", " ")), "max" if n == "max" else int(n)))
        else:
            raise SystemExit(f"rd trade: bad token {t!r} (buy GOOD:N .. | sell GOOD:N|max .. | sell all | plan TOWN)")
        i += 1
    if not orders:
        raise SystemExit("rd trade: nothing to do")
    import pilot as P
    P.Pilot(r, lambda va, n: ram_bytes(lv, va, n), screen_text).click_orders(orders)
    w1 = world()
    print(f"money {w0.money} -> {w1.money} ({w1.money - w0.money:+d})")
    if ship:
        s1 = next(s for s in w1.ships if s["id"] == ship["id"])
        d = [(g, s1["cargo"][g] - ship["cargo"][g]) for g in range(20) if s1["cargo"][g] != ship["cargo"][g]]
        if d:
            print(f"ship {ship['name']}: " + ", ".join(f"{v / M.unit(g):+g} {M.GOODS[g]}" for g, v in d) + f"; hold free {s1['free'] // 200} bbl")
    for t, o in w1.offices.items():
        o0 = w0.offices.get(t)
        if o0:
            d = [(g, o["stock"][g] - o0["stock"][g]) for g in range(20) if o["stock"][g] != o0["stock"][g]]
            if d:
                print(f"office {w1.towns[t].name}: " + ", ".join(f"{v / M.unit(g):+g} {M.GOODS[g]}" for g, v in d))
    r.close()


def cmd_pilot(a):
    """the trading autopilot (tools/drive/pilot.py): sell → plan → buy → sail for one ship or the fleet, N port calls"""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import pilot as P
    r = Run(a.run)
    lv = r.attach()
    p = P.Pilot(r, lambda va, n: ram_bytes(lv, va, n), screen_text)
    w = p.world()
    if a.reserve:
        town, _, goods = a.reserve.partition(":")
        p.reserve = {(w.town(town).id, next(g for g in range(20) if P.M.GOODS[g].startswith(k.strip().lower()))): int(v) * 1
                     for k, v in (kv.split("=") for kv in goods.split(","))}
    if a.ship:
        sids = a.ship
    else:
        sids = [s["id"] for s in w.ships if not s["auto"] and s["convoy"] == 0xffff and s["status"] in (0, 2, 3, 0xf)
                and s["hp"] * 2 > s["hpmax"]]
    avoid = {w.town(t).id for t in (a.avoid or [])}
    m0, f0, d0 = w.money, r.movie.frame, w.datestr()
    print(f"pilot {r.name}: ships {sids}, {d0}, money {m0}, keep {a.keep}, margin {a.margin}")
    calls, parked = 0, set()
    try:
        while calls < a.calls:
            w = p.world()
            docked = [s for s in sids if p.ship(w, s)["town"] < w.ntowns and p.ship(w, s)["status"] == 0 and s not in parked]
            if not docked:
                if all(s in parked for s in sids):
                    raise RuntimeError("every ship is parked (no money for cargo): sell office stock, take a loan, or lower --keep")
                docked = [s for s in p.wait_any([s for s in sids if s not in parked]) if s not in parked]
                if not docked:
                    raise RuntimeError("no ship docked within the wait")
            for sid in docked:
                to = a.to[calls] if a.to and calls < len(a.to) else None
                res = p.turn(sid, a.keep, a.margin, avoid, to=to, home_bias=a.home_bias)
                if res in ("parked", "stuck"):
                    parked.add(sid)
                else:
                    parked.clear()          # money came in: parked ships may buy again
                calls += 1
                if calls >= a.calls:
                    break
            if a.stop_money and p.world().money >= a.stop_money:
                break
            if a.until_date and p.world().date >= a.until_date:
                break
    except (RuntimeError, StopIteration) as e:
        print(f"pilot stopped: {e}")
    finally:
        p.save()
        w1 = p.world()
        cargo = sum(P.M.cargo_value(w1.towns[t], s["cargo"]) for s in w1.ships if s["id"] in sids
                    for t in [s["town"] if s["town"] < w1.ntowns else s["dest"]] if t < w1.ntowns)
        lost = [s["id"] for s in w1.ships if s["id"] in sids and s["town"] >= w1.ntowns and s["dest"] >= w1.ntowns]
        if lost:
            print(f"ships at sea with NO destination (send them by hand): {lost}")
        print(f"money {m0} -> {w1.money} ({w1.money - m0:+d}; + cargo aboard worth ~{cargo}) in {r.movie.frame - f0} frames, {d0} -> {w1.datestr()}")
        print(f"company value {w1.value}, home rank {w1.rank}, reputation {w1.rep:.2f}")
        r.close()


def cmd_wait(a):
    """fast-forward (F12, re-armed after every popup / docking ticker that resets it) until EXPR or a date; popups and
    messages are logged with their date and closed (pilot.py's close_windows), or stop on them (--stop-on-popup)"""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import pilot as P
    r = Run(a.run)
    lv = r.attach()
    p = P.Pilot(r, lambda va, n: ram_bytes(lv, va, n), screen_text, log=lambda s: None)
    conds = []
    if a.until:
        conds.append(f"({a.until})")
    if a.date:
        d, m, y = (int(v) for v in a.date.split("."))
        conds.append(f"(date >> 16) * 512 + ((date >> 8) & 0xff) * 32 + (date & 0xff) >= {y * 512 + (m - 1) * 32 + d}")
    if not conds:
        raise SystemExit("rd wait: give --until EXPR and/or --date D.M.YYYY")
    cond = " or ".join(conds)
    f0, d0 = r.movie.frame, p.world().datestr()
    seen = len(p.st.get("popups", []))
    why = "max frames"
    try:
        while r.movie.frame - f0 < a.max_frames:
            if p.ev(cond):
                why = "condition"
                break
            if p.ev("parch_open") == 1 and p.ev("speed_mode") != 1:
                if a.stop_on_popup:
                    why = "popup open"
                    break
                p.close_windows()
                for date, txt in p.st.get("popups", [])[seen:]:
                    print(f"  [{P.M.World(p.read).datestr() if date is None else date_str(date)}] {txt}")
                    if a.stop_on_popup_re and re.search(a.stop_on_popup_re, txt, re.I):
                        why = f"popup matched {a.stop_on_popup_re!r}"
                seen = len(p.st.get("popups", []))
                if why.startswith("popup matched"):
                    break
                continue
            if p.ev("speed_mode") != 1:
                p.play("k:f12 .2")
            step = min(20000, a.max_frames - (r.movie.frame - f0))
            if step <= 0:
                break
            p.play(f".{step}", until=f"{cond} or parch_open == 1 or speed_mode != 1")
    except RuntimeError as e:
        why = f"stopped: {e}"
    finally:
        p.save()
        if not a.keep_fast and p.ev("speed_mode") == 1:
            p.play(".5")
            if p.ev("speed_mode") == 1:
                p.play("k:f12 .5")
        w = p.world()
        print(f"wait {r.name}: {why} — {d0} -> {w.datestr()}, {r.movie.frame - f0} frames, frame {r.movie.frame}, "
              f"money {w.money}, speed_mode {p.ev('speed_mode')}, parch_open {p.ev('parch_open')}")
        r.close()


def date_str(d):
    return f"{d & 0xff} {['Jan','Feb','Mar','Apr','May','Jun','Jul','Aug','Sep','Oct','Nov','Dec'][(d >> 8) & 0xff]} {d >> 16}"


def cmd_stop(a):
    r = Run(a.run)
    r.stop()
    print(f"run {a.run}: session stopped (the run stays; the next command replays it)")
    r.close()


def cmd_ls(a):
    if not os.path.isdir(RUNS):
        return
    for n in sorted(os.listdir(RUNS)):
        p = os.path.join(RUNS, n, "meta.json")
        if not os.path.exists(p):
            continue
        m = json.load(open(p))
        sp = os.path.join(RUNS, n, "session.json")
        s = json.load(open(sp)) if os.path.exists(sp) else None
        live = f"live on {s['host']}" if s and sess_alive(s) else "-"
        print(f"  {n:24s} f{m.get('frame', 0):<7d} {live:16s} from {m.get('from')}")


def main():
    ap = argparse.ArgumentParser(prog="rd", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sp = ap.add_subparsers(dest="cmd", required=True)
    p = sp.add_parser("new"); p.add_argument("run"); p.add_argument("--from", dest="from_", required=True); p.add_argument("--force", action="store_true"); p.set_defaults(fn=cmd_new)
    p = sp.add_parser("play"); p.add_argument("run"); p.add_argument("spec"); p.add_argument("--until"); p.add_argument("--avoid")
    p.add_argument("--watch"); p.add_argument("--every", type=int, default=0); p.add_argument("--rows", type=int, default=40); p.set_defaults(fn=cmd_play)
    p = sp.add_parser("click"); p.add_argument("run"); p.add_argument("x"); p.add_argument("y"); p.add_argument("--game", action="store_true")
    p.add_argument("--right", action="store_true"); p.add_argument("--wait", type=int, default=10); p.add_argument("--until"); p.set_defaults(fn=cmd_click)
    p = sp.add_parser("key"); p.add_argument("run"); p.add_argument("key"); p.add_argument("--wait", type=int, default=10); p.add_argument("--until"); p.set_defaults(fn=cmd_key)
    p = sp.add_parser("type"); p.add_argument("run"); p.add_argument("text"); p.add_argument("--wait", type=int, default=5); p.set_defaults(fn=cmd_type)
    p = sp.add_parser("status"); p.add_argument("run"); p.set_defaults(fn=cmd_status)
    p = sp.add_parser("text"); p.add_argument("run"); p.add_argument("--age", type=int, default=2, help="rows drawn in the last N ticks (default 2: what is on screen now)")
    p.add_argument("--all", action="store_true", help="every row still known (one per screen position, the newest string)"); p.add_argument("--grep"); p.set_defaults(fn=cmd_text)
    p = sp.add_parser("eval"); p.add_argument("run"); p.add_argument("exprs", nargs="+"); p.set_defaults(fn=cmd_eval)
    p = sp.add_parser("look"); p.add_argument("run"); p.add_argument("--at", type=int); p.add_argument("--zoom"); p.add_argument("--scale", type=float, default=1)
    p.set_defaults(fn=cmd_look)
    p = sp.add_parser("strip"); p.add_argument("run"); p.add_argument("--from", dest="from_", type=int, required=True); p.add_argument("--to", type=int, required=True)
    p.add_argument("--every", type=int, default=25); p.set_defaults(fn=cmd_strip)
    p = sp.add_parser("ram"); p.add_argument("run"); p.add_argument("sub"); p.add_argument("args", nargs="*")
    p.add_argument("--addr"); p.add_argument("--type", default="s32"); p.add_argument("--expr"); p.add_argument("--note")
    p.add_argument("--status", action="store_true"); p.add_argument("--event", action="store_true")
    p.add_argument("--lo"); p.add_argument("--hi"); p.add_argument("--save"); p.add_argument("--minus"); p.add_argument("--show", type=int, default=60)
    p.set_defaults(fn=cmd_ram)
    p = sp.add_parser("sched", help="the scheduler pool [0x6dd73c] in due order: loans, contracts, missions, the Diet ...")
    p.add_argument("run"); p.add_argument("--type", type=lambda v: int(v, 0), action="append", help="only this type (repeatable; 0x.. ok)")
    p.add_argument("--all", action="store_true", help="also typed slots off the due list"); p.set_defaults(fn=cmd_sched)
    p = sp.add_parser("ck"); p.add_argument("run"); p.add_argument("op", choices=("save", "load", "list")); p.add_argument("name", nargs="?"); p.set_defaults(fn=cmd_ck)
    p = sp.add_parser("undo"); p.add_argument("run"); p.set_defaults(fn=cmd_undo)
    p = sp.add_parser("search"); p.add_argument("run"); p.add_argument("--goal", required=True); p.add_argument("--avoid"); p.add_argument("--cell")
    p.add_argument("--actions", nargs="+"); p.add_argument("--time-limit", type=float, default=60); p.add_argument("--refine", type=float, default=6)
    p.add_argument("--maxlen", type=int, default=6); p.add_argument("--score"); p.add_argument("--greed", type=float, default=3)
    p.add_argument("--hold", type=int); p.add_argument("--hold-actions", nargs="+"); p.add_argument("--seed", type=int)
    p.add_argument("--apply", action="store_true"); p.add_argument("--apply-best", action="store_true"); p.add_argument("--save")
    p.set_defaults(fn=cmd_search)
    p = sp.add_parser("check"); p.add_argument("run"); p.add_argument("task"); p.set_defaults(fn=cmd_check)
    p = sp.add_parser("verify"); p.add_argument("run"); p.set_defaults(fn=cmd_verify)
    p = sp.add_parser("movie"); p.add_argument("run"); p.set_defaults(fn=cmd_movie)
    p = sp.add_parser("endsave"); p.add_argument("run"); p.set_defaults(fn=cmd_endsave)
    p = sp.add_parser("file"); p.add_argument("run"); p.add_argument("name"); p.add_argument("--force", action="store_true"); p.set_defaults(fn=cmd_file)
    p = sp.add_parser("market", help="markets of every town from RAM: me | prices | best | plan | dist")
    p.add_argument("run"); p.add_argument("view", nargs="?", default="me", choices=("me", "prices", "best", "plan", "dist"))
    p.add_argument("--town", action="append", help="town name prefix (repeatable); plan: the buying town")
    p.add_argument("--good", action="extend", nargs="+", help="good name prefixes")
    p.add_argument("--to", action="append", help="plan: only these destinations")
    p.add_argument("--ship", type=int, help="plan: this ship id (default: the first docked ship)")
    p.add_argument("--space", type=int, help="plan: free hold in barrels (default: the ship's)")
    p.add_argument("--money", type=int, help="plan: budget (default: all your money)")
    p.add_argument("--top", type=int, default=8); p.add_argument("--oneway", action="store_true", help="plan: no return cargo")
    p.set_defaults(fn=cmd_market)
    p = sp.add_parser("trade", help="click buy / sell orders in the open trade window and report what moved")
    p.add_argument("run"); p.add_argument("orders", nargs="+", help="buy GOOD:N .. | sell GOOD:N|max .. | sell all | plan TOWN")
    p.add_argument("--ship", type=int); p.add_argument("--town"); p.add_argument("--keep", type=int, default=0, help="plan: money to keep back")
    p.set_defaults(fn=cmd_trade)
    p = sp.add_parser("pilot", help="trading autopilot: N legs (sell → plan → buy → sail) for one ship")
    p.add_argument("run"); p.add_argument("--calls", type=int, default=1, help="port calls (one ship: sell, buy, sail) before stopping")
    p.add_argument("--ship", type=int, nargs="+", action="extend", help="pilot these ships (--ship 120 113 or repeated; default: every idle own ship not on a route / in a convoy)")
    p.add_argument("--until-date", type=lambda v: (lambda d, m, y: (int(y) << 16) | ((int(m) - 1) << 8) | int(d))(*v.split(".")), help="stop once the date reaches D.M.YYYY (day-exact; wave 17 ask)")
    p.add_argument("--keep", type=int, default=2000, help="money never spent on cargo")
    p.add_argument("--margin", type=float, default=0.05, help="sell a good only above its cost basis * (1 + margin)")
    p.add_argument("--avoid", action="append", help="never sail here"); p.add_argument("--to", action="append", help="force leg i's destination")
    p.add_argument("--stop-money", type=int)
    p.add_argument("--reserve", help="never buy these below a stock, e.g. 'Luebeck:pitch=40,cloth=5' (shipyard materials)")
    p.add_argument("--home-bias", type=float, default=0.3, help="weight up trips that sell goods the home town is short of (reputation)")
    p.set_defaults(fn=cmd_pilot)
    p = sp.add_parser("wait", help="fast-forward (F12 kept armed) until EXPR / a date; popups logged + closed")
    p.add_argument("run"); p.add_argument("--until", help="stop on the tick this turns true")
    p.add_argument("--date", help="stop on D.M.YYYY (inclusive)")
    p.add_argument("--max-frames", type=int, default=200000)
    p.add_argument("--stop-on-popup", action="store_true", help="stop with any popup / message OPEN instead of closing it")
    p.add_argument("--stop-on-popup-re", help="close + log popups, but stop after one whose text matches RE")
    p.add_argument("--keep-fast", action="store_true", help="leave F12 on at the end (default: back to normal speed)")
    p.set_defaults(fn=cmd_wait)
    p = sp.add_parser("stop"); p.add_argument("run"); p.set_defaults(fn=cmd_stop)
    p = sp.add_parser("ls"); p.set_defaults(fn=cmd_ls)
    a = ap.parse_args()
    sys.exit(a.fn(a) or 0)


if __name__ == "__main__":
    main()
