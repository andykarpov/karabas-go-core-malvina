-- О5.4 o5lua: the library lua in a program; each line "ok <what>" or "WRONG <what>: <got>"
local bad = 0
local function check(what, got, want)
  if got == want then print("ok " .. what)
  else bad = bad + 1; print("WRONG " .. what .. ": " .. tostring(got) .. " (want " .. tostring(want) .. ")") end
end
check("version", _VERSION, "Lua 5.4")
check("integers of 32 bits", math.maxinteger, 2147483647)
check("  wrap around", math.maxinteger + 1, math.mininteger)
check("floats double", 2^53 + 1 ~= 2^53, false)
check("  0.1 + 0.2", string.format("%.17g", 0.1 + 0.2), "0.30000000000000004")
check("integer division, modulo", 7 // 2 * 10 + -7 % 3, 32)
check("string.format", string.format("%5d|%-4s|%x|%.3f", 42, "ab", 255, math.pi), "   42|ab  |ff|3.142")
check("tostring of a float", tostring(10 / 4), "2.5")
check("string.rep, #", #string.rep("ab", 1000), 2000)
check("gsub with a pattern", (string.gsub("hello world", "o(%w)", "[%1]")), "hello w[r]ld")
check("utf8.len", utf8.len("привет"), 6)
check("utf8.char", utf8.char(1087, 1088), "пр")
local t = {}
for i = 1, 1000 do t[i] = (i * 7919) % 1000 end
table.sort(t)
check("table.sort 1000", t[1] .. " " .. t[500] .. " " .. t[1000], "0 499 999")
check("table.concat", table.concat({1, 2, 3}, ","), "1,2,3")
local co = coroutine.wrap(function(a) local b = coroutine.yield(a + 1); return b * 2 end)
check("coroutines", co(1) .. " " .. co(10), "2 20")
check("pcall of an error", select(2, pcall(error, "boom", 0)), "boom")
check("load", load("return 6 * 7")(), 42)
check("string.pack", string.unpack(">i4", string.pack(">i4", -2)), -2)
check("os.time > 2026", os.time() > 1767225600, true)
check("os.date", os.date("!%Y-%m-%d", 0), "1970-01-01")
check("os.clock", type(os.clock()), "number")
check("os.getenv of none", os.getenv("NO_SUCH_VAR"), nil)
check("os.setlocale C", os.setlocale("C"), "C")
check("  another: nil", os.setlocale("ru_RU"), nil)
check("os.execute(): a shell", os.execute(), true)
check("  a command", table.concat({tostring(os.execute("true"))}), "true")
do local ok, how, code = os.execute("exit 3"); check("  exit 3", tostring(ok) .. " " .. how .. " " .. code, "nil exit 3") end
do local f = io.popen("echo hi; echo there"); check("io.popen to read", f:read("a"), "hi\nthere\n"); check("  close: true", f:close(), true) end
do local f = io.popen("cat > /ram/pw", "w"); f:write("written"); f:close(); local g = io.open("/ram/pw"); check("io.popen to write", g:read("a"), "written"); g:close(); os.remove("/ram/pw") end
do local ok, how, code = io.popen("exit 5"):close(); check("  the code of its close", tostring(ok) .. " " .. how .. " " .. code, "nil exit 5") end
do local a, b = io.popen("for i in 1 2 3; do echo $i; done"), io.popen("echo two"); check("  two at once", b:read("l") .. a:read("a"), "two1\n2\n3\n"); a:close(); b:close() end
local n = os.tmpname()
check("os.tmpname in /ram", n:sub(1, 9), "/ram/lua_")
local f = assert(io.open(n, "w"))
f:write("line 1\n", 42, "\n")
f:close()
f = assert(io.open(n, "r"))
check("io: a file written and read", f:read("l") .. "|" .. f:read("n"), "line 1|42")
f:close()
check("os.rename", os.rename(n, n .. "x"), true)
check("os.remove", os.remove(n .. "x"), true)
check("  gone", io.open(n .. "x"), nil)
check("require from /disk/System/Lua", require("mvtest").twice(21), 42)
check("  package.path", package.path:sub(1, 22), "/disk/System/Lua/?.lua")
check("a C module: none", (pcall(require, "nosuch")), false)
check("collectgarbage count", collectgarbage("count") > 10, true)
print("SMOKE END " .. bad .. " WRONG")
