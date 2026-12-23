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

The ported per-frame poll **`main_loop_body@0x4b8a40` (main_loop_body) calls 13** fns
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

`ui_screen_message_loop@0x4b70c0` (excluded by `bisect_call_trace_vas.py` — hooking it hangs the
engine) shows here as the **caller of `0x4b8a40`** via `ret_va` owner
resolution — i.e. it is the loop driver one level above main_loop_body. The
diff machinery recovered it as a caller even though it can't itself be hooked,
which independently confirms the bisect's classification.

## So what (next ports, in priority order)

The gold/fade gap is in `main_loop_body@0x4b8a40`'s per-frame call tree. The port's
main_loop_body is a simplified reimplementation that draws the gold overlay
inline (see `main-menu.md`) instead of calling these. Decompile each, port,
add a `CALL_TRACE_ENTER` probe, and re-diff: each correct port moves a row
from retail-only → overlap.

## Architecture revealed by the decompile (why the gap exists)

Reading the retail decompiles, the three eyeballed gaps are **one** root
cause: retail renders the menu through an **MFC-style CView scene graph +
cursor objects with vtable dispatch**, while the port draws flat inline.

`main_loop_body@0x4b8a40` (CMainFrame per-frame poll, `this`=`in_ECX`):
- `this+0x1e8[idx]` = **cursor object array**, `this+0x214` = active cursor
  index, `this+0x208/0x20c` = last drawn cursor pos. On a move it erases at
  the old pos + draws at the new via the cursor object's `vtable+0xa0`, then
  draws the active cursor via `vtable+0x9c`. The **cursor shadow** the user
  saw is the cursor object drawing its own shadow layer (the menu finding
  already noted "2 cursors") — the port draws a single flat feather cursor.
- `this+0x8` = a **linked list of views**; each is rendered by
  `ui_screen_draw_children@0x4b57c0(view)`.

`ui_screen_draw_children@0x4b57c0` (per-view render, 244 B) is a **recursive scene-graph walk**:
iterates child nodes (`in_ECX[0x25]` array, `[0x30]` count, 0x10 stride),
tests each via `vtable+0xc8`, and on the node whose index == `in_ECX[0x35]`
(**the hovered/selected index**) dispatches `vtable+0xd4` — the highlight
(gold) draw — then recurses via `ui_view_draw_into_buffers@0x4b96c0`. The **1-frame gold snap +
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

---

# CView object model — Inc-0 RE foundation (vtables + class layout)

> **2026-06-02 (pm4).** Completes Inc-0 of `docs/plans/cview-object-model.md`
> (the gate for Inc-2/Inc-3). Byte-level verified against
> `vendor/original/Patrician3.exe` with r2 (`pxw` over the two vtables,
> `pdf`/`pdr` on the slot targets that Ghidra's export dropped). The headline
> result is a **correction**: the dispatched slots that the earlier writeup
> (above) and the M1-hover commit called the *gold draw* are in fact an
> MFC-style **dirty-rect invalidation + dirty-driven repaint** — there is no
> per-frame "gold ramp" method to port. See "Corrected gold mechanism" below.

## The two vtables (both fully enumerated)

| class | vtable VA | role | ctor / dtor |
|---|---|---|---|
| **view base** | `0x0066ccf8` | the `+0x8` view-list nodes (menu/title view + children) | (per-screen; title view is static `.data` @ `0x006cc434`) |
| **C2DAnimation** | `0x006702f0` | the 2 cursor/scene objects embedded at scene `+0x20`/`+0xf8` | `anim2d_ctor@0x4acdd0` / `anim2d_dtor@0x4ace40`, array-built by `0x639e9c(begin,stride=0xd8,count=2,…)` |

Both derive from a common base: the slots below `~+0xe0` are **identical
pointers** in both vtables (base impls); the render/anim slots are overridden
per type. The view base vtable runs to `≥0x53` slots; the C2DAnimation vtable
ends at `~0x46` (followed by float data at `0x670408`).

## Dispatched-slot table (byte offset → target VA → role)

Captured from `main_loop_body@0x4b8a40` (per-frame poll), `ui_screen_draw_children@0x4b57c0` (view walk),
`ui_view_draw_into_buffers@0x4b96c0` (per-node blit). `S?` = shared base / `O` = overridden.

| byte | slot | view `0x66ccf8` | C2DAnim `0x6702f0` | S/O | role (verified) |
|---|---|---|---|---|---|
| `+0x40` | 0x10 | `0x00402470` | `0x004add50` | O | fill a `{w,h,…}` dims struct (out-param) |
| `+0x44` | 0x11 | `0x004bdac0` | `0x004bdac0` | S | width accessor (→ `+0x40`) |
| `+0x48` | 0x12 | `0x004bdae0` | `0x004bdae0` | S | height accessor (→ `+0x40`) |
| `+0x60` | 0x18 | `0x00402530` | `0x00402530` | S | set clip/region (out-param rect) |
| `+0x98` | 0x26 | `0x004b57b0` | `0x004ad530` | O | "Update" / per-frame state tick |
| `+0x9c` | 0x27 | `0x0042f280` | `0x004ad540` | O | **full animated draw** (steps anim channels by virtual clock `g_now_ms@0x6dccf0`) |
| `+0xa0` | 0x28 | `0x004b8660`→`0x004b1980` | `0x004adc70` | O | **dirty-driven self-blit** (`IsRectEmpty(this+0x4c)` gate) |
| `+0xc8` | 0x32 | `0x004b2200` | `0x004b2200` | S | should-render predicate = `return *(u8*)(this+0x48)` |
| `+0xd4` | 0x35 | `0x004b1b10` | `0x004b1b10` | S | **invalidate whole self** → calls `+0xd8{0,0,w,h}` |
| `+0xd8` | 0x36 | `0x004b1ad0` | `0x004b1ad0` | S | **InvalidateRect**: copy rect→`this+0x4c`, tail-chain to parent `this+0x5c`'s `+0xd8` |
| `+0xdc` | 0x37 | `0x004b1ba0` | `0x004b1ba0` | S | post-draw → `+0xe0(0)` |
| `+0xe0` | 0x38 | `0x004b1b50` | `0x004b1b50` | S | set/clear dirty RECT (`this+0x49` flag + `this+0x4c` rect; `SetRectEmpty` on 0) |
| `+0xf4` | 0x3d | `0x004b6e80` | `0x00621750` | O | pre-render; iterates `this[+0xc0]` count over `this[+0x94]` array |
| `+0xf8` | 0x3e | `0x004b7020` | `0x004b2410` | O | post-render; same iteration shape |
| `+0x12c` | 0x4b | `0x0042f4f0` | — | view | resize (bit-twiddles static byte `0x6dcbdb`) |
| `+0x130` | 0x4c | `0x004b5a50` | — | view | **Render — `ret 4` NO-OP STUB** on the title view |
| `+0x134` | 0x4d | `0x004b5a60` | — | view | last-pass → trampolines to `+0x138` |
| `+0x138` | 0x4e | `0x004b5a90` | — | view | last-pass body |

## View object data layout (offsets within a `0x66ccf8` instance)

Recovered from the slot impls (`0x4b1980`, `0x42f280`, `0x4b1b50`, `0x4b1ad0`):

| offset | meaning |
|---|---|
| `+0x10` | once-per-frame "drawn" latch (compared to `0x670f6c`=1; matches the `do{}while(i<1)` guard in the loops) |
| `+0x14` / `+0x18` | view origin x / y (added to the parent-relative pos) |
| `+0x2c` / `+0x30` | view extent w / h (child-rel) |
| `+0x48` (u8) | **visible / should-render** flag (returned by `+0xc8`) |
| `+0x49` (u8) | **dirty** flag (set by `+0xe0`) |
| `+0x4c` (RECT) | **invalid rect** `{left,top,right,bottom}` @ `+0x4c/+0x50/+0x54/+0x58` |
| `+0x5c` | **parent view ptr** (invalidation propagates up this chain) |
| `+0x19c` | embedded sub-view / cursor object (its `+0x9c` is called recursively) |
| `+0x278` | a child/anim table `{…, count@+0x14, data@+0xc, stride 0x10}` |
| `+0x28c` | anim frame index (clamped `<8`; indexes `0x6970d8/0x6970dc` tables) |
| `+0x294` | anim channel list, stepped against virtual clock `g_now_ms@0x6dccf0` |

## Child-node layout (the `ui_screen_draw_children@0x4b57c0` recursive walk)

A view's children live in a flat array on the **parent view** struct:

| parent offset | int-index in `ui_screen_draw_children@0x4b57c0` | meaning |
|---|---|---|
| `+0x94` | `in_ECX[0x25]` | child-node array base |
| `+0xc0` | `in_ECX[0x30]` | child count |
| `+0xd4` | `in_ECX[0x35]` | **selected child index** (data member) |

Each node is `0x10` bytes = `{view*, dx, dy, dz}`. The walk:
`+0x60` set clip → for each child: `+0xc8` should-render? → **if
`idx == parent+0xd4` (selected) call `child->+0xd4`** → recurse `ui_view_draw_into_buffers@0x4b96c0`
(which does `child->+0xa0` blit). The two `0xd4`s are unrelated: parent **data
field** `+0xd4` (selected index) vs **vtable slot** `+0xd4` (invalidate).

## Corrected gold mechanism (supersedes "vtable+0xd4 = gold draw")

The model is **MFC dirty-rect repaint**, not an explicit highlight method:

1. Hover changes the parent's **selected index** (`view+0xd4` data field), set
   by the WndProc `OnMouseMove`/hit-test path (writer not yet located — Inc-3).
2. `ui_screen_draw_children@0x4b57c0` calls the newly-selected child's **`vtable+0xd4`**
   (`0x4b1b10`) → `vtable+0xd8` (`0x4b1ad0`): copies `{0,0,w,h}` into the
   child's invalid-RECT (`+0x4c`) and **tail-chains up the parent pointer**
   (`+0x5c`) accumulating the dirty region — pure CPU rect bookkeeping.
3. Next frame, the child's **`vtable+0xa0`** (`0x4b1980`) sees a non-empty
   invalid-RECT (`IsRectEmpty(this+0x4c)` is false) and **re-blits** the node.

So the **1-frame gold snap** = "selection invalidates the item; it repaints on
the next frame." There is **no per-frame alpha-ramp method** in the vtable —
the earlier claim that "the exact per-frame decrement lives in the menu node's
`vtable+0xd4` handler" (M1 commit `138f78c`) is **retracted**: `+0xd4` only
invalidates. The actual gold *pixels* + any fade are produced when the dirty
node re-blits, and (per the M1 finding) that blit replays through an **internal
`ddraw_Dll.dll` buffered path** — which is exactly why the SGL export probes
saw only init/teardown: the CPU side here just marks rects dirty. See
engine-quirk #27.

## Construction (Inc-0c) — where the model is built

- **Cursor/scene array + the singleton's render bring-up**: `CWinApp::InitInstance`
  (`app_init_instance@0x463240`) → `ui_screen_list_load_cursors@0x4b8940`. The two C2DAnimation cursor objects are
  **embedded inline** in the scene singleton at `+0x20` and `+0xf8` (each
  `0x36*4 = 0xd8` B); `ui_screen_list_load_cursors@0x4b8940` populates the pointer table `+0x1e8[2]` →
  `{this+0x20, this+0xf8}`, zeroes the hotspots `+0x1f0[2][3]`, sets `+0x214=0`
  (active idx) and `+0x228=1` (extra-layer flag), calling each object's
  `vtable+0x08` (init/load) and `vtable+0xd4` (invalidate) once. CScreenList
  subobject @ `+0x18` (vtable `0x00670ca4`, ctor `ui_screen_list_ctor@0x4b8740`) — see
  `winmain-and-bootstrap.md`.
- **The `+0x8` menu view-list + selected-index logic**: NOT built at title-init
  — on the title screen the `+0x8` view is the inert static `.data` object
  `0x006cc434` whose Render slot is a no-op (`winmain-and-bootstrap.md`). The
  interactive menu nodes (the 8 items + their selected-index/hit-test) are
  stood up by the **title→menu scene state `ui_menu_tick_items@0x43d030`** (4029 B; the
  archive/ROADMAP.md "title event loop"; manipulates `+0x214` and the `+0x8` list; 7
  `PATRIZ` strings). Tiny scene-transition helpers: `0x43ed40` (99 B, sets
  `+0x214` then enters `ui_screen_message_loop@0x4b70c0`). **`ui_menu_tick_items@0x43d030` is the Inc-3 RE
  target** — it owns the menu node class, its child array, and the
  selected-index writer.

## What this means for the increments

- **Inc-1 (cursor)** stays retired (cursor blow-out is the 16-bpp secondary,
  quirk #22 — not the object model).
- **Inc-2 (view-list dispatch) — ✅ DONE 2026-06-02 (pm5), `src/view.{c,h}`,
  host-tested (`tests/test_view.c`, 30 checks).** Ported `ui_screen_draw_children@0x4b57c0`
  (clip → per-child should-render → selected-`+0xd4` → recurse
  `ui_view_draw_into_buffers@0x4b96c0`) + the dirty-rect base methods + accessors. Deferred: the
  `+0xa0` terminal raster (`0x4b1980 → 0x4bb140`, indirect SGL jump) is a
  sink hook; building the live `+0x8` list + calling the walk from
  `main_loop_body@0x4b8a40` waits on Inc-3 (an empty list has nothing to draw).

  Two helpers decoded during the port (were unresolved above):
  - **`0x6592c2` = MFC `CRect::DeflateRect`** (margin form: `left+=l`,
    `top+=t`, `right-=r`, `bottom-=b`) — the body of `+0xe0`'s non-NULL
    branch (`0x4b1b50`), which then `SetRectEmpty`s if any edge went < 0.
  - **`ui_view_get_force_draw@0x4b2220` = the second render gate**: `return *(u8*)(view+0x0c)`.
    The walk renders a child when `should_render()` (`+0xc8` = `view+0x48`)
    **OR** this `+0x0c` force flag is set. (Distinct from `ui_view_is_visible@0x4b2200`,
    the `+0xc8` impl — note the one-digit VA difference.)
  - Confirmed `+0x60` set-clip (`0x402530`) emits the view **origin**
    (`+0x14/18/1c`) and `+0x40` get-dims (`0x402470`) the **extent**
    (`+0x2c/30/34`); the `ui_screen_draw_children@0x4b57c0` child position is
    `parent_origin + node delta` (the Ghidra decompile's apparent axis
    rotation is mislabeled overlapping stack slots — the r2 disasm flow is
    self-consistent).
- **Inc-3 (menu node + gold)** must come from `ui_menu_tick_items@0x43d030`: the menu node's
  own `+0x9c`/`+0xa0` render and where its gold color/alpha lives. Open
  question carried forward: whether the fade is a CPU-side per-item alpha
  (stepped by `g_now_ms@0x6dccf0`, like the `0x42f280` anim-channel loop) or is
  entirely inside the `ddraw_Dll.dll` buffered blit (quirk #27). Resolving it
  needs either the Inc-3 port or a ddraw-DLL trace — not more `Patrician3.exe`
  static RE.
