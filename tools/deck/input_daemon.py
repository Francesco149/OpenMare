# deck-tool input daemon — runs as root ON THE DECK (tools/deck/deck copies it to /tmp and starts it on first use).
#
# One long-lived virtual keyboard (uinput, python-evdev ships with SteamOS).  Steam's UI swallows the
# first key from a NEW device (it switches its button glyphs to keyboard), so one-shot devices lose keys; a persistent
# device makes every later key count.  Gone at reboot; `deck input-stop` ends it.
#
# Protocol: one line per batch written to /tmp/deck_input.fifo:  "key TOKEN ... DONE_PATH"
#   TOKEN = name[:hold_ms] | wait:ms | move@X,Y click@ rclick@ mclick@ dclick@ (from the corner of the focused window), nudge@DX,DY | wheel@N | hold@KEY release@KEY ;  DONE_PATH is created when the batch is through; in it, the tokens nobody understood.
# No virtual gamepad: a persistent fake Xbox pad makes Steam treat it as an external controller (its "External
# Controller Translation" notice, and it can take the player-1 slot from the Deck's own controls).
#
# Keep-awake: while /tmp/deck_input.awake holds a number N, an F24 tap every N s (no game binds F24).  Every uinput
# event bumps gamescope's GAMESCOPE_INPUT_COUNTER root atom, the activity Steam's idle dim / screensaver / suspend
# timers watch (measured: one tap = +2).  `deck awake [N|off]` writes / removes the file.
import os
import threading
import time

from evdev import UInput, ecodes as e

FIFO = "/tmp/deck_input.fifo"

keys = {}
for k in dir(e):
    if k.startswith("KEY_"):
        v = getattr(e, k)
        if isinstance(v, int) and 0 < v < 0x100:
            keys.setdefault(k[4:].lower(), v)
keys.update({"esc": e.KEY_ESC, "escape": e.KEY_ESC, "return": e.KEY_ENTER, "ctrl": e.KEY_LEFTCTRL, "shift": e.KEY_LEFTSHIFT,
             "alt": e.KEY_LEFTALT})
kbd = UInput({e.EV_KEY: sorted(set(keys.values()))}, name="deck-tool keyboard")
# relative only: gamescope drops the motion of an absolute device, and the kernel makes a joystick of it
ptr = UInput({e.EV_KEY: [e.BTN_LEFT, e.BTN_RIGHT, e.BTN_MIDDLE], e.EV_REL: [e.REL_X, e.REL_Y, e.REL_WHEEL]}, name="deck-tool pointer")
BTN = {"click": e.BTN_LEFT, "rclick": e.BTN_RIGHT, "mclick": e.BTN_MIDDLE, "dclick": e.BTN_LEFT}

if not os.path.exists(FIFO):
    os.mkfifo(FIFO, 0o600)
with open("/tmp/deck_input.pid", "w") as f:
    f.write(str(os.getpid()))


AWAKE = "/tmp/deck_input.awake"
lock = threading.Lock()


def keep_awake():
    last = 0.0
    while True:
        time.sleep(5)
        try:
            every = float(open(AWAKE).read().strip() or 120)
        except (OSError, ValueError):
            continue
        if time.time() - last >= every:
            with lock:
                tap(kbd, e.EV_KEY, e.KEY_F24, 1, 0, 30)
            last = time.time()


threading.Thread(target=keep_awake, daemon=True).start()


def tap(dev, typ, code, on, off, ms):
    dev.write(typ, code, on); dev.syn(); time.sleep(ms / 1000)
    dev.write(typ, code, off); dev.syn()


def rel(dx, dy):
    while dx or dy:
        x, y = max(-10, min(10, dx)), max(-10, min(10, dy))
        ptr.write(e.EV_REL, e.REL_X, x); ptr.write(e.EV_REL, e.REL_Y, y); ptr.syn(); time.sleep(0.004)
        dx, dy = dx - x, dy - y


def pointer(what, arg):
    if what == "wheel":                                 # wheel@3 up, wheel@-3 down
        for _ in range(abs(int(arg))):
            ptr.write(e.EV_REL, e.REL_WHEEL, 1 if int(arg) > 0 else -1); ptr.syn(); time.sleep(0.05)
        return
    if what in ("hold", "release"):                     # hold@w wait:2000 release@w; also left, right, middle
        b = {"left": e.BTN_LEFT, "right": e.BTN_RIGHT, "middle": e.BTN_MIDDLE}.get(arg)
        d, c = (ptr, b) if b else (kbd, keys[arg.lower()])
        d.write(e.EV_KEY, c, int(what == "hold")); d.syn()
        return
    if what == "nudge":                                 # from where it is
        rel(*(int(v) for v in arg.split(",")))
        return
    if what != "move" and what not in BTN:
        raise KeyError(what)
    x, y = (int(v) for v in arg.split(","))             # from the corner of the focused window
    for _ in range(40):                                 # to the corner first: nobody tells us where it is
        ptr.write(e.EV_REL, e.REL_X, -60); ptr.write(e.EV_REL, e.REL_Y, -60); ptr.syn(); time.sleep(0.002)
    rel(x, y)
    for _ in range({"move": 0, "dclick": 2}.get(what, 1)):
        time.sleep(0.05); tap(ptr, e.EV_KEY, BTN[what], 1, 0, 60)


while True:
    with open(FIFO) as fifo:
        for line in fifo:
            tok = line.split()
            if len(tok) < 2:
                continue
            mode, spec, done, unknown = tok[0], tok[1:-1], tok[-1], []
            for s in spec:
                if s.startswith("wait:"):
                    time.sleep(int(s[5:]) / 1000)
                    continue
                if "@" in s:
                    try:
                        with lock:
                            pointer(*s.split("@", 1))
                    except (KeyError, ValueError):
                        unknown.append(s)
                    time.sleep(0.12)
                    continue
                k, _, ms = s.partition(":")
                ms = int(ms or 80)
                try:
                    with lock:
                        tap(kbd, e.EV_KEY, keys[k.lower()], 1, 0, ms)
                except KeyError:
                    unknown.append(s)
                time.sleep(0.12)
            with open(done + ".new", "w") as out:
                out.write(" ".join(unknown))
            os.rename(done + ".new", done)
