#!/bin/bash
# disktest in the emulator: a sound machine gives no error; with -b the spoilt bit is found and named. Not in make check.
#   run.sh <build dir> <emulator>
set -e
B=$1; EMU=$2
HERE=$(cd "$(dirname "$0")" && pwd)
export MTOOLS_SKIP_CHECK=1
head -c 1000000 /dev/urandom > "$B/big.bin"
one() {   # $1 = options, $2 = the code wanted
	python3 -u "$HERE/dtsrv.py" 127.0.0.1 0 "$B/big.bin" once > "$B/srv.txt" & local srv=$!
	for i in $(seq 100); do [ -s "$B/srv.txt" ] && break; sleep 0.05; done
	local port; port=$(sed -n 's/^port \([0-9]*\);.*/\1/p' "$B/srv.txt")
	rm -f -- "$B/disk.img"; mkfs.fat -C -F 16 "$B/disk.img" 16384 > /dev/null
	echo "disktest $1 /disk/big.bin localhost $port" > "$B/args.txt"
	mcopy -i "$B/disk.img" "$B/disktest.mvx" "$B/big.bin" "$B/args.txt" ::
	timeout 300 "$EMU" --load "$B/dtmain.mvx" --disk "$B/disk.img" --frames 60000 --quiet --debug-fifo 8 > "$B/out.txt" 2>&1 || true
	kill $srv 2>/dev/null || true
	cat "$B/out.txt" "$B/srv.txt"
	grep -q "^DISKTEST CODE $2" "$B/out.txt" || { echo "disktest: FAILED"; exit 1; }
}
one "-n 3 -r 2" 0
one "-n 1 -r 1 -b" 1
grep -q "file 0044d2, .* sector byte 210" "$B/out.txt" && grep -q "closed: 1000000 bytes received, 0 wrong" "$B/srv.txt" || { echo "disktest: FAILED (-b)"; exit 1; }
echo "disktest: ok"
