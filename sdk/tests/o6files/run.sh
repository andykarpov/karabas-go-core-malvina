#!/bin/bash
# О6.2 o6files: Files.mvx on an image of known files (mkimg.py); its frames compared pixel by pixel (filescheck.py),
# then the same test against broken sources of Files (each must fail).
#   run.sh <build dir> <emulator> <kernel test .mvx> <image> <list> <card image> <files rebuild> <cross> "<cflags>" "<ld>" "<objects>" "<libraries>"
# <files rebuild>: builds Files.mvx from FILES_SRC=<source> into FILES_OUT=<path without .mvx> (make files-mut);
# the rest: the kernel test relinked with a broken os source (os_mutant, as o6dock).
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; IMG=$4; LST=$5; CARD=$6; REBUILD=$7; CROSS=$8; KCFLAGS=$9; LDCMD=${10}; OBJS=${11}; LIBS=${12}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

passes() {   # $1 = image: exactly one "O6FILES END 0 WRONG", the kernel halts, no panic; the frames right
	rm -f -- "$T"/*_000.png
	cp "$1" "$T/disk.img"; cp "$CARD" "$T/sd2a.img"
	(cd "$T" && timeout "${O4_TIMEOUT:-180}" "$EMU" --load "$TEST" --disk "$T/disk.img" --sd2 none --sd2-alt "$T/sd2a.img" \
		--frames 14000 --quiet --debug-fifo 8 > "$O4/files_out.txt" 2>&1) || true
	local o=$O4/files_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O6FILES END' "$o")" = 1 ] \
		&& grep -qx 'O6FILES END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& fsck.fat -n "$T/disk.img" > /dev/null 2>&1 && ! mdir -i "$T/disk.img" ::/.Trash/.info > /dev/null 2>&1 \
		&& mtype -i "$T/disk.img" ::/z.txt > /dev/null 2>&1 \
		&& python3 "$HERE/filescheck.py" "$T" "$o" "$LST" "$SDK/os/ui/look.h" "$SDK/apps/files/ficons.h" "$SDK/fonts" > "$O4/files_frame.txt" 2>&1
}

passes "$IMG" || { grep -v ' ok$' "$O4/files_out.txt" | grep -v '^EMU '; cat "$O4/files_frame.txt" 2>/dev/null; rm -rf -- "${O4:?}/files_fail"; mkdir -p "$O4/files_fail"; cp "$T"/*.png "$O4/files_fail/" 2>/dev/null; cp "$T"/*_ref.png "$O4/" 2>/dev/null; echo "o6files: FAILED (frames: $O4/files_fail)"; exit 1; }
grep -c ' ok$' "$O4/files_out.txt" | sed 's/^/o6files: /; s/$/ checks ok/'
for k in i1 i2; do cp "$T/${k}_000.png" "$O4/files_$k.png"; done; for k in 1 2 2t 3 4 5 6 7 8; do cp "$T/f${k}_000.png" "$O4/files_look$k.png"; done; for k in 1 2 3; do cp "$T/o${k}_000.png" "$O4/files_open$k.png"; done; for k in d1 d2 f9 tv q1 c1 c2 p1 f10 e1 e2 x1 x2 x3 x4 x5 fm fr mv; do cp "$T/${k}_000.png" "$O4/files_$k.png"; done
echo "o6files: frames to look at: $O4/files_look1.png .. 8, files_look2t.png (the tooltip), files_open1.png .. 3 (hello.lua, readme.txt, data.bin), files_d1 / d2 / f9 / q1.png (the dialogs, the trash, emptied?), files_c1 / c2 / p1.png (taken: 3 buttons, with the check box, «Копирование»), files_f10.png (the Dock's trash), files_e1 / e2.png (no room, the card out), files_x1 / x2 / x3.png (the context menus: a file, a folder, the empty place), files_x4 / x5.png (Открыть с помощью, Чем открыть), files_fm.png (3 selected, the cursor dotted), files_fr.png (/ram: one question for 3), files_mv.png (the menu Вид)"
grep '^cost:' "$O4/files_out.txt" | sed 's/^/o6files: /'
sed 's/^filescheck/o6files/' "$O4/files_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under apps/files/ (../common/: О9.2), $3 = sed script: Files.mvx rebuilt into the image
	local src=$SDK/apps/files/$2 base=$(basename "$2")
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o6files: mutation '$1' changed nothing"; exit 1; }
	cp "$IMG" "$T/m.img"
	$REBUILD FILES_SRC="$T/$base" FILES_OUT="$T/files_m" > "$T/rebuild.txt" 2>&1 || { cat "$T/rebuild.txt"; echo "o6files: mutation '$1' does not build"; exit 1; }
	mcopy -o -i "$T/m.img" "$T/files_m.mvx" ::Programs/Files.mvx
	if passes "$T/m.img"; then echo "o6files: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
os_mutant() {   # $1 = what, $2 = source under os/, $3 = sed script: the kernel test relinked with it
	local src=$SDK/os/$2 base=$(basename "$2") obj o objs="" found=0
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o6files: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$SDK/os/kernel" -c -o "$T/$obj" "$T/$base"
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o6files: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$SDK/tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	local keep=$TEST; TEST=$T/m.mvx
	if passes "$IMG"; then echo "o6files: mutation '$1' NOT caught"; exit 1; fi
	TEST=$keep
	n=$((n + 1))
}
mutant "the programs' own icons not read" files.c 's/(ic_work() || ic_new)) dirty = ic_idle();/0) dirty = 0;/'
mutant "the read icons not drawn" files.c 's/mv_ui_show(u, icons_view ? grid : table, 1);    /(void)0; /'
mutant "every program one place" files.c 's/if (i >= 0) rows\[k\].icon = 16 + i;/if (i >= 0) rows[k].icon = 16;/'
mutant "the icons of 32 not put" files.c 's/i32 ? i32 : ficon32\[K_PROG\]/ficon32[K_PROG]/'
mutant "folders not first"                files.c 's/if (a->dir != b->dir) return a->dir ? -1 : 1;/(void)0;/'
mutant "ё not after е"                    ../common/ops.c 's/if (c == 0x451) c = 0x435 \* 2 + 1;/if (0) c = 0;/'
mutant "case kept in sorting"             ../common/ops.c "s/? (c) + 32 : (c))/? (c) : (c))/"
mutant "sizes in KB rounded down"         files.c 's|((uint32_t)v + 1023) >> 10|(uint32_t)v >> 10|'
mutant "hidden by the attribute shown"    files.c 's/(n\[0\] != .\.. \&\& !(e->attr \& 6))/(n[0] != 0x2E)/'
mutant "the selection lost on a sort"     files.c 's/put_rows(sel_of(name));\n}/X/; s/\tsort_show();\n\tput_rows(sel_of(name));/X/; s/^\tput_rows(sel_of(name));$/\tput_rows(-1);/'
mutant "back without the folder selected" files.c 's/if (go_m(p, m, 0, name) < 0)/if (go_m(p, m, 0, 0) < 0)/'
mutant "Б1.2: the folder not watched"     files.c 's/if (watch) mv_dir_watch(watch, DIR_TYPE, cur);/(void)0;/'
mutant "Б1.2: told, not read again"       files.c 's/^\t\t\trefresh();$/\t\t\t(void)0;/'
mutant "Б1.2: the cursor not kept by name" files.c 's/\tput_rows(sel_of(cn));/\tput_rows(-1);/'
mutant "a gone medium: the folder kept"   files.c 's/if (vol_of(cur) >= 0 \&\& go(cur, 0, 0) < 0) { nhist = 0; go_say("\/disk", 0, 0); }/(void)0;/'
mutant "no free space in the status"      files.c 's/snprintf(s + n, sizeof s - (size_t)n, T(50, " · %s free of %s"), a, b);/(void)0;/'
mutant "the trash not made: an error"     files.c 's/if (r == MV_ENOENT) { nent = 0; pool_n = 0; cut_off = 0; }/if (r == MV_ENOENT) return r;/'
mutant "О23.3: SD2's trash not shown"     files.c 's/int32_t n1 = nent, r2 = read_one(o, 1);/int32_t n1 = nent, r2 = 0;/'
mutant "О23.3: SD2's entries as /disk's"  files.c 's/return key\[0\] == KEY_SD ? cur2 : cur;/return cur;/'
mutant "О23.3: SD2's trash not watched"   files.c 's/if (watch2) mv_dir_watch(watch2, DIR_TYPE, cur2\[0\] ? cur2 : 0);/(void)0;/'
mutant "О23.3: SD2's trash not emptied"   files.c 's/r2 = trash_empty(TRASH2);/r2 = 0;/'
mutant "О34: the card's programs not shown"  files.c 's/if (!m || !in_progs(p) || safe_mode()) return 0;/return 0;/'
mutant "О34: the image's one under the card's" files.c 's/{ ents\[j\].hide = 1; ents\[i\].over = 1; }/{ ents[i].over = 1; }/'
mutant "О34: up from the place: /disk"     files.c 's/if (merged \&\& !strcasecmp(cur, PROGS)) {/if (0) {/'
mutant "О34: a typed path as the place"    files.c 's/if (p\[0\] == .\/.) go_say_m(p, 0, 1, 0);/if (p[0] == 0x2F) go_say_m(p, 1, 1, 0);/'
mutant "О34: the field shows the path"     files.c 's/mv_ui_text(u, path_f, shown_path());/mv_ui_text(u, path_f, cur);/'
mutant "О34: the place lost after a change" files.c 's/return go_m(path, merged \&\& in_progs(path), remember, select);/return go_m(path, 0, remember, select);/'
mutant "О34: a typed place not known"      files.c 's/else if (typed_place(p, pl)) go_say_m(pl, 1, 1, 0);/else if (0) (void)pl;/'
mutant "О34: «Программы/Games» not known"  files.c "s/else if (\*p == '\/') p++;/else if (0) p++;/"
mutant "О34: new things on the image"      files.c 's/if (!merged || !cur2\[0\] || !card_in()) return cur;/return cur;/'
mutant "О34: F2 on the card's row: the image's" files.c 's/if (sel_name(nm)) dlg_open(DLG_REN, key_dir(key_of(sel_v\[0\])), nm);/if (sel_name(nm)) dlg_open(DLG_REN, cur, nm);/'
mutant "О23.3: one folder pasted only"    files.c 's/if (next \&\& r >= 0) paste_list(next, P.move);/if (0) (void)0;/'
mutant "times in the local month - 1"     files.c 's/m = mp < 10 ? mp + 3 : mp - 9;/m = mp < 10 ? mp + 2 : mp - 10;/'
mutant "show and run swapped"              files.c 's/!strcmp(v, "show") ? "--show" : "--run"/!strcmp(v, "show") ? "--run" : "--show"/'
mutant "a binary file to cat"              files.c 's/if (!t) { snprintf/if (0) { snprintf/'
mutant "the verb ignored: always open"     files.c 's/if (!strcmp(v, "open")) r = mv_app_open(g->path, p);/if (1) r = mv_app_open(g->path, p);/'
mutant "a file opened in the root folder"  files.c 's/path, av, 0, cur, { -1, -1, -1 }/path, av, 0, "\/disk\/big", { -1, -1, -1 }/'
mutant "the trash's .info not written"    ../common/ops.c 's/r = info_write(t, nb, n);/r = 0;/'
mutant "a name taken in the trash: kept"   ../common/ops.c 's/if (!exists(p)) { strcpy(o, name); return 1; }/{ strcpy(o, name); return 1; }/'
mutant "the .info lines never removed"     ../common/ops.c 's/memmove(s, end, strlen(end) + 1);/(void)end;/'
mutant "restored over a file there"        ../common/ops.c 's/if (exists(old)) { free(b); return MV_EEXIST; }//'
mutant "a folder deleted without its files" ../common/ops.c 's/err = join(c, p, s) ? rm_tree(c) : MV_EINVAL;/err = 0;/'
mutant "the extension selected too"        files.c 's/if (kind == DLG_REN \&\& dot \&\& dot != name)/if (0)/'
mutant "a taken name: replaced"            files.c 's/if (exists(p) \&\& !(D.kind == DLG_REN/if (0 \&\& !(D.kind == DLG_REN/'
mutant "/ram: to a trash"                  files.c 's/int ram = vol_of(cur) == 2;/int ram = 0;/'
mutant "the trash emptied unasked"         files.c 's/ask(Q_EMPTY, T(33, "Trash"), b, T(103, "Delete"));/trash_empty_all();/'
mutant "a failed restore: selection lost"  files.c 's/mark_names(B.fail, B.nfail); }/(void)0; }/'
mutant "Пропустить: replaced"              ../common/copy.c 's/if (a == CP_SKIP) {/if (0) {/'
mutant "cancelled: the half file kept"     ../common/copy.c 's/if (C.out >= 0) { mv_close(C.out); C.out = -1; mv_unlink(C.cur_dst); }/if (C.out >= 0) { mv_close(C.out); C.out = -1; }/'
mutant "the time not kept"                 ../common/copy.c 's/mv_utime(C.cur_dst, t->mtime);//'
mutant "a move: the source files kept"     ../common/copy.c 's/if (C.move) { char p\[FPATH\]; if (join(p, C.src, C.pool + t->rel)) mv_unlink(p); }//'
mutant "a folder into itself"              ../common/copy.c 's/return CP_EINTO;/(void)0;/'
mutant "into its own folder: over itself"  ../common/copy.c 's/if (!strcasecmp(C.src, C.dst) \&\& !free_name/if (0 \&\& !free_name/'
mutant "moved twice"                       files.c 's/if (move) mv_clip_put(CLIP_FILES, "", 0);/(void)move;/'
mutant "no window «Копирование»"           files.c 's/#define SHOW_US 400000/#define SHOW_US 400000000/'
mutant "Отмена ignored"                    files.c 's/^\t\t\t\tcp_cancel();$/\t\t\t\t(void)0;/'
mutant "the question with 2 buttons"       files.c 's/^\telse c_id = mv_ui_alert(u, \(.*\), t, b, 3);/\telse c_id = mv_ui_alert(u, \1, t, b, 2);/'
mutant "the bar not moving"                files.c 's/mv_ui_set(P.u, P.bar, i->bytes ?/mv_ui_set(P.u, P.bar, 0 ?/'
mutant "a one-volume move: the old one kept" ../common/copy.c 's/if (there) { int32_t r = rm_tree(C.cur_dst); if (r < 0) return r; }/if (there) return MV_EEXIST;/'
mutant "the tick ignored"                  files.c 's/(a.value \& MV_UI_CHECKED) != 0);/0);/'
mutant "never a check box"                 files.c 's/if (cp_more_taken())  /if (0)  /'
mutant "always a check box"                ../common/copy.c 's/^\t\treturn 1;$/\t\treturn 1;/; s/^\treturn 0;\n}\n\/\* the next item/X/; s/^int cp_more_taken(void)  /int cp_more_taken(void) { return 1; }\nint cp_more_taken_(void)  /'
mutant "the question names the volume"     files.c 's/folder_name(cp_info()->dir), cp_info()->name/folder_name(cp_where()), cp_info()->name/'
mutant "no room: the error not taken"      ../common/copy.c 's/if (w < 0) return fail(w);//; s/if (w != n) return fail(MV_ENOSPC);//'
mutant "Backspace not up"                 files.c 's/if (e.type == MV_EV_KEY_DOWN \&\& !in_field \&\& e.key == K_BKSP \&\& !e.mods) { up(); continue; }/(void)0;/'
mutant "the window takes no requests"     files.c 's/^\tmv_win_opens(w, 1);$/\t(void)0;/'
mutant "MV_EV_OPEN not taken"             files.c 's/if (e.type == MV_EV_OPEN) { open_req(e.text); continue; }/(void)0;/'
mutant "a request while busy taken"       files.c 's/if (!\*p || cp_running() || D.w) return;/if (!*p) return;/'
mutant "no context menu"                  files.c 's/a.what == MV_UI_CONTEXT \&\& !in_field) { status_set(); ctx_menu(a.value, a.x, a.y); }/a.what == 99) {}/'
mutant "a folder's menu as a file's"      files.c 's/int dir = ents\[order\[row\]\].dir;/int dir = 0;/'
mutant "Вставить в папку: here"          files.c 's/sel_path(p)) paste_to(p); break; }/sel_path(p)) paste_to(cur); break; }/'
mutant "В новом окне: nothing"            files.c 's/if (sel_path(p) \&\& run(av, av\[0\]) < 0)/if (0 \&\& run(av, av[0]) < 0)/'
mutant "open.cfg not read"                ../common/opens.c 's/^\tint k = cfg_get(ext);$/\tint k = -1;/'
mutant "the programs not read again"      ../common/opens.c 's/if (np < 0 || s != stamp)/if (np < 0)/'
mutant "open.cfg: the other lines lost"   ../common/opens.c 's/if (!same \&\& \*l \&\& on + strlen(l) + 2 < sizeof o)/if (0)/'
mutant "О23.4: the card's programs not offered" ../common/opens.c 's/^\tscan_dir(dirs\[1\]);/\t(void)0;/'
mutant "the default program not used"     files.c 's/if (k >= 0) { open_with(k, p, name); return; }/(void)k;/'
mutant "several: the first only copied"      files.c 's/for (int32_t k = 0; k < ns \&\& n <= CLIP_BIG; k++)/for (int32_t k = 0; k < 1 \&\& n <= CLIP_BIG; k++)/'
mutant "a paste: the first path only"        files.c 's/^\t\tnm\[cnt++\] = s + 1;/\t\tif (!cnt) nm[cnt++] = s + 1;/'
mutant "a batch: the first only"             files.c 's/while (B.k < B.n) {/while (B.k < 1) {/'
mutant "a batch error: not asked to go on"   files.c 's/if (B.k < B.n) {                \/\* more left/if (0) {                \/* more left/'
mutant "several: Переименовать on"          files.c 's/IT(T(13, "Rename"), M_RENAME, MV_MENU_OFF, K_F2, 0);/IT(T(13, "Rename"), M_RENAME, 0, K_F2, 0);/'
mutant "the pasted: only the first selected" files.c 's/for (int k = 1; k < cp_tops(); k++)/for (int k = 1; k < 1; k++)/'
mutant "the status: several as none"         files.c 's/} else if (ns > 1) {                    \/\*/} else if (0) {                    \/*/'
mutant "several tops: one name there"        ../common/copy.c 's/C.cur_top = k;/C.cur_top = 0;/'
mutant "«Всегда» ignored"                 files.c 's/if (mv_ui_get(D.u, D.check) == 1) {/if (0) {/'
mutant "open.cfg kept without «Всегда»"   files.c 's/if (mv_ui_get(D.u, D.check) == 1) {/if (1) {/'
mutant "a relative argv[1] kept relative"   files.c 's/argv\[1\]\[0\] != .\/. \&\& getcwd/0 \&\& getcwd/'
os_mutant "an extension's prefix matches"  exec/mvx2info.c 's/if ((size_t)(qe - q) == el) {/if ((size_t)(qe - q) >= el) {/'
os_mutant "the extension's case matters"   exec/mvx2info.c 's/return c >= .A. \&\& c <= .Z. ? c + 32 : c;/return c;/'
os_mutant "no window found: always started" wm/wm.c 's/if (wins\[k\].owner \&\& wins\[k\].opens \&\& mv_proc_path/if (0 \&\& mv_proc_path/'
os_mutant "an event's text not carried"   wm/wm.c 's/memcpy(x.text, qtext\[w.text - 1\].s, sizeof x.text);/(void)0;/'
os_mutant "an event's text never freed"   wm/wm.c 's/if (pop) qtext\[w.text - 1\].task = 0;/(void)0;/'
os_mutant "a dialog left under the window" wm/wm.c 's/\telse app_raise(wins\[i\].owner);  /\telse { z_top(i); set_focus(i); }  /'
os_mutant "a volume's icon: one click"    wm/wm.c 's/if (v >= 0 \&\& v == last \&\& in_ms - ms < DCLICK_MS)/if (v >= 0)/'
os_mutant "the trash: always started"     wm/wm.c 's/\telse if (r == 0) run_path(path, arg);/\trun_path(path, arg);/'
echo "o6files: $n mutants caught"
