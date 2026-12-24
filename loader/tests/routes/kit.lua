-- kit.lua: what run.py asks the game for.  Global functions of the developers' console.
ffi, mem = require 'ffi', mod.mem
WORLD, SHIPS, ROUTES = mod.sym.ptr 'g_game_world', mod.sym.ptr 'g_ships', mod.sym.ptr 'g_routes'
if WORLD.towns == nil then return 'no game is loaded' end
me = mem.read_u32(0x6dfc14)
SHIP = SHIP or WORLD.merchants[me].ship_head
function captain(ship)                                          -- a route needs one: he is made as the game makes them
  local i = mod.sym.call('captain_alloc', 'uint32_t __thiscall (void *, int32_t)')(ffi.cast('void *', mod.sym.var 'g_ships'), 0) % 65536
  SHIPS.captains[i].owner = me SHIPS.ships[ship].captain = i
end
function town(name) for t = 0, WORLD.town_count - 1 do if mem.read_cstr(mem.read_u32(0x6dda00 + 4 * t)) == name then return t end end end
function hex(at, n) return (mem.read_bytes(at, n):gsub('.', function(c) return ('%02x'):format(c:byte()) end)) end
function ring(ship)                                             -- the stops as they lie in the pool, each: number, 220 bytes; from the ship's current one
  local out, k = {}, SHIPS.ships[ship].route_stop
  local first = k
  while k < ROUTES.count do
    out[#out + 1] = k .. ':' .. hex(mem.addr(ROUTES.stops + k), 220)
    k = ROUTES.stops[k].next
    if k == first then break end
  end
  return table.concat(out, ' ')
end
function limits() return hex(mem.addr(WORLD.merchants + me) + 1352, 80) end      -- the last prices the player has used
local function view(slot)
  local t, v = mem.addr(mod.sym.ptr('g_town_view')[0]), ffi.new 'int32_t[3]'
  ffi.cast('void (__thiscall *)(uint32_t, int32_t *)', mem.read_u32(mem.read_u32(t) + slot))(t, v)
  return v[0], v[1]
end
function place(what, a, b)                                      -- the point of the game's picture of something in the window of routes
  local w = package.loaded['openmare.routes'].window
  local px, py = view(0x60) local sx, sy = view(0x40)
  local x, y = math.floor((sx - w.w) / 2), math.floor((sy - w.h) / 2)
  x, y = px + (x < 0 and 0 or x - x % 4), py + math.max(0, math.min(16, y))
  local cx, cy
  if what == 'row' then                                         -- first cell of the row, column
    for i, r in ipairs(w.area.rows) do
      local c = type(r[1]) == 'table' and r[1].text or r[1]
      if c == a then cy = w.area.y0 + 20 * (i - 1 - w.area.top) + 8 end
    end
    cx = (w.area.cols[b or 1][1] + w.area.cols[b or 1][2]) / 2
  elseif what == 'head' then cx, cy = w.area.cols[a][1] + 20, w.area.head + 8
  elseif what == 'item' then for _, e in ipairs(w.items) do if e[4].text == a then cx, cy = (e[1] + e[2]) / 2, e[3] + 8 end end
  elseif what == 'button' then cx, cy = 28 + 134 * (a - 1) + 64, w.h - 32 end
  if not cx or not cy then return 'none' end
  return math.floor(x + cx) .. ' ' .. math.floor(y + cy)
end
LOG = LOG or {}
if not HOOK then                                                -- what a ship does at a stop: number of the stop, cargo and money before and after
  local was
  local function cargo(s) local t = {} for g = 0, 19 do t[g + 1] = s.cargo[g] end return table.concat(t, ',') end
  HOOK = mod.hook.typed('route_trade_at_stop', 'void __thiscall (void *this, ship_t *ship, void *office)', {
    pre = function(c) local s = c.args[2] was = s.merchant == me and { s.route_stop, cargo(s), WORLD.merchants[me].gold } or nil end,
    post = function(c) local s = c.args[2]
      if was then LOG[#LOG + 1] = table.concat({ WORLD.tick, was[1], s.town, was[2], cargo(s), was[3], WORLD.merchants[me].gold }, ' ') end end })
end
return 'ready'
