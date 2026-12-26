-- targets.lua: mod.ui.targets(), mod.ui.over(), mod.ui.scroll_room(): what the player can click at the moment, as rectangles on the screen in the game's pixels.
-- Buttons are children of the active screen (ui_screen_t), those of windows and side menus too; what a view paints and tests by itself comes from rows.lua, the two maps from places.lua.
-- Reads only.  Runs once inside api.lua; returns the functions.  Facts: docs/findings/ui-targets.md
local host, mem, sym, game = ...
local ffi = require('ffi')
local part = function(name) return assert(loadstring(host[name .. '_lua'], '=loader'))() end
local rows = part('rows')(mem, sym, ffi)
rows[host.window.class()] = function(...) return host.window.targets(...) end     -- the windows of mods; window.lua comes later
local places = game.places

ffi.cdef [[ typedef struct { uint8_t gap_0[0x360]; uint8_t on; uint8_t gap_361[3]; int32_t total, gap_368, pos, shown, step, gap_378[2]; int32_t area[4]; } om_scroll_bar; ]]
assert(ffi.offsetof('om_scroll_bar', 'area') == 896 and ffi.offsetof('om_scroll_bar', 'shown') == 880)
local U32, VOID, VIEW, SCREEN = ffi.typeof('uint32_t *'), ffi.typeof('void *'), ffi.typeof('view_t *'), ffi.typeof('ui_screen_t *')
local child_at = sym.call('ui_screen_child_at', 'int32_t __thiscall (void *this, int32_t *point)')
local enabled = ffi.typeof('uint8_t (__thiscall *)(void *)')
local SHIP_LIST = 0x66ecf8                                      -- its vtable
local BUTTON, ANIM = sym.va('ui_viper_button_class_name'), sym.va('ui_anim_button_class_name')
local TOWN, SEA, SIDE, TAIL = sym.va('g_town_view'), sym.va('g_ui_nav_map'), 0x6cbd90, sym.va('g_parchments_tail')
local MAP = { [sym.va('town_view_class_name')] = 'town' }
local point = ffi.new('int32_t[3]')

local function u32(p) return ffi.cast(U32, p)[0] end
local function screen()
  local s = game.top()
  return s and s ~= 0 and ffi.cast(SCREEN, s) or nil
end
local function top_at(s, x, y)                                  -- the number of the child on top there, -1
  point[0], point[1], point[2] = x, y, 0
  return child_at(s, point)
end
local function map_of(v)                                        -- 'town', 'sea' for the view of a map
  local a = mem.addr(v)
  if a == mem.read_u32(TOWN) then return 'town' end
  if a == mem.read_u32(SEA) then return 'sea' end
end

local cache, cache_frame, cache_maps
local function collect(maps)
  local s = screen()
  local list = {}
  if not s then return list end
  local n, box = s.child_count, {}
  local sx, sy = s.base.x, s.base.y
  for i = 0, n - 1 do                                           -- the containers first: a button belongs to the last one below it that holds its middle
    local c = s.children[i]
    if c.view ~= nil and c.view.visible ~= 0 then
      local v = c.view
      local name = u32(v.vtbl) and ffi.cast(U32, v.vtbl)[1]
      box[i] = { v = v, name = name, x0 = sx + c.x + v.x, y0 = sy + c.y + v.y, button = name == BUTTON or name == ANIM }
      local b = box[i]
      b.x1, b.y1 = b.x0 + v.w, b.y0 + v.h
    end
  end
  local function group(i, x, y)
    for j = i, 0, -1 do
      local b = box[j]
      if b and not b.button and b.x1 - b.x0 > 60 and b.y1 - b.y0 > 30 and x >= b.x0 and x < b.x1 and y >= b.y0 and y < b.y1 then return mem.addr(b.v) end
    end
    return mem.addr(s)
  end
  local w, h = s.base.w, s.base.h
  if w < 1 then w, h = sym.get('g_client_w'), sym.get('g_client_h') end
  local TRY = { { 0.5, 0.5 }, { 0.8, 0.6 }, { 0.2, 0.6 }, { 0.5, 0.15 }, { 0.5, 0.85 } }
  local function add(i, x0, y0, x1, y1, kind, more)              -- clipped to the screen; a part another view covers does not count
    x0, y0, x1, y1 = math.max(x0, 0), math.max(y0, 0), math.min(x1, w), math.min(y1, h)
    if x1 - x0 < 3 or y1 - y0 < 3 then return end
    for _, t in ipairs(TRY) do
      local x, y = math.floor(x0 + (x1 - x0) * t[1]), math.floor(y0 + (y1 - y0) * t[2])
      if top_at(s, x, y) == i then
        list[#list + 1] = { x0 = x0, y0 = y0, x1 = x1, y1 = y1, x = x, y = y, kind = kind, view = i < 0 and mem.addr(s) or mem.addr(box[i].v),
          group = i < 0 and mem.addr(s) or group(box[i].button and i - 1 or i, x, y), more = more }
        return
      end
    end
  end
  local function own_rows(i, v, x, y, vw, vh)
    local f = rows[ffi.cast(U32, v)[0]]
    if f then f(mem.addr(v), x, y, vw, vh, function(x0, y0, x1, y1, kind, more) add(i, x0, y0, x1, y1, kind or 'row', more) end) end
  end
  own_rows(-1, s, sx, sy, s.base.w, s.base.h)                   -- a screen is a view too: the words of the title, the list of campaigns
  for i = 0, n - 1 do
    local b = box[i]
    if b and ffi.cast(enabled, ffi.cast(U32, b.v.vtbl)[0x38 / 4])(b.v) ~= 0 then
      if b.name == BUTTON then
        local a = mem.addr(b.v)
        if not (mem.read_u32(a - 3756) == SHIP_LIST or mem.read_u32(a - 4004) == SHIP_LIST) then add(i, b.x0, b.y0, b.x1, b.y1, 'button') end        -- two buttons of the ship overview have no picture and do nothing
      else
        own_rows(i, b.v, b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0)
        local map = maps and map_of(b.v)
        if map == 'town' and game.battle() then map = 'battle' end
        if map and places[map] then
          places[map](function(x, y, r, kind, name)
            if x >= b.x0 and x < b.x1 and y >= b.y0 and y < b.y1 and top_at(s, x, y) == i then
              list[#list + 1] = { x0 = x - r, y0 = y - r, x1 = x + r, y1 = y + r, x = x, y = y, r = r, kind = kind, name = name, place = true, view = mem.addr(b.v), group = mem.addr(b.v) }
            end
          end)
        end
      end
    end
  end
  return list
end

local T = {}
-- { { x0, y0, x1, y1 its rectangle, x, y a point where a click hits it, kind 'button' 'row' 'slider' 'field' .., view, group the window or panel it is in }, .. }
-- maps = true: also { .., place = true, r how far around x, y it still hits, name } for buildings, ships, towns.  Asked again only in the next frame
function T.targets(maps)
  if cache_frame ~= host.frame() or (maps and not cache_maps) then cache, cache_frame, cache_maps = collect(maps), host.frame(), maps end
  return cache
end
-- What lies under a point: 'town' or 'sea' = a map, 'other' = part of the interface, nil = nothing that takes the mouse; and the address of the view
function T.over(x, y)
  local s = screen()
  if not s then return end
  local i = top_at(s, x, y)
  if i < 0 or i >= s.child_count or s.children[i].view == nil then return end
  local v = s.children[i].view
  return map_of(v) or 'other', mem.addr(v)
end
-- Can what lies there still be scrolled?  -> up, down
function T.scroll_room(x, y)
  local s = screen()
  if not s then return false, false end
  local node = mem.read_u32(mem.addr(s) + 0x14c)
  for _ = 1, 30 do
    if not node or node == 0 then break end
    local a = mem.read_u32(node + 8)
    if a and a ~= 0 and mem.readable(a, ffi.sizeof('om_scroll_bar')) and ffi.cast(VIEW, a).visible ~= 0 then
      local b = ffi.cast('om_scroll_bar *', a)
      if x >= b.area[0] and x < b.area[2] and y >= b.area[1] and y < b.area[3] then return b.on ~= 0 and b.pos > 0, b.on ~= 0 and b.pos < b.total - b.shown end
    end
    node = mem.read_u32(node + 4)
  end
  return false, false
end
function T.window_top()                                             -- the address of the window on top, nil = none is open
  local tail = mem.read_u32(TAIL)
  return tail and tail ~= 0 and mem.read_u32(tail + 8) or nil
end
function T.window_open(view)                                    -- is this one still among the open windows
  local node = mem.read_u32(TAIL)
  for _ = 1, 40 do
    if not node or node == 0 then return false end
    if mem.read_u32(node + 8) == view then return true end
    node = mem.read_u32(node + 4)
  end
  return false
end
function T.side_menu() local a = mem.read_u32(SIDE) return a and a ~= 0 and a or nil end        -- the panel's menu that is shown: of a building, a ship, the news
return T
