#!/bin/bash
# О73: test/run.sh <disk.img> <loader.rom> (make -C src/web test); no network, ~1 min
#   1 fast_render = video_render: 150 made-up frames, a real run, the tech demo   2 the frame of the page's machine = malvina-emu's
#   3 the same machine with every piece of the disk coming late   4 a file put on the card: fat.mjs   5 the MIDI synth: synth.c
#   6 the page in browsers: browser.mjs (WEB_ONLY=page: this alone)
set -e
IMG=$1 ROM=$2
W=$(cd "$(dirname "$0")/.." && pwd); R=$(cd "$W/../.." && pwd); E=$R/src/emu; B=$R/build/web; T=$B/test
mkdir -p "$T"
if [ "$WEB_ONLY" != page ]; then
	make -s -C "$E"; make -s -C "$E" win
	O=(); for o in main_win gdb machine gpu snd net esp8266 zifi32 usbnet m68kcpu m68kops m68kdasm softfloat; do O+=("$E/build/$o.o"); done
	gcc -O2 -Wall -Wextra -I"$E" -I"$E/musashi" -I"$E/build" -o "$T/cmpwin" "$W/test/cmpwin.c" "$W/render.c" "${O[@]}" -lpng -lm
	cp "$IMG" "$T/d.img"; cp "$B/sd2.img" "$T/s.img"
	CMP_FUZZ=150 "$T/cmpwin" --rom "$ROM" --disk "$T/d.img" --sd2 "$T/s.img" --esp-faults 2 --window --frames 900 --quiet > "$T/cmp.txt" || { grep -a WRONG "$T/cmp.txt"; exit 1; }
	grep -aE "^(fuzz|render):" "$T/cmp.txt"
	if [ -f "$R/demo/build/malvdemo.mvx" ]; then "$T/cmpwin" --rom "$ROM" --load "$R/demo/build/malvdemo.mvx" --window --frames 900 --quiet > "$T/cmp.txt" || { grep -a WRONG "$T/cmp.txt"; exit 1; }; grep -a ^render: "$T/cmp.txt"; fi
	RTC="2026-12-30 12:34:56" N=1500
	cp "$IMG" "$T/d.img"; cp "$B/sd2.img" "$T/s.img"
	"$E/build/malvina-emu" --rom "$ROM" --disk "$T/d.img" --sd2 "$T/s.img" --esp-faults 2 --rtc "$RTC" --frames $N --quiet --final-shot "$T/want.png" > /dev/null 2>&1
	for m in frame late; do
		node "$W/test/node.mjs" "$B/site" $m $N "$T/$m.ppm" "$RTC"
		python3 -I "$W/test/same.py" "$T/$m.ppm" "$T/want.png" "$m"
	done
	node "$W/test/fat.mjs" "$B/sd2.img" "$T"
	gcc -O2 -w -fsanitize=address -o "$T/synth" "$W/test/synth.c" -lm
	"$T/synth" "$B/gm" check
fi
node "$W/test/browser.mjs" "$B/site" "$T"
