-- О5.4 o5lua: as deep as Lua lets the C stack go (LUAI_MAXCCALLS 100): each must end with an error, not a crash
local function nest(n) return pcall(nest, n + 1) end
local r = { pcall(nest, 1) }
print("deep pcall: " .. tostring(r[1]))
local s = "return " .. string.rep("(", 300) .. "1" .. string.rep(")", 300)
local f, e = load(s)
print("deep expression: " .. (f and "loaded" or e:match("C stack overflow") or e:match("too many") or e))
local mt = {}
mt.__index = function(t, k) return setmetatable({}, mt)[k] end
print("deep __index: " .. tostring((pcall(function() return setmetatable({}, mt).x end))))
print("deep pattern: " .. tostring((pcall(string.find, string.rep("a", 300), string.rep("a?", 300) .. string.rep("a", 300)))))
print("deep gsub: " .. tostring((pcall(string.gsub, "x", "x", function() return (string.gsub("y", "y", function() error("z") end)) end))))
local function rs(n) if n == 0 then return 0 end return 1 + rs(n - 1) end
print("lua calls 10000 (no C stack): " .. rs(10000))
local t0 = os.clock()
while os.clock() - t0 < 0.5 do end
print("DEEP END")
