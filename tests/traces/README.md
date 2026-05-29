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

**Caveat:** message-only replay reproduces **clicks** but **not** the gold
hover overlay — the engine's menu hover hit-test samples the physical OS
cursor (`GetCursorPos`), which `Send/PostMessageA` injection doesn't move.
For hover-visual replay the player must also `SetCursorPos`. See
`docs/findings/main-menu.md` §"Replay-fidelity caveat".

> Notes: always pass `--remote cutestation.soy:27042` (WSL2 loopback to
> `127.0.0.1` is firewalled — see memory `reference_frida_remote`).
> Inspect/zoom captured frames with `tools/analyze/zoom_compare.py`.
