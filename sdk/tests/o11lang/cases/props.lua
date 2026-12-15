-- О11.3: свойства Lua (value с 1 и true/false, rows, text, min/max, enabled/visible, w/h), методы add/clear/focus,
-- page у вкладок, ошибки описаний и ручек
local mv = require "mv"
local function try(f, ...) local ok, m = pcall(f, ...) print(ok and "ok" or m) end
local win = mv.window{ title = "Свойства", w = 300, h = 200 }
print(win.title, win.w, win.h)
win.title = "Новое"
local ch = win:check{ x = 0, y = 0, w = 50, text = "ф", value = true }
print("check", ch.value)
ch.value = false; print("check", ch.value)
local r1 = win:radio{ x = 0, y = 20, w = 50, text = "р1" }
local r2 = win:radio{ x = 0, y = 40, w = 50, text = "р2", value = true }
print("radio", r1.value, r2.value)
local l = win:list{ x = 60, y = 0, w = 100, h = 80, multi = true }
print("list empty", l.value, #l.rows, l.text)
l:add("один"); l:add("два"); l:add("три")
l.value = 2
print("list", l.value, l.text, #l.rows, l.rows[3])
l.rows = { "x", "y" }
print("list rows", #l.rows, l.rows[1], l.value)
l:clear(); print("cleared", #l.rows, l.value)
local nb = win:number{ x = 170, y = 0, w = 60, value = 3, min = 1, max = 9 }
print("number", nb.value, nb.min, nb.max)
local pr = win:progress{ x = 170, y = 30, w = 100 }
print("progress max", pr.max)
try(function() pr.max = 50 end)
pr.value = 40
local tabs = win:tabs{ x = 0, y = 100, w = 300, h = 100, text = "Первая|Вторая", value = 2 }
print("tabs", tabs.value, tabs.text)
local p2 = win:label{ x = 10, y = 130, w = 100, text = "на второй", page = 2 }
local all = win:label{ x = 10, y = 160, w = 100, text = "на всех" }
p2.enabled = false; p2.visible = false
print("label", p2.enabled, p2.visible, p2.w, p2.h)
local d0 = win:drop{ x = 240, y = 0, w = 50, text = "a|b" }
local t0 = win:tabs{ x = 240, y = 30, w = 50, h = 20, text = "1|2" }
print("no value", d0.value, d0.text, t0.value)
l:focus()
print(type(l.add), type(l.clear), type(win.menu), type(win.canvas))
try(function() return l.cls end)
try(function() return l.column end)
-- ошибки
try(mv.window, { title = "x", w = 10 })
try(mv.window, { title = "x", w = 10, h = 10, size = 3 })
try(win.button, win, { x = 0, y = 0, w = 10, colour = 1 })
try(win.button, win, { x = "a" })
try(function() local w2 = mv.window{ title = "y", w = 10, h = 10 }; w2:label{ x = 0, y = 0, w = 5, page = 1 } end)
try(function() ch.on_change = 5 end)
try(function() ch.nothing = 5 end)
try(function() return ch.nothing end)
try(function() all:cls(0) end)
win:close()
try(function() return ch.value end)
try(function() ch.on_change = print end)
try(function() win:close() end)
try(function() return win.w end)
