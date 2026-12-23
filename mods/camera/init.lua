-- camera: W A S D, dragging with the middle button, scrolling at the edges.
--
-- The game itself scrolls with the arrow keys and at the edges.  So this mod moves nothing for them: it holds the arrow keys down for W A S D, keeps the mouse
-- two pixels away from an edge that shall not scroll, and changes the two numbers that say how fast it goes.
local mem, input, game = mod.mem, mod.input, mod.game
local town, map = mod.sym.ptr('g_town_view'), mod.sym.ptr('g_ui_nav_map')
local mouse_x, mouse_y = mod.sym.ptr('g_mouse_x'), mod.sym.ptr('g_mouse_y')
local visible = mod.sym.call('ui_view_is_visible', 'uint8_t __thiscall (void *this)')
local town_scroll = mod.sym.call('town_view_set_scroll', 'char __thiscall (void *this, int x, int y)')
local map_center = mod.sym.call('ui_nav_map_center_on', 'int __thiscall (void *this, int x, int y)')
local cfg = {}
for k in pairs((mod.config.schema())) do cfg[k] = mod.config.get(k) end
mod.config.on_change(function(k, v) cfg[k] = v end)

local HELD = 0x6dcbc0                                           -- the game's table of held keys, one byte for each: 3 = went down, bit 1 goes with the release
local ARROW = { [input.key 'w'] = input.key 'up', [input.key 'a'] = input.key 'left', [input.key 's'] = input.key 'down', [input.key 'd'] = input.key 'right' }
local ours = {}
local function release(arrow)
  if ours[arrow] then ours[arrow] = nil mem.write_u8(HELD + arrow, 0) end
end

---------------------------------------------------------------- W A S D
local function keys(on)                                         -- -> is any key moving the view?
  local any = false
  local free = on and not input.down('ctrl') and not input.down('alt')
  for key, arrow in pairs(ARROW) do
    local real = input.down(arrow)
    if free and cfg.wasd and input.down(key) then ours[arrow] = true mem.write_u8(HELD + arrow, 3) any = true
    elseif not real then release(arrow) else ours[arrow] = nil end
    any = any or real
  end
  return any
end

---------------------------------------------------------------- the edges and the speed
local base, last = {}, {}
local function pace(address, percent)                           -- the number is a time, so twice as fast is half of it
  local now = mem.read_i32(address)
  if not now or now <= 0 then return end
  if now ~= last[address] then base[address] = now end          -- the game has set it anew
  local v = math.max(1, math.floor(base[address] * 100 / percent + 0.5))
  if v ~= now then mem.write_i32(address, v) end
  last[address] = v
end
local MIN_X, MIN_Y, MAX_X, MAX_Y = mod.sym.ptr('g_mouse_min_x'), mod.sym.ptr('g_mouse_min_y'), mod.sym.ptr('g_mouse_max_x'), mod.sym.ptr('g_mouse_max_y')
local width, height = mod.sym.ptr('g_client_w'), mod.sym.ptr('g_client_h')
local kept
local function edges(keep)                                      -- the limits the game itself has for the mouse
  if keep then
    if not kept then kept = { MIN_X[0], MIN_Y[0], MAX_X[0], MAX_Y[0] } end
    MIN_X[0], MIN_Y[0], MAX_X[0], MAX_Y[0] = 2, 2, width[0] - 2, height[0] - 2
    mouse_x[0] = math.max(2, math.min(mouse_x[0], width[0] - 3))
    mouse_y[0] = math.max(2, math.min(mouse_y[0], height[0] - 3))
  elseif kept then
    MIN_X[0], MIN_Y[0], MAX_X[0], MAX_Y[0] = kept[1], kept[2], kept[3], kept[4]
    kept = nil
  end
end

---------------------------------------------------------------- dragging
local TOWN_X, TOWN_Y, TILE_W, TILE_H = 0xc644, 0xc640, 0x510, 0x514     -- in the town view: first column and row on the screen, size of a tile
local MAP_X, MAP_Y, VIEW_X, VIEW_Y, VIEW_W, VIEW_H = 0x29e4, 0x29e6, 0x14, 0x18, 0x2c, 0x30
local from
local function drag(on)
  if not on or not cfg.drag or not input.down('mouse_middle') then from = nil return end
  local view = visible(town[0]) ~= 0 and town[0] or map[0] ~= nil and visible(map[0]) ~= 0 and map[0] or nil
  if not view then from = nil return end
  local v, x, y = mem.addr(view), mouse_x[0], mouse_y[0]
  local is_town = view == town[0]
  if not from or from.v ~= v then
    local l, t = mem.read_i32(v + VIEW_X), mem.read_i32(v + VIEW_Y)
    if x < l or y < t or x >= l + mem.read_i32(v + VIEW_W) or y >= t + mem.read_i32(v + VIEW_H) then return end    -- it has to begin in the view
    from = { v = v, x = x, y = y }
    if is_town then from.sx, from.sy = mem.read_i32(v + TOWN_X), mem.read_i32(v + TOWN_Y)
    else from.sx, from.sy = mem.read_i16(v + MAP_X), mem.read_i16(v + MAP_Y) end
  end
  local dx, dy = from.x - x, from.y - y
  if is_town then                                               -- whole tiles; two rows are one tile high
    local w, h = mem.read_i32(v + TILE_W), mem.read_i32(v + TILE_H) + 1
    town_scroll(view, from.sx + math.floor(dx / w + 0.5), from.sy + 2 * math.floor(dy / h + 0.5))
  elseif from.dx ~= dx or from.dy ~= dy then
    map_center(view, from.sx + dx + math.floor(mem.read_i32(v + VIEW_W) / 2), from.sy + dy + math.floor(mem.read_i32(v + VIEW_H) / 2))
  end
  from.dx, from.dy = dx, dy
end

local was_active = true
mod.on_frame(function()
  local active = input.active()
  if was_active and not active then                             -- Alt+Tab with a key held: its release goes to the other program, and the view would run on
    for key, arrow in pairs(ARROW) do mem.write_u8(HELD + key, 0) mem.write_u8(HELD + arrow, 0) end
  end
  was_active = active
  local on = active and game.running() and not input.typing() and not game.window_open()
  local by_key = keys(on)
  edges(not cfg.edge and game.running())
  if not on then from = nil return end
  local percent = by_key and cfg.key_speed or cfg.edge_speed
  pace(mem.addr(town[0]) + 0x4e8, percent)
  if map[0] ~= nil then pace(mem.addr(map[0]) + 0x2918, percent) end
  drag(on)
end)
