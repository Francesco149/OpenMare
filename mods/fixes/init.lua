-- fixes: mistakes of the original, each with a switch of its own.  The numbers are those of docs/findings/engine-quirks.md.
--
-- Most are a few bytes of code (patches.lua), the rest are hooks below.  Off puts the original's bytes back.  A fix in SIM changes what the game calculates; in a
-- network game all players must calculate the same, so those are off there.
local ffi = require('ffi')
local bit = require('bit')
ffi.cdef 'void *__stdcall VirtualAlloc(void *at, uint32_t size, uint32_t type, uint32_t protect);'
local P = require('patches')
local cfg, mem = mod.config, mod.mem
local ships, world, town_view = mod.sym.ptr('g_ships'), mod.sym.ptr('g_game_world'), mod.sym.ptr('g_town_view')

local SIM = {}
for name in ([[captain diet convoy_speed convoy_route convoy_buy weapons route_file bribe_refused bribe_limit beggars new_town hull_sides gun_mounts feast mayor_vote
               expedition winter_storms debt seized town_pirates convoy_thanks buy_max spring_storms export_tax alderman_rank convoy_repute ai_pays]]):gmatch('%S+') do SIM[name] = true end

---------------------------------------------------------------- bytes
local function bytes(s) return (s:gsub('%s+', ''):gsub('%x%x', function(h) return string.char(tonumber(h, 16)) end)) end
local function le32(v) v = v % 2 ^ 32 return string.char(v % 256, math.floor(v / 256) % 256, math.floor(v / 65536) % 256, math.floor(v / 16777216)) end
local room, left = 0, 0
local function place(code)                                      -- puts a piece of our own into memory -> its address
  if left < 128 then room, left = mem.addr(ffi.C.VirtualAlloc(nil, 4096, 0x3000, 0x40)), 4096 end
  if room == 0 then return nil end
  local at, out = room, ''
  for line in code:gmatch('[^\n]+') do
    for word in line:match('^[^;]*'):gmatch('%S+') do
      local to = word:match('^@(%x+)$')
      out = out .. (to and le32(tonumber(to, 16) - (at + #out + 4)) or bytes(word))
    end
  end
  mem.write_bytes(at, out)
  room, left = room + 128, left - 128
  return at
end
local function prepare(p)                                       -- -> nil if the code is not the one we know
  p.va = p.dll and (mem.module(p.dll) or 0) + p.at or p.at
  p.was = bytes(p.old)
  if mem.read_bytes(p.va, #p.was) ~= p.was then return nil end
  if p.code then
    local at = place(p.code)
    if not at then return nil end
    p.now = (p.call and '\232' or '\233') .. le32(at - p.va - 5) .. ('\144'):rep(#p.was - 5)
  else p.now = bytes(p.new) end
  return true
end

---------------------------------------------------------------- hooks: H.name(true) puts them in, returns what to remove
local H = {}

function H.convoy_route()                                       -- #150: a ship that leaves a convoy in port takes its kind along
  local convoy
  return { mod.hook.typed('convoy_release_member', 'uint16_t __thiscall (ships_t *this, uint32_t ship)', {
    pre = function(c)
      local s = c.args[2] < ships.ship_count and ships.ships[c.args[2]]
      convoy = s and s.convoy < ships.convoy_count and s.convoy or nil
    end,
    post = function()
      local v = convoy and ships.convoys[convoy]
      if not v or v.status > 1 then return end                  -- at sea the original does it itself at the next waypoint
      local kinds, i, n = 0, v.ship_head, 0
      while i < ships.ship_count and n < ships.ship_count do kinds, i, n = bit.bor(kinds, ships.ships[i].type), ships.ships[i].next, n + 1 end
      if n > 0 then v.type_mask = kinds end
    end }) }
end

function H.church()                                             -- #105: "no page yet", as the window itself writes it when it closes
  local function clean(w) w.page = -1 end
  local w = mod.sym.ptr('g_ui_church')[0]
  if w ~= nil and mod.sym.get('g_town_view') == nil then clean(w) end
  return { mod.hook.typed('ui_church_ctor', 'ui_church_t *__thiscall (ui_church_t *this)', { post = function(c) clean(c.args[1]) end }) }
end

function H.bribe_limit()                                        -- #124: the third councillor of a town
  return { mod.hook.typed('op_councillor_bribe', 'void __thiscall (uint32_t *op)', { pre = function(c)
    local op = c.args[1]
    local who, merchant, town = op[1], op[2], op[4]
    if town >= world.town_count or who > 3 then return end
    local seats, mine = ffi.cast('uint8_t *', world.towns + town) + 0x6dc, 0
    for i = 0, 3 do if seats[i] == merchant then mine = mine + 1 end end
    if mine >= 2 and seats[who] ~= merchant then c.blocked = true end
  end }) }
end

function H.grudge()                                             -- #125: who is annoyed, town by town
  local kept, last = {}, nil
  return { mod.hook.typed('ui_bath_open', 'int32_t __thiscall (void *this)', { pre = function(c)
    local w, now = ffi.cast('uint8_t *', c.args[1]), world.tick
    local town = ffi.cast('uint8_t *', town_view[0])[0xc324]
    local seen = ffi.cast('uint32_t *', w + 0x614)
    if last and last.town ~= town and now >= last.at then
      kept[last.town] = { at = seen[0], who = ffi.string(w + 0x62f, 4) }
      local k = kept[town]
      if k and k.at <= now then ffi.copy(w + 0x62f, k.who, 4) seen[0] = k.at else ffi.fill(w + 0x62f, 4) end
    end
    last = { town = town, at = now }
  end }) }
end

---------------------------------------------------------------- the switches
local on, unknown = {}, {}
local function set(name, want)
  if (on[name] ~= nil) == want or unknown[name] then return end
  if P[name] then
    if want and not P[name].ready then
      for _, p in ipairs(P[name]) do
        if not prepare(p) then unknown[name] = true mod.log(name, 'stays off: the code at', ('0x%x'):format(p.va), 'is not the original\'s') return end
      end
      P[name].ready = true
    end
    for _, p in ipairs(P[name]) do mem.patch(p.va, want and p.now or p.was) end
    on[name] = want and {} or nil
  elseif want then on[name] = H[name]()
  else
    for _, h in ipairs(on[name]) do mod.hook.remove(h) end
    on[name] = nil
  end
end
local network = false
local function all()
  for _, name in ipairs(select(2, cfg.schema())) do set(name, cfg.get(name) and not (network and SIM[name])) end
end
all()
cfg.on_change(all)
mod.on_frame(function()
  local now = mod.game.multiplayer()
  if now == network then return end
  network = now
  if now then mod.log('a network game: the fixes that change what the game calculates are off, all players must calculate the same') end
  all()
end)

package.loaded['openmare.fixes'] = { set = set, SIM = SIM, P = P }     -- for loader/tests/fixes
