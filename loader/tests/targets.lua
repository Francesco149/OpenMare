-- targets.lua: the list of what can be clicked now, the way the host makes it: the buttons among the children of the active screen, and the rows of host/lua/rows.lua.
-- targets.py puts the text of rows.lua before it, as ROWS.  One line each: kind x0 y0 x1 y1 index of the child (-1 the screen itself) class[ knob_x knob_y lo hi vertical]
local ffi, m = require('ffi'), mod.mem
local rows = assert(loadstring(ROWS, '=rows.lua'))()(m, mod.sym, ffi)
rows[host.window.class()] = host.window.targets
local I = ffi.typeof('int32_t *')
local s = mod.game.top()
local sw, sh = mod.sym.get('g_client_w'), mod.sym.get('g_client_h')
if not s then return sw .. ' ' .. sh end
local at = mod.sym.call('ui_screen_child_at', 'int __thiscall (void *, int *)')
local BUTTONS = { [0x6714c8] = true, [0x66e550] = true, [0x66ee20] = true, [0x670798] = true }
local p, list = ffi.new('int[3]'), {}
local function top(x, y) p[0], p[1] = x, y return at(ffi.cast('void *', s), p) end
local function report(i, v, x, y, w, h)
  local class = m.read_u32(v)
  if BUTTONS[class] then
    if top(x + w / 2, y + h / 2) == i then list[#list + 1] = { 'button', x, y, x + w, y + h, i, class } end
  elseif rows[class] then
    rows[class](v, x, y, w, h, function(x0, y0, x1, y1, kind, more)
      local on = top(math.floor((x0 + x1) / 2), math.floor((y0 + y1) / 2))
      local e = { kind or 'row', x0, y0, x1, y1, i, class }
      if on ~= i and not (i == -1 and on == -1) and not (kind == 'slider') then e[1] = 'covered-' .. e[1] end
      if more then for _, k in ipairs { 'knob_x', 'knob_y', 'lo', 'hi' } do e[#e + 1] = more[k] end e[#e + 1] = more.vertical and 1 or 0 end
      list[#list + 1] = e
    end)
  end
end
local function all()
  list = {}
  local v = ffi.cast(I, s)
  report(-1, s, v[5], v[6], v[11], v[12])
  local kids, n = v[0x94 / 4], v[0xc0 / 4]
  for i = 0, n - 1 do
    local c = m.read_u32(kids + 16 * i)
    if c and c ~= 0 then
      local q = ffi.cast(I, c)
      if m.read_u8(c + 0x48) ~= 0 and m.read_u8(c + 0x41) ~= 0 then report(i, c, v[5] + q[5] + m.read_i32(kids + 16 * i + 4), v[6] + q[6] + m.read_i32(kids + 16 * i + 8), q[11], q[12]) end
    end
  end
end
all()
-- the time of the rows alone
local clock, was = os.clock, top
local shown = list
top = function() return 0 end
local views, v, kids = {}, ffi.cast(I, s), nil
kids = v[0x94 / 4]
for i = -1, v[0xc0 / 4] - 1 do
  local c = i < 0 and s or m.read_u32(kids + 16 * i)
  local f = c and c ~= 0 and rows[m.read_u32(c)]
  if f and m.read_u8(c + 0x48) ~= 0 then local q = ffi.cast(I, c); views[#views + 1] = { f, c, q[5], q[6], q[11], q[12] } end
end
local none, t0, N = function() end, clock(), 200
for k = 1, N do for _, e in ipairs(views) do e[1](e[2], e[3], e[4], e[5], e[6], none) end end
local out = { string.format('%d %d %.4f', sw, sh, (clock() - t0) * 1000 / N) }
for _, e in ipairs(shown) do e[7] = string.format('%x', e[7]); out[#out + 1] = table.concat(e, ' ') end
return table.concat(out, '\n')
