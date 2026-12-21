#!/bin/bash
# О31 o31inst: a system fetched to the SD2 card (apps/catalog/csys.c, os/dos/sysup.c) on the PC (insthost.c, ASan + UBSan):
# the ways to come to it, each cut at every write. Built for the 68000 too. Then mutants.
#   run.sh <cross gcc> "<the kernel's cflags>"
set -e
. "$(dirname "$0")/../mutgate.sh"
XCC=$1; XCFLAGS=$2
HERE=$(cd "$(dirname "$0")" && pwd); SDK=$HERE/../..
C=$SDK/apps/catalog/csys.c; U=$SDK/os/dos/sysup.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
$XCC $XCFLAGS -Werror -c -o "$T/csys.o" "$C"
W="-Wall -Wextra -Werror"
host() {   # csys.c, sysup.c, the folder to work in
	gcc -std=gnu99 -O1 $W -fsanitize=address,undefined -fno-sanitize-recover=all -I"$HERE/fake" -iquote "$HERE/fake" -iquote "$SDK/apps/catalog" \
		-iquote "$SDK/os/dos" -I"$SDK/os/include" -o "$3/h" "$HERE/insthost.c" "$1" "$2" 2> "$3/cc.txt" || return 2
	mkdir -p "$3/d"
	ASAN_OPTIONS=detect_leaks=0 timeout 60 "$3/h" "$3/d" > "$3/out.txt" 2>&1
}
mkdir "$T/m0"
host "$C" "$U" "$T/m0" || { cat "$T/m0/cc.txt"; tail -30 "$T/m0/out.txt"; echo "o31inst: FAILED"; exit 1; }
echo "o31inst: $(tail -1 "$T/m0/out.txt")"
W=-w; n=0; FAIL=$T/fail
mutant() {   # what, the source, a sed script
	mut_gate "$2" || return 0
	n=$((n + 1))
	local d=$T/m$n c=$C u=$U b; b=$(basename "$2")
	mkdir "$d"
	sed "$3" "$2" > "$d/$b"
	[ "$2" = "$C" ] && c=$d/$b || u=$d/$b
	while [ "$(jobs -rp | wc -l)" -ge 3 ]; do wait -n || true; done
	(
		cmp -s "$2" "$d/$b" && { echo "o31inst: mutation '$1' changed nothing" >> "$FAIL"; exit; }
		r=0; host "$c" "$u" "$d" || r=$?
		[ $r = 2 ] && { cat "$d/cc.txt"; echo "o31inst: mutation '$1' does not build" >> "$FAIL"; }
		[ $r = 0 ] && echo "o31inst: mutation '$1' NOT caught" >> "$FAIL"
		true
	) &
}
mutant "the running system written over" "$C" 's/return \*keep == SYS_A ? SYS_B : SYS_A;/return SYS_A;/'
mutant "a waiting one not taken back" "$C" 's/if (ok \&\& s.slot == t \&\& s.phase != SYS_BAD) {/if (0) {/'
mutant "the one to fall back to written over" "$C" 's/s.prev == t) { s.prev = SYS_IMAGE;/s.prev == t) { ;/'
mutant "an older version's files left" "$C" 's/else if (!is_new(d, p + root))/else if (0)/'
mutant "the version left while it is written" "$C" 's/if (there(q) \&\& mv_unlink(q) < 0) return CSE_DISK;//'
mutant "the starter not put in" "$C" 's/if ((r = starter(d, n, io))) return r;//'
mutant "the starter first" "$C" 's/if (a \&\& mv_rename(BOOT, KERNEL) < 0) return CSE_DISK;/if (a \&\& (mv_rename(BOOT_NEW, KERNEL) < 0 || mv_rename(BOOT, BOOT_NEW) < 0)) return CSE_DISK;/'
mutant "the image's version not written" "$C" 's/if (!r \&\& !there(IMG_VER))/if (0)/'
mutant "the one before not told" "$C" 's/s.prev = (uint8_t)keep;/;/'
mutant "started for good at once" "$C" 's/s.phase = SYS_NEW;/s.phase = SYS_GOOD;/'
mutant "the other one's files fetched again" "$C" 's/if (keep \&\& k != SYSD_KERNEL \&\& io->copy(q, p, f)) continue;//'
mutant "the kernel tried from the card" "$C" 's/ \&\& k != SYSD_KERNEL//'
mutant "another image's taken" "$C" 's/ \&\& v->base == n->img.ver; }/; }/'
mutant "safe mode: the good one written over" "$C" 's/s->phase == SYS_GOOD \&\& n->next == s->slot ? s->slot/0 ? 0/'
mutant "stopped: the place left" "$C" 's/ || s.phase == SYS_BAD) sys_drop(t);/ || s.phase == SYS_BAD) ;/'
mutant "taken away: the running one's files too" "$U" 's/return r < 0 || k == now ? r/return r < 0 ? r/'
mutant "a cut fetch cleaned away" "$U" 's/ \&\& whole(k)) {/) {/'
wait
[ -s "$FAIL" ] && { cat "$FAIL"; exit 1; }
[ $n = 0 ] || echo "o31inst: $n mutants caught"
