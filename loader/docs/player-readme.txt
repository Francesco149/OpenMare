OpenMare mod loader for Patrician III, version {VERSION}
====================================================

Plays your own copy of Patrician III better on a modern PC: a sharp picture at any
monitor size, borderless or in a window, and more settings. This is an early version.
You need the game from GOG or Steam. No game files are in this download.

INSTALL
Unzip into the game's folder, the one that has Patrician3.exe. You should then see
winmm.dll, Patrician3.exe.manifest and the folder openmare next to it.
Start the game as you always do.
UPDATE: unzip the new version over the old one. Your settings and saves stay.

Where is the folder?
  GOG Galaxy: the game, settings button, Manage installation, Show folder.
              Usually C:\GOG Games\Patrician 3
  Steam:      right-click the game, Manage, Browse local files.

No file of the game is replaced or changed, and your saves stay as they are.
To remove it: delete winmm.dll, Patrician3.exe.manifest and the folder openmare.

PLAYING
  Alt+Enter                switches between borderless full screen and a window
  Mouse wheel              brings the town closer or shows more of it; click it, or Home: as it was
  O                        your offices, goods, ships, routes and towns in one window
  Pause                    stops the world; you can still look and give orders
  + and -                  slower and faster than the original's five speeds
  W A S D, middle button   move the view
  Gamepad                  all of the game; D-pad up, on the map, shows what the buttons do
  Options -> Enhancements  the loader's settings

BEFORE YOU START
- Switch off any Windows compatibility mode: right-click Patrician3.exe,
  Properties, Compatibility, untick "Run this program in compatibility mode".
- Old fixes are not needed. Remove dgVoodoo and DxWnd settings for this game.
- A patched Patrician3.exe (for other screen sizes, for example): put the original
  back. The loader does nothing in a version of the game that it does not know.
  Steam: "Verify integrity of game files". GOG: "Verify / Repair".

OTHER MODS
It is one or the other: if the loader finds one, it stays off and tells you once.
- version.dll: take it out of the folder to play with OpenMare.
- ddraw_Dll.dll is part of the game. If a mod has replaced it, restore the original
  (verify the game files, as above).
- ddraw.dll in a GOG install belongs to GOG. Leave it there.

STEAM DECK, LINUX  (GOG's game in Wine: set WINEDLLOVERRIDES=winmm=n,b yourself)
Unzip in Desktop Mode, play in Game Mode. No launch option, no layout to set. The
very first start opens the game's window "Test all": click it, confirm until it ends.
Right pad or stick: pointer; close to a button it glides onto it. R2 or A: click.
L2: right click. D-pad: from button to button in windows, menus and the panel; on
the map down: pause, up: all buttons. Left stick: view. L1, R1: zoom. Y: sea map and
back. X: trade. STEAM + X: keyboard for names. To see more of the town at once:
Options, Enhancements, Interface size 1 x.

SOMETHING WRONG?
The log is openmare\openmare.log; openmare.previous.log is the start before that.
The loader writes no names of people or folders into it. Read it before you send
it if you use mods: they can write into it too.
Report problems here, with the log and whether you have GOG or Steam:
  https://github.com/Francesco149/OpenMare/issues

Licences of the parts in this download: openmare\licenses
