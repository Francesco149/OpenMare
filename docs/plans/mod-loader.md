# Plan: a mod loader that makes Patrician III play like a remaster

Handoff, 2026-12-23. Rewritten as the work goes on; finished parts move to the loader's own docs and `PROGRESS.md`.

**The owner's words (2026-12-23):** "make a modern mod loader similar to recettear and sotes, that lets people experience the game on a modern machine enhanced as if it was a remaster with QoL etc and
without the jank that comes with old graphics api. document code along the way as well. we want something that we can build and release on the github repo that people can drop into their game and just
play (plus it could be interesting to get it to be playable on steamdeck as well but thats for later since it's being used by chantelise)."

## What it is
- Files a player unzips into the folder of his own game; he starts the game as always. Uninstall = delete them. `Patrician3.exe`, the archives and the saves are never changed.
- It runs in **retail's** program, not in ours. A release holds only code written by hand for this project (plus permissive libraries such as MinHook, Dear ImGui, LuaJIT, as the siblings do): **no generated C, compiled or not** (it is
  derived from the decompiler's output and stays unpublished), no game files. Addresses, names and records from `kb/` are ours and may go in.
- The port is the workbench: every address of retail is a jump into our C in `openmare-standalone.exe`, so a hook by address works in both. Design for that; it gives a debugger-friendly host and the corpus as a test.

## Starting points
| what | where |
|---|---|
| the two loaders this should resemble | `/opt/src/sotes-mod-loader` (newest: `docs/DESIGN.md`, `docs/MOD-FORMAT.md`, `docs/TESTING.md`, `core/`, `launcher/`), `/opt/src/recettear-mod-loader`; their mods: `/opt/src/sotes-mods`, `/opt/src/recettear-mods`. MIT, ours: copy what fits (hook registry, main-thread executor, crash guard, overlay, launcher, nightly and release workflows) |
| the seam for new graphics | the game draws only through 180 `sgl_*` functions that it looks up **by name** in a DLL it loads by name (`gl.cfg` key `DLL`, default `ddraw_dll.dll`; quirk #2; `findings/sgl-renderer.md`, `ddraw-dll.md`, `sgl-asseg.md`): a DLL of ours with these exports replaces DirectDraw, GOG's wrapper and the CPU blitters at once. Everything the exports do is known and named |
| frame, clock, limiter | `findings/winmain-and-bootstrap.md`; quirks #102 (50 fps cap, 20 ms slices), #58 (fixed simulation steps apart from frames: pictures between steps are possible) |
| interface layout | `findings/ingame-ui-frame.md`, `main-menu.md`, `ui-map.md`; quirk #44 (HUD authored for 800 and shifted right by width - 800); modes are 800, 1024, 1280 wide, chosen in the options |
| where ideas for fixes come from | `findings/engine-quirks.md` (42 bugs), `findings/hidden-things.md` (statistics pages behind one byte, debug window, cheat menu), `reference/game-guide.md` |
| hooks and a window of ours in the running game | `tools/product/debugwin.c` (works on the owner's Windows 11): `Sleep` of the frame limiter as the place between two frames, own thread for own windows, what GOG's wrapper does to imports, cursor and full screen |
| tests | rhost and the 123 recorded games (`tools/rhost/README.md`), `rd` for play, `tools/product/live.py` for a real run under wine on a hidden display |

## Known facts that decide the design
- **Editions.** GOG English: `Patrician3.exe` sha256 fe436dc5f8addc4d.., 2,961,408 bytes; everything in `kb/` is this build. The owner also has the **Steam** edition (`C:\Program Files (x86)\Steam\steamapps\common\Patrician III` on cutestation): exe
  21aca7ae64ab3b8c.., 3,313,664 bytes (probably the same program inside Steam's DRM wrapper: check), other `ddraw_Dll.dll` and `AIM.dll`, same archive size, **no** `ddraw.dll` wrapper beside it. A release should cover both; hooks must wait until a wrapped exe has unpacked itself.
- **A way in.** The exe imports from its folder or the system: SHLWAPI, SchnellTransfer, mss32, VTO, Archiver, KERNEL32, USER32, GDI32, comdlg32, WINSPOOL, ADVAPI32, SHELL32, COMCTL32, **WINMM**. The siblings use `version.dll`; whether this exe ever loads that has to be seen,
  `winmm.dll` is imported directly. GOG ships its own `ddraw.dll` in the folder: ours must not need to overwrite it.
- **GOG's wrapper** runs Direct3D in exclusive full screen (nothing shows above it, the picture stops without focus) and maps the mouse; with a renderer of ours it is out of the way, and its mouse mapping has to be ours (`findings/gog-ddraw-wrapper.md`, quirks #26, #100).
- The owner's screen: 1920x1080, 144 Hz, RTX 5060. 4K and ultrawide are for others: test sizes, do not assume.

## Defaults chosen (the owner may overrule)
1. It lives in this repository (`loader/`, mods in `mods/`) and is released there, as he said; the siblings' split into two repositories comes when others write mods.
2. **Order of worth:** first the picture (borderless at the desktop's size, any monitor, Alt+Tab, no tearing, sharp scaling), then widescreen with the HUD at the edges, then smooth motion at the screen's rate, then comfort, then fixes.
3. With all mods off the game plays as the original: same random numbers, same end state, same picture at 1280x1024. The recorded games prove it with the loader inside.
4. Bug fixes are single switches with the quirk's number, **off** unless they change nothing a player could rely on; saves stay readable by the original in every case.
5. Settings in the game's own options screen where possible (the siblings' way), an overlay only for developers.
6. Steam Deck: later (another project is using it). Keep to what works under Proton (`steamdeck/` and `docs/STEAMDECK.md` of the siblings), so that it is not a rewrite.

## Order of work
1. Read the siblings' DESIGN and HANDOFF; decide what is copied and write `loader/README.md` with the design in one page.
2. A DLL that gets into the GOG exe and the Steam exe, finds the edition, writes a log, hooks one function, and does nothing else. Corpus with it: unchanged.
3. The renderer: a census of the `sgl_*` calls of the recorded games (which exports, blend modes, surfaces read back by the CPU), then an own `sgl` DLL, first equal to the original pixel by pixel at 1280x1024 in the corpus, then on the GPU.
4. The picture for real screens, widescreen, scaling, 144 Hz.
5. Comfort: ideas to rank with the owner once he can play it. Candidates: real pause, wheel zoom and edge scrolling, more hotkeys, the nine hidden statistics pages, profit shown while trading, faster letters, autosave slots, the debug window as an option.
6. Release: zip built by a workflow, nightly and tagged, README section for players, page on the site; tried on a clean copy of both editions.
Document on the way: names and records in `kb/`, findings in `docs/findings/`, one page per loader part in `loader/docs/`.

## Rules that bind
- Windows box: the owner plays there. Hidden rhost runs through the queue are fine; nothing visible on his desktop without asking. Never touch his GOG and Steam folders: work in copies (`C:\om-*`).
- Look at pictures before saying they are right. Test on bunker or wine first.
- No game asset, generated C or person's name from the binaries in a commit or a release. The repository is public now: every push is a publication.
