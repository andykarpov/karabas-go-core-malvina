#!/bin/bash
# Н1.1: netio.c on the emulator against its ESP8266 model; a TCP echo server on 127.0.0.1 (a free port). Seconds.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
B=${1:-$ROOT/build/n1net}
mkdir -p "$B"
PORT=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')
python3 -c '
import socket, sys
s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(("127.0.0.1", int(sys.argv[1]))); s.listen(1); s.settimeout(60)
c, _ = s.accept()
while True:
    d = c.recv(4096)
    if not d: break
    c.sendall(d)
' "$PORT" &
SRV=$!
trap 'kill $SRV 2>/dev/null || true' EXIT
CROSS=m68k-linux-gnu-
${CROSS}gcc -m68000 -O2 -ffreestanding -fno-pic -fomit-frame-pointer -DPORT="\"$PORT\"" -c -o "$B/netio.o" "$HERE/netio.c"
${CROSS}gcc -m68000 -nostdlib -static -T "$ROOT/sdk/ld/mvx.ld" -o "$B/netio.elf" "$B/netio.o" -L"$ROOT/build/sdk/lib" -lgcc 2>&1 | grep -v 'RWX\|build-id\|GNU-stack\|deprecated' || true
python3 "$ROOT/sdk/tools/mkmvx.py" "$B/netio.elf" "$B/netio.mvx" >/dev/null
sleep 0.2
timeout 60 "$ROOT/src/emu/build/malvina-emu" --load "$B/netio.mvx" --frames 3000 --quiet --esp-log "$B/at.log" 2>&1 | grep -v '^EMU' | tee "$B/out.txt"
grep -q "N1NET OK" "$B/out.txt"
