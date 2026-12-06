#!/bin/bash
# О5.4 (spec correction 56): Lua's sources as imported (sdk/lua, checked against SHA256SUMS) copied to a build
# directory with our luaconf.h: the ABI of the library lua first, then Lua's luaconf.h with one line changed,
# LUAI_MAXSTACK (it has no #ifndef; LUA_REGISTRYINDEX follows it). The library and the SDK use that file.
#   mkluaconf.sh <sdk/lua> <out dir>
set -e
LUA=$1; OUT=$2
(cd "$LUA" && sha256sum --quiet -c SHA256SUMS)
mkdir -p "$OUT"
cp "$LUA"/src/*.c "$LUA"/src/*.h "$OUT"/
{
	cat <<'EOT'
/* Malvina OS (spec correction 56): the ABI of the library lua, then Lua 5.4.9 luaconf.h with one line changed.
 * LUA_USE_C89: lua_Integer is long (32 bits), lua_Number double.
 * LUAI_MAXSTACK 20000 (Lua's 1000000 of 10-byte slots is more than the SRAM): a state's Lua stack at most
 * about 200 KB, a runaway recursion an error "stack overflow"; LUA_REGISTRYINDEX follows it. */
#ifndef LUA_USE_C89
#define LUA_USE_C89 1
#endif
EOT
	sed 's/^\(#define LUAI_MAXSTACK[[:space:]]*\)1000000$/\120000/' "$LUA"/src/luaconf.h
} > "$OUT"/luaconf.h
[ "$(grep -c '^#define LUAI_MAXSTACK' "$OUT"/luaconf.h)" = 2 ]
grep -q '^#define LUAI_MAXSTACK[[:space:]]*20000$' "$OUT"/luaconf.h
touch "$OUT"/.ok
