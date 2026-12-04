#!/bin/bash
# О1.1: the window draws the machine's frame (SDL dummy driver, read back from the renderer):
# window.mvx for 60 frames, the window's picture = the headless --final-shot.
set -e
R=$(cd "$(dirname "$0")/../.." && pwd)
O=$R/build/sdk/os
mkdir -p "$O"
make -s -C "$R/src/emu" all win
"$R/src/emu/build/malvina-emu" --load "$R/build/sdk/window.mvx" --frames 60 --no-eot --quiet --final-shot "$O/win_ref.png" >/dev/null
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=software MALVINA_WIN_SHOT="$O/win_shot.png" \
	"$R/src/emu/build/malvina-emu-win" --load "$R/build/sdk/window.mvx" --frames 60 --no-eot --quiet --window >/dev/null
python3 - "$O/win_ref.png" "$O/win_shot.png" <<'PY'
import sys, zlib, struct
def px(f):
    d = open(f, 'rb').read(); i = 8; idat = b''
    while i < len(d):
        n, t = struct.unpack('>I4s', d[i:i + 8]); c = d[i + 8:i + 8 + n]
        if t == b'IHDR': w, h, bd, ct = struct.unpack('>IIBB', c[:10])
        if t == b'IDAT': idat += c
        i += 12 + n
    return w, h, zlib.decompress(idat)
a, b = px(sys.argv[1]), px(sys.argv[2])
if a != b: print("wintest: the window's picture differs from the machine's frame (%dx%d vs %dx%d)" % (a[0], a[1], b[0], b[1])); sys.exit(1)
print("wintest: the window shows the machine's frame (%dx%d)" % (a[0], a[1]))
PY
