#!/bin/bash
# О53 o53rip: the same riphost against broken sources of apps/bbs/rip*.c: each must be caught. mut.sh <build dir>
set -e
. "$(dirname "$0")/../mutgate.sh"
HERE=$(cd "$(dirname "$0")" && pwd)
APP=$(cd "$HERE/../../apps/bbs" && pwd)
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
n=0
cp "$APP"/*.c "$APP"/*.h "$T/"
mutant() {   # $1 = the file, $2 = what, $3 = sed script
	mut_gate "$APP/$1" || return 0
	sed "$3" "$APP/$1" > "$T/$1"
	cmp -s "$APP/$1" "$T/$1" && { echo "o53rip: mutation '$2' changed nothing"; exit 1; }
	gcc -O1 -w -I"$T" -o "$T/host" "$HERE/riphost.c" "$T/rip.c" "$T/ripcmd.c" "$T/riptext.c" "$T/ripfile.c" "$T/bbscore.c" || { echo "o53rip: mutation '$2' does not build"; exit 1; }
	if timeout 30 "$T/host" "$HERE" > "$T/out.txt" 2>&1; then echo "o53rip: mutation '$2' NOT caught"; exit 1; fi
	cp "$APP/$1" "$T/$1"
	n=$((n + 1))
}
mutant rip.c "a click's command: into the half one"      's/^\trun(r, b, n);$/\tmemcpy(r->cmd, b, (size_t)n); r->len = n; run(r, r->cmd, n); r->len = 0;/'
mutant rip.c "a file played: the half command forgotten" 's/^\tr->len = a->len;$/\tr->len = 0;/'
mutant rip.c "a file played: its last command lost"      's/^\tif (r->st == S_CMD) done(r);$//'
mutant rip.c "a file played may answer the BBS"          's/^\t\t\t\tif (r->local) continue;$//'
mutant rip.c "a hot button: its picture turned round"    's/if (!(f->how & RIP_INVERT)) up = 0;/turn(r, f->ix, f->iy, f->ix + 5, f->iy + 5);/'
mutant rip.c "a hot button let go: the other picture"    's/^\t\telse if (!on \&\& was \&\& r->icon) .*$//'
mutant ripfile.c "a folder in a name"                    "s/if (s\[i\] == '\/' || s\[i\] == .* || s\[i\] == ':')/if (s[i] == ':')/"
mutant ripfile.c "the planes the other way round"        's/(a & 1) << 3 | (b & 1) << 2 | (c & 1) << 1 | (d & 1)/(d \& 1) << 3 | (c \& 1) << 2 | (b \& 1) << 1 | (a \& 1)/'
mutant ripfile.c "an icon always on the clipboard"       's/keep = clip && r->clip/keep = r->clip != 0/'
mutant ripfile.c "any number of files"                   's/ && (old || f->files < RIPF_FILES)//'
mutant ripfile.c "any number of bytes"                   's/size <= RIPF_BYTES && has <= RIPF_BYTES - size/1/'
mutant ripfile.c "an old file counted twice"             's/^\tif (old) f->bytes -= .*$/\tif (!old) f->files++;/'
mutant ripfile.c "half a file stays"                     's/f->close(f->ctx, fd, !no)/f->close(f->ctx, fd, 1)/'
mutant ripfile.c "pictures in pictures without end"      's/f->deep >= RIPF_DEEP || //'
mutant ripfile.c "played without a share"                's/f->work -= (uint32_t)k; //'
mutant ripfile.c "the size of an icon not looked at"     's/bad || w > RIP_W || h > RIP_H_/bad/'
echo "o53rip: $n mutations caught"
