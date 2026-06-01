#!/usr/bin/env python3
"""
tools/synth_trace.py — synthesize a deterministic WM_* input trace (the
`input.jsonl` replay schema) from high-level ops, so the agent can self-author
simple drives without a human recording.

The replayer (tools/frida_capture.py --input-trace, agent default
input_via_globals) decodes each entry's lparam as client coords
`x = lparam & 0xffff, y = (lparam>>16) & 0xffff` and pins the engine's logical
cursor globals (var_mouse_x/y) — so we only need correctly-packed lparams keyed
to engine frames. Mouse-safe: never touches the OS cursor.

Ops are `KIND:FRAME:ARGS`, repeatable via --op:

    move:FRAME:X,Y        WM_MOUSEMOVE to (X,Y) at engine frame FRAME
    click:FRAME:X,Y       a left click at (X,Y): a settle-move + WM_LBUTTONDOWN
                          at FRAME and WM_LBUTTONUP at FRAME+--hold
    down:FRAME:X,Y        WM_LBUTTONDOWN only
    up:FRAME:X,Y          WM_LBUTTONUP only
    key:FRAME:VK          WM_KEYDOWN(VK) at FRAME + WM_KEYUP at FRAME+--hold

A `click` auto-emits two settle WM_MOUSEMOVEs (FRAME-2, FRAME-1) so the hover
hit-test + cursor globals are pinned on the target before the button goes down
(the menu hit-tests the logical cursor, not the click lparam).

Example — click "Single Game" (item 2, screen centroid ~303,283) at frame 200:

    tools/synth_trace.py --out traces/click_single_game.jsonl \
        --op move:120:303,283 --op click:200:303,283
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

WM_MOUSEMOVE   = 0x0200
WM_LBUTTONDOWN = 0x0201
WM_LBUTTONUP   = 0x0202
WM_KEYDOWN     = 0x0100
WM_KEYUP       = 0x0101
MK_LBUTTON     = 0x0001

_NAMES = {WM_MOUSEMOVE: "WM_MOUSEMOVE", WM_LBUTTONDOWN: "WM_LBUTTONDOWN",
          WM_LBUTTONUP: "WM_LBUTTONUP", WM_KEYDOWN: "WM_KEYDOWN",
          WM_KEYUP: "WM_KEYUP"}


def lparam_xy(x: int, y: int) -> int:
    return ((y & 0xffff) << 16) | (x & 0xffff)


def parse_xy(s: str) -> tuple[int, int]:
    a, b = s.split(",")
    return int(a), int(b)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--op", action="append", default=[], metavar="KIND:FRAME:ARGS")
    ap.add_argument("--hold", type=int, default=2,
                    help="frames between button/key down and up (default %(default)s)")
    args = ap.parse_args(argv)

    events: list[dict] = []

    def emit(frame: int, msg: int, wparam: int, lparam: int):
        events.append({"frame": int(frame), "msg": msg, "wparam": wparam,
                       "lparam": lparam, "msg_name": _NAMES.get(msg, "")})

    for raw in args.op:
        try:
            kind, frame_s, arg = raw.split(":", 2)
            frame = int(frame_s)
        except ValueError:
            ap.error(f"bad --op {raw!r} (want KIND:FRAME:ARGS)")
        if kind in ("move", "down", "up", "click"):
            x, y = parse_xy(arg)
            lp = lparam_xy(x, y)
            if kind == "move":
                emit(frame, WM_MOUSEMOVE, 0, lp)
            elif kind == "down":
                emit(frame, WM_LBUTTONDOWN, MK_LBUTTON, lp)
            elif kind == "up":
                emit(frame, WM_LBUTTONUP, 0, lp)
            elif kind == "click":
                # settle the hover + cursor globals on the target first
                emit(max(0, frame - 2), WM_MOUSEMOVE, 0, lp)
                emit(max(0, frame - 1), WM_MOUSEMOVE, 0, lp)
                emit(frame, WM_LBUTTONDOWN, MK_LBUTTON, lp)
                emit(frame + args.hold, WM_LBUTTONUP, 0, lp)
        elif kind == "key":
            vk = int(arg, 0)
            emit(frame, WM_KEYDOWN, vk, 0x00000001)
            emit(frame + args.hold, WM_KEYUP, vk, 0xC0000001)
        else:
            ap.error(f"unknown op kind {kind!r} in {raw!r}")

    events.sort(key=lambda e: e["frame"])
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with args.out.open("w") as f:
        for i, e in enumerate(events, 1):
            f.write(json.dumps({"seq": i, **e}) + "\n")
    print(f"synth_trace: wrote {len(events)} events to {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
