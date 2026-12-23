# О24 o24cat: broken sources of Catalog.mvx (sourced by run.sh): the mode "main" (or the one named) must fail. Two at a time.
n=0; FAIL=$T/fail
mutant() {   # $1 = what, $2 = catalog.c | cstore.c, $3 = sed script, $4 = the mode (main)
	mut_gate "$SDK/apps/catalog/$2" || return 0
	n=$((n + 1))
	local d=$T/mut$n src=$SDK/apps/catalog/$2 v=CT_SRC; [ "$2" = cstore.c ] && v=CTS_SRC
	mkdir "$d"
	sed "$3" "$src" > "$d/$2"
	while [ "$(jobs -rp | wc -l)" -ge 2 ]; do wait -n || true; done
	(
		cmp -s "$src" "$d/$2" && { echo "o24cat: mutation '$1' changed nothing" >> "$FAIL"; exit; }
		$REBUILD $v="$d/$2" CT_OUT="$d/m" > "$d/build.txt" 2>&1 || { tail -5 "$d/build.txt"; echo "o24cat: mutation '$1' does not build" >> "$FAIL"; exit; }
		O24_UPDATE= MALVINA_EMU_STOP_WRONG=1 O24_TIMEOUT=60 passes "$d/m.mvx" "${4:-main}" "$d/w" && echo "o24cat: mutation '$1' NOT caught" >> "$FAIL"
		true
	) &
}
mutant "О50: «Проверить» does nothing" catalog.c 's/^\telse if (a->id == e_check) check_now(1);$//'
mutant "О34: the open window not told of a check" catalog.c 's/^\tif (dw) mv_dir_watch(dw, 2, PKG_DIR);$/\t(void)0;/'
mutant "О34: told, not read again" catalog.c 's/if (c == checked) stale = 0;/if (1) stale = 0;/'
mutant "О34: the old for this system not taken" cstore.c 's/CAT_KEY, this_os(), /CAT_KEY, 0x7FFF, /g'
mutant "О34: the card does not tell of the latest" catalog.c 's/if (p->new_show \&\& st != CS_OLD_OS) snprintf/if (0) snprintf/'
mutant "О34: the old's news: the latest's" catalog.c 's/para(s, 12, 36, p->new_show ? t : /para(s, 12, 36, /'
mutant "О34: the history not kept on the card" cstore.c 's/if (card(0)) put_file(p, b, n); }/}/'
mutant "О34: no mark of the one here" catalog.c 's/if (hl\[i\].v == cur) tag_at/if (0) tag_at/'
mutant "О34: no mark of the newer" catalog.c 's/else if (cur > hl\[i\].v) tag_at/else if (0) tag_at/'
mutant "О34: no Ctrl+H" catalog.c 's/1, 0x0B, MV_MOD_CTRL/1, 0, 0/'
mutant "О34: no «Повторить»" catalog.c 's/mv_ui_show(hu, h_again, h_err \&\& !h_busy \&\& !h_want);/mv_ui_show(hu, h_again, 0);/'
mutant "О34: PgDn not in the history" catalog.c 's/else if (key == 0x4E) h_top += pg;//'
mutant "О34: the system's mark by the image" catalog.c 's/if (is_sys(k)) snprintf(h_cur/if (0) snprintf(h_cur/' system
mutant "О34: no connection: the kept history not shown" cstore.c 's/else { got = card(0) ? get_file(p, b, CHG_TEXT) : -1; kept = 1; }/else { got = -1; kept = 1; }/'
mutant "О34: no history in «Установлено»" catalog.c 's/a->id == e_hist || a->id == e_hist2/a->id == e_hist/' system
mutant "a damaged file taken" cstore.c 's/ || memcmp(got, f->sum, 32))) r = CSE_SUM/)) r = CSE_SUM/'
mutant "a lost connection: all fetched again" cstore.c 's/if (have(p, f)) {/if (0) {/'
mutant "an unchanged file fetched again" cstore.c 's/(uint8_t)have(at, &ord.f\[k\])/0/'
mutant "the image's file fetched" cstore.c 's/if (copied(at, p, f)) continue;//'
mutant "a removal over a waiting update" cstore.c 's/^\tdrop();$//'
mutant "a broken .do for ever" cstore.c 's/if (c != MV_ENOENT) return c;/return c;/'
mutant "an older catalogue taken" cstore.c 's/old->c.serial > s->c.serial/0/'
mutant "the kept catalogue not shown" cstore.c 's/if ((s = kept())) {/if (0) {/'
mutant "the daily check every time" cstore.c 's/if (was \&\& t >= was \&\& t - was < 24 \* 3600) return 0;//'
mutant "a file being read: not replaced" cstore.c 's/r == MV_EBUSY \&\& k < 50/0/'
mutant "a running program's removal called done" cstore.c '/^static int do_remove/,/^}/s/CSE_BUSY/CSE_OK/'
mutant "updates.txt not written after an install" catalog.c 's/cs_here(S); cs_updates_put(S, 0, ru);/cs_here(S);/'
mutant "the queue forgotten" catalog.c 's/^\t\tnext_order();$//'
mutant "a removal not asked about" catalog.c 's/if (fell(k) || (h->sd > h->img \&\& h->img)) {/if (1) {/'
mutant "the rows not by name" catalog.c 's/cat_cmp(S->c.p\[a\].name\[ru\], S->c.p\[b\].name\[ru\]) <= 0/1/'
mutant "failures not told" catalog.c 's/^\tif (t\[0\]) {/\tif (0) {/'
mutant "a running program empties the queue" catalog.c 's/put_id(waits, \&nwaits, id); return;/put_id(waits, \&nwaits, id); nqueue = 0; return;/' queue
mutant "not tried again" catalog.c 's/(e == CSE_NET || e == CSE_SUM) \&\& !halt/0/' queue
mutant "tried again for ever" catalog.c 's/ \&\& !in_ids(again, nagain, id)) {/) {/' queue
mutant "no connection: all asked" catalog.c 's/ || in_row >= 2;/;/' queue
mutant "no bar's thumb" catalog.c 's/0xFFB4BCCCu/C_WHITE/'
mutant "the system not in updates.txt" cstore.c 's/s->sys->now.fell != s->sys->d.ver \&\&/0 \&\&/' system
mutant "the system not the first" catalog.c 's/if (!is_sys(b) \&\& /if (/' system
mutant "no word of the restart" catalog.c 's/else if (e == CSE_OK \&\& is_sys(k) \&\& was.op != CO_REMOVE) {/else if (0) {/' system
mutant "the system's row on the card as any" catalog.c 's/S->sys->now.next != S->sys->now.run) {/0) {/' system
mutant "a cancelled system called ready" catalog.c 's/else if (e == CSE_OK \&\& is_sys(k)/else if (is_sys(k)/' system
mutant "a fallen system kept for ever" catalog.c 's/(S->here\[k\].sd || fell(k))/S->here[k].sd/' system
mutant "the system not taken away" cstore.c 's/r = ord.sys ? remove_sys() : do_remove();/r = do_remove();/' system
mutant "an address not tried kept" catalog.c 's/^\tif (e != CSE_OK) {/\tif (0) {/' mirror
mutant "a cancelled address taken" catalog.c 's/if (!mw || !m_try) return; /if (!m_try) m_try = 1; /;s/^\tm_want = m_try = 0;$/\tm_want = 0;/;s/if (m_try) cs_stop();//' mirror
mutant "the address not written" catalog.c 's/^\tcs_cfg_write();$//' mirror
mutant "one's own address forgotten" cstore.c 's/if (cs_cfg.own\[0\]) n += /if (0) n += /' mirror
mutant "the files of the address before" cstore.c 's/cat_url(srv, f->sum/cat_url(CS_CDN, f->sum/' mirror
mutant "404 as no connection" cstore.c 's/h->code >= 300 \&\& h->code < 500 ? CSE_NONE : CSE_NET/CSE_NET/' mirror
mutant "Esc as the last button" catalog.c 's/^\t\tby_esc = .*$/\t\tby_esc = 0;/' mirror
wait
[ -s "$FAIL" ] && { cat "$FAIL"; exit 1; }
echo "o24cat: $n mutants caught"
