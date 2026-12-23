# Engine quirks

A running collection of small things the original Patrician 3 engine does
that are weird, charming, or inexplicable. Each entry is short — one
paragraph or two, optional code snippet, source pointer.

> See `docs/AGENT-WORKFLOW.md` "Findings and quirks" for the convention. Add an entry whenever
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
(`sgl_load@0x4bad00`. Every renderer call from the main
binary is a 6-byte `jmp [_DAT_<slot>]` thunk; the actual DDraw7 +
Direct3D7 calls live entirely inside `ddraw_Dll.dll`.

Practical consequence: hooking `IDirectDraw7::Flip` from
`Patrician3.exe` would catch zero events. The "present" call we want
is `sgl_SwapBuffer(2)`, dispatched through thunk `sgl_swap_buffer@0x4bb460` from
`end_of_frame@0x4b8ff0` (end-of-frame).

The architecture also gives us a free golden-frame oracle: the
engine ships a built-in `sgl_GrabScreen` BMP-dumper that fires when
both `g_keys_a@0x6dcbd1` and `g_keys_b@0x6dcc13` are non-zero entering
`end_of_frame@0x4b8ff0`. Set both to `0xff` from Frida per frame and the
engine itself populates `<game-dir>/grabs/`.

> 📍 See `docs/findings/sgl-renderer.md` for the function table
> layout, key slots, and per-frame render path.

---

## 3. Frame counter ticks twice per main loop iteration

`g_frame_count@0x6dccec` (the global tick counter at `0x006dccec`) is bumped
both in `frame_limiter@0x4bd180` (frame_limiter, mid-frame, before render) and
in `end_of_frame@0x4b8ff0` (end-of-frame, after `sgl_SwapBuffer`). So an
observer reading this global gets two pulses per visible frame.

It's unclear whether this is intentional (some subsystem might use
`counter % 2` as a buffer index?) or a duplicate-increment bug. Likely
the latter, given that no subsystem we've seen reads the value mod 2.
Either way, the drop-in needs to preserve the dual-bump behavior
because saved games / multiplayer sync may have learned the cadence.

For our harness: hook `end_of_frame@0x4b8ff0` onLeave (not the frame_limiter)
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

---

# Survey batch — 2026-05-29 subsystem audit (#8–#21)

> The entries below were surfaced by the `openmare-subsystem-survey`
> workflow (read-only Explore agents reading the Ghidra decompile across
> the whole binary; see PROGRESS 2026-05-29). They are **decompile-grade**
> — offsets, strides, and magic constants are read from the export, not all
> Frida-confirmed. Treat them as strong leads worth verifying at the byte
> level (r2 / Frida) before a port depends on the exact number. They're
> recorded now so the next session doesn't re-read the same functions.

## 8. Scene index `0x28` is a magic "no scene" sentinel

`CMainFrame+0x214` holds the active scene index (0 = title, 1 = main menu).
The value `0x28` (40) is not a real scene — it's a "no scene / reset" state
written by `ui_menu_fill_sessions@0x439680` and `ui_menu_enter_page@0x4392e0`, and the scene-index getter
`ui_screen_list_get_cursor@0x4b9540` returns 0 when the index is `< 0` or `0x28`. There is no
`scene_table[0x28]`; dereferencing it would read garbage. **Any port must
guard scene lookups against this sentinel**, not just bounds-check.

> 📍 Survey 2026-05-29 (title→menu milestone). `ui_menu_tick_items@0x43d030`,
> `ui_screen_list_get_cursor@0x4b9540`, sentinel writes at `ui_menu_fill_sessions@0x439680:69` / `ui_menu_enter_page@0x4392e0:33`.

## 9. Scenes are MSVC array-ctor'd embedded objects at fixed strides

The two title/menu scenes (`scene[0]` @ `CMainFrame+0x20`, `scene[1]` @
`+0xf8`) are a 2-element `C2DAnimation` array built in `CScreenList::ctor`
(`ui_screen_list_ctor@0x4b8740`) via the MSVC exception-safe array constructor
`0x639e9c(begin=this+0x08, stride=0xd8, count=2, ctor=anim2d_ctor@0x4acdd0,
dtor=anim2d_dtor@0x4ace40)`. **`C2DAnimation` is therefore exactly `0xd8` (216)
bytes** — change the layout and `+0xf8` no longer lands on `scene[1]`.
`CGameScreen` (0x422fc0) similarly embeds **12** `C2DAnimation`-ish objects
at stride `0xa0`. The title BG is a *third*, external instance at
`0x006cc5d0` dispatched from the `+0x8` view list, not from either embedded
scene — it must be managed separately or the background is lost/doubled.

> 📍 Survey 2026-05-29 (title→menu milestone). `ui_screen_list_ctor@0x4b8740`,
> `0x639e9c`, `0x422fc0`. Builds on `winmain-and-bootstrap.md`.

## 10. Menu buttons have a load-bearing debounce timer; the state array is exactly 8 slots

`ui_viper_button_poll@0x4c78b0` (the per-button click query) reads *and writes* button state
in place (`*ECX[0x2f]`) and gates repeat-fires on an internal debounce timer
at `*ECX[0x36]`. Without it a held click fires ~50×/s (every frame at 50
FPS). The per-button state array at `CMainFrame+0x204` has **exactly 8
slots**; `ui_menu_tick_items@0x43d030` hardcodes `< 8` at ~20 sites. Flag bits: `0x80` =
focused, `0x02` = hover, `0x01` = enabled. A port must replicate the timer
and not resize the array without touching every loop bound.

> 📍 Survey 2026-05-29 (title→menu milestone). `ui_viper_button_poll@0x4c78b0:17-26`,
> `ui_menu_tick_items@0x43d030`.

## 11. Struct-stride cheat sheet (the engine indexes flat arrays by hardcoded byte stride)

The simulation has no generic container — it indexes parallel flat arrays by
a baked-in record size. The ones the survey kept seeing:

| array | base global | stride |
|-------|-------------|-------:|
| towns / cities | `0x6de508` = `GAME_WORLD+0x68` | `0x9f8` (2552) |
| ships (✅ re-derived, quirk #72; was "town detail buffer") | `0x6dd7a4` = `SHIPS+0x4` | `0x180` (384) |
| convoys (added quirk #72) | `0x6dd7a8` = `SHIPS+0x8` | `0x3c` (60) |
| merchants | via `merchant_at@0x5303c0`/`0x530400`⚠ (see correction) | `0x650` (1616) |
| ship entity array (⚠ see correction) | `g_town_sides@0x6df270` | `0x1024` (4132) |
| battlefield entities | — | `0x180` (384) |

Town index is a `ushort` masked `& 0xffff` then `* 0x9f8`. **These strides
are load-bearing**: get one wrong and the whole array desyncs silently.
Catalogue them as you confirm each, and keep them in one place in `src/`.

> ✏️ **Correction (quirk #71, M3 tick campaign):** this row originally
> read `merchant / ship records | (via 0x530400) | 0x650`, conflating two
> different accessors. Byte-level RE (quirks #63/#64, and independently
> again in `findings/game-world-tick.md` §"`town_daily_update@0x51ba10`") repeatedly
> confirms `office_at@0x530400` is the **offices** accessor (this=`GAME_WORLD`,
> bounds-checked against `offices_count`, array at `GAME_WORLD+0x74`,
> stride `0x44c` — not `0x650`). The real `0x650`-stride merchants array
> (`GAME_WORLD+0x78`) is reached through `merchant_at@0x5303c0` instead (quirk
> #61). Table corrected; the `0x44c` offices stride wasn't in this table
> at all — add it if this sheet gets used again. **Also now suspect, not
> yet re-derived:** `0x6dd7a4` — quirk #71's own `merchant_daily@0x4f7bb0`
> section finds it walked as a per-*merchant* linked list with a
> ship-lifecycle-shaped state field, which reads more like a ship array
> than "town detail buffer." And `g_town_sides@0x6df270` — quirk #66 already
> found it `town_count`-indexed with a per-town backreference in its sub-
> object, not obviously ships either. Neither relabeled here (would need
> its own independent derivation, not just a note); flagged for whoever
> next has a reason to touch either.

> ✏️ **Correction (quirk #72, the very next session):** `0x6dd7a4`
> re-derived and relabeled above — it IS the ships array. It's the `+0x4`
> field of a `SHIPS` singleton at `0x6dd7a0` (`p3-lib`'s
> `SHIPS_ADDRESS`), stride `0x180` = `SHIP_SIZE`, with the convoys array
> at `SHIPS+0x8` (`0x6dd7a8`, stride `0x3c` = `CONVOY_SIZE`) and the
> ships/convoys counts packed at `SHIPS+0xf4`/`+0xf6` (`0x6dd894`).
> Five field offsets matched `p3-lib` byte-exact, including quirk #71's
> "ship-lifecycle-shaped state field at `+0x134`" — literally `p3-lib`'s
> `ship.get_status()`. `g_town_sides@0x6df270` remains suspect, still not
> re-derived.

> 📍 Survey 2026-05-29 (bands 0x410000, 0x4a0000, 0x510000, 0x5c0000).

## 12. Custom list-control messages live outside the `WM_*` range

UI list controls are driven by `SendMessageA` with message codes `0x180`,
`0x184`, `0x186`, `0x19a` — below `WM_USER` (`0x400`) and not standard
`WM_*` values. They're a bespoke control protocol, not Win32 listbox
messages, so a port can't lean on common-control semantics; it must
reproduce the engine's own handler dispatch. "No selection" is the marker
`0xffffff`, not `-1`.

> 📍 Survey 2026-05-29 (band 0x410000-0x420000). `0x41fc40`, `0x4198f0`,
> `0x420490`.

## 13. The localization INI parser is hand-rolled, with one shared 4 KB scratch buffer

`ini_lookup@0x4be1e0` reimplements INI parsing by hand (byte-compares against
`'['`=0x5b, `'='`=0x3d, CR=0x0d, …) over a memory-mapped CPR file rather
than calling `GetPrivateProfileStringA` — presumably so archive-stored INIs
don't touch the registry. Text lists (city/ship names) treat 0x00–0x40 as
whitespace/control and 0x41–0xff as text, preserving Latin-1 umlauts with no
conversion. **All** string retrievals land in one fixed `0x1000`-byte
scratch buffer `g_ini_text_buf@0x6dbb58` — no pooling, and strings > 4 KB silently
truncate. A dual-path flag (`*ECX[0x30]`) switches between "system INI
first" and "archive first"; mis-init silently flips locale source.

> 📍 Survey 2026-05-29 (strings/localization milestone). `ini_lookup@0x4be1e0`,
> `ini_read_string@0x4be060`, `g_ini_text_buf@0x6dbb58`.

## 14. Miles audio negotiates the sample rate by a halving fallback ladder

`sound_mgr_open_device@0x441e10` opens the wave device starting at the configured rate
(`0x697be4`, usually 44100/16-bit). On failure it **halves the rate and
retries** down to an `11025 Hz` (`0x2b10`) floor; if still failing it drops
to **8-bit @ 44100**; the final hard default is 44100/16/stereo. There is no
error path if everything fails — audio just stays uninitialized. The boundary
constants (`0x2b11`=11025, `0x5622`=22050, `0xac45`=44100) also appear as a
validator in `sgl_load_settings@0x4bc010`: rates must be multiples of 11025. Preserve the
exact ladder or stored audio config diverges.

> 📍 Survey 2026-05-29 (audio milestone). `sound_mgr_open_device@0x441e10:34-100`.

## 15. The audio manager's stream array, position math, and volume scaling are all quietly bespoke

Three things in the Miles wrapper a naive port gets wrong:

- **Stream slots are positional**: `[0,1]` unused, `[2]` foreground music,
  `[3]` archive (the prior foreground, swapped out with a frame timestamp at
  `+0x75`), `[4]` SFX-next, `[5]` ambient. Opening new foreground music
  swaps `[2]→[3]`; resume restores `[3]→[2]` only if flags match. Save/load
  mid-swap leaves `[3]` populated and resume timing off.
- **Stream position is reported as a *delta*** (current − loop-start), not
  absolute (`sound_mgr_get_music_left@0x442c20:16-17`). Return absolute and the music progress
  bar jumps.
- **Master volume is percent [0,100]** but per-stream is clamped to Miles'
  native `[0,127]` via `(percent * stream_vol) / 100` with integer
  truncation (round-down), then `MIN(0x7f, MAX(0, …))`.

Title music is loaded dynamically from `scripts/sound.ini` (`Titel_N` keys
under `Gebaeude`); the count array is over-allocated by one (`count*4 + 4`).

> 📍 Survey 2026-05-29 (audio milestone). `sound_mgr_play_music@0x4426c0`, `sound_mgr_get_music_left@0x442c20`,
> `sound_mgr_load_titles@0x441cd0`. Audio manager singleton `g_sound_mgr@0x6cbdb8`.

## 16. The game-world clock is byte-packed at `0x006de4a0`

The `GAME_WORLD` time state (community VA `0x006DE4A0`) is a 4-byte packed
field: byte0 = month, byte1 = town index, byte2 = season/state, extracted by
shift+mask, not by struct fields. `0x6de4a4` is a separate per-tick
time counter compared against `0x3b`/`0x14c`/`0x12f`/`0x5a` for
seasonal/hourly dispatch. The per-tick dispatcher itself wasn't located in
the static decompile (the object's vtable is set up in code the export
doesn't surface) — the tick appears to fire through `vtable[0x14]` reached
via a scene-transition chain (`ui_viper_edit_set_text@0x4caad0 → ui_viper_text_set_text@0x4d2ed0`), **not** from
the title main loop. Decode the packing exactly or the tick dispatch
misfires.

> 📍 Survey 2026-05-29 (save-load + sim-tick milestones). `g_game_world@0x6de4a0`,
> `stats_daily@0x54de90`, `ui_viper_text_set_text@0x4d2ed0`. **Open**: locate the tick entry (likely
> needs Frida — the GAME_WORLD ctor isn't in the export).

> **RESOLVED + CORRECTED (pm75, 2026-07-01):** the tick entry is located —
> see quirk #57 and `findings/game-world-tick.md`. Two corrections to the
> paragraph above: (1) there is **no vtable/scene-transition chain** —
> `GAME_WORLD` (`0x006DE4A0`) is ticked by a plain non-virtual `__thiscall`
> (`game_world_advance@0x530e80`) reached through a generic per-"Operation" dispatcher, not
> `vtable[0x14]`/`ui_viper_edit_set_text@0x4caad0`/`ui_viper_text_set_text@0x4d2ed0` (those two are unrelated
> generic container helpers with ~100+ unrelated callers each — a dead
> lead). (2) the byte-packing claim above conflicts with the community
> `p3-lib` reference (`get_month()` reads `GAME_WORLD+0x01`, not `+0x00`) —
> unreconciled, flagged in the new doc, not fixed here to preserve the
> session trail. `stats_daily@0x54de90` **is** genuinely called from the real tick
> loop (once/day branch) — that part of the 2026-05-29 survey held up.

## 17. Binary asset reads fail silently — no error propagation

The low-level archive binary-read gates (`arc_file_open@0x402760` / `arc_file_length@0x402860`)
return success/skip with **no error propagation**. Navmap population and the
scrollmap init (`nav_load@0x444d30`) therefore either succeed or *silently skip*
— a missing/corrupt binary section yields a half-built world rather than a
diagnostic. A faithful port should reproduce the silent-skip (so the same
saves load) but a debug build should log it, because this hides real
problems.

> 📍 Survey 2026-05-29 (save-load milestone). `arc_file_open@0x402760`, `nav_load@0x444d30`.

## 18. Trade contracts run on a 24 KB bytecode interpreter

`mission_script_run@0x4ecf64` is a **24 270-byte** function that interprets bytecode pulled
from contract templates — i.e. contract/quest logic is *data-driven* via a
bespoke bytecode state machine, not hardcoded C. (The community has
documented "scheduled-task bytecode" in the p3modding wiki; this is very
likely the same VM.) Porting contract behavior faithfully means porting the
interpreter + the opcode table, not transcribing per-contract logic.
Character classes are likewise dispatched by `switch(param[2])` with
*non-uniform* struct sizes per class (`0x16d00 … 0x2ac600`).

> 📍 Survey 2026-05-29 (band 0x4e0000-0x510000). `mission_script_run@0x4ecf64`,
> `sched_run_game_goal@0x4e4a44`. Cross-ref p3modding scheduled-task bytecode.

## 19. Asset path separators are inverted (`/` → `\`) as a pre-lookup canonicalization

`0x64ce30` rewrites `'/'` (0x2f) → `'\'` (0x5c) in place on the search
string *before* the archive lookup in `file_find_first@0x4aecd0` — it's a one-shot
canonicalization, not a per-miss fallback. CPR entries are stored with
backslashes; engine call sites often pass forward slashes. Combined with the
case-insensitive match already noted, archive lookup is "normalize then exact
match". (Our `src/arc.c` should do the same normalization.)

> 📍 Survey 2026-05-29 (CPR-internals milestone). `0x64ce30`,
> `file_find_first@0x4aecd0`. Extends `cpr-archives.md`.

## 20. Geometry is isometric fixed-point: 8-direction single-byte headings + a `0x22/0x16` aspect ratio

The hex/iso pathfinding and collision code never uses floats for headings:
the 8 compass directions are single-byte constants `0x00/0x20/0x40/0x60/
0x80/0xa0/0xc0/0xe0` (with inverted `value − 0x100` variants), dispatched
through a hardcoded table at `town_view_step_cell@0x58b740` with 100+ call sites. Screen
projection multiplies the y-axis by the ratio `0x22/0x16` (= 34/22 ≈ 1.375)
to compensate for the isometric tile aspect, and clips via integer division
by `(map_dim + 1)` — classic 16.16-style fixed point. Sprite objects are
built by a factory (`creature_create@0x557d10`) with **28 hardcoded type→ctor mappings**
(sizes `0x24`–`0x9c`), no indirection — all 28 must be transcribed by hand.

> 📍 Survey 2026-05-29 (band 0x560000-0x5c0000). `town_view_step_cell@0x58b740`,
> `town_view_world_to_cell@0x58d030`, `creature_create@0x557d10`, `0x5663d0`.

## 21. Scattered hand-rolled numerics: a magic `2_000_000` frame budget, `%200`-is-one-second, `rand()%3` shake, and `|0x1f` string buckets

A grab-bag of small bespoke-math tells, all worth matching for fidelity:

- **Map renderer frame budget** (`0x595ca0`): `interval = 2000000 /
  (town_delta) + accumulator` — a mysterious `2 000 000` µs constant gating
  redraw cadence. No obvious derivation; copy it verbatim.
- **`% 200` = one game-second** (`0x492150`): 200 ticks at 50 FPS = 1 s; stat
  aggregation uses `(tick % 0x14 - 10) * v * 0x10000 / 100 >> 0x10` —
  hand-rolled fixed-point percentage to avoid the FP runtime.
- **Camera shake** (`0x48db50`): `rand() % 3 - 1` with a manual out-of-range
  negate against state bytes `0x6b9e78/79` — bespoke clamp, not a library.
- **NPC behavior RNG** (`0x458050`): a 10-slot float weight table accumulated
  and divided by `32768.0` — tuned probabilities, reproduce exactly for
  deterministic AI.
- **String-pool allocator** (`0x464530`): rounds size up via `size | 0x1f`
  (32-byte buckets) — a pre-STL small-string bump allocator.
- **UI text directives**: the formatter (`0x462520`) interprets `\l` `\r`
  `\n` inline layout escapes in dialog strings — resource text is
  human-authored with directives, not pre-rendered.

> 📍 Survey 2026-05-29 (bands 0x460000, 0x480000, 0x560000). VAs inline above.

## 22. The texture blend-mode byte (`+0x37`) is indexed by surface bpp, and 16-bpp can't composite RGBA

The per-texture blend-mode byte at `+0x37` (read every blit by
`0x5014740` into `0x508d085`, see `sgl-renderer.md`) is **not** a
stable enum — it selects a blend routine in a table that is keyed on the
**secondary surface's pixel format**. The "source-alpha" index is
therefore bpp-dependent:

- At a **32-bpp** secondary surface (gl.cfg `col_depth=32`, which is also
  what retail runs), **index 3** is true source-alpha (correct colour +
  alpha); index 5 is the colour-modulated variant; 0/1/2/4 are opaque.
- At **16 bpp**, *no* index composites a 32-bit RGBA texture correctly —
  index 3 keeps the alpha mask but blows all colour out to a white
  silhouette; everything else is an opaque box.

Two traps for the drop-in, both bit us:

1. **You must pass a real bpp to `sgl_InitScreen`.** Pass `col_depth`
   from gl.cfg (32). Hardcoding 16 — or leaving the dims[] array short so
   `screen+0x60` reads uninitialised stack — silently breaks every
   alpha-blended sprite (the title cursor renders as an opaque black box).
2. **The "correct" `+0x37` value is not portable across bpp.** An earlier
   reading of "index 2 = source-alpha" was taken at the uninitialised-bpp
   state and does not reproduce at 32 bpp. Always re-confirm the index
   against the actual initialised surface format.

> 📍 RE'd 2026-05-29 fixing the title-cursor alpha bug. Reproduced by
> sweeping `+0x37` 0..5 at forced bpp 16 vs 32 and grabbing each. Fix:
> `src/main.c` passes `bpp=col_depth` and pokes `+0x37=3`. Full table in
> `sgl-renderer.md` §"Texture blend-mode byte at +0x37".

> ⚠️ **CORRECTION 2026-05-29 (pm) — trap 1's "pass bpp=32" is necessary
> but NOT sufficient in windowed mode.** The live drop-in *does* pass
> `dims[2]=32` to `sgl_InitScreen` (gl.cfg has no `col_depth` key at all —
> just `TextureCacheSize` — so the port defaults to 32, glcfg.c:79), and
> `screen+0x60` reads 32. **Yet the SGL secondary surface that
> `sgl_GrabScreen(2,…)` captures is 16-bpp R5G6B5.** Proven by banding
> analysis of a fresh grab: in a smooth BG region R has its low 3 bits
> always 0 (5-bit), G its low 2 bits (6-bit), B its low 3 bits (5-bit) —
> the R5G6B5 signature. Consequence: the feather cursor renders as the
> "16-bpp" row above — an **opaque white silhouette**, the soft alpha +
> baked drop-shadow gone (rigorously confirmed by compositing the real
> `feder0003.tga` source-alpha "over" the same BG region and diffing: the
> port is opaque where the reference is translucent; user-confirmed
> "blown out", stable across frames 12/30/50 — not transient).
>
> The D3D9 *backbuffer* is fine — 32-bpp (`BackBufferFormat=21`
> = D3DFMT_A8R8G8B8, logged via the winhook). Forcing it to fmt 22
> (X8R8G8B8) leaves the secondary 16-bpp: **the SGL secondary's format is
> set independently of the D3D9 backbuffer**, deeper in the wrapper's
> DirectDraw surface-creation path.
>
> Timeline points at the **windowed override** (commit `2b1255f`,
> in-process `Windowed=1` force): a genuine 32-bpp SGL grab exists from
> 2026-05-25 (`grabs/Grab_0006.tga`, 1 920 018 B = 800×600×4) — i.e. the
> secondary *was* 32-bpp before the override landed. Hypothesis (untested,
> needs a `--fullscreen` grab to confirm): forcing D3D9 windowed mode makes
> the GOG wrapper emulate its DirectDraw offscreen secondary at 16-bpp,
> whereas the wrapper's native fullscreen path does `SetDisplayMode(…,32)`.
> If so the cursor is **blocked on the same windowed-mode problem as the
> STATUS top blocker**, NOT on any render-code or object-model gap. Fix
> options: (a) fullscreen for cursor-accurate captures; (b) coerce a
> 32-bpp windowed secondary in the wrapper's surface-creation; (c) the
> `src/sgl_impl/` own-D3D9-device path. See PROGRESS 2026-05-29 (pm #2).

> ⚠️ **FOLLOW-UP 2026-05-29 (pm #2) — the "secondary is 16-bpp" attribution is
> now in doubt.** The SGL `Resize` (`0x5013800`) only sets `bpp_byte = 4`
> (32-bpp) or `1` (8-bpp palettized) — **no 16-bpp path** — and activate
> Resizes the secondary with flags=0 → **the secondary CPU buffer is 32-bpp**.
> So the grab's R5G6B5 banding + the *opaque* cursor are NOT a 16-bpp
> secondary; they originate elsewhere (the wrapper's borrowed primary/present
> surface, or `sgl_GrabScreen(2,…)` reads a different surface). The whole "bpp
> selects the blend routine" reading of this quirk needs a **Frida runtime
> re-check** at the cursor blit: dest `+0x24`, tex `+0x37`, `0x508d085`,
> and the grab target. Treat the 32-bpp-vs-16-bpp table above as provisional
> until then. See `plans/sgl-impl-own-device.md` §P0.

> ✅ **RESOLVED 2026-06-02 — the 16-bpp story was wrong; the real wall is that
> the EXE blit has no RGBA source-alpha *lerp* at all.** A live runtime probe
> of the cursor blit (`tools/analyze/cursor_blit_probe.py`, hooks
> `0x5014740` in the drop-in and reads the source global `0x506e980` +
> the dest `this`) settles every open field:
> - **Source** = the 40×40 feather texture: `+0x20/0x22` = 40×40, pitch
>   `+0x28` = `0xa0` (= 40×4 → 32-bit RGBA), blend byte `+0x37` = 3.
> - **Dest secondary** is **32-bpp, confirmed**: `+0x20/0x22` = 800×600, pitch
>   `+0x28` = **3200** (= 800×4), format byte `+0x34` = `0x40` (`&0x20`=0, not
>   palettized). So P1 was right — the secondary is *not* 16-bpp. (The grab's
>   R5G6B5 banding is a present/grab artefact, irrelevant to the blit.)
> - **Retail never calls `0x5014740`** — a 45 s windowed probe of retail at
>   the menu logged **zero** calls to the worker (loose mode, all blits). Retail
>   draws the feather through the SGL DLL's internal C2DAnimation path, which is
>   the lerp path the EXE can't reach.
>
> The decisive bit: at the confirmed 32-bpp dest, **blend index 3 for a 32-bit
> RGBA source is *additive*, not lerp** — `dst += src.rgb · α · cc`. A live
> sweep proves it: cc=white → feather (RGB≈233) clamps to white; cc=black →
> cursor invisible; cc=grey → half-bright; alpha of cc is ignored. Sweeping the
> blend byte 0..6 gives only **opaque (0,1,2,4,6) / additive (3) / modulate
> (5)** — *no* index yields `dst·(1-α) + src·α`. A two-pass multiply-then-add
> also fails: no blend does `dst·(1-α)` (the "darken" candidates are all opaque
> box overwrites). So the earlier "+0x37 = 3 = true source-alpha @ 32bpp" table
> entry is **wrong** — it's additive, and looked plausible only because the
> feather is near-white. **A 1:1 cursor is therefore not achievable through
> `sgl_DrawBitmapRect`; it needs the SGL-DLL internal blit (own-device / Inc 5)
> RE.** Deferred by the user 2026-06-02 until more of the SGL DLL is reversed.
> Index 3 stays as the closest-visible stop-gap. Full data: PROGRESS 2026-06-02.

> ✅ **FINAL RESOLUTION 2026-06-04 (pm40) — the lerp can't be *reached or
> located* through the DLL; the drop-in CPU-composites it instead.** The blend
> kernels `0x5014050` dispatches into (`FUN_0508d4XX` / `FUN_05093XXX`) live
> in the SGL DLL's **runtime-generated `ASSEG` segment** (`0x0508d000`, perms
> `-rwx`) — JIT-emitted per pixel format (hence "keyed on bpp"), with **no
> static decompile and no fixed VA to call**. So there is no lerp kernel to
> invoke. Fix landed: **`src/sgl_alpha.c` `sgl_blit_alpha()`** does
> `dst·(1−α)+src·α` on the CPU directly into the secondary's pixel buffer
> (reached via `sgl_LockTexture` of the active-dest global `0x506e984`), the
> option `plans/sgl-impl-own-device.md` §P0 already sanctioned. **Validated on
> the tool-button row** (user-confirmed 2026-06-04). Unblocks all four widgets
> (cursor / toolbar / minimap bevel / detail lip+shadow). Full data:
> `findings/sgl-renderer.md` §"The blend kernels are runtime-GENERATED" +
> PROGRESS pm40.

## 23. The engine routes input to the MFC `Afx:` frame, which shares its thread pump with foreign IME/OLE/TSF top-levels

Patrician 3 is an MFC app: its main window is the classic `Afx:400000:3:0:900011:0`
frame (titled `Patrician 3`), created via `CreateWindowExA`, and the engine
dispatches **all** mouse/keyboard input straight to *that* top-level — not to
the DDraw/D3D9 render surface (which is a separate window the GOG `ddraw.dll`
wrapper manages). The interesting part: the *thread's* message pump
(`PeekMessageA`→`DispatchMessageA`) also services a flock of foreign top-level
windows that the C-runtime / OLE / Text-Services framework silently spin up on
the same thread — `MSCTFIME UI`, `CicMarshalWndClass`, `OleMainThreadWndName`
(all `CreateWindowExW`). They pump on their own OS-driven schedule, interleaved
with the game's input.

This is invisible to the game (it only ever sees messages addressed to its own
HWND), but it's a trap for anything that observes the pump to *find* the game's
input window: "the last HWND that went through `DispatchMessage`" is **not**
reliably the game — between two real input events it can be the IME window. Our
input-replay harness fell into exactly this and lost a click to `MSCTFIME UI`,
non-deterministically (depends on IME timing). The robust discriminator is the
window **class** (`Afx:…` = ours, everything else = foreign), not recency,
identity, or ancestry — see `docs/findings/input-trace.md` §"The
`g_dispatch_hwnd` IME-window-clobber bug".

> 📍 `tools/frida/openmare-agent.js` `hwndBelongsToGame()`;
> `docs/findings/input-trace.md` (2026-06-02 section).

## 24. `var_total_ms` (0x006dccf8) carries a huge boot delta because of the lazy main-thread clock latch

The frame limiter `frame_limiter@0x4bd180` keeps a running total `var_total_ms +=
(current_elapsed − prev_elapsed)` each frame, where elapsed = `timeGetTime() −
base`. Innocuous — except the harness virtualises `timeGetTime` for the main
thread *lazily* (latched on the first frame_limiter call). So the boot init
`g_now_ms@0x6dccf0 = timeGetTime()` read **real** wall-clock, and when virtual time
(based at `0x10000000`) took over, the very first frame's delta was
`virtual_base − real_boot_ticks` ≈ **224 million ms** — and it varied run-to-run
by the real boot time. That single bad delta sat in `var_total_ms` for the rest
of the run, and the terrain reads `(float)var_total_ms` as an animation phase.

Charming bit: the number looks like a plausible "62 hours of uptime" and is
easy to mistake for a legitimately large accumulator. It's pure artifact — the
engine running natively (no virtual clock) accumulates small ~17 ms real frame
deltas and never sees the jump. The fix zeroes it once on the first virtual
frame. The lesson for the harness: a *lazy* clock latch leaves a window where
boot-time clock reads are real, and any accumulator seeded in that window
inherits the discontinuity.

> 📍 `docs/findings/determinism.md` §3; `installFrameCounterHook`
> (`g_det_total_ms_fixed`).

## 25. The port's `sgl_GrabScreen` lags the render by one frame — grabbing the entry frame of a screen yields a black buffer

The OpenMare drop-in captures frames by calling `sgl_GrabScreen(2, 0)` at the
end of `main_loop_body` (after `sgl_Blt_RC` composite + `sgl_SwapBuffer(2)`).
Grab the frame on which a screen *first* renders and you get an **all-zero
BMP** — even though the same screen grabs at 99% non-zero one frame later. The
TAS port-side anchor capture (`--capture-at-anchor MAIN_MENU`) hit this: the
`MAIN_MENU` anchor fires the instant the BG first draws (frame 1, when
`g_menu_rendered` flips), and the grab scheduled for that frame came back
black; `+2`/`+4`/`+8`/`+15` were all identical real content.

The cause is a one-frame present-pipeline latency: `sgl_GrabScreen` reads a
surface that reflects the *previous* `SwapBuffer`, not the composite that just
happened this frame. (Retail's built-in screenshot trigger — which the Frida
agent pokes — doesn't show the lag at frame 1, so it's specific to our
direct-call grab path, not the SGL DLL itself; likely a front/back buffer
choice in how we drive the present vs how retail's `end_of_frame` does.)

Practical consequence for the harness: **never anchor-capture at offset 0** for
a freshly-entered screen — use a small settled `+k`. For static screens (the
main menu is byte-identical for ≥120 frames, quirk-adjacent to #16's clock
work) any small offset captures the same pixels, so the `title` scenario grabs
`MAIN_MENU+5`. A future fix could grab the correct surface so `+0` works; until
then the offset is the rule.

> 📍 `src/main.c` `grab_screen_labeled` / `anchor_frame_tick`;
> `tests/scenarios/title/scenario.yaml` (`MAIN_MENU+5`);
> `docs/findings/main-menu.md` §"Port plan".

## 26. Replayed main-menu hover only drives the gold when `WM_MOUSEMOVE` carries `wParam & 0x80`

Found while building a port↔retail fade diff for M1 (2026-06-02).

A replayed `WM_MOUSEMOVE` (`SendMessageA`, exact logical coords pinned into
`var_mouse_x/y`) that lands squarely on an item produces **zero** gold when
`wParam == 0` — *or* `1` (MK_LBUTTON) *or* `64` (MK_XBUTTON2). It works only
with `wParam == 128` (`0x80`). Controlled: identical trace, identical coords/
timing, sweeping `wParam ∈ {0,1,64,128}` — only `128` latches the hovered item
(and lights the gold). `0x80` is a **reserved** bit (the standard `MK_*`
mouse-button flags stop at `0x40`), so the menu's `OnMouseMove` path tests a
non-standard marker bit before it will re-evaluate the hovered item. Every
event in the *recorded* live-session trace (`mainmenu_hover_exit.jsonl`) carries
`wParam=128`, which is why replaying recordings drives the gold while
hand-authored `wParam=0` traces silently don't. **Why a real no-button hover
produces `0x80` is unresolved** — likely the engine re-posts/re-tags processed
mouse moves with a marker bit, and the recorder captured the tagged copies at
`DispatchMessageA`. Until that's RE'd: **any synthetic main-menu hover trace
must set `wParam |= 0x80`**, or the hover is inert.

> ⚠️ An earlier draft of this quirk also claimed the gold was a
> "movement-driven flash that decays to a faint hold." **That was a
> measurement artifact** (a gold-pixel metric with a `B<90` threshold that
> excluded retail's bright *whitish*-yellow). Retail's actual model —
> instant-on, steady **bright** hold, linear fade-out on leave — is in
> `main-menu.md` §"Hover animation model". The `wParam & 0x80` gate above
> is independently controlled and stands.

> 📍 retail handler `OnMouseMove` `app_main_window_on_mouse_move@0x4c0d30` → `ui_screen_list_on_mouse_move@0x4b93e0` (menu hover
> dispatch; the `& 0x80` gate not yet pinned to an instruction);
> `docs/findings/main-menu.md` §"Hover animation model".

## 27. The menu "highlight draw" vtable slot is dirty-rect invalidation, not a gold rasterizer

The CView/menu object model (vtable `0x0066ccf8`) dispatches a per-frame
**`vtable+0xd4`** on the *selected* child node (in `ui_screen_draw_children@0x4b57c0`, gated on
`child_index == parent+0xd4` data field). Earlier writeups
(`menu-render-callgraph.md` first half; M1 commit `138f78c`) called this "the
gold/highlight draw" and posited the per-frame fade decrement lived inside it.

Reading the actual targets (Ghidra dropped them; recovered via r2 `pdf`):

- `+0xd4` (`0x004b1b10`, 56 B) just builds rect `{0,0,width,height}` (width/
  height via `vtable+0x44`/`+0x48`) and calls `+0xd8`.
- `+0xd8` (`0x004b1ad0`, 57 B) copies that rect into the view's **invalid
  RECT** at `this+0x4c` and **tail-chains to the parent** (`this+0x5c`)'s
  `+0xd8` — i.e. an MFC `CWnd::InvalidateRect`-style propagation up the view
  tree. Pure CPU rect bookkeeping; touches no pixels and no SGL/ddraw call.
- The repaint happens later in `+0xa0` (`0x004b1980`), which `IsRectEmpty`-
  gates on `this+0x4c` and only re-blits when the rect is dirty.

So the **1-frame gold snap** = "selection invalidates the item → it repaints
next frame," and **there is no alpha-ramp method to port**. The retraction
matters because the faithful-hover plan (`cview-object-model.md` Inc-3) was
aimed at a non-existent `+0xd4` state machine. The actual gold color + any
fade are emergent from the dirty node's re-blit, which (per quirk #22/#25 and
the M1 finding) replays through the **internal `ddraw_Dll.dll` buffered draw
path** — which is exactly why SGL export probes only ever saw init/teardown
for the gold: the `Patrician3.exe` side here just marks rects dirty.

**Disambiguation trap:** parent **data field** `+0xd4` (selected child index,
`in_ECX[0x35]`) and **vtable slot** `+0xd4` (the invalidate method) are the
same number but unrelated — easy to conflate when reading `ui_screen_draw_children@0x4b57c0`.

> 📍 2026-06-02 (pm4), byte-verified against `vendor/original/Patrician3.exe`.
> Full slot/layout tables: `menu-render-callgraph.md` §"CView object model —
> Inc-0 RE foundation".

**Addendum 2026-06-02 (pm6) — what actually sets the dirty bit, and where the
fade lives (Inc-3 RE, `main-menu-scene-state.md`).** The clause above —
"the gold color + any fade … replays through the internal `ddraw_Dll.dll`
buffered draw path" — was a guess; the Inc-3 drill of `ui_menu_tick_items@0x43d030` falsifies
the *fade-in-ddraw* part:

- Each menu item has **two `CView` layers** (normal + gold, at item `+0x1c14`
  / `+0x2354`). Hover doesn't just "mark a rect dirty" — the scene calls
  **`vtable+0xcc` (`0x4b21a0`)**, a **visible-flag setter**: it writes the
  view's `+0x48` flag and *on change* calls `+0xd4` (the invalidate above)
  **and** sets the `+0x0c` force-render flag. So the selected-index → dirty
  chain is driven by an explicit `set_visible(true)` on the gold layer, not
  an implicit consequence of the `ui_screen_draw_children@0x4b57c0` selected-child branch alone.
- **The fade is CPU-side, in `Patrician3.exe`, not ddraw.** `+0xcc(0)` (hide)
  calls teardown `+0xa8` (`0x4b2360`) → `+0x2c(1|3)`, kicking a fade-*out*
  anim instead of a hard hide; the view's `+0x9c` draw (`0x42f280`) steps
  that channel, scheduled against **`var_total_ms` (0x6dccf8, quirk #24)** by
  the gate `0x4c78b0` (fires when the global ms clock passes a per-channel
  deadline). That is the M1-measured ~23-frame ramp — reproducible without a
  ddraw trace (Inc-4 port target).

The "1-frame snap = invalidate→repaint" core of this quirk stands; only the
*source of the dirty bit* (an explicit `+0xcc` visible toggle) and the
*location of the fade* (view anim, not ddraw) are now pinned down.

## 28. The view force-render flag (`+0x0c`) is set-and-never-cleared — a sticky "keep walking me" bit

`view_base_set_visible` (`vtable+0xcc`, `0x4b21a0`) raises the force-render
flag `+0x0c` **on every visible-flag change** (show *or* hide). The per-frame
walk gate is `should_render() || force_render` — `ui_screen_draw_children@0x4b57c0` @ `0x4b581c`
falls through to `ui_view_get_force_draw@0x4b2220` (`mov al,[ecx+0xc]; ret`, i.e. just reads
`+0x0c`) when `+0xc8` returns false. But **nothing in the per-render path ever
writes `+0x0c` back to 0**: not the self-blit (`ui_view_add_clip@0x4b1980`), not post-draw
(`ui_view_post_draw@0x4b1ba0`), not set-dirty (`ui_view_set_dirty_rect@0x4b1b50`, which clears the *dirty* byte
`+0x49` at `0x4b1b5a`, a different field). `set_visible` is the only writer,
and it only ever sets it to 1.

Consequence: once a menu item has been hovered even once, **both** of its
layers (the shown gold and the hidden normal) pass the walk gate **forever**
after — they keep getting `render_node`'d every frame regardless of the
visible flag. This is not a leak: the terminal raster `ui_view_add_clip@0x4b1980` then
draws only the view's *invalid* rect (empty after a post-draw's
`SetRectEmpty`, so no pixels), and on a steady hover the invalidate keeps the
gold's rect live so it repaints. The hidden normal layer is drawn first (child
node order) and the gold paints over it; in OpenMare's render shortcut the
normal layer's raster is a no-op (label text is baked into `Hauptmenu.jpg`).

So the flag behaves like a one-way "this subtree has been touched, always
visit it" latch rather than a per-frame dirty toggle. Worth knowing before
"optimising" the walk to skip force-rendered-but-invisible nodes — that would
diverge from retail, which faithfully re-walks them.

> 📍 `0x4b21a0` (`+0xcc` set_visible, sets `+0x0c`), `0x4b2220` (the gate
> read), `0x4b57c0` @ `0x4b581c`–`0x4b5830` (the `should_render || force`
> branch); our port: `src/view.c` `view_base_set_visible` / the
> `view_render_children` gate, exercised by `tests/test_menu_scene.c`
> (`test_render_after_select`).

## 29. Every CView show/hide transition can play a sound — from a per-mode AIL sample table baked into the view

The CView base transition state machine (the one `set_visible`'s hide teardown
kicks — see `findings/main-menu-scene-state.md` §"Inc-4 RE") doesn't just change
a mode integer; **on each mode change it plays an AIL/Miles sample** keyed by the
*new* mode. The view carries a 4-entry table at `+0x70` (`int[4]`, one slot per
transition mode `0..3`); the mode-setter `ui_view_set_state@0x4023e0` (`vtable+0x2c`), whenever
the *previous* mode was not 2, calls the shim `ui_view_play_state_sound@0x4b1ea0`:

```c
int id = *(int*)(this + 0x70 + new_mode*4);
if (id != -1 && g_effect_list@0x6dccdc /* sound enabled */)
    soundmgr->effect_list_play@0x4c45a0(id);   // _AIL_set_sample_file + _AIL_start_sample
```

The SHOW path (`ui_view_press@0x4b2320`) does the same with the mode-3 slot `+0x7c`
(`= +0x70[3]`). A table entry of `-1` means that mode is silent — so the sound
is *opt-in per view, per mode*: a view wires up only the transitions it wants
audible (e.g. a menu item's hover/confirm "click"), and the engine's generic
transition machinery plays them for free. This is why the menu UI has those
crisp per-action ticks without any bespoke "play click on hover" code at the
menu layer — the sound is a property of the **view transition primitive**, not
the menu.

The gate `g_effect_list@0x6dccdc` is the global sound-enable flag (also checked by the
audio teardown `sound_mgr_free@0x441ac0` and the player). The 4-voice round-robin in
`effect_list_play@0x4c45a0` scans the manager's sample slots for a free one (status `2` =
stopped) before loading — so rapid transitions reuse voices rather than stacking.

> 📍 `0x4023e0` (mode-setter, the `old != 2` sound gate), `0x4b1ea0` (per-mode
> table lookup `+0x70[mode]`), `0x4b2320`/`0x4b2360` (show/hide), `0x4c45a0`
> (AIL player), `g_effect_list@0x6dccdc` (sound-enable). Not yet ported — Inc-4 keeps the
> snap-toggle until the live session (no audio sink in the headless harness;
> see `findings/main-menu-scene-state.md` open-Q #2).

## 30. The menu's input handler is a FLIRT'd MFC handler → forwarder → *resident* vtable slot — invisible to function hooks under replay

Locating the main-menu click handler took three layers of indirection, each of
which defeats a naive approach:

1. **The handler is FLIRT-compiled-away.** `OnLButtonDown` = `0x4c0c20` and
   its sibling `OnMouseMove` = `app_main_window_on_mouse_move@0x4c0d30` aren't in the decompiled tree —
   they're recognised library-ish CWnd handlers. They're only findable via the
   **MFC message map** (`AFX_MSGMAP_ENTRY[]`, 24-byte entries, `pfn` last): search
   the binary for a known `pfn` (here `0x4c0d30` at `.rdata 0x671084`) and the
   adjacent entries hand you the whole mouse trio by Win32 message id.

2. **The real per-screen work is a virtual call.** `OnLButtonDown` just forwards
   to `ui_screen_list_on_left_down@0x4b9320`, which does `screen=[ctx+0xc]; subobj=[screen+8];
   subobj->vtable[0x13c](x,y)`. There is **no plain pointer** to the menu's
   handler anywhere in code — it's `vtable[0x13c]` of whatever screen is active.

3. **You cannot catch it by hooking under the test harness.** The harness's
   default replay is *global-poke* (`--input-via-globals`): it writes the logical
   mouse globals and drives clicks down a path that **never enters the WndProc
   handlers**, so a `--call-trace` on `0x4c0c20`/`0x4b9320` logs **zero** hits
   even while the menu visibly transitions. The fix is to read the **resident**
   vtable chain from the scene-ctx global (`0x6da5f0`) every *frame* — the data
   is there whether or not a click is being dispatched (`--screen-input-probe`).

The payoff: the menu's input sub-object is the **static** object at `0x6cc434`
(vtable `0x66ccf8`), and *all* the "`0x6cc***` click globals" the mem-dump oracle
found (`0x6cc558/55c` last-click, `0x6cc488` screen-WH, `0x6cc6c0` clicked-item)
are just **fields of it** — which is why a `/x` immediate search for any of them
returns nothing.

> 📍 `0x4c0c20` (OnLButtonDown), `0x4b9320` (forwarder), `0x4b5d60` (base-CView
> OnLButtonDown = `vtable[0x13c]`), `0x6cc434` (menu input subobj), `0x671084`
> (the msg-map `OnMouseMove` entry). Full chain:
> `findings/main-menu.md` §"Click dispatch — the real chain (pm11)".

## 31. The main menu has zero child controls — it is its own colormap-hit-tester, not a widget container

The base-CView container `OnLButtonDown` (`ui_screen_on_left_down@0x4b5d60`, the menu's
`vtable[0x13c]`) is a generic control-container dispatcher: it hit-tests a
child array at `subobj+0x94` and routes to a focused child's `vtable[0x38]`
(hit-test) / `vtable[0xb0]` (activate). That structure strongly *implies* the
menu items are child widgets — and pm11 guessed the colormap test lived "inside
a child control's methods". **It doesn't.** A runtime walk of the menu subobj's
child array (`--screen-input-probe`, extended) shows `arr=NULL count=0`: the
menu has **no children at all**. So `ui_screen_on_left_down@0x4b5d60` finds nothing to dispatch
and falls through to its tail call `this->vtable[0x18](&pt, mode)` — the menu
screen's *own* `OnLButton*` override `ui_title_on_mouse@0x42f9b0`, which does the colormap
lookup (`item = colormap[y*stride + x]`) and sets an activate latch. The
item→sub-screen jump table is a *second* own-override, `vtable[0x12c]` =
`ui_title_on_frame@0x42f4f0`.

The lesson: a generic-looking container handler in the vtable does **not** mean
the screen uses children. The same base-CView trio (`0x4b5d60/5a90/5fa0`) is
shared by every screen; whether a screen is a container or a monolithic
colormap view is decided entirely by its **own** high-slot overrides
(`0x18`, `0x12c`) and its (possibly empty) child array — both runtime state,
invisible statically (the subobj at `0x6cc434` is all-zero in the image; its
fields are populated at construction).

> 📍 `0x4b5d60` (container LBtnDn, `vtable[0x13c]`), `0x42f9b0` (menu's own
> LBtn handler, `vtable[0x18]`), `0x42f4f0` (menu dispatcher, `vtable[0x12c]`,
> jump table `0x42f960`), `0x6cc434+0x94` (empty child array). Full decode:
> `findings/main-menu.md` §"Click → sub-screen dispatch (pm12)".

## 32. `Backtracer.FUZZY` open-site stacks emit real frames only for the first 1–2 — deeper frames are stale-stack false positives

The `--arc-file-trace` probe (`findings/save-load.md`) back-traces each
`arc_CreateFile` with `Backtracer.FUZZY`, which finds return-address-*shaped*
stack words. The **immediate** caller (the function that called the open
wrapper `arc_file_open@0x402760`) is always real — it matches the static decompile to the
byte offset. Frames past that are heuristic: for `iso\towns/0.town` the FUZZY
chain reported `… → town_view_load_town_map@0x58eb30 → ui_view_set_visible@0x4b21a0 → ui_new_game_on_frame@0x498760`, but
`ui_view_set_visible@0x4b21a0` is the **view visible-flag setter** (89 bytes, `vtable+0xcc`,
quirk #28 / `main-menu-scene-state.md`) — it has no call to `town_view_load_town_map@0x58eb30` and
was a stale word left on the stack. Every deeper frame asserted in `save-load.md`
was re-confirmed by `grep`-ing static callers in `docs/decompiled/`, not taken
from the trace. **Lesson:** trust FUZZY for the leaf caller; verify the rest
statically before attributing an orchestrator (this is the same mis-ID trap that
bit `ui_menu_tick_items@0x43d030` in pm11).

> 📍 Method note for any backtrace-based caller attribution. Use
> `Backtracer.ACCURATE` where frame-pointer chains exist; for this engine
> (MSVC6 `-Oy` omits frame pointers in much of the code) ACCURATE is sparse, so
> FUZZY + static cross-check is the working combination.

## 33. World binary files are read whole then parsed in RAM; the `.town` trailer is index-gated

The town terrain reader `town_view_load_town_file@0x58e8c0` (`findings/save-load.md`) does **one**
`arc_Read` of the entire file into a heap buffer and parses with pointer
arithmetic — no seeking, no streaming. Two consequences to reproduce faithfully:

- **No partial-read tolerance.** A short file yields a buffer the parser walks
  past `width*height*2` cells regardless; there is no length re-check per cell
  (it trusts the `W`/`H` header at off 2/6). A truncated `.town` reads garbage,
  not an error (compare the silent-fail INI reader, quirk #17).
- **Trailer fields are town-index-gated:** the two optional trailer ints
  (`param_6`/`param_7`, read only when bytes remain after the cell grid) are
  **forced to 0 when the town index > `0xC0`**. So towns ≤ 0xC0 (the real
  Hanseatic cities) carry the extra pair; high indices (scratch / template
  towns) never do, even if the bytes are present on disk.

The nav-point matrix `matrix_int.dat` is the lone exception to "read whole" —
`nav_load@0x444d30` reads it **cell-by-cell** (`W²` six-byte `arc_Read`s; 122 500
reads for a 350² world), which is why it dominates the read count in any trace.

> 📍 `0x58e8c0` (.town whole-file read + in-RAM parse, idx>0xC0 trailer gate),
> `0x444d30` (matrix_int.dat per-cell read). Faithful-reproduce targets for the
> M2 port.

## 34. The `.town` reader zeroes both grids, then overwrites every cell

`town_view_load_town_file@0x58e8c0` allocates the two `W·H·4` tile grids, `memset`s each to 0, and
*then* runs a per-cell copy loop that writes **every** cell from the file
buffer. The pre-zeroing is dead work — the copy is total, so no zeroed byte
ever survives. (The zero would only matter if the copy were partial, which it
never is: the loop bound is exactly `W·H`.) Likely a defensive habit carried
over from the grid-*reuse* path: when `W`/`H` are unchanged between loads the
engine keeps the old allocations (`bVar3 == false` skips the realloc) and only
re-`memset`s — so the zero is load-bearing *there* but vacuous on a fresh
allocation, and the code shares one path for both.

The copy loop itself is also quietly verbatim despite *looking* structured: the
decompiler renders it as `u16 tile; u8; u8` three-field writes, but the three
writes together are just `dst[0..3] = src[0..3]` — a plain 4-byte cell copy.
Our port (`src/town.c`) collapses both layers to one bulk `memcpy` each and
skips the dead pre-zero; the result is byte-identical because every cell is
overwritten anyway.

> 📍 `0x58e8c0` cell-copy loop; our port `src/town.c` (`town_parse`). Companion
> to quirk #33.

## 35. `.spawn` and `.nodes` are siblings with mismatched depth — and one bucket gets a free all-on flag array

The town world-load reads two record-list files (`town_view_load_town_map@0x58eb30`), and at first
glance they look like the same format: both are EOF-terminated lists of
`{i32 id, i32 count, …}` records keyed by a small id. But they are **one nesting
level apart**. `.spawn` is flat — `count` is a pair count, and `count` `(a,b)`
pairs follow directly. `.nodes` is nested — `count` is a *node* count, and each
node then carries *its own* `{i32 pair_count, (a,b)×pair_count}`. The same
outer header shape hides a different body, which is exactly what tripped the
first writeup into mapping the two files to the wrong tables (now corrected in
`save-load.md`). The tell is that the engine stores them in *separate* table
banks at different offsets (`0xc688`/`0xc69c` vs `0xc658`/`0xc670`) with
different element sizes — the flat one's buckets point at raw pair arrays, the
nested one's at arrays of `{count, ptr}` node descriptors.

The charming bit: when walking the `.nodes` bucket whose **id is exactly 4**,
the engine allocates a parallel `node_count`-byte array (`[ECX+0xc59c]`) and
sets **every byte to 1** as it goes. It isn't reading those bytes from the file
— it's a runtime "all nodes active" bitset, hand-initialised on during the
parse, special-cased to one magic id. No other id and neither file's other
buckets get one. (Our parser ports only the file walk, so this all-1 array —
like the third overlay grid — is deferred to the orchestrator port.)

> 📍 `0x58eb30` (the two read blocks at `+0x26d` flat / `+0x354` nested; the
> `id==4` branch allocs+fills `0xc59c`); our ports `src/townrec.c`
> (`spawn_parse`/`nodes_parse`). Companion to quirks #33/#34.

## 36. CArcFile::Open carries a flags word that never reaches the archive

The engine reads each world member through a tiny RAII wrapper `CArcFile`
(`FUN_004027{40,60,80,a0,860}` — a `{vtable, handle}` object). Its `Open`
method (`arc_file_open@0x402760`) is called everywhere as `Open(name, 0x8000)` — a name
plus a flags word — so you would reasonably type the underlying export as
`arc_CreateFile(container, name, flags)`. It isn't. The wrapper's body
**drops the flags arg on the floor**:

```asm
mov  eax, [esp+4]        ; arg1 = name   (arg2 = the 0x8000 flags, never read)
mov  ecx, [0x6dccc8]     ; the global container handle (g_archive@0x6dccc8)
push eax                 ; push name
push ecx                 ; push container
call arc_CreateFile      ; arc_CreateFile(container, name) — TWO args
add  esp, 8
mov  [esi+4], eax        ; this->handle = result
ret  8                   ; … yet still cleans 8 bytes: Open *did* take (name, flags)
```

`arc_CreateFile` itself (verified in the Archiver.dll export disasm) reads only
two stack args and validates `name` — there is no third parameter. So the
`0x8000` is a dead `CArcFile::Open(name, flags)` interface artifact (a generic
"open mode" the archive backend ignores), not an arc-level flag. Our port
(`arc_file_open` in `src/arc.c`) omits the parameter entirely and binds the
real 2-arg `arc_CreateFile(container, name)`. The trap is that both Ghidra
*and* the `ret 8` make it look like flags matter; only following the bytes into
the export shows they don't.

> 📍 `0x402760` (Open wrapper) → Archiver.dll `arc_CreateFile` @ `0x10002020`;
> our port `src/arc.c` (`arc_file_open` / `arc_read_member`). Companion to the
> CArcFile section in `save-load.md`.

## 37. The nav-point matrix reads 6 bytes into 8-byte slots, and nav_vec throws away half its header

The navmap loader (`nav_load@0x444d30`) has two small tells worth remembering.

**`matrix_int.dat` — 6-byte records in 8-byte slots.** Each row is
`malloc(N*8)` (so `N` cells of *8* bytes), but the per-cell read pulls only
**6**: `arc_Read(row + i*8, 6)`. The cell is a 4-byte-aligned record — a `u32`
then a `u16` (= 6 meaningful bytes) padded out to 8 — so the allocator hands
back the natural `sizeof` and the read fills exactly the live fields. The two
pad bytes per cell are **never written** (the allocator `0x64f7b9` is plain
`malloc`, no zero), so retail's matrix carries 2·N² bytes of indeterminate heap
per navmap. Harmless because nothing reads them; our port zeroes them anyway so
the host suite stays clean under sanitizers. This is also *why* `matrix_int` is
the lone "read cell-by-cell" file (quirk #33): you can't bulk-read a packed
6-byte stream straight into an 8-byte-strided array.

**`nav_vec.dat` — a discarded second header word.** The header is `u16 N, u16 ?`;
retail reads `N` into the object (`this+0x1c`) and the second `u16` into a
**throwaway stack local** that is never used. In `0.*` data it is always 0 —
quite possibly a vestigial "height"/"capacity" field mirroring `nav_matrix`'s
`u16 W, u16 H` two-word header, kept for format symmetry but inert.

> 📍 `0x444d30` (navmap loader); our port `src/navmap.c`
> (`matrix_int_parse` / `nav_vec_parse`, `navcell_t`). Companion to the navmap
> section in `save-load.md`. Allocator: `0x64f7b9` (malloc, no zero).

## 38. The `.tow` record parser is one function for four format versions — and on a failed alloc it lies about the dimensions but tells the truth about the cursor

`town_map_parse@0x4f9770` decodes a town-square layout, but it is really a *versioned*
record reader shared by four call sites. The `.tow` files (`stadtplatzNN.tow`)
pin version `0x85`; the other three callers pass a runtime `version` byte, and
the function uses it as a size discriminator to grow the header field-by-field
across the game's format history:

- `< 0x69` (oldest) reads a 2-byte field early at `+0x64` and **duplicates** it
  into the next two bytes (`+0x66 = +0x64`, `+0x67 = +0x65`), then skips a
  `0xc`-byte gap — a fossil of a 2-byte field that later grew to 4.
- `< 0x7d` `memset`s the two big blobs to their defaults (`hdr3 = 0xff×32`,
  `hdr4 = 0×16`) and then reads only the **first 16 / 8** bytes, leaving the
  tail at the sentinel. The newest (`>= 0x7d`, the `.tow` case) overwrites both
  in full.

The thresholds `< 0x69` and `> 0x68` exactly partition the integers, so the
`+0x64` field is written by precisely one path no matter the version — the
ladder has no overlap and no gap, which is the giveaway that these `if`s were
grown one version bump at a time rather than designed up front.

The charming bit is the **out-of-memory path**. The grid is `malloc(W*H)`; if
that returns NULL, retail zeroes `W` and `H` (so the record looks empty/dimensionless)
**but still returns the end pointer advanced past the un-read `W*H` bytes**. In
a chained record-list read (the three non-`.tow` callers parse many of these
back-to-back) that keeps the *cursor* correctly aligned for the next record
even though the *data* for this one was silently dropped — a soft-fail that
trades one corrupt record for not derailing the whole list. Our port mirrors
the zeroed-dims + advanced-cursor behaviour (host malloc never actually fails).

> 📍 `0x4f9770` (record parser), `0x4f9b40` (the `.tow` loader, version `0x85`),
> `0x51e8d0` (caller). Our port `src/tow.c` (`tow_square_parse`). Companion to
> the `.tow` section in `save-load.md`.

## 39. The out-of-range town index falls back to a *state-derived* index in the 0xfb–0xfe band

The world-load town-index remap (`town_view_load_town_map@0x58eb30` head, and identically
`town_view_load_ground_texture@0x58f1b0`) resolves a raw town selector to the member index that names
`<dir>/<index>.<ext>`. The happy path is a table lookup
(`0x6de4e0[raw & 0x7f] | (raw & 0x80)`), gated by the town count
`0x6de4b0`. `0xff` is a pass-through sentinel (the "no town / open sea"
case). But when `raw & 0x7f` is **out of range**, instead of clamping or
erroring it calls `pirate_fleet_town_map@0x515d20`, a 14-byte one-liner:

```c
return 0xfe - (*(byte *)(this + 0xf) & 3);   // → 0xfb, 0xfc, 0xfd, or 0xfe
```

So a bad index doesn't fail — it deterministically lands on one of the top
four indices (`0xfb`–`0xfe`), selected by the low 2 bits of a game-state byte
at `this+0xf`. Those four high indices are evidently reserved "fallback /
template" towns the engine can always name. The charming part is that it's
*content-addressed by state*: the same out-of-range raw resolves to a
different fallback town depending on `this[0xf]`, so the recovery isn't even
constant. Our port (`worldcam_resolve_index`) takes the fallback value as a
parameter (the caller computes `0xfe - (state & 3)`); the table + count are
retail's `0x6de4e0` / `0x6de4b0`, not yet sourced live.

> 📍 `0x58eb44` (remap), `0x58f1c0` (the identical copy), `0x515d20`
> (`0xfe - (this[0xf] & 3)`). Our port `src/worldcam.c`
> (`worldcam_resolve_index`). See the camera-tail section in `save-load.md`.

## 40. The visible-row count is ceil(2·r): the iso grid's rows are doubled (corrected 2026-11-16)

When the world loader places the camera (`town_view_load_town_map@0x58eb30` success branch), every
time the scroll moves (`town_view_set_scroll@0x590ae0`) and in the row-count getter
`town_view_get_visible_rows@0x593b70`, the engine computes how many iso tiles span the viewport. X is an
ordinary ceil, Y ceils the **doubled** ratio (rows step by half a tile):

```c
vx = ceil32((float)(vp_w + half_w) / (float)tile_w);
float r = (float)(vp_h + half_h) / (float)(tile_h + 1);   // fstp m32
float r2 = r + r;                                         // fadd st,st; fstp m32
vy = ftol(r2); if ((float)vy != r2) vy++;                 // ceil32(2r)
```

So a 616-px-high viewport over 32-px rows (r = 19.25) spans **39** rows, not 20;
the loader's Y centring half-span is `vy >> 1` (`cdq; sub; sar 1`) of that.

**Correction.** This entry first said Y truncates `r` and compares against `2r`
(`vy = trunc(r) + 1`, a "fossil"): a misread of the Ghidra decompile. The IDA
disassembly shows `__ftol` taking the doubled value at all three sites
(`0x58ecbd`, `0x590b8e`, `town_view_get_visible_rows@0x593b70`). The port carried the misread until
2026-11-16; the oracles `worldcam_rows` (0x593b70) and `worldcam_scroll` (the
whole of 0x590ae0's span + clamp + even-row snap) now match retail on 1M inputs
each under CW 0x027F (the old formula: 892,254 / 1M mismatches).

> 📍 `0x58eb30` @ 0x58ec18..0x58ece2, `0x590ae0` @ 0x590b02..0x590bb1,
> `0x593b70`. Our port `src/worldcam.c` (`worldcam_visible_tiles`,
> `worldcam_clamp_scroll`). See the camera-tail section in `save-load.md`.

## 41. The terrain renderer hides next to a look-alike overlay, and a building's "height" is one byte in the tile cell

Two scrollmap-class methods sit one after another and look almost identical at a
glance — same iso double-loop skeleton, same `+0x4d0/4d4/510/514` viewport
arithmetic — but do completely different things, and it is easy to port the
wrong one:

- `town_view_draw_grid_overlay@0x590e20` (264 B) walks a **byte** grid at `this+0x51c` and blits **one
  fixed source rect** wherever a cell is non-zero — the UI **build/selection
  highlight** overlay. No texture lookup.
- `town_view_draw_terrain@0x590f30` (1208 B, immediately after) walks the **4-byte-cell** terrain
  grid at `this+0xc308` and indexes a **per-tile sprite table** at `this+0x98`
  (`sprite[tile_id]->vtable[0x18](canvas, x, y, sub_id)`) — the **actual
  terrain + object render**.

The terrain cell is 4 bytes `{u16 tile_id, u8 sub_id, u8 tall_count}`, and the
charming bit is `tall_count` (`cell+3`): instead of a separate "objects" list,
a multi-row building/ship is encoded as a *count on its root cell* of how many
cells **north** (one grid-row back per step) belong to it. The renderer's second
pass, on hitting `tall_count != 0`, climbs that many rows and drops each tall
sprite into a per-frame **insertion-sorted scratch list** keyed by screen-y
(`this+0x4e0` records, grown by `+0x14`), then flushes it in painter's order so
overlapping façades composite correctly. So terrain depth-sorting is driven
entirely off a single byte packed into the ground grid — no scene graph.

`sub_id == 0xff` is the empty-cell sentinel (skip); otherwise it is the sprite's
animation-frame / iso-orientation selector and the per-subid sprite height comes
from `sprite->vtable[0x54]()` at `+6 + sub_id*8`.

> 📍 `0x590e20` (overlay) vs `0x590f30` (terrain), both vtable-dispatched off
> the live screen `g_town_view@0x6e51ac`. Cell format confirms the inferred town.c
> semantics. See the "terrain renderer" subsection in `save-load.md`.

## 42. The tile-sprite table has no `+0x98` write — it's `container+0x04` of a vector hiding at `view+0x94`, and each tile's id is baked at byte offset 2 of its `.let` file

Hunting the loader of the terrain renderer's `view+0x98` sprite table (quirk #41)
by grepping for a `+0x98 =` write finds **nothing on the CLightningView** — only
an unrelated minimap widget's own `+0x98`. The reason is a small headfake: `+0x98`
is the **array-base field (`+0x04`) of a grow-able `Sprite*` vector embedded at
`view+0x94`**. The loader does `lea edi,[esi+0x94]; call tile_table_set@0x586d90` and the
helper writes `*(this+4)` — so the literal `view+0x98 =` store never exists in
source form, and the only way to find the loader is to trace from the *read* site
(`mov ecx,[esi+0x98]; mov ecx,[ecx+eax*4]`) or from the asset path. The vector
grows by **+100 slots** at a time (`capacity = tile_id + 100`), so the array is
sized to the largest tile_id ever registered, not the count of tiles.

The loader (`town_view_load_tiles@0x589360`) reads `iso\let\files.lst` — a manifest of 923 `.let`
tile files — and for each one **does not trust the filename**: it opens the file
and reads the tile_id from a fixed spot, **byte offset 2** (`seek(2); read u16`),
then the sprite param from **offset 4** (`seek(4); read u32`). Files are named
cosmetically (`schwarz.let`, `klippen_auf10_1.let`, `gilde.let`) but their
authoritative id lives *inside* the header `{u16 magic=0x5200, u16 tile_id@2,
u32 param@4}`. The 923 ids form a clean bijection over `1..923`, and every
tile_id a real town grid uses resolves to one — so the world-grid `u16` indexes
`view+0x98` directly. The constant `0x5200` magic on all 923 files is an
unexplained format tag (`00 52` little-endian; `0x52='R'`).

> 📍 Loader `town_view_load_tiles@0x589360`; vector store `tile_table_set@0x586d90`
> (container `view+0x94`); read site `town_view_draw_terrain@0x590f30`. Config
> `scripts/iso.ini` `[LIGHTNINGVIEW0]`. Reconstruct the map offline with
> `tools/analyze/tile_table.py`. Full writeup in `save-load.md`.

## 43. A `.let` is a sprite *descriptor* (not pixels), and what a tile *is* lives in its embedded `.aim` path — not its filename

The engine only reads two header fields out of a `.let` (the `tile_id@2` and the
sprite-class `param@4`, quirk #42). The **rest of the file is parsed by the SGL
sprite object's load method** (`table[tile_id]->vtable[0x34](letPath)` — engine
calls into `ddraw_Dll.dll`), so the `.let` payload is a *sprite descriptor*, not
image data. Its shape (byte-confirmed across the 923 files):

```
@0x00  u16 magic   = 0x5200
@0x02  u16 tile_id
@0x04  u32 param           (sprite-class selector → sprite_create@0x54f7e0 switch)
@0x08  u32 colorkey = 0xffff00ff   (magenta transparency key; recurs per frame)
...    per-class header (size VARIES by class: 0x38 single-frame, 0x3c for the
       schwarz multi-frame class, …) then a run of frame records, each ending
       in a length-prefixed image path:  { …, u32 len, char[len] ".aim" path }
```

Two load-bearing gotchas for anyone classifying or decoding tiles:

1. **The `.let` *filename* is frequently meaningless.** Low ids have descriptive
   names (`schwarz`, `klippen_*`, `rasen_grass_*`) but a large block of ids are
   **numeric** (`1_1.let`, `2_9.let`, `8_1.let`) — and *all* of those point at
   the **same base `.aim`** (e.g. `1_1`/`2_9`/`8_1`/`5_8` → `wasser_neu.aim`, the
   harbour water). The numeric families are edge/corner/transition variants of
   one material. So the authoritative descriptor of *what a tile is* is the
   **first `.aim` basename inside the `.let`**, never the `.let` name. Classifying
   `0.town` by filename mislabels **all 6 179 water cells** (Lübeck's harbour) as
   "building"; classifying by `.aim` basename fixes it.

2. **The header size is per-class**, because the `.let` is consumed by the
   class-specific `vtable[0x34]`. A universal `.let` byte-decoder is therefore a
   per-class job (each sprite class in the `sprite_create@0x54f7e0` switch parses its own
   layout) — *not needed* for the render, which calls the SGL load and only needs
   the tile_id→`.aim` map. The real pixels are in the **`.aim`** files (3 409 in
   the archive, incl. fonts — the engine-wide image format, decoded by the SGL
   DLL); reimplementing `.aim` is off the render's critical path while the port
   calls `ddraw_Dll.dll`.

> 📍 `.aim`-basename extractor + `build_aim_map` in `tools/analyze/tile_table.py`;
> offline iso preview keyed by category in `tools/analyze/town_preview.py`.
> Sprite factory `sprite_create@0x54f7e0` (param→class switch, returns
> `alloc+0x3c` for the big classes — the `sprite[-0x3c]` category base of
> quirk #41). Full writeup in `save-load.md`.

## 44. The in-game HUD's right-side chrome is authored at 800-res and slid right by `(screen_w − 800)`

`scripts/screenGame.ini` lays out the in-game UI frame as fixed-position 2D
anims. The **per-resolution** pieces (the top-left bar `ObenLinks`, the
bottom-right relief `RechtsUnten`) have dedicated `800`/`1024`/`1280` anim IDs
with their own `Pos`. But the three right-edge bars — `ObenRechts` (top bar over
the panel), `VertikalRechtsBalken` (panel left border), `HorizontalRechtsBalken`
(panel divider) — are a single **"alle res"** anim each, and their `Pos` in the
INI is the **800-resolution** coordinate (`516 0`, `516 42`, `540 269`). The
engine doesn't have per-res variants for them; it **shifts them right by
`(screen_w − 800)`** so the panel stays anchored to the right edge. At 1280 that
is **+480**, which is exactly where they land in retail's `anchor_INGAME`
(template-matched: `ObenRechts`→x=996, `Vertikal`→x=996, `Horizontal`→x=1020).

The charming part: the panel is **always 284px** and the top bar **always 42px**,
regardless of resolution — only the *map viewport* grows. So the whole right-side
chrome is "the 800-layout, pushed over by however much wider than 800 you are",
and the per-res `A`/`E` bitmaps just fill the widened top-left and the taller
bottom-right. `src/worldrender.c build_chrome` reproduces this with
`panel = screen_w − 284` and the bars at `panel`, `panel`, `panel+24`.

> 📍 `runs/ui-frame/scripts/screenGame.ini` `[GAMESCREEN0]` + `[ANIM1..4,41..44]`;
> port `src/worldrender.c` (`build_chrome`); full writeup in
> `findings/ingame-ui-frame.md`.

## 45. The minimap is a *stretched, LUT-recolored* 272×155 bitmap — its native size is derived from the world grid, and the whole thing is built with one blit

The in-game minimap *looks* like a freshly iso-walked downscale of the live
terrain. It is not. `town_minimap_build@0x59ceb0` builds it once at town-load by **stretching a
single 272×155 source surface** (`grid[+0xc32c]`) up to `(grid_w*2+1) × grid_h`
— which for town 0's `128 × 226` grid is exactly **257×226** — then walking the
stretched pixels through a **256-byte recolor LUT baked into the widget object**
at `this+0xc4` (`*p = lut[*p]`), and copying the result 1:1 to the displayed
surface. So the minimap's palette (the water/coast/land/road colors we sampled)
are *LUT outputs*, and its resolution is *computed from the grid dimensions*, not
a constant. The only per-frame work (`town_minimap_draw@0x59c590`) is compositing that
prebuilt surface to the panel, outlining the camera viewport in gray
(`0xff646464`), and stamping a 3×3 dot per town/ship from the `creature_ship_list@0x6e2d50`
object list — and those dots project **rectilinearly** (`mx ≈ panel_x + 2·col`,
`my ≈ panel_y + row`), not isometrically.

The charming part: two layers of indirection (grid-derived size, then a
per-object color LUT) mean you can't read the minimap's appearance off the
source bitmap *or* off a fixed palette — you need both the grid dims and the
live `this+0xc4` table. And the source `grid[+0xc32c]` is filled by neither a
blit nor a `SetRenderDest` — it slips in through a path the five panel-compose
thunks never see (the open hop).

> 📍 build `town_minimap_build@0x59ceb0`, draw `town_minimap_draw@0x59c590`, box helper `draw_line@0x4bd680`;
> grid `g_town_view@0x6e51ac+0xc314/+0xc318/+0xc32c`; full writeup in
> `findings/ingame-minimap.md`. Found via `--minimap-trace` (pm30).

## 46. A hardware *write*-watchpoint is blind to GPU-rendered SGL surfaces — the bytes change but the CPU never wrote them

Hunting how the minimap surface goes from the teal load-placeholder to the live
green terrain, the obvious move is a hardware watchpoint: arm one on the widget's
display-surface slot (`+0x94`) and one on a pixel *inside* the surface's locked
buffer, then watch who writes. **Both caught zero hits** — `+0x94` across 2377
frames, and the center pixel byte from the build onward — *even though* the same
surface Locks back visibly green a few frames later. The lesson: an SGL surface
allocated `0x5000010` is a **GPU render target that's lockable**; the engine
renders into it on the GPU (it binds it via `SetRenderDest` and submits geometry
through the SGL DLL 3D path), and `sgl_LockTexture` performs a **GPU→sysmem
readback on demand**. So the sysmem page you watch is only *populated at Lock
time*, by the runtime — the actual pixel production is a GPU op the CPU
watchpoint can never see. Two practical corollaries for this harness:

- **A 0-hit CPU watchpoint on a surface is positive evidence of a GPU render,**
  not evidence that "nothing draws here." (pm32 read the absence of 2D-thunk
  blits the same wrong way.) To find a GPU render, watch the **`SetRenderDest`
  binding** (which EXE fn made this surface the target) and accept that the draw
  primitive lives DLL-side, not in the five 2D thunks.
- **frida-17 removed the static `Thread.setHardwareWatchpoint`** — watchpoints
  are now per-thread instance methods (`Process.getCurrentThread()
  .setHardwareWatchpoint(id, addr, size, 'w')`), delivered through
  `Process.setExceptionHandler` as a `single-step` exception. `--minimap-watch`
  resolves whichever shape the runtime exposes.

> 📍 surface bind sites `ui_screen_draw@0x4b58c0`/`ui_game_screen_draw@0x4285c0`/`anim2d_draw_frame@0x4ad680`/
> `end_of_frame@0x4b8ff0` → SGL `0x05xxxxxx`; container-view dispatcher `ui_screen_draw@0x4b58c0`
> (bind dest → child `vtable[0x9c]` draw → `vtable[0xdc]` present). Harness:
> `--minimap-watch` (`mmwatch`/`mmdestbt`/`mmkids`). See
> `findings/ingame-minimap.md` §pm33 (2026-06-03).

## 47. The per-tile "terrain-type code" is just the `.let` param, smuggled through a one-byte vtable getter

The minimap colorizer (`town_minimap_colour_cells@0x59ca00`) and any faithful terrain-type query reach
the per-tile type code via `objtable[tile]->vtable[0x50]()`, which looks like it
could be anything — a computed classification, a lookup, a season-dependent
value. It is none of those: `vtable[0x50]` = `sprite_tile_get_type@0x552ad0` is literally
`xor eax,eax; mov al, byte [ecx-0xf]; ret` — return one stored byte. And that
byte is set once, by the base sprite ctor `sprite_tile_ctor@0x552820`, from the **param** the
sprite factory `sprite_create@0x54f7e0(param,…)` already switched on to pick the class.
The param is the **`.let` header field at offset 4**. So the whole "object table
→ virtual dispatch → terrain type" chain collapses to *"read the number that was
sitting at byte 4 of the tile's `.let` file all along."*

The charm is the indirection: the engine builds a full sprite object per tile id
(`this+0x98` table), gives it a vtable with a getter, and dispatches through it —
purely so terrain (`sprite_tile_ctor@0x552820`), cliffs (`sprite_cliff_ctor@0x581650`), and trees
(`sprite_tree_ctor@0x582f20`, which just calls the terrain ctor) can **share** the getter by
inheritance. For the port it means the type code needs no live object at all:
`worldrender_tile_type(tile)` returns the param `parse_let` already kept. It also
quietly resolves what `save-load.md` had filed as "the next RE target before real
terrain can draw" — the answer was hiding in a field the `.let` parser was
already reading and discarding.

> 📍 `vtable[0x50]` = `sprite_tile_get_type@0x552ad0` (terrain vtable `0x673ec8+0x50`);
> base ctor `sprite_tile_ctor@0x552820`; factory `sprite_create@0x54f7e0`. Consumer `town_minimap_colour_cells@0x59ca00`.
> Port: `src/worldrender.c worldrender_tile_type`, `src/minimap.c`. See
> `findings/ingame-minimap.md` §pm36 + `save-load.md` (2026-06-03).

## 48. Retail darkens every palettized texel by a fixed `((v−1)·254)>>8` — a pure LUT with no found mechanism (yet)

While porting the detail-square parchment lip (`images/menuroll/AniRolleA.bmp`,
8-bit palettized, drawn keyed via `CAnimButton::Draw`), the asset matched
retail's on-screen band at maxAbs 3/channel — but **never exactly**. The error
is not noise: mapping every asset value v against retail's screen value across
the whole 260×15 band gives a **zero-ambiguity per-value LUT**, identical on R,
G and B: `v ∈ [6,129] → v−2`, `v ∈ [130,214] → v−3`. Brute-forcing the affine
family finds exactly `retail = ((v−1)·254)>>8` (equivalently
`((v−1)·127)>>7`): subtract one, then scale by 254/256. Every palettized value
the engine shows is ~1% darker than the palette it shipped.

No mechanism found yet: it is **not** 565/555 quantization (value-dependent
steps; the opaque 24-bit chrome BMPs match at meanAbs 0.00 with no LUT), not a
gamma curve (the fit fails), not a dest blend (the LUT is position-independent),
and the lip's draw sets constant-color to plain white (`this+0xe8 = −1`). The
prime suspect is the palette→ARGB conversion inside the SGL DLL's
palettized-texture upload — which lives in the runtime-generated ASSEG kernels
(see quirk #22's resolution), so the static decompile can't show it. The port
draws the raw palette (correct to ±3); if the upload transform is ever pinned
live, the LUT above is the acceptance test.

> 📍 Empirical LUT: retail `bbfmt-retail-1280 anchor_INGAME` rows 338–352 ×
> `runs/menuroll/images/menuroll/AniRolleA.bmp`. Draw: `0x4af4f0`
> (CAnimButton::Draw, ret 0x4af5e2). Loader: `tex_collection_load@0x4c58d0` (TEXCOL) →
> `load_memory_texture@0x4bca00` → `sgl_LoadMemoryTexture(name, 3)`. Port:
> `src/worldrender.c draw_detail_lip`. See `findings/ingame-ui-frame.md` §lip.

## 49. The money readout is an odometer — it rolls toward the live balance in `(10^k + 7)`-ish steps, so the value on screen depends on the *virtual clock*, not just the simulation

The top-bar money text isn't the player's balance — it's a **rolling counter**
chasing it. The GAMESCREEN0 view keeps a displayed value (`this+0x7c0`,
reformatted into the inline string buffer `this+0x123c` on a
`MoneyUpdateMS=60` cadence) that steps toward the true balance each update
instead of snapping. Live traces of the same new-game scenario
(`runs/topbar-text/trace1..5`, the pm43 `--text-trace` harness) show the
readout climbing `…29.291 → 29.398 → 29.505…` (+107/update) in real time, and
`10.007 → 20.014 → 21.021 → 22.028…` (+10.007 then +1.007/update) under
`--turbo` — digit-magnitude chunks, always carrying that odd `+7` tail.

The fun consequence: **what the money display says at a given engine frame is
a function of the virtual-clock rate.** The INGAME-entry frame of the
canonical comparison scenario reads `10.007` with turbo and `~29.398` without
— same seed, same input trace, same frame index, same simulation state. Two
pixel-identical captures must therefore match *harness flags*, not just RNG.
(This burned the pm43 session: three trace runs hunting a "start money
mismatch" that was really the odometer phase. The reset path
`ui_game_screen_reset_topbar@0x423720` snprintf's a plain `"%i"` with 0 — the German thousands-dots
live formatting + the roll stepper run elsewhere, unfound; not needed for the
static port.)

**RESOLVED (pm46) — the step rule, captured whole.** A full-roll trace
(`runs/moneyroll/`, 24 transitions to rest) pins it: every update adds
**the largest `10^k + 7` (k ≥ 0) that still fits the remaining gap** —
observed deltas 10 007, then 1 007 ×10, 107 ×7, 17 ×3, 8 ×2, landing
*exactly* on the 30 000 start balance (8 fits an 8-gap; a sub-8 tail never
occurs on this roll). So the odd `+7` isn't an increment artifact — it's
the *step quantum itself* (`10^k` plus seven), which makes the trailing
digits spin visibly while the magnitude digit walks. The port implements
exactly this (`src/worldrender.c money_odometer_step` + the thousands-dots
formatter), updating every 4 rendered frames (the 60 ms cadence quantized
to the session's 17 ms-per-label grid) — with it, the whole top bar
compares **0 px > 30 on every session label** (maxAbs 8 = 565-class).

> 📍 Strings + cadence: `[GAMESCREEN0] MoneyUpdateMS=60` (screenGame.ini);
> draw `ui_game_screen_draw@0x4285c0` → `gfx_font_draw@0x4c1780(dest, x, y, str, mode)`; reset
> `ui_game_screen_reset_topbar@0x423720` (`this+0x7c0`, `this+0x123c`). Traces:
> `runs/topbar-text/trace1` (real-time, 29.x) vs `trace5` (turbo, 10.007);
> the full roll `runs/moneyroll/text_trace.jsonl`.
> Port: `src/worldrender.c draw_topbar_text` (live odometer, pm46).
> See `findings/ingame-ui-frame.md` §top-bar text.

## 50. The hourglass IS the game clock — 31 static sand frames stepped by the screen tick, plus a 200 ms turn-over flip every game day

The top-bar hourglass looks like an idle sand-flow animation (30+ frames of
`frames_sanduhr/sanduhr00*.tga` ship in its TEXCOL), and the CAnimButton
class it instantiates has a perfectly good self-stepping animator
(quirk-adjacent: the coin next to it uses exactly that). The engine uses
**none of it**. A live `--animbtn-trace` of the idle new-game town (pm45,
`runs/animbtn2/`) shows the GAMESCREEN0 *tick* (ret `0x423fed`) driving the
widget as a **discrete game-time gauge**: every ~3740 virtual ms (~220
engine frames) it calls `PlayAnim(col 0, total 0ms, start k, repeat 0)` —
i.e. "set STATIC frame k" — with k marching 1, 2, … 31. After the last sand
frame it plays the only genuine animation it ever gets: `PlayAnim(col 1,
total 200ms, repeat 1)` (ret `0x423f97`) — a quick **turn-the-hourglass-over
flip** — then resumes static stepping from 1. One full cycle = exactly
**7048 engine frames ≈ 119.8 virtual seconds = one game day** (the same
boundary the top-bar date text advances on).

So "the hourglass is static in retail" (pm42b, from a 24-frame window) was
true but misleading: it's static *between game-time ticks*, the way a clock
hand is static between seconds. The port's frame-0 hourglass is exact for
any short-window comparison; a live port hourglass needs game time, not an
animator.

> 📍 Trace: `runs/animbtn2/animbtn_trace.jsonl` (PlayAnim setter
> `0x4af740`, stepper `0x4af600`, both Ghidra-gap fns); callers `0x423fed`
> (sand step + day flip at `0x423f97`) inside the GAMESCREEN0 tick. The
> coin's contrasting one-shot glint: `PlayAnim(col 0, 1500ms, repeat 1)`
> at town entry (ret `0x4240c9`) → 50 ms/frame, then parks at frame 0.
> See `findings/ingame-ui-frame.md` §CAnimButton.

## 51. The minimap "detail" is an authored painting MODULATE2X'd over flat terrain colors — and the engine reads its "RGB888" bytes in BGR order

The harbour-water mottle (and the ground texture) on the in-game minimap
looked for six sessions (pm29–pm47b) like it might be a live render, a
palette trick, or a depth field. It is none of those. The build
`town_minimap_build@0x59ceb0` runs **`colorize(0) → blit the per-town `.aim` painting →
colorize(1)`**, and the middle blit is a **D3D MODULATE2X** — `out =
2·src·dst/255` — of the (LUT-recolored) `.aim` over whatever flat
type-color the colorizer just laid down. So the displayed pixel is
`2 · LUT'd_aim · colorize_base / 255`: the **pattern** is the authored
painting, the **color** is the terrain type. The tell that cracked it was a
per-channel gain of **1.14 on blue** — a plain blit or alpha-over can only
darken; only a 2× modulate can brighten — and `1.14 = 2·146/255` named both
the `×2` and the base `(34,97,146)`. Verified to mean-abs **0.94** over
12 342 water px.

Two charming details fell out while pinning it:

- **The "RGB888" `.aim` is consumed B,G,R.** `built_R` correlates 0.965 with
  the file's *third* byte, not its first. The loader/blit treats the
  little-endian 24-bit texels as BGR, so the file's authored "red" lands on
  screen as blue and vice-versa. (Got it backwards for a session: decoding
  the file as RGB *and* vertical-flipping it — the orientation the file
  needs for a stand-alone *preview* — tanks the correlation to 0.12. The
  build neither swaps nor flips; it blits the raw bytes.)
- **The header dims are one byte off from where they were first read.** W/H/
  stride are u32 at `0x2f`/`0x33`/`0x37` (272/155/816), not the `0x2e`/`0x32`/
  `0x36` an earlier eyeball logged. The robust decode is `data_off = filelen
  − W·H·3` (= 59 here), which the port uses.

> 📍 Solved offline: `tools/analyze/aim_residual.py` vs the built-surface
> dump `runs/mmdisp/minimap_disp.bin`. Build `town_minimap_build@0x59ceb0`, colorizer
> `town_minimap_colour_cells@0x59ca00`, LUT ctor `town_minimap_ctor@0x59c200`, the blend-mode toggle
> `sgl_change_texture_flags@0x4bb220` (inferred = the MODULATE2X select). Port: `src/minimap.c`
> `overlay_aim`/`modulate_aim`. Full writeup:
> `findings/ingame-minimap.md` §"The `.aim` overlay pipeline — SOLVED".

## 52. A sim object's `+0x3fc` id is a first-free array slot (build-order, not a stable identity), and its `type` is a component class — buildings are composites, so the factory runs ~3× the root count

Two gotchas a sim-object port will trip on, both from the world-build creation
funnel (pm60; `findings/ingame-sim-objects.md`):

- **The `+0x3fc` object id is whatever slot was free when the object registered.**
  `creature_table_find_free_id@0x568a70` allocates the id by scanning the `CArray<object*>` (container @
  `scrollmap+0x3f8`, data ptr @ `+0x3fc`) for the **first `==0` slot from index
  1**. So an object's id is an *allocation artifact* = its position in build
  order, **not** a stable type/identity key. A fresh new-game town assigns
  landmarks+markers 1–7, then NPCs 8–27, then sibling-class buildings 28–68, then
  the rand-scattered filler 69–132 — purely because that's the order they
  register. Don't key a port off the id expecting it to mean anything; the
  *category* lives in the factory `type` (and the render vtable), not the id.
- **The factory `type` (0..36, switch @ `0x5584b4`) is the COMPONENT class, not
  a building.** A building is a **composite** of creature sub-parts, each made by
  the same factory but **never registered** into `+0x3fc`. So the factory fires
  far more than once per addressable object: a town-0 world-build is **401
  factory calls → 134 registered roots → 108 on-grid buildings**. `type 13`
  alone is 83 factory calls for **3** landmark roots (80 sub-parts); `type 18` is
  112 calls for **1** root. Register-rate — not factory-count — is what
  distinguishes a root (addressable, gets an id) from a sub-part.

> 📍 Funnel: `creature_create@0x557d10(type)` factory → `creature_table_find_free_id@0x568a70` id-alloc →
> `creature_table_register@0x568b20` register → `vtable[0x40]` add-to-map. Trace
> `runs/m3-create-funnel/` (`--sim-write-trace`). Full writeup:
> `findings/ingame-sim-objects.md` §"The creation funnel + the `+0x3fc`
> registrar".

## 53. A `.lcr` sprite's rotation count is always a power of two, and the file self-declares its factory class in its own `@0x04`

Two facts a creature-sprite (`.lcr`) port must bake in, from the `.lcr` parser
`creature_loader_load@0x558770` + leaf blit `creature_draw_sprite@0x559470` (pm61; `findings/ingame-sim-objects.md`
§"The `.lcr` format + the `anim` object"):

- **The rotation count (`@0x14` → `anim+0x14`) is always a power of two**
  (`{1,8,16,32}` across all 287 assets) — *because the blit selects the rotation
  slot with a bit-mask*, not a modulo: `rot = (orient*rotcount + 0x80)>>8 &
  (rotcount-1)`. A non-pow2 count would alias orientations onto the wrong frame
  bank with no error. So the loader, the asset pipeline, and any port that
  synthesizes a `.lcr` must keep it pow2; never `% rotcount`.
- **The `.lcr` carries its own factory `type` in `@0x04`** (== `anim+0x08`). The
  scene loader doesn't consult an external `type→file` table: it iterates
  `iso\lcr\files.lst`, reads `@0x04` from each file (`lcr_file_read_type@0x558d00` = `arc_Seek
  (+4); arc_Read(4)`), and feeds it straight to the **same** 37-case placement
  factory `creature_create@0x557d10`. The asset *is* the type declaration — which is why 287
  files collapse onto 35 classes (`type 18`=111 files, `type 13`=100), and why
  there's no separate manifest to port.

## 54. In-game building tiles anchor one half-row BELOW the veg tiles in the same object pass

The object pass `town_view_draw_objects@0x591440` draws two tile classes over the layer-1 (`c30c`)
grid with the **same** iso transform but **different** vertical anchors:

- the `.let` **vegetation** tiles (trees/bushes, `sprite_tile_draw_ground@0x552900`) bottom-anchor at
  the cell top: `dst_y = sy − h`;
- the `module_stadtkarte` **building** tiles (`8bit_rathaus`/`mauer`/docks,
  `sprite_building_draw@0x552c90` ret `0x552d54` / `sprite_def_draw@0x551c80` ret `0x551ce2`) anchor **one
  half-tile (HALF_H = 11px) lower**: `dst_y = sy − h + 11`.

So two cells at the *same* `(row, col)` — a tree in layer-1 and a building tile —
land 11px apart vertically, even though both come from the same grid and the same
transform. Recovered by brute-forcing the leaf-blit→cell anchor (202/202 on-grid
hits at `base_y = dy + h − 11`, then 280/280 forward dst exact;
`findings/ingame-sim-objects.md` §pm64). A port that reuses the veg `blit_cell`
verbatim for buildings draws the whole city 11px too high. The horizontal anchor
also differs: buildings flip the wide right-strip by `+w` per a captured per-sub
`flip` flag, where the `.let` path uses the `subA` threshold.

## 55. The SGL's blit dispatch case is a pure function of 4 globals/fields — readable statically, unsafe to hook live in retail

`ddraw_Dll.dll`'s non-stretch blit dispatch (`0x5014050`, `jmp [eax*4 +
0x501449c]` at `+0x14219`) picks its kernel from exactly four inputs, checked
in this priority order — no others, and notably **not** the full `+0x34` flags
dword, only specific bits of it:

1. a global blend-mode byte (`+0x8d085`) — only `==1` proceeds to (2); other
   values take fixed-offset branches or a default;
2. the bound source's `+0x34` flags, tested ONLY against masks `7`, `3`,
   `0x8000`, `1` in that order (first match wins) — bits 4–14 and ≥16 are
   never read, so two surfaces can have very different flags dwords and still
   take the identical branch;
3. `sgl_GetConstantColor()`'s return value, specifically whether it's `-1`
   (opaque white / identity);
4. whether the global active-palette pointer (`+0x8d034`) is non-null — adds
   `+11` unconditionally in a shared epilogue all branches funnel through.

Land's confirmed-faithful terrain case is 12 = `branch(flags&7==7)` base 1
(`ConstantColor==-1`) `+11` (palette active). This is **readable from a static
disassembly** (`r2 -q -c 'af @ 0x05014050; pdf @ 0x05014050' ddraw_Dll.dll`) —
useful for comparing whether two different blit call sites take the same
kernel without needing to capture `eax` live. **Do not `Interceptor.attach`
the dispatch jmp itself (`+0x14219`) against retail** to read `eax` directly —
the identical hook is proven safe against the port (`blit_source_probe.py`,
same byte-identical DLL file) but **reliably crashes retail** (process-
terminated within about one frame of the attach actually being exercised,
independent of when in the run it's installed). Root cause not pinned; static
reads of the four inputs above answer the same question with no live-hook
risk (`findings/water-desaturation.md` §pm73).

## 56. There's an undocumented per-frame CPU relief-shading pass over the whole in-game screen — but it's channel-symmetric (luminance only, no hue shift)

`Patrician3.exe`'s in-game render dispatcher (the function whose body spans
`~0x5889e7`–`0x588b17`, called every frame post-`INGAME`) does, after the
object/NPC passes: `LockTexture(-4 /* screen */, &rect, mode=3)`; if it
succeeds, calls `water_ripple_apply_to_surface@0x59e8e0` (decompiled at
`docs/decompiled/by-address/59e8e0.c`) before unlocking. That function
rewrites the locked screen **in place**: for each cell of a terrain-height-
like array (`*(this+0x2c)` entries from `this+0x36`), it computes a slope
delta `iVar8 = height[next] − height[cur]`, looks up the corresponding screen
pixel via two projection LUTs, and overwrites all three of its R/G/B bytes as
`clamp(channel − iVar8, 0, 255)` — i.e. a per-pixel ambient/relief darken-or-
brighten pass driven by terrain slope, running once per frame over the whole
viewport.

**The clamp table (`g_ripple_clamp@0x6e52c7`) carries no color information** — its ctor
(`water_ripple_ctor@0x59d940`) fills it `table[i]=i` for `i<256`, `table[i]=0xff` for
`256<=i<512`: a plain saturating `clamp(x,0,255)`, reused completely
unrelated elsewhere (a single-channel terrain-smoothing pass). Crucially the
**same** `iVar8` is subtracted from R, G, and B identically — so this pass can
only change brightness, never hue. Found while hunting the water-teal bug
(`findings/water-desaturation.md` §pm73) and ruled out as that bug's cause
for exactly this reason (gray, R≈G≈B, can't become teal, G,B≫R, via a
channel-symmetric transform) — but it's a real, previously-undocumented
engine behavior worth knowing about for any future general lighting/relief-
shading parity work.

## 57. The game-world tick is a plain `__thiscall` on a fixed-address struct, dispatched through a generic "Operation" queue — not a vtable call

`GAME_WORLD` (community-known VA `0x006DE4A0`, cross-referenced against the
vendored `/opt/src/ref/p3-lib` Rust modding library) is not a heap object
reached via a stored pointer — it's a fixed-address struct, and the engine
loads that address as a **literal immediate** (`mov ecx, 0x6de4a0`) directly
into `ECX` before a plain non-virtual call. No vtable indirection is
involved anywhere in the chain, contrary to the `vtable[0x14]`/
scene-transition-chain theory the 2026-05-29 subsystem survey guessed at
(quirk #16).

The tick dispatcher is `game_world_advance@0x530e80` (`this=GAME_WORLD`,
`__thiscall(param_1: target_tick, param_2: session_gate)`): a frame-rate-
independent catch-up loop (`while (GAME_WORLD.tick < param_1) { ... }`,
`GAME_WORLD.tick` = the `u32` at `+0x14`) that can advance multiple ticks in
one call. It has **exactly one caller in the whole binary** —
`session_drain_ops@0x546870`, a generic per-slot "process one queued Operation" dispatcher
called from 23 sites — where "advance the tick" is just **operation type
`0xC4`** among several (`0xC1`-`0xC6`+), the same generic queueable-Operation
mechanism `p3-lib` shows also carries ship-docked/convoy-docked/repair-
complete notifications. `TICKS_PER_DAY=256` (case `tick&0xff==0`) and
`TICKS_PER_WEEK=1792` (`7*256`, nested inside the day case) are both live in
the dispatch table, alongside three other per-N-tick staggered slot
handlers (cases 1/3/4/6/7) and five *every*-tick calls (including
`battle_mgr_tick@0x6127c0`, independently confirmed as `p3-lib`'s hooked "Class11 tick"
— same instruction, found from scratch by a completely different RE
effort). Live-watched in retail: `GAME_WORLD+0x14` climbs a clean +1 every
~55 engine frames, monotonically, from the instant `INGAME` is entered.

Full mechanism, byte-level disassembly, and live-capture recipe:
`findings/game-world-tick.md`. The real-time→tick conversion itself
(who enqueues `0xC4` and how) is quirk #58.

## 58. The sim clock is a fixed-timestep accumulator with remainder carry and a per-speed clamped catch-up cap

The tick-advance `Operation` (quirk #57, type `0xC4`) is self-enqueued once
per frame by `session_pace_world@0x546620` (`this=STATIC_OPERATIONS`, VA `0x006DF2F0` —
exactly `p3-lib`'s `STATIC_OPERATIONS_ADDRESS`), called from
`session_drain_ops@0x546870`'s own entry (the same "Operation" pump quirk #57 documents),
which is itself chained off the main loop: `ui_player_list_tick@0x402390`
(`ecx=0x6dd7a0; call ships_frame@0x504900` then `ecx=0x6df2f0; call session_drain_ops@0x546870`)
tail-jumps straight into `ui_screen_tick@0x4b6e80`, a function
`findings/menu-render-callgraph.md` already confirms is a direct child of
`main_loop_body` (`main_loop_body@0x4b8a40`).

`session_pace_world@0x546620`'s math is a textbook fixed-timestep accumulator:

```
elapsed_ms   = now_ms(g_total_ms@0x6dccf8) − checkpoint_ms(STATIC_OPERATIONS+0x938)
ms_per_tick  = mode==0 ? STATIC_OPERATIONS+0x8d4
             : mode==1 ? STATIC_OPERATIONS+0x8d8
             : 0xd2f (3375, fixed)                    // mode = STATIC_OPERATIONS+0x92c
ticks_due    = min(elapsed_ms / ms_per_tick, cap)      // cap = 8 / 256 / 1 respectively
checkpoint_ms' = now_ms − (elapsed_ms % ms_per_tick)   // remainder CARRIED FORWARD, not discarded
if ticks_due > 0: enqueue(type=0xC4, target=GAME_WORLD.tick + ticks_due, gate=0)
```

Two details a naive port would get wrong: (1) the **remainder carry** —
`checkpoint_ms` is set to `now − remainder`, not `now`, so leftover
fractional-tick time isn't discarded each frame (dropping this would make
the sim clock drift slow relative to real time, worse at low frame rates);
(2) the **per-mode catch-up cap** — at most 8 (mode 0) / 256 (mode 1) / 1
(other) ticks are applied from a single frame's elapsed time, however large
(dropping this would let a long stall/debugger-pause/loading-hitch fire a
huge simulation jump in one frame instead of spreading it across several).
A separate mode (`STATIC_OPERATIONS+0x928 == 1`) skips the accumulator
entirely and one-shot-enqueues exactly `+0x100` (256 = `TICKS_PER_DAY`)
ticks — a "jump one whole day" operation, presumably a UI action.

**Exact constants, live-confirmed (pm77):** mode 0's `ms_per_tick`
(`STATIC_OPERATIONS+0x8d4`) is a constant **468 ms/tick** (menu through 45s
of in-game free-run, unchanging) — cross-checked directly against the
measured tick cadence (`GAME_WORLD.tick` delta ÷ accumulator-checkpoint
delta = `144612/309 = 468.03`, dead-on). Mode 1's (`+0x8d8`) reads **25
ms/tick pre-game, 2 ms/tick once `INGAME`** — i.e. an extremely fast
"fast-forward" pace, not a modest speed bump, capped at 256 ticks/call (a
whole day per accumulator pass). `STATIC_OPERATIONS+0x914` (master
ticking-enabled) is `0` through the whole menu phase and flips to `1` at
the exact frame `INGAME` is entered. `+0x93c` (operation-in-flight) was
never observed nonzero — the enqueue→dispatch round trip is synchronous,
same-frame.

**`0x6dfc1c` (the "gate" `game_world_advance@0x530e80` checks) IS
`STATIC_OPERATIONS+0x92c`** — `0x6df2f0 + 0x92c = 0x6dfc1c` exactly. So the
catch-up loop's `param_2` isn't a generic session token, it's literally
"the speed mode this catch-up run requires" — each run self-aborts if the
speed mode changes mid-catch-up.

> 📍 `findings/game-world-tick.md` §"The real-time→tick conversion". Open:
> which UI control sets `+0x92c`/`+0x928`.

## 59. `session_pace_world@0x546620` also drives an unrelated "AUTO" heartbeat through the same enqueue call — and the tick catch-up loop's treasury clamp does NOT run on an aborted catch-up

Porting quirks #57/#58 (`src/worldtick.c`, this session) meant re-reading
`session_pace_world@0x546620` and `game_world_advance@0x530e80` at the byte level rather than trusting the
prose summary, and two things fell out that hadn't been written down yet.

**The treasury clamp is success-only, not "either exit."** `game_world_advance@0x530e80`'s
loop is `while (target <= tick) { ...clamp...; return; } if (gate mismatch)
break; ...advance...` — the clamp block sits *inside* the "reached target"
arm. The abort path (`break`) jumps straight to a bare `return` **outside**
that arm, skipping the clamp entirely. An earlier write-up of this function
said the clamp ran "on loop exit (target reached OR aborted)" — wrong, and
now corrected in `findings/game-world-tick.md` and `src/worldtick.h`'s
port. Concretely: cancel a fast-forward catch-up mid-run (see below) and
any economy record sitting above the 999,999,999 ceiling stays above it
until the *next* catch-up run happens to finish uninterrupted.

**`session_pace_world@0x546620` isn't only a tick accumulator.** Bracketing the whole
function are two unconditional-ish calls — `battle_mgr_frame@0x612db0()` (fired if
`+0x928!=0` at the very top, before even the `+0x914` ticking-enabled gate
is checked, and again at the tail of the continuous-mode branch) and
`op_init@0x535740()` (fired once, right after the `+0x914` gate passes) — plus,
inside both the one-day-mode and continuous-mode branches, a **second,
independent enqueue**: operation type `0xC2`, target field hard-coded to
the literal dword `0x4f545541`, which decoded as little-endian ASCII bytes
spells **"AUTO"**. It's gated by its own deadline pair (`+0x940` next-fire
time, `+0x944` interval, both untouched by the tick logic) plus a shared
"is there room" counter at `+0x56` and a `+0x2c`-adjacent flags byte (bit
`0x10` of `+0x0`, and excluded outright when `speed_mode==2`). Best read as
a periodic engine heartbeat (autosave nudge? idle/AFK detector? — the name
is the only hint so far) that happens to ride the exact same per-frame call
as the tick accumulator, not part of the tick mechanism itself.

**`+0x56` turned out to be load-bearing for the *real* tick enqueue too,
not just the AUTO side effect** — it gates the `0xC4` enqueue itself
(`< 0x34` in one-day mode, `< 0x33` in continuous mode: two slightly
different headroom reservations against what's almost certainly one shared
bounded pending-operations array). That's a **retail Operation-queue
capacity guard**, meaningless once the queue itself isn't ported — this
port's "enqueue" is a direct function call, which can't overflow an array
that doesn't exist, so it always succeeds. Deliberately not modeled; see
`src/worldtick.h`'s boundary note.

None of this blocks the tick port — `src/worldtick.c` ports exactly the
elapsed_ms → ticks_due conversion and the catch-up loop, and treats the
AUTO heartbeat, `battle_mgr_frame@0x612db0`/`op_init@0x535740`, `+0x56`, and the `+0x2c`
network-authority gate (single-player only, for now) as explicitly out of
scope rather than silently dropped.

> 📍 `docs/decompiled/by-address/{530e80,546620}.c` (byte-level, this
> session). Port: `src/worldtick.{c,h}`. `findings/game-world-tick.md`
> §"Port plan" now reflects the corrected clamp behavior.

## 60. The game-world tick "epoch" isn't an engine constant at all — it's the Single-Game settings dialog's STARTJAHR default (1345), read from `P2.cfg` with a hardcoded fallback

pm75-77 measured `GAME_WORLD+0x14` (the tick) starting at ~125.7M on a
fresh new game and left its meaning open — the number is far too large to
be "ticks since this game started," so it reads as *some* kind of absolute
calendar counter, but nothing in the tick machinery itself (`session_pace_world@0x546620`,
`game_world_advance@0x530e80`) sets or explains that starting value; both only advance an
already-nonzero `tick`.

The seed turns out to live somewhere totally unrelated to the tick
functions: the Single-Game "Game settings" sub-screen (scene 3,
`findings/subscreen-newgame.md`) has a **STARTJAHR** ("start year") field,
and its dialog-init function (`ui_new_game_load@0x497130`) loads it with

```
GetPrivateProfileIntA("SPIELEINSTELLUNGEN", "STARTJAHR", 0x541, "P2.cfg")
```

`0x541` = **1345 decimal** — the fallback used whenever `P2.cfg` has no
`STARTJAHR` key (a fresh/never-configured install). The value is then
clamped to `[1300,1400]` and rounded to a multiple of 5 (both no-ops at
1345, so a fresh install's default passes straight through). This is an
ordinary **INI-persisted UI setting**, not a fixed engine/campaign
constant — the "epoch" only *looks* fixed because every capture so far
used a from-scratch `P2.cfg` and never touched the STARTJAHR arrows.

Confirmed live, not just statically: `GAME_WORLD+0x0` (a packed
day|month|year "clock" field distinct from the `+0x14` tick counter) reads
exactly `0x0541060c` = **"12 July 1345"** at the `INGAME` frame
(`runs/m3-tick-watch2/watch.jsonl`) — matching a wholly separate session's
independently-captured top-bar screenshot text, **"12.Jul 1345"**
(`findings/ingame-ui-frame.md` pm43), and matching `tick=125725958`'s own
exact decomposition `1345*93440 + 192*256 + 6`. Three independent
readings — a hardcoded fallback constant, a live packed-date field, and an
unrelated session's UI screenshot — agree on the same year with zero
discrepancy.

The **day-of-year** (12 July / day 192) isn't a settings-dialog field —
only the year is user-facing — so it's presumably a separate fixed
scenario-template constant; unlike the year, its source function is still
unfound (low priority — one fixed number, empirically known already).

> 📍 `docs/decompiled/all.c:76070` (`ui_new_game_load@0x497130`) and `:77789`
> (`ui_new_game_save_config@0x499be0`, the save-side confirming the field name). Full
> derivation + the port consequence: `findings/game-world-tick.md`
> §"The new-game epoch, RESOLVED". Port: `src/worldtick.h`
> `GAMEWORLD_NEWGAME_TICK`, wired live in `src/main.c`
> (`enter_ingame_from_subscreen` + `main_loop_body`).

## 61. `GAME_WORLD`'s "count_a"/"econ_records" fields (`+0xa`/`+0x78`) are the merchant count and merchants array — confirmed by an exact offset+stride match against an independent RE project

Investigating `stats_daily@0x54de90` (the tick catch-up loop's case-0 once-per-day
callee, `worldtick_hooks_t::fn_0054de90`, still `NULL` in the port) to give
it a semantic identity turned up a clean, cheap confirmation of two
previously-placeholder `GAME_WORLD` fields. `stats_daily@0x54de90` walks
`GAME_WORLD+0xa` (a count) down to 0, indexing records via a 24-byte
helper:

```c
int merchant_at@0x5303c0(int param_1) { return param_1 * 0x650 + *(int *)(in_ECX + 0x78); }
```

i.e. `index*0x650 + *(GAME_WORLD+0x78)`. `p3-lib`'s `game_world.rs`
(vendored independently at `/opt/src/ref/p3-lib`, already cross-referenced
for quirks #57/#58) has:

```rust
pub unsafe fn get_merchant(&self, index: u16) -> MerchantPtr {
    let base_address: u32 = self.get(0x78);
    MerchantPtr::new(base_address + index as u32 * MERCHANT_SIZE)
}
```

`MERCHANT_SIZE = 0x650` (`p3-api/src/merchant.rs`). Same offset (`+0x78`),
same stride, independently arrived at by a different RE effort — as clean
a confirmation as quirk #58's `STATIC_OPERATIONS_ADDRESS` cross-reference
was. `GAME_WORLD+0xa` is the **merchant count**, `+0x78` is a pointer to
the **merchants array** (each record `0x650` bytes). The tick catch-up
loop's exit-time clamp (each record's first dword capped at 999,999,999,
`src/worldtick.c`) is therefore almost certainly a per-merchant cash/
treasury ceiling — though `p3-lib` doesn't itself name offset `+0x0` of a
merchant record, so that specific field stays an inference.

Renamed throughout the port: `gameworld_t`'s `count_a`/`econ_records` →
`merchant_count`/`merchants`, `GAMEWORLD_ECON_STRIDE` →
`GAMEWORLD_MERCHANT_STRIDE` (mechanical rename, no behavior change —
`src/worldtick.{c,h}`, `tests/test_worldtick.c`).

`stats_daily@0x54de90` itself (733 bytes) shapes out, at a decompile-only read, as
a daily per-merchant AI/economy-record refresh (allocate+link an 8976-byte
context per merchant not yet cached, then step every cached merchant once)
plus month/year/weekday-gated small-record queueing (plausibly feeding the
in-game logbook/letters system) — see `findings/game-world-tick.md`
§"`stats_daily@0x54de90`" for the full read. Not fully byte-verified and
deliberately not ported: its own four mid-size callees are still black
boxes, and the port has no merchant data model to drive it regardless.

> 📍 `docs/decompiled/by-address/54de90.c`; `docs/decompiled/all.c` for
> `merchant_at@0x5303c0` (`:171440`), `0x64f7b9` (`:331777`, generic malloc
> wrapper), `stats_town_node_init@0x54d010` (`:191691`, trivial 3-dword zeroing ctor).
> `/opt/src/ref/p3-lib/p3-api/src/{game_world,merchant}.rs`. Port:
> `src/worldtick.{c,h}` field rename. Full derivation:
> `findings/game-world-tick.md` §"`stats_daily@0x54de90` — the daily merchant
> walk, and `+0xa`/`+0x78` confirmed as the merchant array".

## 62. The in-game top-bar date was a hardcoded string because the tick wasn't running yet — the retail formula is one small function plus two flat data tables, now ported and live

`stats_daily@0x54de90`'s case-0 sibling, `calendar_update_date@0x5310d0` (142 bytes — the tick catch-up
loop's *other* once-per-day callee, called right before it), is the function
that recomputes `GAME_WORLD`'s packed "clock" field (`+0x0`: day | month<<8 |
year<<16) and `clockword` (`+0x4`: day-of-year) from the raw `tick` (`+0x14`).
Both immediates it uses are literal in the disassembly: `tick / 0x16d00`
(0x16d00 = 93440 = `TICKS_PER_YEAR`) for the year, `(tick>>8) % 0x16d`
(0x16d = 365) for the day-of-year. The month/day-of-month fall out of a
lookup against a 13-entry cumulative-days table, retail `k_month_first_day@0x672d78` —
live-dumped via r2 (`px`/`pxw`, no analysis needed, it's flat `.rdata`):
`{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365}`. That table
being exactly the standard Gregorian month lengths with **no leap-year
entry** confirms something `TICKS_PER_YEAR`'s value already implied
(`93440 == 365*256` exactly, never `366*256`): **this calendar has no leap
years — every year is exactly 365 days.** The month-name table (retail
`0x6c0d04`, a 12-pointer array into a packed `"Jan\0Feb\0Mar\0…Dec\0"`
blob, 4 bytes/entry, also live-dumped) closes the loop: index 6 → `"Jul"`,
matching the packed clock's month byte at the live-captured new-game tick
exactly.

This was a nice, cheap two-for-one: reading one small function (plus two
data dumps, no other functions needed) both gave `stats_daily@0x54de90` a rest-of-
the-day-boundary neighbor worth naming AND resolved why `worldrender.c`'s
top-bar date was `static const char TOPBAR_DATE[] = "12.Jul 1345"` — a
value hardcoded at M2 because nothing ticked yet and the live formula
"becomes relevant only when sessions span a day boundary" (a boundary no
capture window would ever reach). With M3's tick now running (quirks
#60/pm79) and this formula found, the hardcode is gone: `worldrender_draw()`
takes `tick` and formats the date live via `gameworld_date_from_tick()`
(`src/worldtick.{c,h}`) + `topbar_fmt_date()`/`TOPBAR_MONTH_ABBREV`
(`src/worldrender.c`). Reproduces the exact same `"12.Jul 1345"` at the
new-game tick (host-tested + live-verified via both `--render-town` and the
live Start→INGAME path, no regression, pushed to the llm-feed) and now
genuinely advances as ticks accumulate, instead of being frozen forever.

> 📍 `docs/decompiled/all.c` around the `calendar_update_date@0x5310d0` entry (disassembly
> read, not a fresh decompile export). Port: `src/worldtick.{c,h}
> gameworld_date_from_tick`, `src/worldrender.c topbar_fmt_date` +
> `TOPBAR_MONTH_ABBREV`. Full derivation: `findings/game-world-tick.md`
> §"`calendar_update_date@0x5310d0`"; UI-side history: `findings/ingame-ui-frame.md`
> "Money/date formatting".

## 63. Ghidra silently drops `this`-pointer setups for thiscall callees it can't attribute — and reading the real asm turned a "quick look" into the widest `GAME_WORLD` field confirmation yet

`game_world_daily_economy@0x5315c0` (274 bytes, `calendar_update_date@0x5310d0`'s case-0 sibling on the other
side) decompiles in Ghidra as four calls that all take **zero arguments**:
`town_monthly_update@0x52a020(); office_daily_wages@0x500820(); office_weekly@0x5006f0(); town_ledger_add@0x529f90(arg, 1);`.
That's wrong in the most misleading possible way for a `__thiscall`: Ghidra
elided the `mov ecx, ...` immediately before each `call`, so the decompile
reads as four parameterless calls when every one of them is actually a
method call on a specific record pointer. A byte-level r2 read
(`r2 -q -c 'af @ 0x5315c0; pdf @ 0x5315c0' vendor/original/Patrician3.exe`)
recovers all four receivers, and they turn out to walk two arrays through
`GAME_WORLD` that hadn't been named in this port before:

- Gated on day-of-month==1 (the packed clock's day byte, `GAME_WORLD+0x0`):
  for each of `GAME_WORLD+0x10` towns (array at `+0x68`, stride `0x9f8`),
  call `town_monthly_update@0x52a020(town)` — a monthly per-town step.
- Unconditionally, every day: for each town, walk a linked list of that
  town's offices — starting at `town+0x784`, through an array at
  `GAME_WORLD+0x74` (stride `0x44c`), following each office's `+0x2ca`
  "next" field, terminated at the sentinel `GAME_WORLD+0x8` — calling
  `office_daily_wages@0x500820(office)` daily and, if `is_new_week`, also
  `office_weekly@0x5006f0(office)`. Once per town on a new week, also
  `town_ledger_add@0x529f90(town, weighted_avg, 1)`, where `weighted_avg` is a 3:2:1
  recency-weighted average of `town+0x2d8/+0x2dc/+0x2e0` scaled by a byte
  weight at `town+0x6f8` (plausibly population or price-trend smoothing —
  not independently named, so not a confirmed identity, just a plausible
  read).

**Every offset this touches matches `p3-lib` exactly** — `game_world.rs`
(`/opt/src/ref/p3-lib`, already cross-referenced for quirks #57/#58/#61):

```rust
pub fn get_offices_count(&self) -> u16 { unsafe { self.get(0x08) } }
pub unsafe fn get_towns_count(&self) -> u16 { self.get(0x10) }
pub fn get_town(&self, town_index: u8) -> TownPtr {
    let towns_address: u32 = unsafe { self.get(0x68) };       // TOWN_SIZE = 0x9F8
    TownPtr::new(towns_address + town_index as u32 * TOWN_SIZE)
}
pub fn get_office(&self, office_index: u16) -> OfficePtr {
    let base_address: u32 = unsafe { self.get(0x74) };        // OFFICE_SIZE = 0x44C
    OfficePtr::new(base_address + office_index as u32 * OFFICE_SIZE)
}
```

— plus `TownPtr::get_first_office_index()` (`+0x784`) and
`OfficePtr::get_next_office_in_town_index()` (`+0x2ca`), both exact
matches for the linked-list head/next fields the disassembly reads. Two
of these resolve open ambiguities this port had already flagged:
`GAME_WORLD+0x68` is independently *also* `findings/save-load.md`'s
`0x6de508` (`0x006DE4A0+0x68`, "towns array, stride `0x9f8`",
found by the unrelated save/load RE effort — a third independent source
on the same field), and `GAME_WORLD+0x18` — previously flagged as an open
"offices/towns?" ambiguity — is p3-lib's `get_raw_town_ids()`, a 40-entry
**inline** `TownId` array, not a pointer at all.

**Resolves the `entity_count`/`town_count` naming discrepancy** flagged
since the pm75-77 struct-layout work: `p3-api` types `GAME_WORLD+0x10` as
`u16` (`towns_count`) while this port's disassembly read uses the full
`u32` — both agree on *what* it counts, though: towns, not a generic
"entity". Renamed throughout the port: `gameworld_t.entity_count` →
`.town_count` (mirrors quirk #61's `count_a`→`merchant_count` precedent),
plus new inert fields for the newly-confirmed arrays: `.offices_count`
(`+0x8`), `.towns` (`+0x68`), `.offices` (`+0x74`) — `src/worldtick.{c,h}`,
`tests/test_worldtick.c`. Mechanical rename/addition, no behavior change;
all three stay NULL/zero, same "no subsystem populates this yet" boundary
`merchants`/`merchant_count` have had since quirk #61.

`game_world_daily_economy@0x5315c0` itself is deliberately **not ported**: its four callees
(`town_monthly_update@0x52a020` 123B, `office_daily_wages@0x500820` 152B, `office_weekly@0x5006f0` 174B,
`town_ledger_add@0x529f90` 133B) are still black boxes beyond their receiver, and — as
with `stats_daily@0x54de90`'s merchants — the port has no runtime town/office data
model at all (`src/town.c`/`townrec.c` are the unrelated *static* map-load
records). `worldtick_hooks_t::fn_005315c0` stays a `NULL` hook.

> 📍 `docs/decompiled/by-address/5315c0.c` (Ghidra decompile, shows the
> elided-receiver calls); this session's r2 disassembly (byte-level,
> resolves them). `/opt/src/ref/p3-lib/p3-api/src/{game_world,town/mod,
> data/office}.rs`. Port: `src/worldtick.{c,h}` field rename+additions.
> Full derivation: `findings/game-world-tick.md`
> §"`game_world_daily_economy@0x5315c0` — monthly per-town + daily/weekly per-office tick
> callee".

## 64. The fourth and last case-0 tick callee tracks 8 merchants' office presence per town, cross-confirming the offices array a second way

`presence_daily@0x535450` (466 bytes, `this = GAME_WORLD+0xe8`, the fourth and last
once-per-day tick callee — after `calendar_update_date@0x5310d0`/`game_world_daily_economy@0x5315c0`/
`stats_daily@0x54de90`) closes out the case-0 quartet. Unlike `game_world_daily_economy@0x5315c0`,
Ghidra's decompile here isn't misleading (its two callees are into
already-familiar territory), but a byte-level r2 read still paid off: two
self-consistent structures, and a second, independent confirmation of
quirk #63's offices array.

**A 40-town × 16-day rolling history, sized so its own boundary proves
itself.** For each of `town_count` towns, a raw dword from `town+0x2c8`
(not independently named by `p3-lib`) gets copied into a 16-slot ring
buffer — one buffer per town, indexed by `(tick>>8)&0xf` (day-count mod
16) — with a bit-sanitize first (clear bit `0x20000` if bits `0x7c0000`
read `>= 0x600000` unsigned). Each town's buffer is `0x40` bytes; laid out
back to back for up to 40 towns (`GAME_WORLD+0x18`'s inline `TownId[40]`,
quirk #63), that's exactly `40 * 0x40 = 0xa00` bytes — which is precisely
where the next structure starts. The block's own size independently
confirms the "40 towns max" figure a third time (joining the inline array
itself and, below, an allocation size).

**An 8-slot merchant office-presence tracker, right after it.** Two
parallel 8-entry arrays at `+0xa00` (a tracked merchant's index, `0xff` =
empty) and `+0xa08` (8 pointers to per-slot 40-byte buffers). Once a day,
per active tracked merchant (`merchant+8 == 0`, the same flag
`stats_daily@0x54de90` reads): increment *every* town's byte in that merchant's
buffer by 1, then walk the merchant's own offices (`merchant+0xc` = first
office index, chained via each office's `+0x2c8` =
`get_next_office_of_merchant_index()` — already an exact `p3-lib` match in
quirk #63, now confirmed again from an unrelated call site) and **zero**
the buffer byte at each office's own town index (`office+0x2c6`, not named
by `p3-lib` but the only reading that makes the logic coherent). Net
effect: a per-(merchant, town) counter of consecutive days with no office
there, reset the instant one reopens. Inactive merchants get their slot
freed (`0x64f7e2`, an 11-byte wrapper around the CRT `free()`, pairing
with `stats_daily@0x54de90`'s already-cited malloc wrapper); a final pass assigns
free slots to any active-but-untracked merchant, seeding a fresh buffer
with the byte value 15 (not 0) — a deliberate baseline the unread
`presence_decay_town@0x535630` presumably compares against.

**`office_at@0x530400` (40 bytes) is `GAME_WORLD`'s offices accessor, confirmed
a second way:**

```c
int office_at@0x530400(int office_index) {   // this = GAME_WORLD
    if ((ushort)office_index >= *(ushort *)(this + 8))    // offices_count, +0x8
        return 0;
    return office_index * 0x44c + *(int *)(this + 0x74);  // offices array, +0x74
}
```

Same offsets, same `0x44c` stride quirk #63 already matched against
`p3-lib`'s `get_office()` — this time from `presence_daily@0x535450`'s independent
call site, not `game_world_daily_economy@0x5315c0`'s. A bounds-checked sibling of the unchecked
`merchant_at@0x5303c0` merchant accessor.

The 8-merchant cap lines up with Patrician 3's known max player/AI-
competitor roster — plausible context for why office-presence tracking
would bother with only 8 merchants out of a potentially larger NPC
population, though `p3-lib` doesn't independently confirm the connection.

Not ported: same boundary as quirks #61/#63 — the port has no merchant/
town/office runtime data model, and unlike those two, nothing here
resolves an existing ambiguous port field, so there's no rename to make
either. `worldtick_hooks_t::fn_00535450` stays a `NULL` hook.

> 📍 `docs/decompiled/by-address/{535450,530400}.c`; `docs/decompiled/
> all.c` for `0x64f7e2`/`0x64f7b9` (already cited quirk #61).
> This session's r2 disassembly of both `0x535450` and `0x530400`.
> `/opt/src/ref/p3-lib/p3-api/src/data/office.rs`. Full derivation:
> `findings/game-world-tick.md` §"`presence_daily@0x535450`".

## 65. `presence_decay_town@0x535630` resolves its own "why 15" mystery — it's a saturation ceiling, fed by a newly-found inter-town byte matrix at `GAME_WORLD+0x6c`

`presence_decay_town@0x535630` (97 bytes) is `presence_daily@0x535450`'s (quirk #64) merchant-tracker
post-processing callee — the one pm83 left unread, flagging the "why 15,
not 0" fresh-buffer baseline as an open mystery. It answers its own
question: 15 (`0xf`) is the exact ceiling this function clamps every
per-town "days without an office" byte to, so seeding a fresh buffer at
15 just starts it pre-saturated — no "just started tracking" special case
needed anywhere else.

Byte-level r2 confirms it takes exactly one argument (`ret 4`, the
per-slot buffer pointer) — no `this`; it reads `GAME_WORLD` fields
through the same fixed-address globals `presence_daily@0x535450` uses
(`0x6de4b0` == `GAME_WORLD+0x10`, `town_count`), not through a passed
pointer. The "second register argument" pm83's write-up flagged at the
call site is `this` reloaded into `ecx` right before the `call` — but
`presence_decay_town@0x535630`'s first instruction clobbers `ecx` immediately, so that
load is provably dead. The *real* second read of that same stack slot
happens right *after* the call (`mov edi,[esp+0x10]`), restoring `edi`
(temporarily repurposed as a raw buffer pointer inside the caller's own
active-merchant branch) back to `this` for the caller's next loop
iteration — a red herring, now closed.

For each town `A` where the buffer reads 0 (the merchant currently has an
office there, per `presence_daily@0x535450`'s zero-on-presence write), the function
scans every town `B` and calls `town_distance@0x531b70(A, B)` — a new
`__thiscall(GAME_WORLD, town_a, town_b)` accessor that bounds-checks both
indices against `town_count` and returns a byte from
`*(GAME_WORLD+0x6c)`, a `town_count`×`town_count` row-major matrix
(`matrix[A*town_count+B]`) — **not previously named anywhere in this
port or in `p3-lib`**. The byte decays to a 1-16 bucket (`(byte>>4)+1`)
and, if smaller than `B`'s current counter, overwrites it — i.e. a town
close enough to a real office (by whatever metric `+0x6c` encodes; a
sea/land distance or travel-cost table is the obvious guess, unconfirmed)
gets treated as "less absent" than its own aging counter says, down to a
floor of 1 (self-distance never beats an actual 0). Towns with *no*
current office presence (buffer byte `!= 0`) just get clamped to the 15
ceiling if the daily `+1` increment pushed them over it.

```c
// presence_decay_town@0x535630(buffer) — this = none; reads GAME_WORLD via fixed globals
for (town_a = 0; town_a < town_count; town_a++) {
    if (buffer[town_a] == 0) {                       // has an office now
        for (town_b = 0; town_b < town_count; town_b++) {
            byte d = town_distance@0x531b70(town_a, town_b);   // GAME_WORLD+0x6c matrix
            byte decayed = (d >> 4) + 1;              // 1..16
            if (decayed < buffer[town_b])
                buffer[town_b] = decayed;              // proximity floor
        }
    } else if (buffer[town_a] > 15) {
        buffer[town_a] = 15;                          // saturation ceiling
    }
}
```

Not ported — same boundary as quirks #61/#63/#64 (no merchant/town/office
runtime data model). `GAME_WORLD+0x6c` isn't added to `gameworld_t`
either: nothing ported reads it, and (per the same judgment call as
quirk #64's `SUBOBJ`) speculative fields with no consumer aren't worth
modeling yet.

> 📍 `docs/decompiled/by-address/{535630,531b70}.c`. This session's r2
> disassembly of `0x535630`, `0x531b70`, and a linear re-read of the
> `0x535450` call site (Ghidra's decompile there elides the `this`-reload
> the same way quirk #63 found elsewhere). `/opt/src/ref/p3-lib` checked
> for `GAME_WORLD+0x6c`/`town+0x2c8`/`office+0x2c6` — none independently
> named (unlike every other offset this quartet touched). Full
> derivation: `findings/game-world-tick.md` §"`presence_decay_town@0x535630`".

## 66. The tick's every-town "unconditional" callee is a tiny lifecycle wrapper around a ~6.7 KB black box — and a second, `p3-lib`-unknown per-town array

With the case-0 (once/day) quartet fully exhausted (quirks #61/#62/#63/
#64/#65), the cheapest remaining tick callee was `town_side_tick@0x633a90` (68
bytes) — but it's a different *kind* of callee than the quartet: not
gated on a day/week boundary, it runs every single tick, once per town.

It turns out to be almost entirely a wrapper. `town_side_tick@0x633a90` itself
reads (confirmed, bare `ret`, no elided receiver): if this town's slot
has an optional sub-object (`this+0x8`, may be `NULL`), tick it via
`siege_tick@0x6281f0`, then ask `siege_is_active@0x629c30` (33 bytes) whether to keep it —
and if not, and a directly-checked countdown field (`sub+0x3a`) also
reads zero, run a destructor-shaped reset (`siege_reset@0x627f70` — dozens of
fields zeroed, two owned buffers freed via the already-confirmed
`0x64f7e2`/`0x63a1b6` pair) and free the sub-object. Textbook
optional-member lifecycle management, nothing more.

The interesting part is what it's managing. `this` itself (the *outer*
per-town slot `town_side_tick@0x633a90` receives as `this = *(u32*)0x6df270 +
i*0x1024`) is a **second per-town array this port hadn't seen before** —
different base pointer *and* different stride from `GAME_WORLD+0x68`'s
towns array (`0x1024` vs `0x9f8`), and `0x6df270` doesn't appear
anywhere in `p3-lib`. Its optional sub-object, in turn, reads like a
per-town trading-office/depot economic actor: its own town-index
backreference (`+0x5d3`), fixed-size sub-arrays whose capacities (40,
22, 18, 15, 6) are directly visible as loop bounds in the reset routine,
and calls into a ship/order-dispatch factory (`town_view_spawn_creature@0x590610`, class
codes 8-11) plus a news/event-queue pair (`siege_set_goal@0x62b860`/`siege_release_engine_tiles@0x62dd70`
— shaped just like `stats_daily@0x54de90`'s own news-queue pair from quirk #61,
but a *different*, unrelated pair of functions).

The actual per-tick economic work is `siege_tick@0x6281f0` — **6713 bytes**,
by a wide margin the largest function this entire tick-mechanism
campaign (pm75 onward) has looked at, roughly 12× `game_world_advance@0x530e80`, the
548-byte tick catch-up dispatcher itself. Deliberately not analyzed
beyond a surface read: at this size,
fully RE'ing it is its own multi-session project, not a "shape it out"
afternoon.

Not ported — `worldtick_hooks_t::fn_00633a90` stays `NULL`. Beyond the
already-missing merchant/town/office data model (quirks #61/#63/#64/
#65), this is a second, independent missing data model (the
`0x6df270` array + its sub-object) blocking this callee specifically.

> 📍 `docs/decompiled/by-address/{633a90,629c30,6278e0,6281f0,590610,
> 62b860,62dd70}.c`. This session's r2 disassembly of `0x633a90`
> (`pdf @ 0x633a90` — confirms bare `ret`, zero stack args).
> `/opt/src/ref/p3-lib` checked for `0x6df270` — no match. Full
> derivation: `findings/game-world-tick.md` §"`town_side_tick@0x633a90`".

## 67. An independent RE project's own hooked function name turned out to be a placeholder — byte-level reading beats trusting an inferred label

`battle_mgr_tick@0x6127c0` ("Class11 tick" per `p3-lib`, which hooks this exact call
site — `HOOK1_ADDRESS = 0x00531036`, landing precisely inside
`game_world_advance@0x530e80`'s body, a genuine independent confirmation of the *call
site*) is bound in `p3-lib`'s own Rust source to a local variable named
`calculate_game_time_orig`. That name is doing a lot of work — it reads
like a confirmed identity. A byte-level read this session found nothing
resembling a calendar computation anywhere in the function's 354 bytes:
no `GAME_WORLD` touch, no clock/date field, no arithmetic that looks
like day/month/year math. It's two unrelated mechanisms:

**A countdown-timer list, evicted in place and garbage-collected
wholesale.** An outer array (count/pointer pair on `this`) of
stride-`0xc` records, each holding a pointer to its own stride-`8`
inner array of `[dword, byte countdown]` pairs. Every tick: any inner
entry whose countdown byte is `<= 1` gets evicted (swap-remove with the
inner array's last live entry); survivors get their countdown
decremented. If a full sweep leaves *every* inner array in *every*
outer record empty, the whole outer array is freed. A generic
short-lived expiry-list pattern — what it's timing isn't identified.

**A UI/mode-readiness gate**, entirely independent of the above (no
shared fields, doesn't touch the countdown structure). Gated on a flag
byte; when set, queries a newly-encountered global singleton
(`g_ui_dialog_parchment@0x6cbb10`, an unfamiliar vtable-based object — not `GAME_WORLD`,
not `STATIC_OPERATIONS`) two different ways (two distinct virtual
calls, plus a plain field read at `+0x5a4` compared against another new
global constant, `0x66bdc0 == 10`) and, depending on the outcome,
either dispatches through a selector-indexed callback array on `this`
itself or defers. Reads like "is some external system ready/in a
specific mode, and if so, fire a callback" — plausibly dialog or
screen-transition adjacent, not simulation logic at all.

**Bonus, confirmed in passing:** the entry call `op_init@0x535740()` — cited
in quirk #59 as an "orthogonal" bracket call on `session_pace_world@0x546620`, from an
unrelated site — turns out to construct a blank/invalid `Operation`
record. It writes exactly 20 bytes, `[0xffffffff, 0, 0, 0, 0]`, onto
whatever address it's given via `ecx` (here, a *local stack variable*,
not `this` — Ghidra's decompile elides that receiver too, showing a
bare `op_init@0x535740()`). `p3-lib`'s independently-authored
`Operation::to_raw(&self) -> [u8; 0x14]` is exactly 20 bytes with the
opcode packed into the first dword — `0xffffffff` is a clean "no
opcode" sentinel. So `op_init@0x535740` is a generic "construct an empty
Operation" helper, not tick-specific, confirming quirk #59's
"orthogonal" read from an independent source and call site.

Not a criticism of `p3-lib` — a hooked function that never needed a
real name beyond "the thing at this address" is a perfectly reasonable
placeholder for a project whose goal is live gameplay hooking, not
static RE. The lesson is narrower: an external project's variable/
comment name is a *lead*, not a citation, until the bytes back it up —
the same discipline this campaign has already turned on its own past
placeholder names (`count_a`/`econ_records` → `merchant_count`/
`merchants`, quirk #61) and on Ghidra's own decompiler output (quirk
#63, and again this session with `op_init@0x535740`'s elided receiver).

Not ported. `worldtick_hooks_t::fn_006127c0` stays `NULL`.

> 📍 `docs/decompiled/by-address/{6127c0,535740}.c`. This session's r2:
> `pdf @ 0x6127c0` (`ret 4`, both loops traced register-by-register),
> `afi @ 0x6127c0` (354-byte boundary confirmed). `/opt/src/ref/p3-lib/
> p3-agent/src/{lib.rs,ffi.rs}` (`HOOK1_ADDRESS`, `calculate_game_time_orig`).
> `/opt/src/ref/p3-lib/p3-api/src/operation.rs` (`Operation::to_raw`).
> Full derivation: `findings/game-world-tick.md` §"`battle_mgr_tick@0x6127c0`".

## 68. A freshly-shaped tick callee's `GAME_WORLD` sub-array starts on the exact byte where a *different session's* unrelated sub-object ends

`expedition_town_daily@0x52d7d0` (case 4, 376 bytes) is a small per-tick callee, but its
`this` pointer took a 3-instruction LEA chain to decode:
`GAME_WORLD + 0xb10 + bucket8*0x2c`, where `bucket8` is a 0-14 index the
dispatcher derives from the tick counter. Fifteen 44-byte slots, embedded
directly in `GAME_WORLD`, one serviced every 8 ticks for roughly the
first half of each day.

`0xb10` rang a bell: quirk #64 (`presence_daily@0x535450`, a *completely different*
case-0 callee, RE'd in an earlier session) sized its own `GAME_WORLD`
sub-object (`SUBOBJ`, at `+0xe8`) at exactly `0xa28` bytes — a `0xa00`
per-town rolling history plus a `0x28` merchant-presence tracker.
`0xe8 + 0xa28 = 0xb10`. This session's new 15-slot array starts on the
precise byte the earlier one ends on. Two sizes, derived independently,
from unrelated call sites, in different sessions, agreeing to the byte —
`GAME_WORLD`'s layout is packed tighter than "big struct with some named
offsets and gaps" suggested; it's evidently a contiguous sequence of
sub-objects with no padding between them, which means future sessions
can *predict* an unexplored sub-object's likely start address from a
neighbor's confirmed end, not just its own call site.

The same session also re-hit the "reads `GAME_WORLD` through a
fixed-address alias because `this` is a sub-object, not `GAME_WORLD`
itself" shape quirk #65 already named — a third occurrence — and
resolved it a little further: `GAME_WORLD` sits at the fixed VA
`0x6de4a0` (already known), so `0x6de4b0`/`0x6de4b4` aren't a
mysterious *second* copy of `town_count`/`tick` at all, they're just
`0x6de4a0+0x10`/`+0x14` written out as absolute addresses — arithmetic,
confirmed by hand, not a new alias needing independent proof each time
it recurs.

**Minor bonus, doc hygiene:** while tracing case 4's guard
(`bucket8 < 15`), a desk-check against `GAME_WORLD.tick`'s ~125.7M
new-game epoch (quirk #60) made the guard look like it could never fire
(`tick>>3` at that magnitude dwarfs 15). The dispatcher actually masks a
*register copy* to `tick & 0xff` before the switch (`and edi,0xff` at
`0x530ead`) — `src/worldtick.h`'s own dispatch comment already modeled
this correctly (`day_bucket`/`bucket8`), so the port was never wrong;
`findings/game-world-tick.md`'s illustrative pseudocode just hadn't shown
the mask, which is now fixed. A reminder that even a "confirmed via r2"
citation on a whole function doesn't guarantee every derived quantity in
a summary was re-checked at the same magnitude someone later desk-checks
it at.

Not ported. `worldtick_hooks_t::fn_0052d7d0` stays `NULL`.

> 📍 `docs/decompiled/by-address/52d7d0.c`. This session's r2: `pdf @
> 0x530e80` (case 4's `this` LEA chain), `pdf @ 0x52d7d0` (bare `ret`,
> zero stack args). `python3 struct.unpack` for the three `double`
> divisor constants at `0x6739c0`/`0x6739c8`/`0x6739d0` (30.0/40.0/50.0).
> Quirks #60/#64/#65 (this file, cross-referenced above). Full
> derivation: `findings/game-world-tick.md` §"`expedition_town_daily@0x52d7d0`".

## 69. A single confirmed call site proves a per-town mechanic structurally skips a third of the engine's own town roster

`prince_daily_tick@0x6349f0` (case 7's second callee, 597 bytes) has exactly one
caller anywhere in the binary — `r2 /r 0x6349f0` says so directly,
without needing a full-binary analysis pass. That caller passes `this =
0x6df270_array + bucket8*0x1024`, where `bucket8` is `(tick&0xff)>>3`,
capped by construction to 0-31. Case 1/6 share a `+0x100` trick so their
combined per-merchant walk covers 64 slots a day; case 7 has no such
second pass. One call site, one index range, zero ambiguity: **this
function can never run for a town indexed 32 or higher**, even though
`GAME_WORLD+0x18`'s inline roster (quirk #63) has room for 40.

Whatever `prince_daily_tick@0x6349f0` schedules — the shape reads as "is it safe to
queue a new per-town special event without clashing with a same-category
one nearby" (full derivation: `findings/game-world-tick.md`
§"`prince_daily_tick@0x6349f0`") — the bottom eight-or-so towns in a full 40-town
roster structurally never get considered for it. Not a port bug, not a
simplification — retail's own dispatch shape has this gap. A useful
reminder that "single confirmed call site" is sometimes the whole
finding: no need to read the callee at all to know a real limitation
exists, just the one place it's reached from.

**The callee itself is a small tour of this campaign's own back
catalog.** It rereads `slot+0x8` the same way `town_side_tick@0x633a90` (quirk #66)
does (a second, independent confirmation); it's the first documented
*consumer* of `GAME_WORLD+0x0`/`+0x2` (day-of-month/year), which quirk
#62 only ever showed being *written*; it calls `op_init@0x535740` (quirk
#59/#67's "blank Operation" helper) with a **third** distinct receiver
(the slot's own base this time, suggesting the slot's first 20 bytes
are themselves an embedded Operation record); it rereads `town+0x2d4`
(quirk #68, this same session, one function earlier) for a single town
instead of a sum; and it elides a `this`-pointer reload on a call to
`siege_is_active@0x629c30` exactly the way quirk #63 first flagged, recurring for
at least the fourth time now. On a clean run it builds and enqueues a
genuine `Operation` — opcode `0x8e` (142), not present in `p3-lib`'s
enum (highest named opcode there is `0x5b`) — through the already-
identified `INSERT_INTO_PENDING_OPERATIONS` helper
(`op_submit@0x54aa70`, `p3-lib`'s own constant name, exact address
match) bound to `STATIC_OPERATIONS`. Six separate prior findings, each
touched by one mid-sized function.

Not ported. `worldtick_hooks_t::fn_006349f0` stays `NULL`.

> 📍 `docs/decompiled/by-address/6349f0.c`. This session's r2: `pdf @
> 0x6349f0` (full register trace), `/r 0x6349f0` (single call site,
> the towns-32+ gap). `/opt/src/ref/p3-lib` checked for opcode `0x8e`
> and for `0x6ddbc0`/`0x6cc3e8` (no hits); `p3-agent/src/ffi.rs` for
> `INSERT_INTO_PENDING_OPERATIONS_WRAPPER_ADDRESS == 0x54aa70` (exact
> match, already cited `src/worldtick.h`). Quirks #59/#62/#63/#66/#67/
> #68 (this file, cross-referenced above). Full derivation:
> `findings/game-world-tick.md` §"`prince_daily_tick@0x6349f0`".

## 70. A per-town flag bit that only makes sense next to a citation from six weeks of unrelated work: harbors freeze in winter

`town_daily_update@0x51ba10` (case 3/7's shared callee, 927 bytes) opens with a tiny,
fully byte-confirmed computation: read `GAME_WORLD`'s **month** byte
(`ah` after loading the packed clock dword — `+0x1`, quirk #62), and if
it's November, December, or January, set bit `0x2` of a per-*town* flags
field; any other month, clear it.

That would be a one-line footnote on its own, except `archive/ROADMAP.md`'s
subsystem map — written independently, in a completely different survey
session, months of narrative time before this tick campaign started —
already flags a *different* function, `sched_run_season@0x4e4984`, as gating "ice/
sailing-season logic against day-of-year ranges." Neither function cites
the other; neither session that found them was looking for a
connection. But "harbors freeze in winter" is such a specific, checkable
claim (not "some seasonal thing," but *this exact* month range, on *a
per-town* flag) that the two independent sightings reinforce each other
more than either would alone. Patrician 3 is a Hanseatic trading game;
Baltic ports icing over three months a year is exactly the kind of
mechanic a Hanseatic trading game would model.

The rest of `town_daily_update@0x51ba10` — the actual per-town daily economic step
this flag lives inside — is deliberately NOT fully RE'd this session
(927 bytes, ~23 unread callees; full derivation, including why this
session stopped at a surface pass: `findings/game-world-tick.md`
§"`town_daily_update@0x51ba10`"). Recorded now specifically because the ice-season
connection was worth catching before moving on, not because the
function is finished.

Not ported. `worldtick_hooks_t::fn_0051ba10` stays `NULL`.

> 📍 `docs/decompiled/by-address/51ba10.c`. This session's r2: `pdf @
> 0x51ba10` (`cmp ah,2` / `cmp ah,0xa` at `0x51ba1c`/`0x51ba29`, byte-
> level, not decompiler inference). `archive/ROADMAP.md`'s subsystem map
> (`sched_run_season@0x4e4984`, "ice/sailing-season," pre-existing, unrelated
> session). Quirk #62 (`GAME_WORLD+0x1`, month). Full derivation:
> `findings/game-world-tick.md` §"`town_daily_update@0x51ba10`".

## 71. A five-week-old survey guess conflated two accessors — three independent byte-level reads since then all agree it was wrong

Quirk #11's struct-stride cheat sheet, seeded by the 2026-05-29
subsystem survey, has carried one row unchanged since: `merchant / ship
records | (via 0x530400) | 0x650`. This tick campaign has now
byte-level-confirmed `office_at@0x530400` three separate times, from three
unrelated call sites, in three different sessions (quirks #63, #64, and
again this session inside `town_daily_update@0x51ba10`) — every time, it's the same
14-byte bounds-checked **offices** accessor: `this=GAME_WORLD`, checks
the index against `offices_count` (`+0x8`), returns into the array at
`GAME_WORLD+0x74`, stride `0x44c`. Not `0x650`. Not merchants. Not ships.

The `0x650` stride itself was never wrong — merchants really are
`0x650` bytes apart, at `GAME_WORLD+0x78` (quirk #61). What was wrong is
*how you get there*: `merchant_at@0x5303c0`, a completely different function,
one this session's `merchant_daily@0x4f7bb0` also calls a close address-neighbor
sibling of (`business_at@0x5303b0`, unanalyzed). Two accessors, two arrays, two
strides — collapsed into one guessed row five weeks before the tools to
check it byte-by-byte got pointed at this subsystem.

Worth recording less for the correction itself (fixed in place, quirk
#11 above) than for the pattern: **a single preliminary label, once
written down, doesn't get re-questioned just because later work
happens to walk past it three times.** Each of the three prior sessions
that touched `office_at@0x530400` was focused on something else (the offices
array's own confirmation) and had no reason to check what quirk #11
said about it. It took a fourth, unrelated function (`merchant_daily@0x4f7bb0`)
calling a *neighbor* of the real merchant accessor to notice the
cheat sheet and the tick campaign's own findings didn't agree — the
same "an inferred label is a lead, not a citation" lesson quirk #67
already drew about an external project's naming, this time about the
project's own five-week-old survey output.

Not ported (a documentation-only correction; no `worldtick_hooks_t`
change). Two more rows in the same table (`0x6dd7a4` "town detail
buffer," `g_town_sides@0x6df270` "ship entity array") are now also flagged
suspect by this session and quirk #66 respectively, not yet
re-derived — noted in quirk #11's correction rather than fixed blind.

> 📍 `docs/findings/game-world-tick.md` §"`merchant_daily@0x4f7bb0`" (full
> derivation). Quirks #61 (`merchant_at@0x5303c0`, the real merchant accessor),
> #63/#64 (`office_at@0x530400` == offices, first two confirmations), #66
> (`g_town_sides@0x6df270`'s own already-suspect label), #67 (the same lesson,
> applied to an external project instead of this one's own survey).

## 72. The every-tick "ship view" stepper interpolates a 1/32-granular value toward a once-per-tick sim target — and hands the whole `p3-lib` ships/convoy layout a five-field byte-exact confirmation

`ship_view_tick@0x613da0` (701 bytes, `__thiscall` on a `p3-lib`-unknown singleton
at `0x6e6220`, plain `ret`) is one of the tick dispatcher's four
unconditional every-tick callees. Its core is a render-side smoothing
pass over an intrusive `u16`-index linked list of per-ship view records:
for each record, it advances a stored `i16` (`rec+0x13a`) by
`elapsed_ms * 0x20 / ms_per_tick` and eases it toward `target * 0x20`,
where `target` is a `u16` read from the ship (`+0x138`) or, if the ship
is in a convoy, from the convoy (`+0x16`). Within one step (`0x20`) of
the target it converges as `(candidate*7 + target*0x20) >> 3` (a 7/8
EWMA); farther than one step it *snaps* to the target. Since the advance
rate is exactly one target-unit per tick-duration of real time, this
reads as **sub-tick interpolation of a once-per-tick-updated sim value**
(motion phase or facing — not yet distinguished), the classic
fixed-timestep-sim / smooth-render split.

Three details worth their own lines:

1. **The divisor reuses the world-tick accumulator's own constants** —
   `0x6dfbc4` (= `STATIC_OPERATIONS+0x8d4`, the mode-0 `ms_per_tick`)
   when `0x6dfc1c == 0`, else the fixed `0xd2f` (3375 ms) by
   magic-number division (`0x36b06e71`). Note the asymmetry vs quirk
   #57's three-mode accumulator: speed mode 1 (turbo, 2 ms/tick) *also*
   falls into the `0xd2f` branch here, so the visual interpolation rate
   deliberately does NOT scale with turbo.
2. **Five `p3-lib` offsets confirmed byte-exact in one function**: the
   singleton `SHIPS @ 0x6dd7a0` (`ships.rs`), ships array at `+0x4`
   (stride `0x180` = `SHIP_SIZE`), convoys array at `+0x8` (stride
   `0x3c` = `CONVOY_SIZE`), counts at `+0xf4`/`+0xf6`, `ship.status @
   +0x134`, `ship.convoy_id @ +0x8`, `convoy.status @ +0x12`. This
   resolves quirk #11's flagged-suspect "town detail buffer" row (see
   the correction there) and retroactively identifies pm90's
   "per-merchant linked list with a ship-lifecycle state field" as the
   merchant's ship list (`ship+0x4` = `p3-lib`'s
   `get_next_ship_index_of_merchant`).
3. **A status-driven side dispatch** (jump table, statuses `0`-`0xd`;
   the effective status is the convoy's when in one, except status 9
   keeps the ship's own target): statuses {0,1,4,5,6,7,0xa,0xc,0xd} zero
   a display-state byte (`rec+0x12a`); {2,0xb} call `ship_view_depart@0x6135c0(id,0)`
   and set it to 8; {3} calls `ship_view_dock@0x6132c0(id)`; {8,9} call
   `ship_view_depart@0x6135c0(id,0)` and trigger a second full-list pass that sets
   `rec+0x12a = 0x18` on every ship whose status is 8/9; anything
   `>= 0xe` evicts the record (`this+0x2f3c` table slot = `0xffff`,
   `unit_set_remove@0x619330(slot)`). `p3-lib`'s `mod-scrollmap-render-all-ships`
   treats statuses `0xf`/`0x12` as "visible on the scrollmap," so the
   `>= 0xe` band living *outside* this list is consistent.

Free identities that fell out of the `SHIPS` match: the two remaining
completely-untouched every-tick callees now have named receivers —
`ships_tick@0x506720(tick)` runs on `ecx = 0x6dd7a0`, i.e. it is **the SHIPS
class's own per-tick step**, and `sched_run_due@0x4d85c0(tick)` runs on
`ecx = 0x6dd73c`, `p3-lib`'s `SCHEDULED_TASKS_ADDRESS` /
`MISSIONS_ADDRESS`. Also reconfirmed: `0x6de508` (quirk #11's towns
row) is `GAME_WORLD+0x68`, and the list-rebuild method `ship_view_set_town@0x6141d0`
(same class, `ret 8`) walks it at stride `0x9f8` = `p3-lib`'s
`TOWN_SIZE`.

Not ported — the view class has no runtime model yet (and depends on the
missing ship/convoy data model); `worldtick_hooks_t::fn_00613da0` stays
`NULL`. Deferred callees: `ship_view_depart@0x6135c0` (852B), `ship_view_dock@0x6132c0` (764B),
`unit_set_remove@0x619330` (201B), `0x5708f0` (64B — note its `this` is the
*sub-object* `*(this+0x60)`, another elided-`ecx` Ghidra gap, quirk
#63's pattern), `ship_view_set_town@0x6141d0` (1728B rebuild), `ship_view_frame@0x614080`.

> 📍 `docs/findings/game-world-tick.md` §"`ship_view_tick@0x613da0`" (full
> derivation + r2 byte checks). `p3-lib`: `p3-api/src/ships.rs`,
> `ship.rs`, `data/convoy.rs`, `town/mod.rs`,
> `mod-scrollmap-render-all-ships`. Quirks #11 (cheat-sheet row
> resolved), #24 (`g_total_ms@0x6dccf8` ms clock, the elapsed-time source),
> #57 (the accumulator constants this reuses), #63 (elided-`ecx`
> pattern), #71 (the suspect flag this closes).

## 73. The second every-tick callee is the engine's general-purpose timer wheel — a sorted-linked-list priority queue whose opcode table maps ~46 subsystem handlers in one screenful

`sched_run_due@0x4d85c0` (1126 bytes, `__thiscall` on `0x6dd73c` — byte-verified
`mov ecx, 0x6dd73c` at `0x531019` — = `p3-lib`'s
`SCHEDULED_TASKS_ADDRESS`) is the tick dispatcher's second unconditional
every-tick callee, and it's not one subsystem's step at all: it's the
**scheduled-task queue pump**, the engine's generic "run X at tick T"
mechanism. Three `p3-lib` `scheduled_task.rs` offsets match byte-exact
(stride `0x18` = `SCHEDULED_TASK_SIZE`, due timestamp `+0x0`, next index
`+0x4`, opcode `+0x6`), and the due timestamps turn out to be **absolute
`GAME_WORLD.tick` values** — the pump takes the current tick as its
argument and drains the queue head while `task->due <= tick`.

The container (derived here, beyond what `p3-lib` has): singleton
`+0x0` = task-array base, `+0x4` = a pump-running reentrancy guard,
`+0x8` = due-list head (u16), `+0xa` = free-list head (u16), `+0xc` =
array size (u16; indexes `>= size` act as list terminators, so `0xffff`
"just works"). The due list is kept **sorted ascending by due tick**;
after a handler reschedules, `sched_resort_head@0x4d8dd0` (158B, fully read) re-sinks
the head into position — an insertion-sort step, making the whole thing
a poor-man's priority queue. Completed tasks are unlinked into the free
list with opcode set to `0xffff` (plus a special case: completed
opcode-`0x1b` tasks free a heap block at payload `+0xc` via the CRT
`free` — the only heap-owning task type).

The switch covers opcodes `0`-`0x39` with ~46 distinct handlers (full
table in `findings/game-world-tick.md`). Handler protocol: return
nonzero → still scheduled (handler updated its own due), re-sort;
return zero (or fall to default) → complete and recycle. Several
opcodes reschedule inline with now-familiar constants: `+0x700`
(weekly, opcode 6 — the same 7-day constant as the case-0 weekly gate),
`+0xa00` (10-day, opcode 3), `(due+0x40) & ~0xf` (opcode `0x1a`), and
`+= payload[+0xc]` (a per-task period, opcode `0x2c`).

Cross-confirmations that fell out: opcode `0xd`'s handler is
`sched_run_season@0x4e4984` — the third independent corroboration of archive/ROADMAP.md's
"ice/sailing-season" citation (after quirk #70); opcode `0x1a` walks
*all* merchants backwards via `merchant_at@0x5303c0` bounded by
`0x6de4aa` = `GAME_WORLD+0xa` (quirk #61's accessor and count,
byte-exact reuse); opcode `0x2c` throttles on `0x6de4b4` =
`GAME_WORLD.tick` deltas and gates on `0x6df31c == 0` (pm88/pm89's
recurring sim-live gate, now seen from a third subsystem); opcode
`0x14`'s survival is gated on `0x6dfc18` (`STATIC_OPERATIONS+0x928`,
the "jump one day" one-shot flag from quirk #57); opcode `0x32` is
`p3-lib`'s `SCHEDULED_TASK_OPCODE_ALDERMAN_MISSION`, exactly as their
enum says; opcode `0x37` clears a bit in `merchant+0x608` (a
per-merchant flag bitmask, new field). Enqueue pattern confirmed from
`op_sched_event_12@0x53a2c0`: allocate/fill a task, set opcode, then call the pump
immediately with the current tick.

Note `p3-lib` carries a *second, conflicting* interpretation of the
same singleton (`missions.rs`/`mission.rs`: `MISSIONS_ADDRESS` is the
same `0x6dd73c`, `MISSION_SIZE` the same `0x18`, but field meanings
disagree — e.g. `+0x8` "alderman mission id" vs the due-list head this
read derives). The bytes here match `scheduled_task.rs`, not
`mission.rs`; treat the missions view as another quirk #67-style
inferred label until something byte-confirms it.

Not ported — the pump itself is small and self-contained, but pumping
it without its ~46 handlers is meaningless; `worldtick_hooks_t::
fn_004d85c0` stays `NULL`. The opcode table is the port plan: each
handler is an independently-shapeable, mostly-small function in the
`0x4db330`-`0x4ecf64` band.

> 📍 `docs/findings/game-world-tick.md` §"`sched_run_due@0x4d85c0`" (container
> derivation + the full opcode→handler table). `p3-lib`:
> `p3-api/src/scheduled_tasks/`, `data/missions.rs` (the conflicting
> view). Quirks #57 (`+0x928` flag), #61 (merchant accessor reuse),
> #67 (inferred-label caution, applied to `mission.rs`), #70/#72 (the
> other every-tick receivers), #71 (why labels get re-derived).

## 74. The daily weather/season task proves `GAME_WORLD+0x4` is the day-of-year — with hard calendar anchors: freeze processing runs Nov 29 - Feb 28

`sched_run_season@0x4e4984` (181 bytes) — the timer wheel's opcode-`0xd` handler
(quirk #73), and the function archive/ROADMAP.md + quirk #70 had already cited
twice as "ice/sailing-season" from unrelated directions — turns out to
be the **daily season/weather driver**, and it's tiny. It reads
`0x6de4a4` (= `GAME_WORLD+0x4`, the field pm76 named `clockword`,
"day-of-year-like") as a `u16` and branches on absolute calendar
windows:

- day `< 0x3b` (59) or `> 0x14c` (332) → `sched_freeze_step@0x4e45c4` (the freeze
  step, 954B — walks all towns via `GAME_WORLD+0x68`/`+0x10`, reading
  per-town state at `town+0x9bd`); otherwise `season_thaw_step@0x4f34a4` (192B, the
  thaw/normal step). Day 59 zero-indexed = March 1; day 332 = Nov 29 —
  i.e. **freeze processing runs ≈ Nov 29 through Feb 28**, exactly
  bracketing the Nov-Jan harbor-ice months quirk #70 found from the
  consumer side.
- every 4th day (`day & 3 == 0`) → `season_rotate_town@0x4f3354` (330B).
- gated on the sim-live check `0x6df31c == 0` (4th subsystem seen
  using it): outside Apr 1-Nov 30 (`day < 0x5a || day > 0x14d`), every
  3rd day → `sched_spawn_winter_storm@0x4e43e4` (476B); inside it, every 3rd day →
  `sched_spawn_summer_storm@0x4e3f44` (708B) — a winter/summer pair of periodic weather
  events, bodies unread.
- unconditionally daily → `season_update_storm_flags@0x4f3264` (233B).

Then it reschedules itself: `task->due += 0x100` (exactly one day) and
increments a day counter in its own payload (`task+0x8`) — confirming
from the handler side the pump's opcode-`0xd` "handler bumps its own
due, then resort" flow.

The semantic payoff: `GAME_WORLD+0x4`'s day-of-year reading was
inferred (pm76 live-watch correlation; pm81's ported
`(tick >> 8) % 365`) but never anchored to gameplay meaning. Absolute
season windows in a weather function are that anchor — this is a
calendar field, full stop. It's also the same value case 3/7 of the
tick dispatcher passes to `town_daily_update@0x51ba10` (its `param_1` is the
day-of-year), which retroactively sharpens quirk #70's harbor-ice read.

Not ported (the six step functions are unread; the freeze step needs
the town model). The handler itself would be a trivial port once any of
them exist.

> 📍 `docs/decompiled/by-address/4e4984.c` (whole function quoted in
> effect), `4e45c4.c` (surface only). Quirks #73 (the timer wheel it
> lives in), #70 (harbor ice, the consumer side), #57 (`clockword`'s
> first appearance), #69/#70/#73 (`0x6df31c` sim-live gate, 4th
> sighting). `src/worldtick.h` §calendar (the ported day-of-year
> derivation this confirms).

## 75. The winter-storm spawner has a genuine original-engine bug: it walks its template table with a `short*` increment, so 5 of its 6 records are never read aligned

`sched_spawn_winter_storm@0x4e43e4` (the every-3rd-day winter storm spawner, weather driver
quirk #74) iterates a template table at `0x6727d0` whose records are
byte-for-byte coherent 14-byte structs `{s16 prob, day_lo, day_hi, x,
y, dx, dy}` — six of them, ending exactly where float constants begin
(`0x672824`). Read aligned, they describe a sensible design: a 3%-daily
northern-strip storm `{30, 90, 330, (0,0), jitter(152,36)}`, two
western, two far-eastern (x·3 ≈ 1173/1269), each with a
sailing-season abort window (day 59/90–330/364).

The loop doesn't read them aligned. The record pointer advances by
**2 bytes** per iteration (`add ebp, 2` at `0x4e45a5`) with bound
`start+0xc` (`cmp ebp, 0x6727e0`) — the classic C bug of incrementing
a `short*` where a struct pointer was meant, with the bound betraying
the intended count (6 records → `+6*2`). Retail behavior, therefore:
six *sliding windows* over the first record and a half. Window 0
happens to coincide with record 0 (the only storm template that works
as designed); windows 1, 2 and 5 fire with overlay garbage — window 2
reads record 0's `day_hi` (330) as its probability (32% daily!) and
day-window values as coordinates; windows 3/4 read prob 0 and never
fire. Records 1–5 — most of the Baltic's designed winter-storm
geography — are dead data.

Two lessons. First, the "obvious cleanup" trap in its purest form: a
port that walks the table with the *intended* stride would produce
different (arguably better) weather than retail — more storms in the
designed places, none of the 32%-probability misaligned ones. The
drop-in must reproduce the sliding windows. Second, data can prove a
bug that code alone can't: the disassembly is unambiguous but looks
merely weird until the table dump shows six coherent stride-14 records
that the stride-2 loop can't be meaning to read.

Not ported (blocked on the operation queue + scrollmap entities);
recorded in `findings/weather-season.md` §winter spawner as the
authoritative spawn spec.

> 📍 `docs/decompiled/by-address/4e43e4.c`; r2 `pdf @ 0x4e43e4`
> (`add ebp, 2` / `cmp ebp, 0x6727e0`, byte-level), `px @ 0x6727d0`
> (the six coherent records). `findings/weather-season.md` (full
> storm-system derivation). Quirk #74 (the daily driver that calls
> this).

## 76. Weather rolls its dice on a stack-local RNG seeded from a game-state hash — determinism by construction, in a 1997-vintage idiom

The freeze step and the chosen-town rotation (`sched_freeze_step@0x4e45c4` /
`season_rotate_town@0x4f3354`, weather family quirk #74/#75) don't use the CRT
`rand()` the spawners use, and don't share a global RNG either. Each
constructs an 8-byte RNG object **on its own stack frame**
(`lea ecx, [esp+X]` at every call site — Ghidra elides the receiver,
quirk #63 pattern), seeds it from live game state, rolls a handful of
numbers, and lets it die with the frame. The generator
(`rng_ctor@0x46c320/340/350/380`) is a ror-1 LCG: `state = ror1(state *
0xBB40E64D + 0xA205B063)`, `rand(n) = state % n`; the "destructor"
`rng_dtor@0x46c330` is literally `ret`.

The seeds are the tell: the freeze step sums four arbitrary town
fields (`town[9]+0x304 + town[7]+0x31c + town[3]+0x2e0 +
town[0]+0x14`); the rotation reads `town[0]+0x124`. Identical world
state → identical seed → identical weather on every peer, with zero
network traffic and no shared-RNG ordering hazards — the same
multiplayer-sync discipline as the operation queue, achieved by
construction. It also explains why the storm *spawners* are exempt:
their randomness funnels into `INSERT_INTO_PENDING_OPERATIONS`
(Operation `0x78`), which is already a sync point, so CRT `rand()` is
fine there.

Bonus, byte-verified in passing: the freeze step receives the **timer
wheel** (`0x6dd73c`) as its own `this` (spilled at `0x4e45df`), and
when it schedules the port-reopen task mid-pump it *drops the wheel's
reentrancy guard* (`wheel+0x4 = 0`) around the insert and re-arms it
after — pm92's guard field is not just a pump latch, it's a documented
handlers-may-insert protocol.

For the port: the RNG is ~10 lines and must be bit-exact (the `%`-of-
ror1-LCG output feeds gameplay-visible ice levels); the seeding rule
means weather correctness is testable headlessly from a fixed world
state, no live capture needed.

> 📍 `docs/decompiled/by-address/46c320.c`–`46c380.c`, `4e45c4.c`,
> `4f3354.c`; r2: stack-receiver + guard-drop sites in `pdf @
> 0x4e45c4`, seed load `0x4f339d`. `findings/weather-season.md` (the
> full family). Quirks #73 (wheel + guard), #63 (elided receivers).

## 77. Storms never move — the "drift" everyone expects doesn't exist; instead ships stall by having their own movement rewound, fraction-only

**Found:** 2026-07-02 (pm95), reading `ships_storm_tick@0x5053c0` — the every-8th-tick
tail of the SHIPS per-tick step, which turned out to be the storm tick
pm94 predicted ("storm drift/expiry expected in the SHIPS tick").

Half of that prediction was wrong in an interesting way: **there is no
drift**. The storm tick contains no position update at all — a storm
spawns, sits still for its 10–15 day duration, and expires (duration
`−= 8` per storm tick; freed when `< 8`, entity → free list `SHIPS+0xe2`,
status `0xff`, registry slot `0xffff`). Any port that makes storms
wander (the natural genre assumption) diverges.

The mechanics a port must reproduce exactly:

- **Neighbor scan via the x-sorted order list** (`entity+0xa/+0xc`,
  ascending `+0x1e`): walk prev while `x >= storm.x − 0x24`, next while
  `x <= storm.x + 0x24`, filter `|Δy| <= 0x24`. This list — spliced by
  `ships_order_splice@0x50ce50`, re-sorted by the movement step's `ships_order_resort@0x50d0c0` bubble
  pass — exists *for this scan*.
- **Damage** (dist² < 0x310, i.e. 28 units): type 0 (late-summer)
  `health −= max_health >> 6`; type 2 (winter) `>> 5` (double); type 1
  (early-summer) **none**. The clamp is ASYMMETRIC (correction found
  while porting, pm95b): convoy members are clamped to min 1 HP —
  storms only soften convoys — but a SOLO ship is **not clamped** and
  can be sunk outright. Convoy-wide when the victim is in a convoy
  (`convoy+0x18 |= 0x100`, every member hit) — and since each in-core
  member triggers its own convoy-wide pass, a convoy with N ships in
  the core damages every member N times per storm tick.
- **The stall** (types 0 and 1 only — winter storms damage but do NOT
  stall): subtract the ship's own velocity from its 16.16 position in a
  loop, committing only while the integer cell stays the same. The
  fractional progress made this tick is rewound without ever crossing a
  cell boundary — net movement in a summer storm core is zero, and the
  implementation is "undo, clamped", not "speed = 0".
- **Avoidance is gated on a side-record**: only ships whose `+0x42`
  indexes a live record in the 0x10-stride pool at `SHIPS+0x0` (count
  `+0xf2`) get the automatic detour (`storm_avoid@0x505290` → nav
  `nav_detour_storm@0x447580`), with a re-detour latch in `ship+0x2` that the
  movement step clears 72 units out. Which gameplay feature grants the
  record (captain? weather service?) is still unidentified.
- Storm entity status is re-forced to 0x15 every storm tick, and the
  registry's `+0xa` field decays by 4 per storm tick, dirtying the
  sea-map view when it crosses to 0 (producer unseen).

> 📍 `docs/decompiled/by-address/5053c0.c`, `505290.c`, `50d0c0.c`;
> r2: `ecx = edi` (SHIPS) at the `0x5079e1` call site, gate
> `test 7` at `0x5079da`. `findings/ships-convoys.md` (the subsystem),
> `findings/weather-season.md` (spawn side). Quirks #72, #75, #78.

## 78. Ships wear out by clock, not by event: −1 HP every 4th tick at sea, an in-port aging counter that only starts a day after departure — and derelict AI ships sail home by enqueuing synced operations at themselves

**Found:** 2026-07-02 (pm95), `ship_move_step@0x516cc0` (movement step) +
`ships_tick@0x506720` (the state machine).

Three time-based behaviors a port would plausibly get wrong:

1. **At-sea wear**: every tick with `tick & 3 == 0`, every
   real-merchant-owned ship in status 0xf loses 1 health — before any
   storm or combat. At 468 ms/tick that's ~1 HP per 1.9 s. Since storm
   damage clamps to 1 HP minimum, this wear (or combat) is what
   actually sinks neglected ships (health < 1 → status 0x11 wreck).
2. **The idle-age counter** (`ship+0x3e`, one u16 — retail pokes its
   low/high bytes separately, which the decompile renders as a "+0x3f"
   byte field): in port it increments once per tick, but only once
   `tick > ship+0x44 + 0x100` — i.e. the ship has been idle for a full
   day since its departure stamp. Every 0x100 increments it dirties the
   view, and it SATURATES at 0x700 (low byte←0, high byte←7): the high
   byte is effectively "days idle, 0–7". At sea it *decays* (−1 every
   32nd tick, high byte floored at (char)−1). The asymmetric
   charge/discharge is deliberate (pm95b correction: earlier text
   called this a wrap + separate stage byte — it's one saturating u16).
3. **Derelict recovery is multiplayer-synced**: an AI ship in status 0xf
   with no route enqueues Operation `{0, ship, town, x, y}` (town =
   destination, else the owner's home town `merchant+0x19`; coordinates
   from the static town data's Anfahrt point) — but only every 64th
   tick, staggered per ship by `(tick ^ ship_id) & 0x3f == 0`, and only
   while the sim-live gate `0x6df31c == 0` holds. The stagger means
   two peers' op queues stay identical but the recovery load is spread
   across the tick space.

Also pinned here: player wrecks are never freed — status 0x11 ships
owned by the local player get snapped to their town's harbor approach
point (`ship_wreck_snap@0x517170`) and persist with 0 health/crew, while AI wrecks
are destroyed on the spot (with event 0x17 to any open ship-list UI).

> 📍 `docs/decompiled/by-address/516cc0.c` (wear at the top, staggered
> op enqueue), `506720.c` (aging step ×3 sites, wreck fork),
> `517170.c` (harbor snap). `findings/ships-convoys.md`. Quirks #77, #61.

## 79. Town buy/sell prices are the exact integral under a piecewise-linear multiplier curve — with asymmetric level sets and a sell-side scarcity level that is a difficulty *variable*, not a constant

The trade-window transaction price (`price_sell@0x52e1d0` sell, `price_buy@0x52e430`
buy — both `__thiscall` on the economy singleton `0x6de3d8`) is not a
lookup or a simple slope. Each is:

```
gold = ftol( base_price[good] * ∫ M(s) ds )
```

integrated over the stock range the trade *moves* (sell: `stock →
stock+amount`, rising; buy: `stock → stock-amount`, falling). `M(s)` is a
continuous piecewise-linear multiplier with breakpoints at the 4 per-good
stock thresholds `T[0..3] = town+0x4f0+good*0x10`. The engine integrates
each linear segment **trapezoidally** — `width * M(midpoint)` per band
(the `fmul 0.5` at `0x66bc58` is the trapezoid ½; sell loop tail
`0x52e3b6`, buy `0x52e671`).

The two curves are **asymmetric** (a spread the player arbitrages):

| point | s=0 | T0 | T1 | T2 | T3 | >T3 |
|-------|-----|----|----|----|----|-----|
| SELL  | **E64** | 1.4 | 1.0 | 0.7 | 0.5 | 0.5 |
| BUY   | 4.0 | 1.5 | 1.0 | 0.8 | 0.6 | 0.6 |

Levels are the float tables `0x673a08` (sell 1.4/1.0/0.7/0.5) and
`0x6739e8` (buy 4.0/1.5/1.0/0.8/0.6). The catch: the **sell zero-stock
level `E64` is `*(float*)(this+0x64)` = `0x6de43c`, a runtime variable**
set by the difficulty init (`0x52e0ce..0x52e1c3`) — default **2.0**
(`0x673a00`), alternatives **2.2** (level 0) / **1.8** (level ≥2). Every
other level is a hardcoded constant; this one alone is data. An obvious
port would bake 2.0 and silently break non-default difficulties. The buy
side has no analogue — its zero-stock 4.0 is a hard constant.

Consequence the manual describes but doesn't explain: "when you set a
large number of items per transaction the average price sinks" — because
a bigger `amount` integrates across *lower* bands, so `gold/amount` (the
displayed unit price) falls. It's the integral, not a spot price.

> 📍 r2 `pdf @ 0x52e1d0` / `@ 0x52e430`; init `@ 0x52e0ce`.
> `findings/trade-window.md` §"Price functions — FULLY RESOLVED".
> Ported: `src/economy.c`. See quirk #80 (buy-side edge cases).

## 80. Buying past a town's stock is charged a flat 4× base, the town keeps a hard 1-barrel/1-load reserve, and buying its specialty good costs 15% extra

Three buy-side (`price_buy@0x52e430`) rules an integral-only reading would miss,
each a deliberate faithful-reproduce target:

1. **Overshoot pricing** (`0x52e4bf`): if `amount > stock`, the part
   beyond the town's stock (`amount - stock` units) is charged at the
   flat top-scarcity **4.0×** base (`0x6739e8`), as if the curve
   continues at 4.0 for `s < 0`. So a whale can buy a near-empty town
   dry and pay a premium for the last units — you don't get to buy
   phantom stock cheaply.
2. **Reserve floor** (`0x52e48d`): the town refuses to sell *at all*
   (returns 0 = the manual's "nothing happens") while its current stock
   is below a reserve — **200** units (1 barrel) for barrel-goods,
   **2000** units (1 load) for load-goods, keyed by the barrel flag
   `0x672c14[good]`. The gate is on *current* stock, checked before any
   integration.
3. **Specialty surcharge** (`0x52e6d3`): if the good equals the town's
   specialty (`byte town+0x6f0`), the whole cost is multiplied by
   **1.15** (`0x673a7c`) — the town charges a premium for its own signature
   produce. (Distinct from `town+0x6f1`, the special-standing merchant id
   the sell gate reads.)

The sell side has none of these: it always accepts (given the `+0x76d`
bit-1 "town buys" gate), stock only rises, and there's no specialty term.

> 📍 r2 `pdf @ 0x52e430`. `findings/trade-window.md`. Ported:
> `src/economy.c` (all three, host-tested). See quirk #79.

## 81. `ship_reweigh@0x5182b0` stores the ship's load rounded UP to 200 but returns free hold from the un-rounded body count

The ship reweigh computes `body = quantized_cargo + pax*2000` (each ware
already truncated to its unit; `pax` at +0x156 adds 2000 apiece), then does
two things with it that a naive port would conflate:

- it **stores** `ship+0x118` — the load the speed formula (`ship_speed@0x5170f0`)
  reads — as `round_up(body, 200)`, always a whole multiple of 200;
- it **returns** the FREE hold as `capacity(+0x10) − hold_penalty(+0x11c) −
  body`, using the *un-rounded* `body`.

So the number the speed model reads (`+0x118`) can be up to 199 units
heavier than the number the buy Operation clamps against (the return).
Baking one value for both — clamping the buy against the rounded `+0x118`,
or speed-costing the un-rounded body — is a silent off-by-≤199 in both ship
speed and hold capacity. The `hold_penalty` (+0x11c) itself = over-crew
`(crew−base_crew[type&3])·400` + Σ fitting weight (table `0x672cb4` u16[6])
+ `aux_hold(+0x154)·10`; **empty fitting slots are a sentinel ≥6** (retail
fills +0x13c with 7 @`0x517e00` / 0xff @`0x515750`), so a memset-0 ship
would wrongly count fitting type 0 in all 24 slots and levy a phantom
penalty.

> 📍 r2 `pdf @ 0x5182b0` — the x87 `cargo_value += ftol(float32(ware) ·
> avg_price[+0xb4])` accumulation was Ghidra-invisible (bare `__ftol()`),
> recovered by disassembly this session. Ported: `src/ships.c ship_reweigh`,
> host-tested. Same subsystem as quirk #78 (at-sea wear).

## 82. The "buy Max" affordability solver buys NOTHING when its proportional estimate rounds below one whole unit

`price_buy_affordable@0x52f3e0` (the buy-price inverse the op-2 handler invokes when a
merchant can't afford the requested amount) seeds an affordable quantity by
proportional scaling — `amount = amount · budget / cost₀`, rounded DOWN to a
whole barrel/load — then grows it back one unit at a time. But when that
first estimate rounds to **0** (`budget·desired < cost₀·unit` — the budget
is worth less than one whole unit *at the desired scale*), the function
early-returns **0/0**: it buys nothing, even though a single barrel/load
would in fact be affordable. So pressing "buy Max" with just under a unit's
worth of gold buys zero, not one — the proportional seed is a heuristic, not
a floor, and retail never falls back to "try one unit."

The shrink loop's divisor `cost₀` is the *original* (desired-amount) cost,
held fixed across iterations — the step is a constant `budget/cost₀`, not a
re-derived secant. All arithmetic is 64-bit (`__allmul`/`__alldiv`) because
`amount·budget` overflows 32 bits.

> 📍 r2 `pdf @ 0x52f3e0`. Ported: `src/economy.c econ_solve_affordable`,
> host-tested; consumed by `src/trade_op.c trade_op_buy`. See quirk #80
> (the buy-side edge cases the price it inverts is built from).

## 83. The CONVOY buy has its own inline affordability shrink — 32-bit, so it can overflow — instead of reusing the 64-bit solver the ship/office buys call

The ship buy (`op_ship_buy_goods@0x537450`) and office buy (`op_office_buy_goods@0x53d3c0`) both invoke
`price_buy_affordable@0x52f3e0` (quirk #82) — a **64-bit** `__allmul`/`__alldiv` solver — when
the merchant can't afford the whole amount. The **convoy** buy
(`op_convoy_trade@0x539300`, buy branch) does NOT: it inlines its own shrink loop, and
that loop does the proportional step in **32-bit signed** arithmetic:

```
0x539584  imul eax, esi     ; eax = gold * amount   — 32-bit, TRUNCATES
0x539587  cdq
0x539588  idiv edi          ; eax = (gold*amount) / cost
          → round DOWN to unit (÷200 / ÷2000 via 0x51eb851f / 0x10624dd3)
          → cost = econ_price_buy(good, town, amount)   ; re-price
          while (gold < cost)                            ; loop until affordable
```

Two ways this differs from the solver it declined to call:

1. **Overflow.** `gold * amount` is a 32-bit `imul`, so a rich merchant
   buying a large quantity (`gold·amount ≥ 2³¹`) wraps to the low 32 bits and
   the step goes haywire — the exact failure `price_buy_affordable@0x52f3e0` uses 64-bit math
   to avoid (quirk #82's closing note). Latent in normal play (convoys rarely
   pair huge gold with huge single-good demand) but it IS the original
   behavior, so the port replicates it with a defined `(int32_t)((uint32_t)
   gold * (uint32_t)amount)` wrap.
2. **Re-derived step, no grow-back.** Each iteration recomputes
   `amount = gold·amount/cost` from the *current* (already-shrunk) amount and
   its freshly-priced cost — a secant-ish iteration — and simply loops until
   affordable. There is no unit-by-unit grow-back and no "seed rounded to 0"
   early-out; if the shrink lands on 0 the member just buys nothing and the
   walk stops.

The shrink runs **per convoy member**: each owner-matching member prices its
own free-hold chunk against the merchant's *running* gold (decremented as
earlier members buy), so a convoy spends down its owner's purse ship by ship.

> 📍 r2 `pd @ 0x539571`. Ported: `src/trade_op.c trade_op_convoy` (buy
> branch), host-tested. Contrast quirk #82 (the 64-bit solver the ship/office
> buys use); same price model, quirk #80/#79.

## 84. The trade window builds TWO synced-op families off the partner-type field — the six ported trade ops are only ONE of them

The CTradeParchment key/click handler `ui_trade_window_handle_input@0x4a8cf0` does not have a single
"buy/sell" path. It fans out on the partner-type field `window+0xf0` into
three routing blocks that submit **two distinct op families**:

| partner | "block C" type → the six ported trade ops | "block A/B" type → a second family |
|---------|-------------------------------------------|------------------------------------|
| ship    | 1  (→ opcode 1 / 2)                        | 0  (→ opcode 8, buy/sell flag)     |
| convoy  | 4  (→ opcode 0x19 / 0x1a)                  | 3  (→ opcode 0x1b)                 |
| office  | 2  (→ opcode 0x58 / 0x59)                  | 5  (→ opcode 8)                    |

Block C — the direct ship↔town / convoy↔town / office↔town trade — is the
one the RE (trade-window.md), `op_dispatch`, and `trade_op.c` describe, and
the one `src/trade_window.c` ports. Its six opcodes were VERIFIED against the
dispatcher jump table `0x537030` (case 1→`0x537340`, 2→`0x537450`,
0x19/0x1a→`0x539300`, 0x58→`0x53d2b0`, 0x59→`0x53d3c0`).

The second family (blocks A `0x4a8f04` / B `0x4a91e1`) submits opcodes **8**
(dispatcher case → `0x538100`), **9** (`0x538210`), **0x1b** (`0x5396b0`),
with a direction byte at op+0xe. **It is the WAREHOUSE TRANSFER — moving cargo
between a ship and its own office (Kontor), with no gold and no price curve** —
which is why it only appears for the "you have an office here" partner modes
(ship 0 / convoy 3 / office 5).

`op_ship_transfer_goods@0x538100` (opcode 8, decoded) is the ship↔office move: resolve the ship's
own office at the ship's current town (`0x5308a0(ship.owner, ship.town)`), then

- **op+0xe != 0** — office → ship: clamp `amount` to the ship's free hold
  (`0x5182b0`) and the office stock (`office+4+good*4`), add to the ship
  (`0x5180c0`, carrying the office's avg price `office+0x3b8+good*4`), drop the
  office stock;
- **op+0xe == 0** — ship → office: clamp to the ship's hold of the good
  (`ship+0x54+good*4`), drop it, add to the office (`0x4ff6f0`, carrying the
  ship's avg price `ship+0xb4+good*4`);

then reweigh the ship (`0x5182b0` + `0x517770`). **0x1b** (`op_convoy_transfer_goods@0x5396b0`) is the
CONVOY variant — the same move distributed across the convoy's owner-filtered
member ships (deposit dumps each member's whole hold in list order; withdraw
fills each to a whole-unit multiple of its free hold). **0x09 is NOT a goods
transfer at all** — it is the ship OUTFITTING transfer (fittings + auxiliary), a
THIRD thing with its own record layout; the pm101 guess that "9/0x1b are the
convoy/multi variants" was half wrong (see quirk #85). No merchant gold, no
`econ_price_*` — a free in-Kontor logistics move, distinct from the market trade.
**PORTED (pm102): the goods transfer (opcodes 8 + 0x1b) is `src/warehouse.c`**,
composing the ported ship reweigh/add-cargo primitives + a per-unit ship/office
stow (`ship_stow_cargo` = `0x5180c0`, `office_stow_cargo` = `0x4ff6f0`), over the
`trade_office_t` view + the `resolve_office` seam; `op_dispatch` routes both with
the re-purposed field layout; host-tested.

**The second family re-purposes the op-record fields.** Where the trade family
packs good@+8 / partner@+0xa / town@+0xe, opcode 8 reads **ship@+8** (stride
0x180, bounded by the ship count `0x6dd894`), **good@+0xa** (`< 0x18`),
**direction@+0xe**, amount@+4. So the record layout is opcode-family-specific —
you cannot decode an op without first knowing which family its opcode belongs
to.

**The trap:** the opcodes look adjacent (8 vs 1/2, 0x1b vs 0x19/0x1a) and the
window builds both with near-identical code, but they are NOT the same
transaction — nor the same record layout. An op with opcode 8 is not "a ship
trade" — do not route it through the ported `trade_op.c`. The initial pm96 read
("`ui_trade_window_handle_input@0x4a8cf0` builds a 16-byte op") saw only one family and missed this fork.

> 📍 r2 `pdf @ 0x004a8cf0` (the three blocks) + `pdf @ 0x00538100` (opcode 8) +
> `pdf @ 0x005396b0` (opcode 0x1b) + the jump table at `0x537030`. Block C
> (market trade) ported: `src/trade_window.c`; the warehouse GOODS transfer
> (opcodes 8 + 0x1b) ported: `src/warehouse.c`. Opcode 9 (fittings) stays an
> unported seam — quirk #85. See trade-window.md §"Two op families".

## 85. The warehouse family's third opcode (9) is not a goods transfer — it's the ship OUTFITTING move, with a fourth op-record layout

Quirk #84 found the trade window's second op family (the ship/convoy↔office
warehouse transfer: opcodes 8, 9, 0x1b). pm101 guessed "9/0x1b are the
convoy/multi variants" of the ship transfer 8. Decoding both proved that half
wrong. **0x1b (`op_convoy_transfer_goods@0x5396b0`) IS the convoy variant of 8** — same moneyless
goods move, distributed across a convoy's owner-filtered members. **But 0x09
(`op_ship_transfer_weapons@0x538210`) is a different subsystem entirely: the ship OUTFITTING
transfer** — installing / removing *fittings* (cannons and upgrades, the
`ship+0x13c` equipment slots) and *auxiliary units* (`ship+0x154`) against the
office's fitting inventory (`office+0x124` per type) and aux pool
(`office+0x2bc`), sized by the fitting weight table `k_ship_weapon_weight@0x672cb4`.

The tell is in the record: opcode 8/0x1b read amount@+4, partner@+8, good@+0xa,
dir@+0xe. Opcode 9 reads a **town byte @+8 whose high bit is the direction**
(`(op+8 & 0x80000000)` picks install vs remove — the direction is NOT at +0xe),
a ship idx @+0xc, and it branches on **amount@+4 ≤ 5 vs > 5** to pick *fittings*
(a type 0..5) vs *aux* — a fourth distinct interpretation of the same 5 dwords.
The light/heavy fitting split (weight `< 2000` fills single equipment slots;
`≥ 2000` claims paired slots, writing a `6` sentinel into the odd half) ties
into the same `equipment[24]` model `ship_reweigh` already reads for its hold
penalty.

So "the warehouse family" is really **two goods-transfer opcodes (8, 0x1b,
`src/warehouse.c`) plus one outfitting opcode (9, `src/outfitting.c`)** — the
outfitting op needs the office fitting-inventory model + the weight table, none
of which the goods transfer touches. Do not fold opcode 9 into `warehouse.c`;
it is its own thing.

> 📍 r2 `pdf @ 0x00538210`. The equipment slots + weight table are the same the
> ship fitting model uses (`ships-convoys.md`, `ship_reweigh`). PORTED (pm103):
> `src/outfitting.c`, wired into `op_dispatch` as `OP_XFER_FIT` with a fourth
> `op_make_outfit` record layout; host-tested. See quirk #86 for its clamp/
> inventory oddities.

---

## 86. The outfitting transfer clamps with an UNSIGNED compare of a SIGNED division — so an over-full ship reads as "unlimited hold"

`op_ship_transfer_weapons@0x538210` (the ship outfitting transfer, opcode 9) sizes each fitting/aux
install against the ship's free hold: `count = min(count, free_hold / weight)`.
The division is a signed `idiv` (free hold can be **negative** — an
over-capacity ship), but the min is compiled as an **unsigned** compare
(`cmp/jbe`, `0x53853c`/`0x5384c8`). So when `free_hold < 0`, `free_hold /
weight` is a small negative that reinterprets as a huge unsigned, and the clamp
does NOT restrict — an over-full ship can still be fitted out, bounded only by
the office's stock and the free equipment slots. The aux install's `free_hold /
10` clamp has the identical shape. (A naive signed-min port would instead clamp
`count` to a negative and install nothing — the opposite behaviour.)

Two more oddities in the same handler:
- **The office's fitting inventory is WEIGHT-denominated.** `office+0x124 +
  type*4` is not a count — it is a total weight: the available count is
  `stock / weight[type]`, and each unit moved is `± weight[type]`. A Kontor
  holding "3 light cannons" (weight 1000 each) stores **3000**, not 3.
- **The light-fitting REMOVE runs a provably-dead second pass.** After the
  first high→low slot scan removes every match up to `count`, an identical
  second scan runs; by then every removable slot is already `0xff`, so it can
  never remove anything the first pass didn't. The port keeps a single pass.

> 📍 r2 `pdf @ 0x00538210`. Ported: `src/outfitting.c` (`clamp_by_div` = the
> unsigned-min-of-signed-div; host-tested incl. the negative-hold edge). The
> fitting weight table is quirk #81's `0x672cb4` (`{1000,1000,2000,2000,2000,
> 1000}`). See quirk #85 (the fourth record layout) + `findings/trade-window.md`.

---

## 87. The trade window's office/outfit mode (block A) moves 4 non-trade "supply" goods (ids 20..23) in a flat ×10 unit — and the warehouse handler DOES admit them

`ui_trade_window_handle_input@0x4a8cf0`'s block A (partner type **5**, `0x4a8f04`) is the parchment's
office/OUTFIT view for one ship. It has two sub-loops that share the `ebp` row
counter, and both hold surprises:

- **The 4-good PROVISION loop (opcode 8, `ebp` 0..3).** The good id is NOT the
  row — it is `byte [0x69854c + ebp]`, a fixed 4-entry table = **{0x14, 0x15,
  0x16, 0x17}** = goods **20..23**, the four slots at the tail of the 24-wide
  ship/office ware arrays (`ship+0x54`, `office+0x4`) that are BEYOND the 20
  tradeable goods. Their quantity uses a **flat ×10** unit: `amount =
  display_qty × 10` internal units — NO barrel-flag branch, NO ×200/×2000
  conversion, NO load floor (contrast block B/C). The withdraw free-hold clamp
  works directly in internal units (`free = hold_capacity − hold_current×200;
  if qty×10 > free, qty = free/10`). This matches `ships.c`'s `ship_ware_unit`,
  which already returns **10** for `good >= ECON_NGOODS` ("supply slots"). So
  these four goods are moneyless provisions (food / ship stores) shuttled
  ship↔Kontor, distinct from the market economy.

  **Correction:** `warehouse.c` (pm102) had narrowed its handler's good gate
  from retail's `good < 0x18` to `good < ECON_NGOODS` (20), on the stated
  premise that "the supply slots 20..23 are never window-built for a warehouse
  op." Block A **disproves that** — it window-builds opcode-8 transfers for
  exactly those goods. The gate is restored to retail's `< 0x18` (=
  `TRADE_NWARES`), and `wh_unit` grows the same `>= ECON_NGOODS → 10` supply
  branch, so the provision transfer now moves end-to-end.

- **The fitting/aux loop (opcode 9, `ebp` 4..10).** The fitting TYPE is `ebx =
  ebp − 5`, so the SEVEN rows carry types **−1, 0, 1, 2, 3, 4, 5**: the first
  row (`ebp = 4`) is type **−1**, the AUXILIARY row — and −1 (`0xffffffff`)
  routes to aux mode precisely because the outfitting handler's fitting-vs-aux
  test is an UNSIGNED `>= OUTFIT_NFITTINGS(6)` compare (quirk #86). The build
  side reads the per-row count Max from a widget struct `esi + ebp*4 + 0x6dc`:
  `[+0x1c]` = installable (buy column), `[+0]` = removable (sell column).
  INSTALL is the buy column (op's town|dir dword left clear); REMOVE is the
  sell column (`edx = window+0xf8; or edx, 0x80000000` — direction in **bit
  31** of the town field, quirk #85). In this mode `window+0xf4` is the SHIP
  being outfitted (not an office-owner merchant).

> 📍 r2 `pdf @ 0x004a8cf0` (block A `0x4a8f04..0x4a91d3`) + `px @ 0x69854c`;
> Tick `ui_trade_window_tick@0x4a81b0` cross-checked for the per-row Max arrays. Ported:
> `src/trade_window.c` (`trade_window_build_office_goods_op` opcode 8 +
> `trade_window_build_outfit_op` opcode 9), completing `ui_trade_window_handle_input@0x4a8cf0`'s
> op-derivation for all three blocks (C pm101, B pm104, A this session);
> `src/warehouse.c` gate/`wh_unit` restored; host-tested. See
> `findings/trade-window.md` §"The op-builder".

## 88. Every trade credits a saturating merchant "turnover" total and nudges a per-(merchant,town) FAVOUR float — a sale RAISES it, a purchase LOWERS it

`merchant_book_sale@0x4f8690` (post-SALE) and `merchant_book_purchase@0x4f8840` (post-BUY) are the bookkeeping
tail EVERY one of the six trade Operations runs after the goods + gold move
(ship/convoy/office × sell/buy — all five call sites confirmed, all pass the
`flag` arg as 0). Both are `__thiscall` on `this` = merchant[owner] with stack
args `(int town, int good, int money, int amount, int flag)` — the `owner`
being ship->owner / the convoy owner / office->owner. They do two things:

1. **Saturating lifetime turnover.** `money` (gold received / cost paid) is
   added to a merchant accumulator that (re)initialises from `money` when it is
   `<= 0` and otherwise adds unless the sum would pass `INT32_MAX`
   (`0x7fffffff - acc < money` → clamp). Sale and buy have their own accumulator
   PAIR — `flag` picks which (merchant `+0x49c`/`+0x4b0` sale, `+0x4a0`/`+0x4b4`
   buy); every trade-window op passes flag 0, so `+0x4b0`/`+0x4b4` are reserved
   for some non-trade caller.

2. **The per-(merchant,town) FAVOUR delta** (`merchant + town*12 + 0x124`,
   dword[0], a float — a 3-dword-per-town record of which only [0] is touched
   here). A **SALE adds** it (`fadd`), a **PURCHASE subtracts** it (`fsubr`):

   ```
   thr  = *(i32)(town + good*16 + 0x4f4)        ; the T1 price breakpoint
          (BUY halves it: sar 1)
   diff = thr - town.stock[good]                ; headroom; <= 0 ⇒ no favour move
   frac = min(amount, diff) / thr / town[+0x2d4] * merchant[+0x464]
   if (town[+0x2c8] & 0x1000) && good <= HI: frac *= 2   ; HI = 0 sale / 2 buy
   if (town[+0x2c8] & 0x8a18):               frac *= 1.5
   term = town[+0x2e0]*W[good][2] + town[+0x2dc]*W[good][1] + town[+0x2d8]*W[good][0]
   favour ±= term * frac
   ```

   `W` = the per-good weight table `0x672e10` (20 goods × 3 float32, mostly
   small multiples of 1/3). The three town demand fields `+0x2d8/+0x2dc/+0x2e0`,
   the divisor `+0x2d4`, the flags `+0x2c8`, and the merchant scale `+0x464` are
   opaque without the full 0x9f8 town / 0x650 merchant records; the ARITHMETIC
   is transcribed verbatim.

**Two subtleties a naive port gets wrong.** (a) The `×2` gate fires when flag
bit `0x1000` is **set** (not clear — the `test/je` reads as "skip when clear"),
and its GOOD range differs by side: sale doubles good 0 only, buy doubles goods
0..2 (the food staples). (b) The two functions read town stock at **opposite
points** relative to the stock move: the sale bookkeeping runs BEFORE the town
stock rises (`0x537420` call precedes the `+= amount` at `0x537449`), the buy
bookkeeping runs AFTER the town stock drops (`0x5375d3` decrement precedes the
`0x4f8840` call) — so both see the town's stock at its post-this-trade-lower
value. The port preserves this by firing `record_sale` before / `record_purchase`
after the `town->stock` mutation (already the case in trade_op.c).

> 📍 r2 `pdf @ 0x004f8690` / `0x004f8840`; call sites `0x537420` (ship sell) /
> `0x5375f7` (ship buy) / `0x539458`+`0x539649` (convoy) / `0x53d36e` (office
> sell) / `0x53d525` (office buy); weight table `pf 60f @ 0x672e10`. Ported:
> `src/trade_book.{c,h}` (`trade_book_sale`/`trade_book_purchase` + the
> `record_sale`/`record_purchase` adapters), wired through trade_op.c's
> owner-carrying callbacks; host-tested (`tests/test_trade_book.c`, 40 checks).
> See `findings/trade-window.md` §"The town-side bookkeeping".

## 89. `GAME_WORLD` owns three parallel entity arrays — and the offices are not id-keyed but a per-town singly-linked chain, found by (town, owning-merchant)

The runtime economy lives in three heap arrays hanging off the fixed `GAME_WORLD`
struct (`0x6de4a0`), all addressed `*(GAME_WORLD + off) + id*stride`:
**towns** `+0x68` stride `0x9f8`, **offices** `+0x74` stride `0x44c`,
**merchants** `+0x78` stride `0x650`; counts at `+0x10` (towns) / `+0xa`
(merchants). The much-cited `0x6de508` is simply **`*(GAME_WORLD+0x68)`** —
the towns pointer field, not a separate global (there is no absolute *store* to
`0x6de508`; the write is `mov [this+0x68], eax` in the `this`-relative
initializer, so the literal never appears — likewise the counts). The merchant
accessor `merchant_at@0x5303c0` is a pure `id*0x650 + [gw+0x78]`.

The **offices are the trap**: unlike towns/merchants they are **not** a flat
id-keyed array. They are a pool of `0x44c`-byte records organised as **one
singly-linked chain per town**, so an office is resolved by the pair
`(town, owning-merchant)`, not by an id. Each town's chain head is a u16 office
index in the town record (`town+0x784`); each office's chain-next is `office+0x2ca`;
the owner is `office+0x2c4`, town `office+0x2c6`. A "null index" sentinel at
`GAME_WORLD+0x8` terminates a chain (`head`/`next` `>= sentinel` = end). The
lookup `office_find@0x5308a0(GAME_WORLD, town, merchant, alloc_flag)` walks that chain;
**all six trade Operations call it with `alloc_flag = 0`** (the read path). At
most one office per merchant per town.

The `alloc_flag != 0` path is a lazy grow-and-insert allocator that is
**UI/state-entangled** — it reallocs the office block (per-slot ctor
`office_ctor@0x4febb0`), threads a free list (`GAME_WORLD+0x7e`, `office+0x2c8`, distinct
from the chain-next `+0x2ca`), and fires **local-player minimap office-marker
draws** (`town_view_place_building@0x590680`/`town_view_set_build_progress@0x5891c0`, gated on the local player `[0x6dfc14]`
+ the live scrollmap `[0x6e51ac]`) plus a global side-table poke. New offices
are a sim event (a merchant first opening a Kontor), never something the trade
Op read path triggers — so the port omits it (documented boundary).

> 📍 r2 `pdf @ 0x5303c0` (merchant accessor) / `pdf @ 0x5308a0` (office
> directory; read path `0x5308a0..0x530975`). Ported (read path): `src/office.{c,h}`
> `office_find`, host-tested (`tests/test_office.c`, 23 checks). Full model:
> `findings/economy-records.md`.

## 90. Save/`.rou` files share one bitstream-LZSS codec whose header sign picks compressed vs stored, and whose count/offset masks are one `2^n−1` table (not two)

Every `.pat`/`.pst` save member and every `.rou` trade-route file is packed with
the same routine, `lzss_decompress@0x6387e0` (@ 0x6387e0). Two load-bearing subtleties a
naive port gets wrong:

1. **The `int32` length header is signed and tri-state.** `> 0` = compressed
   (value = exact decompressed length); `< 0` = **stored** (`-header` verbatim
   bytes follow); `== 0` = empty. The state loader `save_game_load@0x5476e0` *also* reads
   the header itself for `malloc(header & 0x3fffffff)` (top two bits are codec
   flags) and only routes `header > 0` through the codec — but the codec
   function honours all three, so a faithful port must too.
2. **The count-continuation loop uses ONE `2^n−1` mask table for both the mask
   AND the all-ones terminator test** (retail `[ecx*4 + 0x6c7bcc]`, read twice
   per group). The independent `p3-lib/p3-rou` reference splits this into two
   tables and carries a transcription typo (`BITMASKS_TABLE_2[13] = 0x1ff`
   where the pattern demands `0xfff`); because retail reads the *same* table for
   both, the values can never disagree. Derive the masks arithmetically
   (`(1u<<e)-1`) and the bug can't exist.

The bitstream is LSB-first over 32-bit LE words (== LSB-first over the byte
stream, so no 4-byte over-read needed). Back-references copy byte-at-a-time so
overlapping runs replicate (LZ77); the offset table `DEC @ 0x6c7b68` gives
prefix-free distance ranges. Ported: `src/savegame.{c,h}` `savegame_decompress`,
host-tested against real `missav\*.pat`/`.pst` (`tests/test_savegame.c`, 39
checks). Full chain + fixtures: `findings/save-game-format.md`.

## 91. The saved price thresholds are DISCARDED on load — `town_update_price_thresholds@0x528070` re-derives all four bands from flags + consumption + production, and the save's town/class bytes rebuild two GAME_WORLD tables

Two things the `.pat` towns block (`game_world_read@0x52fb60` → per-town `town_read@0x51b520`)
does that a naive "copy the record" port gets wrong:

1. **The per-good price thresholds T[0..3] (`town+0x4f0`, 4×i32 × 24 slots)
   are derived data.** Block A (`town_economy_read@0x527ac0`) copies the 0x180-byte
   threshold region from the save — then immediately calls `town_update_price_thresholds@0x528070`
   with `loaded = (T0[grain] > 1)`, which **overwrites every band**: base
   T0/T1 from a status-flag mask (`town+0x2c8`, masks `0x4000a10`/`0x1000`/
   `0x8`), scaled by (business + citizen consumption + 1) per good; supply
   slots 20..23 from citizen consumption ×7 + a market-size term
   (`(town+0x2d4)*10/200`, doubled under flags `0x810`); T2 = T1 +
   production×10, T3 = T0 + T2; fixed civic bumps (wine/grain scaled by
   GAME_WORLD byte +0x1 modes 8..0xb); population-gated bricks shaping
   (`town+0x968 < 301`); and absolute floors 1000 (barrel-goods) / 10000
   (load-goods, the 0x672c14 table) with monotone band separation. So the
   bands the trade window prices against are a pure function of the loaded
   *inputs*, not the saved threshold bytes. (The `g_town_sides@0x6df270` bonus branch
   inside it is dead on load — `game_world_read@0x52fb60` frees + NULLs that array
   *before* the towns loop.)

2. **The two 40-entry GAME_WORLD byte tables at +0x18 / +0x40 (absolute
   `0x6de4b8` / `0x6de4e0`) are loaded twice.** The world header
   copies both 0x28-byte tables verbatim; then every town record re-writes
   its slot's entries from its own bytes (`gw[0x18+slot] = town+0x2c1` (town
   id), `gw[0x40+slot] = town+0x2c2` (class)) — the shipped saves agree 1:1,
   which the host test uses as a cross-check. The slot byte itself
   (`town+0x2c0`) is loaded from the save and then overwritten with the
   array index by the towns loop.

Also of note: each town record and each of its five sub-blocks is preceded by
one **tag byte** the reader skips blind (0x7f throughout the shipped saves),
and the town list nodes' +0xc..+0x13 payload is **big-endian** (the only BE
fields met in the format so far; `town_wall_node_read@0x50fd40` assembles them byte-wise).

> 📍 `game_world_read@0x52fb60` (towns/economy block), `town_read@0x51b520`
> @ 0x51b520 (town record), `town_update_price_thresholds@0x528070` (threshold recompute),
> `town_economy_read@0x527ac0`/`storage_read@0x52df20`/`town_tavern_read@0x525e30`/`town_buildings_read@0x51ec10`/`shipyard_read@0x52a2b0`/
> `town_council_read@0x528870`/`town_business_read@0x510070`/`town_wall_node_read@0x50fd40` (sub-blocks). Ported:
> `src/worldsave.{c,h}`, host-tested vs `missav\1.pat`+`2.pat`
> (`tests/test_worldsave.c`, 1713 checks). Byte map:
> `findings/save-game-format.md`.

## 92. The merchant record's turnover block has a NEVER-WRITTEN hole at +0x47c, the save's block markers are a discarded 0xAFFE sentinel, and GAME_WORLD inlines the timer-slot array at +0xb10

Three structural traps in the `.pat` main-state walk beyond the towns block
(quirk #91):

1. **The merchant turnover block is NOT a contiguous dword run.** The save
   span is 0x6c contiguous bytes, but the record destinations are 4 dwords
   (+0x468..+0x474), **two u16s** (+0x478, +0x47a), then 22 dwords
   (+0x480..+0x4d4) — merchant+0x47c is never written by the deserializer.
   A "copy 0x70 bytes" shortcut desyncs the cursor by 4 and shifts every
   later field; the corruption stays *self-consistent-looking* for
   merchants whose tails are zeros and only blows up several records later
   (exactly how it presented in the port — caught by the 0xAFFE landing
   oracle). Related legacy trap: the 10 per-merchant route arrays advance
   the cursor by `len*2` bytes normally but only **4 bytes** for ver<0x7b
   (while still copying `len*2`) — bug-compatible retail behaviour.

2. **The inter-block "length" dwords are a discarded sentinel.**
   `save_state_read@0x549f40` reads a dword before each sub-block into a dead local;
   v0x82 writers emit `0xAFFE` (German: monkey) there and in the version
   dword's low u16. They are *markers*, not lengths — but that makes the
   post-block cursor landing on `fe af 00 00` a byte-exact whole-block
   oracle, which the host test pins for both fixtures.

3. **GAME_WORLD embeds two more save-visible regions**: a 0xa00-byte blob
   at +0xe8 (+ 8 slot bytes at +0xae8, each non-0xff slot followed by a
   0x28-byte block — `presence_read@0x5351d0`, `this = gw+0xe8`), and the **inline
   16 x 0x2c slot-object array at +0xb10** (`expedition_town_read@0x52bbe0` per slot:
   0x1c-byte head + u16 count + count x 0x10-byte intrusive-ring entries;
   modern saves load 15 slots, ver<0x81 additionally reads-and-discards 3
   into a stack temp). The +0xb10 array is the "15-slot array +
   tick-expiring list" `expedition_town_daily@0x52d7d0`'s tick callee reads —
   game-world-tick.md's missing data model, now located and loaded (empty
   in every shipped fixture).

> 📍 `merchant_read@0x4f4100`/`merchant_core_read@0x4f6fa0`/`merchant_base_read@0x4f6240`/`known_towns_read@0x534830` (merchant),
> `office_read@0x4feff0` (office), `town_side_save_read@0x633730`/`siege_save_read@0x627ad0` (townext + AI
> trader), `presence_read@0x5351d0`, `expedition_town_read@0x52bbe0`, `agreement_read@0x533da0`. Ported:
> `src/worldsave.{c,h}` (tests/test_worldsave.c, 1881 checks). Byte map:
> `findings/save-game-format.md`.

## 93. The `.pat` AI-player block is the pirate controller: a save byte picks the class (0x1e98 vs the 12 KB 0x2f24), units chain through a save-loaded next table, and the manager keeps a pirate↔prey ship-relation table replayed as dedup-updating registrations

Found porting `battle_mgr_save_read@0x611ae0` (the sixth `.pat` sub-block) — the serialized
state of the **Class11 manager singleton @ 0x6e55d0**, the object
`battle_mgr_tick@0x6127c0(1)` ticks every world tick (quirk #67). The shipped fixtures
identify the payload: missions 6/7 + tutorial 4 each carry ONE player object
whose units control the scenario's PIRATE ships ("Pirat 1..3",
"Fenrizwulf", "Flotte Minna", "Herr der Winde" — owner 0xff, state 0x12),
so the "AI player" of this block is the pirate/freebooter controller, not
the AI merchant (that one lives in the townext-embedded 0x650 object,
quirk #91 era).

1. **A byte in the save picks the C++ class** (ver >= 0x46): 0 allocates
   the 0x1e98 base (vtable `PTR_FUN_0067ad44`), non-0 the 0x2f24 extended
   class (vtable `PTR_LAB_0067aaa0`, +29 prefix bytes of strategy slots);
   deserialization then goes through the VIRTUAL `vtbl+0x10`, and the
   class predicate `vtbl+0x28` (returns 0/1) silently switches the
   per-unit sub-objects between 0x164 and 0x1168 allocations mid-walk.
   Every shipped fixture uses class 0 — the extended class and the
   auto-route records (0x38 B, bitmask-gated) ship transcribed but
   fixture-unexercised.

2. **Two unit chains thread through a save-loaded table.** The player
   stores two chain heads (+0x10 / +0x65c) and an n_all-sized u16 next
   table; each unit's first payload dword (unit+0x4, via the embedded
   `battle_mover_save_read@0x6263d0` record) is the controlled SHIP index. Chain 1 = the
   pirate ships; chain 2 = CAPTURED merchant prizes (mission 7: ship 137
   "Grote Marie", owner merchant 32, state 0x14). A unit's armament class
   (unit+0x13c) is DERIVED on load from the live SHIPS array's 0x18
   armament slots through two weight tables (0x672cd0 / "  MM`:" /
   0x672ce4) — another loads-from-an-earlier-block dependency like the
   quirk-#92 ship recount.

3. **The manager's +0xc30 table is replayed, not bulk-loaded** (ver >
   0x32): the save stores key → {u32 value, u8 flag} lists, and retail
   re-inserts each pair through `battle_mgr_note_pair@0x612a20`, which UPDATES the flag in
   place when the value is already present (growth: keys in 100-slot
   granules, lists in 10s). Mission 7 carries symmetric pirate↔prey ship
   links there (96/98 ↔ 136, flag 0xf5) — a ship-relation matrix.

> 📍 `battle_mgr_save_read@0x611ae0` (call site 0x54a1a3, ecx = 0x6e55d0);
> ctors `battle_ctor@0x603a70`/`unit_set_ctor@0x618f10`; deserializers `battle_save_read@0x604600`
> (base) / `battle_town_save_read@0x5fbf30` (extended prefix); unit `battle_unit_save_read@0x61a880` +
> `battle_mover_save_read@0x6263d0`; route `battle_shot_save_read@0x602ef0` (ctor `battle_shot_ctor@0x602a90`); regs
> `battle_mgr_note_pair@0x612a20`. Ported: `worldsave_aiplayers_read`
> (`src/worldsave.{c,h}`; tests/test_worldsave.c). Full map:
> `findings/save-game-format.md`.

**Runtime-observed (probe wave 6, 2026-11-14: rd-campaign-blackdeath, `save:80e4801df1a6`).** A fresh "Mission: The
Black Death" start (Gdansk, 9 Mar 1349) has count u8 0x6e59d4 (+0x404) = 1, the class-0 player (vtable 0x67ad44),
n_all = 3: chain 1 = ships 103 → 144 (owner 0xff, status 0x12), chain 2 = ship 137 (owner 32, status 0x14), the
+0xc30 table 200 slots. An in-game save + load (Campaign tab) restores the same player address and units; the +0xc30
table is a new allocation (replayed). Left running, ship 137 goes 0x14 → 1 and the player is freed: the count is 0
by 12 Mar — only a save in the first ~3 days carries the unit. The load also builds the player's **node graph**
(the 0x618f10 base, +0x18..+0x5a; grow `0x61a1d0`: +32 nodes / +64 half-node slots / +1 zeroed layer; add `0x619450`:
type, owner u8, two u16 pairs, pushed on two doubly linked half-node lists): two nodes per live slot of each 0x40-slot
table (types 3 / 5 and 2 / 4; the second = the first's box ±200), two per unit (types 0 / 6; ids in the n_all tables
+0xa74 / +0xa78), one per route (type 1, from the route ctor `0x602a90`). Mission 7: 48 nodes (cap 64, 2 layers).
Earlier ports took these for global nav state and skipped them; the compare-after check showed they live in the
player. Ported in `worldsave_aiplayers_read` (aigraph_*). "Rise of the Hanseatic League" starts with 0 (one run
showed 1 for a moment on day 6: a battle object).

**Every campaign entry (probe wave 7, 2026-11-14: rd-missions-start-1..3, rd-missions-load-1/2).** Count at the start
(one game day in): The advancement 0, The flying trader 0, Reorganisation 0, Poor Harvest 0, Tutorial part 1 0;
**Mission: The Fire 1** — a class-0 player (vtable 0x67ad44), chain 1 = units for ships 101 / 99 (owner 0xff, 0x12),
chain 2 = ship 115 (owner merchant 29, status 0x14: a prize); freed by day 2 (ship 115 → 0xf). Only `fire0` (saved
at the start) carries it; loaded back, the player is at a new address with the same units. A battle in the manual
view keeps the object alive throughout (rd-battle-manual, ships-convoys.md).

## 94. The last `.pat` sub-block is the NAMES block — 40 town names retail reads PAST, three 20-slot custom lists with a 0x17-char write clamp, and a christened-ship pool whose offset table is REBUILT on load; the final 0xAFFE is the file's last dword

Found closing `save_state_read@0x549f40` (the seventh sub-block, `names_read@0x511e30` — the
name-table singleton @ 0x6ddaa0):

1. **The save's 40 town-name strings are dead data**: retail walks past
   them and re-derives the per-town global name pointers
   (`0x6dd960`/`0x6dda00`) from the ASSET name pool through the
   quirk-#91 slot→id table — the same read-past-never-store pattern as
   the gw+0xe4 node blobs.
2. **The three '#'-terminated custom-name lists** land in the singleton's
   list pools from asset-derived start indices, 20 slots zeroed first,
   each string copied through a `< 0x18` cursor clamp (chars beyond 0x16
   pile onto the last cell, the NUL included — effective max 0x16 chars).
   Every shipped fixture carries exactly 20/20/20.
3. **The christened-ship pool** (u16 count + u16 size + bytes — "Pirat
   1..3", "Seegurke", "Altes Fass"…) extends the name-id space
   (+0xdc = count+0x20) and its offset table is NOT saved — retail
   rebuilds it by walking the NULs (offsets[0]=0, table[count]=size).
   The post-block `names_extra_read@0x5131b0` resolver then re-canonicalizes every
   ship's name-id against the pools, with a hardcoded legacy remap for
   ids 300/0x12d/0x12e/0x12f ("Adler der See"→2, "Altes Fass"→9,
   "Willeharm"→0x124, "Sturmwind"→0x107, "Windgurke"→0x125,
   "Klabauter"→0x88, "Seepott"→0xe1, "Susanna"→0x108 …) — patch-era
   compatibility baked into the loader.
4. After the names block `save_state_read@0x549f40` reads ONE more discarded marker
   dword and returns — and that 0xAFFE is byte-exactly the LAST dword of
   every decompressed `.pat` (12/12 fixtures): the main state has no
   trailing slack at all.

> 📍 `names_read@0x511e30` (ecx = 0x6ddaa0 at the 0x54a1c8 call
> site); resolver `names_extra_read@0x5131b0` + generator `names_make_tavern@0x512d40`; merchant
> name-pointer pass `merchant_first_name@0x4f6420`/`merchant_surname@0x4f6450`; post-load bring-ups
> `ships_after_load@0x5048c0`/`route_pool_relink_ships@0x4d60b0` (cursor-neutral, unported). Ported:
> `worldsave_names_read` (`src/worldsave.{c,h}`). Map:
> `findings/save-game-format.md`.

## 95. The `.pst`'s "length bias" is a version check in disguise (leading dword + 0x50020000 == 0xb → the file starts `0b 00 fe af`), pre-0xb payloads are silently DISCARDED, and the live markers are the double-monkey 0xAFFEAFFE

Found porting `stats_read@0x54da60` (the `.pst` second half — the serialized
daily-merchant-walk / logbook singleton @ 0x6dfc90, quirk #61's
`stats_daily@0x54de90` consumer):

1. **pm108's ".pst length bias" decoded**: `stats_read@0x54da60` adds
   `0x50020000` to the stream's first dword and requires 0xb — so a valid
   live `.pst` begins `0b 00 fe af`: the same 0xAFFE writer sentinel
   (quirk #92) sitting over a u16 version field. Retail 1.51 writes 0xb.
2. **Legacy versions are thrown away, not migrated**: anything != 0xb
   takes `stats_reset@0x54ddf0` — free every list and record, zero the header,
   never touch the payload. All five shipped tutorial members are v8, so
   retail loads the tutorials with an EMPTY logbook/news state; their
   `.pst` payload bytes are dead data on 1.51.
3. **The v0xb walk**: six u16s (record count +0xa), four optional
   0x204-entry blob lists (flag == 1, segment chains), each list chased
   by a discarded marker dword that the 1.51 autosave fills with
   **0xAFFEAFFE** (both halves of the dword this time), then count x
   0x2310 records — 8-B header + 0x50 x 0x6c sub-records into contiguous
   0x70 slots (+0x8, groups 0x20/0x18/0x18) + u16-counted 0x6c extras
   chained at +0x2308/+0x230c — and one final marker, after which the
   real autosave keeps exactly 1 byte of slack.
4. **The retail autosave doubles as a free fixture**: `save/Ein/AUTO.pat`
   (version 0x85 — above every shipped mission, exercising the >0x82
   side of all `.pat` version gates; parses zero-slack through all seven
   blocks) + `AUTO.pst` (the only v0xb source). Both wired as optional
   content-agnostic test fixtures.

> 📍 `stats_read@0x54da60` (ecx = 0x6dfc90 @ 0x547b27); legacy reset
> `stats_reset@0x54ddf0`; list reader `stats_town_list_read@0x54d100`; record reader
> `stats_merchant_read@0x54ccc0` + `stats_entry_read@0x54c500` (0x6c memcpy); ctors `stats_merchant_init@0x54ca20`/
> `stats_town_node_init@0x54d010`. Ported: `worldsave_pst_read` (`src/worldsave.{c,h}`).
> Map: `findings/save-game-format.md`.

## 96. The daily economy tick is an office→merchant income pipe with a shared town/office `+0x2c6` that means different things per record type, a town timestamp packed into a field's high 3 bytes, and a monthly standing-decay float distinct from the trade favour

`game_world_daily_economy@0x5315c0` (the case-0 once/day callee, quirk #63) + its cluster
(`town_monthly_update@0x52a020`/`00500820`/`005006f0`/`00529f90`/`004f9220`) — the daily
town/office economic tick, now fully RE'd and ported
(`src/econ_tick.{c,h}`, `game-world-tick.md`). Four load-bearing subtleties
a naive port gets wrong:

1. **`+0x2c6` is polymorphic across the shared storage struct.** Town and
   office records share the leading `0x2c0` storage layout, but past it they
   diverge — and `office_daily_wages@0x500820` reads BOTH in one expression: `office+0x2c6`
   is a **byte town-index** (`towns[office+0x2c6]`), while the town it lands
   on has a **u16 per-unit rate** at *its own* `+0x2c6`. Same offset, two
   widths, two meanings. The daily office income is
   `(office+0x2d2 + office+0x2d4 + 1) * town.u16@0x2c6`, booked to the
   owning merchant's turnover pair `+0x4a4`/`+0x4a8` (owner = office+0x2c4)
   and the office's weekly window `+0x438`.

2. **A town timestamp lives in a field's high 3 bytes; its low byte is
   reused as a weight — and the low byte is INCLUDED in the window
   compare.** `town_ledger_add@0x529f90`'s category-2 branch maintains a ~84-day
   (`0x5400`-tick) windowed sum `town+0x6f4`, resetting when
   `tick > town+0x6f8 + 0x5400`. But `town+0x6f8` is packed: high 3 bytes =
   the last-update tick (day resolution — the low byte is the intra-day
   0..255 tick, so `tick & 0xffffff00` is a day stamp), low byte = the
   weekly-average weight the driver multiplies by. Re-stamping preserves the
   low byte: `town+0x6f8 = (tick & 0xffffff00) | (old & 0xff)`. The window
   compare uses the FULL dword, so the weight byte perturbs the boundary by
   up to 255 ticks (< 1 day) — faithful ports must keep it in the compare.

3. **`merchant_decay_mayor_standing@0x4f9220` decays a DIFFERENT per-town float than the trade
   favour.** It writes `merchant + 0x120 + town*0xc` (a float, minus 10.0
   for amount ≥ 1e6 else `amount*0.0001`); `trade_book.md`'s trade FAVOUR is
   `merchant + 0x124 + town*0xc` — the very next dword. The per-(merchant,
   town) record is 3 dwords/stride 12; `[0]` (+0x120) is this monthly
   standing decay, `[1]` (+0x124) the trade favour, `[2]` (+0x128) unused.
   Don't conflate them.

4. **Ghidra elides every `__thiscall` `this`-setup in the driver**, and the
   weekly-office callee `office_weekly@0x5006f0` calls `town_ledger_add@0x529f90` with
   `this = towns[office+0x2c6]` (the office's TOWN, not the office) — the
   ledger it writes (`+0x700`/`+0x704`/`+0x6f4`/`+0x6f8`) is town-resident.
   Only a byte-level read (not the decompile) shows the receiver.

The blocker this quartet sat behind since pm81 — "no runtime town/office
data model" — fell with the save-load campaign (worldstate loads the raw
records at retail strides), so this is the first tick callee to run LIVE
over loaded state: `--load-missav 1 --econ-warp 30` evolves the mission-1
economy 30 game-days (merchant 0 turnover +1200 from office income).
Host-tested `tests/test_econ_tick.c` (49 checks, incl. the live
missav\1.pat: 1480 gold/day of office income across 24 towns / 64 offices /
37 merchants).

> 📍 `game_world_daily_economy@0x5315c0` (driver) → `town_monthly_update@0x52a020` (monthly
> town) / `office_daily_wages@0x500820` (daily office) / `office_weekly@0x5006f0` @
> 0x5006f0 (weekly office) / `town_ledger_add@0x529f90` (town ledger) /
> `merchant_decay_mayor_standing@0x4f9220` (favour decay). Port: `src/econ_tick.{c,h}`.
> Map: `findings/game-world-tick.md`. GAME_WORLD offsets: quirk #63.

## 97. The daily office-presence tracker's 8 buffers are heap pointers NOT in the save image, its distance-decay tops one above its own saturation ceiling, and its "free slot" test is `≥ merchant_count` (not `== 0xff`)

`presence_daily@0x535450` (the case-0 once/day callee, quirk #64) + its saturation
helper `presence_decay_town@0x535630` (quirk #65) + the accessors `town_distance@0x531b70`
(town-distance matrix) / `office_at@0x530400` (offices) — the per-player merchant
office-presence tracker, now RE'd and ported (`src/mtrack.{c,h}`,
`game-world-tick.md`). It maintains, per tracked merchant, a per-town
"consecutive days with no office in this town" byte counter, plus a 40-town
× 16-day rolling history. Four subtleties a naive port gets wrong:

1. **The 8 per-slot buffers are heap pointers at `SUBOBJ+0xa08` — NOT part
   of the serialized SUBOBJ image.** The SUBOBJ (`GAME_WORLD+0xe8`)
   serializes as `0xa00` history bytes + 8 slot-index bytes (`+0xa00`); the
   8 pointers (`+0xa08`) are runtime-only, and the `0x28`-byte buffers they
   point to are saved **out-of-band**, one per non-`0xff` slot (`worldsave.c`
   `blk28[]`). So a port can't walk the buffers through the image — it must
   inline them (`slot_buf[8][0x28]`) and key each to `slot_index[i]`.
   Retail's `malloc`(`0x64f7b9`)/`free`(`0x64f7e2`) then collapse to
   "set the index sentinel" + "`memset(0x0f)` on reclaim" (a fixed array
   can't OOM, so the malloc-fail branch is dead) — behavior-identical.

2. **The history refresh sanitizes one bit conditionally.** Part 1 copies
   `town+0x2c8` (a dword) into `history[town*0x40 + ((tick>>8)&0xf)*4]`, but
   first: `if ((v & 0x7c0000) >= 0x600000) v &= 0xfffdffff` — i.e. clear bit
   `0x20000` (17) when the 5-bit field at bits 18–22 reads ≥ `0x600000`
   (`and ebx,0x7c0000 / cmp ebx,0x600000` in the disassembly). Some
   encoded-subfield normalization; drop it and the ring stores stale bits.

3. **The distance-decay tops at 16, one ABOVE the 15 saturation ceiling.**
   `presence_decay_town@0x535630` pulls each town's counter toward `(dist>>4)+1` (1..16) for
   towns near a present office, and clamps absent towns to 15. Since a
   missing/out-of-range matrix cell returns `0xff` → decayed `= 16`, and 16
   never beats the 15 clamp, the whole NULL/absent-matrix path degrades
   exactly to "clamp every aged counter to 15". Consequently a freshly
   tracked merchant is seeded with `memset(buf, 0x0f, 0x28)` = 15 (the
   ceiling), so retail needs no "just initialized" special case — closing
   quirk #64's "why 15, not 0".

4. **The free-slot test is `slot_index[j] ≥ merchant_count`, not `== 0xff`.**
   The `0xff` empty-sentinel works only because `merchant_count ≤ 255`
   (`0xff` always compares ≥ it); the same predicate also reclaims a slot
   whose merchant index went stale past the count. And (quirk #65) Ghidra
   elides the call-site `this`-reload before `presence_decay_town@0x535630` — a provably dead
   `mov ecx,[esp+0x10]` the callee overwrites immediately; only a byte-level
   read shows `presence_decay_town@0x535630` is a plain 1-arg free function, not a method.

Same unblock as quirk #96: the save-load campaign loads every input (the
SUBOBJ image, the `blk28[]` buffers, and the `GAME_WORLD+0x6c` matrix), so
this runs LIVE over `missav\1.pat`. Host-tested `tests/test_mtrack.c` (31
checks) — at mission-1 start exactly one merchant is active (the player,
`merchant+8 == 0`), tracked with its office-towns reading 0 and every other
town > 0.

> 📍 `presence_daily@0x535450` (driver) / `presence_decay_town@0x535630`
> (saturate) / `town_distance@0x531b70` (matrix) / `office_at@0x530400` @
> 0x530400 (offices). Port: `src/mtrack.{c,h}`, plumbing in
> `src/worldstate.{c,h}`. Map: `findings/game-world-tick.md`. GAME_WORLD
> offsets: quirks #63/#64.

## 98. MSVC6 `std::string` has a never-initialized allocator byte, and the ini cache's copy constructor copies it from stack temporaries — system-DLL stack garbage lands in ~150 heap records

The game's own ini reader (`ini_parse_file@0x4be680`, scripts/*.ini through the CPR
archive) caches sections and keys as `std::map` nodes of MSVC6
`basic_string`s. A `basic_string` is `{allocator (1 byte, padded to 4),
_Ptr, _Len, _Res}`; nothing ever initializes the allocator byte, and the
node copy constructor `std_pair_string_ctor@0x4c0640` copies it verbatim
(`*(_BYTE *)a1 = *(_BYTE *)a2`). Its source is a stack temporary — so each
node carries whatever byte an earlier call left at that stack slot. When
that earlier call was into DirectDraw / user32 / D3D9, the value differs per
run (5 / 6 / 8 seen): rhost's first determinism gate showed ~150 differing
dwords in exactly these nodes (+0x0c and +0x1c of 48-byte arena blocks).

Harmless to gameplay (the allocator is empty), but it makes the heap a
function of system-DLL internals. rhost neutralizes it at the root
(`tools/rhost/rh_scrub.c`, from OpenSummoners' identical finding there):
every external call runs on a separate system stack, so retail's stack only
ever holds retail's own data.

> 📍 `std_pair_string_ctor@0x4c0640` (the copy, `++refcnt` at 0x4c067b),
> `ini_parse_file@0x4be680` (the parser). Evidence: `rhost.py det` dumps,
> 2026-10-23 (findings/in-process-retail-host.md §4).

## 99. MFC's handle maps hash the raw HWND / HMENU / HDC value, so their bucket layout is a function of the window session

`CMapPtrToPtr` (static MFC in Patrician3.exe) computes `bucket =
(key >> 4) % nHashSize` at three sites — `GetAssocAt` 0x64ee68,
`GetValueAt` 0x64eea2, `RemoveKey` 0x64ef25 — and MFC keys its permanent /
temporary handle maps (`afxMapHWND` 0x650519, `afxMapHMENU`, `afxMapHDC`,
`afxMapHGDIOBJ`) by the handle VALUE. Windows numbers USER/GDI handles per
session, so which bucket a window lands in (and the chains' order) differed
run to run — structural heap differences no address mask can cover. rhost's
`mfc-hash-fix` makes the three sites hash a first-seen sequence number per
key instead (the chain still compares the real key: lookups unchanged; only
bucket placement and iteration order move). `--no-mfc-hash-fix` = raw.

> 📍 0x64ee5f / 0x64ee91 / 0x64ef14 (`CMapPtrToPtr` internals, FLIRT).
> rhost: `mfc_hash_fix_install` (tools/rhost/rhost.c).

## 100. The GOG DirectDraw wrapper patches the user32 imports of "the main module" and of `ddraw_dll.dll` from its DllMain — retail's own window/cursor calls go through the wrapper in the shipped game

GOG's `ddraw.dll` (DirectDraw7 + D3D7 on Direct3D 9, ImageBase 0x18000000)
runs `sub_18046A70(1..55)` from `DllMain(PROCESS_ATTACH)`: it finds
`GetModuleHandleA(NULL)` (= Patrician3.exe) and `GetModuleHandleA("ddraw_dll.dll")`
/ `"d3d_dll.dll"` and VirtualProtect-patches their imports of
`SetWindowLongA`, `SetWindowPos`, `ShowWindow`, `MoveWindow`, `SetCursorPos`,
`GetCursorPos`, `ClientToScreen`, `ScreenToClient`, `GetWindowRect`,
`GetClientRect`, `GetSystemMetrics`, `PeekMessageA`, `SetWindowsHookExA`,
`ClipCursor`, `SetCapture`, `SetFocus`, `BeginPaint`, … to its own handlers
(unpatched again at DETACH, and from `SetCooperativeLevel` for a child
window). Its `PeekMessageA` handler calls the wrapper's OWN import of
PeekMessageA and then rescales mouse messages (0x200..0x20a) from the window
client into the game's resolution through a 4:3 fit of the "desktop": on a
1280x1024 desktop the 800x600 menu maps game = (x / 1.6, (y - 32) / 1.6).
Since AIM.dll imports DDRAW, the wrapper attaches at process start, before
the SGL exists — so in the shipped game only the EXE's imports are patched
until SetCooperativeLevel.

Also: its DllMain calls `EnumDisplaySettingsA(NULL, ENUM_REGISTRY_SETTINGS,
&dm)` on a 148-byte stack `DEVMODEA` (`sub esp,94h`) whose `dmSize` it never
sets — an implementation that trusts dmSize and writes a full 156-byte
DEVMODEA overwrites the return address.

> 📍 `sub_18046A70` (the patcher), `_DllMain@12_0` @ 0x18040440, the
> PeekMessageA handler 0x18045ff0 (via thunk 0x180017c6). IDA target
> `gogddraw` (tools/ida/ida.py). rhost: tools/rhost/rh_display.c / rh_load.c.

## 101. Retail probes the SGL renderer and FreeLibrary()s it before loading it for real — `ddraw_Dll.dll` goes through a full DETACH and a fresh image

`sgl_load_settings@0x4bc010` (the gl.cfg / renderer check in InitInstance 0x463240)
LoadLibraryA("ddraw_dll.dll"), resolves the 180 `sgl_*` slots
(`sgl_load@0x4bad00`), queries the hardware, calls `sgl_ShotDown` (slot
0x6da884) and `FreeLibrary` (`sgl_unload@0x4bae80`); `sgl_boot_hardware`
(0x4bc680) then loads it again. On Windows the second load is a fresh image
(the first's static constructors / destructors ran): a host that keeps the
DLL mapped across that FreeLibrary hands the second boot torn-down
`.data` (an AV in an SGL list insert, 0x501c243). rhost refcounts its
hand-mapped game DLLs and detaches + re-maps at zero, as Windows does.

> 📍 `sgl_load@0x4bad00` / `sgl_unload@0x4bae80` / `sgl_load_settings@0x4bc010` / `sgl_boot_hardware@0x4bc680`.

## 102. The frame limiter sleeps the rest of a 20 ms slice (50 fps), and the only live worker thread is a 5 s music fade-out that busy-polls timeGetTime

`frame_limiter` `frame_limiter@0x4bd180` (per main-loop body 0x4b8a40): elapsed =
timeGetTime - base; if the frame took < 20 ms it `Sleep(20 - took)`, else
`Sleep(1)`; `var_total_ms` accumulates the deltas. So on a fast machine the
game runs at exactly 50 frames per second of wall time, and a virtual clock
that advances only in Sleep() runs it at exactly 50 frames per virtual
second.

The one worker thread that runs in single-player is `sound_mgr_fade_thread@0x442090`
(AfxBeginThread from `sound_mgr_start_fade@0x4429d0`, called by the load-game / new-game /
mission-load paths): it ramps the current music stream's volume down over
5000 ms by busy-polling timeGetTime, then pauses + closes the stream and
clears the music object's stream (+0x08) and thread (+0x120) fields. With a
real thread, the frame on which those fields clear is OS scheduling. The
network threads (`net_thread_main@0x54a980` / `0054b230`) run only in multiplayer; the
SGL's and VTO.dll's `CWinThread` code is dead.

> 📍 0x4bd180, 0x442090, 0x4429d0. rhost: fibers stepped at main's Sleep
> (tools/rhost/rh_thread.c).

## 103. The trade price functions round to float32 at every stack spill; under the port's `-std=c11` an `f` literal is NOT a float32 on x87

Read instruction by instruction (`price_sell@0x52e1d0` sell / `price_buy@0x52e430` buy;
quirks #79/#80 have the model): per band the slope, the intercept, the
segment-midpoint multiplier and the running area are each `fstp`'d to a
dword stack slot (float32), the arithmetic between spills runs at retail's
53-bit precision, and the result is `__ftol(area * base[good])` of the
unrounded product. Two control-flow details: sell takes the END of the range
from the UNclamped stock (`ebp = edi + amount` before the `edi < 0` clamp),
and buy has no amount guard (only sell rejects `amount < 1`).

Port-side trap (same root cause openrecet measured in `haggle_decide`): with
`-std=c11` (`-fexcess-precision=standard`) GCC on i686 evaluates a literal
`0.6f` as the long double 0.6L, so `(double)n * base * 0.6f` is not retail's
`fmul dword [0.6f]`. rhost's shadow found it on the flat 0.6 tail: 1400
units of spices from stock 7873, retail 1176, port 1175. Constants that must
be retail's float32 go through stored `const float` objects.

Verified on identical retail state: `rhost.py verify` — econ_price_sell
72,919 calls / econ_price_buy 5,213 calls over rh-newgame, 0 divergences;
`corpus --check --hybrid` (the port replacing both) end state + every frame
hash identical to pure retail.

> 📍 `src/economy.c` (econ_walk / econ_band, the stored constants).

**2026-10-23 addendum:** the port now builds `-std=gnu11`, and float code mirrors retail with
`src/x87.h` (spill32 / spill64 / static const float / x87_ftol), so the result no longer
depends on the flag. Full audit, with oracle evidence: `x87-float-semantics.md`.

## 104. Retail's float rounding is a per-function spill pattern: m32 here, m64 there — the trade/cargo folds differ from one another

MSVC6 rounds an x87 value only where it stores it, and the width of that store differs from
function to function. Four sibling "running average price" folds show it (opcode bytes:
`tools/analyze/x87_ops.py`):

- `ship_add_cargo@0x517fe0` (ship add-cargo, total cost) and `office_add_cargo@0x5007a0` (office add-cargo): every
  intermediate is `fstp m64`, so the arithmetic is effectively double and only the final average
  rounds to float32;
- `ship_stow_cargo@0x5180c0` (ship stow-cargo, per-unit price): both ints are spilled `fstp m32`, and the
  weighted sum is stored INTO the record's average (float32) before
  `avg = f32(avg / f32(total))` — two float32 roundings;
- `office_stow_cargo@0x4ff6f0` (office stow-cargo): an m32 amount, then m64 partial sums;
- `merchant_decay_mayor_standing@0x4f9220` (favour decay): m32 constants `10.0f` / `0.0001f`, and an m32 spill of the
  amount.

A port that writes any of these as one C expression is off by an ulp on 2–23% of inputs, under
either `-std` (oracle table in `x87-float-semantics.md`). The rule is to read the spill widths
and mirror them.

> 📍 `src/ships.c` (ship_add_cargo / ship_stow_cargo), `src/warehouse.c` (office_stow_cargo),
> `src/trade_op.c` (office_add_cargo), `src/econ_tick.c` (econ_merchant_favour_decay);
> oracles in `tools/rhost/rh_hooks.c`.

## 105. Retail reads uninitialized heap: the building-interior scene's mode `+0x1d30` is never initialized — on rhost's recycled heap the first building click wrote through a NULL frame array

The building-interior scene object (per frame `ui_church_tick@0x5c94f0`; init `ui_church_set_page@0x5c9d90` sets the mode from
its argument) has no constructor write to its mode dword `+0x1d30`. It is only written by init, by the
close path (`0x5c94ac`: -1) and by two mode switches (`0x5cb08c`: 4, `0x5cb7a3`: 5). On a building's
first frame, `ui_church_tick@0x5c94f0` checks `mode > 0` together with the animations option (settings `+0x16c`,
copied to `dword_6CC3E8+0x24`). If both hold, it plays the interior animation through the shared
animation object `dword_6CC7F4` (ctor `building_animation_ctor@0x46afb0`: frame array `+4` = NULL, kind `+0x38` = 0xFF).
Its idle path calls the frame loader `building_anim_load_frames@0x46b110(kind 8)` directly, assuming the allocator
`building_anim_start@0x46b710` ran in init. With a garbage mode, init never ran, and the loader stores the frame
through NULL: AV at `0x46b49d`.

On the owner's Windows heap the field reads <= 0 (the game works). On rhost's arena (LIFO size-class
reuse) the block's previous owner (`0x54f442`, frame 332 of new-game setup) had left a heap pointer
there, so the owner's first `record` (campaign start, Lübeck, 13 May 1300, a click on the church)
crashed. Separately, `ui_tavern_free_graphics@0x5cbf30` frees the frames (`building_anim_free@0x46b0c0`) without resetting the kind
(the other release site `0x5cd4f8` sets 0xFF): a second latent path to the same NULL store.

rhost: uninit-fix (OpenSummoners' site D) zeroes every block retail is handed: the rh_heap arena
(HeapAlloc, and in-place realloc growth) and each module's MSVC6 `___sbh_alloc_block`
(exe 0x640586, SGL 0x50375f5, Archiver/AIM/VTO), through a fixed-VA asm stub.
`--no-uninit-fix` is raw retail. With the fix, the recording replays into the church interior. The
new-game scenario's end RNG also changed (f76ff484 -> 4ed17c1b): stale heap bytes were steering game
logic elsewhere too. Regression scenario: `tests/scenarios/rh-campaign-church`.

> 📍 `tools/rhost/rhost.c` (uninit_fix_install / rh_uninit_on_map), `tools/rhost/rh_heap.c`.

## 106. MSVC6 `__ftol` returns the LOW dword of a 64-bit truncation: out of int32 range it wraps mod 2^32

Retail's float→int conversion `__ftol` (`0x639c28`, every `(int)` cast of an x87 value) sets the
rounding control to truncate, stores `fistp QWORD [ebp-0Ch]`, and returns `eax` = the low dword
(`edx` = the high one, ignored by every int32 caller). So a value past ±2^31 does not saturate and
does not give the 32-bit "integer indefinite" 0x80000000: 2^31 → 0x80000000, 2^32+5 → 5,
-2^31-1 → 0x7fffffff; past int64 range (and NaN) the 64-bit indefinite 0x8000000000000000 → 0.

Where it shows: `ship_reweigh` (`0x5182b0`) folds `cargo_value += __ftol((float)amt * avg_price)`
over 24 wares; a large hold at a high average price wraps the sum. The port had a saturating
`ship_ftol` and `src/x87.h`'s `x87_ftol` was `(int32_t)v` (0x80000000 out of range): the
`ship_reweigh` oracle (1M records) mismatched on all 1M inputs until `x87_ftol` became
`(int32_t)(uint32_t)(uint64_t)(int64_t)v`; without retail's m32 spill of `amt` (`fild; fstp m32;
fld`) it still mismatched 264,187 / 1M (amounts past 2^24). Both together: 0 mismatches.

> 📍 `src/x87.h` (x87_ftol), `src/ships.c` (ship_reweigh), `tools/rhost/rh_hooks.c` (oracle_ship_reweigh).

## 107. The ship destructor scans the town ship lists from town 5 for a fleet-slot ship (it reuses the slot loop's counter)

`ships_free_507FB0` unlinks a dying entity from the port list, else the sea list, else the per-town ship lists
(town `+0x81c`, then `+0x81e`, town by town until one held it). The town loop starts at a local that the
FLEET-owner branch (owner ≥ the merchant count: `pirate_fleet_remove_ship@0x515f00` over the five slot chains) leaves at 5 — the slot
loop counts a different register down and sets the local to 5 at entry. So a fleet ship moored in towns 0..4 is never
unlinked from that town's list (its record goes onto the free list while still linked). Merchant-owned ships scan from
town 0. Two more retail details of the destructor: the double-free check walks the MAIN free list (+0xe2) only — an
entity on the alt list (+0xe6, freed with +0x137 ≠ 0) is pushed again; and ship +8 (the convoy) is left as it was.

> 📍 `src/ships.c` ships_free (re-ported 2026-11-14 from the IDA decompile; the earlier port missed the side pool,
> the trade ring, the owner chains, the town lists and the convoy resync).

## 108. The sea walk keeps its cursor when a ship is held off a frozen / blockaded port — the ship steps twice that tick

In `0x506720`'s sea-list loop only the "still at sea" path advances the cursor (`lea ebx, [esi+6]`); every other case
unlinks the ship, so `*cursor` already names the next one. Two cases neither unlink nor advance: a ship that arrives at
a port flagged 0x4000200 (ice / blockade) with no autoroute (or 0x4000000) — route freed, `+0x37` := town, `+0x39` :=
0xff, status 0xf — and the sinking marks (status 0xa / 0xb / 0x16 → 0x11, counter kept). So the same entity runs again
at once: the held ship goes through `ship_move_step` a second time (townless now), the sinking ship is processed as a
wreck in the same tick. Likewise a chase step `convoy_follow_step@0x50b030` that intervened leaves the cursor in place. rd-winter-ice
(Ladoga closed by ice, a ship parked on its approach point) shows the held state.

> 📍 `src/ships.c` sea_walk; asm 0x506cc3 (the only `lea ebx,[esi+6]`), 0x506e96 / 0x5070cf (no cursor move).

## 109. The statistics history averages raw float BITS as integers, and never divides two float sums

The daily statistics roll's 112-byte merchant entries (`stats_entry_capture@0x54c520` capture, `stats_entry_add@0x54c810` add, `stats_entry_average@0x54c940`
average — docs/findings/game-world-tick.md §"stats_daily@0x54de90"): three fields are copied from the merchant as raw float bits
(+0x08 ← merchant +0x484, +0x50 ← +0x470, +0x60 ← +0x474) and then summed as 32-bit INTEGERS and averaged with `idiv`
(+0x50) / `div` (+0x60) — the week / month / year values of those fields are meaningless bit soup. +0x14 / +0x18
(floats from +0x49c / +0x4a0) are summed as floats but the average never divides them: weekly / monthly entries hold
7× / ~30× the daily value. Also: merchant +0x498 is read every day but never zeroed (the other accumulators are).
Porting note: the per-good weight table 0x673a18 must be taken as BIT PATTERNS — the decimal 0.0275f rounds one ulp
below retail's 0x3ce147af, which surfaced as 1-ulp divergences in 9 of 3,219 shadowed days.

> 📍 `src/stats.c`.

## 110. A save → load cycle is not the identity: cargo is rounded DOWN to whole units, and four other fields change

The save writer (`save_state_write@0x549cc0` tree, src/worldwrite.c) serializes memory verbatim, but retail's loader re-derives
fields after reading them, so a reloaded game differs from the one that was saved:
- **ship cargo**: the loader's reweigh (`ship_reweigh@0x5182b0`, per live ship) does `amt -= amt % unit` (2000 / 200 barrel
  goods / 10 for the four non-economy slots) on every cargo dword +0x54.., then recomputes the cargo value +0x114.
  Partial units a ship carries are LOST on load; several of the corpus's retail-written saves carry such cargo
  (e.g. `steady`, `flying`, `battlewon`).
- **town price thresholds** +0x4f0..+0x670: recomputed from the stock / population (`town_update_price_thresholds@0x528070`).
- **free building slots**: bytes 0/1 (the coords) of each free-chain entry := 0xff (`town_buildings_read@0x51ec10`'s walk).
- **the storm registry** (SHIPS +0x20, 16 × 0xc): each entry's +0xa u16 := 0.
- the town +0x9b4 node list and the other pushed-at-head lists reverse their order at every load.
Pointer values also go into the file verbatim (ship +0x24 route, pending-op +0x8 blob, scheduler +0x8 / +0xc) and are
ignored on load. tests/test_worldwrite.c's round trip masks exactly these bytes, each with its reason.

> 📍 `src/worldsave.c` worldsave_ship_reweigh / town_map_read; `tests/test_worldwrite.c` masks.

## 111. The Alderman score takes its "home" term from TOWN 0, not the merchant's home town

The Hanse council letter's gate (the mayor branch of the rank review `0x4f75f0`, `0x4f76xx`) and the Diet's candidate
score `0x4f73d0` both compute S = 2·(rep − stable − favour − social) + Σ_all towns favour[i] + Σ_towns with `+0x2c8 &
0xC0` (stable[i] + social[i]) — but the first term reads the FIXED offsets merchant `+0x2fc` / `+0x11c` / `+0x124` /
`+0x120`, i.e. the arrays' index 0 (town 0, Edinburgh on Standard24), not `+4·home` / `+12·home` (the review's own
argument `a2` is the home town and is used for the rank bytes right above). So the "base" reputation that counts
double is the merchant's standing in town 0, which a Baltic player rarely touches; in practice S is carried by the Σ
of favour (every town) — which is why rd-alderman's and rd-alderman-elected's favour pumps worked. Measured: S = 63 →
309 after 114 Lübeck pump cycles (Lübeck favour 17 → 290) in rd-alderman-elected; the merchant then outranks every
citizen-mayor town (score 200) and takes slot 0 of the Diet.

> 📍 `0x4f73d0` ported: `src/career.c` career_hanse_score (fixed index 0; rhost shadow 0 divergences). The rank
> review `0x4f75f0` (career_rank_review, 2026-11-18) gates the Hanse letter on the same score.

## 112. The Diet's candidate list gives every town candidate rank 6 or 7 by a stale register

The Diet's picker `diet_candidates@0x529700` (src/career.c career_diet_candidates) writes, for each of its four candidates, a row
of display bytes (title, rank, two name bytes). For a TOWN candidate (a citizen mayor) the rank byte is
`6 + (alderman_town == edi)` (`0x5299a3..0x5299b3`: `cmp edx, edi; setz dl; add dl, 6`) — but `edi` is not the
candidate's town: it is whatever the merchant loop above left in it, the home town (`merchant +0x19`) of the LAST
merchant the loop considered (not the Alderman; any merchant, admitted or not), or the town count when the merchant
loop never ran its body. The intended test is evidently "this candidate is the Alderman's town" (rank 7 for the
incumbent); retail gives all town rows the same rank, 7 exactly when the last merchant in the array lives in the
Alderman's town. A second, related read: an EMPTY slot (fewer than four candidates: town byte 0xff) is still read as a
town row, from `towns + 255·0x9f8` — past the 25-town array (heap bytes). Both reproduced as is.

> 📍 `src/career.c` career_diet_candidates; tests/test_career.c pins both ranks.

## 113. After a Diet a citizen Alderman's own mayor is never shown at rank 7

`town_reset_citizen_ranks@0x529f20` (src/career.c career_town_placeholder_ranks), run by the Diet `0x4dbbd0` on every town, resets the
four citizen placeholders' rank bytes (town `+0x6e4..+0x6e7` := 5, 5, 4, 4) and gives the citizen mayor's slot
i = 3 − (mayor & 3) rank 6 — or 7 when the town is the Alderman's (`+0x2c0` == `0x6de52c+2`) AND `0x6de52c+1 == i`
(`0x529f6a..0x529f74`: the RAW Alderman byte against the slot index). A citizen Alderman's byte is the placeholder
0xfc..0xff, never 0..3, so the mayor-Alderman's slot gets 6 like any mayor; the `== i` test can only hold for merchant
bytes 0..3, which are not citizens (a merchant mayor skips the slot entirely). The intended test is evidently
`3 − (alderman & 3) == i`. Reproduced as is.

> 📍 `src/career.c` career_town_placeholder_ranks; tests/test_career.c.

## 114. The overland route's barns are placed from an uninitialized stack point

When the last round of an Alderman overland route (scheduler type 50, kind 1) is delivered, `sched_run_alderman_mission@0x4eafe4`
(`0x4eb52d..0x4eb5bc`) places a barn (building type 0x27) in both towns by `0x4f9c80(town+0x7a4, &x, &y, 0x27, 0, 1)`
then `0x521900(town, 0xff, x, y, 0x27, 0)`. `x` / `y` are two dwords of the handler's own frame (`[E−0x34]`,
`[E−0x38]`, E = the return-address slot) that nothing in `0x4eafe4` writes first. `0x4f9c80` READS them as the start
point: a byte past the map (`+4` / `+8`) is clamped to the town's default (`+0x5c` / `+0x5d`), otherwise the search
spirals out from that tile and writes the found tile's bytes back; `0x521900` then takes the dwords whole (upper
bytes = the leftovers). So the first barn's tile depends on whatever the scheduler dispatcher's earlier callees left on
the stack, and the second town's search starts from the first town's result. Deterministic in retail (rhost det PASS),
but not a game rule: the port keeps the two dwords in its seam (rhost captures the caller's leftovers at entry), a
native build starts from 0, 0.

> 📍 `src/career.c` career_alderman_mission (place_barn seam); tools/rhost/rh_hooks.c (`w_alderman_mission_entry`,
> `am_call_retail`).

## 115. The marriage broker's AI branch never runs: it tests a function's address

The broker `0x4e8234` (scheduler type 22) has a branch for AI merchants that posts society-wedding news (op 96, rand
draws for a name / town / portrait). Its guard is `mov edx, offset sub_4F3690; test edx, edx; jnz skip`, an
address that is never 0. So AI merchants never get that news, and the CRT `rand` stream is not drawn for them. (The
2026-11-15 marriage finding read this branch as live.) Only humans are ever offered a match.

> 📍 `src/career.c` career_marriage_broker; economy-records.md "Marriage".

## 116. A siege's stage 3 reads the ship index from stage 2 as a merchant index

The siege record `0x4dfd44` (scheduler type 30). Stage 2 finds a human's ship (status 15) near the besieged town,
calls `0x5063c0(SHIPS, ship, 1)` and stores the SHIP index's low byte at record +0x16. Stage 3 reads +0x16 as a
MERCHANT index: it is compared with the merchant count, and the letters 65 / 66 (+ the 4,000 reward to money +
`+0x4c8`) go to `merchant_at(+0x16)`. When the ship index is ≥ the merchant count, stage 3 frees the record at once.
Otherwise some merchant gets the defender's letters and pay. Stage 4's hand-over letter 67 is gated on the LAST ware
moved (ware 23, ≥ 200), because the flag is set inside the loop and tested after it.

> 📍 `src/career.c` career_siege.

## 117. A siege's trade cause sums one fixed town, N times, instead of every town

The siege starter `0x4e0334` (scheduler type 31) tests seven wares {1, 5, 7, 9, 12, 14, 18}. Each test compares the
candidate town's stock (+0xc4) and production (+0x430) with a Hanse-wide total, and is meant to fire when the town
holds more than 1/20 of it. The "total" loop runs once per town (`N` times), but its town pointer is built from the
WARE SLOT index (0..6) and never advances. So A = N · (town[slot] +0xc4 + its offices') and B = N · (town[slot] +0x64 +
+0x310 + its offices' +0x64). A win sets +0x6f0 = the ware and cause 0. The decompile also hides the cloth-cause
byte: on the items test (cause 1) +0x6f0 := 25, a constant read from `.rdata` 0x682c13. IDA prints it as 0.

> 📍 `src/career.c` career_siege_start.

## 118. A siege army outlives its freed siege record: access violation on leaving fast forward

Retail crash, reproduced (war-attack, 2026-12-22): win a siege of the town being viewed (the sortie), press F12 before
the army has left and let more than ~19 days pass (the record counts `+0x3a` down and is freed at 0; creatures are not
updated during fast forward), then press F12 again. The first creature update `0x55e8c0` (state byte +0x34 = 0xB1)
calls `0x630d40` on the siege record pointer `[0x6df270 + 4132·town + 8]`, now null: AV at `0x630d40` reading `0x3a`
(return address `0x55ed09`). Trace: rd-war-attack's siege branch, F12 on in the Luebeck view at 20 Dec 1347, off on
16 Jan 1348. A port must guard the null record.

## 119. A multiplied rectangle swaps the two middle pixels of every four

The SGL's filled rectangle in the mode "multiply" (`0x50921fb`, mode byte `0x508d085` = 2, MMX loop `0x509298e`, SSE loop alike) reads four pixels, multiplies
them and packs them in the order 0 2 1 3. The groups begin at the first address divisible by 8; four or fewer pixels at the end of a row go one by one and are
right. Darkened areas therefore show a fine horizontal jitter of what lies below. Reproduced in `src/p3/manual/sgl_fill.c` (`swap_middles`), checked by
`native.py sgl_fill`.

## 120. The state of a wish the Prince does not have is a byte of the stack, and it is saved

`0x635220` chooses up to four goods each month (town side record +0x1010, 0xff = none) and a state for each (+0x1014). It works on a local array of
four bytes, sets an entry only for a good that is there (`0x6353c2` skips 0xff), and stores all four (`0x635409`). The state beside a 0xff is therefore
whatever the stack held, and it goes into the save game with the record. It is compared only for goods that are there (`0x6353d7`). Two correct runs may
differ in it: `rhs.py` `unset_bytes`.

## 121. A battle collision takes the edge it hit from another function's stack frame

`battle_collide_ships` (`0x608f70`) asks `0x60adbf` twice which edge of a hull was hit. That function stores the edge (`*a9`) only when the line from the other
ship to the point of contact crosses an edge; otherwise the byte (`[esp+2Ch]`, `[esp+34h]`) keeps what stood there, and the collision uses it as an index: the
push and the turn of the ships depend on it. What stands there was written by whoever last used
that depth of the stack below `battle_collide` (`0x608850`): mostly the last `battle_unit_avoid_box` (`0x60bcda`; the low byte of its last pointer into the ship's table of
directions, which depends on where the ship was allocated, and of its radius: rd-sink-ship f12165, 0x6a), else `0x60a73c`, `0x60b357`, or `0x609ba0`, which calls the
collision 32 bytes deeper (two more slots) and then tests for boarding: pushes and return addresses. An `avoid_box` that leaves early writes only the radius (rd-battle-won f7750).
All writers, found by walking the machine code with `esp` followed (`battle_collide` and, 28 bytes deeper, `0x5ff8e0`, its caller in a battle at a town):
- the boarding test `0x61f02f`, called directly by `battle_collide` for two enemies: `0x6212fb` below it pushes the unit's address and bl = 0x20, and the return address
  0x6213d4 of its virtual call. No `avoid_box` follows when the ship wants to board, so the next collision reads these (rd-hideout-won f50299, 0x20 / 0xc0);
- the push off the shore `0x600770` (towns): sines of its heading, in slots that depend on the heading and on whether the battle is watched;
- a shot that hits (`0x603470`) ends with the shot's `delete`: -1 and the return address 0x64f7eb; a rock's damage (`0x61f96f`): its `this`;
- only in a battle on screen or once a tower is hit: sounds (`0x595b00`), `rand`, smoke and splinters (`0x590610`), `0x60130b` with the events it runs (`0x4d85c0`).

Reproduced: `p3_battle_stale` in `src/p3/p3rt.h`, kept by the ship-to-ship functions through `tools/port/fixes.py` and zero at the start of each sweep (`0x6197f0`), as in
rhost when a frame runs one tick. Measured at every collision, retail's bytes beside the port's (`--probe 608f70/8:..`, `--trap`): equal in 25,729 of 25,875 (rd-hideout-won) and
14,540 of 15,030 (rd-battle-won). **Not modelled:** the last group of writers, and what a sweep finds when it does not start with zeros: several ticks in one frame (the first
frame of a battle runs up to 105) leave each other their stack. It matters only when the hull test then crosses no edge (rd-battle-won: the first edge of 1 contact in 73, 15,030 calls); no scenario splits on it.

## 122. The sea map asks 16-bit values for their bit 26

`mov si, [site+2Ch]` into a cleared register, then `test esi, 4000000h`: never true. Three times: 0x45959e (three animations at a town on the sea map,
0x4595ae..0x459747, never play), 0x45be25 and 0x45beba (`ui_nav_map_harbour_open`: the answer is always yes). The decompiler leaves the branches out, and so does the port.
