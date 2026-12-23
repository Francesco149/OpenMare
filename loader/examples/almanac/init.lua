-- openmare\data\almanac\almanac.csv: one line per town and entry; a spreadsheet opens it.
local ffi = require('ffi')
local world = mod.sym.ptr('g_game_world')               -- game_world_t *, from kb/types.h
local GOOD = { grain = ffi.C.GOOD_GRAIN, beer = ffi.C.GOOD_BEER, salt = ffi.C.GOOD_SALT, cloth = ffi.C.GOOD_CLOTH }
local PER = { grain = 2000, beer = 200, salt = 200, cloth = 200 }       -- units to a load or a barrel
local last, lines

local function entry(today)
  local good = mod.config.get('good')
  for i = 0, world.town_count - 1 do
    local t = world.towns[i]
    lines[#lines + 1] = string.format('%d-%02d-%02d,%d,%d,%s,%d', world.year, world.month + 1, world.day, i, t.population, good, t.storage.stock[GOOD[good]] / PER[good])
  end
  local ok, err = mod.fs.write('almanac.csv', table.concat(lines, '\n') .. '\n')
  if not ok then mod.log(err) end
  mod.log('entry for', today, 'with', world.town_count, 'towns')
end

mod.on_frame(function()
  if world.towns == nil or world.town_count == 0 then last = nil return end     -- no game is loaded
  local day = math.floor(world.tick / 256)              -- 256 ticks a day
  if last and day >= last and day - last < mod.config.get('every') then return end
  if not last or day < last then lines = { 'date,town,population,good,stock' } end      -- a new or another game
  last = day
  entry(string.format('%d-%02d-%02d', world.year, world.month + 1, world.day))
end)
