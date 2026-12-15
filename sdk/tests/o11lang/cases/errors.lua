-- О11.3: ошибка в обработчике останавливает программу с текстом и строкой (окна закрываются с состоянием Lua);
-- второй require (loaded забыт) — новая таблица того же состояния: обработчики остаются
local mv = require "mv"
print("same module", require "mv" == mv)
local win = mv.window{ title = "Ошибка", w = 50, h = 50 }
local b = win:button{ x = 0, y = 0, w = 10, text = "b" }
function b:on_press() print("pressed") end
package.loaded.mv = nil
local mv2 = require "mv"
print("again", mv2 ~= mv, b.on_press ~= nil)
function win:on_close() print("close asked") mv2.quit() return false end
mv2.run()
function b:on_press() local t = nil; return t.x end
mv.run()
print("not here")
