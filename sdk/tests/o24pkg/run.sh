#!/bin/bash
# О24 o24pkg: the packages on SD2 (os/dos/pkg.c) on the PC (pkghost.c, ASan + UBSan): the texts, installs, updates,
# removals, each cut at every write to the disk, what the start takes away. Built for the 68000 too. Then mutants.
#   run.sh <cross gcc> "<the kernel's cflags>"
set -e
. "$(dirname "$0")/../mutgate.sh"
XCC=$1; XCFLAGS=$2
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/../../os/dos/pkg.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
$XCC $XCFLAGS -Werror -c -o "$T/pkg.o" "$SRC"
W="-Wall -Wextra -Werror"
host() {   # $1 = pkg.c, $2 = the folder to work in
	gcc -std=gnu99 -O1 $W -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$HERE/fake" -iquote "$HERE/../../os/dos" -I"$HERE/fake" -o "$2/h" "$HERE/pkghost.c" "$1" 2> "$2/cc.txt" || return 2
	mkdir -p "$2/d"
	ASAN_OPTIONS=detect_leaks=0 timeout 10 "$2/h" "$2/d" > "$2/out.txt" 2>&1
}
mkdir "$T/m0"
host "$SRC" "$T/m0" || { cat "$T/m0/cc.txt"; tail -30 "$T/m0/out.txt"; echo "o24pkg: FAILED"; exit 1; }
echo "o24pkg: $(tail -1 "$T/m0/out.txt")"
W=-w; n=0; FAIL=$T/fail
mutant() {   # $1 = what, $2 = sed script
	mut_gate "$SRC" || return 0
	n=$((n + 1))
	local d=$T/m$n
	mkdir "$d"
	sed "$2" "$SRC" > "$d/pkg.c"
	while [ "$(jobs -rp | wc -l)" -ge 3 ]; do wait -n || true; done
	(
		cmp -s "$SRC" "$d/pkg.c" && { echo "o24pkg: mutation '$1' changed nothing" >> "$FAIL"; exit; }
		r=0; host "$d/pkg.c" "$d" || r=$?
		[ $r = 2 ] && { cat "$d/cc.txt"; echo "o24pkg: mutation '$1' does not build" >> "$FAIL"; }
		[ $r = 0 ] && echo "o24pkg: mutation '$1' NOT caught" >> "$FAIL"
		true
	) &
}
mutant "a path with .. taken" "s/s\[1\] == '.'/0/"
mutant "a long version" 's/if (n - 5 > PKG_SHOW) return 0;//'
mutant "any folder taken" 's|"System/Bin/" }|"System/Bin/", "System/" }|'
mutant "a text cut short taken" 's|if (!e) return 0; .*|if (!e) return p->nfiles > 0;|'
mutant "a file in its place already = an error" 's|if (!is_there(b)) r = MV_ENOENT; continue;|r = MV_ENOENT; continue;|'
mutant "the old version's files left" 's/if (!keep)/if (0)/'
mutant "the old version's kept files deleted" 's/keep |= !strcmp(old->file\[k\], p->file\[i\])/keep |= 0/'
mutant "a half removed one forgotten" 's/r = gone(a); }    .*/}/'
mutant "a removal: .pkg deleted first" 's/r = mv_rename(b, a); }/r = gone(b); }/'
mutant "a removal's end: .del left" 's/if (r >= 0) { name_of(a, id, ".del"); r = gone(a); }$/(void)0;/'
mutant "the same version kept" 's/pkg_image_ver(id) < p->ver/pkg_image_ver(id) <= p->ver/'
mutant "the OS not looked at" 's|p->os <= os|p->os <= os + 4096|'
mutant "a name's beginning is enough" "s/ && s\[n\] == ' '//"
mutant "an entry passed over after a removal" 's/if (r >= 0) at--;/if (0) at--;/'
mutant "the cut installs not finished" 's/if (pass == 0) r = pkg_commit(id);/if (pass == 0) r = -1;/'
mutant "the cut removals not finished" 's/else if (pass == 1) r = pkg_remove(id);/else if (pass == 1) r = -1;/'
wait
[ -s "$FAIL" ] && { cat "$FAIL"; exit 1; }
echo "o24pkg: $n mutants caught"
