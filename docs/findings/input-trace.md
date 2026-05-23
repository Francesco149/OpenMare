# Finding: Input trace recording via `user32!DispatchMessage*`

> Last revised: 2026-05-24.
> Cross-references:
> - `tools/frida/openmare-agent.js` `installInputRecorderHooks()` — the
>   hook implementation.
> - `tools/frida_capture.py` `--record-input` flag — driver wiring +
>   `runs/<dir>/input.jsonl` writer.
> - `tools/analyze/input_summary.py` — sparse-trace extractor.
> - `docs/findings/engine-quirks.md` #3 — frame counter bumps twice per
>   loop, relevant when interpreting the `frame` column.

## Why hook `DispatchMessage*` (and not the alternatives)

Patrician 3's main loop body (`FUN_004b8a40`) follows the classic Win32
"pump and dispatch" pattern:

```c
while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
    TranslateMessage(&msg);
    DispatchMessageA(&msg);   // ← engine "consumes" the message here
}
```

`DispatchMessageA` is the engine's own "I am about to process this
message" point. Every keyboard / mouse / wheel event the game responds
to passes through this single function, with a fully-populated `MSG`
struct in its `LPMSG` argument. For a scenario recorder this is the
exact stream to capture.

Alternatives considered, and why they're worse:

- **`TranslateMessage`** — only fires for keyboard messages, and only
  for those that go on to produce a `WM_CHAR`. Mouse events bypass it
  entirely.
- **`PeekMessageA` `onLeave`** — same `MSG` arg, but the engine's pump
  already invokes it both for "got a message" and "no message
  available", so the recorder would need to read the return value to
  filter. Cheap to do but adds noise; and the pump-counter hook in
  `installMessagePumpCounter()` already attaches here for a different
  reason — composing two onLeave handlers gets fiddly.
- **`SetWindowsHookEx` (`WH_KEYBOARD_LL`, `WH_MOUSE_LL`)** — runs
  **outside** the process boundary in user32's hook chain. Captures
  system-wide input events including ones the game never sees: kernel-
  injected events, events while a different window is focused, events
  from games we're not running. Not a recording of "what the engine
  did," it's a recording of "what the OS did."
- **Raw input (`GetRawInputData` callsite)** — Patrician 3 (2003) ships
  before raw input was useful; the engine doesn't use it.

## `MSG` struct layout (x86)

```c
typedef struct tagMSG {
    HWND    hwnd;       // +0    4 bytes
    UINT    message;    // +4    4 bytes — WM_*
    WPARAM  wParam;     // +8    4 bytes
    LPARAM  lParam;     // +12   4 bytes
    DWORD   time;       // +16   4 bytes — GetMessageTime()
    POINT   pt;         // +20   8 bytes — pt.x +20, pt.y +24 (screen-relative)
    // DWORD lPrivate;  // +28   modern Windows only; we don't read it
} MSG;                  // total = 28 bytes for our purposes
```

For mouse events `lParam` packs `(y << 16) | x` in **window-client**
coordinates (sign-extended). `MSG.pt` carries the same point in
**screen** coordinates. The recorder emits both — replay can choose
whichever frame of reference the eventual `force_input` injection path
needs.

## Filtered WM_* codes (what gets emitted)

The recorder emits per-event records only for the messages a scenario
might reasonably depend on. Everything else is dropped at the agent
boundary (a single hash-table lookup before any `send()`) to keep
event traffic manageable — Patrician 3 dispatches roughly 1000-2000
messages/sec under turbo, dominated by `WM_TIMER`, `WM_PAINT`,
`WM_NCMOUSE*`, and various engine-internal codes we don't care about.

| Code   | Name                | Why we keep it                              |
|--------|---------------------|---------------------------------------------|
| `0x0100` | `WM_KEYDOWN`        | hotkeys, scene-control, type-into-text     |
| `0x0101` | `WM_KEYUP`          | chord detection, modifier release          |
| `0x0102` | `WM_CHAR`           | text entry (savegame name, captain name)   |
| `0x0104` | `WM_SYSKEYDOWN`     | Alt-combos (engine may use Alt+Enter)      |
| `0x0105` | `WM_SYSKEYUP`       | "                                          |
| `0x0106` | `WM_SYSCHAR`        | "                                          |
| `0x0200` | `WM_MOUSEMOVE`      | drag paths; default-dropped by the sparse  |
|        |                     | extractor (used only for position tracking)|
| `0x0201`–`0x0203` | `WM_LBUTTON*`     | every left-click variant                  |
| `0x0204`–`0x0206` | `WM_RBUTTON*`     | context menu / dismiss                    |
| `0x0207`–`0x0209` | `WM_MBUTTON*`     | engine may use middle-click for camera     |
| `0x020A` | `WM_MOUSEWHEEL`     | zoom-level changes                         |
| `0x020E` | `WM_MOUSEHWHEEL`    | unlikely to fire on era hardware but cheap |

Anything outside this set is silently dropped by `installInputRecorderHooks`.

## Frame numbers in the output

The `frame` field on each `input_event` is the raw value of
`var_frame_counter` (`0x006dccec`) at the moment the message was
dispatched. As noted in `engine-quirks.md` #3, this counter increments
**twice** per visible frame (once in the limiter, once in the
end-of-frame present). For "human frame index" divide by two; for
relative ordering it doesn't matter; for time alignment use the `v_ms`
column instead (engine-perceived ms, honors turbo v2 virtual clock) or
`t_ms` (wall-clock ms since agent attach).

The `seq` field is a monotonic 1-based event counter assigned by the
agent — useful as a tiebreaker when multiple events land within the
same frame, and as a sanity check on JSONL completeness (gaps mean
events were dropped on the wire, which Frida's send() is not supposed
to do but it's good to be able to detect).

## Output volume in practice

Rough numbers from synthetic-data tests pending live validation against
retail; numbers will be refilled here once we've run `--record-input`
against a 30-second turbo session.

## Open questions

- **Are `WM_TIMER` events worth recording?** The engine almost certainly
  uses `SetTimer` for non-frame-paced subsystems (autosave, simulation
  tick decoupled from render). For now we don't emit them — they're
  side-effect-only in our world (we don't replay the engine's timers,
  only its inputs). Revisit if a scenario turns out to depend on
  WM_TIMER cadence.
- **Does the engine post any "synthetic" input messages?** I.e. messages
  that aren't from the OS but from engine code calling
  `PostMessage(hwnd, WM_LBUTTONDOWN, …)` directly. If so, those would
  show up in our trace as if they were user input. Stalker trace of the
  dispatcher for one full menu interaction would settle it.
- **`DispatchMessageW` vs `DispatchMessageA`** — the engine's pump uses
  the A variant exclusively (verified: `strings Patrician3.exe |
  grep -i dispatchmessage` shows only `DispatchMessageA` as an import).
  We still hook W for safety; if it never fires, the cost is one
  resolved-export lookup at install time.
