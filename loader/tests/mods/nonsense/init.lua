local h = mod.hook
local function refused(what, f, ...) local ok, r = pcall(f, ...) if ok and r then mod.log('FAIL', what, 'was taken') else mod.log('refused:', what, ok and '' or r) end end
local pre = { pre = function() end }
refused('entry at 0', h.entry, 0, print)
refused('entry in data', h.entry, mod.mem.base() + 4, print)
refused('entry in nowhere', h.entry, 0x7ffe0010, print)
refused('entry in the middle of a function', h.entry, (mod.mem.scan('55 57 56 53') or 0x4b8a40) + 1, print)
refused('entry of an unknown name', h.entry, 'no_such_function', print)
refused('typed with a bad type', h.typed, mod.mem.base() + 0x1000, 'int ((', pre)
refused('typed with an unknown type', h.typed, mod.mem.base() + 0x1000, 'int __cdecl (nosuch_t *)', pre)
refused('typed at 0', h.typed, 0, 'int __cdecl (int)', pre)
refused('call site that is none', h.callsite, mod.mem.base() + 0x1000, pre)
refused('no function', h.entry, mod.mem.base() + 0x1000, nil)
