-- gamepad: the whole game with a pad, or on a Steam Deck as it comes out of the box.
--
-- Two ways in, one meaning.  A pad that Windows or Proton shows by XInput is read here.  On a Steam Deck, Steam gives this game its layout "Keyboard (WASD) and
-- Mouse", as every old game without a pad: the right pad and stick are the mouse, the triggers its buttons, the left stick W A S D, L1 and R1 the wheel, and the
-- other buttons are keys (KEYS below).  So there nothing has to be set up in Steam either.  What a button does is done with keys and mouse buttons of the game.
-- nav.lua: the D-pad steps from button to button.  snap.lua: the pointer glides the last bit onto a thing.
local ffi = require('ffi')
ffi.cdef 'unsigned long __stdcall GetEnvironmentVariableA(const char *name, char *to, unsigned long room);'
local cfg, input, game, mem = mod.config, mod.input, mod.game, mod.mem
local nav, snap = require('nav'), require('snap')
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
  { 'X', 'trade window' }, { 'Y', 'sea map, and back to the town' }, { 'B', 'closes the window; from the panel back to the map' }, { 'Menu', 'options, saving', deck = 'Menu (right, small)' }, { 'View', 'overview of offices, goods, ships and towns', deck = 'View (left, small)' },
  { 'D-pad in windows, menus, panel', 'from button to button; so does the left stick in a window', deck = 'D-pad in windows, menus, panel' },
  { 'D-pad on the map', 'down: pause, left and right: speed, up: this list' }, { 'Hold B, D-pad on the map', 'from building to building, from town to town' }, { 'LB, RB while trading', 'amount: 1, 5, 50, all', deck = 'L1, R1 or left pad while trading' },
  { 'Hold left stick pressed', 'the pointer does not snap to things' },
}
local help = mod.ui.window { title = 'Buttons', min_width = 520, content = function()
  local rows = {}
  for i, h in ipairs(HELP) do rows[i] = { on_deck and h.deck or h[1], h[2] } end
  if on_deck then rows[#rows + 1] = { 'STEAM + X', 'keyboard on the screen, for names' } end
  return { id = 'buttons', columns = { { title = 'Button', sort = false }, { title = 'What it does', sort = false } }, rows = rows }
end }
local going                                                      -- the direction held: again and again after a while
local other                                                     -- B is held: on the map the D-pad does what it does not do by itself
local function step(dir, maps)
  nav.step(dir, maps)
  snap.moved()
end
local function cross(dir, speed, amount)                        -- the D-pad: steps between buttons; on the map the speed
  return function()
    if help:is_open() then help:close() return end
    if cfg.get('steps') and nav.wants() and not (other and game.running() and not game.window_open()) then going = { dir = dir, at = now_ms[0] + 380 } step(dir) return end
    if not game.running() then return end
    if (cfg.get('map') == 'things') ~= (other == true) and not game.window_open() then going = { dir = dir, at = now_ms[0] + 380, maps = true } step(dir, true) return end
    if game.window_open() then tap(amount) elseif type(speed) == 'function' then speed() else tap(speed) end
  end
end
local trade = mod.sym.ptr('g_ui_trade_window')
local function amount(by)                                       -- the trade window's 1, 5, 50, Max; true = it is open
  local w = trade[0] ~= nil and mem.addr(trade[0])
  if not w or mod.ui.window_top() ~= w then return false end
  local n = mem.read_u32(w + 0x520) + by                        -- the button chosen, 0 .. 3
  if n >= 0 and n <= 3 then tap(tostring(n + 1)) end
  return true
end
local function in_game(f) return function() if game.running() then f() end end end
local DOES = {
  a = 'mouse_left', rt = 'mouse_left', lt = 'mouse_right',      -- held as long as the button is
  b = function() if game.window_open() or not game.running() then tap 'esc' elseif nav.back() then snap.moved() end end,     -- no Esc without a window: one press too many would open the options
  start = function() tap 'esc' end,
  x = in_game(function() tap 'space' end), y = in_game(other_view), back = in_game(function() tap 'o' end),
  rs = in_game(function() tap 'home' end),
  up = cross('up', function() help:open() end, '1'), right = cross('right', 'keypad+', '2'), down = cross('down', 'pause', '3'), left = cross('left', 'keypad-', '4'),
}
local free                                                      -- since when the left stick is held down: no snapping; a short press is the zoom
local by = {}                                                   -- mouse button -> how many pad buttons hold it
local function down(button)
  local d = DOES[button]
  nav.acted = now_ms[0]
  if button == 'ls' then free = now_ms[0] return end
  if button == 'b' then other = true end
  if type(d) == 'function' then d() return end
  by[d] = (by[d] or 0) + 1
  hold(d)
end
local function up(button)
  local d = DOES[button]
  if going and going.dir == button then going = nil end
  if button == 'b' then other = nil end
  if button == 'ls' then
    if free and now_ms[0] - free < 350 and game.running() then tap 'home' end
    free = nil
    return
  end
  if type(d) == 'function' or not by[d] then return end
  by[d] = by[d] > 1 and by[d] - 1 or nil
  if not by[d] then let(d) end
end

---------------------------------------------------------------- the Steam Deck's keys
KEYS = { [K 'space'] = 'a', [K 'e'] = 'b', [K 'r'] = 'x', [K 'f'] = 'y', [K 'tab'] = 'back', [K 'shift'] = 'ls', [K 'up'] = 'up', [K 'down'] = 'down', [K 'left'] = 'left', [K 'right'] = 'right' }
local ARROW = { up = true, down = true, left = true, right = true }
local STICK = { [K 'w'] = 'up', [K 's'] = 'down', [K 'a'] = 'left', [K 'd'] = 'right' }      -- the left stick
local pressed, used = {}, false                                 -- keys that are down
if on_deck then
  input.on_key(function(key, again)
    if sent[key] then sent[key] = sent[key] > 1 and sent[key] - 1 or nil return end     -- ours: for the game
    local button = KEYS[key]
    if not cfg.get('deck') or input.typing() then return end
    if STICK[key] and cfg.get('steps') and (game.window_open() or not game.running()) then
      if not again and not pressed[key] then pressed[key] = 'stick' going = { dir = STICK[key], at = now_ms[0] + 380, key = key } step(STICK[key]) end
      return true
    end
    if not button then return end
    if ARROW[button] and not cfg.get('steps') and not game.running() then return end
    if not again and not pressed[key] then used = true pressed[key] = button down(button) end
    return true
  end)
  input.on_wheel(function(notches) return cfg.get('deck') and amount(notches) end)          -- L1, R1
end

---------------------------------------------------------------- a pad
local BUTTON = { [PAD.A] = 'a', [PAD.B] = 'b', [PAD.X] = 'x', [PAD.Y] = 'y', [PAD.BACK] = 'back', [PAD.START] = 'start', [PAD.LS] = 'ls', [PAD.RS] = 'rs', [PAD.UP] = 'up', [PAD.DOWN] = 'down', [PAD.LEFT] = 'left', [PAD.RIGHT] = 'right' }
local was, wheel_at, by_stick = {}, 0, -1000                    -- by_stick: when the right stick last moved the pointer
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
    local v = (0.15 + 0.85 * r * r) * mod.sym.get('g_client_h') * cfg.get('speed') / 100 * t / 1000 * (free and 1 or snap.brake(cfg.get('snap')))
    by_stick = now_ms[0]
    input.nudge(p.rx / r * v, -p.ry / r * v)
  end
  local view = game.running() and not input.typing() and not game.window_open()
  for name, on in pairs { left = p.lx < -0.35, right = p.lx > 0.35, up = p.ly > 0.35, down = p.ly < -0.35 } do
    if view and on then hold(name) else let(name) end
  end
  local tilt = cfg.get('steps') and not view and not input.typing() and math.max(math.abs(p.lx), math.abs(p.ly)) or 0
  if tilt < 0.4 then
    if going and going.stick then going = nil end
  elseif tilt > 0.6 then
    local dir = math.abs(p.lx) > math.abs(p.ly) and (p.lx > 0 and 'right' or 'left') or (p.ly > 0 and 'up' or 'down')
    if not going or going.stick and going.dir ~= dir then going = { dir = dir, at = now_ms[0] + 380, stick = true } step(dir) end
  end
  local turn = (bit.band(p.buttons, PAD.RB) ~= 0 and 1 or 0) - (bit.band(p.buttons, PAD.LB) ~= 0 and 1 or 0)
  wheel_at = turn == 0 and 0 or wheel_at - t                    -- held: again and again
  if turn ~= 0 and wheel_at <= 0 then
    if not amount(turn) then input.wheel(turn) end
    wheel_at = 160
  end
end
local function nothing()                                        -- the pad is gone, switched off, or another program is in front
  for button, on in pairs(was) do if on then was[button] = nil up(button) end end
  for name in pairs(held) do let(name) end
  going, free, other = nil, nil, nil
end

local shown, clicking = mod.fs.exists('shown'), false
mod.on_frame(function()
  for k, at in pairs(tapped) do if now_ms[0] >= at or now_ms[0] < at - 100 then tapped[k] = nil input.press(k, false) end end
  for key, button in pairs(pressed) do
    if not input.down(key) then
      pressed[key] = nil
      if button ~= 'stick' then up(button) elseif going and going.key == key then going = nil end
    end
  end
  local p = cfg.get('pad') and input.gamepad()
  if p and input.active() then read(p) elseif next(was) or next(held) and not next(pressed) then nothing() end
  if going and now_ms[0] >= going.at then going.at = now_ms[0] + 110 if going.maps and not game.window_open() then step(going.dir, true) elseif nav.wants() then step(going.dir) else going = nil end end
  if on_deck or p then
    local click = input.down('mouse_left')                      -- a click of the right pad or R2 on a Deck comes as the mouse's
    if click and not clicking then nav.clicked() nav.acted = now_ms[0] end
    clicking = click
    nav.moved = false
    nav.tick()
    if nav.moved then snap.moved() end
    local mine = on_deck and cfg.get('deck') or now_ms[0] - by_stick < 400
    snap.tick(cfg.get('snap'), mine, free ~= nil, next(by) ~= nil or input.down('mouse_left') or input.down('mouse_right') or nav.pull ~= nil)
  end
  if used and not shown and cfg.get('help') and game.running() and not game.window_open() and help:open() then shown = true mod.fs.write('shown', '1') end
end)
