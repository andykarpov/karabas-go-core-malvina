#!/bin/bash
# О59 o59web: apps/burrow/webcore.c (HTTP heads, charsets, HTML, rows) on the PC with ASan: webhost.c, ~1 s. Then the same
# against broken sources (MUTANTS=1).
#   run.sh <build dir>
set -e
. "$(dirname "$0")/../mutgate.sh"
O=$1
HERE=$(cd "$(dirname "$0")" && pwd)
APP=$(cd "$HERE/../../apps/burrow" && pwd)
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
python3 "$HERE/mkgif.py" > "$T/gif.h"
host() {   # $1 = webcore.c: webhost passes
	gcc -std=c99 -O1 -Wall -Wextra -Werror -DWEB_TEST -fsanitize=address,undefined -I"$APP" -I"$T" -o "$T/webhost" "$HERE/webhost.c" "$1" 2> "$T/cc.log" \
		&& timeout 30 "$T/webhost" > "$T/out.txt" 2>&1
}
host "$APP/webcore.c" || { cat "$T/cc.log"; grep -v ' ok$' "$T/out.txt"; echo "o59web: FAILED"; exit 1; }
cp "$T/webhost" "$O/webhost"            # to look at a page: webhost FILE
echo "o59web: $(grep -c ' ok$' "$T/out.txt") checks ok"
n=0
mutant() {   # $1 = what, $2 = sed script on webcore.c: webhost must fail
	mut_gate "$APP/webcore.c" || return 0
	sed "$2" "$APP/webcore.c" > "$T/webcore.c"
	cmp -s "$APP/webcore.c" "$T/webcore.c" && { echo "o59web: mutation '$1' changed nothing"; exit 1; }
	if host "$T/webcore.c"; then echo "o59web: mutation '$1' NOT caught"; exit 1; fi
	! grep -q 'error:' "$T/cc.log" || { echo "o59web: mutation '$1' does not build"; cat "$T/cc.log"; exit 1; }
	n=$((n + 1))
}
mutant "a cut chunk read past the end"       's/if (k > n - i) k = n - i;/(void)0;/'
mutant "the header's charset not first"      's/if (told \&\& told\[0\] \&\& /if (0 \&\& told \&\& /'
mutant "cp1252's quotes as Latin-1"          's/c = x < 0xA0 ? C1252\[x - 128\] : x;/c = x;/'
mutant "&copy= taken in an address"          's/^\t\t\telse if (p < e \&\& (\*p == .=. .*$/\t\t\telse (void)0;/'
mutant "a script's text shown"               's/!strcmp(t, "script") || //'
mutant "the space inside the link"           's/if (was != link) p->link = -1;/(void)was;/'
mutant "a word over runs broken"             's/^\t\t\t\tif (z < q->len) break;/\t\t\t\tbreak;/'
mutant "cells run together"                  's/ \&\& g->x + g->w == l->x)/)/'
mutant "<th> bold for ever"                  's/^\t\tp->bold -= p->th \&\& p->bold;/\t\t(void)0;/'
mutant "KOI8-R read as cp1251"               's/return low_koi \* 2 > cyr ? BC_KOI8 : BC_1251;/return BC_1251;/'
mutant "a list's point on each row"          's/r->num = l->first ? l->b->num : -1;/r->num = l->b->num;/'
mutant "a wide picture not made smaller"     's/if (w > max) { h = h \* max \/ w; w = max; }/(void)0;/'
mutant "a tag in a select ends it"           's/^\t\tif (strcmp(t, "select") \&\& strcmp(t, "input").*$/\t\t(void)0;/'
mutant "a > in quotes ends the tag"          's/if (w\[-1\] == .=.) qu = \*g;/(void)w;/'
mutant "a box not ticked is sent"            's/ \&\& !o->on) continue;/ \&\& 0) continue;/'
mutant "a query in UTF-8 always"             's/if (cp < 0x80 || q->cs == BC_UTF8/if (1 || q->cs == BC_UTF8/'
mutant "every button sent"                   's/if (o->kind == BO_SUBMIT \&\& i != submit) continue;/(void)submit;/'
mutant "GIF: the clear colour painted"       's/if (v != clear \&\& /if (clear > -2 \&\& /'
mutant "GIF: rows in the file's order"       's/step = fl \& 0x40 ? 8 : 1/step = 1/'
mutant "GIF: the code width off by one"      's/if (next == 1 << size \&\& size < 12) size++;/if (next > 1 << size \&\& size < 12) size++;/'
[ $n = 0 ] || echo "o59web: $n mutations caught"
