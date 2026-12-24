-- everything a mod can call, each with what must come out
local ffi = require('ffi')
local fails, n = 0, 0
local function is(what, got, want)
  n = n + 1
  if got ~= want then fails = fails + 1 mod.log('FAIL', what, ': got', got, 'instead of', want) end
end
local function raises(what, f, ...) is(what .. ' raises', (pcall(f, ...)), false) end

-- mod.toml, settings (run.py has written speed = 99, mode = nonsense)
local s, order = mod.config.schema()
is('version', mod.version, '2.10.1'); is('name', mod.name, 'Checks # 1'); is('id', mod.id, 'checks'); is('edition', mod.edition, 'gog')
is('order', table.concat(order, ' '), 'speed on mode ratio'); is('label', s.ratio.label, 'It\'s "x"'); is('labels', s.mode.labels[2], 'Fast')
is('limit when read', mod.config.get('speed'), 10); is('a value that is none', mod.config.get('mode'), 'slow'); is('bool', mod.config.get('on'), true)
local seen
mod.config.on_change(function(k, v) seen = k .. '=' .. tostring(v) if k == 'speed' and v == 7 then mod.log('from the screen:', seen) end end)
is('set', mod.config.set('speed', 4.6), 5); is('on_change', seen, 'speed=5'); is('limit', mod.config.set('ratio', 7), 1)
is('bool set', mod.config.set('on', false), false); is('values', mod.config.set('mode', 'fast'), 'fast')
raises('a value outside the list', mod.config.set, 'mode', 'warp')

-- files
local fs = mod.fs
is('own file', fs.read('init.lua'):sub(1, 5), '-- ev'); is('own file, whole path', fs.read(mod.dir .. 'init.lua', 3, 4), 'ever')
is('write', fs.write('sub/deep/x.bin', 'a\0b'), true); is('read back', fs.read('sub\\deep\\x.bin'), 'a\0b'); is('size', fs.size(mod.data_dir .. 'sub/deep/x.bin'), 3)
is('is_dir', fs.is_dir('sub'), true); is('no file', fs.exists('nothing'), false); is('list', fs.list('sub')[1].name, 'deep')
is('outside', fs.read('../../settings.ini'), nil); is('outside, whole', fs.read('C:\\windows\\win.ini'), nil); is('outside, sly', fs.write(mod.dir .. '..\\x', ''), nil)
is('remove', fs.remove('sub/deep/x.bin'), true); is('join', fs.join('a\\', '/b', 'c'), 'a\\b\\c')

-- require: a file of the mod, once
is('require', require('part').answer, 42); is('require twice', require('part'), require('part')); raises('require nothing', require, 'nothing')
part_global = nil

-- memory
local mem, buf = mod.mem, ffi.new('uint8_t[16]')
is('write_u32', mem.write_u32(buf, 0xfedcba98), true); is('read_u32', mem.read_u32(buf), 0xfedcba98); is('read_i32', mem.read_i32(buf), 0xfedcba98 - 2^32)
is('u16', mem.read_u16(buf), 0xba98); is('i8', mem.read_i8(buf), -104); mem.write_f32(buf, 1.5); is('f32', mem.read_f32(buf), 1.5); mem.write_f64(buf, -0.1); is('f64', mem.read_f64(buf), -0.1)
for _, a in ipairs { 0, 4, 0xffffffff, 0x10, 0x80000000 } do is('bad read', mem.read_u32(a), nil) is('bad write', mem.write_u32(a, 1), false) is('bad text', mem.read_cstr(a), nil) is('bad bytes', mem.read_bytes(a, 100), nil) end
is('code is not data', mem.write_u8(mem.base() + 0x1000, 0), false); is('bytes', mem.write_bytes(buf, 'hey\0'), true); is('cstr', mem.read_cstr(buf), 'hey'); is('read_bytes', mem.read_bytes(buf, 4), 'hey\0')
is('scan', mem.scan('4d 5a ?? 00') , mem.scan('4D5A??00')); is('module', mem.module('kernel32.dll') ~= nil, true)

-- names and records of kb/
local va, t = mod.sym.fn('frame_limiter')
is('fn', va, 0x4bd180); is('fn without a type', t, nil); is('var is no fn', (mod.sym.fn('g_frame_count')), nil)
va, t = mod.sym.var('g_frame_count')
is('var', va, 0x6dccec); is('var type', t, 'uint32_t'); is('unknown', (mod.sym.var('nothing')), nil); is('name_at', mod.sym.name_at(0x4bd185), 'frame_limiter'); is('offset', select(2, mod.sym.name_at(0x4bd185)), 5)
is('find', #mod.sym.find('^frame_limiter$'), 1); is('ptr', mem.addr(mod.sym.ptr('g_game_world')), 0x6de4a0)
local count = 0
for name, field, offset, size in fs.read('layout.txt'):gmatch('(%S+)\t(%S+)\t(%S+)\t(%S+)\n') do      -- kb/layout.tsv, by run.py
  count = count + 1
  if field == '*' then is(name, ffi.sizeof(name), tonumber(size, 16)) else is(name .. '.' .. field, ffi.offsetof(name, (field:match('^[%w_]+'))), tonumber(offset, 16)) end
end
is('records', count > 2000, true)
for _, name in ipairs(mod.sym.find('')) do                                                              -- every type in the table is one
  local i = mod.sym.info(name)
  if i.type and i.kind == 'data' then if not pcall(mod.sym.ptr, name) then is(name, i.type, 'a type') end
  elseif i.type then if not pcall(mod.sym.call, name) then is(name, i.type, 'a type') end end
end

-- hooks
ffi.cdef [[ int t_twice(int); int __thiscall t_add(int *, int, int); double __stdcall t_half(float, double); void t_nothing(void); int __stdcall t_pops(int, int, int); int t_site(int); int t_site_pops(int);
  int t_nested(int); const char *t_name(void); void SetLastError(uint32_t); uint32_t GetLastError(void); ]]
local C, hook = ffi.C, mod.hook
local self = ffi.new('int[1]', 1000)
is('before', C.t_twice(4), 8)
local calls, e = 0
local h1 = hook.entry(C.t_twice, function(ctx) calls = calls + 1 e = ctx C.SetLastError(1) end)
local h2 = hook.entry(C.t_twice, function(ctx) calls = calls + 100 end)
C.SetLastError(77)
is('entry changes nothing', C.t_twice(4), 8); is('both see it', calls, 101); is('va', e.va, mem.addr(C.t_twice))
hook.remove(h2); C.t_twice(1); is('one removed', calls, 102)
local t1 = hook.typed(C.t_twice, 'int __cdecl (int)', { pre = function(c) c.args[1] = c.args[1] + 10 end })
is('argument', C.t_twice(4), 28); is('entry beside typed', calls, 103)
local t2 = hook.typed(C.t_twice, 'int __cdecl twice(int x)', { post = function(c) c.ret = c.ret + 1 end })
is('argument and result', C.t_twice(4), 29)
local t3 = hook.typed(C.t_twice, 'int __cdecl (int)', { pre = function(c) c.blocked = true c.ret = 5 end })
is('blocked', C.t_twice(4), 6); hook.remove(t3); is('and not any more', C.t_twice(4), 29)
local t4 = hook.typed(C.t_twice, 'int __cdecl (int)', { pre = function(c) c.args[1] = 'a word' end, post = function(c) c.ret = {} end })
is('nonsense from a mod', C.t_twice(4), 8 ); hook.remove(t4)
raises('another type', hook.typed, C.t_twice, 'void __cdecl (int, int)', { pre = print })
hook.typed(C.t_add, 'int __thiscall (int *self, int a, int b)', { pre = function(c) c.args[2] = c.args[2] * 2 end })
is('thiscall', C.t_add(self, 5, 1), 1009)
hook.typed(C.t_half, 'double __stdcall (float, double)', { post = function(c) c.ret = c.ret * 10 end })
is('floats', C.t_half(3, 1), 25)
local went = 0
hook.typed(C.t_nothing, 'void __cdecl (void)', { pre = function() went = went + 1 end, post = function() went = went + 1 end })
C.t_nothing(); is('void', went, 2)
hook.typed(C.t_nested, 'int __cdecl (int)', { post = function(c) c.ret = c.ret + 100 end })
is('nested calls go through once', C.t_nested(3), 103)
hook.typed(C.t_name, 'const char *__cdecl (void)', { post = function(c) c.ret = ffi.cast('const char *', 'a mod') end })
is('a pointer', ffi.string(C.t_name()), 'a mod')

-- one call
local sites = hook.calls_to(C.t_twice)
is('calls_to', #sites > 0, true)
local at
for _, a in ipairs(sites) do if a > mem.addr(C.t_site) and a < mem.addr(C.t_site) + 64 then at = a end end
local s1 = hook.callsite(at, { pre = function(r) mem.write_i32(r.esp, 50) end, post = function(r) r.eax = r.eax + 1 end })
is('call site', C.t_site(1), 122); is('others are not hit', C.t_twice(4), 29)
hook.remove(s1); is('call site removed', C.t_site(1), 25)
local s2 = hook.callsite(hook.calls_to(C.t_pops)[1], { pre = function(r) r.skip = true r.eax = 7 end })
for i = 1, 1000 do if C.t_site_pops(1) ~= 7 then is('a call that is skipped', C.t_site_pops(1), 7) break end end

-- coroutines across hooks: the hook runs while the coroutine is in the game, and after it slept
local co = coroutine.wrap(function() for i = 1, 3 do coroutine.yield(C.t_twice(i)) end end)
is('hook under a coroutine', co(), 23); is('main after it', C.t_twice(4), 29); is('again', co(), 25)
local depth = 0
local h5 = hook.entry(C.t_nothing, function() depth = depth + 1 local c = coroutine.wrap(function() coroutine.yield(C.t_add(self, 0, 0)) end) c() end)
coroutine.wrap(function() C.t_nothing() coroutine.yield() end)(); C.t_nothing(); is('a coroutine in a hook under a coroutine', depth, 2)
hook.typed(C.t_nothing, 'void __cdecl (void)', { pre = function() error('on purpose') end })
C.t_nothing(); C.t_nothing()

is('no game', mod.game.running(), false); is('no screen', mod.game.top(), nil); is('no notice', mod.ui.notice('x'), false)
raises('a window without content', mod.ui.window, { title = 'x' })
local win = mod.ui.window { title = 'x', content = function() error('asked without a game') end }
is('no window', win:open(), false); is('it is closed', win:is_open(), false)
is('a key', mod.input.key('W'), 87); is('a named key', mod.input.key('pause'), 19); is('key up', mod.input.down('f12'), false); raises('no such key', mod.input.key, 'any')
local pad = mod.input.gamepad(); is('a gamepad or none', pad == nil or pad.lx >= -1 and pad.lx <= 1 and type(pad.buttons) == 'number', true); is('its buttons', mod.input.XPAD.Y, 0x8000)
is('nothing is pressed in the background', mod.input.active() or not mod.input.press('f12'), true)

mod.main(function() mod.log('main at frame', mod.frame()) mod.main(function() mod.log('main again at frame', mod.frame()) end) end)
local f = 0
mod.on_frame(function() f = f + 1 if f == 100 then mod.log('a hundred frames') end end)
mod.log(fails == 0 and 'ALL RIGHT' or 'BROKEN', n, 'checks,', fails, 'failed')
