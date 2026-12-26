#!/usr/bin/env python3
"""pad.py: a virtual Xbox 360 pad for tests under wine (uinput; needs the group `input`).  Every program of this machine sees it while it exists, so it goes away after ten minutes at the latest.

  pad.py start                        makes the pad; start the game after it, or give the loader 3 seconds to find it
  pad.py do 'down down wait:500 a:300 rs:1,0:400 ls:0,-1:600 lt'
        a b x y lb rb ls3 rs3 start back up down left right lt rt, each with :MS held (60); rs / ls:X,Y:MS a stick pushed (+ is right, up); wait:MS
  pad.py stop"""
import fcntl
import os
import socket
import struct
import sys
import time

SOCK = os.path.join(os.environ.get("XDG_RUNTIME_DIR", "/tmp"), "om-pad.sock")
KEY = dict(a=0x130, b=0x131, x=0x133, y=0x134, lb=0x136, rb=0x137, back=0x13a, start=0x13b, guide=0x13c, ls3=0x13d, rs3=0x13e)
HAT = dict(left=(0x10, -1), right=(0x10, 1), up=(0x11, -1), down=(0x11, 1))
AXES = {0: (-32768, 32767), 1: (-32768, 32767), 3: (-32768, 32767), 4: (-32768, 32767), 2: (0, 255), 5: (0, 255), 0x10: (-1, 1), 0x11: (-1, 1)}


def serve():
    fd = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
    io = lambda nr, v: fcntl.ioctl(fd, 0x40045500 | nr, v)
    io(100, 1); io(100, 3)                              # UI_SET_EVBIT EV_KEY, EV_ABS
    for k in KEY.values():
        io(101, k)
    lo, hi = [0] * 64, [0] * 64
    for a, (l, h) in AXES.items():
        io(103, a); lo[a], hi[a] = l, h
    os.write(fd, struct.pack("80sHHHHi", b"Microsoft X-Box 360 pad", 3, 0x045e, 0x028e, 0x110, 0) + struct.pack("256i", *hi, *lo, *([0] * 128)))
    fcntl.ioctl(fd, 0x5501)                             # UI_DEV_CREATE

    def ev(t, c, v):
        os.write(fd, struct.pack("llHHi", 0, 0, t, c, v) + struct.pack("llHHi", 0, 0, 0, 0, 0))
    s = socket.socket(socket.AF_UNIX)
    if os.path.exists(SOCK):
        os.unlink(SOCK)
    s.bind(SOCK); s.listen(1); s.settimeout(600)
    try:
        while True:
            c, _ = s.accept()
            text = c.recv(4096).decode()
            if text == "stop":
                c.sendall(b"stopped"); break
            for w in text.split():
                name, *arg = w.split(":")
                if name == "wait":
                    time.sleep(int(arg[0]) / 1000)
                elif name in ("ls", "rs"):
                    x, y = (max(-1, min(1, float(v))) for v in arg[0].split(","))
                    a = 0 if name == "ls" else 3
                    ev(3, a, int(x * 32767)); ev(3, a + 1, int(-y * 32767)); time.sleep(int(arg[1]) / 1000); ev(3, a, 0); ev(3, a + 1, 0)
                else:
                    t = int(arg[0]) / 1000 if arg else 0.06
                    if name in KEY:
                        on, off = (1, KEY[name], 1), (1, KEY[name], 0)
                    elif name in HAT:
                        on, off = (3, *HAT[name]), (3, HAT[name][0], 0)
                    elif name in ("lt", "rt"):
                        on, off = (3, 2 if name == "lt" else 5, 255), (3, 2 if name == "lt" else 5, 0)
                    else:
                        c.sendall(f"no button {name}".encode()); break
                    ev(*on); time.sleep(t); ev(*off); time.sleep(0.12)
            else:
                c.sendall(b"done")
            c.close()
    except TimeoutError:
        pass
    fcntl.ioctl(fd, 0x5502)
    os.unlink(SOCK)


def say(text):
    s = socket.socket(socket.AF_UNIX); s.connect(SOCK); s.sendall(text.encode()); s.settimeout(120)
    print(s.recv(100).decode())


if len(sys.argv) < 2 or sys.argv[1] in ("-h", "--help"):
    print(__doc__)
elif sys.argv[1] == "start":
    if os.fork() == 0:
        os.setsid()
        for f in (0, 1, 2):
            os.dup2(os.open(os.devnull, os.O_RDWR), f)
        serve()
        os._exit(0)
    time.sleep(1); print("there" if os.path.exists(SOCK) else "no pad: /dev/uinput?")
else:
    say("stop" if sys.argv[1] == "stop" else sys.argv[2])
