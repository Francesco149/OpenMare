# Plan: faithful CView object-model port (menu render parity)

> Decision 2026-05-29 (user): port retail's CView scene-graph + cursor-object
> model rather than tune menu.c's inline approximation. Rationale: the gold-
> snap / un-hover-fade / cursor-shadow gaps share **one** root cause (the port
> draws flat; retail dispatches through a view hierarchy), and the object model
> is shared by **every** later screen (Single Game / Load / Options / Credits),
> so it's the foundation, not a one-off.
>
> Grounded in `docs/findings/menu-render-callgraph.md` (call-graph-verified) +
> the retail decompiles cited below. Verify each increment by re-running the
> Phase-1 call-trace diff (a correct port moves a retail-only row → overlap)
> AND a live eyeball vs retail (per `feedback_validate_subjectively`).

## The object model (from the decompile)

Central per-frame object = the scene/state singleton (`in_ECX` of
`FUN_004b8a40`; related to `DAT_006d1c7c`). Relevant layout:

| offset | meaning (main_loop_body `FUN_004b8a40`) |
|---|---|
| `+0x08` | head of a singly-linked **view list**: node = `{next, ?, view*}` |
| `+0x10` | active-view count (`>0` gates the per-frame view dispatch) |
| `+0x0c` | active document/view holder (`*(+0xc)+8` = current view*) |
| `+0x1e8[idx]` | **cursor-object array** (vtable objects) |
| `+0x1f0[idx*0xc]` | cursor hotspot offset (subtracted from mouse pos) |
| `+0x208/+0x20c` | last-drawn cursor x/y (move detection vs `DAT_006dab50/48`) |
| `+0x214` | active cursor index |
| `+0x228` (byte) | "draw extra cursor layer" flag (drives `vtable+0x130/+0x134` + `FUN_004bb440`) |
| `+0x229` (byte) | "suppress DispatchMessage" flag |

View object vtable slots seen per frame (in `FUN_004b8a40` + `FUN_004b57c0`):
`+0x60` (set clip/region), `+0x98`(arg 0xffffffff), `+0x9c`(cursor draw at
pos), `+0xa0`(cursor blit at &pos), `+0xc8`/200(should-render? → char),
`+0xd4`(**highlight/selected draw = gold**), `+0xdc`, `+0xf4`, `+0xf8`,
`+0x130`, `+0x134`.

Per-view render `FUN_004b57c0` (244 B) is a **recursive scene-graph walk**:
child array `in_ECX[0x25]`, count `[0x30]`, 0x10 stride; selected index
`[0x35]`; recurse via `FUN_004b96c0`. Node whose index == `[0x35]` gets
`vtable+0xd4` (gold). Other view types exist (e.g. `FUN_004ad680` = a
grid/table panel with cell-border line draws) — port per-type as reached.

## Increment plan (each independently verifiable)

**Inc 0 — RE foundation (this is the gate; partly done).**
Finish characterizing: (a) the cursor-object class — constructor, vtable,
the shadow layer; (b) the view base class vtable (the ~11 slots above); (c)
where the scene singleton + its view list/cursor array are constructed
(callers of `FUN_004b70c0` at all.c ~35098/35526/35917/36657 set `+0x214`
then enter the loop — the scene/state region `FUN_0043cxxx`). Output: extend
`findings/menu-render-callgraph.md` with the class layouts + vtables. Use
`mem_watch.py` (parity Phase 2) if a writer is dispatch-hidden.

**Inc 1 — cursor object + shadow (self-contained, fixes gap #3).**
Port the cursor-object array (`+0x1e8`) + the per-frame erase-old/draw-new
(`vtable+0xa0`) + active-cursor draw (`vtable+0x9c`) + the `+0x228` extra
layer = the **shadow**. Replaces menu.c's flat feather cursor. Smallest
faithful slice; verify cursor shadow appears + tracks 1:1.

**Inc 2 — view-list + base view dispatch.**
Reconstruct the scene singleton's view list (`+0x8`) + the per-frame walk
(`FUN_004b8a40`'s view loop) calling a ported `FUN_004b57c0`. Stand up the
view base class + vtable. Menu becomes one view in the list.

**Inc 3 — menu view + selected-index gold (fixes gaps #1, #2).**
Port the menu's view node so `vtable+0xd4` does the gold draw keyed on the
selected index (`[0x35]`), with retail's 1-frame snap + un-hover fade as the
node's own state machine. Retire menu.c's inline gold ramp.

**Inc 4 — generalize.**
Port additional view types (grid/table `FUN_004ad680`, etc.) as later
screens reach them. The object model now carries forward.

## Verification loop (every increment)

1. Re-diff: `call_trace_diff.py --retail runs/ct-retail-hover2/... --port
   <fresh port trace> --retail-frame 415 --port-frame N`. Expect the
   increment's target VA(s) to move retail-only → overlap (add a
   `CALL_TRACE_ENTER` at each ported fn).
2. Live eyeball vs retail (hidden+turbo headless grab, then a windowed live
   check for gold-snap/fade/shadow) — internal overlap is necessary, not
   sufficient (memory `feedback_validate_subjectively`).
