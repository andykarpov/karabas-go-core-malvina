# О70.3: sourced by run.sh
n=0
broken() {   # $1 = what, $2 = sed script, $3 = the source: into $T/m.c
	sed "$2" "$3" > "$T/m.c"
	cmp -s "$3" "$T/m.c" && { echo "o70ftp: mutation '$1' changed nothing"; exit 1; }
	n=$((n + 1))
}
cmutant() {  # $1 = what, $2 = ftpcore.c / fjob.c, $3 = sed script, $4 = the modes
	local c=$SDK/apps/common/ftpcore.c j=$SDK/apps/mc/fjob.c
	[ "$2" = fjob.c ] && local s=$j || local s=$c
	mut_gate "$s" || return 0
	broken "$1" "$3" "$s"
	[ "$2" = fjob.c ] && j=$T/m.c || c=$T/m.c
	CORE_W=-w CORE_MODES="$4" "$HERE/core.sh" "$c" "$j" > "$T/m.txt" 2>&1 && { echo "o70ftp: mutation '$1' NOT caught"; exit 1; }
	grep -q 'FAILED' "$T/m.txt" || { cat "$T/m.txt"; echo "o70ftp: mutation '$1' does not build"; exit 1; }
	return 0
}
mutant() {   # of mc.c, in the emulator
	mut_gate "$SDK/apps/mc/mc.c" || return 0
	broken "$1" "$2" "$SDK/apps/mc/mc.c"
	$MKMUT MC_SRC="$T/m.c" MC_OUT="$T/m" > "$T/m.txt" 2>&1 || { cat "$T/m.txt"; echo "o70ftp: mutation '$1' does not build"; exit 1; }
	MALVINA_EMU_STOP_WRONG=1 O70_TIMEOUT=120 passes "$T/m.mvx" "$T/out.txt" && { echo "o70ftp: mutation '$1' NOT caught"; exit 1; }
	return 0
}
cmutant "a year for a time of day"          ftpcore.c 's/> now + 86400)/> now + 864000000)/' unix
cmutant "a listing's name with a path taken" ftpcore.c "s/strchr(s, '\/')/0/" unix+evil
cmutant "FEAT's MLSD believed for ever"     ftpcore.c 's/{ f->mlsd = 0; continue; }/{ (void)0; }/' liar
cmutant "no TYPE I"                         ftpcore.c 's/c = ftp_cmd(f, "TYPE", "I");/c = 200;/' unix
cmutant "names always UTF-8"                ftpcore.c 's/L->f->cp1251 = 1;/(void)0;/' unix+1251
cmutant "a line end sent in a name"         ftpcore.c 's/if (strpbrk(verb, "\\r\\n") || (arg \&\& strpbrk(arg, "\\r\\n"))) return FTP_BAD;/(void)0;/' unix
cmutant "a part of a file left"             fjob.c 's/	if (k < 0) mv_unlink(to);/	(void)0;/' unix
cmutant "a part of a file left there"       fjob.c 's/				ftp_cmd(j->f, "DELE", to);/				(void)to;/' unix
cmutant "no time set"                       fjob.c 's/		if (V\[i\].mtime) mv_utime(to, V\[i\].mtime);/		(void)0;/' unix
cmutant "the same for the others: not kept" fjob.c 's/if (a >= 16) all = a -= 16;  /if (a >= 16) a -= 16;  /' unix
cmutant "a name as the server has it"       fjob.c 's/strchr("[^"]*\(\\"[^"]*\)*", \*name)/0/' unix+evil
cmutant "deleting: folders first"           fjob.c 's/for (int32_t i = vn - 1; !r \&\& i >= 0; i--)/for (int32_t i = 0; !r \&\& i < vn; i++)/' unix
cmutant "a folder there already: an error"  fjob.c 's/if (c >= 0 \&\& c != 257 \&\& c != 250) c = /if (0) c = /' unix
mutant "the password not hidden"            's/f ? f->pass : "", 1);/f ? f->pass : "", 0);/'
mutant "the password always kept"           's/	if (!keep) t.pass\[0\] = 0;/	(void)keep;/; s/G.focus = 3; /G.focus = 0; /'
mutant "the server's folder in mc.cfg"      's/pan\[i\].ftp ? pan\[i\].back : pan\[i\].path/pan[i].path/'
mutant "an idle connection: not again"      's/	return log_on(f);\n}/	return FTP_LOST;\n}/; /^static int session/,/^}/s/	return log_on(f);/	return FTP_LOST;/'
mutant "\"..\" of the root: nowhere"         's/if (p->ftp \&\& !strcmp(far(p->path), "\/")) { snprintf/if (0) { snprintf/'
mutant "F5: Esc not heard"                  's/if (dlg_key(\&G, k) != DLG_GOING) W.stop = 1;/(void)dlg_key(\&G, k);/'
mutant "F3: the copy stays"                 's/	if (vv.far\[0\]) mv_unlink(vv.path);/	(void)0;/'
mutant "F4 on a server: the editor"         's/	if (far_no(T(154, "Not opened"))) return;/	(void)far_no;/'
mutant "a command in the server's folder"   's/	return !pan\[k\].ftp ? pan\[k\].path : /	return 1 ? pan[k].path : /'
mutant "F6 there: no RNTO"                  's/"RNFR", far(from), "RNTO", far(to)/"RNFR", far(from), 0, 0/'
[ $n = 0 ] || echo "o70ftp: $n mutations caught"
