-- zoom_windows.lua: zoom.py's part in the game: windows are opened and closed while the zoom begins, glides and ends, in the town and on the sea map.  Each step waits TURNS turns; the steps go to the log,
-- so a difference found by the renderer's comparison (mirror.c) stands behind the step that made it.  OM_ZOOM_TEST() tells how it stands.
local TURNS = ...
local ffi = require('ffi')
pcall(ffi.cdef, [[int __stdcall PostMessageA(void*, unsigned, unsigned, int); void* __stdcall FindWindowExA(void*, void*, const char*, const char*); unsigned __stdcall GetWindowThreadProcessId(void*, unsigned*);
  unsigned __stdcall GetCurrentProcessId(void); int __stdcall GetClassNameA(void*, char*, int); void* __stdcall GetModuleHandleA(const char*); void* __stdcall GetProcAddress(void*, const char*); unsigned __stdcall GetTickCount(void);]])
local u, k, mem = ffi.load('user32'), ffi.load('kernel32'), mod.mem
local h, pid, cls = nil, ffi.new('unsigned[1]'), ffi.new('char[64]')
repeat h = u.FindWindowExA(nil, h, nil, nil) if h ~= nil then u.GetWindowThreadProcessId(h, pid) u.GetClassNameA(h, cls, 64) end
until h == nil or (pid[0] == k.GetCurrentProcessId() and ffi.string(cls):sub(1, 4) == 'Afx:')
local zoom = ffi.cast('int (*)(int)', k.GetProcAddress(k.GetModuleHandleA('winmm.dll'), 'OpenMareZoom'))
local KEY = { O = 0x4f, F6 = 0x75, F8 = 0x77, Esc = 0x1b, Home = 0x24 }
local function windows() return mem.read_u32(0x6cc3bc) ~= 0 end -- a parchment is open
-- a step: numbers are zooms, words are keys, all in one turn; EDGE: the mouse is in a corner of the screen meanwhile, so the view scrolls while the zoom begins or ends; `win` = a window has to be open afterwards, `no` = none
local ONE = {}
for _, w in ipairs { 'O', 'F6' } do                               -- a window of a mod, the game's own list of ships
  for _, s in ipairs {
    { 150 }, { w, 'win' }, { 100 }, { 200 }, { 'Home' }, { 'CLOSE', 'no' },                       -- opened while zoomed; open while it begins; the end by key
    { w, 'win' }, { 70 }, { 100 }, { 'CLOSE', 'no' },                                             -- smaller, and back
    { 150, w, 'win' }, { 100, 'CLOSE', 'no' }, { 150 }, { 100, w, 'win' }, { 150, 'CLOSE', 'no' },  -- two in one turn
    { w, 'win' }, { 'F8' }, { 100 }, { 'F8' }, { 100 }, { 'CLOSE', 'no' }, { 150 }, { w, 'win' }, { 100, 'F8' }, { 'F8' }, { 100 }, { 'CLOSE', 'no' }, { 150 }, { 'F8' }, { 200 }, { 'F8', w }, { 'CLOSE', 'no', 'F8' }, { 100, w }, { 'CLOSE', 'no', 'F8' }, { 100 },       -- the other view, zoomed too (its own zoom), below a window
  } do ONE[#ONE + 1] = s end
end
local STEPS = {}
for _, view in ipairs { 'town', 'sea map' } do
  STEPS[#STEPS + 1] = { view = view }
  for _, s in ipairs(ONE) do STEPS[#STEPS + 1] = s end
  for _, s in ipairs { { 150 }, { 100, 'EDGE' }, { 200, 'EDGE' }, { 100, 'EDGE' }, { 70, 'EDGE' }, { 100, 'EDGE' }, { 150 }, { 'OPTIONS' }, { 'BACK' }, { 'O', 'win' }, { 100 }, { 'CLOSE', 'no' } } do STEPS[#STEPS + 1] = s end
end
local at, left, now, bad, since = 0, 0, nil, 0, 0
local function key(vk) u.PostMessageA(h, 0x100, vk, 1) u.PostMessageA(h, 0x101, vk, -1073741823) end
local W, H, corner = mem.read_i32(0x6dcce0), mem.read_i32(0x6dcce4), 0
local function mouse()
  local s, edge = mem.read_u32(mem.read_u32(0x6da5fc) + 8), now and now[2] == 'EDGE'
  mem.write_i32(s + 160, edge and corner * (W - 1) or math.floor(W / 2)) mem.write_i32(s + 164, edge and corner * (H - 1) or math.floor(H / 2))
end
local function missing(s)                                       -- what it has not done yet, or nil
  for _, x in ipairs(s) do
    local why = type(x) == 'number' and math.abs(zoom(0) - x) > 5 and not (x == 70 and zoom(0) < 100) and 'zoom ' .. zoom(0) or x == 'win' and not windows() and 'no window' or x == 'no' and windows() and 'a window'
      or x == 'OPTIONS' and mod.game.running() and 'no options' or x == 'BACK' and not mod.game.running() and 'still options'
    if why then return why end
  end
end
mod.on_frame(function()
  if at > #STEPS then return end
  if mod.game.running() then mouse() end
  left = left - 1
  if left > 0 then return end
  local why = now and missing(now)
  if why and k.GetTickCount() - since < 20000 then return end   -- a card that is a program takes its time
  if why then bad = bad + 1 mod.log('zoom test: NOT DONE: ' .. why) end
  at = at + 1
  now = STEPS[at]
  if not now then return end
  left, since, corner = TURNS, k.GetTickCount(), 1 - corner
  local t = {}
  for i, x in ipairs(now) do t[i] = tostring(x) end
  now.name = at .. ' ' .. (now.view or table.concat(t, ' '))
  mod.log('zoom test: ' .. now.name)
  if now.view == 'sea map' then key(KEY.F8) end
  for _, x in ipairs(now) do
    if type(x) == 'number' then zoom(x) elseif KEY[x] then key(KEY[x]) elseif x == 'OPTIONS' or x == 'BACK' or (x == 'CLOSE' and windows()) then key(KEY.Esc) end      -- with nothing open Escape leads to the options
  end
end)
function OM_ZOOM_TEST() return ('%d of %d, not done %d %s'):format(math.min(at, #STEPS), #STEPS, bad, at > #STEPS and 'END' or '') end
return #STEPS .. ' steps'
