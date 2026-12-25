-- rows.lua: the places in the game's own windows that take a click without being a button: rows of lists, dots on a chart, sliders, text fields, the words of the title.
-- Runs once; returns function(mem, sym, ffi) -> { [address of a class's vtable] = function(view, x, y, w, h, add) }
--   view          its address, a live object of that class; x, y, w, h: its rectangle on the screen, in the game's pixels
--   add(x0, y0, x1, y1[, kind[, more]])    one clickable rectangle, on the screen; a click in its middle does it.  kind: 'row' (default), 'word', 'dot', 'field', or
--                 'slider' with { knob_x, knob_y, lo, hi, vertical }: the middle of the knob, and where that can go (x, or y of a vertical one)
-- A screen (title, load, campaign ..) is a view too, and not a child of anything: ask for the active screen itself, then for each of its children.  A child's place on
-- the picture is that of the screen + the offset in the list of children + its own.
-- Only what is there now is reported: scrolled lists, short lists, pages.  What each class does with the mouse, and those left out on purpose: docs/findings/ui-rows.md.
-- Only reads.  Fields of the view itself are read directly (it lives); whatever it points to goes through `mem`, which survives a wrong address.
return function(mem, sym, ffi)
  local I32, U16, S16, U8, F32 = ffi.typeof('const int32_t *'), ffi.typeof('const uint16_t *'), ffi.typeof('const int16_t *'), ffi.typeof('const uint8_t *'), ffi.typeof('const float *')
  local cast, floor, min, max = ffi.cast, math.floor, math.min, math.max
  local r32, r16, r8 = mem.read_i32, mem.read_u16, mem.read_u8
  local function va(name) return assert(sym.va(name), name) end
  local SCREEN = 356                                            -- size of ui_screen_t: the fields of a screen's class begin there
  local LINE = 0x6dcdd0 + 0x30                                  -- height of a line of font 1, the rows of many lists
  local WORLD, SCHED, SESSION, MENU, SHIPS = va('g_game_world'), va('g_sched'), va('g_session'), 0x6cbb94, va('g_ships')
  local GOODS = va('g_ui_autotrade')
  local world, session = sym.ptr('g_game_world'), sym.ptr('g_session')

  local function rows(add, x0, x1, y0, h, n, bottom)            -- n rows of h from y0, cut off at `bottom`
    if h <= 0 or x1 <= x0 then return end
    for k = 0, min(n, 100) - 1 do
      local a = y0 + k * h
      local b = min(a + h, bottom or a + h)
      if b > a then add(x0, a, x1, b) end
    end
  end

  local out = {}

  ---------------------------------------------------------------- the menus, 800x600
  -- the title: words that lie at a slant, found with a map of 800x600 bytes: which word is under a pixel (255 none)
  local WORDS = { { 235, 185, 157, 55 }, { 208, 211, 191, 68 }, { 180, 239, 246, 88 }, { 148, 268, 235, 87 }, { 115, 300, 238, 94 }, { 80, 334, 169, 77 }, { 41, 372, 165, 81 }, { 0, 412, 112, 68 } }
  local found, found_map                                       -- each word: the middle of its pixels, and as far around it as its rectangle allows
  local function words(map, stride)
    local t = {}
    for i, r in ipairs(WORDS) do
      local n, sx, sy = 0, 0, 0
      local x1, y0 = min(r[1] + r[3], 427), max(r[2], 187)
      for y = y0, min(r[2] + r[4], 600) - 1, 3 do
        local line = mem.read_bytes(map + y * stride + r[1], x1 - r[1])
        if not line then return end
        for x = 1, #line, 3 do if line:byte(x) == i - 1 then n = n + 1; sx = sx + r[1] + x - 1; sy = sy + y end end
      end
      if n > 0 then
        local cx, cy = floor(sx / n), floor(sy / n)
        local hw, hh = min(cx - r[1], x1 - cx), 14
        for d = 0, 30 do                                        -- the middle of the pixels may lie between two of them
          local at = nil
          for _, s in ipairs { d, -d } do if r8(map + (cy + s) * stride + cx) == i - 1 then at = cy + s break end end
          if at then cy = at break end
        end
        t[#t + 1] = { cx - hw, cy - hh, cx + hw, cy + hh }
      end
    end
    return t
  end
  out[0x66ccf8] = function(v, x, y, w, h, add)                  -- ui_title_screen
    local map = r32(v + 0x27c)
    if not map or map == 0 then return end
    if found_map ~= map or not found then found = words(map, cast(I32, v)[11]); found_map = map end
    for _, r in ipairs(found or {}) do add(x + r[1], y + r[2], x + r[3], y + r[4], 'word') end
  end

  -- a list with its rectangle in the screen's own fields; `f` = numbers of the fields: x0, y0, x1, y1, height of a row, number of the first one, how many there are
  local function screen_list(f)
    return function(v, x, y, w, h, add)
      local p = cast(I32, v + SCREEN)
      local x0, y0, x1, y1, step, first, n = p[f[1] / 4], p[f[2] / 4], p[f[3] / 4], p[f[4] / 4], p[f[5] / 4], p[f[6] / 4], p[f[7] / 4]
      if step > 0 then rows(add, x0, x1 + 1, y0, step, min(n - first, floor((y1 - y0 + 1) / step))) end
    end
  end
  out[0x66ce60] = screen_list { 2952, 2956, 2960, 2964, 2888, 2096, 2880 }      -- ui_campaign_screen
  out[0x670018] = screen_list { 2720, 2724, 2728, 2732, 2648, 2096, 2644 }      -- ui_tutorial_screen_a

  out[0x66d020] = function(v, x, y, w, h, add)                  -- ui_load_screen: load and save
    local p = cast(I32, v)
    local save = p[4536 / 4] ~= 0
    local n, first, most, step = p[4524 / 4], p[4292 / 4], save and p[4572 / 4] or p[4568 / 4], p[4560 / 4]
    rows(add, p[4576 / 4], p[4584 / 4] + 1, save and p[4596 / 4] or p[4580 / 4], step, min(n - first, most))
  end
  out[0x66d1d8] = function(v, x, y, w, h, add)                  -- ui_map_choice
    local p = cast(I32, v)
    rows(add, p[673], p[675] + 1, p[674], p[670], min(p[663] + 1 - p[637], p[672]))
  end
  out[0x66cb90] = function(v, x, y, w, h, add)                  -- ui_multiplayer_lobby: the traders of a saved game; one that another player has taken cannot be chosen
    local p, menu = cast(I32, v), r32(MENU)
    if not menu or menu == 0 then return end
    local n, first, step = min(p[510], p[387]), p[380], p[385]
    if n <= 0 or n > 64 or step <= 0 then return end
    local mine, own = r32(menu + 4 * 4908), -1
    if mine and mine > -1 and mine < 8 then
      local who = r32(menu + 4 * (mine + 117))
      for k = 0, min(r32(menu + 4 * 5529) or 0, 64) - 1 do if r32(menu + 4 * (5429 + k)) == who then own = k end end
    end
    for k = 0, n - 1 do
      local free, who = true, r32(menu + 4 * (5429 + first + k))
      for i = 0, 7 do if r32(menu + 4 * (117 + i)) == who and first + k ~= own then free = false end end
      if free then add(p[143] + 1, p[144] + k * step + 1, p[145], p[144] + (k + 1) * step) end
    end
  end
  out[0x66d390] = function(v, x, y, w, h, add)                  -- ui_menu_screens: the games found in the network
    local p = cast(I32, v + SCREEN)
    if p[19268 / 4] ~= 1 or p[19276 / 4] == 0 then return end
    local n = tonumber(session.f_4)
    rows(add, p[18208 / 4] + 1, p[18216 / 4], p[18212 / 4] + 1, p[18160 / 4], min(n - p[12188 / 4], 12))
  end

  ---------------------------------------------------------------- the parts every window may have
  local function field(v, x, y, w, h, add) if cast(U8, v)[0x41] ~= 0 then add(x, y, x + w, y + h, 'field') end end
  out[0x671890], out[0x66dbb8] = field, field                   -- ui_viper_edit and the one derived from it

  out[0x671c48] = function(v, x, y, w, h, add)                  -- ui_viper_slider: the volumes, and those on our own pages of the options
    local p = cast(I32, v)
    local half, lo, hi, now = floor(p[(580 + 0x2c) / 4] / 2), p[212], p[213], p[214]
    local at = cast(F32, v)[221]                                -- the middle of the knob, from the left; -1 until it has been drawn
    if at < 0 then at = half + (hi > lo and (now - lo) / (hi - lo) or 0) * (w - 2 * half) end
    add(x, y, x + w, y + h, 'slider', { knob_x = floor(x + at), knob_y = y + floor(h / 2), lo = x + half, hi = x + w - half, vertical = false })
  end
  out[0x66e120] = function(v, x, y, w, h, add)                  -- ui_scrollbar_p2: rope, two buttons and a seal; those three are children of the screen of their own
    local p = cast(I32, v)
    if cast(U8, v)[864] == 0 or p[868 / 4] <= p[880 / 4] then return end
    local kx, ky, kw, kh = p[(612 + 0x14) / 4], p[(612 + 0x18) / 4], p[(612 + 0x2c) / 4], p[(612 + 0x30) / 4]
    kx, ky = kx + x - p[5], ky + y - p[6]                        -- a screen that does not begin at 0, 0 (the lobby's list of traders) moves its children
    local top = y + p[(148 + 0x30) / 4]
    add(x, top, x + w, y + h - p[(380 + 0x30) / 4], 'slider',
      { knob_x = kx + floor(kw / 2), knob_y = ky + floor(kh / 2), lo = top + floor(kh / 2), hi = top + p[872 / 4] - kh + floor(kh / 2), vertical = true })
  end

  out[0x670430] = function(v, x, y, w, h, add)                  -- ui_anim_button: the coins (statistics) and the hourglass (chronicle) in the top bar; the roller of the side menu is one too, but nobody asks it
    if v ~= 0x6cbbc8 then add(x, y, x + w, y + h, 'button') end
  end

  out[0x66e950] = function(v, x, y, w, h, add)                  -- ui_scroll_button, one that can be dragged: the stops of a route; the seal of a scroll bar is one too, and the names of the goods in the
    if mem.read_u32(v - 612) == 0x66e120 then return end        -- route's list of goods: those only change places, a click does nothing
    local goods = r32(GOODS)
    local list = goods and goods ~= 0 and mem.read_bytes(goods + 1800, 80)
    if list then
      local q = cast('const uint32_t *', list)
      for i = 0, 19 do if q[i] == v then return end end
    end
    add(x, y, x + w, y + h, 'button')
  end

  ---------------------------------------------------------------- the side panel
  out[0x66f0a8] = function(v, x, y, w, h, add)                  -- ui_menu_info: the lists of news and letters
    local p, u = cast(I32, v), cast(U16, v)
    if cast(U8, v)[7524] == 0 or p[0x94 / 4] ~= 3 then return end
    local list, step, most, first = p[0xa0 / 4], u[97], u[100], u[103]
    if list == 0 or step == 0 then return end
    local y0, n = y + floor(r32(0x6cbd5c) / 2) + r32(0x6cbd54) + 2 * step, 0
    while n < most do                                           -- the list ends with a number 0xffff
      local id = r16(list + 20 * (first + n))
      if not id or id == 0xffff then break end
      n = n + 1
    end
    rows(add, x + u[94] + 10, x + u[96] - 9, y0, step, n, y + h)
  end

  local function table_of(p)                                    -- ui_table_t: left, top of the rows, width, height of a row, distance of two, number of rows
    return p[1], p[2] + (p[10] ~= -1 and p[12] or 0), p[13], p[4], p[4] + p[9], p[5]
  end
  out[0x66f358] = function(v, x, y, w, h, add)                  -- ui_menu_ship: the ships of a selection, the members of a convoy; in a battle the strip of the sails
    local p = cast(I32, v)
    if p[0x94 / 4] ~= 3 then return end
    local a = v + 0xac
    local q = cast(I32, a)
    local page = q[2]
    if page == q[3] or (page == q[5] or page == q[7]) and q[8] == q[12] then
      local left, top, wide, high, step, places = table_of(p + 3615)
      local n = min(places, p[43] - p[3893])
      for k = 0, min(n, 60) - 1 do add(x + left, y + top + k * step, x + left + wide, y + top + k * step + high) end
    elseif page == q[4] and q[8] == q[11] and q[14252 / 4] ~= 0 then
      local town = r32(0x6e51ac)
      local e = q[22392 / 4]
      if town and town ~= 0 and r32(town + ffi.offsetof('town_view_t', 'town')) >= world.town_count and (r32(e + 20) or 0) > 1 then
        local r = r32(e + 12)
        if not r or r == 0 then return end
        local x0, y0 = x + q[22368 / 4] + r32(r + 8), y + q[22372 / 4]
        local wide, high = r32(r + 24), r32(r + 28)
        local part = floor(wide / 4)
        if part > 0 then
          for k = 0, 4 do                                       -- five places, the first and the last half as wide
            if k ~= cast(U8, a)[22397] then add(max(x0, x0 + k * part - floor(part / 2)), y0, min(x0 + wide, x0 + k * part + floor(part / 2)), y0 + high, 'dot') end
          end
        end
      end
    end
  end

  ---------------------------------------------------------------- the parchment windows
  out[0x66ecf8] = function(v, x, y, w, h, add)                  -- ui_ship_list: a click on the name selects (Ctrl: adds); the arrow before it is a button and also goes there
    local p = cast(I32, v + 0x94)
    local list = p[2144 / 4]
    local size, status = ffi.sizeof('ship_t'), ffi.offsetof('ship_t', 'status')
    local ships = r32(SHIPS + ffi.offsetof('ships_t', 'ships'))
    if not ships or ships == 0 or list == 0 then return end
    local function part(tab, first, n, before)
      local left, top, wide, high, step, places = table_of(p + tab / 4)
      for k = 0, min(places, n - first, 60) - 1 do
        local s = r16(list + 2 * (before + first + k))
        s = s and r16(ships + s * size + status)
        if s and s ~= 12 and s ~= 13 and s ~= 14 and s ~= 19 then add(left, top + k * step, left + wide, top + k * step + high) end      -- being built, lost ..
      end
    end
    local own, others = p[2136 / 4], p[2140 / 4]
    if own > 0 then part(1956, p[992 / 4], own, 0) end
    if others > 0 then part(2016, p[1940 / 4], others, own) end
  end

  out[0x66ebc8] = function(v, x, y, w, h, add)                  -- ui_autoroute_file: the list that asks for a town, a good, a trader, goods in a town or a saved route
    local p, u = cast(I32, v), cast(U16, v)
    if p[51] == 0 then return end
    local kind, a, b, c, first, most, step = u[82], u[83], u[84], u[85], p[293], u[109], u[116]
    if step == 0 then return end
    local x0, x1, y0 = x + u[112], min(x + w, x + u[112] + u[114]), y + u[113]
    local function row(i) if i >= first and i < first + most then add(x0, y0 + (i - first) * step, x1, y0 + (i - first + 1) * step) end end
    if kind == 3 then                                           -- three parts with an empty line between them
      local at = 0
      for _, n in ipairs { a, b, c } do
        if n > 0 then for i = at, at + min(n, 100) - 1 do row(i) end at = at + n + 1 end
      end
    else
      for i = first, min(a, first + most) - 1 do row(i) end
      if p[49] ~= 0 and kind < 3 then row(a) end                -- "none"
    end
  end

  out[0x66ace0] = function(v, x, y, w, h, add)                  -- ui_convoy_create: private, public, the convoys that can be joined
    local p = cast(I32, v)
    if cast(U8, v)[0x94 + 4308] ~= 0 then return end            -- the list of towns is asked now
    rows(add, x + p[1352], x + p[1352] + p[1420], y + p[1353], r32(LINE), min(p[1356] - p[1348], p[1340]))
  end

  out[0x678e68] = function(v, x, y, w, h, add)                  -- ui_arsenal: the four kinds of guards, for the Lord Mayor
    if cast(U8, v)[0x38a] == 0 then return end
    rows(add, x + 21, x + 350, y + 121, 20, 4, y + 200)
  end

  local office_find = sym.call('office_find', 'void *__thiscall (void *, int, int, void *)')
  local function there(town, here)                              -- a debt is paid where it was made: here, or where the player has an office or a ship in port
    if town == here then return true end
    local me = tonumber(session.local_merchant)
    if office_find(cast('void *', WORLD), me, town, nil) ~= nil then return true end
    return nil
  end
  out[0x6790c8] = function(v, x, y, w, h, add)                  -- ui_bank
    local p, page = cast(I32, v), cast(I32, v)[0xfc8 / 4]
    if page < 0 or page > 4 then return end
    local x0, x1, top = x + 50, p[(1096 + 0x14) / 4] - 20, p[(1096 + 0x18) / 4] - 20
    local bottom = top + p[(1096 + 0x30) / 4] + 70
    local line = r32(LINE)
    local function part(y0, step, high, n) for k = 0, min(n, 20) - 1 do if y0 + k * step + high <= bottom then add(x0, y0 + k * step, x1, y0 + k * step + high) end end end
    if page == 0 then if p[0xfe4 / 4] < 3 then part(top, 70, 60, p[0xfd0 / 4]) end
    elseif page == 1 then
      local first, list = p[505], p[0xfe0 / 4]
      for k = 0, min(p[0xfe4 / 4] - first, 9) - 1 do
        local town = r8(list + 24 * (first + k) + 20)
        if town and there(town, p[0xfcc / 4]) then add(x0, top + 20 + k * line, x1, top + 20 + (k + 1) * line) end
      end
    elseif page == 2 then part(top + 20, 50, 40, p[0xfd0 / 4])
    else
      local first, list, n = p[742], page == 3 and p[0xfa0 / 4] or p[0xf9c / 4], page == 3 and p[0xfc4 / 4] or p[0xfc0 / 4]
      for k = 0, min(n - first, 3) - 1 do
        if (r8(list + 12 * (first + k) + 1) or 0) ~= 0 then add(x0, top + 20 + k * 48, x1, top + 20 + k * 48 + 32) end
      end
    end
  end

  out[0x679458] = function(v, x, y, w, h, add)                  -- ui_expedition: the known places on the chart (a click elsewhere on it chooses an unknown coast)
    local p, u, s = cast(I32, v + 0x94), cast(U8, v), cast(S16, v)
    local x0, y0 = x + p[9], y + p[9] + p[7]
    local x1 = x0 + (p[3856 / 4] ~= 0 and 400 or 200)
    for i = 0, 14 do
      local cx, cy = s[106 + 2 * i], s[107 + 2 * i]
      if u[300 + i] ~= 0 and cx >= x0 and cx < x1 and cy >= y0 and cy < y0 + 150 then add(cx - 4, cy - 4, cx + 4, cy + 4, 'dot') end
    end
  end

  out[0x6796b8] = function(v, x, y, w, h, add)                  -- ui_rival_office: the traders of the town
    local p = cast(I32, v + 0x94)
    if p[7768 / 4] ~= 0 then return end
    local n, first, list = cast(U16, v + 0x94)[7792 / 2], p[3452 / 4], p[7784 / 4]
    local size, controller = ffi.sizeof('merchant_t'), 8
    local all = r32(WORLD + ffi.offsetof('game_world_t', 'merchants'))
    local bottom = y + (n <= 15 and 100 + 15 * n or 370) + 1    -- 15 for each, though a row is 16 high
    for k = 0, min(n - first, 17) - 1 do
      local a, m = y + 100 + 16 * k, r16(list + 2 * (first + k) + 2)
      if m and a < bottom and r16(all + m * size + controller) == 0 then add(x + 80, a, x + 351, min(a + 16, bottom)) end       -- only another player can get an offer
    end
  end

  out[0x6797e8] = function(v, x, y, w, h, add)                  -- ui_guild: the trading centres on the chart of the Mediterranean
    if cast(U8, v)[0xd8] ~= 5 then return end
    local list = cast(I32, v)[0x54c / 4]
    if list == 0 then return end
    local x0, y0 = x + floor((w - 400) / 2), y + 100
    for i = 0, 14 do
      local e = list + 296 * i
      if (r32(e) or 0) ~= 0 then
        local cx, cy = x0 + mem.read_i16(e + 4), y0 + mem.read_i16(e + 6)
        add(cx - 6, cy - 6, cx + 6, cy + 6, 'dot')
      end
    end
  end

  out[0x679b78] = function(v, x, y, w, h, add)                  -- ui_tavern: the burglar's list of traders
    local p = cast(I32, v)
    if p[0x1bf4 / 4] ~= 7 then return end
    local q = p + 0x1c38 / 4
    local x0 = x + q[25]
    rows(add, x0 + 1, min(x0 + w - 30, x + w - 30), y + floor(h / 2) + 61, q[17], min(q[18] - p[(0x94 + 6884) / 4], 6))
  end

  local can_diet, can_motion = sym.call('sched_can_vote_diet', 'uint8_t __thiscall (void *)'), sym.call('sched_can_vote_motion', 'int16_t __thiscall (void *, uint16_t *, uint8_t *, int, int)')
  local which, may = ffi.new('uint16_t[2]'), ffi.new('uint8_t[4]')
  out[0x67a050] = function(v, x, y, w, h, add)                  -- ui_town_hall: a vote in the council chamber; the offences on the Alderman's page of meetings
    local page, u = cast(I32, v)[0x18e4 / 4], cast(U8, v)
    local y0, part = cast(U16, v)[0x1904 / 2], u[0x1908]
    if page == 4 then
      if part ~= 1 and part ~= 2 and part ~= 4 then return end
      local sched = cast('void *', SCHED)
      may[0] = 0
      can_motion(sched, which, may, u[0x18e8], session.local_merchant)
      if may[0] == 0 and can_diet(sched) == 0 then return end
      rows(add, x + 26, x + w - 25, y0 + 1, 16, part == 1 and 4 or 3)
    elseif page == 7 and part == 0 then rows(add, x + 26, x + w - 25, y0 + 1, 32, u[0x1966]) end
  end

  out[0x67a798] = function(v, x, y, w, h, add)                  -- ui_shipyard: contracts (all traders', only one's own can be chosen) and repairs
    local p = cast(I32, v)
    local page = p[0xc7c / 4]
    if page ~= 2 and page ~= 3 or cast(U8, v)[0xcde] ~= 0 then return end
    local first, list = max(p[0xcc4 / 4], 0), p[0xcd8 / 4]
    local size, merchant = ffi.sizeof('ship_t'), ffi.offsetof('ship_t', 'merchant')
    local ships, me = r32(SHIPS + ffi.offsetof('ships_t', 'ships')), tonumber(session.local_merchant)
    for k = 0, min(p[0xcc8 / 4] - first, 18) - 1 do
      local s = r16(list + 2 * (first + k))
      if s and (page == 3 or r8(ships + s * size + merchant) == me) then add(x + 50, y + 112 + 16 * k, x + 371, y + 128 + 16 * k) end
    end
  end

  return out
end
