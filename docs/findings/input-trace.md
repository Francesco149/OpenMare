# The input path: window messages to the game

`Patrician3.exe` with `ddraw_Dll.dll`: how mouse and keyboard input reach the engine. From the disassembly; checked by injecting
messages into retail.

## Messages

- The pump is in `main_loop_body@0x4b8a40`: `PeekMessageA`, `DispatchMessageA`. Only the `A` dispatcher is imported. With screen
  list `+0x229` set, messages are removed and not dispatched.
- From there the MFC message map of the main window (table around `0x671040`, entries `{msg, 0, 0, 0, signature, handler}`):

| message | handler |
|---|---|
| `WM_MOUSEMOVE` | `app_main_window_on_mouse_move@0x4c0d30` |
| `WM_LBUTTONDOWN` / `UP` | `0x4c0c20` / `0x4c0c60` |
| `WM_RBUTTONDOWN` / `UP` | `0x4c0ca0` / `0x4c0ce0` |
| `WM_KEYDOWN` / `UP` | `0x4c0be0` / `0x4c0ba0` |

A key that goes down sets bits 0 and 1 of its byte in the table of held keys (`0x6dcbc0` + virtual key), a release clears bit 1; who polls a key clears bit 0. A release that goes to another
program (Alt+Tab) is never seen: with an arrow key held, the view scrolls on. `g_edit_focus@0x6dd5de` is 1 while a field for text has the keyboard. Both views scroll with the arrow keys themselves:
the town by whole tiles every `town_view + 0x4e8` ms (25, ini key ScrollDelay), the sea map by pixels, `+0x2918` ms (1,500) for 2,400 across or 1,800 down, at most 128 a frame.
The Pause key (19) is taken even while the player types.

## The mouse position

The game does not poll the OS cursor. `OnMouseMove` scales the client position and stores `g_mouse_x@0x6dab50`,
`g_mouse_y@0x6dab48` (`x = client_x * g_client_w / g_screen_w`), applies the limits, then passes the move to the active screen
(`ui_screen_list_on_mouse_move@0x4b93e0`), where hover state is latched. The button handlers ignore their `lParam`: they set or
clear a bit in `0x6dcbc1` (left) or `0x6dcbc2` (right), read the two globals and call `ui_screen_list_on_left_down@0x4b9320` or
`_up@0x4b9350`. The frame loop reads the globals to draw the cursor.

So to inject a click without moving the real cursor: send `WM_MOUSEMOVE` (verbatim `lParam`), then the button messages.
`SetCursorPos` calls (`mouse_confine_to_screen@0x4bd340`) only keep the OS cursor inside the window.

`GetKeyState` is used only for Shift/Ctrl/Alt checks. The renderer's `sgl_GetCursorData` (thunk `0x4bb4f0`) has no caller.

## The renderer's window hooks

`ddraw_Dll.dll` subclasses the main window. Its procedure handles `WM_SIZE` and one message id of its own, and passes
everything to the game's procedure. Its two `SetWindowsHookExA` hooks are `WH_MSGFILTER` and `WH_CBT`; neither takes input.

## The IME-window clobber (foreign windows on the game's thread)

The thread's pump also serves windows that are not the game's: `MSCTFIME UI`, `CicMarshalWndClass`, OLE's
`OleMainThreadWndName`. Their messages arrive at times that depend on the OS. A tool that takes "the last window that got a
message" as the game window can therefore send a click into the IME window and lose it at random. The game's windows have
class names starting with `Afx:`; select by class. The main frame may be destroyed and recreated during start-up, so do not
keep the first handle.
