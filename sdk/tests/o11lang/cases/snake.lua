math.randomseed(7)   -- o11lang: the sketch as it is (docs/sketches/o11-lua/snake.lua), its food fixed
-- О11 эскиз 2: игра на холсте — клавиши, таймер, рисование, звук; окно меняет размер — поле растёт.
local mv = require "mv"

local win = mv.window{ title = "Змейка", w = 400, h = 300, resize = true }
win:menu("Игра", { "Заново|F2", "-", "Выход|Ctrl+Q" })
local field = win:canvas{ x = 0, y = 0, w = 400, h = 300, wide = true, tall = true }
field:focus()

local CELL, snake, dir, food = 10
local function new_game()
  snake, dir = { { x = 5, y = 5 } }, { x = 1, y = 0 }
  food = { x = math.random(0, field.w // CELL - 1), y = math.random(0, field.h // CELL - 1) }
end
local function draw()
  field:cls(0x203040)
  field:box(food.x * CELL, food.y * CELL, CELL - 1, CELL - 1, 0xE04040, true)
  for _, s in ipairs(snake) do field:box(s.x * CELL, s.y * CELL, CELL - 1, CELL - 1, 0x60D060, true) end
end

local turns = { UP = { 0, -1 }, DOWN = { 0, 1 }, LEFT = { -1, 0 }, RIGHT = { 1, 0 } }
function field:on_key(key)
  local t = turns[key]
  if t then dir = { x = t[1], y = t[2] } end
end
function win:on_menu(item)
  if item == "Заново" then new_game() else win:close() end
end

mv.every(120, function()                    -- таймер: шаг игры каждые 120 мс
  local head = { x = snake[1].x + dir.x, y = snake[1].y + dir.y }
  table.insert(snake, 1, head)
  if head.x == food.x and head.y == food.y then
    mv.beep(660, 30)
    food = { x = math.random(0, field.w // CELL - 1), y = math.random(0, field.h // CELL - 1) }
  else
    table.remove(snake)
  end
  draw()
end)

new_game()
mv.run()
