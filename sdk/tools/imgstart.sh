#!/bin/bash
# О31: a system's image made one for the starter (os/start, os/sysslot.h): its /AUTORUN.MVX, the system, gets the release build
# ('MVRB' + 0 -> 'MVRB' + build: «О Malvina») and becomes /Malvina.mvx; the starter is /AUTORUN.MVX; /System/version.txt.
#   imgstart.sh <disk.img> <build, YYMMDDNN> [<version for people: else the kernel's, os/kernel/task.c>]
set -e
IMG=$1; BUILD=$2; SHOW=$3
SDK=$(cd "$(dirname "$0")/.." && pwd)
export MTOOLS_SKIP_CHECK=1
make -s -C "$SDK" "$(realpath "$SDK/../build/sdk")/start/start.mvx"
[ -n "$SHOW" ] || SHOW=$(python3 - "$SDK/os/kernel/task.c" <<'PY'
import re, sys
t = open(sys.argv[1], encoding='utf-8').read()
v, p = (int(re.search(r'^#define ' + n + r'\s+(\w+)', t, re.M)[1], 0) for n in ('K_VERSION', 'K_PATCH'))
print(f'{v >> 8}.{v & 255}' + (f'.{p}' if p else ''))
PY
)
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
mtype -i "$IMG" ::AUTORUN.MVX > "$T/k.mvx"
python3 - "$T/k.mvx" "$BUILD" <<'PY'
import struct, sys
p, b = sys.argv[1], int(sys.argv[2])
d = bytearray(open(p, 'rb').read())
tag = b'MVRB' + bytes(4)
if d.count(tag) != 1: sys.exit('imgstart: the release tag is not once in AUTORUN.MVX')
i = d.index(tag)
d[i + 4:i + 8] = struct.pack('>I', b)
open(p, 'wb').write(d)
PY
printf 'ver %d\nshow %s\n' "$BUILD" "$SHOW" > "$T/version.txt"
mdel -i "$IMG" ::AUTORUN.MVX
mcopy -i "$IMG" "$T/k.mvx" ::Malvina.mvx
mcopy -i "$IMG" "$SDK/../build/sdk/start/start.mvx" ::AUTORUN.MVX
mcopy -o -i "$IMG" "$T/version.txt" ::System/version.txt
