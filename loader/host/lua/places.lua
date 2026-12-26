-- places.lua: what a player can click in the town, in a sea battle and on the sea map, for a pointer that jumps from thing to thing.
-- places.town(add), .sea(add), .battle(add) call add(x, y, r, kind, name, own) for everything that is in view and not below a window, and return how many:
--   x, y   a point of the screen, in the game's pixels (ui_screen mouse_x, mouse_y), where a click hits this thing: the game's own tests have said so in this call
--   r      so far around it (up, down, left, right) it still does, at least 2, at most 20
--   kind   town:   'building' (public ones), 'own' (his houses and businesses), 'house' (those of others), 'ship' (his), 'foreign' (a ship), 'person' (says something; only with places.town(add, true))
--          sea:    'town', 'port' (the label beside a town that chooses his ships in its harbour), 'ship', 'convoy' (his), 'foreign' (ship or convoy), 'enemy' (pirates), 'hideout', 'fight' (a battle that is being fought), 'west' (the arrow to the Mediterranean, for the right button)
--          battle: 'ship', 'enemy'
--   name   what the game calls it, or nil
--   own    true: the player's; of a town: ships of his are there
-- Nothing at all while another screen, a film or a parchment window is there: the game does not listen to clicks beside a window.  Found and asked in display/places.c; docs/findings/map-targets.md says how the game decides.
local mem, sym, ffi, host = ...
ffi.cdef [[
  int __stdcall LoadStringA(void *module, unsigned id, char *to, int size);
  void *__stdcall GetModuleHandleA(const char *name);
]]
local SHIP, TOWN, PORT, HIDEOUT, FIGHT, SAIL, CONVOY, ENEMY, WEST = 1013, 2000, 2001, 2002, 2003, 2004, 2005, 2006, 2007      -- core/om.h
local TOOLTIPS, TOWN_NAMES = 30000, 0x6dda00
local user32, buffer = ffi.load('user32'), ffi.new('char[200]')
local ships = sym.ptr('g_ships')
local tooltip = {}
local function building(what)
  local t = tooltip[what]
  if t == nil then
    local n = user32.LoadStringA(ffi.C.GetModuleHandleA(nil), TOOLTIPS + what, buffer, 200)
    t = n > 0 and ffi.string(buffer, n) or false
    tooltip[what] = t
  end
  return t or nil
end
local function ship(id) return id >= 0 and id < ships.ship_count and ffi.string(ships.ships[id].name_text) or nil end
local function town(id) local p = mem.read_ptr(TOWN_NAMES + 4 * id) return p and p ~= 0 and mem.read_cstr(p) or nil end

local places = {}
function places.town(add, people)
  return host.places('town', function(x, y, r, what, id, own)
    if what == SHIP then add(x, y, r, own == 1 and 'ship' or 'foreign', ship(id), own == 1)
    elseif what >= 1000 then add(x, y, r, 'person', nil, false)
    else add(x, y, r, own == 1 and 'own' or (own == 2 or what == 42 or what == 80 or what == 81) and 'house' or 'building', building(what), own == 1) end
  end, people)
end
function places.battle(add)
  return host.places('battle', function(x, y, r, what, id, own) add(x, y, r, own == 1 and 'ship' or 'enemy', ship(id), own == 1) end)
end
local SEA = { [TOWN] = 'town', [PORT] = 'port', [HIDEOUT] = 'hideout', [FIGHT] = 'fight', [SAIL] = 'ship', [CONVOY] = 'convoy', [ENEMY] = 'enemy', [WEST] = 'west' }
function places.sea(add)
  return host.places('sea', function(x, y, r, what, id, own)
    local kind, name = SEA[what], nil
    if what == TOWN or what == PORT then name = town(id) elseif what >= SAIL and what ~= WEST then name = ship(id) end
    if (what == SAIL or what == CONVOY) and own ~= 1 then kind = 'foreign' end
    add(x, y, r, kind, name, own == 1)
  end)
end
return places
