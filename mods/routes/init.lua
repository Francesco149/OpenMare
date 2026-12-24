-- routes: the automatic trade route of a ship on one page: the goods as rows, the stops as columns.  Reading: data.lua; changing: commands.lua; ready-made routes: proposals.lua.
local D, C, P = require('data'), require('commands'), require('proposals')
local floor, max, min = math.floor, math.max, math.min
local config, input, game = mod.config, mod.input, mod.game
local W = mod.sym.ptr('g_game_world')
local client_h = mod.sym.ptr('g_client_h')

local BUY, SELL, OFFICE, GREY = 0xff0020cc, 0xffa03800, 0xff006000, 0xff706050
local COLOR = { buy = BUY, sell = SELL, load = OFFICE, unload = OFFICE }
local WORD = { buy = 'buy', sell = 'sell', load = 'load', unload = 'unload' }
local window
local ship                                                      -- number of the single ship or leader
local page = 'goods'                                            -- 'goods', 'stops', 'ships', 'proposals', 'hub' (which office), 'copy' (which ship)
local at_stop                                                   -- on the page 'stops': { change = stop } or { after = stop }: what a click on a town does; nil: a new stop at the end
local hub_for                                                   -- on the page 'hub': the proposal
local chosen                                                    -- { stop =, good = or nil, field = 'amount' or 'limit' }
local from = 1                                                  -- the first stop shown
local prices = true
local message
local before = {}                                               -- ship -> its route when the window came to it: for `Undo`
local typed

local function show(p) page = p; window:show() end
local function dots(n)
  local s, k = tostring(math.abs(n))
  repeat s, k = s:gsub('^(%d+)(%d%d%d)', '%1.%2') until k == 0
  return n < 0 and '-' .. s or s
end
local function days(n) n = max(1, floor(n + 0.5)) return n == 1 and '1 day' or n .. ' days' end
local function trip()                                           -- of the last round, as the mod `overview` has watched it
  local o = package.loaded['openmare.overview']
  local t = o and o.trip(ship)
  return t and t.days and t or nil
end
local function take(i)                                          -- the window turns to this ship
  if ship ~= i then chosen, from, message, at_stop = nil, 1, nil, nil end
  ship = i
  if i and not before[i] then before[i] = C.stops_of(i) end
end

---------------------------------------------------------------- one order
local function amount_of(q, g) q = math.abs(q) return q >= D.ALL and D.ALL or floor(q / D.unit(g)) end
local function step(n, up, limits)                              -- coarser where the number is bigger; Shift: one by one
  local s, m = 1, up and n or n - 1
  if not input.down('shift') then for _, l in ipairs(limits) do if m >= l[1] then s = l[2] end end end
  return up and floor(n / s + 1) * s or math.ceil(n / s - 1) * s
end
local AMOUNTS, LIMITS = { { 10, 5 }, { 50, 10 }, { 200, 50 } }, { { 100, 5 }, { 500, 10 }, { 1000, 50 } }
local function set(k, g, kind, n, limit)                        -- kind nil: nothing
  local q = n == D.ALL and D.ALL or (n or 0) * D.unit(g)
  if not kind then q, limit = 0, 0 elseif kind == 'buy' then limit = -limit elseif kind == 'load' then limit = 0 elseif kind == 'unload' then q, limit = -q, 0 end
  C.order(ship, k, g, q, limit)
end
local function get(k, g)                                        -- kind, amount, limit: with what is on its way
  local q, l = C.want(k, g)
  return D.kind(q, l), amount_of(q, g), math.abs(l)
end
local function limit_for(kind, g)                               -- the last one the player has used for this good, as in the original; at first a selling price with a margin
  local l = D.last_limit(g, kind)
  if l == 0 or kind == 'sell' and l == D.usual(g) then l = kind == 'sell' and math.ceil(D.usual(g) * (100 + config.get('margin')) / 100) or D.usual(g) end
  return l
end
local function likely(k, g)                                     -- what a player most likely wants of a good where the ship does nothing with it yet
  if D.makes(D.stop(k).town)[g] then return 'buy' end
  return 'sell'
end
local function become(k, g, kind)
  local was, n, l = get(k, g)
  if not was then n = D.ALL end
  if (kind == 'buy' or kind == 'sell') and kind ~= was then l = limit_for(kind, g) end
  set(k, g, kind, n, l)
end
local function cycle(k, g)                                      -- as the original's button goes through them, but with the likely one first; after the last: nothing
  local first, kind = likely(k, g), get(k, g)
  local all = { first, first == 'buy' and 'sell' or 'buy' }
  if D.office(D.stop(k).town) then all[3], all[4] = 'load', 'unload' end
  local at = 0
  for n, x in ipairs(all) do if x == kind then at = n end end
  become(k, g, all[at + 1])
end
local function turn(k, g, field, notches)                       -- the wheel, - and +
  local kind, n, l = get(k, g)
  if not kind then if field == 'amount' then become(k, g, likely(k, g)) end return end
  for _ = 1, min(math.abs(notches), 10) do
    if field == 'amount' then
      local room = D.room(ship, g)
      if notches > 0 then n = n == D.ALL and n or step(n, true, AMOUNTS); if n > room then n = D.ALL end
      else n = n == D.ALL and max(1, room) or max(1, step(n, false, AMOUNTS)) end
    else l = max(1, min(10000, step(l, notches > 0, LIMITS))) end
  end
  set(k, g, kind, n, l)
end
local function type_digit(d)                                    -- figures typed for the chosen order
  local k, g, now = chosen.stop, chosen.good, W.tick
  local kind, n, l = get(k, g)
  if not kind then return end
  local key = k .. ' ' .. g .. ' ' .. chosen.field
  if not typed or typed.key ~= key or os.time() - typed.at > 2 then typed = { key = key, n = 0 } end
  typed.n, typed.at = min(typed.n * 10 + d, 99999), os.time()
  if typed.n == 0 then return end
  if chosen.field == 'amount' then n = typed.n > D.room(ship, g) and D.ALL or typed.n else l = min(10000, typed.n) end
  set(k, g, kind, n, l)
end

---------------------------------------------------------------- the page of the goods
local function choose(k, g, field)
  local new = not (chosen and chosen.stop == k and chosen.good == g and chosen.field == field)
  chosen, typed = { stop = k, good = g, field = field }, nil
  return new
end
local function tip_of(k, g, info)                               -- what the player may know about it
  local t, name = D.stop(k).town, D.goods[g]
  local s = D.town(t) .. ', ' .. name .. ': '
  if info.may then s = s .. 'costs ' .. D.price('buy', g, t) .. ', the town pays ' .. D.price('sell', g, t) else s = s .. 'prices unknown, no office or ship of yours there' end
  s = s .. (info.makes[g] and '. The town makes it well' or '')
  return s
end
local function last_buyer(k, g)                                 -- the next stop that does anything with the good takes it aboard again
  local n = D.stop(k).next
  for _ = 1, D.MOST do
    if n == k then return false end
    local kind = D.calls(n) and D.kind(D.stop(n).quantity[g], D.stop(n).price_limit[g])
    if kind then return kind == 'buy' or kind == 'load' end
    n = D.stop(n).next
  end
  return false
end
local function cells(r, k, g, info)                             -- amount, limit and price of a good at a stop
  local kind, tip = D.kind(D.stop(k).quantity[g], D.stop(k).price_limit[g]), tip_of(k, g, info)
  local n, l = amount_of(D.stop(k).quantity[g], g), math.abs(D.stop(k).price_limit[g])
  if kind == 'sell' and l < D.usual(g) and last_buyer(k, g) then tip = 'Less than usual: the last town before the ship takes on more of it gets the rest, or the hold fills up' end
  local mark = chosen and chosen.stop == k and chosen.good == g and chosen.field
  local out = kind == 'sell' or kind == 'unload'
  r[#r + 1] = { text = kind and (out and '-' or '+') .. (n == D.ALL and 'all' or n) or '.', color = kind and COLOR[kind] or GREY, mark = mark == 'amount', tip = tip,
    click = function() if not choose(k, g, 'amount') or not kind then cycle(k, g) end end,
    wheel = function(w) choose(k, g, 'amount') turn(k, g, 'amount', w) end }
  local priced = kind == 'buy' or kind == 'sell'
  r[#r + 1] = { text = priced and l or kind and 'office' or '', color = kind and COLOR[kind], mark = mark == 'limit', tip = tip,
    click = kind and function() choose(k, g, priced and 'limit' or 'amount') end or nil,
    wheel = priced and function(w) choose(k, g, 'limit') turn(k, g, 'limit', w) end or nil }
  if prices then
    local which = (kind == 'buy' or kind == 'load' or not kind and info.makes[g]) and 'buy' or 'sell'
    local p = info.may and D.price(which, g, D.stop(k).town) or 0
    local good = priced and p ~= 0 and (kind == 'buy' and p <= l or kind == 'sell' and p >= l)
    r[#r + 1] = { text = (p ~= 0 and p or '') .. (info.makes[g] and '*' or ''), color = good and OFFICE or GREY, tip = tip }
  end
end
local LEFT, COLUMN, PRICE = 162, 34 + 5 + 38 + 16, 5 + 34       -- the widths: goods and usual price; a stop; its prices
local function places(win) return max(1, floor((win:room() - 16 - LEFT) / (COLUMN + (prices and PRICE or 0)))) end

local function describe(k, g)                                   -- the chosen order in words, to click
  local kind, n, l = get(k, g)
  local t = D.stop(k).town
  local line = { { text = D.goods[g] .. ' in ' .. D.town(t) .. ':', bold = true } }
  local function kindly(what, tip) line[#line + 1] = { text = WORD[what] or 'nothing', mark = kind == what, color = COLOR[what], tip = tip, gap = 3, click = function() become(k, g, what) end } end
  kindly('buy', 'Buys from the town') kindly('sell', 'Sells to the town')
  if D.office(t) then kindly('load', 'Takes from your office') kindly('unload', 'Brings into your office') end
  kindly(nil, 'Leaves it alone')
  if not kind then return line end
  local function number(field, text, tip)
    line[#line + 1] = { text = '-', width = 10, align = 'center', gap = 2, tip = tip, click = function() choose(k, g, field) turn(k, g, field, -1) end }
    line[#line + 1] = { text = text, mark = chosen.field == field, gap = 2, tip = 'Turn the wheel, or type a number', click = function() choose(k, g, field) end, wheel = function(w) choose(k, g, field) turn(k, g, field, w) end }
    line[#line + 1] = { text = '+', width = 10, align = 'center', gap = 2, tip = tip, click = function() choose(k, g, field) turn(k, g, field, 1) end }
  end
  line[#line].gap = 16
  number('amount', n == D.ALL and 'all ' .. D.units(g, 2) or n .. ' ' .. D.units(g, n), 'With Shift one by one')
  if n ~= D.ALL then line[#line + 1] = { text = 'all', click = function() set(k, g, kind, D.ALL, l) end, tip = 'No fixed amount' } end
  line[#line].gap = 16
  if kind == 'buy' or kind == 'sell' then
    line[#line + 1] = { text = kind == 'buy' and 'at most' or 'at least', gap = 4 }
    number('limit', tostring(l), 'With Shift one by one')
    line[#line].gap = 16
  end
  local place = D.position(k, g)
  if place > 0 and place < 24 then
    line[#line + 1] = { text = 'first', tip = 'Deal with this good before the others. Now it is number ' .. place + 1, click = function() C.order(ship, k, g, C.want(k, g), select(2, C.want(k, g)), 0) end }
  end
  return line
end
local function describe_stop(k, number, count)
  local s = D.stop(k)
  local yard = D.has_yard(s.town)
  local skip, repair = not D.calls(k), bit.band(s.flags, 1) ~= 0
  local line = { { text = number .. '. ' .. D.town(s.town) .. ':', bold = true },
    { text = 'trade', mark = not skip and not repair, tip = 'The ship calls here and trades', gap = 3, click = function() C.mark(ship, k, 'call') end },
    yard and { text = 'repair and trade', mark = not skip and repair, tip = 'Below 90 % the ship is repaired here first', gap = 3, click = function() C.mark(ship, k, 'yard') end } or '',
    { text = 'pass by', mark = skip, tip = 'The ship does not call here. The orders stay.', gap = 16, click = function() C.mark(ship, k, 'skip') end } }
  local function add(text, tip, f) line[#line + 1] = { text = text, tip = tip, gap = 3, click = f } end
  if number > 1 then add('earlier', 'Changes places with the stop before it', function() C.earlier(ship, k) end) end
  if number < count then add('later', 'Changes places with the next stop', function() C.later(ship, k) end) end
  add('other town', 'Another town instead of this one. The orders to buy and sell stay.', function() at_stop = { change = k } show('stops') end)
  if count < D.MOST then add('new after it', 'Another stop behind this one', function() at_stop = { after = k } show('stops') end) end
  add('remove', 'Takes this stop out of the route', function() chosen = nil C.remove(ship, k) end)
  return line
end
local function summary()
  local state, why = D.state(ship), D.hindrance(ship)
  local line = {}
  line[1] = state == 'on' and (why and { text = 'Waits: ' .. why .. '.', color = 'red', bold = true } or { text = 'The ship sails this route.', color = 'green', bold = true })
    or state == 'repair' and { text = 'Goes on after the repair.', bold = true } or { text = 'The route does not run' .. (why and ': ' .. why or '') .. '.', color = 'red', bold = true }
  local towns = D.towns(ship)
  if #towns > 1 then line[#line + 1] = { text = 'A round: about ' .. days(D.round(ship, towns)) .. '.', tip = 'Sailing as now loaded, and three quarters of a day in each port. Storms and repairs come on top.' } end
  local t = trip()
  if t then line[#line + 1] = { text = 'The last one: ' .. days(t.days) .. ', ' .. dots(t.profit) .. ' gold.', color = t.profit < 0 and 'red', tip = 'Sales less purchases, without wages and repairs' } end
  line[#line + 1] = { text = prices and 'hide prices' or 'show prices', tip = 'What a barrel or load costs or brings there today. Without it more stops fit.', click = function() prices = not prices from = 1 window:show() end }
  return line
end

local drawn                                                     -- how many stops the page was laid out for
local function goods_page(win)
  local ring, current = D.ring(ship)
  drawn = #ring
  if chosen then
    local there
    for _, k in ipairs(ring) do there = there or k == chosen.stop end
    if not there then chosen = nil end
  end
  local room = places(win)
  if from > #ring then from = 1 end
  local shown = {}
  for n = from, min(#ring, from + room - 1) do shown[#shown + 1] = n end
  local may, everything = D.may(), config.get('everything')
  local columns = { { title = 'Goods', sort = false, width = 78 }, { title = 'Usual', align = 'right', sort = false, width = 42, gap = 18, tip = 'The usual price of a barrel or load. Below it is cheap, above it dear.' } }
  local infos = {}
  for _, n in ipairs(shown) do
    local k = ring[n]
    local s = D.stop(k)
    infos[k] = { may = everything or may[s.town] ~= nil, makes = D.makes(s.town) }
    local skip, repair = not D.calls(k), bit.band(s.flags, 1) ~= 0
    columns[#columns + 1] = { title = n .. ' ' .. D.town(s.town), span = prices and 3 or 2, width = 34, gap = 5, align = 'right', sort = false, mark = chosen and chosen.stop == k and not chosen.good,
      color = skip and 'grey' or n == current and D.state(ship) == 'on' and 'red' or nil,
      tip = 'Click: move, remove, repair, pass by.' .. (skip and ' The ship passes by this stop.' or repair and ' The ship is repaired here if it needs it.' or '') .. (n == current and D.state(ship) == 'on' and ' The ship is here or on its way.' or ''),
      click = function() if chosen and chosen.stop == k and not chosen.good then chosen = nil else chosen = { stop = k } end end }
    columns[#columns + 1] = { width = 38, gap = prices and 5 or 16, align = 'right', sort = false }
    if prices then columns[#columns + 1] = { width = 34, gap = 16, align = 'right', sort = false } end
  end
  local rows = {}
  for _, g in ipairs(D.order) do
    local r = { { text = D.goods[g], tip = 'In ' .. D.units(g, 2) }, { text = D.usual(g), color = GREY } }
    for _, n in ipairs(shown) do cells(r, ring[n], g, infos[ring[n]]) end
    rows[#rows + 1] = r
  end
  local out = { title = 'Trade route of ' .. D.name(ship) .. (#D.members(ship) > 1 and ' (' .. #D.members(ship) .. ' ships)' or ''), { id = 'route', columns = columns, rows = rows, spread = 0 } }
  local wrong = C.problem() or message
  local info = C.busy() and { { text = 'One moment ..', bold = true } } or wrong and { { text = wrong, color = 'red', tip = wrong }, { text = 'ok', click = function() message = nil C.forget_problem() end } } or summary()
  local edit = chosen and not C.busy() and (chosen.good and describe(chosen.stop, chosen.good) or nil)
  if chosen and not chosen.good and not C.busy() then for n, k in ipairs(ring) do if k == chosen.stop then edit = describe_stop(k, n, #ring) end end end
  if client_h[0] >= 700 then
    out[#out + 1] = { line = info }
    out[#out + 1] = { line = edit or { { text = 'Click a cell: buy (blue, +), sell (brown, -), from and to the office (green). Turn the wheel over a number to change it. * made there.', color = GREY } } }
  else out[#out + 1] = { line = wrong and info or edit or info } end          -- one line is all there is room for beside 20 goods
  local buttons = {
    { text = 'Ship ..', click = function() show('ships') end },
    { text = 'Stops ..', click = function() at_stop = nil show('stops') end },
    { text = 'Proposals ..', enabled = not C.busy(), click = function() show('proposals') end },
    D.state(ship) == 'off' and { text = 'Start', enabled = not C.busy(), click = function() message = nil C.start(ship) end } or { text = 'Stop', enabled = not C.busy(), click = function() C.stop(ship) end },
  }
  if #shown < #ring then buttons[5] = { text = 'Further stops', click = function() from = from + room > #ring and 1 or from + room; window:show() end } end
  out[#out + 1] = { buttons = buttons }
  return out
end

---------------------------------------------------------------- the page of the towns
local function stops_page(win)
  local ring = D.ring(ship)
  local may, big, places_of = D.may(), D.big(ship), {}
  for n, k in ipairs(ring) do local t = D.stop(k).town; places_of[t] = (places_of[t] and places_of[t] .. ', ' or '') .. n end
  local near = at_stop and D.has(ship, at_stop.change or at_stop.after) and (at_stop.change or at_stop.after)
  if not near then at_stop = nil end
  local base = near and D.stop(near).town or ring[#ring] and D.stop(ring[#ring]).town or D.ship(ship).town
  local rows = {}
  for t = 0, D.town_count() - 1 do
    if D.reaches(big, t) then
      local makes = {}
      local m = D.makes(t)
      for _, g in ipairs(D.order) do if m[g] then makes[#makes + 1] = D.goods[g] end end
      makes = table.concat(makes, ', ')
      local d = base < D.town_count() and D.sail(ship, base, t) or 0
      rows[#rows + 1] = { D.town(t), { text = places_of[t], sort = places_of[t] and tonumber(places_of[t]:match('%d+')) or 99, bold = true, color = 'dark' }, { text = d > 0 and days(d) or nil, sort = d }, may[t], { text = makes, tip = makes },
        click = function()
          if C.busy() then return end
          if not at_stop then C.insert(ship, nil, t) return end
          if at_stop.change then C.change(ship, at_stop.change, t) else C.insert(ship, at_stop.after, t) end
          at_stop = nil
          show('goods')
        end, tip = 'Click: ' .. (at_stop and at_stop.change and 'this town instead' or 'the next stop') }
    end
  end
  table.sort(rows, function(a, b) return a[1] < b[1] end)
  local names = {}
  for _, k in ipairs(ring) do names[#names + 1] = D.town(D.stop(k).town) end
  local head = at_stop and (at_stop.change and 'Click the town that takes the place of ' .. D.town(base) .. '.' or 'Click the town that comes after ' .. D.town(base) .. '.')
    or #ring == 0 and 'Click the towns in the order in which the ship shall call at them.' or #ring >= D.MOST and 'More than ' .. D.MOST .. ' stops are not possible.' or nil
  local towns = D.towns(ship)
  local line = { { text = head or table.concat(names, ' - '), bold = head ~= nil } }
  if not head and win:room() < 900 and #names > 5 then line[1].text = #names .. ' stops: .. ' .. table.concat(names, ' - ', #names - 3) end
  if #towns > 1 and not at_stop then line[2] = { text = 'A round: about ' .. days(D.round(ship, towns)) .. '.' } end
  local buttons = { { text = #ring > 0 and 'To the goods' or 'Ship ..', click = function() at_stop = nil show(#ring > 0 and 'goods' or 'ships') end } }
  if #ring > 0 and not at_stop then
    buttons[2] = { text = 'Remove the last', click = function() C.remove(ship, ring[#ring]) end }
    buttons[3] = { text = 'Proposals ..', click = function() show('proposals') end }
  elseif #ring == 0 then buttons[2] = { text = 'Proposals ..', click = function() show('proposals') end } end
  return { title = 'Stops of ' .. D.name(ship), { id = 'towns', columns = { { title = 'Town' }, { title = 'Stop', tip = 'Its place in the route' }, { title = base < D.town_count() and 'From ' .. D.town(base) or 'Distance', align = 'right', tip = 'Sailing time to this town' },
    { title = 'You have', tip = 'Where you have an office or a ship you see the prices' }, { title = 'Makes well', shrink = true, tip = 'Cheap here most of the time' } }, rows = rows, sort = { col = 1 } }, { line = line }, { buttons = buttons } }
end

---------------------------------------------------------------- the page of the ships, also to copy from
local STATE = { on = { text = 'runs', sort = 1 }, repair = { text = 'repair', sort = 2 }, off = { text = 'stopped', color = 'red', sort = 3 } }
local function ships_page(win, copy)
  local rows, lonely = {}, false
  for _, i in ipairs(D.ships()) do
    local why, names = D.why_not(i), {}
    lonely = lonely or why == 'has no captain'
    for _, t in ipairs(D.towns(i)) do names[#names + 1] = D.town(t) end
    if not copy or i ~= ship and #names > 0 then
      local list = table.concat(names, ' - ')
      rows[#rows + 1] = { { text = D.name(i) .. (#D.members(i) > 1 and ' (' .. #D.members(i) .. ')' or '') }, D.where(i), D.state(i) and STATE[D.state(i)] or { text = why or '-', color = why and 'red', sort = 4 }, { text = list, tip = list }, selected = i == ship,
        tip = why and 'No route for this ship: it ' .. why or nil,
        click = (copy or not why) and function()
          if copy then
            local plan, no = P.copy(ship, i, C.stops_of)
            message = no
            if plan then C.build(ship, plan, true) end
          else take(i) end
          show(#D.ring(i) > 0 and 'goods' or 'stops')
        end or nil }
    end
  end
  return { title = copy and 'The same route as ..' or 'Whose route?', { id = 'ships', columns = { { title = 'Ship', tip = 'A convoy: its leader with the number of ships' }, { title = 'Place' }, { title = 'Route' }, { title = 'Stops', shrink = true } }, rows = rows,
    empty = copy and 'No other ship has a route.' or 'You have no ships.' }, { text = not copy and lonely and 'A single ship needs a captain for a route. Captains sit in the taverns, now here, now there.' or '' }, { buttons = { { text = 'Back', enabled = ship ~= nil and (copy or D.why_not(ship) == nil), click = function() show(copy and 'proposals' or #D.ring(ship) > 0 and 'goods' or 'stops') end } } } }
end

---------------------------------------------------------------- the page of the proposals
local function propose(plan, no)
  message = no
  if plan then C.build(ship, plan, true) end
  chosen, from = nil, 1
  show((plan or #D.ring(ship) > 0) and 'goods' or 'proposals')
end
local LIST = {
  { 'Trade between the towns', 'Buys what a town makes well, sells it in the others. The last one gets the rest for less.', function() propose(P.trade(ship, config.get('margin'))) end, function() return #D.towns(ship) > 1 end },
  { 'Collect in one office ..', 'Your other offices give what they make, or have and do not use themselves. It all goes into one.', function() hub_for = P.collect show('hub') end },
  { 'Supply from one office ..', 'The other offices get what their businesses use up, enough for a round.', function() hub_for = P.supply show('hub') end },
  { 'As another ship ..', 'Copies stops, orders and prices.', function() show('copy') end },
  { 'No orders', 'The stops stay, the ship does nothing there.', function() local plan = C.stops_of(ship) for _, s in ipairs(plan) do s.orders, s.goods = {}, nil end propose(plan) end, function() return #D.ring(ship) > 0 end },
  { 'Undo', 'The route as it was when you opened this window.', function() C.build(ship, before[ship] or {}) chosen = nil show(#(before[ship] or {}) > 0 and 'goods' or 'stops') end },
}
local function proposals_page()
  local rows = {}
  for _, p in ipairs(LIST) do
    local on = not C.busy() and (not p[4] or p[4]())
    rows[#rows + 1] = { { text = p[1], color = not on and 'grey' or nil }, { text = p[2], tip = p[2], color = not on and 'grey' or nil }, click = on and p[3] or nil }
  end
  return { title = 'Proposals for ' .. D.name(ship), { id = 'proposals', columns = { { title = 'Proposal', sort = false }, { title = 'What the ship then does', sort = false, shrink = true } }, rows = rows },
    { text = message or 'A proposal takes the place of the orders there are. The ship waits until you have looked at it and start it. For the two with offices: the route keeps its stops if they are offices of yours, else it gets all of them.', color = message and 'red' or nil },
    { buttons = { { text = 'Back', click = function() message = nil show(#D.ring(ship) > 0 and 'goods' or 'stops') end } } } }
end
local function hub_page()
  local rows, big = {}, D.big(ship)
  for t = 0, D.town_count() - 1 do
    if D.office(t) and D.reaches(big, t) then rows[#rows + 1] = { D.town(t), click = function() propose(hub_for(ship, t)) end } end
  end
  return { title = hub_for == P.collect and 'Collect in which office?' or 'Supply from which office?', { id = 'hub', columns = { { title = 'Office' } }, rows = rows, sort = { col = 1 }, empty = 'You have no office yet.' }, { buttons = { { text = 'Back', click = function() show('proposals') end } } } }
end

---------------------------------------------------------------- the window
local PAGES = { goods = goods_page, stops = stops_page, ships = ships_page, copy = function(win) return ships_page(win, true) end, proposals = proposals_page, hub = hub_page }
local function content(win)
  if not D.mine(ship) or D.leader(ship) ~= ship or D.why_not(ship) then                    -- sold, sunk, joined a convoy
    if D.mine(ship) and D.leader(ship) ~= ship then take(D.leader(ship)) else ship = nil end
    if not ship or D.why_not(ship) then page = 'ships' end
  end
  if page == 'goods' and #D.ring(ship) == 0 and not C.busy() then page = 'stops' end
  return PAGES[page](win)
end
window = mod.ui.window { title = 'Trade route', min_width = 736, max_width = 1640, content = content }

local function open(i)                                          -- for that ship, else the selected one, else the last one, else the first with a route
  take(nil)
  before = {}
  i = i and D.leader(i) or D.chosen()
  if not i or D.why_not(i) then
    local all = D.ships()
    local first, routed
    for _, x in ipairs(all) do if not D.why_not(x) then first = first or x; routed = routed or D.state(x) and x end end
    if i == nil then i = routed or first end
  end
  if i then take(i) end
  chosen, message, at_stop = nil, nil, nil
  page = (not ship or D.why_not(ship)) and 'ships' or #D.ring(ship) > 0 and 'goods' or 'stops'
  return window:open()
end
package.loaded['openmare.routes'] = { open = open, window = window }             -- for the page of the routes in `overview`

input.on_key(function(key, again)
  if input.typing() or not game.running() or game.battle() or input.down('ctrl') or input.down('alt') then return end
  if window:is_open() and page == 'goods' and chosen and chosen.good then
    for d = 0, 9 do if key == 48 + d or key == 96 + d then if not again then type_digit(d) end return true end end
  end
  if again or key ~= input.key(config.get('key')) then return end
  if window:is_open() then window:close() else open() end
  return true
end)

local last_tick, last_world
mod.on_frame(function()
  if W.towns == nil or not game.running() then return end
  local world = mod.mem.addr(W.merchants)
  if last_tick and (W.tick < last_tick or world ~= last_world) then C.forget() before = {} ship = nil if window:is_open() then window:close() end end      -- another game has been loaded
  last_tick, last_world = W.tick, world
  if C.frame() then
    if window:is_open() and page == 'goods' and D.mine(ship) and #D.ring(ship) ~= drawn then window:show() else window:refresh() end
  end
end)
