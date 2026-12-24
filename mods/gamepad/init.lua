-- gamepad: the whole game with a pad, or on a Steam Deck as it comes out of the box.
--
-- Two ways in, one meaning.  A pad that Windows or Proton shows by XInput is read here.  On a Steam Deck, Steam gives this game its layout "Keyboard (WASD) and
-- Mouse", as every old game without a pad: the right pad and stick are the mouse, the triggers its buttons, the left stick W A S D, L1 and R1 the wheel, and the
-- other buttons are keys (KEYS below).  So there nothing has to be set up in Steam either.  What a button does is done with keys and mouse buttons of the game.
local ffi = require('ffi')
ffi.cdef 'unsigned long __stdcall GetEnvironmentVariableA(const char *name, char *to, unsigned long room);'
local cfg, input, game, mem = mod.config, mod.input, mod.game, mod.mem
local K, PAD = input.key, input.XPAD
local env = ffi.new('char[8]')
local on_deck = ffi.C.GetEnvironmentVariableA('SteamDeck', env, 8) == 1 and ffi.string(env) == '1'

---------------------------------------------------------------- pressing
local sent, held = {}, {}                                       -- keys of our own that come back to on_key below; what is down, and since which button
local now_ms = mod.sym.ptr('g_total_ms')
local KEYS
local tapped = {}                                               -- key -> when it is let go: some screens (the options) look at their keys once a frame, and miss one that is up again
local function tap(name)
  local k = K(name)
  if tapped[k] then input.press(k, false) end
  if not input.press(k, true) then tapped[k] = nil return end
  tapped[k] = now_ms[0] + 60
  if on_deck and KEYS[k] then sent[k] = (sent[k] or 0) + 1 end
end
local function hold(name) if not held[name] and input.press(name, true) then held[name] = true end end
local function let(name) if held[name] then held[name] = nil input.press(name, false) end end

---------------------------------------------------------------- town and sea map
local town, map = mod.sym.ptr('g_town_view'), mod.sym.ptr('g_ui_nav_map')
local visible = mod.sym.call('ui_view_is_visible', 'uint8_t __thiscall (void *this)')
local function switch(view, slot, on) ffi.cast('int (__thiscall *)(void *, int)', mem.read_u32(mem.read_u32(view) + slot))(ffi.cast('void *', view), on) end
local function other_view()
  if game.window_open() or game.battle() then return end
  if visible(town[0]) ~= 0 then tap 'f8' return end             -- the original's own key; for the way back it has none
  if map[0] == nil or visible(map[0]) == 0 then return end      -- F8 only hides the town: what it does (ui_game_screen_tick@42d310), turned round
  local t, m = mem.addr(town[0]), mem.addr(map[0])
  switch(m, 0xcc, 0) switch(m, 0x34, 0) switch(t, 0xcc, 1) switch(t, 0x34, 1)
end

---------------------------------------------------------------- the buttons
local HELP = {
  { 'Right stick', 'the pointer', deck = 'Right pad, right stick' }, { 'Right trigger, A', 'click', deck = 'R2, A' }, { 'Left trigger', 'right click: orders to ships, closes windows', deck = 'L2' },
  { 'Left stick', 'moves the view' }, { 'LB, RB', 'zoom out, zoom in; scrolls lists', deck = 'L1, R1' }, { 'Press left stick', 'zoom back to 100 %' },
  { 'X', 'trade window' }, { 'Y', 'sea map, and back to the town' }, { 'B', 'closes the window' }, { 'Menu', 'options, saving', deck = 'Menu (right, small)' }, { 'View', 'overview of offices, goods, ships and towns', deck = 'View (left, small)' },
  { 'D-pad down', 'pause' }, { 'D-pad left, right', 'slower, faster' }, { 'D-pad up', 'this list' }, { 'D-pad while trading', 'amount: up 1, right 5, down 50, left all' },
}
local help = mod.ui.window { title = 'Buttons', min_width = 520, content = function()
  local rows = {}
  for i, h in ipairs(HELP) do rows[i] = { on_deck and h.deck or h[1], h[2] } end
  if on_deck then rows[#rows + 1] = { 'STEAM + X', 'keyboard on the screen, for names' } end
  return { id = 'buttons', columns = { { title = 'Button', sort = false }, { title = 'What it does', sort = false } }, rows = rows }
end }
local function cross(speed, amount)                             -- the D-pad: in a window the amounts of the trade window
  return function()
    if not game.running() then return end
    if help:is_open() then help:close() return end
    if game.window_open() then tap(amount) elseif type(speed) == 'function' then speed() else tap(speed) end
  end
end
local function in_game(f) return function() if game.running() then f() end end end
local DOES = {
  a = 'mouse_left', rt = 'mouse_left', lt = 'mouse_right',      -- held as long as the button is
  b = function() if game.window_open() or not game.running() then tap 'esc' end end,        -- not without a window: one press too many would open the options
  start = function() tap 'esc' end,
  x = in_game(function() tap 'space' end), y = in_game(other_view), back = in_game(function() tap 'o' end),
  ls = in_game(function() tap 'home' end), rs = in_game(function() tap 'home' end),
  up = cross(function() help:open() end, '1'), right = cross('keypad+', '2'), down = cross('pause', '3'), left = cross('keypad-', '4'),
}
local by = {}                                                   -- mouse button -> how many pad buttons hold it
local function down(button)
  local d = DOES[button]
  if type(d) == 'function' then d() return end
  by[d] = (by[d] or 0) + 1
  hold(d)
end
local function up(button)
  local d = DOES[button]
  if type(d) == 'function' or not by[d] then return end
  by[d] = by[d] > 1 and by[d] - 1 or nil
  if not by[d] then let(d) end
end

---------------------------------------------------------------- the Steam Deck's keys
KEYS = { [K 'space'] = 'a', [K 'e'] = 'b', [K 'r'] = 'x', [K 'f'] = 'y', [K 'tab'] = 'back', [K 'shift'] = 'ls', [K 'up'] = 'up', [K 'down'] = 'down', [K 'left'] = 'left', [K 'right'] = 'right' }
local ARROW = { up = true, down = true, left = true, right = true }
local pressed, used = {}, false                                 -- keys that are down
if on_deck then
  input.on_key(function(key, again)
    if sent[key] then sent[key] = sent[key] > 1 and sent[key] - 1 or nil return end     -- ours: for the game
    local button = KEYS[key]
    if not button or not cfg.get('deck') or input.typing() then return end
    if ARROW[button] and not game.running() then return end     -- lists in the menus
    if not again and not pressed[key] then used = true pressed[key] = button down(button) end
    return true
  end)
end

---------------------------------------------------------------- a pad
local BUTTON = { [PAD.A] = 'a', [PAD.B] = 'b', [PAD.X] = 'x', [PAD.Y] = 'y', [PAD.BACK] = 'back', [PAD.START] = 'start', [PAD.LS] = 'ls', [PAD.RS] = 'rs', [PAD.UP] = 'up', [PAD.DOWN] = 'down', [PAD.LEFT] = 'left', [PAD.RIGHT] = 'right' }
local was, wheel_at = {}, 0
local ms = mod.sym.ptr('g_frame_ms')
local function change(button, now)
  if now == (was[button] or false) then return end
  was[button] = now
  if now then used = true down(button) else up(button) end
end
local function read(p)
  for bits, button in pairs(BUTTON) do change(button, bit.band(p.buttons, bits) ~= 0) end
  change('rt', p.rt > (was.rt and 0.3 or 0.5)) change('lt', p.lt > (was.lt and 0.3 or 0.5))
  local t = math.min(ms[0], 100)
  local r = math.sqrt(p.rx * p.rx + p.ry * p.ry)
  if r > 0 then                                                 -- slow near the middle, for small buttons; across the height of the screen in about a second
    local v = (0.15 + 0.85 * r * r) * mod.sym.get('g_client_h') * cfg.get('speed') / 100 * t / 1000
    input.nudge(p.rx / r * v, -p.ry / r * v)
  end
  local view = game.running() and not input.typing() and not game.window_open()
  for name, on in pairs { left = p.lx < -0.35, right = p.lx > 0.35, up = p.ly > 0.35, down = p.ly < -0.35 } do
    if view and on then hold(name) else let(name) end
  end
  local turn = (bit.band(p.buttons, PAD.RB) ~= 0 and 1 or 0) - (bit.band(p.buttons, PAD.LB) ~= 0 and 1 or 0)
  wheel_at = turn == 0 and 0 or wheel_at - t                    -- held: again and again
  if turn ~= 0 and wheel_at <= 0 then input.wheel(turn) wheel_at = 160 end
end
local function nothing()                                        -- the pad is gone, switched off, or another program is in front
  for button, on in pairs(was) do if on then was[button] = nil up(button) end end
  for name in pairs(held) do let(name) end
end

local shown = mod.fs.exists('shown')
mod.on_frame(function()
  for k, at in pairs(tapped) do if now_ms[0] >= at or now_ms[0] < at - 100 then tapped[k] = nil input.press(k, false) end end
  for key, button in pairs(pressed) do if not input.down(key) then pressed[key] = nil up(button) end end
  local p = cfg.get('pad') and input.gamepad()
  if p and input.active() then read(p) elseif next(was) or next(held) and not next(pressed) then nothing() end
  if used and not shown and cfg.get('help') and game.running() and not game.window_open() and help:open() then shown = true mod.fs.write('shown', '1') end
end)
