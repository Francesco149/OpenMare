# The mod loader's versions

The text of the newest version becomes the text of its release (`.github/workflows/loader.yml`, a tag `loader-vX.Y.Z` makes a draft).

## 0.2.0 (26 December 2026)

For the Steam Deck and gamepads. To update, unzip it over the old version; settings and saves stay.

**Steam Deck and gamepads**
- The D-pad goes from button to button in windows, menus and the panel, A presses; in a window the left stick does the same. A window that opens is entered by itself, and B leads back to where you were. On the map the D-pad still sets speed and pause; with B held it goes from building to building, from town to town (Options -> Enhancements -> Gamepad turns the two round)
- The pointer snaps: let go of the stick or the pad close to a button, a ship or a town, and it glides onto it. It never pulls while you move, and each thing pulls only once. Hold the left stick pressed to stop it for a moment, or choose off or "strongly" under Options -> Enhancements -> Gamepad
- Amounts while trading (1, 5, 50, all): L1 and R1, on the Deck the left pad too
- On the Deck's own screen texts and buttons are a third larger. Options -> Enhancements -> Interface size, 1 x, shows more of the town instead

**Repaired**
- 0.1.0 could crash when the game came back from the options (or the picture changed its size in another way) while the graphics card was very busy

**Picture**
- Houses that lie partly below the panel or the bar at the top no longer keep the graphics card busy: they were drawn anew in every picture. On the Deck the town with the larger interface takes no more power than before at 1 x, zoomed out a little less

**For authors of mods** (API 1.4): `mod.ui.targets`, `mod.input.pointer`, `point`, `on_wheel` ([manual](https://github.com/Francesco149/OpenMare/blob/master/loader/docs/mods.md))

**Not tried yet**: a real gamepad on Windows, the Deck with an OLED screen, and what 0.1.0 names

Pictures and the table of the buttons: https://francesco149.github.io/OpenMare/deck.html

## 0.1.0 (25 December 2026)

The first version. Unzip it into the folder that has `Patrician3.exe`, start the game as always. For the game from GOG or Steam. No file of the game is changed; to remove it, delete `winmm.dll`, `Patrician3.exe.manifest` and the folder `openmare`.

**Picture**
- Any monitor: borderless or in a window, Alt+Tab, Alt+Enter, widescreen up to 2684 x 1842; larger monitors get an enlarged picture with sharp letters
- As many pictures a second as the monitor shows, and a town that scrolls smoothly
- Houses, ships, people, ground, sea map and windows with clean lines instead of squares wherever the picture is enlarged or you zoom in; they become finer a few seconds after they come into view. Needs a fast graphics card with Direct3D 11; without one the game looks as before (Options -> Enhancements -> Pictures)
- The mouse wheel brings the town up to three times closer, or shows four times as much of it; over the sea map, up to three times closer, or the whole map at once

**Playing**
- A pause that stops the world while you look around and give orders; 14 speeds instead of five; W A S D and the middle mouse button; autosaves in turn
- O: offices, goods, ships, routes and towns in one window
- R: the trade route of a ship on one page, with the prices you may know; whole routes proposed in a few clicks
- Good news collected in one line; news of pirates without a window that stops the game
- The nine finished statistics pages that no button of the original opens

**Steam Deck and gamepads**: runs on the Deck without a launch option and without choosing a button layout, at the panel's own 1280 x 800, at the right speed at any refresh rate; every part of the game with the buttons, on any computer with an Xbox-like pad too. D-pad up shows them.

**Repaired**: crashes, freezes and wrong figures of the original. Repairs that change the rules are there too, switched off. Everything is a switch under Options -> Enhancements.

**Not tried yet**: graphics cards of AMD (other than the Deck's) and Intel, network games between two real computers. Other mods for this game: one or the other, the loader stays off beside them.

What works and what does not, with pictures: https://francesco149.github.io/OpenMare/modern.html
