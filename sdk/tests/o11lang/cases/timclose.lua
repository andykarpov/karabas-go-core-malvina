-- О11.4: таймер закрыл последнее окно — другие таймеры того же прохода не зовутся (рисовали бы в закрытый холст)
local mv = require "mv"
local win = mv.window{ title = "Т", w = 20, h = 10 }
local c = win:canvas{ x = 0, y = 0, w = 20, h = 10 }
mv.after(50, function() print("close") win:close() end)
mv.every(50, function() c:cls(0) end)
mv.run()
print("run ended")
