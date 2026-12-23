-- data.lua: what the windows show, read from the game's own records.  Where a figure has a window in the game, it is worked out as that window does it;
-- which and what a player may see: docs/findings/overview-data.md.
local ffi = require('ffi')
local mem, sym = mod.mem, mod.sym
local W, S, ROUTES, SESSION = sym.ptr('g_game_world'), sym.ptr('g_ships'), sym.ptr('g_routes'), sym.ptr('g_session')
local D = {}

local function bytes(at, n) return { mem.read_bytes(at, n):byte(1, n) } end
local function words(at, n) local t = {} for i = 0, n - 1 do t[i] = mem.read_cstr(mem.read_u32(at + 4 * i)) end return t end
local IN_BARRELS, ORDER, KIND, MIN_CREW = bytes(0x672c14, 24), bytes(0x698538, 20), bytes(0x672c88, 24), bytes(0x673660, 4)
D.goods, D.order = words(0x6c0bb0, 20), ORDER                   -- the names; the order of the trade window
D.types = words(0x6c0cb4, 4)
function D.unit(good) return IN_BARRELS[good + 1] ~= 0 and 200 or 2000 end
function D.picture(good) return IN_BARRELS[good + 1] ~= 0 and 'barrel' or 'last' end
function D.town(t) return mem.read_cstr(mem.read_u32(0x6dda00 + 4 * t)) end
function D.amount(units, good) local u = D.unit(good) return units < 0 and -math.floor(-units / u) or math.floor(units / u) end

local price = {}
for _, k in ipairs { 'buy', 'sell' } do price[k] = sym.call('price_' .. k, 'int32_t __thiscall (void *this, int32_t good, int32_t town, int32_t amount)') end
local PRICES = ffi.cast('void *', 0x6de3d8)
function D.price(kind, good, town) return price[kind](PRICES, good, town, D.unit(good)) end      -- of one barrel or load, as in the market hall

function D.record(t) return W.towns[t] end
function D.me() return SESSION.local_merchant end

---------------------------------------------------------------- offices
function D.offices()                                            -- by the town's name
  local out, i = {}, W.merchants[D.me()].office_head
  while i < W.office_count do
    local o = W.offices[i]
    out[#out + 1] = { office = o, town = o.town, name = D.town(o.town) }
    i = o.next
  end
  table.sort(out, function(a, b) return a.name < b.name end)
  return out
end
function D.used(o)                                              -- barrels, as at the head of the trade window
  local n = o.other_goods
  for g = 0, 23 do n = n + o.storage.stock[g] end
  return math.ceil(n / 200)
end
function D.workers(o)                                           -- now, at most (the office's page Total), and whether a business lacks some
  local i, lack = o.business_head, false
  while i < W.business_count do
    local b = W.businesses[i]
    lack = lack or b.workers < b.worker_cap
    i = b.next
  end
  return o.staff, o.staff_max, lack
end
function D.manager(o)                                           -- its stage, nil for none
  if o.manager >= S.captain_count then return nil end
  return math.floor(S.captains[o.manager].skills[1] / 43)
end
function D.average(o, good) return math.floor(o.avg_price[good] * D.unit(good) + 0.5) end
local single = ffi.new('float[4]', { 0.005, 0.0005, 0.035, 0.0035 })      -- the office page rounds in single precision, and so differently for the two
function D.made(o, good)
  local n = tonumber(ffi.new('float', o.storage.production[good] * 7)) * single[D.unit(good) == 200 and 0 or 1]
  return tonumber(ffi.new('float', n))
end
function D.needed(o, good) return tonumber(ffi.new('float', o.storage.consumption[good] * single[D.unit(good) == 200 and 2 or 3])) end
function D.missing(o)                                           -- goods that its businesses use and that are used up within a day
  local out = {}
  for _, g in ipairs(ORDER) do
    local use = o.storage.consumption[g]
    if use > 0 and o.storage.stock[g] < use and o.storage.production[g] < use then out[#out + 1] = D.goods[g] end
  end
  return out
end

---------------------------------------------------------------- towns
function D.may_enter()                                          -- the game's rule on the sea map: an office there, or a ship
  local t = {}
  for _, o in ipairs(D.offices()) do t[o.town] = 'office' end
  local i = W.merchants[D.me()].ship_head
  while i < S.ship_count do
    local s = S.ships[i]
    if s.status ~= 17 and s.town < W.town_count and not t[s.town] then t[s.town] = 'ship' end
    i = s.next_of_merchant
  end
  return t
end
function D.towns()
  local may, out = D.may_enter(), {}
  for t = 0, W.town_count - 1 do out[#out + 1] = { town = t, name = D.town(t), record = W.towns[t], may = may[t] } end
  table.sort(out, function(a, b) return a.name < b.name end)
  return out
end
function D.makes(t)                                             -- the list of the window "Information about .."
  local out, at = {}, tonumber(ffi.cast('uint32_t', W.towns + t))
  for _, g in ipairs(ORDER) do
    local kind = KIND[g + 1]
    if kind > 3 and kind < 21 and mem.read_u16(at + 0x848 + 16 * kind) > 900 then out[#out + 1] = D.goods[g] end
  end
  return out
end

---------------------------------------------------------------- ships
local names_first, names_surname = sym.call('names_first', 'const char *__thiscall (void *this, int32_t n)'), sym.call('names_surname', 'const char *__thiscall (void *this, int32_t n)')
local NAMES = ffi.cast('void *', sym.var('g_names'))
function D.captain(s)
  if s.captain >= S.captain_count then return nil end
  local c = S.captains[s.captain]
  return ffi.string(names_first(NAMES, c.first_name)) .. ' ' .. ffi.string(names_surname(NAMES, c.surname))
end
local AT_SEA, SUNK, AUCTION, OFFERED, EXPEDITION, BATTLE, FLEET = 0x699914, 0x699940, 0x699a14, 0x699a08, 0x6999a0, 0x6999fc, 0x6b0d88
local function word(at) return mem.read_cstr(mem.read_u32(at)) end
local function leader(s) return s.convoy < S.convoy_count and S.convoys[s.convoy].leader < S.ship_count and S.ships[S.convoys[s.convoy].leader] or s end
function D.status(s)                                            -- text and picture, as in the game's ship overview
  local st = s.status
  local function here() return s.town < W.town_count and D.town(s.town) or word(AT_SEA) end
  if st == 0 or st == 1 or st == 4 or st == 5 then return here(), 'anchor' end
  if st == 2 or st == 3 or st == 15 or st == 16 or st == 21 then
    if s.dest_town < W.town_count then return D.town(s.dest_town), 'sailing' end
    return word(AT_SEA), (s.route ~= nil or leader(s).route ~= nil) and 'sailing' or 'anchor'
  end
  if st == 6 or st == 7 then return here(), 'repair' end
  if st == 14 then return here(), 'building' end
  if st >= 8 and st <= 11 then return here() end
  local other = { [12] = AUCTION, [13] = OFFERED, [17] = SUNK, [19] = EXPEDITION, [20] = BATTLE, [22] = FLEET }
  return other[st] and word(other[st]) or '', ({ [17] = 'sunk', [19] = 'sailing', [20] = 'sailing' })[st]
end
function D.days_left(s)                                         -- of the voyage, as the sea map's "Travelling time"
  s = leader(s)
  if s.status ~= 15 and s.status ~= 16 or s.route == nil then return nil end
  local now = W.tick - W.tick % 256
  return s.eta_tick > now and math.floor((s.eta_tick - now) / 256) or 0
end
function D.condition(s) return math.floor(100 * s.health / s.max_health) end
local CLOSED, ICE, BLOCKADE = 0x4000200, 0x4000000, 0x200
local function closed(t)                                        -- why nobody gets in or out of that harbour
  local f = t < W.town_count and W.towns[t].state_flags or 0
  return bit.band(f, BLOCKADE) ~= 0 and D.town(t) .. ' is blockaded' or bit.band(f, ICE) ~= 0 and D.town(t) .. ' is iced up' or nil
end
function D.hindrance(s)                                         -- what keeps a ship in port: the tests of ship_can_sail, in its order
  if s.status == 6 then return 'under repair' end
  if s.status == 7 then return 'being improved' end
  if s.status > 5 then return nil end
  if s.crew < MIN_CREW[bit.band(s.type, 3) + 1] then return 'too few sailors' end
  if s.load > s.capacity then return 'overloaded' end
  if s.captain >= S.captain_count and s.max_health > 5 * s.health then return 'too damaged' end
  local why = closed(s.town)
  if why then return why end
  if s.dest_town ~= s.town then return closed(s.dest_town) end
end
function D.route(s)                                             -- 'on', 'repair' (goes on by itself), 'off' (has one that does not run) or nil
  s = leader(s)
  if s.route_stop >= ROUTES.count then return nil end
  return s.flags == 2 and 'repair' or bit.band(s.flags, 1) ~= 0 and 'on' or 'off'
end
function D.ships()                                              -- { ships = { .. }, convoy = its record or nil }, a convoy's leader first
  local out, seen, i = {}, {}, W.merchants[D.me()].ship_head
  while i < S.ship_count do
    local s = S.ships[i]
    local c = s.convoy < S.convoy_count and s.convoy
    if not c then out[#out + 1] = { ships = { { s, i } } }
    elseif seen[c] then
      local l = seen[c].ships
      if S.convoys[c].leader == i then table.insert(l, 1, { s, i }) else l[#l + 1] = { s, i } end
    else seen[c] = { ships = { { s, i } }, convoy = S.convoys[c] }; out[#out + 1] = seen[c] end
    i = s.next_of_merchant
  end
  return out
end
function D.stops(s)                                             -- the towns of its route, from the one it is at or sails to
  s = leader(s)
  local out, first, i = {}, s.route_stop, s.route_stop
  while i < ROUTES.count and #out < 100 do
    out[#out + 1] = { town = ROUTES.stops[i].town, index = i }
    i = ROUTES.stops[i].next
    if i == first then break end
  end
  return out
end
function D.miscounted(g)                                        -- the convoy still counts a kind of ship that has left it (a fault of the game)
  local mask = 0
  for _, x in ipairs(g.ships) do mask = bit.bor(mask, bit.lshift(1, x[1].type)) end
  return g.convoy and bit.band(g.convoy.flags, 2) ~= 0 and bit.band(g.convoy.type_mask, bit.bnot(mask)) ~= 0
end

ffi.cdef 'typedef struct { int32_t count; uint16_t *ships; uint8_t access; } overview_choice;'
function D.show(i)                                              -- as the arrow in the ship overview: the ship is chosen and in the middle of the picture
  local s = S.ships[i]
  if s.status == 17 or s.status == 19 then return false end
  if s.status < 12 or s.status > 14 then
    local c = ffi.new('overview_choice')
    c.count, c.ships = 1, sym.call(0x64f7b9, 'uint16_t *__cdecl (uint32_t size)')(2)       -- the ship menu takes the list over and frees it
    c.ships[0] = i
    local menu = mem.read_u32(0x6ce6d0)
    sym.call(mem.read_u32(mem.read_u32(menu) + 0x134), 'void __thiscall (void *this, void *choice)')(ffi.cast('void *', menu), c)
  end
  sym.call(0x476a30, 'char __stdcall (void *ship, int32_t sound)')(s, 1)
  return true
end

---------------------------------------------------------------- trips, by watching: the game keeps no figure for a round
-- For each ship with a running route (a convoy: its leader) the tick at which it came to one stop, and what was earned since.  ship.route_income would be the figure
-- of the game's route report, but goes back to 0 in the middle of the trade that reports it; so the money is counted before and after each stop's trade.
local trips, earned = {}, {}
local before
mod.hook.typed('route_trade_at_stop', 'void __thiscall (void *this, ship_t *ship, void *office)', {
  pre = function(c) before = c.args[2].merchant == D.me() and W.merchants[D.me()].gold or nil end,
  post = function(c)
    if not before then return end
    local s = c.args[2]
    local i = s.convoy < S.convoy_count and S.convoys[s.convoy].leader or tonumber(ffi.cast('ship_t *', s) - S.ships)
    earned[i] = (earned[i] or 0) + W.merchants[D.me()].gold - before
    before = nil
  end })
local last_tick
function D.watch()
  local now = W.tick
  if last_tick and (now < last_tick or now > last_tick + 256 * 8) then trips, earned = {}, {} end      -- another game has been loaded
  last_tick = now
  local i, live = W.merchants[D.me()].ship_head, {}
  while i < S.ship_count do
    local s = S.ships[i]
    if s.route_stop < ROUTES.count and bit.band(s.flags, 1) ~= 0 and (s.convoy >= S.convoy_count or S.convoys[s.convoy].leader == i) then
      local t = trips[i] or { stop = s.route_stop, gain = 0 }
      t.gain, earned[i] = t.gain + (earned[i] or 0), nil
      if s.route_stop ~= t.stop then
        t.stop = s.route_stop
        if not t.home then t.home, t.since, t.gain = t.stop, now, 0                         -- the first change: the round is counted from this stop
        elseif t.stop == t.home then t.days, t.profit, t.since, t.gain = (now - t.since) / 256, t.gain, now, 0 end
      end
      live[i] = t
    end
    i = s.next_of_merchant
  end
  trips = live
end
function D.trip(i) return trips[i] end
return D
