#!/bin/bash
# О24: the book's frame of the catalogue (docs/book/img/<lang>/catalog.png), the board's image with a card made here and
# the signed catalogue of build/store (tools/mkstore.sh) from a server of this PC. Look at it: not a test.
#   catalog.sh
set -e
R=$(cd "$(dirname "$0")/../../.." && pwd)
T=$(mktemp -d); P=
trap '[ -z "$P" ] || kill $P; rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
python3 -u -m http.server 0 --bind 127.0.0.1 -d "$R/build/store" > "$T/srv.txt" 2>/dev/null & P=$!
for _ in $(seq 100); do grep -q port "$T/srv.txt" && break; sleep 0.05; done
PORT=$(sed -n 's/.* port \([0-9]*\).*/\1/p' "$T/srv.txt")
printf 'server = http://127.0.0.1:%s\n' "$PORT" > "$T/catalog.cfg"
printf 'pin = /disk/Programs/Catalog.mvx\npin = /disk/Programs/Files.mvx\n' > "$T/dock.cfg"
printf '600 mouse -2000 -2000 0\n602 mouse 364 578 0\n610 mouse 0 0 1\n612 mouse 0 0 0\n640 mouse 420 -20 0\n2000 shot o.png\n' > "$T/s.txt"
for L in ru en; do
	cp "$R/build/o6board/malvina_o6demo.img" "$T/disk.img"
	rm -f "$T/sd2.img"; truncate -s 64M "$T/sd2.img"; mformat -F -i "$T/sd2.img" ::
	mmd -i "$T/sd2.img" ::malvina ::malvina/Settings
	mcopy -i "$T/sd2.img" "$T/catalog.cfg" "$T/dock.cfg" ::malvina/Settings
	[ $L = en ] || mcopy -n -i "$T/disk.img" ::System/Settings/locale.cfg "$T/locale.cfg"
	[ $L = en ] || mcopy -i "$T/sd2.img" "$T/locale.cfg" ::malvina/Settings
	(cd "$T" && timeout 100 "$R/src/emu/build/malvina-emu" --rom "$R/build/sdk/loader.rom" --disk disk.img --sd2 sd2.img --script s.txt --frames 2010 --quiet > out.txt 2>&1)
	python3 -c 'import sys; from PIL import Image
Image.open(sys.argv[1]).crop((80, 34, 720, 552)).save(sys.argv[2], optimize=True)' "$T/o.png" "$R/docs/book/img/$L/catalog.png"
done
