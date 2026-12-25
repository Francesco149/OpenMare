-- snap.lua: the pointer comes to rest on things.  When a stick or the touch pad has brought it close to a button and lets go, it glides the last bit; nothing happens
-- while it moves, and each thing pulls only once, until the pointer has been somewhere else: so it can always be put beside it.
local ui, input, game = mod.ui, mod.input, mod.game
local ms = mod.sym.ptr('g_frame_ms')
local REACH = { near = { ui = 12, map = 14 }, far = { ui = 26, map = 30 } }     -- pixels of the game round a thing
local REST, GLIDE = 70, 90                                      -- ms without a movement; ms of the last bit
local SKIP = { house = true, person = true, field = true, slider = true, wheel = true }
local x0, y0, still, spent, glide, last = nil, nil, 0, true, nil, nil
local snap = {}

local function pick(x, y, reach)
  local best, score, tx, ty
  for _, t in ipairs(ui.targets(game.running() and not game.window_open())) do
    if not SKIP[t.kind] then
      local px, py, d
      if t.place then
        local dx, dy = x - t.x, y - t.y
        local far = math.sqrt(dx * dx + dy * dy)
        d = far - t.r
        if d < reach.map then local k = far > 0 and math.min(1, t.r * 0.6 / far) or 0 px, py = t.x + dx * k, t.y + dy * k end
      else
        local w, h = t.x1 - t.x0, t.y1 - t.y0
        local mx, my = math.min(w * 0.3, 8), h * 0.3
        d = math.max(t.x0 - x, x - t.x1, t.y0 - y, y - t.y1)
        if d < reach.ui then px, py = math.max(t.x0 + mx, math.min(t.x1 - mx, x)), math.max(t.y0 + my, math.min(t.y1 - my, y)) end
      end
      if px and (not best or d < score) then best, score, tx, ty = t, d, px, py end
    end
  end
  return best, tx, ty, score
end
local function same(a, b) return a and b and a.view == b.view and a.kind == b.kind and math.abs(a.x - b.x) + math.abs(a.y - b.y) < 6 end

-- by_pad: what moves the pointer is a stick or a touch pad; free: a button held that says hands off
function snap.tick(strength, by_pad, free, held)
  local reach = REACH[strength]
  local x, y = input.pointer()
  if not x or not reach then glide = nil return end
  if glide then
    if math.abs(x - glide.x) + math.abs(y - glide.y) > 2.5 or free or held then glide = nil         -- the hand is stronger
    else
      glide.t = glide.t + ms[0]
      local k = math.min(1, glide.t / GLIDE)
      k = 1 - (1 - k) * (1 - k)
      glide.x, glide.y = glide.x0 + (glide.x1 - glide.x0) * k, glide.y0 + (glide.y1 - glide.y0) * k
      input.point(glide.x, glide.y)
      x, y = input.pointer()
      glide.x, glide.y = x, y
      if k >= 1 then glide = nil end
      x0, y0 = x, y
      return
    end
  end
  if last and math.max(last.x0 - x, x - last.x1, last.y0 - y, y - last.y1) > 40 then last = nil end       -- the pointer has been somewhere else
  if not x0 or math.abs(x - x0) + math.abs(y - y0) > 1.5 then x0, y0, still, spent = x, y, 0, false return end
  still = still + ms[0]
  if spent or still < REST or not by_pad or free or held then return end
  spent = true
  local t, tx, ty, d = pick(x, y, reach)
  if last and (not t or not same(t, last)) then last = nil end
  if not t or same(t, last) then return end
  last = t
  if math.abs(tx - x) + math.abs(ty - y) > 1 then glide = { t = 0, x0 = x, y0 = y, x1 = tx, y1 = ty, x = x, y = y } end
end
function snap.moved() x0, y0 = input.pointer() spent, glide = true, nil end        -- somebody else has put the pointer there: that is no movement of the hand
-- How fast the stick moves the pointer here: slower over small things, so that it does not run past them
function snap.brake(strength)
  local x, y = input.pointer()
  if not x or not REACH[strength] then return 1 end
  for _, t in ipairs(ui.targets()) do
    if t.y1 - t.y0 <= 48 and t.x1 - t.x0 <= 170 and x >= t.x0 and x < t.x1 and y >= t.y0 and y < t.y1 then return strength == 'far' and 0.45 or 0.65 end
  end
  return 1
end
return snap
