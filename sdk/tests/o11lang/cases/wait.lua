-- О11.3: цикл mv.wait (имена событий, поля), mv.wait(мс), таймеры every / after / stop внутри wait и run, mv.quit,
-- wait без окон: с таймером ждёт его, без него — ошибка
local mv = require "mv"
local function ev(e)
  if not e then print("nil") return end
  local k = {}
  for n in pairs(e) do k[#k + 1] = n end
  table.sort(k)
  for i, n in ipairs(k) do k[i] = n .. "=" .. tostring(e[n]) end
  print(table.concat(k, " "))
end
local win = mv.window{ title = "Цикл", w = 200, h = 100 }
local b = win:button{ x = 4, y = 4, w = 60, text = "Да" }
local l = win:list{ x = 4, y = 30, w = 100, h = 60, text = "а|б" }
local c = win:canvas{ x = 110, y = 4, w = 50, h = 50 }
win:menu("Файл", { "Новый", "-", "Выход|Ctrl+Q" })
local e = mv.wait(); ev(e); print(e.source == b)
ev(mv.wait())                       -- list changed
ev(mv.wait())                       -- context
ev(mv.wait())                       -- menu
ev(mv.wait())                       -- key
ev(mv.wait())                       -- mouse press
ev(mv.wait())                       -- resize (не resize-окно: всё равно событие)
ev(mv.wait(100))                    -- idle 300: timeout через 100
print("ticks", mv.ticks())
local n = 0
local t = mv.every(50, function() n = n + 1; print("tick", n, mv.ticks()) end)
mv.after(120, function() print("once", mv.ticks()) end)
ev(mv.wait(200))                    -- the rest of the idle: ticks, once
t:stop()
ev(mv.wait(100))                    -- no ticks
local t2
t2 = mv.every(30, function() n = n + 1; print("tick2", n); if n == 6 then t2:stop(); mv.quit() end end)
mv.run()                            -- idle 1000 ... quit at the 2nd tick2
print("run quit", n)
function b:on_press() print("quit by the button") mv.quit() end
mv.run()                            -- the rest of the idle, the button
print("after the button", win.title)
win:close()
local k = 0
local t3 = mv.every(20, function() k = k + 1 end)
mv.sleep(100)                       -- late by 5 periods: one call, not a burst
ev(mv.wait(10))
print("late timer", k)
t3:stop()
print(pcall(mv.wait, 10))           -- no windows, no timers: an error with a time too
mv.after(40, function() print("no windows, a timer", mv.ticks()) end)
ev(mv.wait())                       -- the timer only: then nothing: error
