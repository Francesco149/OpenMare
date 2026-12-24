-- soak_card.lua: the game plays itself, for soak.py --card.  Sent once through the dev server; every STEP seconds one thing a player does, at one second a day: zoom, a jump on the small map, a click into
-- the town, the overview, news, the sea map and back.  Input goes to the game's window as messages, for on a desktop that is never shown there is no pointer and no focus.  OM_SOAK() tells how it stands.
local STEP, SEED = 3, ...
local ffi = require('ffi')
pcall(ffi.cdef, [[int __stdcall PostMessageA(void*, unsigned, unsigned, int); void* __stdcall FindWindowExA(void*, void*, const char*, const char*); unsigned __stdcall GetWindowThreadProcessId(void*, unsigned*);
  unsigned __stdcall GetCurrentProcessId(void); int __stdcall GetClassNameA(void*, char*, int); void* __stdcall GetModuleHandleA(const char*); void* __stdcall GetProcAddress(void*, const char*); unsigned __stdcall GetTickCount(void);]])
pcall(ffi.cdef, 'int __stdcall GetClientRect(void*, int*);')
pcall(ffi.cdef, 'typedef struct { unsigned cb, faults, peak_ws, ws, a, b, c, d, pagefile, peak_pagefile, private; } om_mem; int __stdcall K32GetProcessMemoryInfo(void*, om_mem*, unsigned);')
local u, k, mem = ffi.load('user32'), ffi.load('kernel32'), mod.mem
local h, pid, cls = nil, ffi.new('unsigned[1]'), ffi.new('char[64]')
repeat h = u.FindWindowExA(nil, h, nil, nil) if h ~= nil then u.GetWindowThreadProcessId(h, pid) u.GetClassNameA(h, cls, 64) end
until h == nil or (pid[0] == k.GetCurrentProcessId() and ffi.string(cls):sub(1, 4) == 'Afx:')
local zoom = ffi.cast('int (*)(int)', k.GetProcAddress(k.GetModuleHandleA('winmm.dll'), 'OpenMareZoom'))
math.randomseed(SEED or 1)
local R = math.random
local W, H = mem.read_i32(0x6dcce0), mem.read_i32(0x6dcce4)
local function click(x, y)                                      -- of the game's pixels; the window may be larger ([display] interface)
  local r = ffi.new('int[4]') u.GetClientRect(h, r)
  local s = math.min(r[2] / W, r[3] / H)
  local p = math.floor((r[2] - W * s) / 2 + (x + 0.5) * s) + 65536 * math.floor((r[3] - H * s) / 2 + (y + 0.5) * s)
  u.PostMessageA(h, 0x200, 0, p) u.PostMessageA(h, 0x201, 1, p) u.PostMessageA(h, 0x202, 0, p)
end
local function key(vk) u.PostMessageA(h, 0x100, vk, 1) u.PostMessageA(h, 0x101, vk, -1073741823) end
local function fast()
  local op = ffi.new('op_t[1]')
  mod.sym.call('op_init')(op)
  op[0].code = ffi.C.OP_SPEED_SET
  ffi.fill(op[0].data, 16, 0xff)
  op[0].data.dwords[0] = 3
  mod.sym.call('op_submit')(mod.sym.ptr('g_session'), op)
end
local function mouse()                                         -- anywhere on the screen, its edges too: what lies below it is asked in every picture (tooltips)
  local s = mem.read_u32(mem.read_u32(0x6da5fc) + 8)
  mem.write_i32(s + 160, R(6) == 1 and R(0, 1) * (W - 1) or R(0, W - 1)) mem.write_i32(s + 164, R(4) == 1 and H - 1 or R(0, H - 1))
end
local count, atsea = {}, false
local DO = {
  zoom = function() zoom(R(50, 300)) end, back = function() zoom(100) end, map = function() click(W - R(40, 220), R(60, 250)) end,
  town = function() click(R(120, W - 420), R(120, H - 130)) end, overview = function() key(0x4f) end, news = function() key(0x76) end, escape = function() key(0x1b) end,
  sea = function() key(0x77) atsea = not atsea end, corner = function() mod.game.town_place(R(0, 1) * 1e6, R(0, 1) * 1e6) end,        -- the ends of the town's map
}
local PLAY = { 'zoom', 'zoom', 'zoom', 'map', 'map', 'corner', 'corner', 'town', 'overview', 'escape', 'news', 'back', 'sea' }
local next_at, began, n = 0, k.GetTickCount(), 0
mod.on_frame(function()
  local now = k.GetTickCount()
  if now < next_at then return end
  next_at = now + STEP * 1000
  if not mod.game.running() then key(0x1b) count.options = (count.options or 0) + 1 return end     -- Escape with nothing open leads to the options (another size of the screen), and out of them again
  local e = mem.read_u32(0x6cc7e8)                              -- a window with news stops the clock until its X is clicked
  if e ~= 0 and mem.read_u8(e + 0x48) ~= 0 then click(math.floor(W / 2) + 40, math.floor(H / 2) + 213) count.closed = (count.closed or 0) + 1 return end
  n = n + 1
  if n % 10 == 1 then fast() end
  local what = atsea and n % 3 == 0 and 'sea' or PLAY[R(#PLAY)]
  count[what] = (count[what] or 0) + 1
  DO[what]()
  mouse()
end)
function OM_SOAK()
  local m, w, t = ffi.new('om_mem[1]'), mod.sym.ptr('g_game_world'), {}
  k.K32GetProcessMemoryInfo(ffi.cast('void *', -1), m, ffi.sizeof('om_mem'))
  for a, b in pairs(count) do t[#t + 1] = a .. ' ' .. b end
  table.sort(t)
  return ('%d %d.%d.%d private %d KB frame %d zoom %d | %s'):format((k.GetTickCount() - began) / 1000, w.day, w.month + 1, w.year, m[0].pagefile / 1024, mod.sym.get('g_frame_count'), zoom(0), table.concat(t, ', '))
end
return 'playing at ' .. W .. ' x ' .. H
