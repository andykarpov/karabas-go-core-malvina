-- О11.3: Ctrl+C в mv.run и в mv.wait — «interrupted!»; конец событий подмены — тоже Ctrl+C
local mv = require "mv"
local win = mv.window{ title = "Стоп", w = 50, h = 50 }
print(pcall(mv.run))
print(pcall(mv.wait))
mv.run()
