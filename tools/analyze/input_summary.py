#!/usr/bin/env python3
"""Condense a runs/<dir>/input.jsonl into a sparse human-readable trace.

The recorder (--record-input in tools/frida_capture.py) writes one line per
WM_* message the engine consumed via DispatchMessage*. That's lossless and
useful, but typical 30-second turbo runs produce 30000-100000 lines
dominated by WM_MOUSEMOVE — useless to eyeball.

This script reads input.jsonl and emits the sparse trace: every press / key
event with the most-recent mouse position. The default output is a fixed-
column text table; --json switches to JSONL on stdout, useful as input to
the eventual replay path.

Usage:
    nix develop --command python3 tools/analyze/input_summary.py \\
        runs/<dir>/input.jsonl [--json] [--include-moves N] [--include-ups]

Default filtering rules:
    * Drop WM_MOUSEMOVE (mouse position is carried forward implicitly)
    * Keep all *_DOWN / WM_CHAR / WM_KEYUP / WM_*BUTTON*UP / wheel events
    * Mouse position at event time = lParam-decoded (client coords) for
      mouse events, last-known move position for key / wheel events.

With --include-moves N, every Nth WM_MOUSEMOVE is also kept (handy for
drag-path debugging). --include-ups keeps WM_KEYUP / button-up events
even though scenarios usually only care about presses.

Frame counter note: the engine bumps DAT_006dccec twice per main loop
iteration (see docs/findings/engine-quirks.md #3). The 'frame' column
here is the raw counter — divide by 2 for visible frame index, or use
the 'v_ms' column for monotonic time.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

# WM_* codes we care about for the sparse trace. Map → human-readable
# label used in the text output. The recorder filters the input set
# already; this is just the *display* set.
WM_NAMES = {
    0x0100: "key_down",
    0x0101: "key_up",
    0x0102: "char",
    0x0104: "syskey_down",
    0x0105: "syskey_up",
    0x0106: "syschar",
    0x0200: "mouse_move",
    0x0201: "lbutton_down", 0x0202: "lbutton_up", 0x0203: "lbutton_dblclk",
    0x0204: "rbutton_down", 0x0205: "rbutton_up", 0x0206: "rbutton_dblclk",
    0x0207: "mbutton_down", 0x0208: "mbutton_up", 0x0209: "mbutton_dblclk",
    0x020A: "wheel",        0x020E: "hwheel",
}

WM_MOUSE_BUTTON = {0x0201, 0x0202, 0x0203,
                   0x0204, 0x0205, 0x0206,
                   0x0207, 0x0208, 0x0209}
WM_KEYBOARD     = {0x0100, 0x0101, 0x0102,
                   0x0104, 0x0105, 0x0106}
WM_UPS          = {0x0101, 0x0105, 0x0202, 0x0205, 0x0208}

# Virtual-key codes worth labelling. Anything outside this map is shown as
# its hex code; we only cover the keys a scenario is likely to use. See
# winuser.h VK_* defines.
VK_NAMES = {
    0x08: "BACK",   0x09: "TAB",     0x0D: "RETURN",  0x10: "SHIFT",
    0x11: "CTRL",   0x12: "ALT",     0x14: "CAPS",    0x1B: "ESC",
    0x20: "SPACE",  0x21: "PGUP",    0x22: "PGDN",    0x23: "END",
    0x24: "HOME",   0x25: "LEFT",    0x26: "UP",      0x27: "RIGHT",
    0x28: "DOWN",   0x2C: "PRTSC",   0x2D: "INS",     0x2E: "DEL",
    0x70: "F1",     0x71: "F2",      0x72: "F3",      0x73: "F4",
    0x74: "F5",     0x75: "F6",      0x76: "F7",      0x77: "F8",
    0x78: "F9",     0x79: "F10",     0x7A: "F11",     0x7B: "F12",
}


def vk_label(vk: int) -> str:
    """Pretty-print a VK code: known names get their label, ASCII gets
    its character, everything else gets a hex form."""
    if vk in VK_NAMES:
        return VK_NAMES[vk]
    if 0x30 <= vk <= 0x39:        # '0'..'9'
        return chr(vk)
    if 0x41 <= vk <= 0x5A:        # 'A'..'Z'
        return chr(vk)
    if 0x60 <= vk <= 0x69:        # NUM0..NUM9
        return f"NUM{vk - 0x60}"
    return f"vk_0x{vk:02x}"


def decode_mouse_pos(rec: dict) -> tuple[int, int]:
    """Mouse messages: lParam packs x (LOWORD) and y (HIWORD) in window-
    client coords. Returns sign-extended (x, y). Falls back to MSG.pt
    (screen coords) if lParam looks empty (some synthetic messages)."""
    lp = int(rec.get("lparam", 0)) & 0xffffffff
    x = lp & 0xffff
    y = (lp >> 16) & 0xffff
    if x & 0x8000: x -= 0x10000
    if y & 0x8000: y -= 0x10000
    if lp == 0:
        return int(rec.get("pt_x", 0)), int(rec.get("pt_y", 0))
    return x, y


def wheel_delta(rec: dict) -> int:
    """WM_MOUSEWHEEL: HIWORD of wParam is the signed delta (multiples of
    WHEEL_DELTA = 120). Negative = scroll down/back."""
    wp = int(rec.get("wparam", 0)) & 0xffffffff
    delta = (wp >> 16) & 0xffff
    if delta & 0x8000:
        delta -= 0x10000
    return delta


def char_repr(wp: int) -> str:
    """WM_CHAR wParam → printable ASCII or escape."""
    if 0x20 <= wp <= 0x7e:
        return repr(chr(wp))
    if wp in (0x08, 0x09, 0x0a, 0x0d, 0x1b):
        return {0x08: "'\\b'", 0x09: "'\\t'", 0x0a: "'\\n'",
                0x0d: "'\\r'", 0x1b: "'\\x1b'"}[wp]
    return f"'\\u{wp:04x}'"


WM_CLASS_KEYBOARD     = {0x0100, 0x0101, 0x0104, 0x0105}              # key down/up
WM_CLASS_CHAR         = {0x0102, 0x0106}                               # WM_CHAR/WM_SYSCHAR
WM_CLASS_MOUSE_BUTTON = WM_MOUSE_BUTTON                                # all button down/up/dblclk
WM_CLASS_MOUSE_MOVE   = {0x0200}
WM_CLASS_WHEEL        = {0x020A, 0x020E}

CLASS_TO_CODES = {
    "keyboard":     WM_CLASS_KEYBOARD,
    "char":         WM_CLASS_CHAR,
    "mouse_button": WM_CLASS_MOUSE_BUTTON,
    "mouse_move":   WM_CLASS_MOUSE_MOVE,
    "wheel":        WM_CLASS_WHEEL,
}


def _parse_drop_set(spec: str) -> set[int]:
    """'WM_SYSKEYDOWN,WM_SYSKEYUP,wm_keyup' → {0x0104, 0x0105, 0x0101}.
    Case-insensitive, WM_ prefix optional. Unknown names are silently
    ignored so a typo doesn't break the run; you can spot it via the
    'dropped via name' count at the end."""
    if not spec.strip():
        return set()
    by_name = {v.upper(): k for k, v in WM_NAMES.items()}
    out: set[int] = set()
    for raw in spec.split(","):
        token = raw.strip().upper()
        if not token:
            continue
        if not token.startswith("WM_"):
            token = "WM_" + token
        # WM_NAMES uses snake_case lowercase (e.g. 'lbutton_down'); look
        # up via uppercased "WM_LBUTTON_DOWN" by tolerating both styles.
        for code, name in WM_NAMES.items():
            full = "WM_" + name.upper()
            if token == full:
                out.add(code)
                break
        else:
            # Tolerate the underscore-free form too (WM_KEYDOWN vs WM_KEY_DOWN).
            for code, name in WM_NAMES.items():
                full2 = "WM_" + name.replace("_", "").upper()
                if token == full2:
                    out.add(code)
                    break
    return out


def _parse_keep_only(spec: str) -> set[int]:
    """'mouse_button,keyboard' → union of corresponding code sets.
    Empty/whitespace input → empty set (= keep all post-filter codes)."""
    if not spec.strip():
        return set()
    out: set[int] = set()
    for raw in spec.split(","):
        cls = raw.strip().lower()
        if not cls:
            continue
        if cls in CLASS_TO_CODES:
            out |= CLASS_TO_CODES[cls]
    return out


def summarise(path: Path, include_moves: int, include_ups: bool,
              min_frame: int | None, max_frame: int | None,
              drop_codes: set[int], keep_only_codes: set[int]):
    """Yield (rec, label, x, y, detail) for each kept event.

    `x, y` are the *most recent known* mouse position at the moment of
    the event — for mouse events that's the event's own coords; for
    key/wheel events it's the last position we saw from a move or button.
    """
    last_x, last_y = 0, 0
    moves_seen     = 0
    with path.open() as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            rec    = json.loads(line)
            msg    = int(rec.get("msg", 0))
            frame  = int(rec.get("frame", -1))
            name   = WM_NAMES.get(msg, f"wm_0x{msg:04x}")

            # Mouse events: refresh position from the message itself.
            if msg == 0x0200 or msg in WM_MOUSE_BUTTON:
                last_x, last_y = decode_mouse_pos(rec)

            # Frame-range slice.
            if min_frame is not None and frame < min_frame:
                continue
            if max_frame is not None and frame > max_frame:
                break  # input.jsonl is roughly frame-ordered; stop early
            # Name-blacklist.
            if msg in drop_codes:
                continue
            # Class-whitelist (empty = no restriction).
            if keep_only_codes and msg not in keep_only_codes:
                continue
            # Standard filters.
            if msg == 0x0200:
                moves_seen += 1
                if include_moves <= 0 or moves_seen % include_moves != 0:
                    continue
            if (not include_ups) and msg in WM_UPS:
                continue

            # Per-kind detail string.
            if msg == 0x0102 or msg == 0x0106:
                detail = f"char={char_repr(int(rec.get('wparam', 0)) & 0xff)}"
            elif msg in WM_KEYBOARD:
                detail = f"vk={vk_label(int(rec.get('wparam', 0)) & 0xff)}"
            elif msg in (0x020A, 0x020E):
                detail = f"delta={wheel_delta(rec):+d}"
            elif msg in WM_MOUSE_BUTTON:
                # wParam carries the held-button mask; useful for drag
                # detection in chord button states.
                mk = int(rec.get('wparam', 0)) & 0xffff
                detail = f"mk=0x{mk:04x}" if mk else ""
            else:
                detail = ""

            yield rec, name, last_x, last_y, detail


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("input_jsonl", type=Path,
                    help="path to runs/<dir>/input.jsonl")
    ap.add_argument("--json", action="store_true",
                    help="emit JSONL on stdout (one record per event); "
                         "default is a fixed-column text table")
    ap.add_argument("--include-moves", type=int, default=0, metavar="N",
                    help="also emit every Nth WM_MOUSEMOVE (default 0: "
                         "drop all moves; useful for drag paths)")
    ap.add_argument("--include-ups", action="store_true",
                    help="also emit WM_KEYUP / WM_*BUTTONUP events "
                         "(default drops them — scenarios usually care "
                         "only about presses; replay scenarios need both)")
    ap.add_argument("--min-frame", type=int, default=None, metavar="N",
                    help="drop events with frame < N (skip startup noise "
                         "before the engine reaches a known state)")
    ap.add_argument("--max-frame", type=int, default=None, metavar="N",
                    help="drop events with frame > N (truncate trailing "
                         "events, e.g. the quit-game clicks at scenario end)")
    ap.add_argument("--drop", default="", metavar="NAMES",
                    help="comma-separated WM_* names to drop "
                         "(e.g. 'WM_SYSKEYDOWN,WM_SYSKEYUP' to skip ALT chord "
                         "artefacts; case-insensitive, WM_ prefix optional)")
    ap.add_argument("--keep-only", default="", metavar="CLASSES",
                    help="comma-separated event classes to keep, "
                         "from: keyboard, mouse_button, mouse_move, wheel, "
                         "char. Empty = keep all classes (post-other filters).")
    args = ap.parse_args(argv)

    if not args.input_jsonl.exists():
        print(f"no such file: {args.input_jsonl}", file=sys.stderr)
        return 2

    if not args.json:
        print(f"{'frame':>7} {'t_ms':>8} {'v_ms':>8} "
              f"{'event':<14} {'x':>5} {'y':>5}  detail")
        print("-" * 64)

    drop_codes      = _parse_drop_set(args.drop)
    keep_only_codes = _parse_keep_only(args.keep_only)

    total = 0
    for rec, name, x, y, detail in summarise(
            args.input_jsonl, args.include_moves, args.include_ups,
            args.min_frame, args.max_frame, drop_codes, keep_only_codes):
        total += 1
        if args.json:
            print(json.dumps({
                "seq":     int(rec.get("seq", 0)),
                "frame":   int(rec.get("frame", -1)),
                "t_ms":    int(rec.get("t_ms", 0)),
                "v_ms":    int(rec.get("v_ms", 0)),
                "kind":    name,
                "x":       x,
                "y":       y,
                "wparam":  int(rec.get("wparam", 0)),
                "lparam":  int(rec.get("lparam", 0)),
                "msg":     int(rec.get("msg", 0)),
            }))
        else:
            print(f"{int(rec.get('frame', -1)):>7} "
                  f"{int(rec.get('t_ms', 0)):>8} "
                  f"{int(rec.get('v_ms', 0)):>8} "
                  f"{name:<14} {x:>5} {y:>5}  {detail}")

    if not args.json:
        print("-" * 64)
        print(f"  {total} events kept")
    return 0


if __name__ == "__main__":
    sys.exit(main())
