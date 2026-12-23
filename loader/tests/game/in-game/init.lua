-- in the real game: hooks on functions that run at the start and in the main menu.  What must be in the log: loader/tests/README.md
local ffi, sym, mem, hook = require('ffi'), mod.sym, mod.mem, mod.hook
local n = { limiter = 0, ini = 0, site = 0, co = 0 }

-- a typed hook with the type from kb/: arguments and results of the reader of the ini files
local seen = {}
hook.typed('ini_read_int', {
  pre = function(c)
    n.ini = n.ini + 1
    c.key = ffi.string(c.args[2]) .. '.' .. ffi.string(c.args[3])
    if c.key == 'in-game.argument' then c.args[4] = 1234 end
  end,
  post = function(c)
    if #seen < 400 then seen[#seen + 1] = c.key .. '=' .. c.ret end
    if c.key == 'in-game.result' then c.ret = c.ret * 2 end
  end })
_G.in_game = { n = n, seen = seen }                          -- for the console

hook.entry('frame_limiter', function(c) n.limiter = n.limiter + 1 n.ret = c.ret end)
hook.typed('frame_limiter', 'uint32_t __cdecl (void)', { post = function(c) n.ms = c.ret end })
for _, a in ipairs(hook.calls_to('frame_limiter')) do hook.callsite(a, { post = function(r) n.site = n.site + 1 n.eax = r.eax end }) end

local first = true
mod.on_frame(function()
  if first then
    first = false
    -- calls into the game, from here and from a coroutine that sleeps in between, across the typed hook
    local read = sym.call('ini_read_int')
    local ini = ffi.new('uint8_t[64]')
    local function ask(key, def) return read(ini, 'in-game', key, def, 'no-such.ini') end
    mod.log('default', ask('plain', 7), 'argument', ask('argument', 7), 'result', ask('result', 7))
    local co = coroutine.wrap(function() for i = 1, 4 do n.co = n.co + ask('plain', i) coroutine.yield() end end)
    local left = 4
    mod.on_frame(function() if left > 0 then left = left - 1 co() if left == 0 then mod.log('coroutine', n.co) end end end)
  end
  if mod.frame() == 200 then
    mod.log('200 frames: limiter', n.limiter, 'site', n.site, 'same result', n.ms == n.eax, 'called from', string.format('%x', n.ret), sym.name_at(n.ret), 'ini', n.ini)
    mod.log('frame count of the game', sym.get('g_frame_count'), 'date', sym.ptr('g_game_world').year)
  end
end)
