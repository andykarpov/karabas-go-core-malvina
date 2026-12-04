#!/bin/bash
# О0 tlstest: picolibc as the OS will build it (shared libc): static data in TLS (one block per task,
# the kernel sets __tls on a switch), errno through a function of the OS (__mv_errno: vbcc programs
# have no TLS). Same source as the SDK (sdk/picolibc/build.sh fetches it); its own build / install dirs.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
SRC=$ROOT/build/sdk/picolibc-src
OUT=$ROOT/build/o0/picolibc-tls
BLD=$ROOT/build/o0/picolibc-tls-build
[ -d "$SRC" ] || "$ROOT/sdk/picolibc/build.sh"
OPTS="-Dmultilib=false -Dpicocrt=false -Dsemihost=false -Dtests=false -Dspecsdir=none
	-Dthread-local-storage=true -Dthread-local-storage-api=true -Dtls-model=local-exec
	-Derrno-function=__mv_errno -Dnewlib-global-errno=false
	-Dformat-default=double -Dio-long-long=true -Dio-float-exact=true
	-Dposix-console=false -Dwant-math-errno=false
	-Dsingle-thread=true -Dstdio-exit-flush=true"
if [ ! -f "$BLD/build.ninja" ]; then
	meson setup "$BLD" "$SRC" --cross-file "$ROOT/sdk/picolibc/cross-malvina.txt" --prefix "$OUT" --buildtype minsize $OPTS >/dev/null
else
	meson configure "$BLD" $OPTS >/dev/null
fi
nice -n 19 ninja -C "$BLD" -j 3 >/dev/null
ninja -C "$BLD" install >/dev/null
echo "picolibc (TLS) -> $OUT"
