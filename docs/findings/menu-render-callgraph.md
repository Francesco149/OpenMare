# Finding: menu render path — call-graph-verified (parity diff)

> First whole-engine call-graph diff (parity-diff machinery Phase 1) against
> the **retail** main-menu hover-redraw frame. This is the empirical,
> retail-verified list of the per-frame menu functions the port does not yet
> call — the concrete chips behind the eyeballed gold/fade gaps
> (retail snaps to gold in 1 frame + fades on un-hover; the port ramps).
>
> Method, tools, and the frame-anchor caveat live in
> `docs/plans/parity-diff-machinery.md`. Captured 2026-05-29 with the
> Frida-safe full VA set (`tools/calltrace_vas_frida_safe.json`, 4132 VAs).

## How the frame was reached

`force_redraw=0` in `gl.cfg` ⇒ retail only redraws the menu when state
changes. A **static** menu just spins the frame-limiter (1 hooked call/frame).
To capture the render path you must drive a **hover**: replay
`tests/traces/mainmenu_hover_exit.jsonl` (a 317-move sweep + 2 clicks over
engine frames 48–1606) and capture frames inside the dense-move window.

```
tools/frida_capture.py --call-trace \
  --call-trace-vas-file tools/calltrace_vas_frida_safe.json \
  --input-trace tests/traces/mainmenu_hover_exit.jsonl \
  --call-trace-frames 402,403,404,405,406,407,408,409,410,415,420,425 \
  --hide-window --turbo --silent-audio --max-frames 1700
```

Move frames (403/405/407/409 = 41 calls; **415/425 = 70 calls** = gold
transition) carry the render path; the in-between frames are limiter-only.

## Diff result (retail hover frame 415 vs port menu render frame)

`overlap=2  retail-only=34  port-only=1`

- **overlap (2):** `0x4b8a40` main_loop_body + `0x4b8ff0` end_of_frame — the
  two probed ported functions. (port-only `0x4bd180` frame_limiter is a
  bucketing artifact: retail runs it in the *between* frames.)
- **retail-only (34):** 17 are SGL `jmp [slot]` thunks (`FUN_004bbXXX`, ≤8 B)
  — retail reaches the renderer DLL through these; the **port reaches SGL
  via its own GetProcAddress pointers**, so the thunks are not chips.
  The other **18 are real menu logic** = the chips.

## Call tree (reconstructed from `ret_va`, retail frame 415)

The ported per-frame poll **`FUN_004b8a40` (main_loop_body) calls 13** fns
directly — the 6 non-thunk, unported ones are the immediate next ports:

| chip VA | size | role in the call tree |
|---|---:|---|
| `0x4b18c0` | 41 | direct child of main_loop_body |
| `0x4b1b10` | 56 | child of main_loop_body → calls `0x4bdae0` |
| `0x4b1ba0` | 11 | child of main_loop_body (+ of `0x4b58c0`) |
| `0x4b57c0` | 244 | child of main_loop_body → `0x4b96c0` → `0x4b1980` → SGL `0x4bb140` |
| `0x4b6e80` | 416 | direct child of main_loop_body |
| `0x4b7020` | 97 | direct child of main_loop_body |

Plus the **dispatch/WndProc-driven** subtree (caller outside the hooked set —
the `OnMouseMove`/message path):

| VA | size | role |
|---|---:|---|
| `0x4ad680` | 522 | menu update/render entry → `0x4b3d50` + SGL thunks |
| `0x4b58c0` | 399 | → `0x4b18f0`, `0x4b1ba0` |
| `0x4b5a90` | 389 | (leaf in this frame) |
| `0x4b1980` | 245 | hover/draw leaf → SGL `0x4bb140` |
| `0x4b1b50`, `0x4b18f0`, `0x4b3d50`, `0x4b96c0`, `0x4bdae0`, `0x4c1b90` | — | supporting leaves |

`0x4b8ff0` (end_of_frame, **ported inline** in our main_loop_body) drives the
SGL composite thunks (`0x4bb360/460/740/9b0/9c0`) — the port does this
sequence directly, so those thunks are expected divergences, not chips.

## Cross-check: the bisect's one render-band exclusion

`FUN_004b70c0` (excluded by `bisect_call_trace_vas.py` — hooking it hangs the
engine) shows here as the **caller of `0x4b8a40`** via `ret_va` owner
resolution — i.e. it is the loop driver one level above main_loop_body. The
diff machinery recovered it as a caller even though it can't itself be hooked,
which independently confirms the bisect's classification.

## So what (next ports, in priority order)

The gold/fade gap is in `FUN_004b8a40`'s per-frame call tree. The port's
main_loop_body is a simplified reimplementation that draws the gold overlay
inline (see `main-menu.md`) instead of calling these. Decompile each, port,
add a `CALL_TRACE_ENTER` probe, and re-diff: each correct port moves a row
from retail-only → overlap.

## Architecture revealed by the decompile (why the gap exists)

Reading the retail decompiles, the three eyeballed gaps are **one** root
cause: retail renders the menu through an **MFC-style CView scene graph +
cursor objects with vtable dispatch**, while the port draws flat inline.

`FUN_004b8a40` (CMainFrame per-frame poll, `this`=`in_ECX`):
- `this+0x1e8[idx]` = **cursor object array**, `this+0x214` = active cursor
  index, `this+0x208/0x20c` = last drawn cursor pos. On a move it erases at
  the old pos + draws at the new via the cursor object's `vtable+0xa0`, then
  draws the active cursor via `vtable+0x9c`. The **cursor shadow** the user
  saw is the cursor object drawing its own shadow layer (the menu finding
  already noted "2 cursors") — the port draws a single flat feather cursor.
- `this+0x8` = a **linked list of views**; each is rendered by
  `FUN_004b57c0(view)`.

`FUN_004b57c0` (per-view render, 244 B) is a **recursive scene-graph walk**:
iterates child nodes (`in_ECX[0x25]` array, `[0x30]` count, 0x10 stride),
tests each via `vtable+0xc8`, and on the node whose index == `in_ECX[0x35]`
(**the hovered/selected index**) dispatches `vtable+0xd4` — the highlight
(gold) draw — then recurses via `FUN_004b96c0`. The **1-frame gold snap +
un-hover fade** is the per-node state machine behind `vtable+0xd4`, driven by
the selected-index compare; the port latches a gold overlay with its own
ramp instead.

**Implication:** faithfully closing all three gaps means porting the CView
object model (view list + recursive child nodes + selected-index dispatch)
and the cursor-object model (shadow layer), not patching menu.c's inline
draw. This object model is shared by every later screen (Single Game / Load /
Options / Credits), so it is the natural next architectural milestone — but
it is a milestone, not a one-function chip. The cheaper alternative is to
keep the inline approximation and tune its gold timing + add a cursor shadow
to *look* 1:1 without the object model. That trade-off is a design call
(see PROGRESS / the drop-in-defaults memory).
