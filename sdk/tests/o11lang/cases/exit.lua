-- О11.4: os.exit после mv.inkey возвращает терминалу прежний режим (os.exit минует __gc состояния)
local mv = require "mv"
print("key", "[" .. mv.inkey() .. "]")
os.exit(3)
