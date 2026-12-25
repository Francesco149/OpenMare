-- window.lua: mod.ui.window: from what a mod's function returns (texts, tables, buttons) to a list of texts and pictures at their places.  window.c is the window.
-- Runs once inside api.lua; returns make(m, function: is a game on the screen) -> window(definition), and targets().
local host, mem, sym = ...
local ffi = require('ffi')
local win = host.window
local floor, max, min = math.floor, math.max, math.min

-- sizes and colours of the game's ship overview and trade window
local HEAD, BODY, TITLE = 0, 1, 3                     -- its fonts: 0 bold, 1 plain, 3 the titles
local BLACK, HOVER, CHOSEN, WHITE, GLOW, STRIPE = 0xff000000, 0xff0020cc, 0xff003c8c, 0xffffffff, 0xffefd7c0, 0x64fffaca
local ROW, LINE, SIDE, TOP, GAP, BOTTOM = 20, 18, 28, 20, 14, 46
local LIGHT, MARK = 0x90ffffff, 0xc0ffe28c             -- behind what can be clicked with the mouse on it; behind what is chosen
local BUTTON, CLOSE_BUTTON = 0x6cc1a8, 0x6cc290                 -- its shared buttons, 128 and 32 wide
local COLORS = { black = BLACK, red = 0xffff0000, green = 0xff006000, blue = HOVER, grey = 0xff606060, dark = CHOSEN }

---------------------------------------------------------------- pictures
local PICTURES = { barrel = 0x6cc380, last = 0x6cc384, coin = 0x6cc37c, health = 0x6cc3a4 }     -- pointers to its texture entries
local SHIP_LIST = { anchor = 0xa8, sailing = 0xac, captain = 0xb0, goods = 0xb4, money = 0xb8, weapons = 0xbc, crew = 0xc0, sunk = 0xc4, repair = 0xc8, building = 0xcc }    -- those of the ship overview
local found = {}
local function picture(name)                                    -- texture, x, y, width, height; nil for an unknown name
  local p = found[name]
  if p then return p end
  local at = PICTURES[name] or SHIP_LIST[name] and mem.read_ptr(0x6cc950) + SHIP_LIST[name] or name == 'route' and mem.read_ptr(0x6ce6d0) + 0x385c
  if not at then error('no picture is called ' .. tostring(name), 0) end
  local e = mem.read_ptr(at)
  local rect = e and e ~= 0 and mem.read_ptr(e + 0xc)
  if not rect or rect == 0 or mem.read_i32(e + 0x14) < 1 then return nil end
  return { mem.read_ptr(e + 4), mem.read_i32(rect), mem.read_i32(rect + 4), mem.read_i32(rect + 8), mem.read_i32(rect + 12) }
end

---------------------------------------------------------------- texts
local widths = { {}, {}, {}, {}, {}, [0] = {} }
local kept = 0
local function width(font, s)
  local w = widths[font][s]
  if not w then
    if kept > 5000 then for i = 0, 5 do widths[i] = {} end kept = 0 end
    w = win.width(font, s); widths[font][s] = w; kept = kept + 1
  end
  return w
end
local function fit(font, s, room)                               -- as much of it as there is room for, with ".." at the end
  if width(font, s) <= room then return s end
  local n = #s
  while n > 1 and width(font, s:sub(1, n) .. '..') > room do n = n - 1 end
  return s:sub(1, n) .. '..'
end
local function color(c, other) return c and (COLORS[c] or tonumber(c)) or other end
local function wrap(s, room)
  local out = {}
  for line in (s .. '\n'):gmatch('(.-)\n') do
    local now = ''
    for word in line:gmatch('%S+') do
      local longer = now == '' and word or now .. ' ' .. word
      if now ~= '' and width(BODY, longer) > room then out[#out + 1] = now; now = word else now = longer end
    end
    out[#out + 1] = now
  end
  return out
end

---------------------------------------------------------------- a table
local function cell_of(c) if type(c) == 'table' then return c end return { text = c } end
local function text_of(c) return c.text == nil and '' or tostring(c.text) end
local ANCHOR = { left = 1, right = 2, center = 3 }
local function cell_width(c, font)
  local w = width(font, text_of(c))
  if c.icon then local p = picture(c.icon); w = w + (p and p[4] or 0) end
  return w
end
local function column_widths(t, room)                           -- as the widest cell asks; what is missing is taken from the columns that say `shrink`
  local w, all = {}, 0
  for i, col in ipairs(t.columns) do
    local n = col.width or 0
    if not col.width then
      n = max(width(HEAD, col.title or ''), col.icon and (picture(col.icon) or {})[4] or 0)
      for _, r in ipairs(t.rows) do local c = r[i]; if c ~= nil then n = max(n, cell_width(cell_of(c), r.bold and HEAD or BODY)) end end
      if t.foot and t.foot[i] ~= nil then n = max(n, cell_width(cell_of(t.foot[i]), HEAD)) end
      n = max(n, col.min or 0)
    end
    w[i] = n; all = all + n + (col.gap or t.gap or GAP)
  end
  all = all - (t.gap or GAP) + 8
  if room and all > room then
    for i, col in ipairs(t.columns) do
      if col.shrink and all > room then local d = min(all - room, w[i] - 40); w[i] = w[i] - d; all = all - d end
    end
  end
  return w, all
end
local function sort_key(c) c = cell_of(c); local k = c.sort; if k == nil then k = c.text end if k == nil then k = '' end return k end
local function sorted(t, how)
  if not how or not t.columns[how.col] or t.columns[how.col].sort == false then return t.rows end
  local keys, order = {}, {}
  local head
  for i, r in ipairs(t.rows) do                                 -- a row with `under` stays below the last one without
    if not r.under or not head then
      head = r
      local k = sort_key(r[how.col])
      keys[r] = { type(k) == 'number' and 0 or 1, type(k) == 'string' and k:lower() or k, i }
      order[#order + 1] = r
    else keys[head][4] = keys[head][4] or {}; table.insert(keys[head][4], r) end
  end
  table.sort(order, function(a, b)
    a, b = keys[a], keys[b]
    if a[1] ~= b[1] then return a[1] < b[1] end
    if a[2] == b[2] then return a[3] < b[3] end
    if how.down then return a[2] > b[2] end
    return a[2] < b[2]
  end)
  local out = {}
  for _, r in ipairs(order) do
    out[#out + 1] = r
    for _, u in ipairs(keys[r][4] or {}) do out[#out + 1] = u end
  end
  return out
end

---------------------------------------------------------------- a line of pieces, some of which can be clicked
local SPACE = 8
local function pieces(b, room)                                  -- broken into rows -> { { x, width, piece }, .. } each; the width of the widest
  local rows, row, x, widest = {}, {}, 0, 0
  for _, p in ipairs(b.line) do
    if type(p) ~= 'table' then p = { text = p } end
    local w = max(p.width or 0, cell_width(p, p.bold and HEAD or BODY)) + ((p.click or p.wheel) and 8 or 0)
    if x > 0 and x + w > room then rows[#rows + 1] = row; row, x = {}, 0 end
    row[#row + 1] = { x, w, p }
    x = x + w + (p.gap or SPACE)
    widest = max(widest, x)
  end
  rows[#rows + 1] = row
  while #rows < (b.rows or 1) do rows[#rows + 1] = {} end
  return rows, widest
end

---------------------------------------------------------------- the window
local Window = {}
Window.__index = Window
local current                                                   -- the one that is open

local function content(self)
  local tab = self.tabs[self.tab]
  local c = (tab.content or self.def.content)(self, tab.id or self.tab)
  if type(c) ~= 'table' then error('the content of a window has to be a table', 0) end
  self.title = c.title or self.def.title or ''
  if c.text or c.columns or c.buttons or c.line then c = { c } end
  self.blocks = c
  self.due = 0
end
function Window:room() return min((win.room()) or 800, self.def.max_width or 1000) - 2 * SIDE end      -- the width a table can have
local function natural(self)                                    -- the size it would like to have
  local w, h = width(TITLE, self.title) + 120, TOP + 40
  if #self.tabs > 1 then h = h + 28; w = max(w, #self.tabs * 134 + 2 * SIDE) end
  for _, b in ipairs(self.blocks) do
    if b.columns then
      local _, tw = column_widths(b)
      w = max(w, tw + 2 * SIDE + 8); h = h + 24 + ROW * (max(#b.rows, 1) + (b.foot and 1 or 0)) + 4
    elseif b.text then
      local room = (self.def.width or 480) - 2 * SIDE
      local l = wrap(tostring(b.text), room); h = h + ROW * #l
      for i = 1, #l do w = max(w, width(BODY, l[i]) + 2 * SIDE) end
    elseif b.line then
      local l, wide = pieces(b, self:room() - 8); h = h + ROW * #l; w = max(w, wide + 2 * SIDE + 8)
    elseif b.buttons then h = h + 26 end
  end
  local _, most = win.room()
  self.tight = h + BOTTOM > (most or 544) and 6 or 0             -- a little closer together, so that the 20 goods fit at 800x600
  return self.def.width or min(max(w, self.def.min_width or 0), self:room() + 2 * SIDE), self.def.height or h + BOTTOM
end

local function button(self, n, from, text, x, y, on, tone, click)
  self.buttons[n] = click
  win.button(n, from, text, x, y, on, tone)
  return n + 1
end

local function draw_cell(c, font, x, y, w, align, tone)
  local s, p = text_of(c), c.icon and picture(c.icon)
  local pw = p and p[4] or 0
  if s ~= '' then s = fit(font, s, w - pw) end
  local tw = s == '' and 0 or width(font, s)
  local left = align == 'right' and x + w - tw - pw or align == 'center' and x + floor((w - tw - pw) / 2) or x
  if p then
    local px = (align == 'right' or c.icon_right) and left + tw or left
    if px == left then left = left + pw end
    win.picture(px, y + floor((LINE - p[5]) / 2), p[1], p[2], p[3], p[4], p[5])
  end
  if s ~= '' then win.text(left, y, s, font, 1, color(c.color, tone)) end
end

local function table_draw(self, t, y, bottom)                   -- from y; its rows end above `bottom`
  local how = self.sort[t.id or self.tab] or t.sort
  local rows, cols = sorted(t, how), t.columns
  local x0, room = SIDE, self.w - 2 * SIDE
  local n, foot = #rows, t.foot and ROW or 0
  local first = y + 24 - self.tight / 3
  local places = max(1, floor((bottom - foot - first) / ROW))
  local bar = n > places
  local w, all = column_widths(t, room - (bar and 14 or 0))
  local wide = room - (bar and 14 or 0)
  local spare = max(0, wide - all)                              -- shared out between the columns, up to a limit
  local more = #cols > 1 and min(floor(spare / (#cols - 1)), t.spread or 24) or 0
  if not t.stretch then wide = all + more * (#cols - 1) ; x0 = SIDE + floor((room - (bar and 14 or 0) - wide) / 2) end
  self.area = { t = t, rows = rows, x0 = x0, x1 = x0 + wide, y0 = first, y1 = first + ROW * min(places, n), head = y, cols = {}, places = places }
  local x, a = x0 + 4, self.area.cols
  for i, col in ipairs(cols) do
    a[i] = { x, x + w[i], head = i }
    x = x + w[i] + (col.gap or t.gap or GAP) + (col.gap and 0 or more)
  end
  for i, col in ipairs(cols) do
    local over, hw = self.over_head == i, w[i]
    local tone = how and how.col == i and CHOSEN or color(col.color, BLACK)
    if over and (col.sort ~= false or col.click) then tone = HOVER end
    for k = i + 1, min(#cols, i + (col.span or 1) - 1) do a[k].head = i; hw = a[k][2] - a[i][1] end
    if col.mark then win.fill(a[i][1] - 3, y - 1, hw + 6, LINE, MARK) end
    if col.icon then draw_cell({ icon = col.icon }, HEAD, a[i][1], y, hw, col.align == 'right' and 'center' or col.align, tone)
    elseif a[i].head == i then draw_cell({ text = col.title or '' }, HEAD, a[i][1], y, hw, col.span and 'center' or col.align, tone) end
  end
  local key = n * 10000 + places * 100 + first
  if self.bar_key ~= key then
    self.bar_key = key
    if not bar then self.scroll = 0 end
    win.bar(self.w - 10, first, first + places * ROW, n * ROW, ROW, min(self.scroll, max(0, n - places)) * ROW)
  end
  local top = bar and min(self.scroll, n - places) or 0
  self.area.top = top
  for k = 1, min(places, n) do
    local r, ry = rows[top + k], first + (k - 1) * ROW
    win.fill(x0, ry, wide, LINE, STRIPE)
    if r.line then win.fill(x0, ry + LINE, wide, 1, 0x80604020) end
    local tone = color(r.color, r.selected and CHOSEN or BLACK)
    if r.click and self.over_row == top + k then tone = HOVER end
    for i, col in ipairs(cols) do
      if r[i] ~= nil then
        local c = cell_of(r[i])
        local lit = (c.click or c.wheel) and self.over_row == top + k and self.over_col == i
        if c.mark or lit then win.fill(a[i][1] - 3, ry, w[i] + 6, LINE, c.mark and MARK or LIGHT) end
        draw_cell(c, (r.bold or c.bold) and HEAD or BODY, a[i][1], ry, w[i], c.align or col.align, tone)
      end
    end
  end
  if n == 0 and t.empty then win.text(x0 + 4, first, t.empty, BODY, 1, BLACK) end
  if t.foot then
    local fy = first + ROW * max(1, min(places, n)) + 2
    for i, col in ipairs(cols) do if t.foot[i] ~= nil then draw_cell(cell_of(t.foot[i]), HEAD, self.area.cols[i][1], fy, w[i], col.align, BLACK) end end
  end
end

local function draw(self)
  local n, y, close = 1, TOP - self.tight, self.tight
  self.buttons = {}
  win.text(floor(self.w / 2) + 1, y + 1, self.title, TITLE, 3, GLOW)
  win.text(floor(self.w / 2), y, self.title, TITLE, 3, BLACK)
  y = y + 40 - close
  n = button(self, n, CLOSE_BUTTON, nil, self.w - 60, self.h - 40, true, nil, function() self:close() end)
  if #self.tabs > 1 then
    local step = min(134, floor((self.w - 2 * SIDE) / #self.tabs))
    local x = floor((self.w - step * #self.tabs + step - 128) / 2)
    for i, t in ipairs(self.tabs) do
      n = button(self, n, BUTTON, t.title, x + (i - 1) * step, y - 6, i ~= self.tab, HOVER, function() self:show(i) end)
    end
    y = y + 28 - close
  end
  self.area = nil
  local rest = 0                                                -- what comes below a table keeps its room
  for _, b in ipairs(self.blocks) do rest = rest + (b.text and ROW * #wrap(tostring(b.text), self.w - 2 * SIDE) or b.line and ROW * #pieces(b, self.w - 2 * SIDE - 8) or 0) end
  self.items = {}
  local x = SIDE
  for _, b in ipairs(self.blocks) do
    if b.columns then
      table_draw(self, b, y, self.h - BOTTOM + self.tight / 2 - rest)
      y = self.h - BOTTOM + self.tight / 2 - rest + 2
    elseif b.text then
      for _, l in ipairs(wrap(tostring(b.text), self.w - 2 * SIDE)) do
        local a = ANCHOR[b.align or 'left']
        win.text(a == 1 and SIDE + 4 or a == 2 and self.w - SIDE - 4 or floor(self.w / 2), y, l, b.bold and HEAD or BODY, a, color(b.color, BLACK))
        y = y + ROW; rest = rest - ROW
      end
    elseif b.line then
      for _, row in ipairs((pieces(b, self.w - 2 * SIDE - 8))) do
        for _, e in ipairs(row) do
          local p, px, live = e[3], SIDE + 4 + e[1], e[3].click or e[3].wheel
          if live then self.items[#self.items + 1] = { px, px + e[2], y, p } end
          local over = live and self.over_item == #self.items
          if live or p.mark then win.fill(px, y, e[2], LINE, p.mark and MARK or over and LIGHT or STRIPE) end
          draw_cell(p, p.bold and HEAD or BODY, px + (live and 4 or 0), y, e[2] - (live and 8 or 0), p.align, over and p.click and HOVER or color(p.color, BLACK))
        end
        y = y + ROW; rest = rest - ROW
      end
    elseif b.buttons then                                       -- a row of them at the lower edge, beside the X
      for _, k in ipairs(b.buttons) do
        if k.label then win.text(x, self.h - 40, k.label, HEAD, 1, BLACK); x = x + width(HEAD, k.label) + 8 end
        n = button(self, n, BUTTON, k.text, x, self.h - 40, k.enabled ~= false, nil, k.click)
        x = x + 134
      end
    end
  end
  for i = n, self.used or 0 do win.button(i) end
  self.used = n - 1
  if not self.area and self.bar_key then self.bar_key = nil; win.bar(self.w - 10, 0, 1, 0, 1, 0) end
  win.show()
end

local function under(self, x, y)                                -- row, column of the table there; column of its heading
  local a = self.area
  if not a or x < a.x0 or x >= a.x1 then return end
  local col
  for i, c in ipairs(a.cols) do if x >= c[1] - 6 and x < c[2] + 6 then col = i break end end
  if y >= a.head and y < a.y0 - 4 then return nil, nil, col and a.cols[col].head end
  if y >= a.y0 and y < a.y1 then return a.top + floor((y - a.y0) / ROW) + 1, col end
end

local function item_at(self, x, y)
  for i, e in ipairs(self.items or {}) do if x >= e[1] and x < e[2] and y >= e[3] and y < e[3] + LINE then return i end end
end

local function fresh(self)                                      -- asks for the content again and draws it
  content(self)
  draw(self)
end
local function resize(self)
  local w, h = natural(self)
  self.w, self.h = win.size(w, h)
  self.used, self.bar_key, self.over_row, self.over_head, self.over_col, self.over_item = 0, nil, nil, nil, nil, nil
end

ffi.cdef 'unsigned long __stdcall GetTickCount(void);'
local time = ffi.C.GetTickCount
local function tick(self, x, y, scrolled, hit, notches, cx, cy)
  local again = false
  if hit > 0 and self.buttons[hit] then
    self.buttons[hit]()
    if current ~= self or not win.is_open() then return end
    again = true
  end
  if self.area then
    local at = floor(scrolled / ROW + 0.5)
    if at ~= self.scroll then self.scroll = at; again = true end
  end
  local row, col, head = under(self, x, y)
  local item = item_at(self, x, y)
  if row ~= self.over_row or head ~= self.over_head or col ~= self.over_col or item ~= self.over_item then
    self.over_row, self.over_head, self.over_col, self.over_item = row, head, col, item; again = true
  end
  local turned = item and self.items[item][4] or row and col and self.area.rows[row][col]      -- a cell or a piece of a line that wants the wheel
  turned = type(turned) == 'table' and turned.wheel or nil
  win.wheel(turned ~= nil)
  if turned and notches ~= 0 then
    turned(notches, row and self.area.rows[row], col)
    if current ~= self or not win.is_open() then return end
    self.due = 0
  end
  if cx then
    local r, c, hd = under(self, cx, cy)
    local t = self.area and self.area.t
    local it = item_at(self, cx, cy)
    if it and self.items[it][4].click or hd and t.columns[hd].click then
      if it then self.items[it][4].click() else t.columns[hd].click(hd) end
      if current ~= self or not win.is_open() then return end
      self.due = 0
    elseif hd and t.columns[hd].sort ~= false then
      local id = t.id or self.tab
      local how = self.sort[id] or t.sort
      local down = t.columns[hd].align == 'right'               -- numbers: the biggest first
      if how and how.col == hd then down = not how.down end
      self.sort[id] = { col = hd, down = down }
      again = true
    elseif r then
      local which = self.area.rows[r]
      local cell = c and which[c]
      local f = type(cell) == 'table' and cell.click or which.click
      if f then
        f(which, c)
        if current ~= self or not win.is_open() then return end
        self.due = 0
      end
    end
  end
  local now = time()
  if self.due == 0 then self.due = now + (self.def.every or 0.5) * 1000
  elseif now >= self.due or now + 60000 < self.due then content(self); again = true end
  if again then draw(self); row, col, head = under(self, x, y); item = item_at(self, x, y) end
  local tip
  if item then tip = self.items[item][4].tip
  elseif head then tip = self.area.t.columns[head].tip
  elseif row then
    local r = self.area.rows[row]
    tip = r and (col and type(r[col]) == 'table' and r[col].tip or r.tip)
  end
  win.tip(tip or '')
end

function Window:is_open() return current == self and win.is_open() end
function Window:open(tab)                                       -- false: the game has a window open that has to be answered first
  if not self.running() then return false end                   -- in the menu, or with the options in front of a game
  self:pick(tab)
  if self.def.on_tab then self.def.on_tab(self) end
  content(self)
  local w, h = natural(self)
  self.buttons, self.used, self.bar_key, self.scroll, self.over_row, self.over_head, self.over_col, self.over_item = {}, 0, nil, 0, nil, nil, nil, nil
  w, h = win.open(self.m, w, h, function(...) if current == self then tick(self, ...) end end)
  if not w then return false end
  current, self.w, self.h = self, w, h
  draw(self)
  return true
end
function Window:pick(tab)
  for i, t in ipairs(self.tabs) do if tab == i or tab ~= nil and t.id == tab then self.tab = i end end
end
function Window:show(tab)                                       -- another tab; without one: this one, laid out anew
  local old = self.tab
  self:pick(tab)
  if tab ~= nil and self.def.on_tab then self.def.on_tab(self, old) end
  if not self:is_open() then return end
  self.scroll = 0
  content(self)
  resize(self)
  draw(self)
end
function Window:close() if self:is_open() then win.close() end end
function Window:toggle(tab) if self:is_open() then self:close() return false end return self:open(tab) end
function Window:refresh() if self:is_open() then fresh(self) end end

-- What can be clicked in it now, for the D-pad (host.window.class() is the address of its class; the buttons and the scroll bar are the game's own and children of the
-- screen).  add(x0, y0, x1, y1[, kind]) on the screen; kind 'row', or 'wheel' for a cell that only takes the wheel: a click there does nothing.
local function targets(view, x, y, w, h, add)
  local self = current
  if not self or not win.is_open() then return end
  for _, e in ipairs(self.items or {}) do add(x + e[1], y + e[3], x + e[2], y + e[3] + LINE, e[4].click and 'row' or 'wheel') end
  local a = self.area
  if not a then return end
  local t, n = a.t, #a.cols
  for i, col in ipairs(t.columns) do                            -- headings: they sort, or do what the mod says
    if a.cols[i].head == i and (col.click or col.sort ~= false and #a.rows > 0 and ((col.title or '') ~= '' or col.icon)) then
      local last = i
      while last < n and a.cols[last + 1].head == i do last = last + 1 end
      add(x + a.cols[i][1] - 3, y + a.head, x + a.cols[last][2] + 3, y + min(a.head + LINE, a.y0 - 4))
    end
  end
  for k = a.top + 1, min(#a.rows, a.top + a.places) do
    local r, ry = a.rows[k], y + a.y0 + (k - a.top - 1) * ROW
    local from, best, wide = a.x0, nil, 0                       -- a row's own place: the widest piece of it where no cell has something else to do
    local function piece(to) if to - from > wide then best, wide = from, to - from end end
    for i = 1, n do
      local c = type(r[i]) == 'table' and r[i] or nil
      if c and (c.click or c.wheel) then
        add(x + a.cols[i][1] - 3, ry, x + a.cols[i][2] + 3, ry + LINE, (c.click or r.click) and 'row' or 'wheel')
        piece(a.cols[i][1] - 6); from = a.cols[i][2] + 6
      end
    end
    piece(a.x1)
    if r.click and best then add(x + best, ry, x + best + wide, ry + LINE) end
  end
end

return function(m, running)
  return function(def)
    if type(def) ~= 'table' or not (def.content or def.tabs) then error('mod.ui.window{ title =, content = function() .. end } or tabs = { { title =, content = }, .. }', 2) end
    return setmetatable({ m = m, running = running, def = def, title = def.title or '', tabs = def.tabs or { { title = '' } }, tab = 1, sort = {}, scroll = 0 }, Window)
  end
end, targets
