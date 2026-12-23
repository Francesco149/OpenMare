-- time: a pause that stops the world, and more speeds than the original's five.
--
-- The game's clock is session_pace_world: once a frame it looks how many milliseconds have gone by since the last tick (256 ticks are a day) and submits "advance the
-- world by so many ticks".  What the player does goes through the same queue as an operation of its own and is carried out at once.  So while the clock is told
-- that no time has gone by, everything else still works: windows, trading, routes, letters.  A ship that gets an order sets out when time goes on.
local ffi = require('ffi')
local session, total_ms = mod.sym.ptr('g_session'), mod.sym.ptr('g_total_ms')
local op_init, op_submit = mod.sym.call('op_init'), mod.sym.call('op_submit')
local cfg = mod.config

-- Seconds a day; the game wants milliseconds a tick.  120, 90, 60, 30 and 20 are the original's, and it says their names itself.
local DAYS = { 240, 120, 90, 60, 45, 30, 20, 15, 10, 7, 5, 3, 2, 1 }
local ORIGINAL = { [120] = true, [90] = true, [60] = true, [30] = true, [20] = true }
local function ms_per_tick(seconds) return math.floor(seconds * 1000 / 256) end

local function ours()                                           -- in a network game everybody has the same clock, in a sea battle the game has its own
  return mod.game.running() and not mod.game.multiplayer() and not mod.game.hot_seat() and not mod.game.battle()
end
local function notice(text) if cfg.get('notice') then mod.ui.notice(text) end end

---------------------------------------------------------------- the pause
local paused, loaded, rest, hooks = false, false, nil, {}        -- rest: milliseconds since the last tick when the pause began
local function go_on()
  paused = false
  for _, h in ipairs(hooks) do mod.hook.remove(h) end
  hooks = {}
end

local function pace()                                           -- before the game's clock
  local s = session[0]
  if not paused or mod.game.multiplayer() then return end
  if s.f_93c ~= 0 then return end                               -- a tick from before the pause is still in the queue
  if not rest then rest = math.min(total_ms[0] - s.f_938, (s.speed_mode == 0 and s.ms_per_tick or s.ff_ms_per_tick) - 1) end
  s.f_938 = total_ms[0] - rest                                  -- the time of the last tick moves along, less than one tick away: nothing to catch up afterwards, and ships stand still
end
local function pause()
  paused, loaded, rest = true, false, nil
  hooks = { mod.hook.typed('session_pace_world', 'void __thiscall (session_t *this)', { pre = pace }),
            mod.hook.entry('save_game_load', function() loaded = true end) }
  notice('Paused')
end

---------------------------------------------------------------- the speeds
local function speed(step)                                      -- +1 faster, -1 slower
  local now, at = session.ms_per_tick, nil
  if step > 0 then for i = #DAYS, 1, -1 do if ms_per_tick(DAYS[i]) < now then at = i end end
  else for i = 1, #DAYS do if ms_per_tick(DAYS[i]) > now then at = i end end end
  if not at then return end
  local op = ffi.new('op_t[1]')
  op_init(op)
  op[0].code = ffi.C.OP_SPEED_SET
  ffi.fill(op[0].data, 16, 0xff)                                -- -1: leave the rest as it is
  op[0].data.dwords[0] = ms_per_tick(DAYS[at])
  op_submit(session, op)
  if not ORIGINAL[DAYS[at]] then notice(('Game speed: %d second%s a day'):format(DAYS[at], DAYS[at] == 1 and '' or 's')) end
end

---------------------------------------------------------------- the keys
local K = mod.input.key
local STEP = { [K '+'] = 1, [K 'keypad+'] = 1, [K '-'] = -1, [K 'keypad-'] = -1 }
local told
local function on_key(key, again)                               -- true: the game does not see the key
  if mod.game.running() and mod.game.multiplayer() then
    if not told then told = true mod.log('a network game: pause and speed stay the original\'s') end
    return
  end
  if mod.input.typing() and key ~= K 'pause' or not ours() then return end     -- the Pause key is no letter: the original takes it even then
  if key == K(cfg.get('key')) and cfg.get('pause') then
    if again then return true end
    if paused then go_on() notice('The game goes on') else pause() end
    return true
  end
  if STEP[key] and cfg.get('speeds') then speed(STEP[key]) return true end
end
local listening
local function listen()                                         -- with both switched off the game's keys are left alone
  if not listening and (cfg.get('pause') or cfg.get('speeds')) then listening = true mod.input.on_key(on_key) end
end
listen()
cfg.on_change(function(key, value)
  if key == 'pause' and not value then go_on() end
  listen()
end)

mod.on_frame(function()
  if not paused then return end
  if loaded or mod.sym.get('g_town_view') == nil then go_on()   -- another game, or back in the main menu
  elseif mod.game.running() and not mod.ui.notice_shown() then notice('Paused') end
end)
