OpenMare mod loader for Patrician III, version {VERSION}
====================================================

Plays your own copy of Patrician III better on a modern PC: a sharp picture at any
monitor size, borderless or in a window, and more settings. This is an early version.
You need the game from GOG or Steam. No game files are in this download.

INSTALL
Unzip into the game's folder, the one that has Patrician3.exe. You should then see
winmm.dll and the folder openmare next to it. Start the game as you always do.

Where is the folder?
  GOG Galaxy: the game, settings button, Manage installation, Show folder.
              Usually C:\GOG Games\Patrician 3
  Steam:      right-click the game, Manage, Browse local files.

No file of the game is replaced or changed, and your saves stay as they are.
To remove it: delete winmm.dll and the folder openmare.

PLAYING
  Alt+Enter                switches between borderless full screen and a window
  Mouse wheel              brings the town closer or shows more of it; Ctrl+0: as it was
  O                        your offices, goods, ships, routes and towns in one window
  Pause                    stops the world; you can still look and give orders
  + and -                  slower and faster than the original's five speeds
  W A S D, middle button   move the view
  Options -> Enhancements  the loader's settings

BEFORE YOU START
- Switch off any Windows compatibility mode: right-click Patrician3.exe,
  Properties, Compatibility, untick "Run this program in compatibility mode".
- Old fixes are not needed. Remove dgVoodoo and DxWnd settings for this game.
- A patched Patrician3.exe (for other screen sizes, for example): put the original
  back. The loader does nothing in a version of the game that it does not know.
  Steam: "Verify integrity of game files". GOG: "Verify / Repair".

OTHER MODS
Other mods for this game change the same things, so it is one or the other. If the
loader finds one, it stays off, tells you once, and the game starts with the other mod.
- version.dll: take it out of the folder to play with OpenMare.
- ddraw_Dll.dll is part of the game. If a mod has replaced it, restore the original
  (verify the game files, as above).
- Another winmm.dll: only one of the two can be there. Keep a copy of the other one
  before you unzip, and put it back if you remove this loader.
- ddraw.dll in a GOG install belongs to GOG. Leave it there.
To try two at once anyway, write this into openmare\settings.ini:
  [loader]
  beside_others = on

LINUX AND STEAM DECK (Proton)
Put this into the game's launch options in Steam:
  WINEDLLOVERRIDES="winmm=n,b" %command%
The Steam Deck has not been tried yet.

SOMETHING WRONG?
The log is openmare\openmare.log (the start before that: openmare.previous.log).
If the game's folder cannot be written to, look in %LOCALAPPDATA%\OpenMare.
The loader writes no names of people or folders into it. Read it before you send
it if you use mods: they can write into it too.
Report problems here, with the log and whether you have GOG or Steam:
  https://github.com/Francesco149/OpenMare/issues

Licences of the parts in this download: openmare\licenses
