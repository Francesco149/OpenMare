local n = 0
mod.on_frame(function() n = n + 1 if n == 30 then while true do pcall(function() while true do end end) end end end)
