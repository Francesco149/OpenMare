-- statistics: nine finished pages of the statistics window that no button of the game opens (docs/findings/statistics-pages.md).
--
-- The menu has four tabs.  A row of bytes says with which page each one begins; it ends where the next one begins.  There are six in that row: "Debug A" and "Debug B"
-- have no button.  A second click on a tab puts their pages where the tab's own were.  The pages only read the statistics that the game keeps anyway.
local ffi = require('ffi')
local mem, cfg = mod.mem, mod.config
local MENU = mod.sym.var('g_ui_menu_statistics')
local CHART = MENU + 0xc0                                       -- in the menu: the window with the chart
local TAB, ROW, BUTTONS, SIZE, FIRED = MENU + 0xb0, MENU + 0xb4, MENU + 0x2ab8, 0xe8, 0xbc
local PAGE, TOWN, TITLES = 0xbe, 0xbd, 0x6c151c                 -- in the chart window: page and town; the titles of the tabs
local GAME = { [0] = 0, 6, 11, 16, 19, 22, 28 }                 -- the row as the game sets it
local MORE = { [0] = { 19, 21 }, [1] = { 21, 22 }, [3] = { 22, 28 } }                -- goods of a town; one good in several towns; the traders
local stats = mod.sym.ptr('g_stats')

local titles, own = {}, {}
for i in pairs(MORE) do
  local p = mem.read_u32(TITLES + 4 * i)
  local text = mem.read_cstr(p)
  titles[i] = p
  own[i] = { ffi.new('char[?]', #text + 7, text .. ' (1/2)'), ffi.new('char[?]', #text + 7, text .. ' (2/2)') }
end

local second = false                                            -- the tab on show has its further pages
local function set(tab, more)                                   -- the row for this tab; all others as always
  second = more
  for i = 0, 6 do mem.write_u8(ROW + i, GAME[i]) end
  if more then mem.write_u8(ROW + tab, MORE[tab][1]) mem.write_u8(ROW + tab + 1, MORE[tab][2]) end
  for i, t in pairs(own) do mem.patch(TITLES + 4 * i, ffi.string(ffi.new('uint32_t[1]', mem.addr(t[more and i == tab and 2 or 1])), 4)) end
end

local hooks
local function off()
  if not hooks then return end
  for _, h in ipairs(hooks) do mod.hook.remove(h) end
  hooks = nil
  set(0, false)
  for i, p in pairs(titles) do mem.patch(TITLES + 4 * i, ffi.string(ffi.new('uint32_t[1]', p), 4)) end
  if mem.read_u16(CHART + PAGE) >= 19 then mem.write_u16(CHART + PAGE, 0) end
end
local function on()
  if hooks then return end
  set(0, false)
  hooks = {
    mod.hook.entry('ui_menu_statistics_roll_open', function() set(0, false) end),                  -- it always opens with the company's pages
    mod.hook.entry('ui_menu_statistics_tick', function()                                           -- before the menu looks at its buttons
      for i = 0, 3 do
        if mem.read_u8(BUTTONS + SIZE * i + FIRED) ~= 0 then set(i, MORE[i] ~= nil and not second and mem.read_u16(TAB) == i) return end
      end
    end),
    -- "overview of goods" reads the last sample of the town without a look whether there is one: in the first days of a game that would be a crash
    mod.hook.entry('ui_chart_window_set_page', function(ctx)
      local list = ffi.cast('uint32_t *', stats[0].lists[1])
      if mem.read_u16(ctx.ecx + PAGE) == 20 and (list == nil or list[0] <= mem.read_u8(ctx.ecx + TOWN)) then mem.write_u16(ctx.ecx + PAGE, 19) end
    end),
  }
end
if cfg.get('pages') then on() end
cfg.on_change(function(_, value) if value then on() else off() end end)
