-- О11.3: каждый обработчик с его значениями (docs/LUA.md 3), on_close с false и без обработчика, w / h окна и
-- растущего элемента после on_resize
local mv = require "mv"
local win = mv.window{ title = "Все", w = 300, h = 200, resize = true }
win:menu("Файл", { "Открыть…|Ctrl+O", "-", "Выход|Ctrl+Q" })
local chk = win:check{ x = 4, y = 4, w = 80, text = "флажок" }                    -- 1
local lst = win:list{ x = 4, y = 30, w = 100, h = 60, text = "а|б|в", wide = true, tall = true }   -- 2
local fld = win:field{ x = 110, y = 4, w = 100, text = "имя" }                    -- 3
local tbl = win:table{ x = 110, y = 30, w = 180, h = 60 }                          -- 4
tbl:column("Имя", 100); tbl:column("Размер", 0, true)
tbl:add("a.txt\t12"); tbl:add("b.txt\t7")
local sld = win:slider{ x = 4, y = 100, w = 100, value = 5, min = 0, max = 10 }    -- 5
local cv = win:canvas{ x = 110, y = 100, w = 40, h = 20 }                          -- 6
local drp = win:drop{ x = 4, y = 130, w = 100, text = "x|y|z", value = 1 }         -- 7
local function show(...) local t = table.pack(...) for i = 1, t.n do t[i] = tostring(t[i]) end print(table.concat(t, " ")) end
function chk:on_change(v) show("check", v, chk.value) end
function lst:on_change(v) show("list", v, lst.value, lst.text) end
function lst:on_enter(v) show("list enter", v) end
function lst:on_context(r, x, y) show("context", r, x, y) end
function fld:on_edit(t) show("edit", t) end
function fld:on_enter(t) show("field enter", t) end
function tbl:on_sort(c, down) show("sort", c, down) end
function tbl:on_change(v) show("table", v, tbl.rows[v]) end
function sld:on_change(v) show("slider", v, sld.value) end
function drp:on_change(v) show("drop", v, drp.text) end
function cv:on_press(x, y, b) show("press", x, y, b) end
function cv:on_drag(x, y) show("drag", x, y) end
function cv:on_release(x, y, b) show("release", x, y, b) end
function cv:on_key(k, m) show("key", k, m) end
function win:on_menu(t, n) show("menu", t, n) end
function win:on_resize(w, h) show("resize", w, h, win.w, win.h, lst.w, lst.h, cv.w, cv.h) end
local asked = 0
function win:on_close() asked = asked + 1; show("close asked", asked); if asked == 1 then return false end end
show("handler read", type(chk.on_change), lst.on_press)
mv.run()
show("run ended", tostring(win):match("^closed") ~= nil)
-- второе окно без on_close: закрывается само
local w2 = mv.window{ title = "Второе", w = 100, h = 50 }
mv.run()
show("second closed", tostring(w2))
