-- cases.lua: one case each: name, what "off / on" must be, code.  A line `--- name | expected` begins one; `!` before the name: without the fix the game crashes or hangs.
--- debt | 14464 / 80000
return both('debt', function() mem.write_u32(page + 0x400, 80000) return R(0x4f6626, 0x4f662d, { edi = page + 0x400 }).eax end)
--- convoy_buy | -37374 / 70000
return both('convoy_buy', function() return R(0x539584, 0x53958a, { eax = 20000, esi = 140000, edi = 40000 }).eax end)
--- mayor_vote | 1 2 2 3 / 1 2 3 3
return both('mayor_vote', function() local t = {} for i, rank in ipairs { 4, 5, 6, 7 } do t[i] = R(0x53b141, 0x53b152, { eax = rank }).ecx % 256 end return table.concat(t, ' ') end)
--- gun_mounts | 2 4 / 0 2
return both('gun_mounts', function()
  local b = page + 0x600
  local function first(at, stop, side) mem.write_u8(b + 0x10, side) R(at, stop, { ebp = b }) return mem.read_u8(b - 0x12) end
  local l, r, l2, r2 = first(0x61fdd8, 0x61fde5, 1), first(0x61fdd8, 0x61fde5, 2), first(0x61fe8b, 0x61fe99, 1), first(0x61fe8b, 0x61fe99, 2)
  assert(l == l2 and r == r2)
  return l .. " " .. r
end)
--- hull_sides | 1 2 2 3 1 / 1 1 2 2 3
return both('hull_sides', function() local t = {} for edge = 0, 4 do                  -- left, left of the bow, right of the bow, right, stern; 1 left 2 right 3 either
  mem.write_u32(page + 0x600 - 9, 0) mem.write_u32(page + 0x600 - 0x58, edge) R(0x60ad69, 0x60ad9d, { ebp = page + 0x600 }) t[#t + 1] = mem.read_u8(page + 0x600 - 9) end return table.concat(t, ' ') end)
--- feast | 1200 2400 / 600 1200
return both('feast', function() return R(0x500520, 0x50052b, { eax = 600, ecx = 0 }).eax .. ' ' .. R(0x500520, 0x50052b, { eax = 600, ecx = 1 }).eax end)
--- expedition | true 0 / false 0
return both('expedition', function()                                                   -- the product for a strength of 3 (9 is taken off), and of 9
  local function high(a) local r = R(0x4e6d95, 0x4e6d9b, { eax = a, edx = 9, ecx = 1000 }) return r.edx end
  return tostring(high(3) > 0) .. ' ' .. high(9) end)
--- sailors | false / true
return both('sailors', function() local r = R(0x5d4cd4, 0x5d4cf8, { eax = 80, esi = page + 0x1000 }) return mem.read_u32(stack + 0x14) == 50 end)
--- weekly | 10 / 70
return both('weekly', function()
  mem.write_u32(page + 0x700 + 0xc4, 2000)
  R(0x5dea3d, 0x5dea5f, { esi = page + 0x700 }) return R(0x5dea3d, 0x5dea5f, { esi = page + 0x700 }).eax end)
--- convoy_speed | 575 / 324
return both('convoy_speed', function() mem.write_u32(page + 0x70c, 575) R(0x50c506, 0x50c50f, { ebx = page + 0x700, esi = page + 0x800 }) return mem.read_u32(page + 0x830) end)
--- beggars | 4 / 3
return both('beggars', function() return R(0x629a32, 0x629a37, {}).edx end)
--- new_town | 2 / 1
return both('new_town', function() return R(0x532ff1, 0x532ff6, { ecx = 4, eax = 1 }).eax end)
--- winter_storms | 30 90 330 0 0 152 / 30 36 11 17 3 3
return both('winter_storms', function() local t, b = {}, 0x6727d4                       -- what each round takes for its probability
  repeat t[#t + 1] = mem.read_i16(b - 4) b = R(0x4e45a5, 0x4e45ae, { ebp = b }).ebp until b >= mem.read_u32(0x4e45aa) return table.concat(t, ' ') end)
--- bribe_refused | 1 / 255
return both('bribe_refused', function() local op, seat = ffi.new('uint32_t[5]', 0, 2, 0, 0, 3), ffi.cast('uint8_t *', world.towns + 3) + 0x6dc + 2
  local was = seat[0] seat[0] = 255 mod.sym.call(0x53ad10, 'void __thiscall (uint32_t *)')(op) local r = seat[0] seat[0] = was return r end)
--- bribe_limit | 3 true / 2 false
return both('bribe_limit', function() local seat, m = ffi.cast('uint8_t *', world.towns + 3) + 0x6dc, ffi.cast('int32_t *', mod.sym.call('merchant_at', 'uint32_t __thiscall (void *, int32_t)')(world, 0))
  local was, gold = ffi.string(seat, 4), m[0] ffi.fill(seat, 4, 255)
  for i = 0, 2 do mod.sym.call(0x53ac50, 'void __thiscall (uint32_t *)')(ffi.new('uint32_t[5]', 0, i, 0, 100, 3)) end
  local n = 0 for i = 0, 3 do if seat[i] == 0 then n = n + 1 end end
  local paid = gold - m[0] == 300 ffi.copy(seat, was, 4) m[0] = gold return n .. ' ' .. tostring(paid) end)
--- patrol | 99 / 0
return both('patrol', function()                                                       -- a script of one letter, as the patrol's: 25 variables, the town in number 0x83
  local s, vars = ffi.new('uint8_t[256]'), ffi.new('int32_t[256]') ffi.cast('uint16_t *', s)[0] = 2 ffi.cast('uint16_t *', s)[1] = 25
  ffi.cast('uint32_t *', s)[1] = 20 ffi.cast('uint32_t *', s)[2] = 32
  ffi.copy(s + 20, '\247\2\131\5\2\1\0\0\64\0\0\0', 12) s[32] = 253 ffi.copy(s + 64, 'Title\0Text\0\0', 12) vars[0x83] = 99
  local rec, this = ffi.new('uint32_t[16]'), ffi.new('uint32_t[8]') rec[2] = mem.addr(s) rec[3] = mem.addr(vars)
  local seen local h = mod.hook.entry('chron_post', function(c) seen = mem.read_u8(mem.read_u32(c.esp + 8) + 5) end)
  mod.sym.call(0x4ecf64, 'int32_t __thiscall (void *, void *)')(this, rec) mod.hook.remove(h) return seen end)
--- convoy_route | 2 / 0
return both('convoy_route', function() local a, b, k = 100, 101, 20                     -- a big ship (2) leaves, a small one (0) stays; put back afterwards
  local ss, cc, head = ffi.string(ships.ships + a, 768), ffi.string(ships.convoys + k, 60), ships.port_head
  local A, B, C = ships.ships[a], ships.ships[b], ships.convoys[k]
  A.type, B.type, A.convoy, B.convoy, B.next, A.next = 2, 0, k, k, a, 0xffff C.ship_head, C.leader, C.status, C.town, C.type_mask = b, b, 0, 0, 2
  mod.sym.call('convoy_release_member', 'uint16_t __thiscall (ships_t *, uint32_t)')(ships, a)
  local r = C.type_mask ffi.copy(ships.ships + a, ss, 768) ffi.copy(ships.convoys + k, cc, 60) ships.port_head = head return r end)
--- church | 16843009 / -1
return both('church', function() local w = ffi.C.VirtualAlloc(nil, 0x10000, 0x3000, 4) ffi.fill(w, 0x10000, 1)       -- a new window in memory that was used before
  mod.sym.call('ui_church_ctor', 'void *__thiscall (void *)')(w) return ffi.cast('ui_church_t *', w).page end)
--- shading | 0 2 1 3 / 0 1 2 3
return both('shading', function() local at = mem.module('ddraw_Dll.dll') + 0x92a2e         -- four pixels, a word for each colour, in mm0..mm3
  local px, out = ffi.new('uint16_t[16]'), page + 0x900 for i = 0, 15 do px[i] = math.floor(i / 4) end
  local c = page + 0x300 local p = mem.addr(px) local code = ''
  for i = 0, 3 do code = code .. '\15\111' .. string.char(5 + 8 * i) .. string.char(bit.band(p + 8 * i, 255), bit.band(bit.rshift(p + 8 * i, 8), 255), bit.band(bit.rshift(p + 8 * i, 16), 255), bit.rshift(p + 8 * i, 24)) end
  mem.write_bytes(c, code .. mem.read_bytes(at, 14) .. '\15\119\144\144\144\144\144') R(c, c + #code + 16, { edi = out + 16 })
  return ('%d %d %d %d'):format(mem.read_u8(out), mem.read_u8(out + 4), mem.read_u8(out + 8), mem.read_u8(out + 12)) end)
--- route_file | nil / 2 stops, towns 3 5
return both('route_file', function()                                                   -- the game's own loader reads a file of two stops, stored as they are
  local d = ffi.new('uint8_t[440]') d[2], d[222] = 3, 5
  os.execute('if not exist save\\autoroute mkdir save\\autoroute')
  local f = assert(io.open('save\\autoroute\\zz_fixes.rou', 'wb')) f:write(string.char(72, 254, 255, 255), ffi.string(d, 440)) f:close()
  local s = ffi.new('int32_t[8]', 1, 8, 8) ffi.copy(ffi.cast('char *', s) + 12, 'zz_fixes') local str = ffi.new('int32_t[1]', mem.addr(s) + 12)
  local r = mod.sym.call('route_file_load', 'uint8_t *__stdcall (void *)')(str) os.remove('save\\autoroute\\zz_fixes.rou')
  if r == nil then return nil end
  return ('%d stops, towns %d %d'):format(ffi.cast('uint16_t *', r)[0] + 1, r[2], r[222]) end)
--- weapons | 12 12 / 0 0
return both('weapons', function() local a = 100 local s = ships.ships[a] local was = ffi.string(ships.ships + a, 384)       -- 3000 units too much on board; weapons, then cutlasses
  s.cargo[0], s.capacity = 9000, 6000 local op = page + 0x700 mem.write_u32(op + 4, 0) mem.write_u32(op + 16, 12)
  R(0x538525, 0x538544, { esi = op, edi = mem.addr(ships.ships + a) }) local n = mem.read_i32(op + 16) mem.write_u32(op + 16, 12)
  local c = R(0x5384ab, 0x5384ce, { esi = op, edi = mem.addr(ships.ships + a) }).edx ffi.copy(ships.ships + a, was, 384) return n .. ' ' .. c end)
--- grudge | 1 1 / 0 1
return both('grudge', function()                                                       -- annoyed in town 3, then in town 5, then in town 3 again
  local w, tv = ffi.cast('uint8_t *', mod.sym.ptr('g_ui_bath')[0]), ffi.cast('uint8_t *', mod.sym.ptr('g_town_view')[0]) local town, was = tv[0xc324], ffi.string(w, 0x700)
  local h = mod.hook.typed('ui_bath_open', 'int32_t __thiscall (void *this)', { pre = function(c) c.blocked = true end })                                       -- only the memory of it, no window
  local open = mod.sym.call('ui_bath_open', 'int32_t __thiscall (void *)') local t = {}
  local function go(n) tv[0xc324] = n open(w) return w[0x62f + 2] end
  go(3) w[0x62f + 2] = 1 ffi.cast('uint32_t *', w + 0x614)[0] = world.tick t[1] = go(5) t[2] = go(3)
  mod.hook.remove(h) tv[0xc324] = town ffi.copy(w, was, 0x700) return t[1] .. ' ' .. t[2] end)
--- all-off | 0 of 35 differ / 35
local function count(want) local n, all = 0, 0 for name, list in pairs(fixes.P) do fixes.set(name, want) for _, p in ipairs(list) do
  all = all + 1 if mem.read_bytes(p.va, #p.was) ~= p.was then n = n + 1 end end end return n, all end
local n, all = count(false) return n .. ' of ' .. all .. ' differ / ' .. count(true)
--- !siege | not run / 0
return both('siege', function() return R(0x55ed04, 0x55ed09, { ecx = 0 }, { [0] = 1, [4] = 2, [8] = 3 }).esp - stack - 12 end, true)
--- !cargo | not run / 77
return both('cargo', function() return R(0x4908d1, 0x4908d7, { eax = 77 }).eax end, true)
--- !diet | not run / 0
return both('diet', function() return R(0x4dbe9f, 0x4dbea5, { eax = 0, edi = 5, ebp = 0 }).eax end, true)
--- !captain | not run / 1 101
return both('captain', function() local a, b = 100, 101                                -- the captain's record says ship 100, he is on 101, the merchant's second
  local ss = ffi.string(ships.ships + a, 768) local m = mod.sym.call('merchant_at', 'uint32_t __thiscall (void *, int32_t)')(world, world.merchant_count - 1) m = ffi.cast('uint16_t *', m) local first = m[7]
  local A, B = ships.ships[a], ships.ships[b] A.captain, B.captain, A.next_of_merchant, B.next_of_merchant, B.status, m[7] = 0xffff, 5, b, 0xffff, 2, a
  local rec, this = ffi.new('uint32_t[6]', 0, 0, a, 5), ffi.new('uint32_t[4]') this[0] = mem.addr(rec)
  local r = mod.sym.call(0x4ddc00, 'int32_t __thiscall (void *)')(this) ffi.copy(ships.ships + a, ss, 768) m[7] = first return r .. ' ' .. rec[2] end, true)
--- events | 7 7 7 7 / 0 0 1 1
return both('events', function()                                                      -- how many texts of the old lists are released: two lists when an event is added, two when one is taken
  mem.write_u32(page + 0x700, 7) local a = page + 0x704
  return R(0x46a534, 0x46a537, { eax = a }).edx .. ' ' .. R(0x46a559, 0x46a55c, { eax = a }).ecx .. ' ' .. R(0x4699c7, 0x4699ca, { eax = a }).edx .. ' ' .. R(0x4699ec, 0x4699ef, { eax = a }).ecx end)
