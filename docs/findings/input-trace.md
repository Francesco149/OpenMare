# Finding: Input trace recording via `user32!DispatchMessage*`

> Last revised: 2026-05-24 (live-validated, see §"Output volume in practice").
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
event traffic manageable. Engine-internal codes the engine dispatches
heavily (`WM_TIMER`, `WM_PAINT`, `WM_NCMOUSE*`, etc.) never reach the
`send()` boundary and so don't show up in the JSONL.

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

Validated 2026-05-24 against retail Patrician 3 on the GOG install
(800×600 windowed, no turbo). A 15-second window of interactive
play — navigate the main menu, start a single-player game, hit ESC,
exit — produced:

| Metric                  | Value                                     |
|-------------------------|-------------------------------------------|
| Total WM_* events       | 283                                       |
| Time span               | 15054 ms wall clock                       |
| Event rate              | 18.8 events/sec                           |
| Frame counter span      | 1370 ticks (= 685 visible frames)         |
| Frame counter rate      | 91.0 ticks/sec (= 45.5 visible FPS)       |

Breakdown by `msg_name`:

| Code                | Count | % of total |
|---------------------|------:|-----------:|
| `WM_MOUSEMOVE`      |   267 |     94.3 % |
| `WM_LBUTTONDOWN`    |     7 |      2.5 % |
| `WM_LBUTTONUP`      |     7 |      2.5 % |
| `WM_KEYDOWN`        |     1 |      0.4 % |
| `WM_KEYUP`          |     1 |      0.4 % |

`WM_MOUSEMOVE` dominates as expected: any mouse motion across the
window during normal play generates one per dispatcher cycle. The
sparse extractor (`tools/analyze/input_summary.py`) reduces the 283
events to 8 (the 7 button presses + 1 key press), which is the actual
scenario-replay surface.

`WM_RBUTTON*`, `WM_MBUTTON*`, `WM_MOUSEWHEEL*`, `WM_*BUTTONDBLCLK`,
`WM_CHAR`, `WM_SYS*` were not exercised in this session — the filter
keeps them ready; they'll appear when used.

Notes from this run:

- **The frame counter rate matches the predicted ~100 ticks/sec**
  (50 FPS × dual-bump in `frame_limiter` + `end_of_frame`). The
  91/sec observed is a touch under the cap, consistent with the
  frame-limiter actually hitting its 20-ms Sleep gate most loops.
- **`DispatchMessageW` never fired.** All 283 events came through
  `DispatchMessageA`, matching the import-table inspection in
  the earlier section. The W hook stays installed as future-proofing
  but is unused on the GOG build.
- **Engine consumed input only when the spawned window had focus.**
  A first attempt that left the window unfocused produced 1 event
  total (a single `WM_MOUSEMOVE` from the initial cursor cross-over).
  Once the user clicked on the window to focus it, the rate jumped
  to the numbers above. The recorder is correct in both cases —
  it only ever shows what the engine actually dispatched.

## Replay (force_input) — the workflow

A trace produced by `--record-input` can be replayed via
`--input-trace FILE` to drive an unattended scenario. The pieces:

1. **Record once, visible window:**
   ```
   nix develop --command python3 tools/frida_capture.py \
       --run-dir runs/scenarios/<name>/<ts>-record \
       --force-windowed --record-input \
       --duration-ms 180000 \
       --remote cutestation.soy:27042 --no-auto-start
   ```
   Click through the scenario. SIGINT (Ctrl-C) or in-engine quit ends the run.
   Inputs land at `runs/<dir>/input.jsonl`; the lossless stream is dominated
   by `WM_MOUSEMOVE` (typically ~90 % of events).

2. **Filter to a sparse replay trace:** the recorder's lossless output is
   too noisy to replay verbatim. Use `tools/analyze/input_summary.py
   --json` to extract just the events that matter. The flags worth
   knowing (live-validated 2026-05-24):

   | flag                       | what it does |
   |----------------------------|--------------|
   | `--include-ups`            | keep WM_KEYUP / WM_*BUTTONUP. Required for replay — the engine needs both halves of every chord/click to update its state machine. |
   | `--max-frame N`            | truncate at frame N. Use it to drop trailing "quit-game" clicks that the player added at the end of recording. |
   | `--min-frame N`            | drop pre-scenario noise. Useful when the recording's first interactive event is well after engine init. |
   | `--drop NAMES`             | blacklist specific WM_* codes by name (case-insensitive, `WM_` prefix optional). Examples: `WM_SYSKEYDOWN,WM_SYSKEYUP` for ALT-chord noise, `WM_KEYUP` for keyboard-up-events when only presses matter. |
   | `--keep-only CLASSES`      | whitelist by event class — `keyboard`, `mouse_button`, `mouse_move`, `wheel`, `char`. Empty = keep all post-other filters. |
   | `--include-moves N`        | keep every Nth WM_MOUSEMOVE (default 0 drops all). Use for drag-path scenarios. |

   Typical "menu-clickthrough" recipe:
   ```
   python3 tools/analyze/input_summary.py runs/<dir>/input.jsonl \
       --json --include-ups \
       --max-frame <last-real-click-frame> \
       --drop WM_SYSKEYDOWN,WM_SYSKEYUP \
       > scenario.jsonl
   ```

3. **Replay against a hidden harness:**
   ```
   nix develop --command python3 tools/frida_capture.py \
       --run-dir runs/scenarios/<name>/<ts>-replay \
       --input-trace scenario.jsonl \
       --hide-window --force-windowed \
       --capture-frames F1,F2,... \
       --duration-ms 60000 \
       --remote cutestation.soy:27042 --no-auto-start
   ```
   `--input-trace` implies `--force-input`. The agent installs
   `installInputForceHook` on `fn_frame_limiter` onLeave and drains
   pending entries with `frame <= frameNo()` per iteration. Default
   delivery is **SendMessageA** (synchronous, see "Replay path" below);
   add `--force-input-async` to use PostMessageA instead for
   keyboard-only traces.

## Replay path: SendMessageA vs PostMessageA, and why neither is enough yet

The agent supports both APIs:

- **PostMessageA (`--force-input-async`)** — enqueues the message into
  the engine thread's queue. Asynchronous: pump cycle picks it up next.
  Round-trips keyboard `lParam` verbatim. **Mangles WM_MOUSE_*
  `lParam`** — Windows recomputes the value at `GetMessage` time. Verified
  2026-05-24: POST `lparam=0x012D015A` (x=346, y=301) → engine receives
  `lparam=0x00A7003B` (x=59, y=167). The transformation isn't a clean
  linear map either (different click positions show different offsets).
  The reasonable hypothesis is the wrapper `ddraw.dll`'s message hook,
  but it could equally be undocumented Windows behavior for posted
  mouse messages — both warrant a follow-up Stalker trace.
- **SendMessageA (default)** — synchronous; calls `WindowProc` directly
  on our thread, bypasses the queue entirely. Should preserve `lParam`.
  Verified 2026-05-24 against the same trace: WindowProc returns 0
  (handled) but the engine's UI state doesn't change either —
  the menu screen looks identical to the no-input baseline. The
  engine apparently consumes mouse input through a different path
  than its registered WindowProc — possibly polling cursor state
  (`GetCursorPos`/`GetKeyState`) directly, or the wrapper subclasses
  the WindowProc with a custom handler that bypasses our injected calls.

**Status (2026-05-24):** force_input wire-up is solid (HWND tracking,
frame-exact firing, both API paths plumbed). End-to-end scenario replay
is blocked on the engine-side input-consume path, which needs RE before
it can be driven from outside. Deferred to a future session that maps
the engine's per-frame input poll / input dispatch function.

When that RE lands, the replacement is likely to hook the engine's
input function directly (openrecet-style) instead of going through
Win32 — at which point this whole "find a valid HWND, marshal coords,
hope Windows preserves lparam" dance becomes moot.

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
