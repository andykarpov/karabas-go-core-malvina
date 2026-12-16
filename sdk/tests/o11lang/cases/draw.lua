-- О11.3: методы холста (cls, pset, line, box с fill, circle, text, image, save), c.w / c.h, рост холста (tall)
local mv = require "mv"
local win = mv.window{ title = "Холст", w = 40, h = 20, resize = true }
local c = win:canvas{ x = 0, y = 0, w = 16, h = 8, tall = true }
c:cls(mv.rgb(0, 0, 255))
c:pset(0, 0, 0xFF0000)
c:line(1, 7, 15, 7, 0x00FF00)
c:box(2, 1, 5, 4, 0x000000)
c:box(9, 1, 5, 4, 0xFFFF00, true)
c:circle(14, 4, 1, mv.hsv(120, 100, 100))
c:text(0, 0, "Привет", 0, 16)
print(pcall(c.image, c, 0, 0, "нет.png"))
print(pcall(c.box, c, 0, 0, 1, 1, -5))
c:save("c.ppm")
print("size", c.w, c.h)
mv.wait(1)
print("size", c.w, c.h, win.w, win.h)
local f = io.open("c.ppm", "rb"); print("saved", f ~= nil); if f then f:close() end
