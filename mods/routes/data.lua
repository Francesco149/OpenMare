-- data.lua: what the window reads: ships, stops, goods, towns, prices, sailing times.  What an order means and where it stands: docs/findings/route-window.md;
-- which prices a player may see: docs/findings/overview-data.md.
local ffi = require('ffi')
local mem, sym = mod.mem, mod.sym
local W, S, ROUTES, SESSION = sym.ptr('g_game_world'), sym.ptr('g_ships'), sym.ptr('g_routes'), sym.ptr('g_session')
local D = { ALL = 1000000000, MOST = 20 }                       -- the game's figure for "Max"; as many stops as its own panel shows
local floor, band = math.floor, bit.band

local function bytes(at, n) return { mem.read_bytes(at, n):byte(1, n) } end
local IN_BARRELS, KIND, MIN_CREW = bytes(0x672c14, 24), bytes(0x672c88, 24), bytes(0x673660, 4)
D.order, D.goods = bytes(0x698538, 20), {}                      -- the order of the trade window; the names
for g = 0, 19 do D.goods[g] = mem.read_cstr(mem.read_u32(0x6c0bb0 + 4 * g)) end
function D.unit(g) return IN_BARRELS[g + 1] ~= 0 and 200 or 2000 end
function D.picture(g) return IN_BARRELS[g + 1] ~= 0 and 'barrel' or 'last' end
function D.units(g, n) return IN_BARRELS[g + 1] ~= 0 and (n == 1 and 'barrel' or 'barrels') or (n == 1 and 'load' or 'loads') end
function D.usual(g) return floor(mem.read_f32(0x673a18 + 4 * g) * D.unit(g) + 0.01) end       -- what the original proposes as the limit of a new order
function D.town(t) return t < W.town_count and mem.read_cstr(mem.read_u32(0x6dda00 + 4 * t)) or '?' end
function D.me() return SESSION.local_merchant end
local function my_record() return mem.addr(W.merchants + D.me()) end
function D.last_limit(g, kind) return mem.read_u16(my_record() + (kind == 'buy' and 1352 or 1354) + 4 * g) end      -- the player's own last one, as the original's window proposes it

local price = {}
for _, k in ipairs { 'buy', 'sell' } do price[k] = sym.call('price_' .. k, 'int32_t __thiscall (void *this, int32_t good, int32_t town, int32_t amount)') end
local PRICES = ffi.cast('void *', 0x6de3d8)
function D.price(kind, g, t) return price[kind](PRICES, g, t, D.unit(g)) end

---------------------------------------------------------------- towns and offices
function D.office(t)
  local i = W.merchants[D.me()].office_head
  while i < W.office_count do
    if W.offices[i].town == t then return W.offices[i] end
    i = W.offices[i].next
  end
end
function D.may()                                                -- town -> 'office' or 'ship': where the player may see stock and prices
  local t, i = {}, W.merchants[D.me()].office_head
  while i < W.office_count do t[W.offices[i].town] = 'office'; i = W.offices[i].next end
  i = W.merchants[D.me()].ship_head
  while i < S.ship_count do
    local s = S.ships[i]
    if s.status ~= 17 and s.town < W.town_count and not t[s.town] then t[s.town] = 'ship' end
    i = s.next_of_merchant
  end
  return t
end
function D.makes(t)                                             -- good -> true: "Production (effective)" of the window "Information about .."
  local out, at = {}, mem.addr(W.towns + t)
  for g = 0, 19 do
    local kind = KIND[g + 1]
    if kind > 3 and kind < 21 and mem.read_u16(at + 0x848 + 16 * kind) > 900 then out[g] = true end
  end
  return out
end
function D.has_yard(t) return t < W.town_count and band(mem.read_u8(mem.addr(W.towns + t) + 0x76c), 0x40) ~= 0 end
function D.week(o, g) return (o.storage.production[g] - o.storage.consumption[g]) * 7 / D.unit(g) end      -- of an office's businesses, in barrels or loads

---------------------------------------------------------------- ships
function D.leader(i)                                            -- the route of a convoy is its leader's
  local c = S.ships[i].convoy
  return c < S.convoy_count and S.convoys[c].leader < S.ship_count and S.convoys[c].leader or i
end
function D.ship(i) return S.ships[i] end
local function members(i)
  local c, out = S.ships[i].convoy, {}
  if c >= S.convoy_count then return { i } end
  local k = S.convoys[c].ship_head
  while k < S.ship_count and #out < 200 do out[#out + 1] = k; k = S.ships[k].next end
  return out
end
D.members = members
function D.mine(i) return i and i < S.ship_count and S.ships[i].merchant == D.me() and S.ships[i].status ~= 17 end
function D.why_not(i)                                           -- why the original offers no route for that ship; nil: it does
  local s = S.ships[i]
  if s.status == 12 or s.status == 13 then return 'is for sale' elseif s.status == 14 then return 'is being built' elseif s.status == 19 then return 'is on an expedition' end
  if s.convoy >= S.convoy_count and s.captain >= S.captain_count then return 'has no captain' end
end
function D.ships()                                              -- single ships and leaders, by name
  local out, i = {}, W.merchants[D.me()].ship_head
  while i < S.ship_count do
    if D.mine(i) and D.leader(i) == i then out[#out + 1] = i end
    i = S.ships[i].next_of_merchant
  end
  table.sort(out, function(a, b) return D.name(a) < D.name(b) end)
  return out
end
function D.name(i) return ffi.string(S.ships[i].name_text) end
function D.where(i)
  local s = S.ships[i]
  if s.town < W.town_count then return D.town(s.town) end
  return s.dest_town < W.town_count and 'to ' .. D.town(s.dest_town) or 'at sea'
end
function D.chosen()                                             -- the ship selected in the game's own panel
  local list = mem.read_u32((mem.read_u32(0x6ce6d0) or 0) + 160)
  local i = list and list ~= 0 and mem.read_u16(list)
  return D.mine(i) and D.leader(i) or nil
end
function D.big(i)                                               -- too deep for the towns at a river: the original leaves them out of its list
  for _, k in ipairs(members(i)) do if S.ships[k].type >= 2 then return true end end
end
function D.reaches(big, t) return not big or band(W.towns[t].state_flags, 1) == 0 end
local hold = sym.call(0x518460, 'uint32_t __thiscall (void *ship, uint32_t unit)')
function D.room(i, g)                                           -- the hold without weapons and sailors, in barrels or loads: the most a fixed amount can be
  local n = 0
  for _, k in ipairs(members(i)) do if S.ships[k].merchant == D.me() then n = n + hold(S.ships + k, D.unit(g)) end end
  return n
end
local CLOSED, ICE = 0x4000200, 0x4000000
function D.hindrance(i)                                         -- what keeps it in port: the tests of ship_can_sail, for the head of a convoy also those of ship_is_ready; true: only until a repair is done
  local l = S.ships[i]
  if l.convoy < S.convoy_count then
    if l.captain >= S.captain_count then return D.name(i) .. ' leads the convoy and has no captain' end
    if l.crew < 20 then return D.name(i) .. ' leads the convoy and needs 20 sailors for it' end
    if l.weapon_strength < 67 then return D.name(i) .. ' leads the convoy and needs more weapons for it' end
  end
  for _, k in ipairs(members(i)) do
    local s = S.ships[k]
    local n = D.name(k)
    if s.status == 6 then return n .. ' is being repaired', true elseif s.status == 7 then return n .. ' is being improved' end
    if s.crew < MIN_CREW[band(s.type, 3) + 1] then return n .. ' has too few sailors' end
    if s.load > s.capacity then return n .. ' is overloaded' end
    if s.captain >= S.captain_count and s.max_health > 5 * s.health then return n .. ' is too damaged' end
    local f = s.town < W.town_count and W.towns[s.town].state_flags or 0
    if band(f, CLOSED) ~= 0 then return D.town(s.town) .. (band(f, ICE) ~= 0 and ' is iced up' or ' is blockaded') end
  end
end
function D.state(i)                                             -- 'on', 'repair' (goes on by itself), 'off', or nil without a route
  local s = S.ships[i]
  if s.route_stop >= ROUTES.count then return nil end
  return s.flags == 2 and 'repair' or band(s.flags, 1) ~= 0 and 'on' or 'off'
end

---------------------------------------------------------------- the stops
function D.stop(k) return ROUTES.stops[k] end
function D.ring(i)                                              -- the pool's numbers of its stops, the first one first (flag 4); which of them is the current one
  local first, out, at, current = S.ships[i].route_stop, {}, 1
  local k = first
  while k < ROUTES.count and #out < 250 do
    out[#out + 1] = k
    if band(ROUTES.stops[k].flags, 4) ~= 0 then at = #out end
    k = ROUTES.stops[k].next
    if k == first then break end
  end
  local turned = {}
  for n = 1, #out do turned[n] = out[(at + n - 2) % #out + 1]; if turned[n] == first then current = n end end
  return turned, current
end
function D.has(i, k) for _, x in ipairs((D.ring(i))) do if x == k then return true end end end
function D.kind(quantity, limit)                                -- of an order; nil: nothing
  if quantity == 0 then return nil end
  return limit < 0 and 'buy' or limit > 0 and 'sell' or quantity > 0 and 'load' or 'unload'
end
function D.calls(k) return band(ROUTES.stops[k].flags, 8) == 0 end
function D.position(k, g) for n = 0, 23 do if ROUTES.stops[k].goods[n] == g then return n end end return 0xffff end

local eta = sym.call('ship_route_eta', 'uint32_t __thiscall (void *ship, void *route)')
function D.sail(i, a, b)                                        -- days from town to town, as the ship sails now (its load, its condition); the slowest of a convoy
  local nav = ffi.cast('nav_t *', mem.read_u32(0x6cbdc8))
  if a == b or nav == nil or nav.town_routes == nil or a >= nav.route_towns or b >= nav.route_towns then return 0 end
  local r, most = ffi.cast('void *', nav.town_routes[a * nav.route_towns + b]), 0
  for _, k in ipairs(members(i)) do most = math.max(most, tonumber(eta(S.ships + k, r))) end
  return most / 256
end
D.IN_PORT = 0.75                                                -- days a ship lies at a stop: three times 64 ticks (docs/findings/route-window.md)
function D.round(i, towns)                                      -- days of a round over these towns
  local days = 0
  for n, t in ipairs(towns) do days = days + D.sail(i, t, towns[n % #towns + 1]) + D.IN_PORT end
  return days
end
function D.towns(i)                                             -- of the stops it calls at
  local t = {}
  for _, k in ipairs((D.ring(i))) do if D.calls(k) and D.stop(k).town < W.town_count then t[#t + 1] = D.stop(k).town end end
  return t
end
function D.town_count() return W.town_count end
return D
