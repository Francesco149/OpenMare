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
--- new_town | 2 40020 / 1 20000
return both('new_town', function() mem.write_u32(page + 0x700, 0) R(0x53300c, 0x533017, { edx = 10, esi = page + 0x700 })            -- skins; whale oil
  return R(0x532ff1, 0x532ff6, { ecx = 4, eax = 1 }).eax .. (' %x'):format(mem.read_u32(page + 0x700)) end)
--- town_pirates | the ship, no gold / the merchant, 4000 gold
return both('town_pirates', function()                                                -- the player's ship at a town's site, as the event looks for it; then he has captured four
  local m, n = merchant(me), ffi.cast('uint8_t *', merchant(me)) local a = ffi.cast('uint16_t *', m)[7] local site = mod.sym.ptr('g_map_sites')[0][mem.read_u8(0x6de4b8 + 3)]
  local ship = ffi.cast('uint8_t *', ships.ships + a) local back = keep(m, 1616, world.towns + 3, 2552, ship, 384)
  local rec = ffi.new('uint32_t[6]', 0, 0, world.tick + 9000, world.tick + 9000) local r = ffi.cast('uint8_t *', rec) r[16], r[17], r[20], r[21] = 2, 3, 9, 5
  ffi.cast('uint16_t *', ship + 0x134)[0], ffi.cast('int16_t *', ship + 0x1e)[0], ffi.cast('int16_t *', ship + 0x22)[0] = 15, site.x, site.y
  R(0x4dff93, 0x4dffa1, { esi = mem.addr(rec), ebx = 0x12c, eax = mem.addr(ship) }, { [0x18] = me }) local who = r[22] == me and 'the merchant' or r[22] == 0x2c and 'the ship'
  local gold = ffi.cast('int32_t *', m)[0]
  if r[22] == me then local run = mod.sym.call(0x4dfd44, 'int32_t __stdcall (void *)') ffi.cast('uint16_t *', ship + 0x134)[0] = 0 run(rec) n[0x1b] = n[0x1b] + 4 run(rec) end
  gold = ffi.cast('int32_t *', m)[0] - gold back() return who .. ', ' .. (gold == 0 and 'no' or gold) .. ' gold' end)
--- seized | 0 0 1 / 1 0 1
return both('seized', function()                                                      -- letters: a load of beer in the office; nothing; carbines only
  local town, off = 3, nil local t = world.towns[town] local o = ffi.cast('uint16_t *', ffi.cast('uint8_t *', t) + 1924)
  local head, office = o[0], ffi.cast('uint8_t *', mod.sym.call('office_at', 'uint32_t __thiscall (void *, int32_t)')(world, 0)) local back = keep(t, 2552, office, 1100)
  local out = {}
  for i, case in ipairs { { 3, 4000 }, { 3, 0 }, { 23, 400 } } do
    o[0] = 0 ffi.cast('uint16_t *', office)[354], ffi.cast('uint16_t *', office)[357] = me, 0xffff ffi.fill(office + 4, 96) ffi.cast('int32_t *', office + 4)[case[1]] = case[2]
    local rec = ffi.new('uint32_t[6]', 0, 0, 0, 0) local r = ffi.cast('uint8_t *', rec) r[16], r[17], r[20], r[21] = 4, town, 9, 5
    local n = 0 local h = mod.hook.entry('chron_post', function(c) if mem.read_u8(mem.read_u32(c.esp + 8) + 4) == 67 then n = n + 1 end end)
    mod.sym.call(0x4dfd44, 'int32_t __stdcall (void *)')(rec) mod.hook.remove(h) back() out[i] = n
  end return table.concat(out, ' ') end)
--- convoy_thanks | 1 / 3
return both('convoy_thanks', function()                                               -- the player's convoy comes home with two ships of merchant 5 and one of merchant 6
  local k, first = 20, 100 local back = keep(ships, ffi.sizeof 'ships_t', ships.ships, ships.ship_count * 384, ships.convoys, ships.convoy_count * 60, merchant(0), 1616, merchant(5), 1616, merchant(6), 1616)
  local C = ships.convoys[k] local owner, c = { 0, 5, 5, 6 }, ffi.cast('uint8_t *', ships.convoys + k)
  for i = 1, 4 do local s = ships.ships[first + i - 1] ffi.cast('uint8_t *', s)[0] = owner[i] s.convoy, s.next = k, i < 4 and first + i or 0xffff end
  c[0], c[0x14], c[0x1e], c[0x1f] = 0, 0, 4, 3 C.status, C.ship_head, C.leader, C.town = 0, first, first, 3
  local n local h = mod.hook.typed('merchant_captain_repute', 'int32_t __thiscall (void *this, uint32_t ships, int32_t good)', { pre = function(x) n = tonumber(x.args[2]) x.blocked = true end })
  mod.sym.call('convoy_disband', 'void __thiscall (ships_t *, uint32_t)')(ships, k) mod.hook.remove(h) return back(n) end)
--- buy_max | 0 for 0 / 200, paid
return both('buy_max', function()                                                     -- beer: all of the stock, with the gold for one barrel
  local t = world.towns[3] local back = keep(t, 2552) local stock = ffi.cast('int32_t *', ffi.cast('uint8_t *', t) + 4)
  local price = mod.sym.call('price_buy', 'int32_t __thiscall (void *, int32_t, int32_t, int32_t)') local base = ffi.cast('void *', 0x6de3d8)
  stock[3] = math.floor(mem.read_i32(mem.addr(t) + 16 * 82) / 200) * 200 local one = price(base, 3, 3, 200) local cost, amount = ffi.new('int32_t[1]', price(base, 3, 3, stock[3])), ffi.new('int32_t[1]', stock[3])
  mod.sym.call('price_buy_affordable', 'void __thiscall (void *, int32_t, int32_t, int32_t, int32_t *, int32_t *)')(base, 3, 3, one + 1, cost, amount)
  back() return amount[0] .. (cost[0] == 0 and ' for 0' or cost[0] == one and ', paid' or '?') end)
--- icebergs | false false / false true
return both('icebergs', function() local t = ffi.cast('uint32_t *', ffi.cast('uint8_t *', world.towns + 3) + 0x2c8) local was, r = t[0], {}
  for i, ice in ipairs { 0, 0x4000000 } do t[0] = ice r[i] = tostring(bit.band(R(0x459574, 0x4595a4, { edx = 3 }).esi, 0x4000000) ~= 0) end t[0] = was return table.concat(r, ' ') end)
--- frozen_ports | 1 1 1 1 / 1 0 1 0
return both('frozen_ports', function()                                                -- a click on the port open, frozen; into the water with icebergs, no port there frozen, one frozen
  local w, r = ffi.cast('uint8_t *', mod.sym.ptr 'g_ui_nav_map'[0]), {} local ask = mod.sym.call(0x45bdc0, 'uint8_t __thiscall (void *, int32_t, int32_t)')
  local function flags(t) return ffi.cast('uint32_t *', ffi.cast('uint8_t *', world.towns + t) + 0x2c8) end
  local function at(x, y) return ask(w, x - ffi.cast('int16_t *', w + 0x29e4)[0], y - ffi.cast('int16_t *', w + 0x29e6)[0] + ffi.cast('int32_t *', w + 0x18)[0]) end
  local area, inside = ffi.cast('int16_t *', 0x66d76c), nil
  for a = 0, 2 do for t = 0, world.town_count - 1 do local s = 0x6ddb90 + 52 * mem.read_u8(0x6de4b8 + t) local x, y = mem.read_i32(s), mem.read_i32(s + 4)
    if not inside and x > area[4 * a] and x < area[4 * a + 2] and y > area[4 * a + 1] and y < area[4 * a + 3] then inside = { t, area[4 * a] + 3, area[4 * a + 1] + 3 } end end end
  local site = 0x6ddb90 + 52 * mem.read_u8(0x6de4b8 + 3) local x, y = mem.read_i32(site + 0x20), mem.read_i32(site + 0x24)
  for i, c in ipairs { { 3, 0, x, y }, { 3, 0x4000000, x, y }, { inside[1], 0, inside[2], inside[3] }, { inside[1], 0x4000000, inside[2], inside[3] } } do
    local f = flags(c[1]) local was = f[0] f[0] = c[2] r[i] = at(c[3], c[4]) f[0] = was end
  return table.concat(r, ' ') end)
--- spring_storms | 0 1 0 1 0 / 1 1 1 0 0
return both('spring_storms', function() local t = {} for i, day in ipairs { 91, 99, 143, 144, 200 } do                     -- 1: a storm that does no harm
  t[i] = R(0x4e3f78, 0x4e3ffa, { eax = day }).esi == 0x672758 and 1 or 0 end return table.concat(t, ' ') end)
--- export_tax | one town 24 times / all towns
return both('export_tax', function() local seen                                       -- the two sums, for the seven goods, against our own
  for i, good in ipairs { 1, 5, 7, 9, 12, 14, 18 } do
    local function sums(t) local a = mem.addr(world.towns + t) local makes, uses = mem.read_i32(a + 0xc4 + 4 * good), mem.read_i32(a + 0x64 + 4 * good) + mem.read_i32(a + 0x310 + 4 * good)
      local o = mem.read_u16(a + 0x784) while o < world.office_count do o = mod.sym.call('office_at', 'uint32_t __thiscall (void *, int32_t)')(world, o)
        makes, uses, o = makes + mem.read_i32(o + 0xc4 + 4 * good), uses + mem.read_i32(o + 0x64 + 4 * good), mem.read_u16(o + 0x2ca) end return makes, uses end
    local r = R(0x4e05f0, 0x4e06b0, { eax = i - 1, ebx = good, ebp = mem.addr(world.towns) }, { [0x24] = i - 1 })
    local makes, uses = 0, 0 for t = 0, world.town_count - 1 do local a, b = sums(t) makes, uses = makes + a, uses + b end local a, b = sums(i - 1)
    local what = r.esi == makes and r.edi == uses and 'all towns' or r.esi == 24 * a and r.edi == 24 * b and 'one town 24 times' or 'something else'
    if seen and seen ~= what then return 'mixed' end seen = what
  end return seen end)
--- alderman_rank | 6 6 7 7 / 7 7 6 6
return both('alderman_rank', function()                                               -- a citizen is mayor and Alderman; a citizen is mayor, merchant 1 of this town is Alderman
  local t, r = ffi.cast('uint8_t *', world.towns + 3), {} local back = keep(t, 2552, ffi.cast('uint8_t *', 0x6de52c), 4) t[0x6f1] = 0xfe mem.write_u8(0x6de52e, t[0x2c0])
  for i, who in ipairs { 0xfe, 1 } do mem.write_u8(0x6de52d, who) mod.sym.call(0x529f20, 'void __thiscall (void *)')(t) r[#r + 1] = t[0x6e4 + 1]
    t[0x6e5] = 0 R(0x529133, 0x529151, { eax = mem.addr(t), ecx = 1 }) r[#r + 1] = t[0x6e5] end back() return table.concat(r, ' ') end)
--- convoy_repute | no change, stock kept / worse, stock kept
return both('convoy_repute', function()                                               -- beer: the convoy buys the last of a stock just above the scarce limit
  local m, t = merchant(0), world.towns[3] local back = keep(m, 1616, t, 2552) local stock = mem.addr(t) + 4 + 12 local limit = bit.arshift(mem.read_i32(mem.addr(t) + 4 * 329), 1)
  mem.write_u32(stock, limit + 200) local rep = mem.addr(m) + 292 + 36 local was = mem.read_f32(rep)
  R(0x539649, 0x53964e, { ecx = mem.addr(m), esi = limit + 200, edi = 500, ebp = 3 }, { [0] = 3, [4] = 3, [8] = 500, [12] = limit + 200, [16] = 0, [0x30] = stock })
  local r = (mem.read_f32(rep) < was and 'worse' or 'no change') .. (mem.read_u32(stock) == limit + 200 and ', stock kept' or ', stock wrong') back() return r end)
--- ai_pays | 0, stock 0 / the price of 5 barrels, stock 0
return both('ai_pays', function() local t = world.towns[3] local back = keep(t, 2552) local stock = mem.addr(t) + 4 + 12 mem.write_u32(stock, 1000)
  local price = mod.sym.call('price_buy', 'int32_t __thiscall (void *, int32_t, int32_t, int32_t)')(ffi.cast('void *', 0x6de3d8), 3, 3, 1000) mem.write_u32(stock, 0)
  local p = R(0x519ade, 0x519ae3, { eax = stock, ebp = 1000, ecx = 0x6de3d8 }, { [0] = 3, [4] = 3, [8] = 1000 }).eax local left = mem.read_u32(stock) back()
  return (p == price and price > 0 and 'the price of 5 barrels' or p) .. ', stock ' .. left end)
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
--- all-off | 0 of 51 differ / 51
local function count(want) local n, all = 0, 0 for name, list in pairs(fixes.P) do fixes.set(name, want) for _, p in ipairs(list) do
  all = all + 1 if mem.read_bytes(p.va, #p.was) ~= p.was then n = n + 1 end end end return n, all end
local n, all = count(false) return n .. ' of ' .. all .. ' differ / ' .. count(true)
--- !siege | not run / 0
return both('siege', function() return R(0x55ed04, 0x55ed09, { ecx = 0 }, { [0] = 1, [4] = 2, [8] = 3 }).esp - stack - 12 end, true)
--- !siege_news | not run / 1 1 0
return both('siege_news', function()                                                  -- a town without a siege, with an army before it, with plunderers
  local town, siege, t = page + 0x3000, page + 0x4000, {}
  for i, s in ipairs { { 0, 0 }, { siege, 1 }, { siege, 0 } } do
    mem.write_u32(town + 8, s[1]) mem.write_u8(siege + 0x61c, s[2]) t[i] = bit.band(R(0x46874b, 0x468755, { edx = town, ecx = 0 }).edx, 0xff)
  end return table.concat(t, ' ') end, true)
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
