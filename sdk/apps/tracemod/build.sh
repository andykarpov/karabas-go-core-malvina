#!/bin/bash
# О70.2: trace.elf from trace.c, by the ESP-IDF's compiler alone (xtensa-esp32s3-elf-gcc 15.2.0; found under ~/.espressif when not in PATH).
# trace.elf is kept in the repository: the SDK builds without that compiler. The same compiler gives the same bytes (tests/o70trace looks).
#   build.sh <out.elf>       exit 3: no such compiler here
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$(realpath -m "$1")
S=$HERE/../../third_party/samba-server-0f9e9f3
GCC=$(command -v xtensa-esp32s3-elf-gcc || ls "$HOME"/.espressif/tools/xtensa-esp-elf/*/xtensa-esp-elf/bin/xtensa-esp32s3-elf-gcc 2>/dev/null | tail -1)
[ -n "$GCC" ] && [ "$("$GCC" -dumpfullversion)" = 15.2.0 ] || { echo "tracemod: no xtensa-esp32s3-elf-gcc 15.2.0"; exit 3; }
P=${GCC%gcc}
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
cd "$HERE"
"$GCC" -Os -std=gnu11 -Wall -Wextra -Werror -mlongcalls -fPIC -fno-builtin -fno-jump-tables -fno-asynchronous-unwind-tables -c -o "$T/m.o" trace.c
# the firmware's calls by the numbers of their slots
sed -n 's/^SMB_SLOT(\([0-9]*\), \([a-z_A-Z0-9]*\))/\1 \2/p' "$S/elf/main/smb_host_slots.def" > "$T/slots"
max=0
for n in $("${P}nm" -u "$T/m.o" | sed 's/.* //'); do
	k=$(sed -n "s/^\([0-9]*\) $n\$/\1/p" "$T/slots")
	[ -n "$k" ] || { echo "tracemod: the firmware has no $n"; exit 1; }
	printf '%s = 0x%08x;\n' "$n" $((0xf1000000 + 4 * k)) >> "$T/imports.ld"
	[ "$k" -le $max ] || max=$k
done
"$GCC" -nostdlib -fPIE -pie -Wl,-e,smb_module_entry -Wl,-T,"$S/tools/smb-module.ld" -Wl,"$T/imports.ld" "$T/m.o" -o "$T/m.elf"
for s in .interp .hash .dynsym .dynstr .got.loc .eh_frame .dynamic .got .comment .xtensa.info .xt.lit .xt.prop; do "${P}strip" -R $s "$T/m.elf"; done
python3 -c "import struct,sys; sys.stdout.buffer.write(b'SMBABI02' + struct.pack('<HHII', 1, int($max + 1 > 58), $max + 1, 0))" > "$T/meta"
"${P}objcopy" --add-section .smbmeta="$T/meta" "$T/m.elf"
python3 "$HERE/check.py" "$T/m.elf" $((max + 1))
cp "$T/m.elf" "$OUT"
