-- letters: fewer interruptions by news.  The letters themselves are never touched: all of them are in the game's own list (News, F7).
--
-- What the original has, and why this is so little: docs/findings/letters.md.  A letter makes a sound and a line at the top right, by the player's settings for its kind
-- (official, personal, trade); it never stops the game.  What stops it are the windows with a film, and those know only "all" or "none" (Options, event videos).
local ffi = require('ffi')
local mem, cfg = mod.mem, mod.config
local world, session = mod.sym.ptr('g_game_world'), mod.sym.ptr('g_session')
local screen, options = mod.sym.var('g_ui_game_screen'), mod.sym.var('g_game_options')
local KIND, NAMES, LABELS = mod.sym.var('k_letter_kind'), mod.sym.var('s_letter_titles'), mod.sym.var('s_letter_labels')        -- per letter: 1 official, 2 personal, 3 trade, 4 only in the chronicle; its name; "Personal letter: %s"

local function set(...) local t = {} for _, x in ipairs { ... } do t[x] = true end return t end

-- Good news: something went as planned, and there is nothing to do.  Launching, shipyard order, building finished, route report, taxes, loan repaid to you, dividends, convoy
-- paid, captain and manager promoted, contract fulfilled, office ready or enlarged, overland goods arrived
local GOOD = set(0, 1, 3, 7, 17, 38, 39, 49, 50, 77, 90, 96, 97, 98, 102, 124)

-- Never held back and never silent: what wants an answer, has a date, or is a loss
local MATTERS = set(
  2, 26, 27, 91, 103, 104, 105, 115, 116, 117,                  -- no repair, contract taken, ship lost, contract broken, overland goods lost, theft, office too full
  10, 25, 75, 18, 19, 121, 131, 55, 108, 47,                    -- charge, trial, verdict; loan due, impounded; siege tax, extra tax, town wall
  30, 31, 33, 34, 51, 80, 81,                                   -- offers of traders, marriage, a captain who gives notice or applies
  61, 62, 63, 65, 66, 100, 101, 109, 110, 111, 112, 128, 132,   -- missions, pirate hunts, the prince, the tasks of an alderman
  71, 72, 76, 107, 119, 120)                                    -- elections, boycott, council, Hanse Day

---------------------------------------------------------------- the lines at the top right
local COUNT, UNTIL, TEXTS, STEP, STAY = 0x7b4, 0x7e8, 0x530, 0xa0, 12000                     -- in the game screen; five at most, the oldest first
local add = mod.sym.call('ui_game_screen_add_letter_notice', 'void __thiscall (void *this, char *text)')          -- takes a CString and destroys it
local drop = mod.sym.call('ui_game_screen_remove_letter_notice', 'char __thiscall (void *this)')
local cstring = mod.sym.call(0x64f2c1, 'void *__thiscall (void *this, const char *text)')
local function line(text)
  local s = ffi.new('char *[1]')
  cstring(s, text)
  add(ffi.cast('void *', mem.read_u32(screen)), s[0])
end
local function lines()
  local s, t = mem.read_u32(screen), {}
  for i = 0, mem.read_u8(s + COUNT) - 1 do t[i + 1] = { text = mem.read_cstr(mem.read_u32(s + TEXTS + STEP * i)), stay = mem.read_u32(s + UNTIL + 4 * i) } end
  return t
end
local function name(rec)
  return mem.read_cstr(rec.code >= 60 and rec.code <= 64 and rec.data.dwords[1] or mem.read_u32(NAMES + 4 * rec.code)) or ''
end
local function label(kind, text) return (mem.read_cstr(mem.read_u32(LABELS + 4 * (kind - 1))):gsub('%%s', function() return text end)) end

local shown = {}                                                -- per kind: our line and what it counts, the latest first
local function count(kind, what)                                -- one more in the line that is still there; false: there is none
  local mine, all, at = shown[kind], lines(), nil
  if mine then for i, l in ipairs(all) do if l.text == mine.text then at = i end end end
  if not at then return false end
  local n = 1
  for i, x in ipairs(mine) do if x.name == what then n = x.n + 1 table.remove(mine, i) break end end
  table.insert(mine, 1, { name = what, n = n })
  local t, more = {}, 0
  for i, x in ipairs(mine) do
    if i <= 3 then t[i] = x.n > 1 and ('%s (%d)'):format(x.name, x.n) or x.name else more = more + x.n end
  end
  mine.text = label(kind, table.concat(t, ', ') .. (more > 0 and (', %d more'):format(more) or ''))
  local s = mem.read_u32(screen)
  for _ = at, #all do drop(ffi.cast('void *', s)) end           -- the lines are in the order in which they go: ours becomes the last one
  for i = at + 1, #all do line(all[i].text) mem.write_u32(s + UNTIL + 4 * (i - 2), all[i].stay) end
  line(mine.text)
  return true
end

---------------------------------------------------------------- hooks
local function mine(merchant)                                   -- a letter to the player at this computer, and he can see lines.  At a shared computer the original does it all
  return merchant == session.local_merchant and not mod.game.hot_seat() and mem.read_ptr(screen) ~= nil and mod.sym.get('g_town_view') ~= nil
end
local LINE = { 8, 16, 32 }                                      -- the bits of the settings that ask for a line

local hooks = {}
local function announce_pre(c)                                  -- the game makes sound and line for a letter
  local to, rec = bit.band(c.args[1], 0xffff), c.args[2]
  local kind = mem.read_u8(KIND + rec.code)
  if not LINE[kind] or not mine(to) then return end
  local m = world.merchants[to]
  local on = bit.band(m.f_26, LINE[kind]) ~= 0
  if on and GOOD[rec.code] and cfg.get('together') then
    if count(kind, name(rec)) then c.blocked = true else c.first, c.before = kind, #lines() end
  elseif not on and MATTERS[rec.code] and cfg.get('important') then
    c.settings = m.f_26
    m.f_26 = bit.bor(m.f_26, LINE[kind])
  end
end
local function announce_post(c)
  if c.settings then world.merchants[bit.band(c.args[1], 0xffff)].f_26 = c.settings end
  if c.first then
    local all, what = lines(), name(c.args[2])
    local last = all[#all]
    if last and last.text == label(c.first, what) then shown[c.first] = { text = last.text, { name = what, n = 1 } } end
  end
end
local function post_pre(c)                                      -- "delete immediately" throws a letter away before it is announced
  local to, rec = c.args[2], c.args[3]
  local kind = mem.read_u8(KIND + rec.code)
  if LINE[kind] and MATTERS[rec.code] and mine(to) and world.merchants[to].ai_flags == 0 and world.merchants[to].f_38[kind - 1] == 5 then
    line(label(kind, name(rec) .. ' (not kept: letter settings)'))
  end
end

local PIRATES = set(20)
local NEWS = set(7, 8, 9, 17, 18, 19, 20, 23, 24)               -- America, transhipment place, feast, famine, plague, fire, pirates, blockade, Indian village
local STOPS = set(17, 18, 19, 23)                               -- these end the fast forward all the same: your home town or your trade may need you
local VIDEOS, MODE = 0x26, 0x0d                                  -- the option "event videos": 1 = windows with films, else a line for each
local VISIBLE, FILM, WAITS = 0x48, 0x380, 0x3ea                 -- in the window: it is shown, its film runs, this event found another window open
local function window_pre(c)
  local which = cfg.get('windows') == 'news' and NEWS or PIRATES
  local at = mem.read_u32(options) + VIDEOS
  if not which[c.args[2]] or mem.read_u8(at) ~= 1 then return end
  c.videos = at
  mem.write_u8(at, 0)
  if not STOPS[c.args[2]] then                                  -- only in single games (3 and up) such news end the fast forward; for this one call it is none
    c.mode = mem.read_u8(at - VIDEOS + MODE)
    if c.mode >= 3 then mem.write_u8(at - VIDEOS + MODE, 0) end
  end
  local w = mem.addr(c.args[1])
  if mem.read_u8(w + WAITS) ~= 0 and mem.read_u8(w + VISIBLE) ~= 0 then       -- the film of an earlier event is on: the game would close it, taking it for this one's
    c.window, c.film = w, mem.read_u8(w + FILM)
    mem.write_u8(w + VISIBLE, 0)
  end
end
local function window_post(c)
  if c.videos then mem.write_u8(c.videos, 1) end
  if c.mode then mem.write_u8(c.videos - VIDEOS + MODE, c.mode) end
  if c.window then mem.write_u8(c.window + VISIBLE, 1) mem.write_u8(c.window + FILM, c.film) end
end

local function want(key, on, make)
  if on and not hooks[key] then hooks[key] = make() elseif not on and hooks[key] then mod.hook.remove(hooks[key]) hooks[key] = nil end
end
local function setup()
  local windows, together, important = cfg.get('windows'), cfg.get('together'), cfg.get('important')
  want('windows', windows ~= 'original', function()
    return mod.hook.typed('ui_event_window_start', 'void __thiscall (void *this, int32_t event, uint32_t a, uint32_t b, char *title, char *text)', { pre = window_pre, post = window_post })
  end)
  want('announce', together or important, function() return mod.hook.typed('chron_announce', { pre = announce_pre, post = announce_post }) end)
  want('post', important, function() return mod.hook.typed('chron_post_to', 'char __thiscall (chronicle_t *this, int32_t merchant, chronicle_rec_t *letter)', { pre = post_pre }) end)
end
setup()
cfg.on_change(setup)

mod.on_frame(function()                                         -- in the fast forward the lines are not on the screen, but their time runs out: hold it until the end
  if session.speed_mode ~= 1 or not cfg.get('important') then return end
  local s, now = mem.read_u32(screen), mod.sym.get('g_now_ms')
  for i = 0, mem.read_u8(s + COUNT) - 1 do mem.write_u32(s + UNTIL + 4 * i, now + STAY) end
end)
