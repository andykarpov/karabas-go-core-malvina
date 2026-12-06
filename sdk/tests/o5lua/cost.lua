-- О5.4 o5lua: costs (the plan's probe of 5.4.4: a loop of 100 000 1.8 s, fib(20) 1.6 s)
local function t(what, f)
  local c = os.clock(); local r = f(); print(string.format("cost: %s %.0f ms (%s)", what, (os.clock() - c) * 1000, tostring(r)))
end
t("a loop of 100 000 additions", function() local s = 0 for i = 1, 100000 do s = s + i end return s end)
local function fib(n) if n < 2 then return n end return fib(n - 1) + fib(n - 2) end
t("fib(20)", function() return fib(20) end)
t("200 math.sin", function() local s = 0 for i = 1, 200 do s = s + math.sin(i) end return string.format("%.4f", s) end)
t("5000 tostring into a table", function() local a = {} for i = 1, 5000 do a[i] = tostring(i) end return #a end)
print("COST END")
