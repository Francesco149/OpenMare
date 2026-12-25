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
- **Editions: solved.** GOG's and Steam's exe are the same program, eleven bytes apart once Steam's wrapper has decrypted it; all addresses of `kb/` hold for both (`findings/editions.md`).
- **The way in: solved.** `winmm.dll` (an import of the exe, not on Windows' list of known DLLs) starts at the game's first `GetCommandLineA`, after the decryption and before `WinMain`. Steam's *wrapped* exe runs under Proton with Steam (2026-12-24). `Patrician3.exe.manifest` (the way in for Proton, `core/winmm.c`) goes by itself at the first start on Windows: tried with the unwrapped exe of Steam's
  edition, first and second start (2026-12-24). Open: Steam's wrapped exe on Windows, **before a release**.
- **Others are there already** (`reference/mods-and-wishes.md`): three projects with widescreen and fixes, releases in December 2026. One of them is also a `winmm.dll`, one a `version.dll`, one a new `ddraw_Dll.dll`: beside them the loader
  stays off and says so (`core/others.c`). What nobody has: smooth motion, a proof that the game under it is the original, sizes above the sea map's.
- **GOG's wrapper** runs Direct3D in exclusive full screen and maps the mouse; with a DirectDraw of ours it is out of the way, and its window layer has to be ours (`findings/gog-ddraw-wrapper.md`, quirks #26, #100).
- The process has 2 GB of address space: a test over hours belongs to every release.
- The owner's screen: 1920x1080, 144 Hz, RTX 5060. 4K and ultrawide are for others: test sizes, do not assume.

## Defaults chosen (the owner may overrule)
1. It lives in this repository (`loader/`, mods in `mods/`) and is released there, as he said; the siblings' split into two repositories comes when others write mods.
2. **Order of worth:** first the picture (borderless at the desktop's size, any monitor, Alt+Tab, no tearing, sharp scaling), then widescreen with the HUD at the edges, then smooth motion at the screen's rate, then comfort, then fixes.
3. With all mods off the game plays as the original: same random numbers, same end state, same picture at 1280x1024. The recorded games prove it with the loader inside.
4. Bug fixes are single switches with the quirk's number, **off** unless they change nothing a player could rely on; saves stay readable by the original in every case.
5. Settings in the game's own options screen where possible (the siblings' way), an overlay only for developers.
6. Steam Deck: done 2026-12-24 ([`steam-deck.md`](../findings/steam-deck.md)); it is also the proof for Steam's wrapped exe with Steam running.

## Order of work
Done 2026-12-23: the design (`loader/README.md`), the way in with both editions. **Changed against the first plan:** the original renderer stays and draws on the CPU; only the DirectDraw below it is replaced. A GPU
renderer comes later as a second listener on the same blits, checked against the CPU's picture (why: `loader/README.md`).

| part | where | state |
|---|---|---|
| picture: own DirectDraw, window, mouse, Direct3D 11, pointer, films | `loader/display/`, `loader/docs/display.md` | works under wine, both editions; shaders right on the owner's card (`loader/tests/shader_check.cpp`); the game on Windows 11 with the owner's card, on a desktop that is never shown (`loader/tools/wintry.py run --card`): 144 of 144 pictures a second at 1920x1080 while scrolling, 0.55 ms of the game's thread each, 150 MB, Alt+Enter; the owner has played it (2026-12-24): "it feels good"; his two finds, a crash at the map's end at zoom 3 and shadows that ran away, are mended |
| mod host: Lua, native mods, `mod.*`, names of `kb/` | `loader/host/`, `loader/docs/mods.md` | works; `loader/tests/run.py` |
| settings pages in the game's options screen, for mods too | `loader/ui/`, `findings/options-screen.md` | works |
| more than 50 pictures a second | `loader/core/pace.c`, `findings/frame-rate.md` | works, 144 on Windows; not yet seen by a person |
| hours of play | `loader/tests/soak.py` | found quirks 154 and 156 and a full table of types in the mod host, all mended. `--card`: on the real card, with zoom, sea map and options: 52 minutes and ten years until quirk 156, memory level at 180 to 214 MB. Then differences between the card's and the CPU's picture (a window open, or the sea map scrolling, while a zoom ends), which switched the zoom off after minutes: mended, `loader/tests/zoom.py`. An hour in both editions with all of it, finer pictures too (2026-12-24): no crash, no difference, zoom to the end, memory level. Under wine an hour each in both editions at a second a day (ten years, 415,000 pictures) without a fault; private memory +28 and +65 MB from the growing world, level over 300,000 pictures at normal speed |
| real pause, speeds, WASD, rotating autosaves | `mods/` | work, the pause also under a film, the news and letters; in a network game they step back (`findings/network-with-loader.md`) |
| zip, build on GitHub | `loader/tools/pack.py`, `.github/workflows/loader.yml` | works; nightly pre-releases wait for the variable `OPENMARE_NIGHTLY` |
| the town scrolls by the pixel | `loader/display/scroll.c`, `findings/town-scrolling.md` | works under wine, both editions; the feel at 144 on a real screen is open |
| any screen size, widescreen | `findings/screen-modes.md`, `loader/display/size.c` | works under wine at eight sizes |
| the overview window, windows for mods | `mods/overview`, `mod.ui.window` | works |
| 39 switches for mistakes of the original | `mods/fixes`, `findings/fixes.md` | proven one by one in staged situations |
| fewer interruptions by news, the nine hidden statistics pages | `mods/letters`, `mods/statistics`, `findings/letters.md`, `findings/statistics-pages.md` | work, single and network games (`findings/network-with-loader.md`) |
| gamepads, the Steam Deck | `mods/gamepad`, `core/pad.c`, `findings/steam-deck.md` | works on the Deck and with a test pad under wine; a real pad on Windows not tried |
| network games | `findings/network-with-loader.md`, `loader/tests/network.py` | the same world on both computers, two copies on one machine under wine: with and without the loader, different settings, GOG with Steam's code, saves loaded again; not tried: two real machines, Windows |
| the recorded games with the loader inside | `loader/tests/off.py`, rhost `--attach` | all 123 with everything switched off: the same random numbers, pictures and files as without it (two state words apart, both explained); again before a release |
| another mod in the folder, a patched exe | `loader/core/others.c` | the loader stays off and says why; tried with stand-ins, not with the real rivals |
| GPU renderer | `plans/gpu-renderer.md`, `findings/sgl-census.md`, prototype `loader/display/mirror/` | in the loader, on by default (`[display] renderer = auto`): the picture 2 to 4 times as large with sharp letters where it is enlarged; equal to the original in every frame compared, on the owner's card and the Deck too; not tried: cards of AMD and Intel, a 4K monitor; next: zoom |

Then:
1. A real run on Windows by the owner: the GOG copy is ready at `C:\om-play\Patrician III` on cutestation (updated from the zip); Steam's wrapped exe needs Steam running.
2. Comfort, second set, ranked in `reference/mods-and-wishes.md`. Of the fixes only those for network games are open (`findings/fixes.md`).
3. The GPU renderer in the order of `plans/gpu-renderer.md`: mirror, sharp text, zoom, larger pictures.
4. **0.1.0 is released** (2026-12-25, tag `loader-v0.1.0`; the owner had played it on Windows and on the Deck). Before it: an hour in both editions on the card (144 pictures a second, 1,135 and 1,142 comparisons, none different), `off.py` case a.
   The next one, 0.2.0 (gamepad: steps from button to button, a pointer that snaps; a larger interface on the Deck): branch `deck-ui` until the owner has tried it, so that master stays what can be downloaded.
   State of 0.2.0 (2026-12-25, night): done and installed on the owner's Deck; how snapping and steps **feel** is his to judge (reach and rest are the constants at the top of `mods/gamepad/snap.lua`). Checked: shaders on the RTX 0 wrong of 3.4 billion, `zoom.py --card` 9,616 pictures
   without a complaint, `monkey.py`. Before the release: an hour in both editions on the card and `off.py --cases a` with this branch; the pictures for the web page are in `/mnt/ephemeral/openmare/site-media-0.2` (from the real Deck); then merge `deck-ui` into master.
   How to release: `loader/CHANGELOG.md` gets the date, `OM_VERSION`; hours of play (`loader/tests/soak.py --card`, both editions), `loader/tests/off.py`; push the tag `loader-vX.Y.Z` alone; the workflow builds and makes a **draft** with these notes; publish it on GitHub,
   then the pictures (`tools/site/build.py --publish-media`), then push master: the web page reads version, settings and news from the newest tag and links to the latest release.
Document on the way: names and records in `kb/`, findings in `docs/findings/`, one page per loader part in `loader/docs/`.

## Rules that bind
- Windows box: the owner plays there. Hidden rhost runs through the queue are fine; nothing visible on his desktop without asking. Never touch his GOG and Steam folders: work in copies (`C:\om-*`).
- Look at pictures before saying they are right. Test on bunker or wine first.
- No game asset, generated C or person's name from the binaries in a commit or a release. The repository is public now: every push is a publication.
