-- O11 sketch 1: the Counter of O10 (counter.bas) in Lua. Lua's way: tables with named fields, methods with ":",
-- event handlers (on_press …) and mv.run(); below, the same loop as BASIC's (mv.wait), to compare.
local mv = require "mv"

local win  = mv.window{ title = "Counter", w = 320, h = 236, resize = true }
local lbl  = win:label { x = 16, y = 16, w = 288, text = "Pressed: 0" }
local who  = win:field { x = 16, y = 44, w = 200, hint = "your name" }
local loud = win:check { x = 224, y = 46, w = 80, text = "loud" }
local hist = win:list  { x = 16, y = 76, w = 288, h = 92, wide = true, tall = true }
local pic  = win:canvas{ x = 16, y = 176, w = 120, h = 44, bottom = true }
local ok   = win:button{ x = 144, y = 188, w = 76, text = "Press", default = true, bottom = true, right = true }
local quit = win:button{ x = 228, y = 188, w = 76, text = "Quit", cancel = true, bottom = true, right = true }

local n = 0
local function bars()                       -- the picture in its own place: n bars
  pic:cls(mv.rgb(240, 242, 246))
  for i = 0, math.min(n, 10) - 1 do
    pic:box(4 + i * 11, 40 - i * 3, 8, i * 3 + 2, mv.rgb(70, 110, 200))
  end
end
bars()

function ok:on_press()
  n = n + 1
  lbl.text = "Pressed: " .. n
  hist:add((who.text ~= "" and who.text or "someone") .. " pressed " .. n)
  if loud.value then mv.beep(880, 50) end
  bars()
end
function hist:on_enter(row) mv.msgbox("Row", hist.rows[row]) end
function quit:on_press() win:close() end

mv.run()                                    -- events while at least one window is open

--[[ The same without handlers: a loop, like WAIT EVENT in BASIC (the "loop" variant):
repeat
  local e = mv.wait()                       -- e.kind, e.source, e.value
  if e.source == ok and e.kind == "pressed" then ... end
until e.kind == "closed" or e.source == quit
]]
