-- commands.lua: every change of a route, as the game's own operations 0x68..0x6d through its own queue (docs/findings/route-window.md): so all computers of a network
-- game make it at the same moment, and a save has nothing the original could not have written.  An operation acts later than the click: at the next turn, in a network
-- game after some time.  So nothing is assumed: what is shown is read back, and a whole route is set up in steps that wait until the one before has arrived.
local D = require('data')
local ffi = require('ffi')
local mem, sym = mod.mem, mod.sym
local C = {}
local ACTIVATE, ORDER, EDIT, REMOVE, CREATE, FLAGS = 0x68, 0x69, 0x6a, 0x6b, 0x6c, 0x6d
local band, bor = bit.band, bit.bor
local ms = sym.ptr('g_total_ms')

local submit = sym.call('op_submit')
local SESSION, IN_BLOCK = sym.var('g_session'), 86              -- how many operations wait for this turn: a block has 52 places, and other windows need some
local queue, dead, wanted = {}, {}, {}                          -- dead: stops that a command on its way removes; wanted: orders on their way
local function send(alive, code, a, b, c, d) queue[#queue + 1] = { alive or false, code, a, b or 0, c or 0, d or 0 } end
local function pump()
  while queue[1] and mem.read_u16(SESSION + IN_BLOCK) < 40 do
    local q = table.remove(queue, 1)
    if not q[1] or q[1]() then
      local op = ffi.new('int32_t[5]', { q[2], q[3], q[4], q[5], q[6] })
      submit(ffi.cast('void *', SESSION), ffi.cast('const op_t *', op))
    end
  end
end
local function now() return ms[0] end
local function words(lo, hi) return bor(lo, bit.lshift(hi, 16)) end
local function living(i, k) return function() return D.mine(i) and D.has(i, k) and not dead[k] end end       -- the pool belongs to all players: never touch a stop that is not this ship's

---------------------------------------------------------------- single changes
function C.want(k, g)                                           -- quantity, limit: as they will be when the commands on their way have acted
  local w = wanted[k * 32 + g]
  if w then return w[1], w[2] end
  return D.stop(k).quantity[g], D.stop(k).price_limit[g]
end
local function order(i, k, g, quantity, limit, position)
  local key = k * 32 + g
  wanted[key] = { quantity, limit, now(), k, g }
  for _, q in ipairs(queue) do if q.key == key and not position then q[5], q[6] = quantity, limit return end end      -- a quick turn of the wheel: only the last figure
  send(living(i, k), ORDER, words(k, D.ship(i).merchant), words(g, position or D.position(k, g)), quantity, limit)
  queue[#queue].key = key
end
function C.order(i, k, g, quantity, limit, position)
  if not C.busy() then order(i, k, g, quantity, limit, position) end
end
function C.insert(i, after, town)                               -- a new stop after that one; without one: a new route
  if C.busy() then return end
  local ring = D.ring(i)
  if #ring >= D.MOST then return end
  if #ring == 0 then send(nil, CREATE, i, town, 1) else send(living(i, after or ring[#ring]), EDIT, after or ring[#ring], 1, town, i) end
end
function C.change(i, k, town) if not C.busy() then send(living(i, k), EDIT, k, 0, town, i) end end      -- a new town; the original drops the stop's yard and skip marks, and its office orders where there is no office
local function remove(i, k)
  send(living(i, k), EDIT, k, 0, 0xff, i)
  queue[#queue][1] = (function(alive) return function() local a = alive() if a then dead[k] = { now(), i } end return a end end)(queue[#queue][1])
end
function C.remove(i, k) if not C.busy() then remove(i, k) end end
function C.later(i, k)                                          -- changes places with the next one
  if C.busy() then return end
  local ring = D.ring(i)
  for n = 1, #ring - 1 do
    if ring[n] == k then
      if #ring == 2 then send(nil, REMOVE, i, ring[2], ring[1], 1)      -- two: the second becomes the first
      else send(nil, REMOVE, i, k, ring[n + 1], 0) end
    end
  end
end
function C.earlier(i, k)
  local ring = D.ring(i)
  for n = 2, #ring do if ring[n] == k then C.later(i, ring[n - 1]) end end
end
local function marks(i, k, what)                                -- 'call', 'yard', 'skip': the bits its panel sets when one clicks through its three states
  local f, yard = D.stop(k).flags, D.has_yard(D.stop(k).town)
  if what == 'call' then return band(f, 0xf6) elseif what == 'yard' then return yard and bor(band(f, 0xf7), 1) or f end
  return bor(band(f, 0xf6), yard and 9 or 8)
end
function C.mark(i, k, what) if not C.busy() then send(living(i, k), FLAGS, k, marks(i, k, what)) end end

---------------------------------------------------------------- a whole route: { { town =, marks =, first =, orders = { [good] = { quantity, limit } }, goods = the order of the goods or nil }, .. }
local job, job_ship, problem
function C.busy() return job ~= nil end
function C.problem() return problem end                         -- what did not work, for the player
function C.forget_problem() problem = nil end
local function wait(done)
  local from = now()
  repeat coroutine.yield() until not queue[1] and done() or now() - from > 10000 or now() < from
  if not done() then error('late', 0) end
end
function C.stops_of(i)                                          -- the route as it is, in that form
  local out = {}
  for _, k in ipairs((D.ring(i))) do
    local s = D.stop(k)
    local p = { town = s.town, marks = band(s.flags, 9), orders = {}, goods = {} }
    for g = 0, 23 do p.orders[g] = { s.quantity[g], s.price_limit[g] }; p.goods[g] = s.goods[g] end
    out[#out + 1] = p
  end
  return out
end
local NOTHING = { 0, 0 }
local function build(i, plan)
  local ring = D.ring(i)
  local same = #ring == #plan
  for n = 1, #plan do same = same and D.stop(ring[n]).town == plan[n].town end
  if not same then
    if D.state(i) == 'on' then send(nil, ACTIVATE, i, 0); wait(function() return D.state(i) ~= 'on' end) end
    if #plan == 0 then
      for _, k in ipairs(ring) do remove(i, k) end
      return wait(function() return #D.ring(i) == 0 end)
    end
    if #ring ~= #plan then                                      -- as the original does when it loads a route from a file in a network game: a new ring, all of it the first town
      for _, k in ipairs(ring) do dead[k] = { now(), i } end
      send(nil, CREATE, i, plan[1].town, #plan)
      wait(function() return #D.ring(i) == #plan end)
      ring, dead = D.ring(i), {}
    end
    for n, p in ipairs(plan) do if D.stop(ring[n]).town ~= p.town then send(living(i, ring[n]), EDIT, ring[n], 0, p.town, i) end end
    wait(function() for n, p in ipairs(plan) do if D.stop(ring[n]).town ~= p.town then return false end end return true end)
  end
  for n, p in ipairs(plan) do
    local f = D.stop(ring[n]).flags
    if band(f, 9) ~= (p.marks or 0) then send(living(i, ring[n]), FLAGS, ring[n], bor(band(f, 0xf6), p.marks or 0)) end
  end
  for n, p in ipairs(plan) do
    local k, at = ring[n], {}
    for x = 0, 23 do at[x] = D.stop(k).goods[x] end
    for x = 0, p.goods and 23 or 19 do
      local g = p.goods and p.goods[x] or x                     -- one good after the other to its place; else each stays at its own
      local o, moved = p.orders[g] or NOTHING, false
      if p.goods and at[x] ~= g then
        moved = true
        for y = 23, x + 1, -1 do if at[y] == g then for z = y, x + 1, -1 do at[z] = at[z - 1] end at[x] = g break end end
      end
      local nothing = not p.goods and o[1] == 0 and D.stop(k).quantity[g] == 0      -- the limit of a good without a quantity says nothing: a new stop has the usual price there
      if moved or not nothing and (D.stop(k).quantity[g] ~= o[1] or D.stop(k).price_limit[g] ~= o[2]) then order(i, k, g, o[1], o[2], p.goods and x or nil) end
    end
  end
  wait(function() return not next(wanted) end)
end
function C.build(i, plan, stop_first)
  if job then return end
  problem, job_ship = nil, i
  job = coroutine.create(function()
    if stop_first and D.state(i) == 'on' then send(nil, ACTIVATE, i, 0); wait(function() return D.state(i) ~= 'on' end) end
    build(i, plan)
  end)
end
function C.start(i)                                             -- the ship sails; if it does not, why
  if job then return end
  problem, job_ship = nil, i
  local why, repair = D.hindrance(i)
  if why and not repair then problem = 'The route cannot start: ' .. why .. '.' return end
  job = coroutine.create(function()
    send(nil, ACTIVATE, i, 1)
    local ok, why = pcall(wait, function() return D.state(i) ~= 'off' end)
    if not ok then problem = 'It does not start: at no stop there is anything to do. Nothing aboard to sell or unload, nothing to buy or load.' end
  end)
end
function C.stop(i) if not job then send(nil, ACTIVATE, i, 0) end end

---------------------------------------------------------------- once a frame
function C.forget() queue, dead, wanted, job, problem = {}, {}, {}, nil, nil end      -- another game has been loaded
function C.frame()                                              -- true: something has arrived
  local news = false
  for key, w in pairs(wanted) do
    local s = D.stop(w[4])
    if s.quantity[w[5]] == w[1] and s.price_limit[w[5]] == w[2] or now() - w[3] > 10000 or now() < w[3] then wanted[key] = nil; news = true end
  end
  for k, d in pairs(dead) do if now() - d[1] > 10000 or now() < d[1] or not D.mine(d[2]) or not D.has(d[2], k) then dead[k] = nil end end
  if job then
    local ok, why = D.mine(job_ship), 'the ship is gone'
    if ok then ok, why = coroutine.resume(job) end
    if not ok then problem = why == 'late' and 'The game has not taken all of it over. Look at the route before it runs.' or tostring(why); queue = {} end
    if not ok or coroutine.status(job) == 'dead' then job = nil; news = true end
  end
  pump()
  return news
end
return C
