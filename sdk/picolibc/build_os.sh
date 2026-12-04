#!/bin/bash
# picolibc for Malvina OS (О2): the c library of the OS (one copy for all programs, an MVX2 library:
# sdk/os/libc). The SDK's source (build.sh fetches it) exported to its own tree with patches/*.patch
# applied (they change nothing without __MALVINA_OS), built with __MALVINA_OS defined:
#   static data in TLS (one block per task, os/libc/tp.S), errno through exec (__mv_errno: vbcc
#   programs have no TLS), stdin / stdout / stderr and the list of open FILEs per process (os/libc).
# -> build/sdk/picolibc-os (include/, lib/libc.a). Usage: sdk/picolibc/build_os.sh
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
SRC=$ROOT/build/sdk/picolibc-src
OSRC=$ROOT/build/sdk/picolibc-os-src
OUT=$ROOT/build/sdk/picolibc-os
BLD=$ROOT/build/sdk/picolibc-os-build
[ -d "$SRC/.git" ] || "$HERE/build.sh"
# the patched tree: made again when a patch changed (its sum is kept in the tree)
SUM=$(cat "$HERE"/patches/*.patch | sha1sum | cut -c1-40)
if [ "$(cat "$OSRC/.malvina-patches" 2>/dev/null)" != "$SUM" ]; then
	rm -rf -- "${OSRC:?}" "${BLD:?}"
	mkdir -p "$OSRC"
	git -C "$SRC" archive HEAD | tar -x -C "$OSRC"
	for p in "$HERE"/patches/*.patch; do patch -s -p1 -d "$OSRC" < "$p"; done
	echo "$SUM" > "$OSRC/.malvina-patches"
fi
mkdir -p "$BLD"
sed "s/'-nostdlib'/'-nostdlib', '-D__MALVINA_OS'/" "$HERE/cross-malvina.txt" > "$BLD/../picolibc-os-cross.txt"
OPTS="-Dmultilib=false -Dpicocrt=false -Dsemihost=false -Dtests=false -Dspecsdir=none
	-Dthread-local-storage=true -Dthread-local-storage-api=true -Dtls-model=local-exec
	-Derrno-function=__mv_errno -Dnewlib-global-errno=false
	-Dformat-default=double -Dio-long-long=true -Dio-float-exact=true
	-Dposix-console=false -Dwant-math-errno=false
	-Dsingle-thread=true -Dstdio-exit-flush=true"
if [ ! -f "$BLD/build.ninja" ]; then
	meson setup "$BLD" "$OSRC" --cross-file "$BLD/../picolibc-os-cross.txt" --prefix "$OUT" --buildtype minsize $OPTS >/dev/null
else
	meson configure "$BLD" $OPTS >/dev/null
fi
nice -n 19 ninja -C "$BLD" -j 3 > "$BLD/ninja.log" 2>&1 || { grep -E "error|FAILED" "$BLD/ninja.log" | head -20; exit 1; }
ninja -C "$BLD" install >/dev/null
touch "$OUT/lib/libc.a"                 # newer than the patches: make sees it done
echo "picolibc (Malvina OS) -> $OUT"
