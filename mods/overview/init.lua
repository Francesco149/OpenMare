-- overview: offices, goods, ships, routes and towns in one window.  The figures: data.lua.
local D = require('data')
local floor = math.floor
local config = mod.config
local text = require('ffi').string

local function dots(n)                                          -- 12.345 as the game writes money
  local s, k = tostring(math.abs(n))
  repeat s, k = s:gsub('^(%d+)(%d%d%d)', '%1.%2') until k == 0
  return n < 0 and '-' .. s or s
end
local function per_week(n)                                      -- one digit behind the point, as the office page
  return n >= 0.05 and { text = string.format('%.1f', n), sort = n } or nil
end

---------------------------------------------------------------- one town: the goods in the office, in the market, and the prices
local place                                                     -- the town that is open in the tab, or nil
local function town_page(win, t)
  local office, may
  for _, o in ipairs(D.offices()) do if o.town == t then office = o.office end end
  may = config.get('everything') or D.may_enter()[t] ~= nil
  local rows, columns = {}, { { title = 'Goods' } }
  if office then
    columns[#columns + 1] = { title = 'Office', align = 'right', tip = 'Stock in your office' }
    columns[#columns + 1] = { title = 'Production', align = 'right', tip = 'Your businesses here, in a week' }
    columns[#columns + 1] = { title = 'Consumption', align = 'right', tip = 'Your businesses here, in a week' }
    columns[#columns + 1] = { title = '@-price', align = 'right', tip = 'What you have paid on average' }
  end
  if may then
    columns[#columns + 1] = { title = 'Town', align = 'right', tip = 'Stock in the market hall' }
    columns[#columns + 1] = { title = 'Buy', align = 'right', tip = 'What one barrel or load costs here' }
    columns[#columns + 1] = { title = 'Sell', align = 'right', tip = 'What the town pays for one barrel or load' }
  end
  local record = D.record(t)
  for _, g in ipairs(D.order) do
    local r, pic = { D.goods[g] }, D.picture(g)
    if office then
      local st = office.storage
      local have, use, make = D.amount(st.stock[g], g), D.needed(office, g), D.made(office, g)
      local short = use > make and st.stock[g] < 7 * st.consumption[g] - 7 * st.production[g]
      local avg = D.average(office, g)
      r[2] = (have ~= 0 or short) and { text = have, sort = st.stock[g] / D.unit(g), icon = pic, icon_right = true, color = short and 'red', tip = short and 'Used up within a week' } or nil
      r[3], r[4] = per_week(make), per_week(use)
      r[5] = have ~= 0 and avg ~= 0 and { text = avg, icon = 'coin', icon_right = true } or nil
    end
    if may then
      local n = office and 5 or 1
      local stock, buy, sell = D.amount(record.storage.stock[g], g), D.price('buy', g, t), D.price('sell', g, t)
      r[n + 1] = stock ~= 0 and { text = stock, icon = pic, icon_right = true } or nil
      r[n + 2] = buy ~= 0 and { text = buy, icon = 'coin', icon_right = true } or nil
      r[n + 3] = sell ~= 0 and { text = sell, icon = 'coin', icon_right = true } or nil
    end
    rows[#rows + 1] = r
  end
  return {
    title = D.town(t),
    { id = 'town', columns = columns, rows = rows },
    { buttons = { { text = 'Back', click = function() place = nil; win:show() end } } },
  }
end

---------------------------------------------------------------- offices
local function offices(win)
  if place then return town_page(win, place) end
  local rows, sum = {}, { used = 0, cap = 0, now = 0, all = 0 }
  for _, x in ipairs(D.offices()) do
    local o, now, all, lack = x.office, D.workers(x.office)
    local used, cap, stage, missing = D.used(o), o.capacity * 10, D.manager(o), D.missing(o)
    sum.used, sum.cap, sum.now, sum.all = sum.used + used, sum.cap + cap, sum.now + now, sum.all + all
    rows[#rows + 1] = {
      x.name,
      { text = used .. '/' .. cap, sort = used, icon = 'barrel', icon_right = true, color = used > cap and 'red', tip = used > cap and 'More than the office holds: rented storage' },
      { text = cap - used, color = used > cap and 'red' },
      { text = now .. '/' .. all, sort = now, color = lack and 'red', tip = lack and 'A business lacks workers' },
      stage and { text = 'Stage ' .. stage, sort = stage } or { text = '-', sort = -1 },
      { text = table.concat(missing, ', '), color = 'red', tip = #missing > 0 and 'The businesses here have none of it left' },
      click = function() place = x.town; win:show() end, tip = 'All goods of this office',
    }
  end
  return {
    id = 'offices', empty = 'You have no office yet.', columns = {
      { title = 'Office' }, { title = 'Storage', align = 'right', tip = 'Used and all, in barrels' }, { title = 'Free', align = 'right' },
      { title = 'Workers', align = 'right', tip = 'In your businesses and the office, and the most there can be' }, { title = 'Manager' }, { title = 'Missing', min = 110, shrink = true, tip = 'Goods the businesses have run out of' } },
    rows = rows, foot = #rows > 1 and { 'Total', { text = sum.used .. '/' .. sum.cap, icon = 'barrel', icon_right = true }, sum.cap - sum.used, sum.now .. '/' .. sum.all } or nil,
  }
end

---------------------------------------------------------------- goods x towns
local KINDS = {
  { text = 'Office stock', office = true, tip = 'Stock in your offices' },
  { text = 'Average price', office = true, tip = 'What you have paid on average' },
  { text = 'Town stock', tip = 'Stock in the market halls' },
  { text = 'Buy', tip = 'What one barrel or load costs there' },
  { text = 'Sell', tip = 'What the town pays for one barrel or load' },
}
local kind, page = 1, 1
local function goods(win)
  local k = KINDS[kind]
  local towns = {}
  if k.office then towns = D.offices() else
    for _, t in ipairs(D.towns()) do if t.may or config.get('everything') then towns[#towns + 1] = t end end
  end
  local places = floor((win:room() - 190) / 76)                 -- as many towns as there is room for; the rest on further pages
  local pages = math.max(1, math.ceil(#towns / places))
  if page > pages then page = 1 end
  local columns, rows = { { title = 'Goods' } }, {}
  for i = (page - 1) * places + 1, math.min(#towns, page * places) do
    columns[#columns + 1] = { title = towns[i].name, align = 'right', width = 66, gap = 10, tip = towns[i].name .. ': ' .. k.tip, t = towns[i] }
  end
  if k.office and kind == 1 then columns[#columns + 1] = { title = 'Total', align = 'right', width = 56 } end
  for _, g in ipairs(D.order) do
    local r, pic, total, best, at = { D.goods[g] }, D.picture(g), 0
    for i = 2, #columns do
      local t = columns[i].t
      if t then
        local n
        if kind == 1 then n = D.amount(t.office.storage.stock[g], g)
        elseif kind == 2 then n = D.amount(t.office.storage.stock[g], g) ~= 0 and D.average(t.office, g) or 0
        elseif kind == 3 then n = D.amount(t.record.storage.stock[g], g)
        else n = D.price(kind == 4 and 'buy' or 'sell', g, t.town) end
        if n ~= 0 then r[i] = { text = n, icon = (kind == 1 or kind == 3) and pic or 'coin', icon_right = true } end
      end
    end
    if kind == 1 then                                           -- of all offices, also those on other pages
      for _, t in ipairs(towns) do total = total + D.amount(t.office.storage.stock[g], g) end
      if total ~= 0 then r[#columns] = { text = total, icon = pic, icon_right = true } end
    elseif kind >= 4 then                                       -- the best price of all towns shown
      for _, t in ipairs(towns) do
        local n = D.price(kind == 4 and 'buy' or 'sell', g, t.town)
        if n ~= 0 and (not best or (kind == 4 and n < best) or (kind == 5 and n > best)) then best = n end
      end
      for i = 2, #columns do if r[i] and r[i].text == best and #towns > 1 then r[i].color, r[i].tip = 'green', 'The best of the towns shown here' end end
    end
    rows[#rows + 1] = r
  end
  local buttons = { { label = 'Show:', text = k.text, click = function() kind = kind % #KINDS + 1; page = 1; win:show() end } }
  if pages > 1 then buttons[2] = { text = 'Further towns', click = function() page = page % pages + 1; win:show() end } end
  return { { id = 'goods' .. kind, columns = columns, rows = rows, empty = 'You have no office yet.', spread = 10 }, { buttons = buttons } }
end

---------------------------------------------------------------- ships
local function voyage(d) return d and (d == 0 and 'today' or d == 1 and '1 day' or d .. ' days') or nil end
local ROUTE = { on = { icon = 'route', sort = 1, tip = 'Sails its trade route' }, off = { text = 'off', color = 'red', sort = 3, tip = 'It has a trade route, but does not sail it' },
  repair = { text = 'repair', sort = 2, tip = 'Goes on after the repair' } }
local function ships(win)
  local rows = {}
  local function row(s, i, name, under)
    local where, icon = D.status(s)
    local days, why = D.days_left(s), D.hindrance(s)
    local health = D.condition(s)
    rows[#rows + 1] = { under = under, name, D.types[s.type], { text = where, icon = icon }, { text = voyage(days), sort = days or -1 },
      { text = health, color = health < 40 and 'red' }, { text = floor(s.load / 200) .. '/' .. floor(s.capacity / 200), sort = s.load }, s.crew,
      { text = D.captain(s) or '-', tip = D.captain(s) }, not under and D.route(s) and ROUTE[D.route(s)] or nil, { text = why, color = 'red' },
      click = function() if D.show(i) then win:close() end end }
  end
  for _, g in ipairs(D.ships()) do
    if not g.convoy then row(g.ships[1][1], g.ships[1][2], text(g.ships[1][1].name_text))
    else
      local s, load, cap, crew = g.ships[1][1], 0, 0, 0
      for _, x in ipairs(g.ships) do load, cap, crew = load + x[1].load, cap + x[1].capacity, crew + x[1].crew end
      for k, x in ipairs(g.ships) do row(x[1], x[2], (k == 1 and '' or '   ') .. text(x[1].name_text), k > 1) end
      local first = rows[#rows - #g.ships + 1]                  -- the leader stands for the convoy
      first.tip = string.format('Convoy of %d ships: load %d/%d, %d sailors', #g.ships, floor(load / 200), floor(cap / 200), crew)
      first[1] = { text = first[1] .. ' (' .. #g.ships .. ')', sort = first[1], tip = first.tip }
    end
  end
  return { id = 'ships', sort = { col = 1 }, empty = 'You have no ships.', rows = rows, spread = 10, columns = {
    { title = 'Ship', shrink = true, tip = 'A convoy: its leader with the number of ships, the others below' }, { title = 'Type' }, { title = 'Status' }, { title = 'Arrival', tip = 'Travelling time that is left' },
    { icon = 'health', align = 'right', tip = 'Condition in percent' }, { title = 'Load', align = 'right', tip = 'Barrels on board and room for them' },
    { icon = 'crew', align = 'right', tip = 'Sailors' }, { icon = 'captain', shrink = true, tip = 'Captain' }, { title = 'Route', align = 'center' }, { title = 'Waits', shrink = true, tip = 'Why it cannot sail' } } }
end

---------------------------------------------------------------- routes
local function routes(win)
  local editor = package.loaded['openmare.routes']               -- the mod `routes`, if it is there: its window changes them
  local rows = {}
  for _, g in ipairs(D.ships()) do
    local s, i = g.ships[1][1], g.ships[1][2]
    local state = D.route(s)
    if state then
      local names, all = {}, D.stops(s)
      for _, x in ipairs(all) do local n = D.town(x.town); if names[#names] ~= n then names[#names + 1] = n end end
      if #names > 1 and names[1] == names[#names] then names[#names] = nil end
      local t, why = D.trip(i), D.hindrance(s)
      if state == 'on' and D.miscounted(g) then why = 'counts a ship that has left' end
      local list = table.concat(names, ' - ')
      rows[#rows + 1] = {
        { text = text(s.name_text) .. (g.convoy and ' (' .. #g.ships .. ')' or '') },
        state == 'off' and { text = 'stopped', color = 'red', sort = 0, tip = 'This route does not run any more. Start it again in the ship menu.' }
          or why and { text = 'waits', color = 'red', sort = 1, tip = why } or state == 'repair' and { text = 'repair', sort = 2 } or { text = 'runs', sort = 3 },
        { text = list, tip = list, sort = list },
        t and t.days and { text = floor(t.days + 0.5) .. ' days', sort = t.days } or { text = '-', sort = 0 },
        t and t.days and { text = dots(t.profit), sort = t.profit, icon = 'coin', icon_right = true, color = t.profit < 0 and 'red' } or { text = '-', sort = 0 },
        { text = why, color = 'red' },
        editor and { text = 'change', color = 'blue', click = function() editor.open(i) end, tip = 'Opens the trade route window for this ship' } or nil,
        click = function() if D.show(i) then win:close() end end,
      }
    end
  end
  local list = { id = 'routes', sort = { col = 2 }, empty = 'No ship has a trade route.', rows = rows, columns = {
    { title = 'Ship' }, { title = 'State' }, { title = 'Stops', shrink = true, tip = 'The next one first' }, { title = 'Round', align = 'right', tip = 'The last full round since the game was loaded' },
    { title = 'Profit', align = 'right', tip = 'Sales less purchases of that round' }, { title = 'Waits', shrink = true, tip = 'Why it cannot sail' }, editor and { title = '', sort = false } or nil } }
  return editor and { list, { buttons = { { text = 'Set up a route', click = function() editor.open() end } } } } or list
end

---------------------------------------------------------------- towns
local function towns(win)
  if place then return town_page(win, place) end
  local rows = {}
  for _, t in ipairs(D.towns()) do
    local all = config.get('everything')
    local people = t.record.population
    if not (t.may or all) then people = people - people % 100 end                          -- as the game's own window tells it from afar
    local makes = table.concat(D.makes(t.town), ', ')
    rows[#rows + 1] = { t.name, { text = (t.may or all) and people or 'about ' .. people, sort = people }, t.may == 'office' and 'office' or t.may == 'ship' and 'ship' or nil, { text = makes, tip = makes },
      click = (t.may or all) and function() place = t.town; win:show() end or nil, tip = t.may and 'All goods and prices' or nil }
  end
  return { id = 'towns', rows = rows, columns = { { title = 'Town' }, { title = 'Inhabitants', align = 'right' }, { title = 'You have', tip = 'Where you have an office or a ship you may see goods and prices' },
    { title = 'Production (effective)', shrink = true, tip = 'What the town makes well' } } }
end

---------------------------------------------------------------- the window
local window = mod.ui.window { title = 'Overview', min_width = 736, tabs = {
  { id = 'offices', title = 'Offices', content = offices }, { id = 'goods', title = 'Goods', content = goods }, { id = 'ships', title = 'Ships', content = ships },
  { id = 'routes', title = 'Routes', content = routes }, { id = 'towns', title = 'Towns', content = towns } },
  on_tab = function() place = nil end }

package.loaded['openmare.overview'] = { trip = D.trip }         -- the last round of a ship, for `routes`

mod.input.on_key(function(key, again)
  if again or key ~= mod.input.key(config.get('key')) or mod.input.typing() or not mod.game.running() or mod.game.battle() then return end
  if mod.input.down('ctrl') or mod.input.down('alt') then return end
  window:toggle()
  return true
end)
local n = 0
mod.on_frame(function()                                         -- the rounds of the routes: a look every second, also with the window closed
  n = n + 1
  if n % 60 == 0 and mod.game.running() then D.watch() end
end)
