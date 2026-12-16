-- О11.3: ошибка в таймере — так же
local mv = require "mv"
local win = mv.window{ title = "Таймер", w = 50, h = 50 }
mv.after(50, function() error("в таймере") end)
mv.run()
