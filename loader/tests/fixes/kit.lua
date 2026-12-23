-- kit.lua: what the tests share.  R(at, stop, regs[, stack]) runs the game's code from `at` until it comes to `stop` with these registers and on a stack of its
-- own, and gives the registers back: so a fix is tried on the very instructions it changes.  Off and on are the same run, before and after fixes.set.
ffi, bit, mem = require 'ffi', require 'bit', mod.mem
pcall(ffi.cdef, 'void *__stdcall VirtualAlloc(void *at, uint32_t size, uint32_t type, uint32_t protect);')
fixes = package.loaded['openmare.fixes']
ships, world = mod.sym.ptr 'g_ships', mod.sym.ptr 'g_game_world'
if world.towns == nil then return 'no game is loaded' end
local function le(v) v = v % 2 ^ 32 return string.char(v % 256, math.floor(v / 256) % 256, math.floor(v / 65536) % 256, math.floor(v / 16777216)) end
local ORDER = { 'eax', 'ecx', 'edx', 'ebx', 'ebp', 'esi', 'edi' }
local LOAD, STORE = { '\161', '\139\13', '\139\21', '\139\29', '\139\45', '\139\53', '\139\61' }, { '\163', '\137\13', '\137\21', '\137\29', '\137\45', '\137\53', '\137\61' }
page = page or mem.addr(ffi.C.VirtualAlloc(nil, 0x10000, 0x3000, 0x40))
stack = page + 0x8000                                           -- esp of the code under test
function R(at, stop, regs, words)
  local tab, go, back = page, page + 0x100, page + 0x200
  for i, r in ipairs(ORDER) do mem.write_u32(tab + 4 * i, (regs[r] or 0) % 2 ^ 32) end
  for off, v in pairs(words or {}) do mem.write_u32(stack + off, v % 2 ^ 32) end
  local c = '\96\137\37' .. le(tab)                             -- pushad; mov [tab], esp
  for i = 1, 7 do c = c .. LOAD[i] .. le(tab + 4 * i) end
  c = c .. '\188' .. le(stack) c = c .. '\233' .. le(at - (go + #c + 5))
  mem.write_bytes(go, c)
  c = '' for i = 1, 7 do c = c .. STORE[i] .. le(tab + 4 * i) end
  c = c .. '\137\37' .. le(tab + 32) .. '\139\37' .. le(tab) .. '\97\195'
  mem.write_bytes(back, c)
  local was = mem.read_bytes(stop, 5)
  mem.patch(stop, '\233' .. le(back - stop - 5))
  ffi.cast('void (__cdecl *)(void)', go)()
  mem.patch(stop, was)
  local out = { esp = mem.read_u32(tab + 32) }
  for i, r in ipairs(ORDER) do out[r] = mem.read_i32(tab + 4 * i) end
  return out
end
function both(name, f, crash)                                   -- "off / on"; what kills the game without the fix is only run with it
  local off = 'not run'
  if not crash then fixes.set(name, false) off = tostring(f()) end
  fixes.set(name, true) local on = tostring(f())
  return off .. ' / ' .. on
end
function merchant(i) return ffi.cast('merchant_t *', mod.sym.call('merchant_at', 'uint32_t __thiscall (void *, int32_t)')(world, i)) end
me = mem.read_u32(0x6dfc14)                                      -- the player's number
function keep(...)                                              -- keep(p, n, p2, n2, ..) remembers bytes of the game -> a function that puts them back
  local t, kept = { ... }, {}
  for i = 1, #t, 2 do kept[i] = ffi.string(ffi.cast('uint8_t *', t[i]), t[i + 1]) end
  return function(...) for i = 1, #t, 2 do ffi.copy(ffi.cast('uint8_t *', t[i]), kept[i], t[i + 1]) end return ... end
end
return 'ready'
