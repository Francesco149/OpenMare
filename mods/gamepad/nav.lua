-- nav.lua: steps from button to button with the D-pad (and the left stick while a window is open).  The pointer does the going, so that the game lights up,
-- explains and clicks what it is on, exactly as with a mouse.
local ui, input, game, K = mod.ui, mod.input, mod.game, mod.input.key
local nav = { on = false, acted = -9999 }                                      -- on: the pointer stands where a step has put it; acted: when a button went down last
local now_ms = mod.sym.ptr('g_total_ms')
local line = {}                                                 -- the column that steps up and down keep, the row that steps to the side keep
local home                                                      -- where the pointer was on the map before it went into the interface
local stack = {}                                                -- windows that a step has gone into: { window, x, y of before }
local seen_window, seen_screen, settle                          -- what was on top the last time; when a new one may be entered
local DIALOG, OTHER = mod.sym.ptr('g_ui_dialog_parchment'), { [0x66f358] = true, [0x66f0a8] = true }       -- letters and questions; the panel's menus that belong to no building: ship, news
local click_at                                                  -- a click on the map: right after it the D-pad is for the menu it has opened

-- The hot spot of the quill is its tip at the upper left: towards the right end of a button, it leaves the text free
local function anchor(t)
  if t.place or t.kind == 'dot' or t.kind == 'word' then return t.x, t.y end
  local w, h = t.x1 - t.x0, t.y1 - t.y0
  local x, y = t.x1 - math.min(9, w / 4), t.y0 + h * 0.6
  if t.kind == 'slider' then return t.more.knob_x + 0.5, t.more.knob_y + 0.5 end
  if t.kind == 'row' and w > 200 then x = t.x0 + math.min(w * 0.6, 240) end
  local _, view = ui.over(math.floor(x), math.floor(y))
  if view ~= t.view then x, y = t.x, t.y end                    -- covered there
  return math.floor(x) + 0.5, math.floor(y) + 0.5
end
local function inside(t, x, y) return x >= t.x0 and x < t.x1 and y >= t.y0 and y < t.y1 end
local function under(list, x, y)                                -- the smallest one the pointer is on
  local best, size
  for _, t in ipairs(list) do
    local a = (t.x1 - t.x0) * (t.y1 - t.y0)
    if inside(t, x, y) and (not best or a < size) then best, size = t, a end
  end
  return best
end
local function away(t, x, y) return math.max(t.x0 - x, 0, x - t.x1), math.max(t.y0 - y, 0, y - t.y1) end

local TURN = {                                                  -- every direction as if it were down: from, to along the way; from, to across it
  down = function(t) return t.y0, t.y1, t.x0, t.x1 end, up = function(t) return -t.y1, -t.y0, t.x0, t.x1 end,
  right = function(t) return t.x0, t.x1, t.y0, t.y1 end, left = function(t) return -t.x1, -t.x0, t.y0, t.y1 end,
}
local function neighbour(list, from, dir, keep)
  local turn = TURN[dir]
  local a0, a1, b0, b1 = turn(from)
  local mid = (a0 + a1) / 2
  local at = keep or (b0 + b1) / 2
  local best, score
  local upright = dir == 'up' or dir == 'down'
  if upright and from.group then                                -- in the same window or menu: the next row, there what is closest to the column
    local near
    for _, t in ipairs(list) do
      local c0, c1 = turn(t)
      if t ~= from and not t.place and t.group == from.group and (c0 + c1) / 2 > mid + 6 and c1 > a1 then local m = (c0 + c1) / 2 if not near or m < near then near = m end end
    end
    for _, t in ipairs(near and list or {}) do
      local c0, c1, d0, d1 = turn(t)
      if t ~= from and not t.place and t.group == from.group and math.abs((c0 + c1) / 2 - near) <= 6 then
        local s = math.max(d0 - at, 0, at - d1) + 0.1 * math.abs((d0 + d1) / 2 - at)
        if not best or s < score then best, score = t, s end
      end
    end
    if best then return best end
  end
  for _, wide in ipairs { false, true } do                      -- first what lies ahead; then anything on that side, to the left and right only in another window or panel
    for _, t in ipairs(list) do
      local c0, c1, d0, d1 = turn(t)
      if t ~= from and (c0 + c1) / 2 > mid + 2 and c1 > a1 then
        local gap, off = math.max(c0 - a1, 0), math.max(d0 - at, 0, at - d1)
        local beside = d0 < b1 and d1 > b0                      -- they face each other
        if wide and (upright or t.group ~= from.group) or beside or off <= (upright and 2 or 0.4) * gap + 14 then
          local s = gap + (beside and 0.3 or 2.5) * off + 0.12 * math.abs((d0 + d1) / 2 - at) + (t.group ~= from.group and 90 or 0) + (t.kind ~= from.kind and beside and 4 or 0)
          if not best or s < score then best, score = t, s end
        end
      end
    end
    if best then return best end
  end
end
local function nearest(list, x, y)
  local best, score
  for _, t in ipairs(list) do
    local dx, dy = away(t, x, y)
    if not best or dx + dy < score then best, score = t, dx + dy end
  end
  return best
end
local function first(list)                                      -- reading order
  local best
  for _, t in ipairs(list) do
    if not best or t.y0 < best.y0 - 6 or (math.abs(t.y0 - best.y0) <= 6 and t.x0 < best.x0) then best = t end
  end
  return best
end

local NOT = { house = true, person = true, wheel = true, west = true }
local function things(maps)                                     -- what the steps go to; maps: with public buildings, his own, ships and towns
  local r = {}
  for _, t in ipairs(ui.targets(maps)) do if not NOT[t.kind] and not (t.kind == 'slider' and t.more.vertical) then r[#r + 1] = t end end      -- scroll bars: a step past the last row turns the wheel
  return r
end

local function go(t)
  local x, y = anchor(t)
  if input.point(x, y) then nav.on, nav.x, nav.y = true, x, y nav.moved = true end
end
local function of(list, group) local r = {} for _, t in ipairs(list) do if t.group == group then r[#r + 1] = t end end return r end
local function start(list)                                      -- where to begin in what is on top: its targets, or all; and is something still to come
  if not game.running() then return list end
  local window, menu = ui.window_top(), ui.side_menu()
  local own = window and of(list, window) or {}
  if menu and OTHER[mod.mem.read_u32(menu)] or window and DIALOG[0] ~= nil and window == mod.mem.addr(DIALOG[0]) then menu = nil end
  if menu and #own <= 1 then                                    -- a building: its window has only the X, what it offers is in the panel
    local state, m = mod.mem.read_u32(menu + 0x94), of(list, menu)       -- 0 closed, 2 rolling up, 3 open, 4 rolling down
    if #m > 0 then return m end
    if state == 4 or state == 2 and mod.mem.read_u32(0x6cbd8c) ~= 0 then return own, true end      -- it is on its way, or waits for another one to be gone
  end
  return #own > 0 and own or list
end
local function enter(window)                                    -- into a window or a menu screen that has just come up
  local x, y = input.pointer()
  if not x then return end
  local list, soon = start(things())
  if soon then return true end
  local t = under(list, x, y)
  if not t then
    t = first(list)
    if not t then return end
    if window then stack[#stack + 1] = { window = window, x = x, y = y } end
    line = {}
    go(t)
  end
end

local function on_map(x, y) local what = ui.over(math.floor(x), math.floor(y)) return what == 'town' or what == 'sea' end
-- Is the D-pad for buttons now?  In the open game it sets the speed, unless the pointer is on the interface or a click has just opened a menu
function nav.wants()
  if not game.running() or game.window_open() then return true end
  local x, y = input.pointer()
  if not x then return false end
  if not on_map(x, y) then return true end
  if click_at and math.abs(x - click_at.x) + math.abs(y - click_at.y) < 24 then
    local menu = ui.side_menu()
    for _, t in ipairs(ui.targets()) do if t.group == menu then return true end end
  end
  return false
end
function nav.clicked()                                          -- the pad's button for a click went down
  local x, y = input.pointer()
  click_at = x and game.running() and on_map(x, y) and { x = x, y = y } or nil
end

local wide_step = { left = -1, right = 1 }
local function slide(t, dir)                                    -- a slider: pull its knob a tenth of the way
  local m = t.more
  local to = math.max(m.lo, math.min(m.hi, m.knob_x + (m.hi - m.lo) / 10 * wide_step[dir]))
  input.point(m.knob_x + 0.5, m.knob_y + 0.5)
  nav.pull = { step = 0, from = m.knob_x + 0.5, x = to + 0.5, y = m.knob_y + 0.5 }
  return true
end
function nav.step(dir, maps)                                    -- maps: from thing to thing in the town and on the sea map
  local x, y = input.pointer()
  if not x or nav.pull then return end
  local list = things(maps)
  local from = under(list, x, y)
  if maps and not from then from = { x0 = x, x1 = x, y0 = y, y1 = y, group = ui.over(math.floor(x), math.floor(y)) and select(2, ui.over(math.floor(x), math.floor(y))) } end
  if not from then                                              -- the pointer is on nothing: to what is nearest, in the window or the menu on top first
    local part = start(list)
    if on_map(x, y) then home = { x = x, y = y } end
    local t = (#part < #list or not game.running()) and first(part) or nearest(part, x, y)
    if t then line = {} go(t) end
    return
  end
  if from.kind == 'slider' and wide_step[dir] and slide(from, dir) then return end
  local upright = dir == 'up' or dir == 'down'
  local keep = upright and line.x or not upright and line.y or nil
  local lo, hi = upright and from.x0 or from.y0, upright and from.x1 or from.y1
  if keep and (keep < lo or keep > hi) then keep = nil end
  local t = neighbour(list, from, dir, keep)
  if upright and from.kind ~= 'button' or not t then            -- the end of a list that goes on: turn the wheel instead
    local up, down = ui.scroll_room(x, y)
    if (dir == 'up' and up or dir == 'down' and down) and not (t and t.view == from.view and t.kind == from.kind) then input.wheel(dir == 'up' and 1 or -1) return end
  end
  if not t then return end
  if upright then line = { x = keep or (from.x0 + from.x1) / 2 } else line = { y = keep or (from.y0 + from.y1) / 2 } end
  if math.max(t.x0, line.x or t.x0) > t.x1 then line.x = nil end
  go(t)
end
function nav.back()                                             -- B with no window open: from the interface to the map again
  local x, y = input.pointer()
  if home and x and nav.on and not on_map(x, y) then input.point(home.x, home.y) nav.on, home = false, nil return true end
end

function nav.tick()
  if nav.pull then                                              -- press, move, let go: one a frame, as a hand does
    local p = nav.pull
    p.step = p.step + 1
    if p.step == 1 then input.press('mouse_left', true)
    elseif p.step >= 3 and p.step <= 8 then input.point(p.from + (p.x - p.from) * (p.step - 2) / 6, p.y)         -- in one leap the knob would not come along
    elseif p.step == 10 then input.press('mouse_left', false)
    elseif p.step > 11 then nav.pull, nav.on, nav.x, nav.y = nil, true, p.x, p.y end
    return
  end
  local x, y = input.pointer()
  if not x then return end
  if nav.on and math.abs(x - nav.x) + math.abs(y - nav.y) > 8 then nav.on, stack, line = false, {}, {} end     -- moved by hand
  local window, top, now = ui.window_top(), game.top(), now_ms[0]
  if window ~= seen_window or top ~= seen_screen then
    local back
    while #stack > 0 and not ui.window_open(stack[#stack].window) do back = table.remove(stack) end
    if back and nav.on then nav.x, nav.y = back.x, back.y input.point(back.x, back.y) nav.moved = true end      -- closed: to where the step into it came from
    settle = window and window ~= seen_window and not back and now + 120 or top ~= seen_screen and not game.running() and now + 250 or nil
    seen_window, seen_screen = window, top
  end
  if settle and now >= settle then
    settle = nil
    if nav.on and now - nav.acted < 2500 and enter(window) then settle = now + 60 end      -- a letter that comes by itself is not entered: the next A would close it unread
  end
end
nav.under, nav.away = under, away
return nav
