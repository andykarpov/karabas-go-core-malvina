-- О11.4 o11ui: обработчики и цикл на машине: что пришло — в /ram/ev.txt
local mv = require "mv"
local f = io.open("/ram/ev.txt", "w")
local win = mv.window{ title = "События", w = 300, h = 200 }
local c = win:check{ x = 4, y = 4, w = 80, text = "флажок" }
local l = win:list{ x = 4, y = 30, w = 100, h = 60, text = "а|б|в" }
local b = win:button{ x = 110, y = 8, w = 80, text = "Стоп" }
function c:on_change(v) f:write("check ", tostring(v), "\n") end
function l:on_change(v) f:write("list ", v, " ", l.text, "\n") end
function b:on_press() f:write("quit\n") mv.quit() end
mv.run()
repeat
  local e = mv.wait()
  f:write("wait ", e.kind, " ", tostring(e.source == b or e.source == win), "\n")
until e.kind == "closed"
win:close()
f:close()
