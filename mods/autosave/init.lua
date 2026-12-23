-- autosave: several files in turn.  The original writes one, AUTO, again and again.
--
-- A save is an operation in the game's own queue, like everything the player does, so the game itself writes it, between two ticks, in its own format.  The original's
-- timer is pushed ahead of the present time as long as this mod is at work; in a network game it is left alone, because there every player's game saves together.
local ffi = require('ffi')
ffi.cdef 'int __stdcall GetFileAttributesExA(const char *name, int level, void *data);'
local session, world, total_ms = mod.sym.ptr('g_session'), mod.sym.ptr('g_game_world'), mod.sym.ptr('g_total_ms')
local town = mod.sym.ptr('g_town_view')
local op_init, op_submit = mod.sym.call('op_init'), mod.sym.call('op_submit')
local visible = mod.sym.call('ui_view_is_visible', 'uint8_t __thiscall (void *this)')
local cfg = mod.config
local OP_SAVE, RUNNING, NAME_AT = 0xc2, 16, 4                   -- the operation; a flag of the session; the name in it, 12 letters

---------------------------------------------------------------- which files are ours: data_dir\files.txt has time and size of each one as we left it
local data = ffi.new('uint32_t[9]')
local function stamp(name)                                      -- nil: there is no such file.  The game has a folder for single games and one for campaigns
  local out = {}
  for _, folder in ipairs { 'ein', 'kam' } do
    if ffi.C.GetFileAttributesExA('save\\' .. folder .. '\\' .. name .. '.pat', 0, data) ~= 0 then
      out[#out + 1] = ('%s-%08x%08x-%d'):format(folder, data[6], data[5], data[8])
    end
  end
  return out[1] and table.concat(out, ',')
end
local files, latest = {}, 0
for name, s, n in (mod.fs.read('files.txt') or ''):gmatch('([^\n=]+)=(%S+) (%d+)') do
  files[name] = { stamp = s, n = tonumber(n) }
  latest = math.max(latest, tonumber(n))
end
local function next_name()                                      -- a free one, or the oldest of ours.  A file that somebody else has written is not ours
  local best, age
  local free = 0
  for i = 1, 99 do
    local name = 'Autosave ' .. i
    local s, f = stamp(name), files[name]
    if not s or f and f.stamp == s then
      free = free + 1
      local n = s and f.n or 0
      if not best or n < age then best, age = name, n end
      if free == cfg.get('slots') then break end
    end
  end
  return best
end

---------------------------------------------------------------- saving
local waiting, saved_tick                                       -- the name that is on its way
local function save(why)
  local s = session[0]
  if waiting or world.tick == saved_tick or s.submit.count >= 51 then return false end     -- nothing has happened since the last one, e.g. in a pause
  local name = next_name()
  if not name then return false end
  local op = ffi.new('op_t[1]')
  op_init(op)
  op[0].code = OP_SAVE
  ffi.fill(op[0].data, 16)
  op[0].data.dwords[0] = 0xffffffff                             -- as the original's timer does it
  ffi.copy(op[0].data.bytes + NAME_AT, name, #name)
  op_submit(session, op)
  waiting = { name = name, why = why, frames = 0, before = stamp(name) }
  saved_tick = world.tick
  return true
end
local function look()                                           -- has it been written?
  waiting.frames = waiting.frames + 1
  local s = stamp(waiting.name)
  if s and s ~= waiting.before then
    latest = latest + 1
    files[waiting.name] = { stamp = s, n = latest }
    local t = {}
    for name, f in pairs(files) do t[#t + 1] = ('%s=%s %d\n'):format(name, f.stamp, f.n) end
    mod.fs.write('files.txt', table.concat(t))
    mod.log(waiting.name, 'saved:', waiting.why)
    waiting = nil
  elseif waiting.frames > 100 then
    mod.log(waiting.name, 'was not written')
    waiting = nil
  end
end

---------------------------------------------------------------- when
local since, month, in_town, left                               -- all in the game's own milliseconds
local told
mod.on_frame(function()
  if waiting then look() end
  local s = session[0]
  if town[0] == nil or bit.band(s.flags, RUNNING) == 0 then since, month, in_town, saved_tick = nil, nil, nil, nil return end
  if mod.game.multiplayer() then
    if not told then told = true mod.log('a network game: the original saves as always') end
    return
  end
  local now, every = total_ms[0], cfg.get('every')
  since = since or now
  s.next_autosave_ms = now + 60000                              -- the original's own never comes
  if s.speed_mode == 2 or s.ticking == 0 or not mod.game.running() then return end        -- a sea battle; a menu, the options
  local ms = every == 'game' and s.autosave_interval_ms or every ~= 'off' and tonumber(every) * 60000
  if ms and now - since >= ms then since = now save('time') end

  if month and world.month ~= month and cfg.get('month') then save('a new month') end
  month = world.month

  local here = visible(town[0]) ~= 0
  if in_town and not here and cfg.get('leave') and now - (left or -60000) >= 60000 and save('leaving a town') then left = now end
  in_town = here
end)
