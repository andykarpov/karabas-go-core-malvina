#!/bin/bash
# sdk make check: every examples/<name> run in the emulator; its debug output must equal expect.txt.
# Optional files: args.txt (more emulator arguments; $DISK = a fresh 32 KB zero image, $FATDISK = a
# fresh empty FAT16 image of 32 MB), expect.sha256
# (sha256 of the final frame PNG), expect.midi (the MIDI bytes sent, one hex byte a line). The final frames are left in build/sdk/check/<name>.png.
set -u
SDK=$(cd "$(dirname "$0")/.." && pwd)
B=$SDK/../build/sdk
EMU=$SDK/../src/emu/build/malvina-emu
mkdir -p "$B/check"
fail=0
for d in "$SDK"/examples/*/; do
	e=$(basename "$d")
	DISK=$B/check/$e.img
	head -c 32768 /dev/zero > "$DISK"
	FATDISK=$B/check/$e.fat.img
	args=""
	if [ -f "$d/args.txt" ]; then
		grep -q FATDISK "$d/args.txt" && { rm -f "$FATDISK"; mkfs.fat -C -F 16 "$FATDISK" 32768 >/dev/null; }
		args=$(sed "s|\$FATDISK|$FATDISK|g; s|\$DISK|$DISK|g" "$d/args.txt")
	fi
	out=$(cd "$SDK" && timeout 120 "$EMU" --load "$B/$e.mvx" --frames 3000 --quiet --final-shot "$B/check/$e.png" \
		--midi "$B/check/$e.midi" --wav "$B/check/$e.wav" $args)
	ok=1
	[ "$out" = "$(cat "$d/expect.txt")" ] || { ok=0; echo "FAIL $e: output"; diff <(echo "$out") "$d/expect.txt" | head -20; }
	if [ -f "$d/expect.sha256" ]; then
		[ "$(sha256sum < "$B/check/$e.png" | cut -d' ' -f1)" = "$(cat "$d/expect.sha256")" ] || { ok=0; echo "FAIL $e: frame differs ($B/check/$e.png)"; }
	fi
	if [ -f "$d/expect.midi" ]; then
		cmp -s "$B/check/$e.midi" "$d/expect.midi" || { ok=0; echo "FAIL $e: MIDI bytes differ ($B/check/$e.midi)"; }
	fi
	[ $ok = 1 ] && echo "ok   $e" || fail=1
done
exit $fail
