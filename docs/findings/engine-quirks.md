# Engine quirks

A running collection of small things the original Patrician 3 engine does
that are weird, charming, or inexplicable. Each entry is short — one
paragraph or two, optional code snippet, source pointer.

> See `docs/AGENT-WORKFLOW.md` for the convention. Add an entry whenever
> something makes you blink at the decompiler output. Bias toward
> recording it before you forget *why* it surprised you.

---

## 1. CPR archive index pages are 4 KB-aligned

Every `Chunk` in a CPR archive has `index_size == 0x1000` (4 KB) even
when only one IndexEntry is present. The slack between the actual entry
data and the page boundary is zero-padding. A second u32 in the chunk
header (`used_bytes`) records the actual number of header + entry bytes
used; the reference cprcli parser ignores this field entirely.

Most likely cause: the engine's archive loader reads index pages in one
I/O — 4 KB matches the standard Windows page size, so the engine probably
either memory-maps each index page or issues a single
`ReadFile(handle, buf, 4096, …)` per chunk. The padding is the cost of
keeping that read path simple.

> 📍 See `docs/findings/cpr-archives.md` §Layout for the full format.
> Parser: `tools/extract/cpr.py`.

---

## 2. Renderer is hidden behind a custom `ddraw_dll.dll`

`Patrician3.exe` never imports `ddraw.dll` and never calls
`DirectDrawCreate`. Instead it `LoadLibraryA("ddraw_dll.dll")` (which
on disk is `ddraw_Dll.dll`, Ascaron's own renderer) and resolves 180
`sgl_*` functions through a single generic table-resolver
(`FUN_004bad00` @ `0x004bad00`). Every renderer call from the main
binary is a 6-byte `jmp [_DAT_<slot>]` thunk; the actual DDraw7 +
Direct3D7 calls live entirely inside `ddraw_Dll.dll`.

Practical consequence: hooking `IDirectDraw7::Flip` from
`Patrician3.exe` would catch zero events. The "present" call we want
is `sgl_SwapBuffer(2)`, dispatched through thunk `FUN_004bb460` from
`FUN_004b8ff0` (end-of-frame).

The architecture also gives us a free golden-frame oracle: the
engine ships a built-in `sgl_GrabScreen` BMP-dumper that fires when
both `DAT_006dcbd1` and `DAT_006dcc13` are non-zero entering
`FUN_004b8ff0`. Set both to `0xff` from Frida per frame and the
engine itself populates `<game-dir>/grabs/`.

> 📍 See `docs/findings/sgl-renderer.md` for the function table
> layout, key slots, and per-frame render path.

---

## 3. Frame counter ticks twice per main loop iteration

`DAT_006dccec` (the global tick counter at `0x006dccec`) is bumped
both in `FUN_004bd180` (frame_limiter, mid-frame, before render) and
in `FUN_004b8ff0` (end-of-frame, after `sgl_SwapBuffer`). So an
observer reading this global gets two pulses per visible frame.

It's unclear whether this is intentional (some subsystem might use
`counter % 2` as a buffer index?) or a duplicate-increment bug. Likely
the latter, given that no subsystem we've seen reads the value mod 2.
Either way, the drop-in needs to preserve the dual-bump behavior
because saved games / multiplayer sync may have learned the cadence.

For our harness: hook `FUN_004b8ff0` onLeave (not the frame_limiter)
for true post-present frame-boundary semantics. The agent's existing
`installFrameCounterHook` reads from the limiter, which means it
observes the mid-frame phase — corrected in the next session.

> 📍 See `docs/findings/winmain-and-bootstrap.md` §"Open questions"
> and `docs/findings/sgl-renderer.md` §"Notes".
