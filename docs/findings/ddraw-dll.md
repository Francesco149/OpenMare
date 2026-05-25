# Finding: `ddraw_Dll.dll` (Ascaron SGL renderer) — internals

> First revised: 2026-05-24.
> **2026-05-24 update**: the `back_buffer + 0x48` hypothesis from the
> previous session was FALSIFIED via Frida — the field IS set in both
> retail and drop-in (= the wrapper's IDirectDrawSurface7 back buffer
> at `DAT_050889b0`).  The actual blocker was that the *active
> clipper* never got a rect, so `FUN_05001a90` (the rasterizer's clip
> validator) returned 0 for every FillSolidRect and secondary's buffer
> stayed all-zero.  See "Resolution" section below.
> Cross-references:
> - `docs/findings/sgl-renderer.md` — the *engine-side* view of SGL: how
>   `Patrician3.exe` resolves the 180 `sgl_*` exports and drives the per-
>   frame render path.  This doc covers the *DLL-side* implementation —
>   what each call actually does inside `ddraw_Dll.dll`.
> - Decompile: `docs/decompiled-sgl/` (gitignored).  Generate via
>   `nix develop -c bash tools/ghidra-headless-sgl.sh`.
> - Binary: `vendor/original/ddraw_Dll.dll` (~540 KB, MSVC 6).
>
> **Scope**: full reverse engineering of the SGL renderer so we can both
> drive it correctly from our drop-in *and* recreate it in `src/` as
> part of Phase 5.  Decided 2026-05-24 after three sessions of Frida-
> side hypothesis-testing failed to find the root cause of the wrapper-
> engaged black screen.

## Bird's eye

`ddraw_Dll.dll` exports **198 `sgl_*` functions** (engine resolves the
first 180 by GetProcAddress; the rest exist but aren't in
Patrician3.exe's function-pointer table).  Internally the DLL is built
around an OOP-ish object model in C++, exposed as flat C functions
that dispatch to vtables.

### Key state globals

| VA              | role (best current guess)                                 |
|-----------------|-----------------------------------------------------------|
| `0x0506e898`    | 2D clipping mode (`sgl_Set2dClippingMode` value)          |
| `0x0508d084`    | "clipping enabled" bool (= mode != 0)                     |
| `0x0506e92c`    | active clipper (`sgl_SetActiveClipper`)                   |
| `0x0506e93c`    | constant color (`sgl_SetConstantColor`)                   |
| `0x0506e960`    | active "state" record — `+0x20` = current dest index,
|                 | `+0x24` = current dest object pointer                     |
| `0x0506e980`    | active *source* surface object (read by Blt-family fns)   |
| `0x0506e984`    | active *destination* surface object — `sgl_FillSolidRect`,|
|                 | `sgl_ClearBuffer`, `sgl_Blt_RC` all dispatch through      |
|                 | `(*DAT_0506e984)->vtable[N]` where N varies per call      |
| `0x05080b34`    | "default" / primary surface (index 0 of the surface stack)|
| `0x05080b38`    | "secondary" surface (alias for `-1` and `-4`)             |
| `0x05080b3c`    | current **active screen** — set by activate path; read by |
|                 | `FUN_0500fd10` / `FUN_0500fd20` (which returns its `+0x6c`|
|                 | field, the "back buffer" — alias for index `-3`)          |
| `0x05080b40`    | "default screen" sentinel (used by `sgl_DestroyActiveScreen`) |

### Object hierarchy

All "surface" objects (primary, secondary, back_buffer, screen) share
a common base class (`PTR_FUN_05050ad0`, ctor `FUN_05012e60`).  The
base is ~0x48 bytes and contains the pixel-buffer descriptor:

| offset | type     | role                                            |
|--------|----------|-------------------------------------------------|
| +0x00  | void *   | vftable                                         |
| +0x04  | int      | class/flavor tag (1=primary, 3=secondary, ...) |
| +0x0c..+0x14 | ptr×3 | dispatch-list intrusive node (prev/next/self) |
| +0x18  | void *   | **pixel buffer base pointer**                  |
| +0x1c  | void *   | palette source (8-bit modes)                    |
| +0x20  | ushort   | width (pixels)                                  |
| +0x22  | ushort   | height (pixels)                                 |
| +0x24  | uint8    | bytes-per-pixel (4 for 32bpp, 1 for 8bpp)      |
| +0x25  | uint8    | (alt bpp / format byte)                        |
| +0x28  | uint32   | **stride** (bytes per row, rounded up to 4)    |
| +0x34  | uint32   | flags (bit 5=palette, bit 6=`Resize` set this) |
| +0x38  | int16    | refcount (incremented per `set_dest` acquire)  |
| +0x3a  | uint8    | acquire-mode flags (set on acquire)            |
| +0x44  | void *   | lazy 0x400-byte palette buffer                  |

| object            | size  | vtable             | allocated by                | role                                 |
|-------------------|-------|--------------------|-----------------------------|--------------------------------------|
| Screen            | 0x7c  | `PTR_FUN_050512b8` | `sgl_InitScreen`            | window + display mode binding (itself a surface) |
| Clipper / RT      | 0x70  | `PTR_FUN_05050f64` | `sgl_GetRectClipper`        | render target with its own back buf  |
| Back buffer       | 0x254 | `PTR_FUN_05050d70` | activate-screen ctor (`FUN_050167c0`) | offscreen surface; stored at Screen+0x6c |
| Primary (`DAT_05080b34`)  | 0x70  | `PTR_FUN_05050ca0` | global init (FUN_0501c450) via `FUN_050162d0` | "primary" surface — index 0; **slot 1+24 are `ret` stubs** |
| Secondary (`DAT_05080b38`)| 0x48  | `PTR_FUN_05050fc8` | global init (FUN_0501c450) via `FUN_0501bf30` | "secondary" surface — alias for indices `-1` and `-4`.  Stays zeroed until **`sgl_screen::activate` calls `secondary->Resize(w, h, 0)`** (vtable slot 5). |
| Default screen (`DAT_05080b40`) | 0x7c | `PTR_FUN_05050e78` | global init (FUN_0501c450) via `FUN_05016790` | "default" screen sentinel used by `sgl_DestroyActiveScreen` |
| Dispatch state (`DAT_0506e960`)| 0x40 | (none — plain class) | global init via `FUN_0501d720` | holds `active_source` (+0x20) and `active_dest` (+0x24) |

**Where the buffer comes from.**  The base ctor zeroes `+0x18` (and
the other surface fields).  The actual pixel buffer is allocated by
`FUN_05013800` (**"Resize"** — base-class method).  It frees any old
buffer, sets width/height/stride/bpp, allocates `H * stride` bytes
via `FUN_0501d5b0`, stores the pointer at `+0x18`, and zero-fills.

Secondary's vtable slot 5 (`FUN_0501bf60`) is a Resize *thunk*:
clamps W and H to a minimum of 0x20, calls `FUN_05013800` only if
dimensions changed, returns 1.

**The buffer is plugged in via screen activate.**  `sgl_screen::
activate` (vtable slot 51 = `FUN_05024cb0`) is called by
`sgl_InitScreen` near the end.  Among many other things it:

1. Resolves the screen's own dimensions (`GetClientRect` in
   windowed mode, or from saved width/height fields in fullscreen).
2. Calls `FUN_05026000(screen->back_buffer + 0x50, w, h)` — passes
   dimensions to the back-buffer's clipper-state sub-object.
3. Calls `secondary->vtable[5](w, h, 0)` — **THE allocation site
   for secondary's pixel buffer**.  After this, secondary has a
   real `w * h * 4` byte buffer, width/height/stride/bpp all set,
   so subsequent `set_dest(secondary)` succeeds.
4. Calls `FUN_05002c40(&local, DAT_050889ac)` to copy a buffer
   descriptor from the global `DAT_050889ac` into the **screen
   object's own** base-surface fields (+0x18..+0x28).  So the
   screen is *itself* a usable surface, backed by whatever the
   wrapper DDRAW set up at `DAT_050889ac`.

### How `sgl_FillSolidRect` actually reaches pixels (corrected)

Previous notes claimed `active_dest = secondary` after init and that
secondary's vtable handled the draws.  That's correct in detail but
the *mechanism* is different from what was assumed:

- `sgl_SetRenderDest(-1)` → `sgl_dispatch::set_dest(secondary)`
  (`FUN_0501dbf0`).  This calls `secondary->vtable[1](0, 2)` —
  "AcquireAsDest".  On first call after activate, secondary has just
  been resized so width/height/bpp/buffer are all non-zero, the
  acquire returns 1, and `active_dest = secondary` sticks.

  Fallback: if the acquire returns 0 (zero dims or null buffer), the
  set_dest body unconditionally assigns `active_dest = primary`.
  Primary's vtable slot 1 is `xor eax,eax; ret 8` (always returns
  0) and primary's slot 24 (FillSolidRect) is a bare `ret 0x10`.
  So **falling back to primary means every subsequent draw silently
  no-ops** — this was the original black-screen hypothesis.

- `sgl_FillSolidRect(x, y, w, h)` → `active_dest->vtable[24](x, y, w, h)`.
  Secondary's slot 24 (`FUN_05015330`) is a clipping wrapper:
  stashes `this->[0x18]` (buffer base) to `DAT_0508d028` and
  `this->[0x28]` (stride) to `DAT_0508d030`, validates clip via
  `FUN_05001a90`, then loops calling `this->vtable[23]` (the
  per-rect raw fill).

- Secondary's slot 23 (`FUN_050152c0`) is the raw fill: stashes
  the rect into more globals (`DAT_05063de0..ec`) then calls
  `FUN_050921fb(stride_remainder, clip_left)` — the **actual
  rasterizer**.  FUN_050921fb writes pixels at
  `base + y*stride + x*4` directly into the buffer set by
  `DAT_0508d028` (i.e. secondary's `+0x18`).

  Branches on `DAT_0508d085` (= primary's `+0x37`, copied in by
  slot 24): 2 = modulate-by-color, 3 = additive-add, others (TBD)
  for other blend modes.

- Secondary's slot 19 (`FUN_05014f50`) is Blt_RC.  Gets the active
  *source* (`DAT_0506e980`) → calls source->vtable[3] with an
  `AIM_IMAGE` to read pixel data, then loops `FUN_05014d80(this,
  ...)` — the software blit worker — with the rect clipped by
  `DAT_0506e314..320` (the active clip-rect globals set by slot 24
  / `FUN_05001a90`).

- Secondary's slot 25 (`FUN_05015440`) is ClearBuffer: just
  saves/clears blend mode + 2D clip, then re-enters its own slot 24
  with `(0, 0, this->width, this->height)`.

So the per-frame `sgl_ClearBuffer` + `sgl_FillSolidRect` calls hit
secondary's raw rasterizer FUN_050921fb writing into secondary's
`+0x18` buffer — that's where our drop-in's draws land.  The
end-of-frame `Blt_RC` composites secondary → screen back_buffer
(see §"End-of-frame composite", TBD).

Screen + Clipper sizes match retail's allocation pattern; the back
buffer is the largest single allocation in the SGL surface graph.

### `DAT_0506e984` writer (resolved)

The "0 writes / 100+ reads" mystery from the previous note: writes
do exist, Ghidra just labeled them as `this+0x24` stores inside
`FUN_0501dbf0` (now `sgl_dispatch::set_dest`).  The single writer is
that one function — it implements the acquire-or-fallback logic
described above.  The decompile pseudo-C:

```c
void sgl_dispatch::set_dest(sgl_dispatch *this, surface *new_dest) {
    if (this->active_dest == new_dest) return;
    surface *saved_src = this->active_source;
    this->active_source = primary();           // FUN_0500fcf0
    register_on_list(this, primary());          // FUN_0501c2a0
    this->active_dest->vtable[2]();             // unbind OLD dest
    if ((new_dest->flags_at_0x34 & 0x20)
        || new_dest->vtable[1](0, 2) == 0) {    // acquire NEW dest
        new_dest = primary();                   // fallback
    }
    this->active_dest = new_dest;               // ← the elusive write
    this->active_source = saved_src;
    register_on_list(this, saved_src);
}
```

### Internal allocator

`FUN_050419f6(size)` is the SGL DLL's general allocator (likely a thin
wrapper around `HeapAlloc` / `operator new`).  Every object above goes
through it.  Failure returns NULL — caller treats as fatal except
where graceful degradation is documented (e.g. font-load failures).

## Per-call dispatch — how `sgl_FillSolidRect` actually executes

The retail engine sees:

```c
sgl_FillSolidRect(int x, int y, int w, int h);
```

Inside the DLL, this is a 32-byte forwarder:

```c
void __cdecl sgl_FillSolidRect(p1, p2, p3, p4) {
    (**(code **)(*DAT_0506e984 + 0x60))(p1, p2, p3, p4);
}
```

That's vtable slot `0x60/4 = 24` of whatever object is currently
plugged into `DAT_0506e984` — the "active destination surface".

`sgl_ClearBuffer(mode, color, depth)` does the same shape, slot
`0x64/4 = 25`.  `sgl_Blt_RC(arg)` slot `0x4c/4 = 19`.  So our entire
2D draw / clear / blit surface is dispatched through one global pointer.

### What's missing in our drop-in (2026-05-24, post-resolve)

Resolved: secondary IS allocated via `screen::activate ->
secondary->Resize(w, h, 0)`, and our drop-in does trigger that path
(`sgl_InitScreen` returns non-NULL in the live logs).  So:
- secondary has a buffer
- `set_dest(-1)` succeeds → `active_dest = secondary`
- our `FillSolidRect` calls write into secondary's `+0x18` buffer

### Composite path (Blt_RC) — partly mapped

End-of-frame in retail is:

```
SetRenderSource(-1)   → active_source = secondary
SetRenderDest(-3)     → active_dest   = current_screen->back_buffer
Blt_RC(0)             → back_buffer::vtable[19](0)
SwapBuffer(2)         → present
```

`back_buffer::vtable[1]` (acquire, `FUN_05003700`) returns 1
unconditionally — just fills the optional out_image with
`(buffer, _, w, h, stride)` from `this+0x18..+0x28`.  So set_dest(-3)
**always succeeds**, no fallback to primary.

`back_buffer::vtable[19]` (Blt_RC, `FUN_05003c50`) has **two
branches** keyed on `source->flag_4` (= base class `+0x04`):

- **Hardware path** (`source->flag_4 == 4`).  Calls the renderer
  interface at `this+0x48` to issue a `Blit` via DirectDraw/D3D9.
  Triggers when the source is another back_buffer (flag_4=4) or a
  screen (flag_4=4) — the "compositor surfaces".
- **Software path** (`source->flag_4 != 4`).  Used for our case,
  because **secondary has `flag_4 = 3`** (set by its ctor
  `FUN_0501bf30`).  Body:

  ```c
  AIM_INIT(local_64);
  if (FUN_05003660(this)) {          // lock dest pixels via this+0x48 (renderer)
      FUN_05004090(source, local_64);     // get source pixel descriptor
      FUN_05004090(this,   auStack_38);   // get dest   pixel descriptor
      do {
          FUN_05004120(this, clip_left, clip_top, ..., local_64); // SOFTWARE blit
      } while (FUN_050019f0());
      this+0x48->vtable[32](0);     // unlock dest
      this+0x18 = NULL;             // invalidate cached lock
      this+0x28 = NULL;
  }
  AIM_FREE(local_64);
  ```

  The lock/unlock pair (`FUN_05003660` + `this+0x48->vtable[32]`)
  acquires the underlying DDraw / D3D9 surface for CPU write, copies
  pixels via `FUN_05004120` (a generic copy-rect-with-format
  conversion), then unlocks.  After unlock, the wrapper sees the
  modified surface and presents it on the next SwapBuffer.

  `flag_4 == 1` (primary) gets the SAME software path (else branch).

**Open: what populates back_buffer's `+0x48` (renderer interface)?**
Without it, both branches fail.

### Static-analysis sweep (2026-05-24, post-Blt_RC trace) — NEGATIVE

Exhaustive grep of the SGL DLL decompile for non-zero writes to
either `(this + 0x48)` or `param_1[0x12]` (= the same byte offset
when `param_1` is an `int*`).  Filtered out `= 0`, local-array
inits, float writes, and unrelated CreateThread plumbing.  The four
candidates that survive:

| line  | function                | what it actually writes                              |
|-------|-------------------------|-------------------------------------------------------|
| 10185 | FUN_0500fe50 (state save) | `puVar7[0x12] = DAT_0506e8a4` — into a 0x100-byte snapshot buffer, not a surface |
| 11012 | FUN_05011220 (descriptor copy) | copies `+0x18` to `+0x48` of a different class (texture / unrelated) |
| 26832 | sgl_screen::activate (FUN_05024cb0) | `screen->+0x48 = DAT_050889ac` — the SCREEN surface, not back_buffer |
| 35741 | FUN_05030be4 (CreateThread wrapper) | thread-param array slot, unrelated     |

So the SGL DLL **never writes back_buffer's +0x48 anywhere**. The
field is left at the explicit `0` that `FUN_05003630` (parent ctor)
sets at line 1802.  Confirmed by:

- back_buffer's vtable (PTR_FUN_05050d70) inspected slot-by-slot via
  r2 `pxq 0x100 @ 0x05050d70`. No slot's body writes `+0x48`
  (slots that *read* `+0x48`: 1=Acquire, 3=Begin, 4=End, 18=ParamBlit,
  19=Blt_RC; slots 47/48/49/50 are 1-byte `return 1` / `return 0`
  stubs, not initializers).  Slot 47 is the `vtable[0xbc]` call from
  `sgl_screen::activate` at line 26837 — a "back_buffer ready?" probe
  that just returns 1, NOT a deferred initializer.
- SGL DLL imports from `DDRAW.dll` are only `DirectDrawCreate` and
  `DirectDrawEnumerateA` — no private "register surface with renderer"
  callback the wrapper could use to inject the pointer back.  The
  wrapper sees SGL as a plain DDraw client.
- The Ascaron wrapper (`vendor/original/ddraw.dll`) does not import
  d3d9.dll statically and exports only standard DDraw API surface,
  so it has no static channel to write into SGL's internal structs
  even if it wanted to.

### Vtable-shape evidence — `+0x48` IS an IDirectDrawSurface7*

The vtable slots that read back_buffer+0x48 (numbered) match
DirectDrawSurface7's well-known vtable exactly:

| reader                 | reads `+0x48`->vtable[N] | DX7 IDirectDrawSurface7 method |
|------------------------|--------------------------|---------------------------------|
| FUN_05003660 (lock)    | slot 25 (offset 0x64)    | **Lock**                        |
| FUN_050036d0 (unlock)  | slot 32 (offset 0x80)    | **Unlock**                      |
| FUN_05003740 (Begin)   | slot 25 (offset 0x64)    | Lock (used again for begin path) |
| FUN_050037e0 (End)     | slot 32 (offset 0x80)    | Unlock                          |
| FUN_05003c50 (Blt_RC, hw) | slot 5 (offset 0x14)  | **Blt**                         |

So back_buffer's `+0x48` is unambiguously an `IDirectDrawSurface7*`
— likely the wrapper-side back-buffer surface stored at
`DAT_050889b0` after `FUN_05025340` calls
`primary->GetAttachedSurface(... &DAT_050889b0)`.

### Resolution (2026-05-24 capture run) — hypothesis FALSIFIED

Ran `tools/frida/openmare-agent.js`'s `sgl_init_trace` against both
retail and the drop-in.  The probe on `sgl_InitScreen` onLeave
reads `DAT_05080b3c` → `screen+0x6c` → `+0x48`.  In both runs the
value is non-NULL and equals `DAT_050889b0` (the wrapper's
IDirectDrawSurface7 back buffer):

| run     | screen     | back_buffer | bb+0x48 (renderer iface) | dds_backbuf @ +0x889b0 |
|---------|------------|-------------|--------------------------|------------------------|
| retail  | 0x4210d60  | 0x421abd8   | 0x3052900                | 0x3052900              |
| drop-in | 0x4000d60  | 0x400abe8   | 0x4342930                | 0x4342930              |

So the field IS being plumbed correctly — by some path we haven't
fully traced statically.  Best guess: an early indirect access via
`screen->vtable[N]` during activate that the Ghidra decomp didn't
clearly expose as a `+0x48` store.  Investigation parked — it's not
the bug.

**Frida hook quirk**: the DLL-side `Interceptor.attach` on
`sgl.findExportByName('sgl_InitScreen')` mysteriously did not fire
for retail (it worked fine for the drop-in).  The retail probe
above came from a fallback hook on the EXE-side thunk
`Patrician3.exe+0x4bb590` (`jmp [0x6da99c]`).  Cause unknown,
likely a Frida regression on indirect-jmp tail-call interception.

### Real blocker: empty active clipper

With `bb+0x48` ruled out, the next probe added secondary's buffer
sampling to the `back_buffer::Blt_RC` hook.  Drop-in result:
secondary's `+0x18` buffer was allocated (`0x12035060`) and the
right dims (1920×1080, 32 bpp, stride 7680) but **every pixel was
zero**.  Meaning none of our `sgl_FillSolidRect` calls actually
wrote anything — they were silently dropped before reaching the
rasterizer.

The drop chain:

1. `sgl_FillSolidRect` → `active_dest->vtable[24]` =
   `FUN_05015330` (secondary's slot 24, the "clip-and-fill"
   dispatcher).
2. `FUN_05015330` calls `FUN_05001a90(rect)` to validate the clip,
   then loops `vtable[23]` (raw fill) for each clipped sub-rect.
3. `FUN_05001a90` with `DAT_0506e898 == 3` (clipping mode 3) calls
   `active_clipper->vtable[11](rect)` first; if that returns 0,
   `FUN_05001a90` returns 0 → outer loop doesn't execute → no draw.
4. Our active clipper was an empty render target (just allocated
   via `sgl_GetRectClipper`, never populated).  Vtable[11] on an
   empty clipper returns 0.

Two fixes layered together resolve it:

- Call `sgl_AddClipRect_4i(0, 0, w, h)` once per frame after
  `sgl_SetActiveClipper(rt)` — gives the clipper at least one
  rect so its iterator yields data and `FUN_05001a90`'s mode-2
  path succeeds.
- Drop our drop-in's per-FillSolidRect `Set2dClippingMode(3)` bracket
  down to mode 2.  Mode 3 in `FUN_05001a90` adds the
  `vtable[11](rect)` test that returns 0 for our single full-window
  clip rect.  Mode 2 takes the simpler "iterator only" path and
  matches our state.

Confirmed via Frida sampling: with both fixes, secondary's buffer
contains the expected color data
(`src_px_0_0 = 0xffff00ff` magenta, `src_px_cyan = 0xff00ffff` cyan
at (300, 200)), and `sgl_GrabScreen` produces a BMP with the three
nested coloured rects exactly where they should be.

The end-of-frame `sgl_Blt_RC(0)` then composites that filled
secondary into the back_buffer correctly — the back_buffer-side
software-blit path works as expected once the source has content.

### What retail does differently (left open)

The sgl-trace caught retail's per-frame draw cycle (the 13 EndScene
events at 1.3 fps in the test capture).  Notably:

- retail does NOT call `sgl_AddClipRect_4i` per frame
  (sgl_trace.jsonl shows zero hits in 1037 frames)
- retail does NOT call `sgl_Blt_RC` per frame either (probably
  another Frida quirk on the Blt_RC thunk; the d3d9-trace per-
  frame pattern says SOMETHING is compositing)

So retail's full per-frame state machine still has unknowns.  But
they're no longer blockers for the drop-in.  Documented for the
eventual SGL rewrite.

`SwapBuffer(2)` then presents whatever the wrapper DDRAW has at its
backbuffer slot.  If back_buffer's +0x48 is null and the lock fails
silently, the wrapper presents an empty surface — matching our
observed all-zero `sgl_GrabScreen` output.

## Surfaces, indices, and the `-1` / `-3` sentinels

`sgl_SetRenderDest(int idx)` and `sgl_SetRenderSource(int idx)` take
either a positive surface pointer (cast to int) OR a negative
sentinel.  Translation lives in `FUN_0500fd30`:

| sentinel | resolves to                                            |
|----------|--------------------------------------------------------|
| `-4`     | `DAT_05080b38` (secondary surface)                      |
| `-3`     | `*(DAT_05080b3c + 0x6c)` (current screen's back buffer) |
| `-2`     | `DAT_05080b3c` (current screen object itself)           |
| `-1`     | `DAT_05080b38` (same as `-4`)                           |
| `0`      | `DAT_05080b34` (primary)                                |
| positive | the pointer itself                                      |

So retail's end-of-frame composite — `SetRenderSource(-1)` +
`SetRenderDest(-3)` + `Blt_RC(0)` — is "blit the secondary surface
into the current screen's back buffer" followed by `SwapBuffer(2)`
which presents that back buffer.

The inverse `FUN_0500fd80(surface_ptr)` translates a pointer back to
its sentinel index (used internally for save/restore).

## Where the WS_POPUP / desktop-size takeover lives (open carry-forward)

RE'd 2026-05-26 (partial — empirical confirmation deferred).  The
window hijack our drop-in suffers (`sgl_InitScreen` turns our 800×600
caption window into a WS_POPUP borderless surface sized to the
desktop) is the work of `FUN_05024cb0` — `sgl_screen::activate`,
vtable slot 51 of the Screen class.  That's the same function our
existing notes already point to as "where DAT_05080b3c gets set and
the back buffer gets allocated"; it does double duty.

The exact block (`docs/decompiled-sgl/all.c` ~line 26772–26783):

```c
// Inside FUN_05024cb0, after the mode-set chain succeeded:
if (*(int *)(screen + 0x50) != 0) {            // fullscreen flag
    uVar6 = GetWindowLongA(screen->hwnd, GWL_STYLE);
    if ((uVar6 & 0xff30ffff) != uVar6) {        // anything to clear?
        SetWindowLongA(screen->hwnd, GWL_STYLE,    uVar6 & 0xff30ffff);
        // mask 0xff30ffff clears: WS_CAPTION (0x00C00000),
        // WS_SYSMENU (0x00080000), WS_THICKFRAME, WS_MINIMIZEBOX,
        // WS_MAXIMIZEBOX — i.e. the caption decorations
    }
    uVar6 = GetWindowLongA(screen->hwnd, GWL_EXSTYLE);
    if ((uVar6 & 0xfffdfc7e) != uVar6) {
        SetWindowLongA(screen->hwnd, GWL_EXSTYLE,  uVar6 & 0xfffdfc7e);
    }
    MoveWindow(screen->hwnd, 0, 0,
               GetSystemMetrics(SM_CXSCREEN),
               GetSystemMetrics(SM_CYSCREEN),
               TRUE);
}
```

**Gate**: `screen+0x50 != 0` — the screen object's "fullscreen" flag.
Our drop-in passes `sgl_InitScreen(hwnd, fullscreen=0, ...)`, so this
field *should* be 0 and the gate should fail (= no hijack).

**Hypothesis (untested)**: `screen+0x50` is being set non-zero somewhere
between sgl_InitScreen's entry and `activate`'s read.  Three plausible
candidates:
1. `sgl_InitScreen` ignores the user's `fullscreen` arg and reads from
   a global (e.g. `DAT_05080bd8`, which is also checked at line 26760
   right above).
2. A previous run's screen left global cache `DAT_050889d0 != 0`,
   which forces the outer "fields changed" branch even when the
   *current* screen says windowed.
3. The wrapper `ddraw.dll` (our `ddraw_Dll.dll`) is itself a SHIM that
   forwards into MS's `ddraw.dll` exclusive cooperative-level mode
   regardless of the windowed flag — and the takeover is OS-driven,
   not from this code.

**To resolve**: write a Frida probe that, immediately after
`sgl_InitScreen` returns on the drop-in, reads `screen+0x50` and the
two style words.  If `+0x50 == 0` AND the styles are still
caption-decorated at that point, takeover happens later (maybe
inside `sgl_SwitchActiveScreen`).  If `+0x50 != 0`, find what writes
it (search for `mov [...+0x50],1` in the SGL DLL).

**Probe done 2026-05-26 against RETAIL** (`tools/analyze/initscreen_
window_probe.py`):

| field                         | value                                   |
|-------------------------------|-----------------------------------------|
| `sgl_InitScreen` arg fullscreen | **`1`** ← retail passes fullscreen=1     |
| `sgl_InitScreen` arg flags    | `0x6c8aa0`                              |
| `screen.field_50_full`        | `1` (matches the arg)                   |
| `screen.field_58_w` / `_5c_h` | `800` / `600`                           |
| `screen.field_60_bpp`         | `16`                                    |
| HWND.GWL_STYLE                | `0x94000000`  → is_POPUP=true, no CAPTION |
| HWND.rect                     | `(0, 0)–(1920, 1080)`                   |

So **retail intentionally runs fullscreen-borderless**: screen+0x50=1
because retail itself passes fullscreen=1, and the WS_POPUP takeover
in `FUN_05024cb0` does exactly what it's documented to do.  The
drop-in passes fullscreen=0, so the gate at line 26749
(`if (*(int *)(param_1 + 0x50) != 0)`) should be skipped and the
takeover should NOT fire.

**Why the drop-in still gets resized to desktop**: open question.
Possible mechanisms:
1. Wrapper `ddraw.dll` (= `ddraw_Dll.dll`) forwards into MS's
   `ddraw.dll`'s exclusive cooperative-level path regardless of the
   windowed flag — Windows then enforces the popup-borderless surface.
2. A second SGL DLL function (one of `FUN_05025030`,
   `FUN_050250e0`, `FUN_05025270`, `FUN_05025340` — the mode-set
   chain that runs BEFORE the WS_POPUP block) does its own resize
   under a different gate.
3. The drop-in is calling `sgl_InitScreen` with a `flags` arg whose
   bits force fullscreen at the SGL level — the engine passes
   `0x6c8aa0` for `flags` (= `settings[0x4]`), our drop-in passes
   `0`.  The semantics of `flags` haven't been RE'd; could matter.

**Probe done 2026-05-25 against DROP-IN** (`tools/analyze/initscreen_
window_probe.py --drop-in`, with the user visually confirming
"borderless fullscreen" on the same run):

| field                         | value                                   |
|-------------------------------|-----------------------------------------|
| `sgl_InitScreen` arg fullscreen | **`0`** ← drop-in passes fullscreen=0    |
| `sgl_InitScreen` arg flags    | `0`                                     |
| `screen.field_50_full`        | **`0`** (matches the arg — gate misses)  |
| `screen.field_58_w` / `_5c_h` | `800` / `600`                           |
| `screen.field_60_bpp`         | `0x323` (garbage — drop-in's `wh[]` is  |
|                               |  2-element, dims[2]/[3] uninit; minor   |
|                               |  unrelated bug, screen still works)     |
| HWND.GWL_STYLE                | `0x94000000`  → is_POPUP=true, no CAPTION |
| HWND.ex_style                 | `0x00000000`                            |
| HWND.rect                     | `(0, 0)–(1920, 1080)`                   |

**Outcome: hypothesis #2 confirmed** — `screen+0x50 == 0`, the
activate-time gate at FUN_05024cb0+~0x102 is SKIPPED, but the window is
already WS_POPUP / desktop-sized by the time `sgl_InitScreen` returns.
The takeover happens **downstream of the activate gate**.  That
matches the long-standing PROGRESS 2026-05-25 observation that
`SetWindowLong/SetWindowPos` post-`sgl_InitScreen` is unilaterally
reverted, i.e. the engine isn't the only thing enforcing the popup
surface — Windows itself is, because the underlying D3D device was
created with `Windowed=FALSE`.

The carry-forward "1920×1080 takeover" note is therefore NOT stale
and the activate-time `if (*(int *)(param_1 + 0x50) != 0)` block is
NOT the writer.  A single-byte patch there would do nothing.

**Where the takeover actually lives** (post-probe ranking):
1. **Most likely**: the wrapper `ddraw_Dll.dll` (Microsoft DDraw → D3D9
   shim shipped next to the SGL DLL) calls `IDirect3D9::CreateDevice`
   with `D3DPRESENT_PARAMETERS::Windowed = FALSE` regardless of what
   the SGL DLL passes through DDraw's `SetCooperativeLevel`.  Windows
   then enforces popup-borderless at the API level — independent of
   the GWL_STYLE on the HWND.
2. Less likely but possible: one of the mode-set helpers that runs
   BEFORE the activate gate inside `FUN_05024cb0` itself sets the
   popup style — `FUN_05025030`, `FUN_050250e0`, `FUN_05025270`, or
   `FUN_05025340`.  Cheaper to hook the wrapper's CreateDevice first
   and see if forcing `Windowed=TRUE` fixes it; if not, fall back to
   instrumenting those four.

**Drop-in fix path** (revised):
- *Short-term workaround*: intercept `IDirect3D9::CreateDevice` (e.g.
  via a thin proxy on `d3d9.dll`'s `Direct3DCreate9`, or vtable-patch
  the IDirect3D9 returned by it) and force
  `D3DPRESENT_PARAMETERS::Windowed = TRUE` plus reset
  `BackBufferWidth/Height = 800/600`.  This is the cleanest one-point
  intercept; the wrapper DLL is small.
- *Long-term*: stop calling SGL `InitScreen` entirely.  Build the D3D9
  device ourselves in `src/sgl_impl/` with `Windowed=TRUE` and feed
  the SGL DLL a pre-built Screen object via the same vtable contract
  it expects.  That's the `src/sgl_impl/` skeleton work in the
  Action items below.
- *NOT the fix*: the carry-forward suggested NOP'ing the activate
  gate.  The probe shows the gate already misses for the drop-in;
  patching it changes nothing.

## `sgl_InitScreen` — what it really does

Signature (recovered):
```c
Screen *sgl_InitScreen(HWND hwnd, int fullscreen, uint32_t flags, int *dims);
```

Body, slightly simplified:

```c
Screen *sgl_InitScreen(hwnd, fullscreen, flags, dims) {
    get_current_screen();                       // = FUN_0500fd10
    if (dims == NULL) {
        // default to 640x480x16x60Hz
        dims = &DAT_05080eec;
        dims[0] = 0x280;  // 640
        dims[1] = 0x1e0;  // 480
        dims[2] = 0x10;   // 16 bpp
        dims[3] = 0x3c;   // 60 Hz
    }
    // gl.cfg overrides via DAT_05080bec/bf0/bf4/bf8
    if (DAT_05080bec) dims[0] = DAT_05080bec;
    if (DAT_05080bf0) dims[1] = DAT_05080bf0;
    if (DAT_05080bf8) dims[2] = DAT_05080bf8;
    if (DAT_05080bf4) dims[3] = DAT_05080bf4;

    Screen *s = SGL_alloc(0x7c);
    if (!s) return NULL;
    init_screen_obj(s);                          // = FUN_05024630
    s->vtable[0xbc](hwnd, flags);                // bind HWND + flags
    s->vtable[0xc4](&stack_local);               // get dimensions back
    flush_or_kick();                             // = FUN_05020ba0
    int ok = s->vtable[0xcc]();                  // activate this screen
    if (!ok) {                                   // — same call as sgl_SwitchActiveScreen
        // restore previous screen + release new one
        return NULL;
    }
    return s;
}
```

The vtable[0xcc] call is the exact same one `sgl_SwitchActiveScreen`
uses.  Activation is where `DAT_05080b3c` gets set and the screen's
back buffer (0x254-byte object) gets allocated (see `FUN_050167c0`
for the body).

## No-ops worth knowing

| export       | size  | body                                                     |
|--------------|-------|----------------------------------------------------------|
| `sgl_Begin3D`  | 1 B   | bare `ret` — does nothing.                              |
| `sgl_Finish3D` | 1 B   | bare `ret` — does nothing.                              |

So the engine's per-frame `Begin3D` / `Finish3D` bracket is purely
cosmetic at the SGL DLL level — neither call has any side effect.
Whatever 3D-mode semantics they once implied was either ripped out or
moved into other state-keeping paths.  **For the drop-in this means
the Begin3D/Finish3D bracket in our placeholder is doing nothing
useful**; we can keep it for retail fidelity but it's not load-bearing.

## sgl_Set2dClippingMode (decoded)

```c
int sgl_Set2dClippingMode(int mode) {
    int prior = DAT_0506e898;
    DAT_0506e898 = mode;
    DAT_0508d084 = (mode != 0);     // "clipping enabled" boolean
    return prior;
}
```

So mode 0 = clipping disabled.  Modes 1/2/3 = clipping enabled with
the mode value as a discriminator elsewhere (likely consumed inside
the rasterizer when computing the active clip rect).  This matches
the per-frame finding from 2026-05-24: without `Set2dClippingMode(1)`
or `(2)`, the rasterizer drops every draw because `DAT_0508d084` is
0 — the same global lots of internal blit paths check before doing
work.

## Action items

1. **Find `DAT_0506e984`'s writer.**  Open `openmare-sgl.gpr` in the
   Ghidra GUI, jump to address `0x0506e984`, examine the "Reference
   to" list.  Almost certainly one of the C++ constructors / activate
   paths writes this, and Ghidra didn't surface it as a global write
   because of how it inlined the C++ this-pointer arithmetic.

2. **Survey the per-export vtable slots.**  For every `sgl_*` that
   forwards through `*DAT_0506e984`, record the vtable index it
   uses.  Then dump the vtable at runtime to see which concrete
   functions sit at each slot.  That gives us the surface interface.

3. **Document the call sequence retail performs from
   `CYourApp::InitInstance` to first paint.**  Each call site →
   which SGL global it touches → which surface it leaves bound.
   That's the spec for our drop-in's `sgl_attach_window` (currently
   incomplete: works enough for the wrapper to engage but not enough
   to actually composite content).

4. **Stand up `src/sgl_impl/` skeleton** (next session at earliest)
   — a clean C reimplementation that can be loaded as
   `openmare_sgl.dll` and pointed at via `gl.cfg`'s `[Renderer]`
   section.  Initial scope: enough of the 198 exports to support the
   drop-in's window-only path.  Later: enough to boot retail too.

## What we know is *not* the problem

- Coordinate space: an `sgl_FillSolidRect(-10000, -10000, 20000, 20000)`
  with `sgl_SetConstantColor(0xFFFF00FF)` still produces an all-zero
  grab.  Not a coord-space mismatch — coordinates are pixel-space.
- `sgl_Begin3D`/`Finish3D` bracket: both are 1-byte `ret` stubs.
  Adding or removing them doesn't change render behavior.
- `sgl_FillSolidRect` reaching the DLL: the per-frame d3d9 pattern
  is identical with fills on or off (still 1×DrawPrimitiveUP +
  1×UpdateSurface + 1×StretchRect + 4×SetTexture per frame).  That
  pattern is the SGL DLL's offscreen→swap-chain composite, not user
  draws.  Whatever our drop-in is asking SGL to do, the answer is
  always "draw nothing" — consistent with `DAT_0506e984` pointing
  at a no-op vtable.
