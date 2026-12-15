-- О11.5: оконная программа молчит — Терминал (term --run, как из Файлов) не показан
local mv = require "mv"
local win = mv.window{ title = "Окно Lua", w = 200, h = 100 }
win:label{ x = 10, y = 10, w = 180, h = 20, text = "без Терминала" }
mv.run()
