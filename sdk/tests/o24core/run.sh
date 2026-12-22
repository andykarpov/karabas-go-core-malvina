#!/bin/bash
# О24 o24core: the core of Catalog.mvx (apps/catalog/ccore.c) and tools/mkcatalog.py on the PC (ASan + UBSan): a
# catalogue signed by a key made here, every byte of it changed, cut texts, broken signed texts, states, the search, HTTP
# in pieces. Then mutants, three at a time.
#   run.sh <cross gcc> "<the programs' cflags>" <BearSSL>
set -e
. "$(dirname "$0")/../mutgate.sh"
XCC=$1; XCFLAGS=$2; BS=$3
HERE=$(cd "$(dirname "$0")" && pwd)
A=$HERE/../../apps/catalog
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
$XCC $XCFLAGS -Werror -I"$BS/inc" -iquote "$A" -c -o "$T/ccore.o" "$A/ccore.c"
openssl genrsa -3 -out "$T/key.pem" 2048 2>/dev/null
python3 "$HERE/../../tools/mkcatalog.py" --pub "$T/key.pem" > "$T/key.h"
python3 "$HERE/cases.py" "$T" "$T/key.pem"
B="rsa/rsa_i15_pub rsa/rsa_i15_pkcs1_vrfy rsa/rsa_pkcs1_sig_unpad hash/sha2small codec/dec32be codec/enc32be codec/ccopy $(cd "$BS/src" && ls int/i15_*.c | sed 's/\.c$//')"
for f in $B; do echo "$BS/src/$f.c"; done | xargs -P 3 -I{} sh -c 'gcc -O1 -w -I"$1/inc" -I"$1/src" -c -o "$2/$(basename "$3" .c).b.o" "$3"' _ "$BS" "$T" {}
W="-Wall -Wextra -Werror"
host() {   # $1 = ccore.c, $2 = the folder to work in
	gcc -std=gnu99 -O1 $W -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$T" -iquote "$A" -I"$BS/inc" -o "$2/h" "$HERE/corehost.c" "$1" "$T"/*.b.o 2> "$2/cc.txt" || return 2
	timeout 20 "$2/h" "$T" > "$2/out.txt" 2>&1
}
mkdir "$T/m0"
host "$A/ccore.c" "$T/m0" || { cat "$T/m0/cc.txt"; tail -30 "$T/m0/out.txt"; echo "o24core: FAILED"; exit 1; }
echo "o24core: $(tail -1 "$T/m0/out.txt")"
for tag in v26122002 v26122110; do     # О34: the Catalogues of 0.7 (the first) and 0.12 read a catalogue with "old" lines as before
	d=$T/$tag
	mkdir "$d"
	git -C "$HERE" show "$tag:sdk/apps/catalog/ccore.c" > "$d/ccore.c" 2> /dev/null && git -C "$HERE" show "$tag:sdk/apps/catalog/ccore.h" > "$d/ccore.h" ||
		{ echo "o24core: no $tag here: its Catalogue not tried"; continue; }
	gcc -std=gnu99 -O1 -w -fsanitize=address,undefined -fno-sanitize-recover=all -iquote "$d" -iquote "$T" -iquote "$A" -I"$BS/inc" \
		-o "$d/h" "$HERE/oldhost.c" "$d/ccore.c" "$T"/*.b.o
	got=$("$d/h" "$T" o.txt) && got2=$("$d/h" "$T" h.txt)
	[ "$got" = "0 3 4 14 2 11" ] || { echo "o24core: the Catalogue of $tag: $got, not 0 3 4 14 2 11"; exit 1; }
	[ "$got2" = "0 3 4 11 2 8" ] || { echo "o24core: the Catalogue of $tag, the histories: $got2, not 0 3 4 11 2 8"; exit 1; }
	echo "o24core: the Catalogue of $tag reads the \"old\" and \"changes\" lines over"
done
W=-w; n=0; FAIL=$T/fail
mutant() {   # $1 = what, $2 = sed script
	mut_gate "$A/ccore.c" || return 0
	n=$((n + 1))
	local d=$T/m$n
	mkdir "$d"
	sed "$2" "$A/ccore.c" > "$d/ccore.c"
	while [ "$(jobs -rp | wc -l)" -ge 3 ]; do wait -n || true; done
	(
		cmp -s "$A/ccore.c" "$d/ccore.c" && { echo "o24core: mutation '$1' changed nothing" >> "$FAIL"; exit; }
		r=0; host "$d/ccore.c" "$d" || r=$?
		[ $r = 2 ] && { cat "$d/cc.txt"; echo "o24core: mutation '$1' does not build" >> "$FAIL"; }
		[ $r = 0 ] && echo "o24core: mutation '$1' NOT caught" >> "$FAIL"
		true
	) &
}
mutant "system: the starter among the image's files" 's/if (!named) d->want\[k\] = k != SYSD_START;/if (!named) d->want[k] = 1;/'
mutant "system: the image's line not looked for" 's/if (v != img) continue;//'
mutant "system: a number past the files" 's/ || v >= (uint32_t)d->n || v == SYSD_START/ || v >= SYSD_FILES/'
mutant "system: the settings written" 's/ || !strncmp(s, "System\/Settings\/", 16)//'
mutant "system: too many files" 's/if (d->n == SYSD_FILES) return CE_TEXT;//'
mutant "system: news in one language" 's/ || ru != d->nnews//'
mutant "system: one of two news in Ukrainian" 's/ || (uk \&\& uk != ru)//'
mutant "the sum not compared" 's/ && !memcmp(want, got, 32)//'
mutant "the signature's spare bits" 's/return !(acc \& 15) \&\& /return /'
mutant "the signature not asked" 's/if (!signed_by(key, t, n, sig)) return 0;//'
mutant "a later format read" 's/ ? CE_TEXT : CE_NEW;/ ? CE_TEXT : CE_TEXT;/'
mutant "a zero byte in the text" 's/return strlen(t) == n ? t : 0;/return t;/'
mutant "no serial" 's/c->n \&\& c->serial/c->n/'
mutant "the icons' size" 's/c->icons_bytes == (uint32_t)c->n \* CAT_ICON/1/'
mutant "text after done" 's/ \&\& !e\[1\] ? CE_OK/ ? CE_OK/'
mutant "a package not ended" 's/return !p \&\& c->n/return c->n/'
mutant "no version" 's/!p->ver || //'
mutant "too many packages" 's/c->n == CAT_MAX || //'
mutant "too many files in one" 's/ || p->nfiles == CAT_FILES//'
mutant "a long version" 's/if (strlen(a) > 11) return CE_TEXT;//'
mutant "an id as a path" 's/ || !ids_ok(a)//'
mutant "the image's newer not seen" 's/sd > img ? sd : img/sd ? sd : img/'
mutant "an old OS updated" 's/if (p->os > os) return here/if (0) return here/'
mutant "the search: ё" 's/if (a == 0x451) a = 0x435;//'
mutant "the search: І Ї Є" 's/if (a >= 0x400 \&\& a <= 0x40F) a += 0x50;//'
mutant "no Ukrainian names" 's/!strcmp(end, ".uk") ? 2 : 0/0/'
mutant "no Ukrainian: empty" 's/if (!p->about\[2\]) .*//'
mutant "the search: not in Ukrainian" 's/for (int k = 0; k < 3; k++) if (in/for (int k = 0; k < 2; k++) if (in/'
mutant "a system: no Ukrainian news" 's/d->news\[uk++\]\[2\] = a;/uk++;/'
mutant "the search: capitals" 's/ || (a >= 0x410 \&\& a <= 0x42F)//'
mutant "more than the length" 's/if (h->len >= 0 \&\& n > (uint32_t)h->len - h->got).*//'
mutant "over the most" 's/if (n > h->max - h->got) return -1;//'
mutant "https as http" 's/return CA_HTTPS;/return CA_BAD;/'
mutant "an address too long" 's/if (len + 8 > n) return CA_BAD;//'
mutant "a port past 65535" 's/ || port > 65535//'
mutant "a blank in an address" 's/(unsigned char)in\[k\] <= . . || //'
mutant "/catalog.txt kept" 's/if (len > 12 .*len -= 12;//'
mutant "404 taken" 's/(h->code = atoi(h->line + 9)) != 200/!(h->code = atoi(h->line + 9))/'
mutant "a cut answer whole" 's/h->len < 0 || h->got == (uint32_t)h->len) ? 1 : -1/1) ? 1 : -1/'
mutant "chunks taken" 's/else if (!strncasecmp(h->line, "Transfer.*//'
mutant "old: the latest kept on an older system" 's/int take = p->os > os \&\& oos <= os;/int take = 0;/'
mutant "old: one for a newer system taken" 's/int take = p->os > os \&\& oos <= os;/int take = p->os > os;/'
mutant "old: each taken, not the first" 's/int take = p->os > os \&\& /int take = /'
mutant "old: the news of the latest kept" 's/if (p->new_show) p->news\[0\].*//'
mutant "old: the latest's files kept" 's/c->nfiles = p->file0;//'
mutant "old: the latest's bytes kept" 's/^\t\t\t\tp->bytes = 0;//'
mutant "old: the latest not told" 's/p->new_show = p->show;//'
mutant "old: files of one not taken kept" 's/file_of(c, p, a, p->olds < 0)/file_of(c, p, a, 1)/'
mutant "old: a file after it" 's/if (p->olds || !file_of(c, p, a, 1))/if (!file_of(c, p, a, 1))/'
mutant "old: ofile without it" 's/if (!p->olds || !file_of/if (!file_of/'
mutant "old: not older than the one before" 's/v >= (uint32_t)before/v > (uint32_t)before/'
mutant "changes: a version line not cut" 's/\*d++ = 0;/d++;/'
mutant "changes: no date checked" 's/if (k == 4 || k == 7 ? d\[k\] != .-. : d\[k\] < .0. || d\[k\] > .9.) return CE_TEXT;//'
mutant "changes: an empty version" 's/ || (v \&\& !v->n)//'
mutant "changes: a translation twice" 's/ || h->item\[h->ni - 1\]\[l\]//'
mutant "changes: no English in its place" 's/if (!h->item\[k\]\[l\]) h->item\[k\]\[l\] = h->item\[k\]\[0\];//'
mutant "changes: too many changes" 's/if (h->ni == CHG_ITEMS) return CE_TEXT;//'
mutant "changes: the system's not read" 's/else if (!strcmp(s, "changes")) { const char \*q = sum_bytes(a, c->chg/else if (0) { const char *q = sum_bytes(a, c->chg/'
mutant "changes: a package's not read" 's/else if (!strcmp(s, "changes")) { const char \*q = sum_bytes(a, p->chg/else if (0) { const char *q = sum_bytes(a, p->chg/'
mutant "a long header line" 's/h->hn < (int)sizeof h->line - 1/1/'
wait
[ -s "$FAIL" ] && { cat "$FAIL"; exit 1; }
echo "o24core: $n mutants caught"
