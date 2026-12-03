#!/bin/bash
# picolibc for the Malvina SDK: fetch the pinned release (once), configure with meson, build, install into
# build/sdk/picolibc (include/, lib/libc.a, lib/libm.a). Usage: sdk/picolibc/build.sh
set -e
TAG=1.8.12
COMMIT=2ae376c                       # the commit of the tag, checked after the fetch
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
SRC=$ROOT/build/sdk/picolibc-src
OUT=$ROOT/build/sdk/picolibc
BLD=$ROOT/build/sdk/picolibc-build
if [ ! -d "$SRC/.git" ]; then
	git clone -q --depth 1 --branch $TAG https://github.com/picolibc/picolibc.git "$SRC"
fi
[ "$(git -C "$SRC" rev-parse --short=7 HEAD)" = $COMMIT ] || { echo "picolibc: $SRC is not $TAG ($COMMIT)"; exit 1; }
# stdio-exit-flush: exit() flushes the FILEs still open (a program that returns without fclose keeps its data)
OPTS="-Dmultilib=false -Dpicocrt=false -Dsemihost=false -Dtests=false -Dspecsdir=none
	-Dthread-local-storage=false -Dthread-local-storage-api=false
	-Dformat-default=double -Dio-long-long=true -Dio-float-exact=true
	-Dposix-console=false -Dwant-math-errno=false -Dnewlib-global-errno=true
	-Dsingle-thread=true -Dstdio-exit-flush=true"
if [ ! -f "$BLD/build.ninja" ]; then
	meson setup "$BLD" "$SRC" --cross-file "$HERE/cross-malvina.txt" --prefix "$OUT" --buildtype minsize $OPTS
else
	meson configure "$BLD" $OPTS >/dev/null        # options changed here since the setup
fi
nice -n 19 ninja -C "$BLD" -j 3
ninja -C "$BLD" install >/dev/null
echo "picolibc $TAG -> $OUT"
