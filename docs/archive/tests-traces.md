# Recorded input traces (WM_* event streams)

Lossless `DispatchMessageA` recordings (the `input.jsonl` format from
`tools/frida_capture.py --record-input`), kept as replayable fixtures.
Each line is `{frame, api, hwnd, msg, msg_name, wparam, lparam, …}`; the
`frame` is the engine frame counter at record time, and replay injects each
event when the engine reaches that frame.

## `mainmenu_hover_exit.jsonl`

Recorded 2026-05-29 against retail at the main menu (windowed). The mouse
hovers each of the 8 menu items top→bottom (Tutorial → Exit), then clicks
**Exit**. 321 events (317 `WM_MOUSEMOVE` + 2 click pairs). Validated:
mapping each `WM_MOUSEMOVE` through `images/Options/hmenu_colormap.bmp`
recovers the exact hover order (see `docs/findings/main-menu.md`).

### Record (windowed, visible — for interactive capture)

```
nix develop --command python3 tools/frida_capture.py \
    --remote cutestation.soy:27042 \
    --run-dir runs/menu-trace --force-windowed --keep-window-style \
    --record-input --duration-ms 38000 --max-frames 3000
```

### Replay (headless — no visible window, frames still captured)

```
nix develop --command python3 tools/frida_capture.py \
    --remote cutestation.soy:27042 \
    --run-dir runs/menu-replay --force-windowed --hide-window \
    --input-trace tests/traces/mainmenu_hover_exit.jsonl --force-input \
    --capture-frames 676,1000,1258 --duration-ms 55000 --max-frames 3000
```

**Hover DOES replay** (the old `GetCursorPos`/`SetCursorPos` caveat was wrong
and is superseded — see `main-menu.md` §"Replay-fidelity blocker — RESOLVED").
The replay pins `var_mouse_x/y` + `SendMessage(WM_MOUSEMOVE)`, which drives the
gold overlay — **but only when the move's `wParam & 0x80` is set** (engine-
quirks #26). This recording carries `wParam=128` on every move, so replaying it
lights the gold (validated: Single Game gold at frame ~1044). **Hand-authored**
hover traces with `wParam=0` are inert — set `wParam=128`.

> Notes: always pass `--remote cutestation.soy:27042` (WSL2 loopback to
> `127.0.0.1` is firewalled — see memory `reference_frida_remote`).
> Inspect/zoom captured frames with `tools/analyze/zoom_compare.py`.

## `mainmenu_hover_single_wp128.jsonl`

Synthetic (hand-authored) hover trace, 2026-06-02. Continuous per-frame
`WM_MOUSEMOVE` (`wParam=128`) that sweeps onto **Single Game** (303,283),
dwells, then leaves up-right to background — driving the gold hover's
enter-flash → faint-hold → fade-out for a port↔retail per-frame diff. **The
`wParam=128` is load-bearing** (engine-quirks #26): the same path with
`wParam=0` produces no gold. Frames are absolute; the retail menu is
interactive from ~frame 1. Drove the retail side of the M1 fade-out diff
(feed, 2026-06-02).

## `mainmenu_hover_leave_wp128.jsonl`

Synthetic, 2026-06-02. `wParam=128` continuous moves that sweep onto **Single
Game**, dwell, then make **one** leave move to background and stop — driving
retail's **autonomous** gold fade-out (no further input; the engine decays the
alpha on its own). Used to measure retail's leave-decay curve (~23 rendered
frames, linear) that `src/menu.c`'s `FADE_OUT_STEP` is matched to. Replay with
`sgl_trace=True` to also probe SGL DLL exports (see `main-menu.md` §"Hover
animation model"). Same `wParam=128` requirement as the other hover fixtures.

## `../traces/new_game.jsonl`

The new-game→first-in-game spine, distilled from a user recording
(2026-06-01), trimmed to frame ≤400 (drops the exit sequence). 116 events:
focus-click → **Single Player** (298,271) → **New Game** (678,555). Replays
deterministically to the `INGAME` anchor: `MAIN_MENU@1 → SUBSCREEN@216 →
INGAME@339`. Keep the WM_MOUSEMOVE events — some sub-screen buttons hit-test on
hover position, so a clicks-only distill (input_summary.py) stalls at SUBSCREEN.

```
python3 tools/frida_capture.py --remote cutestation.soy:27042 \
    --run-dir runs/newgame --hide-window --silent-audio --force-windowed \
    --input-trace traces/new_game.jsonl --force-input --anchor-trace \
    --capture-frames 345
```
