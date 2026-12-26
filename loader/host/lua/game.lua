-- game.lua: mod.game, mod.input, mod.ui: what nearly every mod needs to know of the running game.  Runs once inside api.lua; returns make(own hook) -> the three tables.
local host, mem, sym, hook_typed = ...
local ffi = require('ffi')
ffi.cdef [[
  short __stdcall GetAsyncKeyState(int key);
  void *__stdcall GetForegroundWindow(void);
  unsigned long __stdcall GetWindowThreadProcessId(void *window, unsigned long *process);
  unsigned long __stdcall GetCurrentProcessId(void);
]]
local user32 = ffi.load('user32')
local GAME_SCREEN, TOWN_VIEW, TOP, TYPING = sym.var('g_ui_game_screen'), sym.var('g_town_view'), sym.va('g_screen_list') + 0xc, sym.var('g_edit_focus')
local MULTIPLAYER = 0xc                                         -- in session_t.flags

---------------------------------------------------------------- mod.game
local game = {}
function game.top()                                             -- the address of the screen on top, or nil
  local node = mem.read_ptr(TOP)
  return node and node ~= 0 and mem.read_ptr(node + 8) or nil
end
function game.running()                                         -- a game is on the screen: no menu, options, film
  local s = mem.read_ptr(GAME_SCREEN)
  return s ~= nil and s ~= 0 and (mem.read_ptr(TOWN_VIEW) or 0) ~= 0 and game.top() == s
end
function game.multiplayer() return bit.band(sym.get('g_session').flags, MULTIPLAYER) ~= 0 end
function game.hot_seat() return sym.get('g_session').skip_day ~= 0 end
function game.battle() return mem.read_u8(sym.va('g_battle_mgr') + ffi.offsetof('battle_mgr_t', 'view_slot')) ~= 255 end        -- a sea battle is shown
function game.town_place(x, y)                                   -- where the town's view stands, in pixels from the corner of the map; with x, y: moves it there, as near as it can
  if x then return host.town_place(x, y) end
  return host.town_place()
end
function game.sea_place(x, y)                                    -- the same for the sea map; nothing while it is not shown
  if x then return host.sea_place(x, y) end
  return host.sea_place()
end
game.places = assert(loadstring(host.places_lua, '=places'))(mem, sym, ffi, host)       -- town(add), sea(add), battle(add): places.lua
local any_open = sym.call('ui_parchment_any_open', 'uint8_t __cdecl (void)')
function game.window_open() return any_open() ~= 0 end        -- one of the parchment windows

---------------------------------------------------------------- mod.input
local input = {}
local KEYS = { backspace = 8, tab = 9, enter = 13, shift = 16, ctrl = 17, alt = 18, pause = 19, esc = 27, space = 32, pageup = 33, pagedown = 34, ['end'] = 35, home = 36,
  left = 37, up = 38, right = 39, down = 40, insert = 45, delete = 46, ['keypad+'] = 107, ['keypad-'] = 109, ['+'] = 187, [','] = 188, ['-'] = 189, ['.'] = 190,
  mouse_left = 1, mouse_right = 2, mouse_middle = 4 }
for i = 0, 9 do KEYS[tostring(i)] = 48 + i; KEYS['keypad' .. i] = 96 + i end
for i = 0, 25 do KEYS[string.char(97 + i)] = 65 + i end
for i = 1, 12 do KEYS['f' .. i] = 111 + i end
function input.key(name)                                        -- the Windows number of a key
  return type(name) == 'number' and name or KEYS[tostring(name):lower()] or error('no key is called ' .. tostring(name), 2)
end
local pid = ffi.new('unsigned long[1]')
function input.active()                                         -- the game has the keyboard, not another program
  local w = user32.GetForegroundWindow()
  if w == nil then return false end
  user32.GetWindowThreadProcessId(w, pid)
  return pid[0] == ffi.C.GetCurrentProcessId()
end
function input.down(name) return user32.GetAsyncKeyState(input.key(name)) < 0 and input.active() end
function input.typing() return mem.read_u8(TYPING) ~= 0 end     -- a field for text has the keyboard

input.XPAD = { UP = 0x1, DOWN = 0x2, LEFT = 0x4, RIGHT = 0x8, START = 0x10, BACK = 0x20, LS = 0x40, RS = 0x80, LB = 0x100, RB = 0x200, A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000 }
local pad, pad_frame, pad_before = nil, nil, 0
function input.gamepad()                                        -- nil without one, else { lx, ly, rx, ry (-1 .. 1, up = +), lt, rt (0 .. 1), buttons, pressed (went down since the last frame), slot }
  if pad_frame == host.frame() then return pad end
  pad_frame = host.frame()
  local n, buttons, lx, ly, rx, ry, lt, rt = host.pad()
  if not n then pad, pad_before = nil, 0 return nil end
  pad = { slot = n, buttons = buttons, pressed = bit.band(buttons, bit.bnot(pad_before)), lx = lx, ly = ly, rx = rx, ry = ry, lt = lt, rt = rt }
  pad_before = buttons
  return pad
end
-- Pressed for the player: the game and every mod see them like his own.  Nothing while another program is in front
function input.press(name, down)                                -- down: true, false; nil: down and up again
  local key = input.key(name)
  if down ~= false and not input.active() then return false end
  if down ~= false then host.press(key, true) end
  if not down then host.press(key, false) end
  return true
end
function input.wheel(notches) if input.active() then host.wheel(notches) end end        -- + is up
function input.nudge(dx, dy) if input.active() then host.nudge(dx, dy) end end          -- moves the pointer, by pixels of the screen
function input.pointer() return host.pointer() end             -- where it is, in the game's pixels, with fractions; nothing while another program is in front
function input.point(x, y) return host.point(x, y) end          -- puts it there

local ON_WHEEL = 0x4b9410                                       -- ui_screen_list_on_mouse_wheel
local ON_KEY_DOWN = 0x4c0be0                                    -- the window's WM_KEYDOWN
local watchers = {}
local function key_pre(ctx)
  local key, again = ctx.args[2], bit.band(ctx.args[4], 0x4000) ~= 0
  for _, w in ipairs(watchers) do
    if not host.off[w.m] and w.f(key, again) == true then ctx.blocked, ctx.ret = true, 0 return end
  end
end

local wheels, turned = {}, 0
local function wheel_pre(ctx)
  turned = turned + bit.arshift(bit.lshift(ctx.args[3], 16), 16)
  local notches = turned > 0 and math.floor(turned / 120) or math.ceil(turned / 120)
  if notches == 0 then return end
  for _, w in ipairs(wheels) do
    if not host.off[w.m] and w.f(notches) == true then turned = turned - notches * 120 ctx.blocked, ctx.ret = true, 0 return end
  end
  turned = turned - notches * 120
end

---------------------------------------------------------------- mod.ui
local ui = {}
for name, f in pairs(assert(loadstring(host.targets_lua, '=loader'))(host, mem, sym, game)) do ui[name] = f end        -- targets, over, scroll_room, window_top, side_menu
function ui.notice_shown() return game.running() and host.notice_shown() end
function ui.notice(text) return game.running() and host.notice(tostring(text)) end  -- a line in the game's own font, where it says "Game speed"; gone after a few seconds (ui/notice.c)
return function(m, window)                                              -- the tables for one mod
  local own = setmetatable({}, { __index = input })
  function own.on_key(f)                                        -- f(key, again) before the game sees a key that goes down; true = the game does not get it
    if type(f) ~= 'function' then error('mod.input.on_key(function(key, again))', 2) end
    if #watchers == 0 then hook_typed(0, ON_KEY_DOWN, 'int32_t __thiscall (void *this, int32_t key, int32_t count, int32_t flags)', { pre = key_pre }) end
    watchers[#watchers + 1] = { m = m, f = f }
  end
  function own.on_wheel(f)                                      -- f(notches) before the game sees the wheel, + is away from the player; true = the game does not get it.  A turn that zooms a map does not come here
    if type(f) ~= 'function' then error('mod.input.on_wheel(function(notches))', 2) end
    if #wheels == 0 then hook_typed(0, ON_WHEEL, 'int32_t __thiscall (void *this, int32_t keys, int32_t delta)', { pre = wheel_pre }) end
    wheels[#wheels + 1] = { m = m, f = f }
  end
  return game, own, setmetatable({ window = window }, { __index = ui })
end
