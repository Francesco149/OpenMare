# Finding: Input trace recording via `user32!DispatchMessage*`

> Last revised: 2026-06-10 (anchor-gated **segtrace** replay landed — see
>   §"Anchor-gated segtrace replay"; the 2026-06-02 IME fix below is preserved
>   verbatim by it — only the scheduling changed).
> Cross-references:
> - `tools/frida/openmare-agent.js` `installInputRecorderHooks()` — the
>   hook implementation.
> - `tools/frida_capture.py` `--record-input` flag — driver wiring +
>   `runs/<dir>/input.jsonl` writer.
> - `tools/analyze/input_summary.py` — sparse-trace extractor.
> - `docs/findings/engine-quirks.md` #3 — frame counter bumps twice per
>   loop, relevant when interpreting the `frame` column.

## Why hook `DispatchMessage*` (and not the alternatives)

Patrician 3's main loop body (`main_loop_body@0x4b8a40`) follows the classic Win32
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

## Investigation 2026-05-24 — falsified hypotheses, narrowed problem

Searched both binaries for any per-frame input-poll surface that could
sidestep the registered WindowProc. **No such poll exists.** The
hypotheses from the previous session are now falsified:

### `sgl_GetCursorData` is dead code

The SGL DLL exports `sgl_GetCursorData` (`0x501a330`, export #104, table
slot `0x006da9c4`, thunk `0x004bb4f0`). It is the cleanest "engine asks
the renderer for the cursor" API: `GetCursorPos → ScreenToClient(hwnd) →
{x_scaled, y_scaled, flag}` triplet via out-pointer. **It has zero
callers anywhere.** Verified two ways:

- `r2 /ad/ call 0x4bb4f0` against `Patrician3.exe` → zero hits.
- `grep -n "0x501a330\|sgl_GetCursorData" docs/decompiled-sgl/all.c`
  → only the definition. The SGL DLL doesn't even call it internally.

The thunk exists only because `sgl_load@0x4bad00`'s 180-slot resolver
populates every entry regardless of whether retail wires it up.

### Wrapper subclass is WM_SIZE-only, not a message thief

The SGL DLL `ddraw_Dll.dll` subclasses the engine's main HWND
(`SetWindowLongA(hwnd, GWL_WNDPROC=-4, ...)`, saved-original stashed at
`screen->+0x78`). The replacement WndProc is `0x5024850`
(`0x05024850`, 455 B). It special-cases exactly two messages:

- `param_1 == 0x5088904` (a configurable message ID, presumably a
  registered user-defined message; returns 1 immediately).
- `param_1 == 5` (= `WM_SIZE`) on the active screen: unpack new
  `width/height` from `LOWORD/HIWORD(lParam)`, store at `this+0x64/+0x68`,
  propagate to `back_buffer` (`0x5026000(screen->+0x6c + 0x50, w, h)`),
  notify 0x500fd00's return-object via vtable[0x14].

Every other message is **unconditionally chained** to the original
WndProc at `this+0x78` via `CallWindowProcA`. So mouse / keyboard
messages reach AfxWndProc → CWnd::WindowProc → engine message-map
exactly as if no subclass existed.

### Hooks are scope-limited

Two `SetWindowsHookExA` call sites in the SGL DLL, neither broad enough
to swallow main-window input:

| call site            | idHook | what it watches                              |
|----------------------|-------:|----------------------------------------------|
| `0x5041e7f:0x5041e7f` |    -1 | `WH_MSGFILTER` — messages bound for dialog boxes, message boxes, menus, or scroll bars (NOT general windows) |
| `0x5043fec:0x05043fec` (line 56318) |     5 | `WH_CBT` — window create / destroy / activate / focus changes |

Wrapper `ddraw.dll` imports `SetWindowsHookExA`, `CallNextHookEx`,
`CallWindowProcA`, `SetWindowLongA`, `UnhookWindowsHookEx` but call
sites haven't been mapped yet — likely a mirror of the SGL DLL's
subclass pattern. Even if it adds another WndProc layer, the chain-
through pattern leaves engine message dispatch intact.

### Where input goes if it doesn't go through GetCursorPos

Retail's own `GetCursorPos` call (line 343594 in
`docs/decompiled/all.c`) is inside `0x659d49` — a 50-byte
reset/snapshot helper (MFC runtime, mirror of the SGL DLL's
`0x504ca4c` at line 66231; both write to `+0x5c` in some struct
and zero a fixed set of other fields). Not a per-frame poll.
`GetKeyState` call sites in retail (lines 334788, 337739, 342529,
342536) are all Shift/Ctrl/Alt modifier guards around specific
actions, never the primary input read.

So **input definitely flows through the message map**. The reason
replay doesn't change UI state must be one of:

1. **Focus / visibility gating in the message handler.** With
   `--hide-window` the engine's window is hidden — many MFC apps gate
   `OnMouseMove` on `GetForegroundWindow() == m_hWnd` or similar. Easy
   to test: replay with the window shown + foregrounded, see if UI
   reacts. If yes, the harness needs a focus-spoof hook (or to fake
   focus via `SetForegroundWindow` from the test driver).
2. **Coordinate-space mismatch the handler enforces.** Engine reads
   `MSG.pt` (screen coords) rather than `lParam` (client coords), or
   vice-versa, and the value we're injecting is in the wrong frame.
3. **The engine message map filters on `wParam` button-state bits**
   (e.g. `MK_LBUTTON`) that our replay doesn't set correctly — clicks
   register only with the right modifier mask.

Picking the next angle: **(1) is the cheapest to test** — flip
`--hide-window` off in the replay, optionally add `SetForegroundWindow`
from the driver, and re-run. If the menu reacts, focus-spoof is the
fix. If not, move to (2): hook the engine's WindowProc directly with
Frida, log the (`msg`, `wParam`, `lParam`, `pt`) the engine actually
processes for live + replayed input, diff.

## RESOLVED 2026-05-29 — the mouse-position globals + mouse-safe replay

The 2026-05-24 conclusion ("input flows through the message map") was
**correct**; the 2026-05-29 main-menu note ("engine consumes the physical
OS cursor via `GetCursorPos`/`set_display_mode@0x4bccc0`") was **wrong** and is
superseded. The full path is now pinned, and replay works without touching
the physical mouse.

### Mouse-position globals (the engine's only cursor-position source)

| addr | meaning |
|------|---------|
| `g_mouse_x@0x6dab50` | current cursor **X**, logical 800×600 space (`var_mouse_x`) |
| `g_mouse_y@0x6dab48` | current cursor **Y**, logical 800×600 space (`var_mouse_y`) |
| `g_screen_w@0x6dab4c` / `g_screen_h@0x6dab44` | client W / H used by the move scaler |

These are written **only** by the engine's `OnMouseMove`
(`app_main_window_on_mouse_move@0x4c0d30`), and read by the per-frame poll (`main_loop_body@0x4b8a40`, hover +
hit-test, and the feather-cursor draw) and by the button handlers. The
engine does **not** poll `GetCursorPos` for position.

### The mouse message-map handlers (found in a Ghidra-unanalysed gap)

Ghidra never defined the functions at `0x4c0c20`–`0x4c0d80` (they sit in a
gap between `app_main_window_create@0x4c0a20` and `0x4c0e80`), which is why earlier greps
of `all.c` found no writer for `g_mouse_x@0x6dab50/48`. They are the `CWnd`
message-map handlers (table at `0x671040`, entries `{msg,0,0,0,nSig,pfn}`):

| msg | pfn | role |
|-----|-----|------|
| `0x200` WM_MOUSEMOVE  | `app_main_window_on_mouse_move@0x4c0d30` | scale client→logical, write `var_mouse_x/y`, dispatch move to active screen (`→ui_screen_list_on_mouse_move@0x4b93e0`) — **this is what latches the hovered menu item / gold overlay** |
| `0x201/0x202` L down/up | `0x4c0c20` / `_c60` | set/clear button bit `0x6dcbc1`, read `var_mouse_x/y`, dispatch click (`→ui_screen_list_on_left_down@0x4b9320/9350`) — **read the globals, ignore lParam** |
| `0x204/0x205` R down/up | `0x4c0ca0` / `_ce0` | same, bit `0x6dcbc2` |

`OnMouseMove`'s scale is `var_mouse_x = client_x * g_client_w@0x6dcce0 /
g_screen_w@0x6dab4c` (and Y via `_dcce4` / `_dab44`). At the harness's 800×600 1:1
windowed mode client == logical, so it's identity. The `SetCursorPos`
calls in `FUN_004bce..`/`mouse_confine_to_screen@0x4bd340` only **re-confine** the OS cursor on
resize — not an input read.

### Mouse-safe replay (no OS cursor movement) — implemented + verified

`openmare-agent.js` default replay path (`input_via_globals`, on by
default; `--input-via-messages` for the legacy pure-message fallback):

1. **Pin** the position: write `var_mouse_x/y` directly every frame while
   the trace is draining. Defends the scripted position against a stray
   real `WM_MOUSEMOVE` (cursor wandering over the window) — so a replay can
   run while you use the machine for other things.
2. **Move** events: `SendMessageA(WM_MOUSEMOVE)` (sync, verbatim lParam, no
   queue-side coord mangling) so `OnMouseMove`'s dispatch latches the
   hovered item. Does **not** move the OS cursor.
3. **Button** events: `PostMessageA` (queued) so the click is processed in
   the engine's own pump, not reentrantly from inside our frame-limiter
   hook; the handler reads the pinned globals, so the queue-side lParam
   recompute is harmless.

The harness calls **only** `Memory.writeS32` on the two globals +
`user32!Send/PostMessageA` — never `SetCursorPos`/`mouse_event`/`SendInput`.

**Verified 2026-05-29** (windowed retail, `tests/traces/mainmenu_hover_exit.jsonl`):
- **Hover** gold tracks the cursor down the menu — captured frames show
  Campaign / Options / Credits gold in turn as the recorded sweep
  progresses (`tools/analyze/zoom_compare.py`).
- **Exit click** cleanly **terminates the process** at engine frame 1609
  (Frida detaches `process-terminated`, run ends in ~18 s vs the 90 s
  ceiling) — see the new `engine_shutdown`/detach signals in
  `frida_capture.py`.

This **supersedes** the `main-menu.md` §"Replay-fidelity blocker" claim
that message replay drives nothing. (Pure global-poke alone moves the
feather cursor but does **not** raise the gold overlay — the `SendMessage`
in step 2 is load-bearing, because the gold latch lives in `OnMouseMove`'s
screen-dispatch, not in the per-frame poll.)

### Test-mode harness updates (same session)

The standard comparison/test mode is now **headless + turbo + capture**
(`--hide-window --turbo --capture-frames …`); reviewed via eog contact
sheets (see `feedback_test_harness_conventions` memory). Two fixes landed:

- **Headless+turbo capture works.** The "no BMPs under turbo / last frame
  drops" symptom was a sweep bug, not turbo: the engine resets its grab
  counter to `Grab_0000` every run and **reuses filenames**, so the
  name-only post-vs-pre diff missed the overwritten `Grab_0000` (dropping
  the *first* grab and shifting every label). Fixed in `frida_capture.py`:
  snapshot `{path: mtime}` + treat name-new **or** mtime-advanced as new,
  and order detected grabs by the engine's numeric suffix (capture order),
  not `st_mtime` (too coarse on `/mnt/c` under turbo).
- **Real-input suppression** (`--suppress-real-input`, auto-on for hidden
  replays): the agent rewrites real mouse(`0x200-0x20a`)/keyboard
  (`0x100-0x108`) pump messages to `WM_NULL`; injected input (all via
  `SendMessage` in this mode) bypasses the queue and is untouched.
  **User-verified 2026-05-29:** a **hidden-window** replay is not perturbed
  by the user's live mouse hover — the headless test case (our target) is
  clean. **Caveat:** with a **visible** window, live hover still leaks
  through. Mechanism unconfirmed — it may be that a hidden window simply
  receives no `WM_MOUSEMOVE` (so the filter isn't even exercised), and the
  visible case reaches `OnMouseMove` via a path the `Peek/GetMessage` hook
  doesn't cover (wrapper WndProc subclass? non-queue delivery on the
  foreground window?). Acceptable for now since tests run headless; if a
  visible-window guard is ever needed, hook `OnMouseMove` (`app_main_window_on_mouse_move@0x4c0d30`)
  directly and gate on an `injecting` flag set around our `SendMessage`
  calls, rather than filtering the pump.

Open: replay window comes up **maximized**, not 800×600 (gold still tracked
fine because we pin logical coords, but a fidelity note).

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

## The `g_dispatch_hwnd` IME-window-clobber bug (2026-06-02)

**Symptom.** The `traces/new_game.jsonl` replay regressed: it reached
`SUBSCREEN@216` deterministically but the f326 "New Game → Start" confirm
click no longer transitioned to `INGAME` — *non-deterministically*. It worked
to `INGAME@339` on 2026-06-01 (`runs/newgame-canon`) and stalled on 3/3 runs
the next day, with a **byte-identical** trace and harness. The new-game setup
screen itself was pixel-identical between a working and a stalled run (only the
feather cursor differed), so the confirm button had not moved.

**Root cause — the injected click was retargeted onto `MSCTFIME UI`.** The
input-force path PostMessage/SendMessage's each scripted event to
`g_dispatch_hwnd`, "the most recent HWND the engine routed a message to via
`DispatchMessage*`." But the engine's message pump is the *thread's* pump, and
several foreign top-level windows live on that thread and pump through it too:

| window class            | title                  | created via      |
|-------------------------|------------------------|------------------|
| `Afx:400000:3:0:900011:0` | `Patrician 3`        | `CreateWindowExA` ← **the game** |
| `MSCTFIME UI`           | `MSCTFIME UI`          | `CreateWindowExW` (IME) |
| `CicMarshalWndClass`    | `CicMarshalWnd`        | `CreateWindowExW` (TSF) |
| `#atom_c03e`            | `OleMainThreadWndName` | `CreateWindowExW` (OLE) |

The old hook latched `g_dispatch_hwnd` onto **every** dispatched HWND
(`openmare-agent.js`, the `g_dispatch_hwnd = hwndRaw` line in
`installInputRecorderHooks`). When the IME pumped a message between the f205
and f326 scripted clicks — which it does on its own OS-driven schedule — the
f326 click was sent to `MSCTFIME UI` instead of the game frame, so the engine
never saw it. Live proof (`runs/baseline-cutestation`, unmodified agent):

```
[forced] seq=58  … target=0x21b906ae(dispatch)   ← Afx frame, drives SUBSCREEN
[forced] seq=109 … target=0x58f0588(dispatch)    ← MSCTFIME UI, click lost
```

(`0x21b906ae` = `Afx:…/Patrician 3`; `0x58f0588` = `MSCTFIME UI`, both confirmed
by the `[hwnd+]` class log in the same run.) It's non-deterministic because it
depends purely on OS IME message timing relative to the replay clock.

**Fix — class-gate the latch (`hwndBelongsToGame`).** `g_dispatch_hwnd` now
only updates for the engine's own windows, identified by **window class**: the
MFC frame and its child views are `Afx:…`; the foreign helpers are not. The
verdict is cached per-HWND (the pump runs this hundreds of times/sec). Result:
the confirm click stays pinned to the Afx frame and `INGAME@339` is reached
**3/3** (`runs/ingame-fix-{3,4,5}`).

Why class-based and **not** identity (`== g_create_hwnd_a`) or an ancestor walk
(`GetAncestor(hwnd, GA_ROOT) == g_create_hwnd_a`):

- The engine routes input straight to the **Afx frame**, which is a *separate
  top-level* from any DDraw/render child — so an ancestor walk to the frame
  doesn't generalise, and `GetAncestor(GA_ROOT)` of a top-level returns a
  handle that is *not* the frame (an earlier identity/ancestor attempt wrongly
  filtered the frame itself, dropping all clicks — `runs/ingame-fix-{1,2}`).
- The MFC frame is sometimes destroyed + recreated during init (see the
  `g_dispatch_hwnd` comment block); a fresh Afx HWND still matches by class,
  whereas a stale `g_create_hwnd_a` would not.

> 📍 `tools/frida/openmare-agent.js` — `hwndBelongsToGame()` + the
> `g_dispatch_hwnd` comment block; validated against retail via
> `cutestation.soy:27042`, `runs/ingame-fix-{3,4,5}` (INGAME@339, 3/3).

## Anchor-gated segtrace replay (2026-06-10, trace-studio S3 piece 3)

The raw-JSONL replay above fires each recorded row at its **absolute** frame.
That desyncs under turbo or any timing variance — a load screen that stretches
shifts every subsequent input off its target. The fix replays a **segtrace**:
the same anchor-gated format the port consumes (`src/input_segtrace.{c,h}`,
distilled by `tools/distill_segtrace.py`), so retail and the port now consume
the *same* trace file.

- A segtrace interleaves `{"wait": NAME}` sync ops with input rows whose `frame`
  is **relative** to the anchor that opened their segment.
- On replay each side spins until the named state *actually* fires, then counts
  frames from there — inputs after a stretchy load stay pinned to the state, not
  the clock.

**Driver** (`frida_capture.py` `_run_capture_impl`): `--input-trace` auto-detects
a segtrace by content (any `{"wait"}` op) and passes the ordered op stream
verbatim as `input_segtrace` (file order preserved — frames are per-segment
relative, never globally sorted). A flat trace still takes the `input_trace`
path unchanged.

**Agent** (`openmare-agent.js`): builds `g_input_segs` — segment 0 holds
pre-anchor / raw rows at base 0 (== absolute replay, the proven path); each later
segment waits on an anchor. `anchorTick` (already deriving the screen-state edge
for `anchors.jsonl`) tees each firing to `inputReplayNoteAnchor`, which arms a
pending advance iff the *next* segment waits on that anchor. The input-force
`onLeave` — which owns the Send/Post dispatch machinery and the IME-class-gated
target (above) — consumes the pending advance: flush the closing segment's
stragglers, open the next segment based at the firing frame, then drain rows due
by the current frame (`drainSegment`). The per-row injection (`dispatchRow`) is
byte-identical to the absolute path — **only the scheduling changed** — so the
IME class-gate and the Send/Post/globals-poke split are untouched. The state
machine mirrors `input_segtrace.c` (host-tested, 24 checks).

**Ordering.** The frame-counter hook's `onLeave` (→ `anchorTick` → the pending
note) is installed before the input-force hook's `onLeave` (the drain), so the
note lands before the drain on the firing frame. It is also robust if that order
ever flips: the segment base is captured *at* the firing frame regardless, and
every segment's first row is at relative frame ≥ 1 (SUBSCREEN's first row is
rel 1; INGAME has none), so no row can fire a frame late.

**Verified live** (`runs/seg-verify-retail/`, retail via `cutestation.soy:27042`,
turbo + hidden + 1280×1024, rng `0xC0FFEE`): the driver loads `116 rows across 3
anchor-gated segments [seg0→MAIN_MENU→SUBSCREEN→INGAME]`; `input_seg_open` fires
MAIN_MENU@1, SUBSCREEN@216, INGAME@339; the Start-Game confirm click dispatches
at `requested=326 actual=326` (= SUBSCREEN base 216 + rel 110); the run reaches
**INGAME@339** and captures the in-game frame — identical to the raw-absolute
path it replaces, now turbo-immune.

> 📍 `tools/frida/openmare-agent.js` — `buildSegsFromSegtrace` /
> `inputReplayNoteAnchor` / `installInputForceHook` (`dispatchRow` +
> `drainSegment` + the segment-gated `onLeave`); `tools/frida_capture.py`
> `_run_capture_impl` segtrace detection; `src/input_segtrace.c` is the
> port-side twin.
