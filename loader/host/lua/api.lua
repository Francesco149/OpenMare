-- api.lua: the `mod` table, mod.toml, and the start of the mods.  Runs once, with the C side's functions as `host`; returns start(early).
-- What it offers is described in loader/docs/mods.md.  Typed hooks, settings and the coroutine repair come from recettear-mod-loader and sotes-mod-loader.
local host = ...
local ffi = require('ffi')
local mem, off = host.mem, host.off
local fmt, U32 = string.format, ffi.typeof('uint32_t')

-- LuaJIT runs a callback (every typed hook) on the Lua thread that used the FFI last.  A coroutine that used it and then yielded would stay that one, and the
-- next hook would run on its sleeping stack.  So whoever resumes uses the FFI once afterwards.
do
  local int, create, resume = ffi.typeof('int'), coroutine.create, coroutine.resume
  local typeof = ffi.typeof
  local function back(...) typeof(int) return ... end
  local function check(ok, ...) if not ok then error((...), 0) end return ... end
  function coroutine.resume(...) return back(resume(...)) end
  function coroutine.wrap(f) local co = create(f) return function(...) return check(back(resume(co, ...))) end end
end

ffi.cdef(host.types)
ffi.cdef 'typedef struct { volatile int in_mod, serial, game; } om_host_watch;'
local W = ffi.cast('om_host_watch *', host.watch)

mem.set_addr(function(p) return tonumber(ffi.cast(U32, ffi.cast('void *', p))) end)
mem.set_addr = nil
function mem.addr(p) return type(p) == 'number' and p or tonumber(ffi.cast(U32, ffi.cast('void *', p))) end

---------------------------------------------------------------- mod.toml: tables, strings, numbers, booleans, arrays of them
local function toml(text)
  local doc, sections, line = {}, {}, 0
  local cur = doc
  local function bad(what) error(fmt('line %d: %s', line, what), 0) end
  local function value(s, i)                                    -- the value at i, and where it ends
    i = s:find('%S', i) or bad('a value is missing')
    local c = s:sub(i, i)
    if c == '"' then
      local out, k = {}, i + 1
      while true do
        local ch = s:sub(k, k)
        if ch == '' then bad('the text has no end') elseif ch == '"' then return table.concat(out), k + 1
        elseif ch == '\\' then
          k = k + 1; ch = s:sub(k, k)
          out[#out + 1] = ({ n = '\n', t = '\t', ['"'] = '"', ['\\'] = '\\' })[ch] or bad('\\' .. ch .. ' is not known')
        else out[#out + 1] = ch end
        k = k + 1
      end
    elseif c == "'" then
      local e = s:find("'", i + 1, true) or bad('the text has no end')
      return s:sub(i + 1, e - 1), e + 1
    elseif c == '[' then
      local t, k = {}, i + 1
      while true do
        k = s:find('[^%s,]', k) or bad('the list has no end')
        if s:sub(k, k) == ']' then return t, k + 1 end
        t[#t + 1], k = value(s, k)
      end
    end
    local w, e = s:match('^([^%s,%]#]+)()', i)
    if w == 'true' then return true, e elseif w == 'false' then return false, e end
    return tonumber((w or ''):gsub('_', ''), 10) or tonumber(w) or bad('not a value: ' .. tostring(w)), e
  end
  local pending
  for l in (text:gsub('^\239\187\191', '') .. '\n'):gmatch('(.-)\r?\n') do
    line = line + 1
    if pending then l = pending .. ' ' .. l; pending = nil end
    local sect = l:match('^%s*%[([^%[%]]+)%]%s*#?')
    if sect then
      cur = doc
      for part in sect:gmatch('[^.]+') do
        part = part:match('^%s*"?(.-)"?%s*$')
        if type(cur[part] or {}) ~= 'table' then bad(part .. ' is already a value') end
        cur[part] = cur[part] or {}; cur = cur[part]
      end
      sections[#sections + 1] = sect
    elseif l:find('%S') and not l:find('^%s*#') then
      local k, at = l:match('^%s*"?([%w_%-]+)"?%s*=()')
      if not k then bad('neither [section] nor key = value') end
      local open = l:match('^%s*%[', at) and select(2, l:gsub('%b""', ''):gsub('#.*', ''):gsub('%[', '')) > select(2, l:gsub('%b""', ''):gsub('#.*', ''):gsub('%]', ''))
      if open then pending = l:gsub('%b""', function(q) return (q:gsub('#', '\1')) end):gsub('#.*', ''):gsub('\1', '#')
      else
        local v, e = value(l, at)
        if not l:match('^%s*#', e) and l:match('%S', e) then bad('something follows the value') end
        cur[k] = v
      end
    end
  end
  if pending then bad('the list has no end') end
  return doc, sections
end

local function version(s) local t = {} for n in tostring(s):gmatch('%d+') do t[#t + 1] = tonumber(n) end return t end
local function compare(a, b)
  a, b = version(a), version(b)
  for i = 1, math.max(#a, #b) do local x, y = a[i] or 0, b[i] or 0 if x ~= y then return x < y and -1 or 1 end end
  return 0
end
local function satisfies(v, range)                              -- ">=1.2, <2", "1.2" = that or newer, "*"
  if range == '*' or range == '' then return true end
  for part in tostring(range):gmatch('[^,]+') do
    local op, w = part:match('^%s*([<>=]*)%s*([%d%.]+)%s*$')
    if not op then return false end
    local c = compare(v, w)
    if not ((op == '' or op == '>=') and c >= 0 or op == '>' and c > 0 or op == '<' and c < 0 or op == '<=' and c <= 0 or (op == '=' or op == '==') and c == 0) then return false end
  end
  return true
end

---------------------------------------------------------------- mod.config
local function make_config(m, id, doc, sections)
  local schema, order, watchers, cfg, last = doc.config or {}, {}, {}, {}, {}
  for _, s in ipairs(sections) do local k = s:match('^config%.(.+)$') if k then order[#order + 1] = k; schema[k].key = k end end
  local function fit(s, v)                                      -- as the declared type and inside its limits, or nil
    if s.type == 'bool' then
      if type(v) == 'string' then v = ({ on = true, yes = true, ['true'] = true, ['1'] = true, off = false, no = false, ['false'] = false, ['0'] = false })[v:lower()] end
      if type(v) == 'number' then v = v ~= 0 end
      if type(v) == 'boolean' then return v end
      return nil
    elseif s.type == 'int' or s.type == 'float' then
      v = tonumber(v)
      if not v or v ~= v then return nil end
      if s.type == 'int' then v = math.floor(v + 0.5) end
      if s.min and v < s.min then v = s.min end
      if s.max and v > s.max then v = s.max end
      return v
    end
    v = tostring(v)
    if s.values then for _, x in ipairs(s.values) do if tostring(x) == v then return x end end return nil end
    return v
  end
  for _, k in ipairs(order) do
    local s = schema[k]
    if not ({ bool = 1, int = 1, float = 1, string = 1 })[s.type] then error(fmt('[config.%s]: type must be bool, int, float or string', k), 0) end
    if s.default == nil then error(fmt('[config.%s]: no default', k), 0) end
    if fit(s, s.default) ~= s.default then error(fmt('[config.%s]: the default does not fit the type, the limits or the values', k), 0) end
  end
  function cfg.get(key)
    local s, raw = schema[key], host.get(id, key)
    if not s then return raw end
    if raw == nil then return s.default end
    local v = fit(s, raw)
    if v == nil then return s.default end
    return v
  end
  function cfg.set(key, value)
    local s = schema[key]
    if s then
      local v = fit(s, value)
      if v == nil then error(fmt('mod.config.set: %s cannot be %s', key, tostring(value)), 2) end
      value = v
    end
    local text = value == true and 'on' or value == false and 'off' or tostring(value)
    host.set(id, key, (text:gsub('%c', ' '):sub(1, 200)))
    return cfg.changed(key)
  end
  for _, k in ipairs(order) do last[k] = cfg.get(k) end
  function cfg.changed(key)                                     -- settings.ini has a new value, from set() or from the options screen
    local now = cfg.get(key)
    if now ~= last[key] then
      last[key] = now
      for _, f in ipairs(watchers) do host.call(m, 'mod.config.on_change', function() f(key, now) end) end
    end
    return now
  end
  function cfg.schema() return schema, order end
  function cfg.on_change(f) watchers[#watchers + 1] = f end
  return cfg
end

---------------------------------------------------------------- mod.sym
local function pointer_type(sig)                                -- "int __thiscall f(ship_t *this)", "int (void)" -> a pointer to such a function
  local head, args = sig:match('^%s*(.-)%s*(%b())%s*$')
  if not head then error('not the type of a function: ' .. sig, 0) end
  local ret, conv = head:match('^(.-)%s*(__%a+)%s*[%w_]*$')
  if conv then return fmt('%s (%s *)%s', ret, conv, args), ret end
  return fmt('%s (*)%s', head, args), head
end
-- Every parse of such a type takes a place in LuaJIT's table of types, for good, and that has 65,536: a mod that calls mod.sym.call in every frame filled it in
-- minutes, and then all mods failed one after the other.  So each type is made once.
local pointer_types = {}
local function pointer_ctype(sig)
  local t = pointer_types[sig]
  if not t then t = ffi.typeof((pointer_type(sig))) pointer_types[sig] = t end
  return t
end
local sym = {}
local function look(name, kind)
  local va, k, t = host.sym(name)
  if va and (not kind or k == kind) then return va, t ~= '' and not t:find('^this:') and t or nil, k, t:match('^this:(.*)') end
  return nil, fmt('no %s named %s in kb/names.tsv', kind == 'data' and 'variable' or kind == 'func' and 'function' or 'thing', tostring(name))
end
function sym.fn(name) local va, t = look(name, 'func') return va, t end
function sym.var(name) local va, t = look(name, 'data') return va, t end
function sym.va(name) return (look(name)) end
function sym.info(name)
  local va, t, k, this = look(name)
  if not va then return nil, t end
  return { name = name, va = va, kind = k, type = t, this = this or (t and k == 'func' and t:match('%(%s*([%w_]+)%s*%*%s*this')) }
end
function sym.name_at(va) return host.sym_at(va) end
function sym.find(pattern)
  local out, i = {}, 1
  while true do
    local n = host.sym_name(i)
    if not n then return out end
    if n:find(pattern) then out[#out + 1] = n end
    i = i + 1
  end
end
local ptr = {}
function sym.ptr(name)                                          -- a typed pointer to a variable
  local p = ptr[name]
  if p then return p end
  local va, t = look(name, 'data')
  if not va then error(t, 2) end
  if not t then error(name .. ': its type is not known', 2) end
  p = ffi.cast(ffi.typeof('$ *', ffi.typeof(t)), va)
  ptr[name] = p
  return p
end
function sym.get(name) return sym.ptr(name)[0] end
function sym.set(name, v) sym.ptr(name)[0] = v end
function sym.call(f, sig)                                       -- a function of the game, to be called
  local va, t = f, nil
  if type(f) == 'string' then va, t = look(f, 'func') if not va then error(t, 2) end end
  sig = sig or t
  if not sig then error(tostring(f) .. ': its type is not known, give one', 2) end
  return ffi.cast(pointer_ctype(sig), va)
end

---------------------------------------------------------------- mod.hook.typed: a chain of mods around one function
local typed, typed_id = {}, {}
local function count(rec)
  local n = 0
  for _, h in ipairs(rec.chain) do if not h.dead and not off[h.m] then n = n + 1 end end
  host.live(rec.handle, n)
end
local function guarded(h, f, ctx, what)                         -- one function of a mod, watched, its errors counted
  local was, game = W.in_mod, W.game
  W.in_mod = h.m + 1; W.serial = W.serial + 1; W.game = 0
  local ok, err = xpcall(f, debug.traceback, ctx)
  W.in_mod = was; W.serial = W.serial + 1; W.game = game
  if not ok then host.error(h.m, what, err) end
end
local function dispatcher(rec)
  local convert = rec.ret ~= 'void' and ffi.typeof(rec.ret)
  return function(...)
    if rec.busy then return rec.orig(...) end
    rec.busy = true
    local n, chain = select('#', ...), rec.chain
    local ctx = { args = { ... }, n = n, va = rec.va, blocked = false }
    for i = 1, #chain do
      local h = chain[i]
      if h.pre and not h.dead and not off[h.m] then
        guarded(h, h.pre, ctx, 'a hook (mod.hook.typed, pre)')
        if ctx.blocked then break end
      end
    end
    local ret
    if ctx.blocked then ret = ctx.ret
    else
      local ok, r
      W.game = W.game + 1
      ok, r = pcall(rec.orig, unpack(ctx.args, 1, n))
      if not ok then                                            -- a mod has put something into args that is no such value: nothing was called yet
        host.loader_log(fmt('hook at %x: wrong arguments from a mod (%s); the original ones are used', rec.va, tostring(r)))
        r = rec.orig(...)
      end
      W.game = W.game - 1
      ret = r
    end
    ctx.ret = ret
    for i = #chain, 1, -1 do
      local h = chain[i]
      if h.post and not h.dead and not off[h.m] then guarded(h, h.post, ctx, 'a hook (mod.hook.typed, post)') end
    end
    rec.busy = false
    if not convert then return end
    if ctx.ret ~= ret or ctx.blocked then                       -- an error in the conversion of the result would go through the game's own frames
      local ok = ctx.ret ~= nil and pcall(ffi.cast, convert, ctx.ret)
      if not ok then
        if ctx.ret ~= nil then host.loader_log(fmt('hook at %x: wrong result from a mod: %s', rec.va, tostring(ctx.ret))) end
        return ctx.blocked and ffi.cast(convert, 0) or ret
      end
    end
    return ctx.ret
  end
end
local function hook_typed(m, f, sig, spec)
  if type(sig) == 'table' then sig, spec = nil, sig end
  if type(spec) ~= 'table' or not (spec.pre or spec.post) then error('mod.hook.typed(function, type, { pre =, post = })', 3) end
  local va = f
  if type(f) == 'string' then
    local t
    va, t = look(f, 'func')
    if not va then error(t, 3) end
    sig = sig or t
  end
  if type(sig) ~= 'string' then error('mod.hook.typed: the type of this function is not known, give one', 3) end
  va = mem.addr(va)
  local ok, pt, ret = pcall(pointer_type, sig)
  local ok2, ct = pcall(ffi.typeof, pt)
  if not ok or not ok2 then error(fmt('mod.hook.typed: "%s": %s', sig, tostring(ok and ct or pt)), 3) end
  local shape = pt:match('^(.-%*)%)') .. select(2, pt:gsub(',', ',')) .. (pt:match('%(%s*void%s*%)$') or pt:match('%(%s*%)$') and '(void)' or '')      -- names of arguments do not count
  shape = shape:gsub('__cdecl', ''):gsub('%s', '')
  local rec = typed[va]
  if rec then
    if rec.shape ~= shape then error(fmt('mod.hook.typed: %x is already hooked with another type: %s', va, rec.sig), 3) end
  else
    rec = { va = va, sig = sig, shape = shape, ret = ret, chain = {}, busy = false }
    local ok3, cb = pcall(ffi.cast, ct, dispatcher(rec))
    if not ok3 then error(fmt('mod.hook.typed: "%s": %s', sig, tostring(cb)), 3) end
    local orig, handle = host.typed(m, va, tonumber(ffi.cast(U32, cb)))
    if not orig then cb:free() error(fmt('mod.hook.typed: no hook at %x (see the log)', va), 3) end
    rec.cb, rec.orig, rec.handle = cb, ffi.cast(ct, orig), handle
    typed[va] = rec
  end
  local h = { m = m, pre = spec.pre, post = spec.post, rec = rec }
  local chain = {}                                              -- a new list: a call that is going on keeps the one it has
  for _, x in ipairs(rec.chain) do if not x.dead then chain[#chain + 1] = x end end
  chain[#chain + 1] = h
  rec.chain = chain
  count(rec)
  local id = host.id()
  typed_id[id] = h
  return id
end

local make_game = assert(loadstring(host.game_lua, '=loader'))(host, mem, sym, hook_typed)
local make_window
make_window, host.window.targets = assert(loadstring(host.window_lua, '=loader'))(host, mem, sym)       -- targets: what can be clicked in a mod's window

---------------------------------------------------------------- the `mod` table
local function own(m, f) return function(...) return f(m, ...) end end
local function make_mod(m, id, dir, data, doc, sections)
  local info = doc.mod or {}
  local mod = {
    id = id, name = info.name or id, version = info.version or '0', dir = dir, data_dir = data,
    loader = 'OpenMare', loader_version = host.version, api_version = host.api, edition = host.edition:lower(),
    mem = mem, sym = sym, frame = host.frame, main = own(m, host.main), on_frame = own(m, host.on_frame),
  }
  function mod.log(...)
    local t = { ... }
    for i = 1, select('#', ...) do t[i] = tostring(t[i]) end
    host.log(m, table.concat(t, ' '))
  end
  mod.config = make_config(m, id, doc, sections)
  mod.game, mod.input, mod.ui = make_game(m, make_window(m, function() return mod.game.running() end))
  mod.hook = {
    entry = function(f, fn, opt) return host.entry(m, f, fn, opt and opt.anywhere) end,
    typed = function(f, sig, spec) return hook_typed(m, f, sig, spec) end,
    callsite = own(m, host.callsite),
    calls_to = host.calls_to,
    remove = function(h)
      local t = typed_id[h]
      if t then t.dead = true; typed_id[h] = nil; count(t.rec) elseif h then host.remove(h) end
    end,
  }
  local function size(p) return host.fs_size(m, p) end
  mod.fs = {
    exists = function(p) return size(p) ~= nil end, is_dir = function(p) return size(p) == false end, size = function(p) return size(p) or nil end,
    read = own(m, host.fs_read), write = own(m, host.fs_write), mkdir = own(m, host.fs_mkdir), remove = own(m, host.fs_remove),
    list = function(p)
      local t, err = host.fs_list(m, p or '')
      if not t then return nil, err end
      local out = {}
      for name, n in pairs(t) do out[#out + 1] = { name = name, dir = n == false, size = n or nil } end
      table.sort(out, function(a, b) return a.name:lower() < b.name:lower() end)
      return out
    end,
    join = function(...)
      local out = tostring((...))
      for i = 2, select('#', ...) do out = out:gsub('[\\/]+$', '') .. '\\' .. tostring((select(i, ...))):gsub('^[\\/]+', '') end
      return out
    end,
  }
  local env, loaded = { mod = mod }, {}
  setmetatable(env, { __index = _G })
  local function chunk(path)                                    -- a file of the mod, with its name in messages instead of the player's folders
    local text, err = host.fs_read(m, dir .. path)
    if not text then return nil, err end
    local f, e = loadstring(text, '@' .. id .. '/' .. path)
    if not f then return nil, e, true end
    return setfenv(f, env)
  end
  function env.require(name)                                    -- first name.lua in the mod's own folder
    if loaded[name] ~= nil then return loaded[name] end
    local f, err, broken = chunk(name:gsub('%.', '/') .. '.lua')
    if broken then error(err, 0) end
    if not f then return require(name) end
    local r = f(name)
    if r == nil then r = true end
    loaded[name] = r
    return r
  end
  host.keep(m, mod)
  return mod, env, chunk
end

---------------------------------------------------------------- the developers' console: mod number 0
do
  local m, dir, data = host.new_mod('dev', 'dev')
  local console, env = make_mod(m, 'dev', dir, data, {}, {})
  env.host = host                                               -- the console alone sees the loader's own primitives
  local function show(v, depth)
    if type(v) == 'string' then return depth > 0 and fmt('%q', v) or v end
    if type(v) ~= 'table' or depth > 4 then return tostring(v) end
    local keys, out = {}, {}
    for k in pairs(v) do keys[#keys + 1] = k end
    table.sort(keys, function(a, b) if type(a) == type(b) and (type(a) == 'number' or type(a) == 'string') then return a < b end return tostring(a) < tostring(b) end)
    for i, k in ipairs(keys) do
      if i > 200 then out[#out + 1] = fmt('... %d more', #keys - 200) break end
      out[#out + 1] = (k == i and '' or tostring(k) .. ' = ') .. show(v[k], depth + 1)
    end
    return '{ ' .. table.concat(out, ', ') .. ' }'
  end
  function console.run(code)                                    -- -> ok, text
    local f, err = loadstring('return ' .. code, '=console')
    if not f then f, err = loadstring(code, '=console') end
    if not f then return false, err end
    setfenv(f, env)
    local r = { xpcall(f, debug.traceback) }
    local n = table.maxn(r)
    if not r[1] then return false, tostring(r[2]) end
    local out = {}
    for i = 2, n do out[#out + 1] = show(r[i], 0) end
    return true, table.concat(out, '\t')
  end
end

---------------------------------------------------------------- the start
local RESERVED = {}
for w in ('dev display game input launcher loader mods picture sound ui window'):gmatch('%S+') do RESERVED[w] = true end
local function strings(v) return type(v) == 'table' and v or v and { v } or {} end

local seen = {}                                                 -- every folder in openmare\mods, also those that are off or broken
local function read_all()
  local by, list = {}, {}
  local folders = host.folders()
  table.sort(folders, function(a, b) return a:lower() < b:lower() end)
  for _, folder in ipairs(folders) do
    local note = { id = folder, info = {} }
    local function refuse(why) note.why = why host.loader_log(fmt('mod %s is not started: %s', folder, why)) end
    local ok, err = pcall(function()
      -- the number comes first, for the paths; the id of mod.toml can only repeat the folder's name
      if not folder:find('^[%w][%w_%-]*$') or #folder > 40 then return refuse('a folder\'s name may only have letters, digits, - and _') end
      if RESERVED[folder:lower()] then return refuse('the loader uses this name itself') end
      seen[#seen + 1] = note
      local m, dir, data = host.new_mod(folder, folder)
      local text = host.fs_read(m, dir .. 'mod.toml')
      local fine, doc, sections = pcall(toml, text or '')
      if fine and type(doc.mod) == 'table' then note.info = doc.mod end
      if not host.get_on('mods', folder, 1) then refuse('switched off in settings.ini') note.why = 'off' return end
      if not text then return refuse('no mod.toml') end
      if not fine then return refuse('mod.toml, ' .. tostring(doc)) end
      local info, need = doc.mod or {}, doc.loader or {}
      if info.id and info.id ~= folder then return refuse(fmt('its id is %s: the folder must have the same name', tostring(info.id))) end
      local api = tostring(need.api or host.api)
      if version(api)[1] ~= version(host.api)[1] or compare(api, host.api) > 0 then return refuse(fmt('it needs API %s, this loader has %s', api, host.api)) end
      if need.min_version and compare(need.min_version, host.version) > 0 then return refuse('it needs loader ' .. need.min_version) end
      if type(doc.config or {}) ~= 'table' then return refuse('[config] is not a table') end
      local made, mod, env, chunk = pcall(make_mod, m, folder, dir, data, doc, sections)
      if not made then return refuse('mod.toml, ' .. tostring(mod)) end
      by[folder] = { id = folder, m = m, mod = mod, env = env, chunk = chunk, dir = dir, doc = doc, info = info, early = need.start == 'early' }
      list[#list + 1] = by[folder]
    end)
    if not ok then refuse(tostring(err)) end
  end
  return by, list
end

local function order(by, list)
  local function drop(e, why) if by[e.id] then by[e.id] = nil for _, s in ipairs(seen) do if s.id == e.id then s.why = why end end host.loader_log(fmt('mod %s is not started: %s', e.id, why)) return true end end
  for _, e in ipairs(list) do
    for _, c in ipairs(strings(e.info.conflicts)) do if by[c] and by[e.id] then drop(e, 'it does not go together with ' .. c) end end
  end
  local again = true
  while again do                                                -- one that goes takes those with it that need it
    again = false
    for _, e in ipairs(list) do
      for id, range in pairs(e.doc.dependencies or {}) do
        if by[e.id] and not by[id] then again = drop(e, fmt('it needs the mod %s', id)) or again
        elseif by[e.id] and not satisfies(by[id].mod.version, range) then again = drop(e, fmt('it needs %s %s, there is %s', id, range, by[id].mod.version)) or again end
      end
    end
  end
  local after, out, state = {}, {}, {}
  for _, e in ipairs(list) do after[e.id] = {} end
  for _, e in ipairs(list) do
    for id in pairs(e.doc.dependencies or {}) do table.insert(after[e.id], id) end
    for _, id in ipairs(strings(e.info.load_after)) do table.insert(after[e.id], id) end
    for _, id in ipairs(strings(e.info.load_before)) do if after[id] then table.insert(after[id], e.id) end end
  end
  local function visit(id)
    if not by[id] or state[id] == 2 then return end
    if state[id] == 1 then host.loader_log('mods: the wishes for the order go round in a circle at ' .. id) return end
    state[id] = 1
    table.sort(after[id])
    for _, a in ipairs(after[id]) do visit(a) end
    state[id] = 2
    out[#out + 1] = by[id]
  end
  for _, e in ipairs(list) do visit(e.id) end
  return out
end

---------------------------------------------------------------- the pages of the options screen
local function text(v) return v ~= nil and tostring(v) or nil end
local function setting(e, s)                                    -- a [config.KEY] as a row, or nil: a free text, or a number without limits, cannot be set there
  local def = s.default
  local r = { m = e.m, label = s.label or s.key, help = s.description, section = e.id, key = s.key, restart = s.restart, unit = s.unit,
              def = def == true and 'on' or def == false and 'off' or tostring(def), changed = function() e.mod.config.changed(s.key) end }
  if s.type == 'bool' then r.kind = 'switch'
  elseif s.values then
    r.kind, r.values, r.names = 'choice', {}, {}
    for i, v in ipairs(s.values) do r.values[i] = tostring(v); r.names[i] = text((s.labels or {})[i]) or tostring(v) end
  elseif s.type ~= 'string' and s.min and s.max and s.max > s.min then
    r.min, r.max = s.min, s.max
    r.step = s.step or s.type == 'int' and math.max(1, math.floor((s.max - s.min) / 100)) or (s.max - s.min) / 20
    r.kind = (s.max - s.min) / r.step > 20 and 'slider' or 'number'
  else return nil end
  return r
end
local function pages(list, state)
  local rows = {}
  for _, e in ipairs(seen) do
    local about = e.info.description or ''
    if e.why and e.why ~= 'off' then about = 'Not started: ' .. e.why
    elseif state[e.id] == false then about = 'Not started because of an error: see openmare\\openmare.log.' end
    rows[#rows + 1] = { kind = 'switch', label = e.info.name or e.id, help = about ~= '' and about or fmt('Version %s', tostring(e.info.version or '?')),
                        section = 'mods', key = e.id, def = 'on', restart = true }
  end
  host.page('Mods', rows)
  for _, e in ipairs(list) do
    if state[e.id] then
      local schema, order = e.mod.config.schema()
      rows = {}
      for _, k in ipairs(order) do rows[#rows + 1] = setting(e, schema[k]) end
      host.page(e.mod.name, rows)
    end
  end
end

local all, good, state
return function(early)
  if early then
    local by, list = read_all()
    all, good, state = order(by, list), 0, {}
  end
  for _, e in ipairs(all) do
    if e.early == early then
      local missing
      for id in pairs(e.doc.dependencies or {}) do if state[id] == false then missing = id end end
      host.stage('the start of the mod ' .. e.id)
      local ok
      if missing then host.loader_log(fmt('mod %s is not started: %s, which it needs, has failed', e.id, missing))
      else
        ok = host.call(e.m, 'its start', function()
          local f, err, broken = e.chunk('init.lua')
          if broken then error(err, 0) end
          if f then f()
          elseif host.fs_size(e.m, e.dir .. e.id .. '.dll') then
            if not host.native(e.m, e.dir .. e.id .. '.dll') then error('the DLL did not start', 0) end
          else error('neither init.lua nor ' .. e.id .. '.dll', 0) end
        end)
        if not ok then host.switch_off(e.m, 'its start failed') end
      end
      state[e.id] = ok or false
      if ok then
        good = good + 1
        host.loader_log(fmt('mod %s %s started', e.id, e.mod.version))
      end
    end
  end
  if not early then
    pages(all, state)
    host.loader_log(fmt('mods: %d of %d started', good, #all))
  end
end
