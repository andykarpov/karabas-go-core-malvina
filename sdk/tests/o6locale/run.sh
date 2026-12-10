#!/bin/bash
# О6.3 o6locale: the locale library's files (.kmap, locale.cfg), mv_locale_get / set, wm's switch (tests/o6locale/locmain.c);
# then the same test against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

passes() {   # $1 = .mvx: exactly one "O6LOCALE END 0 WRONG", no WRONG line, the kernel halts, no panic
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::kmaps
	mcopy -i "$T/disk.img" "$OS/locale/keymaps/RU.kmap" "$OS/locale/keymaps/UA.kmap" ::kmaps/
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/disk.img" --frames 1500 --quiet --debug-fifo 8 > "$O4/o6locale_out.txt" 2>&1) || true
	local o=$O4/o6locale_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|  WRONG  ' "$o" && [ "$(grep -c '^O6LOCALE END' "$o")" = 1 ] \
		&& grep -qx 'O6LOCALE END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o"
}

passes "$O4/o6locale.mvx" || { grep -v ' ok$\| ok  $' "$O4/o6locale_out.txt" | grep -v '^EMU '; echo "o6locale: FAILED"; exit 1; }
grep -c ' ok$\| ok  $' "$O4/o6locale_out.txt" | sed 's/^/o6locale: /; s/$/ checks ok/'

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o6locale: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o6locale: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o6locale: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "Caps ignored"                       locale/locale.c 's/if ((mods \& MV_MOD_CAPS) \&\& (m->caps/if (0 \&\& (m->caps/'
mutant "the caps word ignored"              locale/locale.c 's/if (c) m->caps\[i >> 3\] |= /if (0) m->caps[i >> 3] |= /'
mutant "a key above 0x38 taken"             locale/locale.c 's/if (key < 0x04 || key > 0x38 || !lo/if (key < 0x04 || key > 0x39 || !lo/'
mutant "a word too many taken"              locale/locale.c 's/hi > 0xFFFF || more ||/hi > 0xFFFF ||/'
mutant "U+ any length"                      locale/locale.c 's/if (h < 0 || k > 5) return 0;/if (h < 0) return 0;/'
mutant "a cut UTF-8 taken"                  locale/locale.c 's/if ((s\[k\] \& 0xC0) != 0x80) return 0;/(void)0;/'
mutant "keymaps not by name"                locale/locale.c 's/by_name(\&next\[k\], \&next\[k - 1\]) < 0/0/'
mutant "a second RU taken"                  locale/locale.c 's/if (dup) { __mv_locale_bad++; continue; }/(void)dup;/'
mutant "any file taken (.txt)"              locale/locale.c 's/strcmp(de.name + l - 5, ".kmap")/0/'
mutant "the title's blanks kept"            locale/locale.c 's/while (e > p \&\& (e\[-1\] == . . || e\[-1\] == .\\t.)) \*--e = 0;/(void)e;/'
mutant "CR kept"                            locale/locale.c 's/if (e > b \&\& e\[-1\] == .\\r.) e\[-1\] = 0;/(void)0;/'
mutant "remarks read"                       locale/locale.c 's/if (\*h == .#.) { \*h = 0; break; }/(void)0;/'
mutant "tz +15:00 taken"                    locale/locale.c 's/if (m > 59 || t < MV_TZ_MIN || t > MV_TZ_MAX) return 0;/if (m > 59) return 0;/'
mutant "tz minutes 60 taken"                locale/locale.c 's/if (m > 59 || t < MV_TZ_MIN/if (t < MV_TZ_MIN/'
mutant "a one-letter lang taken"            locale/locale.c 's/int ok = n >= 2 \&\& n < sizeof r->c.lang;/int ok = n >= 1 \&\& n < sizeof r->c.lang;/'
mutant "keysw alt+shift read as ctrl"       locale/locale.c 's/else if (!strcmp(v, "alt+shift")) r->c.keysw = MV_KEYSW_ALT_SHIFT;/else if (0) ;/'
mutant "EN not always on"                   locale/locale.c 's/uint32_t on = 1;                        \/\* EN always \*\//uint32_t on = 0;/'
mutant "set: tz not checked"                locale/locale.c 's/c->tz < MV_TZ_MIN || c->tz > MV_TZ_MAX || c->tz % 60 ||/c->tz % 60 ||/'
mutant "set: seconds taken"                 locale/locale.c 's/|| c->tz % 60 ||/||/'
mutant "set: EN may be off"                 locale/locale.c 's/|| !(c->keymaps \& 1))/)/'
mutant "set: past the count taken"          locale/locale.c 's/|| (c->keymaps >> nmaps)/|| 0/'
mutant "set: the current off kept"          locale/locale.c 's/if (!(cfg.keymaps >> cur \& 1)) cur = 0;/(void)0;/'
mutant "set: the file not written"          locale/locale.c 's/int32_t w = mv_write(fd, t, (uint32_t)(o - t));/int32_t w = (int32_t)(o - t);/'
mutant "the tz in the file: no minutes"     locale/locale.c 's/m = a \/ 60 % 60;/m = 0;/'
mutant "no dos hook"                        locale/locale.c 's/__mv_tz_offset_fn = __mv_tz_offset_hook;/(void)0;/'
mutant "the current not kept by name"       locale/locale.c 's/if (!strcmp(maps\[k\].name, was) \&\& (on >> k \& 1)) c = k;/(void)was;/'
mutant "wm: all keymaps switched"           wm/wm.c 's/if (lc.keymaps >> i \& 1) { mv_keymap_select/if (1) { mv_keymap_select/'
mutant "wm: Ctrl+Shift always"              wm/wm.c 's/uint32_t sw = __mv_wm_keysw();/uint32_t sw = 0;/'
mutant "wm: Ctrl+Shift+C switches"          wm/wm.c 's/if (!chord || !cs) return;/if (!cs) return;/'
mutant "wm: no locale load"                 wm/wm.c 's/if (wm_port) __mv_locale_load();/(void)0;/'
mutant "cat: a number twice: the last"      locale/locale.c 's/if (k \&\& c->e\[k - 1\].id == id) __mv_cat_bad++;/if (k \&\& c->e[k - 1].id == id) c->e[k - 1].s = txt;/'
mutant "cat: not sorted"                    locale/locale.c 's/while (k \&\& c->e\[k - 1\].id > id) k--;/(void)0;/'
mutant "cat: remarks read"                  locale/locale.c 's/if (\*l \&\& \*l != .#.) {/if (*l) {/'
mutant "cat: CR kept"                       locale/locale.c 's/if (e > b \&\& e\[-1\] == .\\r.) e\[-1\] = 0;   \/\* CRLF \*\//(void)0;/'
mutant "cat: \\n not unescaped"             locale/locale.c "s/case 'n': \*o++ = '\\\\n'; break;/case 'n': *o++ = 'n'; break;/"
mutant "cat: \\s not a space"               locale/locale.c "s/case 's': \*o++ = ' '; break;/case 's': *o++ = 's'; break;/"
mutant "cat: unknown escapes kept"          locale/locale.c 's/^\t\tdefault: return 0;$/\t\tdefault: *o++ = *q; break;/'
mutant "cat: no blank after the number"     locale/locale.c "s/if (\*p != ' ' \&\& \*p != '\\\\t') return 0;/(void)0;/"
mutant "cat: numbers unbounded"             locale/locale.c 's/if (v > 9999999) return 0; }/}/'
mutant "cat: any size"                      locale/locale.c 's/|| st.bytes > CAT_MAX ?/|| 0 ?/'
mutant "cat: names unchecked"               locale/locale.c 's/if (!name || !cat_name_ok(name) || safe) return 0;/if (!name || safe) return 0;/'
mutant "cat: binary search off by one"      locale/locale.c 's/if (c->e\[m\].id < id) lo = m + 1; else hi = m;/if (c->e[m].id < id) lo = m + 1; else hi = m ? m - 1 : 0;/'
mutant "cat: always the language en"        locale/locale.c 's/put_s(\&o, lang);/put_s(\&o, "en");/'
mutant "titles: never the language's"       locale/locale.c 's/maps\[i\].ltitle\[0\] ? maps\[i\].ltitle : maps\[i\].title/maps[i].title/'
mutant "titles: not read again on a new lang" locale/locale.c 's/if (relang) __mv_locale_load();/(void)relang;/'
mutant "load: the generation kept"          locale/locale.c 's/^\t__mv_locale_gen++;$/\t(void)0;/'
mutant "the default language ru"            locale/locale.c 's/static struct mv_locale_cfg cfg = { sizeof cfg, "en"/static struct mv_locale_cfg cfg = { sizeof cfg, "ru"/;s/struct cfg_read r = { { sizeof r.c, "en"/struct cfg_read r = { { sizeof r.c, "ru"/'
echo "o6locale: $n mutations of the locale caught"
