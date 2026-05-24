# Finding: `ddraw_Dll.dll` (Ascaron SGL renderer) — internals

> First revised: 2026-05-24.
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

| object            | size  | vtable             | allocated by                | role                                 |
|-------------------|-------|--------------------|-----------------------------|--------------------------------------|
| Screen            | 0x7c  | `PTR_FUN_050512b8` | `sgl_InitScreen`            | window + display mode binding        |
| Clipper / RT      | 0x70  | `PTR_FUN_05050f64` | `sgl_GetRectClipper`        | render target with its own back buf  |
| Back buffer       | 0x254 | `PTR_FUN_05050d70` | activate-screen ctor (`FUN_050167c0`) | offscreen surface; stored at Screen+0x6c |
| Primary (`DAT_05080b34`)  | ?     | `PTR_FUN_05050e78` | global init (FUN_0501c450) via `FUN_050162d0` | "primary" surface — index 0, alias for `sgl_SetRenderSource/Dest(0)` |
| Secondary (`DAT_05080b38`)| 0x48  | `PTR_FUN_05050fc8` | global init (FUN_0501c450) via `FUN_0501bf30` | "secondary" surface — alias for indices `-1` and `-4`.  **Default `active_dest` after activate-screen.** |
| Default screen (`DAT_05080b40`) | 0x7c | `PTR_FUN_05050e78` | global init (FUN_0501c450) via `FUN_05016790` | "default" screen sentinel used by `sgl_DestroyActiveScreen` |
| Dispatch state (`DAT_0506e960`)| 0x40 | (none — plain class) | global init via `FUN_0501d720` | holds `active_source` (+0x20) and `active_dest` (+0x24) |

**Crucial implication for the black-screen bug**:
`sgl_InitScreen` → activate path calls `sgl_SetRenderSource(0)` +
`sgl_SetRenderDest(-1)`, so right after init the dispatch state has
`active_source = primary` and `active_dest = secondary`.  Every
subsequent `sgl_FillSolidRect` / `sgl_ClearBuffer` / `sgl_Blt_RC`
dispatches through `secondary`'s vtable, NOT back_buffer's.
Secondary's vtable (`PTR_FUN_05050fc8`) has its own slot-24
FillSolidRect (`FUN_05015330`), slot-25 ClearBuffer, etc. — they
are *different* implementations from back_buffer's
(`FUN_05021f30` / `FUN_05021e60`).

Screen + Clipper sizes match retail's allocation pattern; the back
buffer is the largest single allocation in the SGL surface graph.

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

### What's missing in our drop-in (2026-05-24 hypothesis)

`DAT_0506e984` is **read** in 100+ places (every 2D call) but the
decompile shows **zero assignments** to it.  This means either:
- Ghidra missed a static initializer (DllMain / TLS callback / inline
  asm) — possible; need to inspect via r2 or open the project in the
  Ghidra GUI.
- It's set by C++ constructor code that Ghidra inlined into another
  function but didn't label with the global.  More likely.

**Hypothesis**: there's an init call our drop-in is skipping that
plugs the current Screen's back buffer (or some "default renderer"
object) into `DAT_0506e984`.  Without it, every 2D call dispatches
to a null/uninitialized vtable, which in the worst case crashes and
in the *best* case (vtable points at `ret`-stub padding) silently
no-ops.  The fact that `sgl_GrabScreen` returns 800x600 all-zero
*content* (the BMP header is well-formed, the pixel data is just
zero) is consistent with the "vtable points at no-op stubs" reading.

Next session: open Ghidra GUI on `openmare-sgl.gpr`, jump to
`0x0506e984`, look at xref-from to find the asm that writes it.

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
