#!/bin/bash
# О5.8 (correction 60): lua's slots follow os/lib/lua.lock - a function a newer Lua adds in the middle of lua.h
# gets a new slot at the end (the published ones unchanged, mklib.py takes it); a dropped one is refused.
#   luatable.sh <lua src dir>
set -e
SRC=$1
HERE=$(cd "$(dirname "$0")" && pwd)
TOOLS=$HERE/../../tools
LOCK=$HERE/../../os/lib/lua.lock
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
mkdir "$T/h"
cp "$SRC/lua.h" "$SRC/lauxlib.h" "$SRC/lualib.h" "$T/h/"
python3 "$TOOLS/luatable.py" "$T/h" "$T/now.def" --lock "$LOCK" > /dev/null
python3 "$TOOLS/mklib.py" "$T/now.def" "$T/o1" --lock "$LOCK" > /dev/null || { echo "luatable: the headers as they are do not match lua.lock"; exit 1; }
sed -i 's/^LUA_API void       (lua_close) (lua_State \*L);/&\nLUA_API int (lua_newone) (lua_State *L);/' "$T/h/lua.h"
grep -q lua_newone "$T/h/lua.h" || { echo "luatable: the test's edit of lua.h changed nothing"; exit 1; }
python3 "$TOOLS/luatable.py" "$T/h" "$T/add.def" --lock "$LOCK" > /dev/null
n=$(wc -l < "$LOCK")
grep -qx "$((n + 1)) = lua_newone" "$T/add.def" || { echo "luatable: a new function not at the end"; exit 1; }
python3 "$TOOLS/mklib.py" "$T/add.def" "$T/o2" --lock "$LOCK" > /dev/null || { echo "luatable: a new function refused by the lock"; exit 1; }
cp "$SRC/lua.h" "$T/h/lua.h"
sed -i '/^LUA_API void       (lua_close) (lua_State \*L);/d' "$T/h/lua.h"
if python3 "$TOOLS/luatable.py" "$T/h" "$T/gone.def" --lock "$LOCK" > /dev/null 2>&1; then echo "luatable: a dropped function passed"; exit 1; fi
echo "luatable: $n slots as lua.lock; a new function at the end, a dropped one refused"
