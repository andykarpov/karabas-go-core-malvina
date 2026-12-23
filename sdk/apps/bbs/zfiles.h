/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О52: files with the BBS by ZMODEM (zmodem.c), a part of bbs.c. Reception begins by itself: into Downloads of SD2, else into
 * Documents, as <name>.part until it is whole, never over another file. A BBS that waits for a file: the question which one.
 * Meanwhile the line is ZMODEM's: the keys are not sent. The window: the approved sketch docs/sketches/o49-bbs.png E. */
#define ZW 418
#define ZH 154
static struct zm Z;
static int zon;                         /* the line is ZMODEM's */
static mv_win_t *zw;
static mv_ui_t *zu;
static int32_t z_bar, z_no, z_ok, z_file;       /* its elements; the question's id */
static int32_t z_fd = -1;
static int z_ended;                     /* the window: what came of it, until it is closed */
static char z_path[160], z_part[168], z_name[260], z_dir[280], z_said[200];
static int z_made;                      /* Downloads made for this file */
static uint64_t z_t1, z_shown, z_wait;  /* the file's start; the window's last look; the BBS waited for a file then */
static uint8_t z_q[8192];               /* to the line, telnet and all: a full pipe must not stop the program */
static uint32_t z_qn, z_qa;
static uint8_t z_b[16384];              /* to the card: many at once */
static uint32_t z_bn;
/* О53: |9 said what comes: pictures for the BBS's own folder (ripscr.h), no window, over older ones; Esc breaks it off */
static int z_pic;                       /* its type + 1; 0: a file for the user */
static uint64_t z_soon;                 /* they begin before that */
static int z_soon_type;
static int r_rx_open(const char *sent, uint32_t size);  /* z_name, z_path, z_part: 0, 1 not wanted, -1 */
static int r_rx_more(uint32_t n);                       /* 0, -1: more than it may be */
static void r_rx_done(int whole);
static void r_rx_end(void);

static uint32_t z_ms(void) { return (uint32_t)(mv_time_us() / 1000); }
static int z_busy(void) { return zon && Z.kind != ZM_PEEK; }

/* ---------------------------------------------------------------- the line */
static void z_put(const uint8_t *b, uint32_t n)
{
	if (z_qa == z_qn) z_qa = z_qn = 0;
	if (n > sizeof z_q - z_qn) return;      /* does not happen: zm_pump only when it is empty; else as lost on the way */
	memcpy(z_q + z_qn, b, n);
	z_qn += n;
}
static int z_out(void)                  /* 1: all is out */
{
	while (z_qa < z_qn) {
		uint32_t n = z_qn - z_qa;
		int32_t k = mv_write(onl_out, z_q + z_qa, n > 1024 ? 1024 : n);
		if (k <= 0) return 0;
		z_qa += (uint32_t)k;
	}
	return 1;
}
static void z_send(void *ctx, const uint8_t *b, uint32_t n) { (void)ctx; bb_send(&B, b, n); }

/* ---------------------------------------------------------------- the files */
static int z_there(const char *path) { struct mv_stat st = { .size = sizeof st }; return mv_stat(path, &st) >= 0; }
static int z_open(void *ctx, const char *sent, uint32_t size);
static int z_flush(void)
{
	uint32_t n = z_bn;
	z_bn = 0;
	return n && mv_write(z_fd, z_b, n) != (int32_t)n ? -1 : 0;
}
static int z_write(void *ctx, const uint8_t *b, uint32_t n)
{
	(void)ctx;
	if (z_pic && r_rx_more(n)) return -1;
	while (n) {
		uint32_t k = sizeof z_b - z_bn;
		if (k > n) k = n;
		memcpy(z_b + z_bn, b, k);
		z_bn += k;
		b += k;
		n -= k;
		if (z_bn == sizeof z_b && z_flush()) return -1;
	}
	return 0;
}
static int z_close(void *ctx, int whole)
{
	(void)ctx;
	if (z_fd < 0) return -1;
	int no = whole ? z_flush() : 0;
	if (mv_close(z_fd) < 0) no = -1;
	z_fd = -1;
	z_bn = 0;
	if (whole && !no && mv_rename(z_part, z_path) == 0) { z_made = 0; if (z_pic) r_rx_done(1); return 0; }
	mv_unlink(z_part);
	if (z_pic) r_rx_done(0);
	if (z_made) mv_rmdir("/sd2/Downloads");
	z_made = 0;
	return -1;
}
static int32_t z_read(void *ctx, uint32_t at, uint8_t *b, uint32_t n)
{
	static uint32_t from, have;             /* z_b: the file's bytes from .. from + have */
	(void)ctx;
	if (at < from || at + n > from + have || !z_bn) {
		int32_t k = mv_seek(z_fd, at, MV_SEEK_SET, 0) < 0 ? -1 : mv_read(z_fd, z_b, sizeof z_b);
		if (k < 0) return -1;
		from = at;
		have = (uint32_t)k;
		z_bn = 1;                       /* what z_b holds is this file's */
	}
	uint32_t k = from + have - at;
	if (k > n) k = n;
	memcpy(b, z_b + (at - from), k);
	return (int32_t)k;
}
static const struct zm_io z_io = { z_send, z_open, z_write, z_close, z_read, 0 };

/* ---------------------------------------------------------------- the window */
static void z_text(void)                /* the name, where, how much */
{
	mv_surface_t *s = zw ? mv_win_surface(zw) : 0;
	mv_rect_t a = { 0, 8, ZW, 46 }, c = { 0, 78, ZW, 26 };
	char b[200];
	if (!s) return;
	mv_fill(s, &a, C_PAGE);
	mv_fill(s, &c, C_PAGE);
	mv_text(s, b13, 16, 28, z_name, mv_text_fit(b13, z_name, -1, ZW - 32), ONL_C_TXT);
	mv_text(s, r11, 16, 46, z_dir, mv_text_fit(r11, z_dir, -1, ZW - 32), C_DIM);
	if (*z_said) mv_text(s, r13, 16, 94, z_said, mv_text_fit(r13, z_said, -1, ZW - 32), Z.why == ZM_OK ? ONL_C_TXT : ONL_C_ERR);
	else {
		uint32_t kb = Z.pos / 1024, all = (Z.size + 1023) / 1024;
		if (Z.size) snprintf(b, sizeof b, T(85, "%lu of %lu KB"), (unsigned long)(kb < all ? kb : all), (unsigned long)all);
		else snprintf(b, sizeof b, T(86, "%lu KB"), (unsigned long)kb);
		mv_text(s, r13, 16, 94, b, -1, ONL_C_TXT);
		uint32_t t = (uint32_t)((mv_time_us() - z_t1) / 1000), left = Z.pos && Z.size > Z.pos ? (uint32_t)((uint64_t)t * (Z.size - Z.pos) / Z.pos / 1000) : 0;
		if (fixed_time) { left = 19; t = 9999; }
		if (Z.pos && Z.size && t > 2000) {
			snprintf(b, sizeof b, T(87, "%lu:%02lu left"), (unsigned long)(left / 60), (unsigned long)(left % 60));
			mv_text(s, r13, ZW - 16 - mv_text_width(r13, b, -1), 94, b, -1, ONL_C_TXT);
		}
	}
	mv_win_update(zw, &a);
	mv_win_update(zw, &c);
	z_shown = mv_time_us();
	mv_ui_set(zu, z_bar, Z.why == ZM_OK ? 1000 : Z.size ? (int32_t)((uint64_t)(Z.pos < Z.size ? Z.pos : Z.size) * 1000 / Z.size) : 0);
}
static void z_shut(void)
{
	if (zu) mv_ui_free(zu);
	if (zw) mv_win_close(zw);
	zu = 0;
	zw = 0;
}
static void z_window(void)
{
	*z_said = 0;
	if (zw && !z_ended) { z_text(); return; }   /* the next file of several */
	z_shut();
	z_ended = 0;
	struct mv_win_new n = { sizeof n, Z.kind == ZM_SEND ? T(81, "Sending a file") : T(80, "Receiving a file"), MV_WIN_CENTER, MV_WIN_CENTER, ZW, ZH,
	                        MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	if (!(zw = mv_win_open(&n))) return;
	if (!(zu = mv_ui_new(zw))) { z_shut(); return; }
	struct mv_ui_item it = { .size = sizeof it };
	it.kind = MV_UI_OWN; it.x = 0; it.y = 8; it.w = ZW; it.h = 46;
	mv_ui_add(zu, &it);
	it.y = 78; it.h = 26;
	mv_ui_add(zu, &it);
	it.kind = MV_UI_PROGRESS; it.x = 16; it.y = 60; it.w = ZW - 32; it.h = 14; it.max = 1000;
	z_bar = mv_ui_add(zu, &it);
	it.kind = MV_UI_BUTTON; it.x = ZW - 16 - 100; it.y = ZH - 40; it.w = 100; it.h = 0; it.max = 0; it.flags = MV_UI_CANCEL; it.text = T(205, "Cancel");
	z_no = mv_ui_add(zu, &it);
	it.flags = MV_UI_CANCEL | MV_UI_DEFAULT | MV_UI_HIDDEN; it.text = T(24, "Close");
	z_ok = mv_ui_add(zu, &it);
	mv_ui_focus(zu, 0);
	mv_ui_draw(zu);
	z_text();
}
static void z_result(void)              /* what came of it: in the window, until it is closed */
{
	unsigned long kb = (unsigned long)((Z.pos + 1023) / 1024);
	int tx = Z.kind == ZM_SEND;
	const char *t = "";
	if (!zw) return;
	switch (Z.why) {
	case ZM_OK:
		if (tx) snprintf(z_said, sizeof z_said, T(90, "Sent, %lu KB"), kb);
		else if (Z.files == 1) snprintf(z_said, sizeof z_said, T(88, "Received whole, %lu KB"), kb);
		else snprintf(z_said, sizeof z_said, T(89, "Files received: %d"), Z.files);
		break;
	case ZM_PEER: t = T(91, "The BBS broke it off"); break;
	case ZM_SILENT: t = T(92, "The BBS does not answer"); break;
	case ZM_DISK: t = tx ? T(95, "The file cannot be read") : T(94, "Could not write: is there room on the card?"); break;
	case ZM_SKIPPED: t = T(96, "The BBS does not want this file"); break;
	default: t = T(93, "Too many errors on the line");
	}
	if (*t) {
		snprintf(z_said, sizeof z_said, "%s", t);
		if (Z.files && !tx) {
			size_t n = strlen(z_said);
			snprintf(z_said + n, sizeof z_said - n, ". ");
			n = strlen(z_said);
			snprintf(z_said + n, sizeof z_said - n, T(89, "Files received: %d"), Z.files);
		}
	}
	mv_ui_show(zu, z_no, 0);
	mv_ui_show(zu, z_ok, 1);
	z_ended = 1;
	z_text();
}

static int z_open(void *ctx, const char *sent, uint32_t size)
{
	char n[ZM_NAME], d[24];
	(void)ctx;
	if (z_pic) {
		int r = r_rx_open(sent, size);
		if (r) return r;
		z_bn = 0;
		z_fd = mv_open(z_part, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
		foot();
		return z_fd < 0 ? -1 : 0;
	}
	zm_name(n, sizeof n, sent);
	int32_t r = mv_mkdir("/sd2/Downloads", 0755);
	int sd2 = r == 0 || r == MV_EEXIST;
	z_made = r == 0;
	snprintf(d, sizeof d, "%s", sd2 ? "/sd2/Downloads" : "/disk/Documents");
	if (!sd2) mv_mkdir(d, 0755);
	snprintf(z_dir, sizeof z_dir, "%s", sd2 ? T(82, "to SD2, the folder Downloads") : T(83, "to the disk, the folder Documents"));
	const char *dot = strrchr(n, '.');
	int base = dot ? (int)(dot - n) : (int)strlen(n);
	for (int k = 1; k < 1000; k++) {        /* a name nobody has: "a.zip", "a (2).zip" */
		if (k == 1) snprintf(z_name, sizeof z_name, "%s", n);
		else snprintf(z_name, sizeof z_name, "%.*s (%d)%s", base, n, k, dot ? dot : "");
		snprintf(z_path, sizeof z_path, "%s/%s", d, z_name);
		snprintf(z_part, sizeof z_part, "%s.part", z_path);
		if (!z_there(z_path) && !z_there(z_part)) break;
		if (k == 999) return -1;
	}
	z_t1 = mv_time_us();
	z_bn = 0;
	z_window();
	z_fd = mv_open(z_part, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	return z_fd < 0 ? -1 : 0;
}

/* ---------------------------------------------------------------- begun, going on, ended */
static uint32_t z_take(void *ctx, const uint8_t *b, uint32_t n) { (void)ctx; return zm_feed(&Z, b, n); }
static void z_begin(void)
{
	zon = 1;
	z_qn = z_qa = 0;
	B.take = z_take;
	if (!z_busy()) return;
	npaste = 0;
	mv_fcntl(onl_out, MV_F_SETFL, MV_O_NONBLOCK);
	bb_binary(&B);
	foot();
	menu_set();
}
static void z_ask(void)                 /* which file */
{
	struct mv_ui_file f = { sizeof f, 0, T(97, "A file for the BBS"), 0, 0 };
	if (z_file) return;
	z_file = mv_ui_file(u, &f);
	if (z_file < 0) z_file = 0;
}
static void z_off(void)                 /* the line is the terminal's again */
{
	int was = z_busy();
	zon = 0;
	B.take = 0;
	if (!was) return;
	mv_fcntl(onl_out, MV_F_SETFL, 0);
	if (z_qa < z_qn) onl_send(z_q + z_qa, z_qn - z_qa);
	z_qa = z_qn = 0;
	if (Z.kind == ZM_SEND && z_fd >= 0) { mv_close(z_fd); z_fd = -1; }
	z_pic = 0;
	foot();
	menu_set();
}
static void z_over(void)
{
	const int pic = z_pic;
	z_off();
	if (pic) { r_rx_end(); return; }
	if (Z.kind == ZM_PEEK) {
		if (Z.why != ZM_OK) return;
		z_wait = mv_time_us();
		if (z_ended) z_shut();
		z_ask();
		return;
	}
	if (Z.why == ZM_NOT || Z.why == ZM_CANCEL || (Z.why == ZM_OK && !Z.files)) z_shut();
	else z_result();
}
static void z_found(void *ctx, int waits)       /* bbscore.c saw a start */
{
	(void)ctx;
	if (zon) z_over();                      /* one just ended, among the same bytes */
	z_pic = !waits && mv_time_us() < z_soon ? z_soon_type + 1 : 0;
	z_soon = 0;                             /* for this once */
	zm_start(&Z, &z_io, waits ? ZM_PEEK : ZM_RECV, z_ms());
	z_begin();
	zm_feed(&Z, (const uint8_t *)(waits ? "**\030B01" : "**\030B00"), 6);
}
static void z_drop(void)                /* the connection goes */
{
	if (!zon) return;
	zm_gone(&Z);
	z_qa = z_qn = 0;
	z_off();
	z_shut();
}
static void z_go(void)                  /* the program's loop: what goes out, what waits too long, the window */
{
	if (!zon) return;
	zm_tick(&Z, z_ms());
	for (int k = 0; k < 8 && z_out() && zm_pump(&Z); k++) {}
	if (!Z.on) { z_over(); return; }
	if (Z.why == ZM_CANCEL) z_shut();
	else if (zw && !*z_said && mv_time_us() - z_shown > 300000) z_text();
	else if (z_pic && mv_time_us() - z_shown > 300000) { z_shown = mv_time_us(); foot(); }
}
static void z_start_send(const char *path)
{
	struct mv_stat st = { .size = sizeof st };
	const char *s = strrchr(path, '/');
	char n[ZM_NAME * 2] = "", d[200];
	uint32_t c, k = 0;
	if (zon || !up_at || !s) return;
	snprintf(z_name, sizeof z_name, "%s", s + 1);
	snprintf(d, sizeof d, "%.*s", (int)(s - path), path);
	snprintf(z_dir, sizeof z_dir, T(84, "from %s"), d);
	const char *q = s + 1, *e = q + strlen(q);
	while (k < sizeof n - 8 && bb_utf(&q, e, &c)) {         /* in the BBS's characters */
		uint8_t b[8];
		int m = bb_key(&B, c, b);
		if (!m) n[k++] = '_';
		else if (B.cp != BB_UTF8) n[k++] = (char)b[0];
		else { memcpy(n + k, b, (size_t)m); k += (uint32_t)m; }
	}
	n[k] = 0;
	z_bn = 0;
	z_fd = mv_open(path, MV_O_RDONLY, 0);
	int no = z_fd < 0 || mv_fstat(z_fd, &st) < 0 || st.bytes > 0xFFFFFFFFu;
	z_t1 = mv_time_us();
	if (no) {
		if (z_fd >= 0) mv_close(z_fd);
		z_fd = -1;
		zm_start(&Z, &z_io, ZM_SEND, z_ms());
		Z.on = 0;
		Z.why = ZM_DISK;
		z_window();
		z_result();
		return;
	}
	Z.kind = ZM_SEND;
	z_begin();
	zm_send(&Z, &z_io, n, (uint32_t)st.bytes, (uint32_t)st.mtime, z_ms());
	z_wait = 0;
	z_window();
}
static void z_answer(int32_t v)         /* the question's */
{
	char p[300];
	z_file = 0;
	if (v == 0 && mv_ui_file_path(u, p, sizeof p) > 0) { z_start_send(p); return; }
	if (z_wait && mv_time_us() - z_wait < 60000000 && !zon) say("\30\30\30\30\30\30\30\30\b\b\b\b\b\b\b\b\b\b", 18);      /* no: the BBS need not wait */
	z_wait = 0;
}
static void z_event(const struct mv_event *ev)  /* its window's (0: a tick) */
{
	struct mv_ui_act a = { .size = sizeof a };
	if (ev && ev->type == MV_EV_CLOSE) { a.what = MV_UI_PRESS; a.id = z_ended ? z_ok : z_no; }
	else if (mv_ui_event(zu, ev, &a) != 1) return;
	if (a.what != MV_UI_PRESS) return;
	if (a.id == z_no) zm_cancel(&Z);
	z_shut();
}
