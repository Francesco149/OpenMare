# Writing mods

A mod is a folder in `openmare\mods\` with two files. This one is complete: it says every new day how many people live in the first town.

`openmare\mods\first-town\mod.toml`
```toml
[mod]
name = "First town"
version = "1.0"

[config.loud]
type = "bool"
default = true
label = "Write it into the log"
```
`openmare\mods\first-town\init.lua`
```lua
local world = mod.sym.ptr('g_game_world')          -- the game's own record, with the names of kb/types.h
local last
mod.on_frame(function()
  if world.towns == nil or world.day == last then return end     -- no game is loaded, or still the same day
  last = world.day
  if mod.config.get('loud') then mod.log('day', last, 'people', world.towns[0].population) end
end)
```
Start the game; `openmare\openmare.log` has the lines `[first-town] day 12 people 2149`. More: [`mods/`](../../mods) (time, camera, autosave: real ones, small; overview: windows with tables), [`examples/almanac`](../examples/almanac) (writes a table), [`examples/native-hello`](../examples/native-hello) (in C).

**A mod is a program.** It can do what the game can do with the computer. Install only mods whose author you trust.

## What there is to know first
- **Lua 5.1** (LuaJIT without its compiler, with its [FFI](https://luajit.org/ext_ffi.html)). All mods share one state, each has its own global variables. `require 'part'` finds `part.lua` of the mod's own folder first.
- **Everything runs on the game's thread, between two frames**, where the game's data is consistent; a hook runs inside the function it is on. A frame lasts 20 ms: a mod that calculates for long makes the game stutter. Time per mod is in the log when the game ends.
- `init.lua` runs **before the first frame**: windows and data are there, no game is loaded. With `[loader] start = "early"` it runs before the game's own start: the place for hooks on loading; calling the game's functions there crashes it.
- **Errors** are logged with the mod's name and the line. Ten within a minute, or 10 seconds in one piece without an end, and the mod is off until the next start. An error in `init.lua` switches it off at once. What it has patched stays patched.
- Lua cannot catch a wrong address used **through the FFI** or a call with wrong arguments: that is a crash of the game. `mod.mem` never crashes.
- Two starts in a row that did not reach 300 frames: the next one asks whether to start without mods.
- Addresses are those of `kb/` and hold for both editions, GOG and Steam.

## mod.toml
One `key = value` per line: text in `"` or `'`, numbers, `true` / `false`, lists `[ , ]` (over several lines too); `#` starts a remark.

| section | key | what |
|---|---|---|
| `[mod]` | `id` | may be left out: it is the folder's name (letters, digits, `-`, `_`, up to 40) |
| | `name`, `version`, `authors`, `description` | shown to the player |
| | `conflicts = ["a"]` | not started when that mod is there |
| | `load_after = ["a"]`, `load_before = ["b"]` | the order, if those are there; else alphabetical |
| `[dependencies]` | `other-mod = ">=1.2, <2"` | must be there and have started; also `"1.2"` (that or newer), `"*"`. Starts first |
| `[loader]` | `api = "1.0"` | the API it was written for: the first number must be the same, the second not above the loader's |
| | `min_version = "0.2"` | of the loader |
| | `start = "early"` | see above |
| `[config.KEY]` | `type` | `bool`, `int`, `float`, `string` |
| | `default` | needed |
| | `min`, `max` | numbers are kept inside |
| | `values = [...]`, `labels = [...]` | a choice; the labels are what the player reads |
| | `step`, `unit` | of a number on the options screen; the unit with its space: `" %"` |
| | `label`, `description` | for the player: the row, and the line below it when the mouse is on it. Up to about 30 and 180 letters |
| | `restart = true` | only read at the start: the screen says so |

**The options screen shows all of it** (Options -> Enhancements): a page `Mods` with every mod and its switch, and one page for each started mod with a `[config]`. A new value is there at once:
`mod.config.get` has it, `on_change` is called, and called again with the old value if the player takes it back with Cancel. Not on the page: a `string` without `values`, a number without `min` and `max`.

The player's values are in `openmare\settings.ini`, in a section with the mod's name; `[mods]` there switches mods: `first-town = off`. `[loader]` has `mods = off` (all) and `safe_start = ask` / `skip` (no question, without mods) / `off` (always with mods).

## The API, 1.4
New in 1.1: `mod.game`, `mod.input`, `mod.ui`, the pages on the options screen; in 1.2: `mod.input.gamepad`, `press`, `wheel`, `nudge`; in 1.3: windows with `line`, `wheel`, `mark`, `span`, clicks on headings; in 1.4: `mod.ui.targets` and its neighbours, `mod.input.pointer`, `point`, `on_wheel`. A mod that uses them says `api = "1.4"`.

The same `mod.*` as in our loaders for Recettear and Fortune Summoners. An address may be given as a number, an FFI pointer or a name of [`kb/names.tsv`](../../kb/names.tsv).

| | |
|---|---|
| `mod.id`, `name`, `version`, `dir`, `data_dir` | itself; the folders end in `\`, `data_dir` (`openmare\data\ID\`) survives an update |
| `mod.edition`, `loader_version`, `api_version` | `"gog"` or `"steam"`; texts |
| `mod.log(...)` | a line in `openmare.log` (at most 3000 a start) |
| `mod.on_frame(f)` | `f()` before every frame, menus and dialogs included |
| `mod.main(f)` | `f()` once, before the next frame |
| `mod.frame()` | frames so far |

**`mod.config`**: `get(key)` in its declared type; `set(key, value)` -> what was stored (written to the file half a second later); `on_change(f(key, value))`; `schema()` -> the sections, their order.

**`mod.game`**: `running()` a game is on the screen (not a menu, the options, a film); `window_open()` one of its windows is open; `battle()` a sea battle is shown; `town_place()` -> x, y: where the town's view stands, in pixels from the corner of the map (nothing without a town), `town_place(x, y)` moves it there, as near as the map and `[display] scroll` allow; `sea_place()`, `sea_place(x, y)` the same for the sea map (nothing while it is not shown; both in pixels of the screen, so zoom needs no thought); `multiplayer()`, `hot_seat()`;
`places.town(add[, people])`, `places.sea(add)`, `places.battle(add)`: `add(x, y, r, kind, name, own)` for each thing in view that a player can click, with a point of the screen where a click hits it, at every zoom ([kinds](../host/lua/places.lua));
`top()` the address of the screen on top.

**`mod.input`**: `on_key(f(key, again))` before the game sees a key that goes down, `return true` keeps it from the game; `down(name)` is it held now, never while another program is in front;
`key(name)` -> its Windows number: `"a"`, `"5"`, `"f7"`, `"pause"`, `"keypad+"`, `"mouse_middle"`; `typing()` a field for text has the keyboard: leave the letters alone then; `active()` the game is in front.
`gamepad()` -> nil without one (XInput), else `{ lx, ly, rx, ry` (-1 .. 1, up is +, 0 in the dead zone)`, lt, rt` (0 .. 1)`, buttons, pressed` (went down since the last frame)`, slot }`; the bits: `mod.input.XPAD.A`, `B X Y LB RB LS RS START BACK UP DOWN LEFT RIGHT`.
`press(name[, down])` a key or `mouse_left` for the player, `true` down, `false` up, without it both: the game and all mods see it like his own, your `on_key` too; `wheel(notches)`; `nudge(x, y)` moves the pointer. All three do nothing while another program is in front.
`pointer()` -> x, y: where it is in the game's pixels, with fractions, nothing while another program is in front or a film runs; `point(x, y)` puts it there: the game lights up, explains and clicks what lies there, as with a mouse. `on_wheel(f(notches))` before the game sees the wheel, `return true` keeps it; a turn that zooms a map does not come here.

**`mod.ui`**: `notice(text)` a line at the top left in the game's own font, gone after some seconds, only while a game runs; `notice_shown()` is the last one still there.

`window{..}` a window of the game's own kind, below.

What can be clicked at the moment (engine: [`ui-targets.md`](../../docs/findings/ui-targets.md); used by [`mods/gamepad`](../../mods/gamepad)):
`targets([maps])` -> a list of `{ x0, y0, x1, y1 (its rectangle on the screen, in the game's pixels), x, y (a point where a click hits it), kind ("button", "row", "slider", "field", ..), view, group (the window or panel it is in) }`; with `maps = true` also `{ .., place = true, r, name }` for buildings, ships and towns.
Hidden, switched off and covered ones are not in it. `over(x, y)` -> `"town"`, `"sea"` = a map, `"other"` = the interface, and the view's address; `scroll_room(x, y)` -> can the list there go up, down; `window_top()`, `window_open(view)`, `side_menu()`: the window on top, whether one is still open, the panel's menu.

**`mod.fs`**: files, only in the mod's two folders. A plain path like `"maps/a.txt"` is written to `data_dir` and read from there, or else from the mod's folder. `read(path[, offset, length])`, `write(path, text)` (whole or not at all; makes folders), `exists`, `is_dir`, `size`, `list([path])` -> `{ {name, dir, size}, .. }`, `mkdir`, `remove`, `join(a, b, ..)`. A failure is `nil, why`.

**`mod.mem`**: `read_u8 u16 u32 i8 i16 i32 f32 f64 ptr (address)` -> number or `nil`; `write_..(address, value)` -> false if nothing can be written there; `read_bytes(address, n)`, `write_bytes(address, text)`, `read_cstr(address[, max])`; `patch(address, bytes)` also into code; `readable`, `writable(address[, n])`; `scan("8b 0d ?? ?? 6d 00")` -> the first place in the program; `addr(pointer)` -> number; `module([name])`, `base()`.

**`mod.sym`**: the names of this project's research.

| | |
|---|---|
| `fn(name)`, `var(name)` | -> address, C type; the type is nil where it is not known; nil, why for an unknown name |
| `ptr(name)` | a typed pointer to a variable: `ptr('g_game_world').year`; `p[0]` is the variable itself |
| `get(name)`, `set(name, value)` | a plain variable |
| `call(name or address[, type])` | a function of the game to call: `call('ini_read_int')`, `call('frame_limiter', 'uint32_t __cdecl (void)')` |
| `info(name)`, `find(pattern)`, `name_at(address)` | `{name, va, kind, type, this}`; names that match a Lua pattern; the name before an address and the distance |

All records and constants of [`kb/types.h`](../../kb/types.h) are known to the FFI: `ffi.cast('town_t *', p)`, `ffi.C.GOOD_BEER`. Descriptions are in those two files. A `?` there is a guess.

**`mod.hook`**: several mods may hook the same place; `remove(handle)` takes one back. Hooks do nothing on other threads than the game's. A function that is called again by its own hook runs without it.

| | |
|---|---|
| `entry(f, fn(ctx))` | sees each call of `f`: `ctx.ecx edx eax esp ret va`; arguments: `mod.mem.read_u32(ctx.esp + 4)` and on. Changes nothing. A handle, or nil (the log says why). A third argument `{ anywhere = true }` allows an address inside a function: at least 5 bytes that nothing jumps into |
| `typed(f, type, { pre =, post = })` | changes arguments and result. The type may be left out where `kb/` has it. `ctx.args[1..n]` (`this` is the first); in `pre`: `ctx.blocked = true` and `ctx.ret = x` instead of the call; in `post`: `ctx.ret`. Raises an error if it cannot be done. No functions with `...` or records passed by value |
| `callsite(address, { pre =, post =, prio =, pop = })` | one `call` instruction (`e8`): `ctx` has the registers, which may be changed, arguments from `ctx.esp`; `ctx.skip = true` in `pre` leaves the call out. `pop`: bytes the function takes off the stack, if the loader's guess (its first `ret`) is wrong |
| `calls_to(f)` | the addresses of all such calls |

```lua
local ffi = require('ffi')
mod.hook.typed('ini_read_int', { post = function(c)           -- int32_t (void *this, const char *section, const char *key, int32_t def, const char *file)
  if ffi.string(c.args[3]) == 'TTDelay' then c.ret = 100 end  -- tooltips come sooner; needs start = "early"
end })
```
Cost under wine on a fast machine: an empty `on_frame` below 1 us, an entry hook 1 us, a typed hook 5 us a call. Do not hook what is called for every sprite.

## Windows
`mod.ui.window{..}` makes a parchment window like the game's ship overview, over the town or the sea map: its paper, fonts, buttons, scroll bar, wheel, sounds and tooltips. Esc, right click
and the X close it, and so does any window the game opens; clicks do not reach the town below; the world goes on. Complete, `init.lua` of a mod with `api = "1.1"`:
```lua
local world, names = mod.sym.ptr('g_game_world'), 0x6dda00      -- the names of the towns are a table of texts
local function content()                                         -- asked again twice a second while the window is open
  local rows = {}
  for i = 0, world.town_count - 1 do
    local people = world.towns[i].population
    rows[#rows + 1] = { mod.mem.read_cstr(mod.mem.read_u32(names + 4 * i)), { text = people, color = people < 2200 and 'red', tip = 'All inhabitants' },
      click = function(row) mod.log('clicked', row[1]) end }
  end
  return { columns = { { title = 'Town' }, { title = 'Inhabitants', align = 'right' } }, rows = rows, sort = { col = 2, down = true } }
end
local window = mod.ui.window { title = 'Towns', content = content }
mod.input.on_key(function(key, again)
  if key == mod.input.key('u') and not again and not mod.input.typing() and mod.game.running() then window:toggle() return true end
end)
```
| | |
|---|---|
| `window{ .. }` | `title`; `content = function(window, tab)`, or `tabs = { { id =, title =, content = }, .. }`, up to five at 800x600; `every` seconds between two questions (0.5); `width`, `height`, else as the content asks; `min_width`, `max_width` (1000); `on_tab = function(window)` when a tab is chosen or the window opens |
| its methods | `open([tab])` -> false if the game has a window that must be answered first; `close()`, `toggle([tab])`, `is_open()`; `show([tab])` another tab, or the same one laid out anew when its size changes; `refresh()` asks at once; `room()` the width a table can have |
| content | one block or a list of blocks from top to bottom, with `title =` instead of the window's if you like |
| a text | `{ text =, bold =, align = 'left' / 'center' / 'right', color = }`, broken into lines |
| a line | `{ line = { piece, .. }, rows = at least so many }`: pieces beside each other, broken into rows where the room ends. A piece is a text or what a cell can be, with `bold`, `width`, `align`, `gap` (behind it, 8); those with `click = function()` or `wheel = function(notches)` get a light ground |
| buttons | `{ buttons = { { text =, click = function() .. end, enabled =, label = 'before it' }, .. } }`, a row at the lower edge |
| a table | `{ columns =, rows =, foot = a row in bold below, sort = { col =, down = }, empty = 'text without rows', id = 'its name' }`; one in a tab. More rows than fit: a scroll bar |
| a column | `title` or `icon`, `align`, `tip` (tooltip of the heading), `width` (else the widest cell), `min`, `shrink = true` (gives way when there is too little room), `sort = false`, `gap` (behind it), `color`, `mark`; `span = 3`: its title stands over three columns; `click = function(column)`: instead of sorting |
| a row | the cells `[1]`, `[2]`, ..; `click = function(row, column)`: it lights up under the mouse; `color`, `bold`, `selected`, `tip`; `under = true`: stays below the row before it when sorted |
| a cell | a text, a number, nil, or `{ text =, icon =, icon_right = true, color =, tip =, sort = what it is sorted by, click =, wheel = function(notches, row, column), mark = true, bold =, align = }`. `mark`: chosen, on a yellow ground. Over a cell with `wheel` the wheel does not scroll; + is away from the player |
| colours | `black`, `red`, `green`, `blue`, `grey`, `dark`, or 0xAARRGGBB |
| pictures | `barrel`, `last` (the bale of a load), `coin`, `health`, `anchor`, `sailing`, `captain`, `crew`, `goods`, `money`, `weapons`, `repair`, `building`, `sunk`, `route` |

A click on a heading sorts, a second one turns the order round. Texts are in the game's character set (Windows-1252, but `@` is its sign for "average"). Only one such window is open at a time. An error in a content function closes nothing:
it is logged like any other, and the mod is switched off, with its window, after ten.

## Mods in C
`NAME.dll` (32 bit) in the folder `NAME` instead of `init.lua`; all of the interface is in [`host/openmare_mod.h`](../host/openmare_mod.h). Nothing catches its errors. `api->hook` replaces a function directly and is the fast way.

## Trying things out
`openmare\settings.ini`: `[dev]`, `server = on`. The game then takes Lua from this computer (port 27300 or the next free one; the log has it): `python3 loader/tools/ml.py lua 'mod.sym.ptr("g_game_world").year'` with a game started by `ml.py`. Global variables stay from one call to the next. Switch it off again: every program on the computer could use it.
