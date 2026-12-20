#!/bin/bash
# o6icons: Files' icon store (apps/files/icons.c) on the PC (iconhost.c, ASan + UBSan), then mutants, three at a time.
#   run.sh
set -e
. "$(dirname "$0")/../mutgate.sh"
HERE=$(cd "$(dirname "$0")" && pwd)
F=$HERE/../../apps/files; SRC=$F/icons.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
W="-Wall -Wextra -Werror"
host() {   # $1 = icons.c, $2 = the folder to work in
	gcc -std=gnu99 -O1 $W -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$HERE/fake" -I"$HERE/fake" -iquote "$F" -iquote "$F/../common" -o "$2/h" "$HERE/iconhost.c" "$1" 2> "$2/cc.txt" || return 2
	mkdir -p "$2/d"
	timeout 20 "$2/h" "$2/d" > "$2/out.txt" 2>&1
}
mkdir "$T/m0"
host "$SRC" "$T/m0" || { cat "$T/m0/cc.txt"; tail -30 "$T/m0/out.txt"; echo "o6icons: FAILED"; exit 1; }
echo "o6icons: $(tail -1 "$T/m0/out.txt")"
W=-w; n=0; FAIL=$T/fail
mutant() {   # $1 = what, $2 = sed script
	mut_gate "$SRC" || return 0
	n=$((n + 1))
	local d=$T/m$n
	mkdir "$d"
	sed "$2" "$SRC" > "$d/icons.c"
	while [ "$(jobs -rp | wc -l)" -ge 3 ]; do wait -n || true; done
	(
		cmp -s "$SRC" "$d/icons.c" && { echo "o6icons: mutation '$1' changed nothing" >> "$FAIL"; exit; }
		r=0; host "$d/icons.c" "$d" || r=$?
		[ $r = 2 ] && { cat "$d/cc.txt"; echo "o6icons: mutation '$1' does not build" >> "$FAIL"; }
		[ $r = 0 ] && echo "o6icons: mutation '$1' NOT caught" >> "$FAIL"
		true
	) 2> /dev/null &
}
mutant "the sum not looked at" 's/ \&\& sum_of() == idx\[k\]\[3\]//'
mutant "the entry before the record" 's/return at(rec_at(k), px.w, IC_REC, 1) \&\& at(\(.*\), 1);/return at(\1, 1) \&\& (writing = 1) \&\& (sum_of(), 1);/'
mutant "the version not looked at" 's/ \&\& idx\[0\]\[1\] == IC_VER//'
mutant "the time not compared" 's/ \&\& ic\[i\].mtime == mtime//'
mutant "the file's time not compared" 's/ || idx\[k\]\[2\] != ic\[i\].mtime//'
mutant "the card's not looked at" 's/^\tovers(dir);$//'
mutant "its name by case" 's/fnv(0, name, 1)/fnv(0, name, 0)/'
mutant "the places emptied with the folder" 's/if (ic\[i\].state == ASKED) {/if (1) {/'
mutant "the half read kept asked" 's/if (ic\[i\].state == ASKED) {/if (0) {/'
mutant "the last seen place given away" 's/ic\[i\].pass < ic\[old\].pass/ic[i].pass > ic[old].pass/'
mutant "a place of this folder given away" 's/if (ic\[i\].pass != pass \&\& /if (/'
mutant "a busy program's icon taken as none" 's/{ ic\[i\].hash = 0; return 0; }/{ return 0; }/'
mutant "/ram kept on the card" 's/ic\[old\].keep = .*/ic[old].keep = 1;/'
mutant "nothing kept" 's/{ ic\[i\].save = 1; saves++; }/{ }/'
mutant "the file left open" 's/if (!asked \&\& !saves) file_end();/ /'
mutant "a failed file tried for each" 's/for (int i = 0; i < ICS; i++) ic\[i\].save = 0;$/ /; s/^\t\t\tsaves = 0;$//'
mutant "a new record for a changed program" 's/if (idx\[j\]\[0\] == ic\[i\].hash) k = j; //'
mutant "the full file grows" 's/k = idx\[0\]\[2\] >= 1 \&\& idx\[0\]\[2\] < IC_N ? (int)idx\[0\]\[2\] : 1;/k = 256;/'
wait
[ -s "$FAIL" ] && { cat "$FAIL"; exit 1; }
echo "o6icons: $n mutants caught"
