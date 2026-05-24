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

---

## 4. `ddraw.dll` in the game install is a D3D9 wrapper, not real DDraw

`vendor/original/ddraw.dll` (~1.5 MB) is NOT Microsoft's DirectDraw. It's a
DirectDraw → Direct3D 9 wrapper that ships with the GOG release and shadows
the system `ddraw.dll` (which would be loaded from `C:\Windows\System32\`
if the wrapper weren't sitting next to the EXE in the DLL search path).
The wrapper has its own config file `dxcfg.ini` (keys: `display`,
`presentation`, `aspect`, `scaling`, `vsync`, `gamma`, `anisotropic`,
`antialiasing`) and imports `d3d9.dll!Direct3DCreate9` for rendering plus
`user32!EnumDisplaySettingsA` to query the desktop mode (read-only — it
does **not** import `ChangeDisplaySettings*`).

Practical consequences:

- **Exclusive fullscreen goes through `IDirect3D9::CreateDevice`** with
  `D3DPRESENT_PARAMETERS.Windowed = FALSE`, not through GDI mode change
  or real DDraw. To force windowed mode from the harness, hook
  `Direct3DCreate9` onLeave → walk the returned IDirect3D9 vtable to
  slot `0x40` (CreateDevice) → intercept and overwrite `d3dpp.Windowed`
  (offset `0x20`) to TRUE plus `FullScreen_RefreshRateInHz` (offset
  `0x30`) to 0. Lives in `installForceWindowedHooks()` in
  `tools/frida/openmare-agent.js`.
- **The wrapper is a separate RE target** — to understand how the engine's
  SGL renderer (`ddraw_Dll.dll`, see quirk #2) actually drives D3D9, we'd
  need a Ghidra import of this wrapper too. It contains libpng/zlib/JPEG
  + D3DX shader bytecode + IDirect3D9 surface management.
- **The engine's `gl.cfg` `FullScreen` setting is largely irrelevant**
  for the actual display mode — the wrapper makes the final call based
  on the engine's D3D9 PresentParameters, which it builds from `dxcfg.ini`
  and the engine's window size. The harness `--force-windowed` flag
  intercepts at the right layer.

> 📍 Implementation: `installForceWindowedHooks` in
> `tools/frida/openmare-agent.js`. Verified live 2026-05-24 — engine
> boots as a borderless window with no desktop takeover; openrecet's
> DX8 harness on the same GPU keeps its device.

---

## 5. The wrapper exposes 8 COM interfaces on a single fake-DDraw object

`DirectDrawCreate` returns a single allocation whose first 32 bytes
are eight contiguous vtable pointers, one per supported COM interface
the engine might `QueryInterface` for:

| offset | vtable VA   | interface     | slots |
|--------|-------------|---------------|-------|
| +0x00  | 0x1813d760  | IDirectDraw   |  23   |
| +0x04  | 0x1813d6ec  | IDirectDraw2  |  24   |
| +0x08  | 0x1813d664  | IDirectDraw4  |  28   |
| +0x0c  | 0x1813d5d4  | IDirectDraw7  |  30   |
| +0x10  | 0x1813d5a8  | IDirect3D     |  10   |
| +0x14  | 0x1813d57c  | IDirect3D2    |  11   |
| +0x18  | 0x1813d540  | IDirect3D3    |  13   |
| +0x1c  | 0x1813d518  | IDirect3D7    |   8   |

QueryInterface returns `obj + offset_for_iid`, so the `this` pointer
of a vtable call is unambiguous — you can identify which interface a
hook fired on purely from the address its vtable lives at, without
chasing QI's IID dispatch.

Two amusing details: (1) the constructor at `0x1801a560` first writes
8 "dummy" vtable pointers (all entries pointing at a trivial
`ret 0xc` stub `0x180f9a53`) to `[esi+0x00..0x1c]`, then immediately
overwrites them with the real ones — looks like a leftover from a
build-time vtable-emission step. (2) each vtable has its valid slots
followed by NULL padding and then a run of those same dummy
`0x180f9a53` stubs, presumably so adjacent vtables don't ever land on
a TRULY uninitialised slot if someone QIs for an unsupported version.

> 📍 Confirmed live: `tools/analyze/ddraw_vtable_trace.py` hooks all
> 143 valid slots and prints which interface each fire belongs to.

---

## 6. The wrapper's D3D9 init is gated on `SetCooperativeLevel(FULLSCREEN|EXCLUSIVE)`

The wrapper's `IDirect3D9::CreateDevice` is only reached when the
engine first calls `IDirectDraw::SetCooperativeLevel` with `dwFlags =
DDSCL_FULLSCREEN | DDSCL_EXCLUSIVE` (`0x11`). If the engine asks for
`DDSCL_NORMAL` (`0x8`, windowed-mode cooperative-level), the wrapper
silently takes a completely different code path — never enters
`Direct3DCreate9`, never creates a D3D9 device, presents through some
unobserved alternate route (GDI BitBlt? memory-only?). The engine's
SGL DLL still makes a similar shape of DDraw calls (CreateSurface +
SetDisplayMode), but the wrapper's state machine doesn't escalate
toward D3D9.

Practical consequences:

- **Any test that wants the wrapper's real D3D9 render path needs the
  SGL DLL to request FULLSCREEN|EXCLUSIVE.** Our drop-in flag for
  that is `--fullscreen`; without it, harness runs silently fall back
  to a non-D3D9 wrapper code path that produces different surfaces
  and different timing.
- **The `--force-windowed` harness flag is layered on top.** It
  doesn't change SGL's request (still FULLSCREEN|EXCLUSIVE);
  instead it intercepts the wrapper's eventual D3D9 `CreateDevice`
  call and flips `D3DPRESENT_PARAMETERS.Windowed` to TRUE after the
  state machine has already committed to the D3D9 path. So
  fullscreen-cooperative + force-windowed-present is a coherent
  combination.

This took six sessions to find because it's invisible until you look
at the actual `dwFlags` argument, not just the method name; older
traces only counted invocations.

> 📍 Confirmed 2026-05-24 via `tools/analyze/ddraw_vtable_trace.py`
> on three runs (retail, dropin-windowed, dropin-fullscreen); see
> `docs/PROGRESS.md` entry "Wrapper gate found" for the full
> side-by-side table.

---

## 7. Internal asset names are German, even in the `_eng` localization

Ascaron is a German developer (Gütersloh) and **the asset filenames
inside `p2arch0_eng.cpr` are overwhelmingly German**, despite the
`_eng` suffix indicating this is the English localization.  Player-
facing strings ("Form private convoy", "Hanseatic League Fleet",
"Chooses an action") are translated into English in the EXE's
string table — but the internal asset references the engine looks
up by name were never renamed, presumably because they're invisible
to the player.

Counts on `p2arch0_eng.cpr` (6 485 entries, naive keyword grep):

- ~1 151 filenames carry obvious German tokens
  (`Abstimmung`, `Abreissen`, `Gebaeude_innen`, `Pergament`,
  `Kapelle`, `Mauer_Ende`, `Kneipe`, `Seeschlacht`, …)
- ~134 carry English tokens — and most of those are German
  false-positives where the regex caught a substring inside a
  longer German word (`menu_seeschlacht.tga` matched on `menu`
  but the meaningful part is `seeschlacht` = sea battle).
- The remaining ~5 200 are proper-noun assets (town names, ship
  names, font designer names like `elgreco`, `tiepolo`) and
  numbered atlases that aren't reliably classifiable from the
  name alone.

A small glossary for porting work:

| German              | English                                |
|---------------------|----------------------------------------|
| `Abreissen`         | demolition                             |
| `Abstimmung`        | (council) vote                         |
| `AnimationsRahmen`  | animation frame                        |
| `Banner_klein`      | small banner                           |
| `Briefe` / `brief_` | letters / letter (in-game story mail)  |
| `Brief_schnalle`    | letter clasp (the wax seal on letters) |
| `Gebaeude_innen`    | buildings_interior                     |
| `Kapelle`           | chapel                                 |
| `Kneipe`            | tavern                                 |
| `Kontor`            | trading post / counting house          |
| `Mauer_Ende`        | wall_end (city wall tile suffix)       |
| `Pergament`         | parchment (UI background motif)        |
| `Rahmen`            | frame                                  |
| `Seeschlacht`       | sea battle                             |
| `Stadtkarte`        | city map                               |
| `Wappen`            | coat of arms                           |

Translation also appears in compound paths:
`module_stadtkarte\Kapelle_England.aim` reads as
"module_citymap\Chapel_of_England.aim" — and note the German
genitive order (the country comes *after* the noun) leaks into
the asset hierarchy.

Implication for our port: when grepping the engine or
documentation for an asset, **try the German term first**.  Most
"why doesn't this UI panel resolve?" debugging goes faster when
you remember `vote screen` → `Abstimmung*.bmp`.  Conversely, when
writing port code, keep the German names verbatim — the engine's
`sgl_LoadTexture(name, ...)` lookup is exact-string and any
"english-ification" of the path will silently miss.

> 📍 First documented 2026-05-25 while picking the canary sprite
> for the first archive-sourced draw (chose
> `AutomatischerHandelBackground.bmp`, then noticed virtually
> every adjacent entry was German).  See
> `docs/findings/cpr-archives.md` for the full extension /
> path-prefix breakdown.
