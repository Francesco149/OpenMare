-- proposals.lua: whole routes to begin with.  Each returns a route as commands.lua sets it up; nothing sails before the player starts it.
local D = require('data')
local floor, ceil = math.floor, math.ceil
local P = {}
local REST = 0.8                                                -- of the usual price: what the last buyer of a round may pay (see P.trade)

local function round(n) return n >= 50 and floor(n / 10) * 10 or n >= 10 and floor(n / 5) * 5 or math.max(1, floor(n)) end
local function units(g, n) return n * D.unit(g) end
local function stops(i)                                         -- of the route, without orders
  local out = {}
  for _, k in ipairs((D.ring(i))) do out[#out + 1] = { town = D.stop(k).town, marks = bit.band(D.stop(k).flags, 9), orders = {}, calls = D.calls(k) } end
  return out
end

-- Goods that only businesses want, and which (the manual, p. 40..42): carried to other towns they only fill the hold.  Everything else the people want everywhere.
local SALT, FISH, MEAT, IRON, LEATHER, PIG_IRON, HEMP, BRICKS = 4, 2, 1, 12, 13, 16, 17, 19
local ONLY_FOR = { [SALT] = { FISH, MEAT, LEATHER }, [PIG_IRON] = { IRON }, [HEMP] = {}, [BRICKS] = {} }
local function wants(makes, g)
  if makes[g] then return false end
  if not ONLY_FOR[g] then return true end
  for _, product in ipairs(ONLY_FOR[g]) do if makes[product] then return true end end
  return false
end
function P.trade(i, margin)                                     -- buys what a town makes well, sells it where it is wanted; nil, why not
  local plan, makes, first, sold = stops(i), {}, {}, {}
  for n, s in ipairs(plan) do if s.calls and not makes[s.town] then makes[s.town], first[n] = D.makes(s.town), true end end
  for g = 0, 19 do
    local with, wanted
    for _, m in pairs(makes) do with = with or m[g]; wanted = wanted or wants(m, g) end
    sold[g] = with and wanted
  end
  local any = false
  for n, s in ipairs(plan) do
    if first[n] then
      local count = 0
      for g in pairs(makes[s.town]) do if sold[g] then count = count + 1 end end
      for g = 0, 19 do
        if sold[g] and makes[s.town][g] then
          any = true
          s.orders[g] = { count == 1 and D.ALL or units(g, round(D.room(i, g) / count)), -D.usual(g) }      -- the hold shared out
        elseif sold[g] and wants(makes[s.town], g) then s.orders[g] = { D.ALL, ceil(D.usual(g) * (100 + margin) / 100) } end
      end
    end
  end
  if not any then return nil, 'Between these towns there is nothing to carry: none makes well what another one needs. Choose other towns.' end
  -- What nobody wants at that price stays aboard, round after round, until the hold is full of it (seen).  So the last town before the good is bought again takes the rest for less.
  for g = 0, 19 do
    local sellers, last = 0, {}
    for n, s in ipairs(plan) do
      if sold[g] and s.orders[g] and s.orders[g][2] > 0 then
        sellers = sellers + 1
        local k = n
        repeat k = k % #plan + 1 until plan[k].orders[g]
        if plan[k].orders[g][2] < 0 then last[#last + 1] = s end
      end
    end
    for _, s in ipairs(last) do s.orders[g][2] = ceil(D.usual(g) * (sellers > 1 and REST or 1)) end      -- one buyer only: at the usual price, which is still above what most of it has cost
  end
  return plan
end

local function between(i, hub)                                  -- the stops for goods between offices: those of the route if they fit, else all offices the ship can reach, the nearest next
  local plan, there, more = stops(i), false, false
  for _, s in ipairs(plan) do if s.calls then there = there or s.town == hub; more = more or s.town ~= hub and D.office(s.town) ~= nil end end
  if there and more then return plan end
  local left, big, at = {}, D.big(i), hub
  for t = 0, D.town_count() - 1 do if t ~= hub and D.office(t) and D.reaches(big, t) then left[#left + 1] = t end end
  if #left == 0 then return nil, 'This needs a second office that the ship can reach.' end
  plan = { { town = hub, marks = 0, orders = {}, calls = true } }
  while #left > 0 and #plan < D.MOST do
    local best = 1
    for n = 2, #left do if D.sail(i, at, left[n]) < D.sail(i, at, left[best]) then best = n end end
    at = table.remove(left, best)
    plan[#plan + 1] = { town = at, marks = 0, orders = {}, calls = true }
  end
  return plan, true
end
local function useful(plan, new)                                -- of all offices, those with something to do
  if new then for n = #plan, 2, -1 do if not next(plan[n].orders) then table.remove(plan, n) end end end
  return plan
end
local function each(plan, hub, f)                               -- f(stop, office) once for each office but the hub; returns the hub's stop
  local seen, home = {}, nil
  for _, s in ipairs(plan) do
    if s.calls and not seen[s.town] then
      seen[s.town] = true
      if s.town == hub then home = s elseif D.office(s.town) then f(s, D.office(s.town)) end
    end
  end
  return home
end
function P.collect(i, hub)                                      -- what the other offices make, or have and do not use, comes here
  local plan, new = between(i, hub)
  if not plan then return nil, new end
  local all = {}
  local home = each(plan, hub, function(s, o)
    for g = 0, 19 do
      local more = D.week(o, g)
      if more > 0 or more == 0 and o.storage.stock[g] >= D.unit(g) and o.storage.consumption[g] == 0 then s.orders[g] = { D.ALL, 0 }; all[g] = true end
    end
  end)
  if not next(all) then return nil, 'The other offices have nothing to give: they make nothing, and what they have they use themselves.' end
  for g in pairs(all) do home.orders[g] = { -D.ALL, 0 } end
  return useful(plan, new)
end
function P.supply(i, hub)                                       -- what the businesses of the other offices use up comes from here: for the days of a round, and a quarter more
  local plan, new = between(i, hub)
  if not plan then return nil, new end
  local towns, sum = {}, {}
  for _, s in ipairs(plan) do if s.calls then towns[#towns + 1] = s.town end end
  local weeks = math.max(1, D.round(i, towns) / 7) * 1.25
  local home = each(plan, hub, function(s, o)
    for g = 0, 19 do
      local lack = -D.week(o, g)
      if lack > 0 then
        local n = ceil(lack * weeks)
        s.orders[g] = { -units(g, n), 0 }; sum[g] = (sum[g] or 0) + n
      end
    end
  end)
  if not next(sum) then return nil, 'The businesses of the other offices lack nothing.' end
  for g, n in pairs(sum) do home.orders[g] = { units(g, n), 0 } end
  return useful(plan, new)
end
function P.copy(i, from, stops_of)                              -- the route of another ship; towns this one cannot reach are left out
  local plan, big = {}, D.big(i)
  for _, s in ipairs(stops_of(from)) do if s.town < D.town_count() and D.reaches(big, s.town) then plan[#plan + 1] = s end end
  if #plan == 0 then return nil, 'The ship can reach none of these towns.' end
  return plan
end
return P
