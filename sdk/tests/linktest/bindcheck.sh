#!/bin/bash
# О0 linktest: bind.py must refuse what the loader refuses, and the test must catch a wrong binder.
#   a slot beyond the library / an empty (reserved) slot -> bind fails
#   a binder that drops the addend, or relocates absolute symbols -> linktest reports WRONG
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
LT=$1; CROSS=$2
HERE=$(cd "$(dirname "$0")" && pwd)
BIND="$HERE/../../tools/bind.py"
EMU="$HERE/../../../src/emu/build/malvina-emu"
T=$(mktemp -d)
trap 'rm -r -- "$T"' EXIT
bad() { echo "bindcheck: $1"; exit 1; }
sed 's/^demo_far 250 300$/demo_far 250 301/' "$LT/demo.imp" > "$T/far.imp"
python3 "$BIND" "$LT/prog.elf" "$LT/demo_lib.elf" "$T/far.imp" "$T/x.mvx" --base 0x10000 --cross "$CROSS" 2>/dev/null && bad "a slot beyond the library passed"
sed 's/^demo_far 250 300$/demo_far 250 8/' "$LT/demo.imp" > "$T/empty.imp"
python3 "$BIND" "$LT/prog.elf" "$LT/demo_lib.elf" "$T/empty.imp" "$T/x.mvx" --base 0x10000 --cross "$CROSS" 2>/dev/null && bad "an empty slot passed"
n=0
mutant() {   # $1 = what, $2 = sed expression, $3 = the file of tools/ it changes (bind.py, mvxelf.py)
	mkdir -p "$T/m"
	cp "$HERE/../../tools/bind.py" "$HERE/../../tools/mvxelf.py" "$T/m/"
	mut_gate "$HERE/../../tools/$3" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$HERE/../../tools/$3" > "$T/m/$3"
	cmp -s "$HERE/../../tools/$3" "$T/m/$3" && bad "mutation '$1' changed nothing"
	n=$((n + 1))
	python3 "$T/m/bind.py" "$LT/prog.elf" "$LT/demo_lib.elf" "$LT/demo.imp" "$T/x.mvx" --base 0x10000 --cross "$CROSS" >/dev/null 2>&1 || return 0
	"$EMU" --load "$T/x.mvx" --frames 60 --quiet > "$T/out.txt" 2>&1 || true
	grep -qx 'LINKTEST END 0 WRONG' "$T/out.txt" && [ "$(grep -c . "$T/out.txt")" = 14 ] && bad "mutation '$1' passed"
	return 0
}
mutant "addend dropped" "s/(target + struct.unpack_from('>i', pimg, off)\[0\])/(target)/" bind.py
mutant "ABS relocated" "s/elif ndx in ('ABS', 'UND'):/elif ndx in ('UND',):/" mvxelf.py
echo "bindcheck: bad slots refused, $n mutations of the binder caught"
