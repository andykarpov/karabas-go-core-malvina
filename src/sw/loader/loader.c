/* Malvina boot ROM (Ф6.6): the program loader. The programs (.mvx, sdk/tools/mkmvx.py) are files on the
 * disk image (FAT16 / FAT32, mounted in the OSD as "Disk"):
 *  - /AUTORUN.MVX runs by itself after a second (Esc: the menu instead; О28: F8, until it is read: the OS in safe mode,
 *    told by MV_BOOT_SAFEM, which the OS itself sets too for a restart in it);
 *  - else a menu of the .mvx files of the root: arrows + Enter, or the number keys; the same list goes to
 *    the debug console;
 *  - no disk / no FAT: a message, and the loader waits for one; F5 reads the disk again (another image of
 *    the same size is not noticed by itself: BLK has no media-change flag).
 * A program returns here when it ends: its _exit leaves MV_BOOT_EXIT in the boot mailbox and jumps to the
 * reset vector of the ROM; then the menu shows with the program selected (AUTORUN runs after a reset only).
 * The loader lives below 010000 (data, bss, stack: loader.ld); the programs load at 010000 and up.
 * О8: before AUTORUN.MVX runs, the boot screen /System/Boot.mvp (MVP1, sdk/os/gfx/mvp.c) fills the screen with the
 * bar and the step (sdk/os/pics/bootlook.h, the system font's few letters: bootfont.c); the bar goes to BOOT_ROM_PART
 * by the bytes read. A program with MVX_F_BOOTPIC (the OS kernel) gets it shown, its block in the boot mailbox
 * (MV_BOOT_PIC); any other one a clean machine, as before. No file, a bad one: the old screen. */
#include <string.h>
#include "mv.h"
#include "mv/hw.h"
#include "ff.h"
#include "mvp.h"
#include "bootlook.h"

#define VERSION "Malvina ROM 1.0"
#ifndef AUTORUN_US
#define AUTORUN_US 1000000                 /* the second to press Esc (run_soc.sh: shorter) */
#endif
#define MAXP 64
#define ROWS ((UI_H - 28 - LIST_Y) / ROW_H)       /* rows on screen; the list scrolls */
#define UI_W 440
#define UI_H 360
#define ROW_H 22
#define LIST_Y 64

static FATFS fs;
static FIL fil;
static char names[MAXP][64];             /* shown: the long name, cut at a UTF-8 character */
static char paths[MAXP][FF_SFN_BUF + 1];  /* opened: the short name (a cut long name would not open) */
static int count, sel, top;
static mv_surf_t ui;
extern const mv_font_t boot_font;       /* Liberation Sans 14, the letters of BOOT_S_* (sdk/os/pics/bootfont.c) */

/* ---------------------------------------------------------------- the boot screen (О8) */

#define BOOT_ROM_PART 60                 /* % of the bar when the program is read */
#define PIC_W 800
#define PIC_H 600
#define PIC_FILE ((uint8_t *)0x200000)   /* SRAM, free before a program loads: the file */
#define PIC_FILE_MAX 0x100000
#define PIC_PX ((uint16_t *)0x300000)    /* the pixels: 960000 bytes, below 0x400000 */
static mv_surf_t pic;                    /* the picture, then the clean strip under the step (rows PIC_H ..) */
static mv_surf_t ground;                 /* the picture's ground (GRADV), shown while it is read */
static int pic_on;
static void dputs(const char *s);
static int safe;                         /* О28: F8, or the OS asked for it: AUTORUN.MVX is told (MV_BOOT_SAFEM) */
static int ru;                           /* О15.7: /System/Settings/locale.cfg says lang = ru (else English) */
#define L(en, r) (ru ? (r) : (en))

static void lang_read(void)              /* the line "lang = ru" of the OS's locale.cfg (os/locale) */
{
	static char b[256];
	UINT got = 0;
	ru = 0;
	if (f_open(&fil, "/System/Settings/locale.cfg", FA_READ) != FR_OK) return;
	if (f_read(&fil, b, sizeof b - 1, &got) != FR_OK) got = 0;
	f_close(&fil);
	b[got] = 0;
	for (char *p = b; *p; p++) {
		if ((p != b && p[-1] != '\n') || strncmp(p, "lang", 4)) continue;
		char *q = p + 4;
		while (*q == ' ' || *q == '\t') q++;
		if (*q++ != '=') continue;
		while (*q == ' ' || *q == '\t') q++;
		ru = (!strncmp(q, "ru", 2) || !strncmp(q, "uk", 2) || !strncmp(q, "ol", 2) || !strncmp(q, "zm", 2)) && (q[2] < 'a' || q[2] > 'z');   /* О33: Russian for these too */
	}
}

static uint32_t mix(uint32_t a, uint32_t b, int i, int n)   /* a .. b at i of n */
{
	uint32_t c = 0xFF000000u;
	for (int k = 0; k < 24; k += 8) {
		int x = (int)(a >> k & 255), y = (int)(b >> k & 255);
		c |= (uint32_t)(x + (y - x) * i / n) << k;
	}
	return c;
}

static int bar_f;                        /* columns filled so far */
static void pic_bar(int part)            /* part: 0 .. 100; О15.7: only the new columns (and the old end) drawn: no flicker */
{
	const int x = BOOT_BAR_X, y = BOOT_BAR_Y, w = BOOT_BAR_W;
	int f = w * part / 100;
	if (!part) {
		mv_fill(&pic, x + 1, y, w - 2, 8, BOOT_BAR_EDGE);
		mv_fill(&pic, x, y + 1, w, 6, BOOT_BAR_EDGE);
		mv_fill(&pic, x + 1, y + 1, w - 2, 6, BOOT_BAR_TRACK);
		bar_f = 0;
	}
	if (f <= bar_f) return;
	for (int i = bar_f > 2 ? bar_f - 1 : 1; i < f; i++) {
		int e = i == 1 || i == f - 1;
		mv_fill(&pic, x + i, y + (e ? 2 : 1), 1, e ? 4 : 6, mix(BOOT_BAR_L, BOOT_BAR_R, i, w - 1));
	}
	bar_f = f;
}

static void pic_step(const char *t)
{
	mv_copy(&pic, 0, BOOT_STRIP_Y, &pic, 0, PIC_H, PIC_W, BOOT_STRIP_H);
	mv_text(&pic, &boot_font, (PIC_W - mv_text_width(&boot_font, t)) / 2, BOOT_STEP_TOP, t, BOOT_STEP_COL);
}

static void pic_show(void)               /* reads and shows /System/Boot.mvp; pic_on = 1 if it did */
{
	UINT got;
	uint16_t w, h;
	pic_on = 0;
	if (f_open(&fil, "/System/Boot.mvp", FA_READ) != FR_OK) return;
	if (!ground.base && mv_surf_alloc(&ground, PIC_W, PIC_H)) { f_close(&fil); return; }
	mv_gradv(&ground, 0, 0, PIC_W, PIC_H, BOOT_GROUND_TOP, BOOT_GROUND_BOT);   /* at once: the picture takes ~1 s */
	mv_blit_wait();
	mv_win_t gw = { .x = 0, .y = 0, .surf = ground, .fmt = MV_FMT_RGB565, .alpha = 255, .shadow = 0, .visible = 1 };
	mv_win_set(0, &gw);
	FSIZE_t n = f_size(&fil);
	int ok = n <= PIC_FILE_MAX && f_read(&fil, PIC_FILE, (UINT)n, &got) == FR_OK && got == n;
	f_close(&fil);
	if (!ok || mvp_info(PIC_FILE, (uint32_t)n, &w, &h) || w != PIC_W || h != PIC_H) { dputs("loader: Boot.mvp refused\n"); return; }
	if (mvp_unpack(PIC_FILE, (uint32_t)n, PIC_PX)) { dputs("loader: Boot.mvp broken\n"); return; }
	if (!pic.base && mv_surf_alloc(&pic, PIC_W, PIC_H + BOOT_STRIP_H)) return;
	mv_blit_wait();
	mv_vram_write(pic.base, PIC_PX, (uint32_t)PIC_W * PIC_H * 2);   /* stride = PIC_W * 2: one run */
	mv_copy(&pic, 0, PIC_H, &pic, 0, BOOT_STRIP_Y, PIC_W, BOOT_STRIP_H);
	pic_bar(0);
	pic_step(L(BOOT_S_ESC, BOOT_S_ESC_RU));
	mv_blit_wait();
	mv_win_t win = { .x = 0, .y = 0, .surf = pic, .fmt = MV_FMT_RGB565, .alpha = 255, .shadow = 0, .visible = 1 };
	win.surf.h = PIC_H;
	mv_win_set(0, &win);
	pic_on = 1;
	dputs("loader: boot screen\n");
}

/* the ROM crt0's names; libmv's dispatcher (the SDK crt0 calls it directly) */
void mv_irq_dispatch(int level);
void irq_dispatch(int level) { mv_irq_dispatch(level); }
void exc_handler(uint32_t pc)
{
	static const char h[] = "0123456789ABCDEF";
	const char *m = "\nloader: exception at ";
	while (*m) mv_debug_putc(*m++);
	for (int i = 28; i >= 0; i -= 4) mv_debug_putc(h[pc >> i & 15]);
	mv_debug_putc('\n');
	for (;;) ;
}

static void dputs(const char *s) { while (*s) mv_debug_putc(*s++); }

/* ---------------------------------------------------------------- screen */

static char msg[96];
static const char *failed(const char *name, const char *why)       /* "name: why" */
{
	size_t n = strlen(name);
	if (n > 60) n = 60;
	memcpy(msg, name, n);
	strcpy(msg + n, ": ");
	strncat(msg, why, sizeof msg - n - 3);
	return msg;
}

static void frame(const char *status)
{
	mv_gradv(&ui, 0, 0, UI_W, 30, 0xFF4A6FA5, 0xFF2F4E7E);
	mv_fill(&ui, 0, 30, UI_W, UI_H - 30, 0xFFF4F1EC);
	mv_text(&ui, &mv_font_ui, 12, 8, VERSION, 0xFFFFFFFF);
	mv_text(&ui, &mv_font_ui, 16, 40, status, 0xFF404040);
}

static void draw_list(void)
{
	mv_fill(&ui, 0, LIST_Y, UI_W, UI_H - LIST_Y - 28, 0xFFF4F1EC);
	if (sel < top) top = sel;
	if (sel >= top + ROWS) top = sel - ROWS + 1;
	for (int i = top; i < count && i < top + ROWS; i++) {
		int y = LIST_Y + (i - top) * ROW_H;
		if (i == sel) mv_fill(&ui, 8, y, UI_W - 16, ROW_H, 0xFF3A7BD5);
		char num[4] = { (char)(i < 9 ? '1' + i : ' '), ' ', ' ', 0 };
		mv_text(&ui, &mv_font_ui, 18, y + 4, num, i == sel ? 0xFFFFFFFF : 0xFF808080);
		mv_text(&ui, &mv_font_ui, 40, y + 4, names[i], i == sel ? 0xFFFFFFFF : 0xFF202020);
	}
	mv_fill(&ui, 0, UI_H - 28, UI_W, 28, 0xFFE6E2DA);
	mv_text(&ui, &mv_font_ui, 16, UI_H - 22, L("\xe2\x86\x91\xe2\x86\x93  Enter \xe2\x80\x94 run    F5 \xe2\x80\x94 refresh",
	        "\xe2\x86\x91\xe2\x86\x93  Enter \xe2\x80\x94 \xd0\xb7\xd0\xb0\xd0\xbf\xd1\x83\xd1\x81\xd0\xba    F5 \xe2\x80\x94 \xd0\xbe\xd0\xb1\xd0\xbd\xd0\xbe\xd0\xb2\xd0\xb8\xd1\x82\xd1\x8c"), 0xFF606060);
}

static void show(void)
{
	mv_blit_wait();
	mv_win_t w = { .x = (800 - UI_W) / 2, .y = (600 - UI_H) / 2, .surf = ui, .fmt = MV_FMT_RGB565, .alpha = 255, .shadow = 1, .visible = 1 };
	mv_win_set(0, &w);
}

/* ---------------------------------------------------------------- the disk */

static int ends_mvx(const char *n)
{
	size_t l = strlen(n);
	if (l < 5 || n[l - 4] != '.') return 0;
	const char *e = n + l - 3;
	return (e[0] | 32) == 'm' && (e[1] | 32) == 'v' && (e[2] | 32) == 'x';
}

static int is_autorun(const char *n)
{
	static const char a[] = "autorun.mvx";
	for (int i = 0; a[i]; i++) if (!n[i] || (n[i] | 32) != a[i]) return 0;
	return !n[11];
}

static void scan(void)
{
	DIR d;
	FILINFO fi;
	count = 0;
	if (f_opendir(&d, "/") != FR_OK) return;
	while (count < MAXP && f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
		if ((fi.fattrib & (AM_DIR | AM_HID | AM_SYS)) || !ends_mvx(fi.fname)) continue;
		size_t n = strlen(fi.fname);
		if (n > sizeof names[0] - 1) {          /* cut before a UTF-8 continuation byte */
			n = sizeof names[0] - 1;
			while (n && (fi.fname[n] & 0xC0) == 0x80) n--;
		}
		memcpy(names[count], fi.fname, n);
		names[count][n] = 0;
		const char *p = fi.altname[0] ? fi.altname : fi.fname;   /* altname empty: fname is the short name */
		strncpy(paths[count], p, sizeof paths[0] - 1);
		paths[count][sizeof paths[0] - 1] = 0;
		/* sorted insert, case-insensitive */
		int i = count++;
		while (i > 0) {
			const unsigned char *a = (const unsigned char *)names[i - 1], *b = (const unsigned char *)names[i];   /* UTF-8 after ASCII */
			int c = 0;
			for (int k = 0; !c && (a[k] || b[k]); k++) c = (a[k] | 32) - (b[k] | 32);
			if (c <= 0) break;
			char t[64];
			memcpy(t, names[i], 64); memcpy(names[i], names[i - 1], 64); memcpy(names[i - 1], t, 64);
			memcpy(t, paths[i], sizeof paths[0]); memcpy(paths[i], paths[i - 1], sizeof paths[0]); memcpy(paths[i - 1], t, sizeof paths[0]);
			i--;
		}
	}
	f_closedir(&d);
}

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static int key(void);
/* loads the program; on success does not return; autorun: F8 is looked for while it is read */
static const char *run(int idx, int autorun)
{
	const char *name = names[idx];
	static uint8_t h[32];
	UINT got;
	dputs("loader: "); dputs(name); dputs("\n");
	if (f_open(&fil, paths[idx], FA_READ) != FR_OK) return failed(name, L("does not open", "\xd0\xbd\xd0\xb5 \xd0\xbe\xd1\x82\xd0\xba\xd1\x80\xd1\x8b\xd0\xb2\xd0\xb0\xd0\xb5\xd1\x82\xd1\x81\xd1\x8f"));   /* не открывается */
	if (f_read(&fil, h, 32, &got) != FR_OK || got != 32 || memcmp(h, "MVX1", 4)) { f_close(&fil); return failed(name, L("not .mvx", "\xd0\xbd\xd0\xb5 .mvx")); }
	uint32_t load = be32(h + 4), entry = be32(h + 8), size = be32(h + 12), bss = be32(h + 16), stack = be32(h + 20);
	if (load < 0x10000 || load + size + bss > stack || stack > 0x400000 || entry < load || entry >= load + size) {
		f_close(&fil);
		return failed(name, L("does not fit", "\xd0\xbd\xd0\xb5 \xd0\xbf\xd0\xbe\xd0\xbc\xd0\xb5\xd1\x89\xd0\xb0\xd0\xb5\xd1\x82\xd1\x81\xd1\x8f"));   /* не помещается */
	}
	if (pic_on) pic_step(autorun && safe ? L(BOOT_S_SAFE, BOOT_S_SAFE_RU) : L(BOOT_S_LOAD, BOOT_S_LOAD_RU));
	for (uint32_t done = 0; done < size; done += got) {   /* by 16 KB: the bar moves (О15.7: was 64 KB, ~4 % steps) */
		uint32_t k = size - done < 0x4000 ? size - done : 0x4000;
		if (f_read(&fil, (uint8_t *)load + done, k, &got) != FR_OK || got != k) { f_close(&fil); return failed(name, L("read error", "\xd0\xbe\xd1\x88\xd0\xb8\xd0\xb1\xd0\xba\xd0\xb0 \xd1\x87\xd1\x82\xd0\xb5\xd0\xbd\xd0\xb8\xd1\x8f")); }
		if (pic_on) pic_bar((int)((done + k) * BOOT_ROM_PART / size));
		if (autorun && !safe && key() == MV_KEY_F8) {
			safe = 1;
			if (pic_on) pic_step(L(BOOT_S_SAFE, BOOT_S_SAFE_RU));
		}
	}
	f_close(&fil);
	MV_BOOT_PROG = (uint32_t)idx;
	MV_BOOT_SAFEM = autorun && safe ? MV_BOOT_SAFEOK : 0;
	if (autorun && safe) dputs("loader: safe mode\n");
	/* a clean machine for the program */
	mv_blit_wait();                          /* no blits of the menu into video memory it will reuse */
	mv_irq_disable();
	SYS_IRQ_MASK = 0; SYS_TIMER = 0; SYS_IRQ_STAT = 0x3F;
	int keep = pic_on && (be32(h + 24) & MVX_F_BOOTPIC);   /* О8: the boot screen goes on to the program */
	for (int i = keep; i < MV_NWIN; i++) VID_WIN[i].ctrl = 0;
	if (keep) { MV_BOOT_PIC = pic.base; MV_BOOT_PICN = (uint32_t)pic.stride * pic.h; MV_BOOT_PICM = MV_BOOT_PICOK; }
	for (int i = 0; i < MV_NSPR; i++) VID_SPR[i].ctrl = 0;
	VID_BACKCOL = 0;
	if (keep) dputs("loader: the boot screen handed over\n");
	/* both in registers: a stack slot would be read after %sp changed */
	register uint32_t a_sp __asm__("a1") = stack;
	register uint32_t a_pc __asm__("a0") = entry;
	__asm__ volatile("move.l %0,%%sp\n\tjmp (%1)" : : "a"(a_sp), "a"(a_pc) : "memory");
	return 0;
}

static int key(void)                    /* a key down with its code, or 0 */
{
	mv_event_t e;
	while (mv_event_poll(&e)) if (e.type == MV_EV_KEY_DOWN) return e.key;
	return 0;
}

static void wait_ms(uint32_t ms) { uint32_t t = mv_us(); while (mv_us() - t < ms * 1000) ; }

int main(void)
{
	mv_video_mode(MV_MODE_800x600);
	mv_backcol(0x1E2A3C);
	mv_surf_alloc(&ui, UI_W, UI_H);
	dputs("\n" VERSION "\n");
	int first = 1;
	if (MV_BOOT_MAGIC == MV_BOOT_EXIT) {         /* a program ended: the menu, with it selected */
		static const char h[] = "0123456789ABCDEF";
		uint32_t st = MV_BOOT_STATUS;
		dputs("loader: the program returned, status ");
		for (int i = 28; i >= 0; i -= 4) mv_debug_putc(h[st >> i & 15]);
		dputs("\n");
		first = 0;
		sel = MV_BOOT_PROG < MAXP ? (int)MV_BOOT_PROG : 0;
	}
	MV_BOOT_MAGIC = 0;
	MV_BOOT_PICM = 0;
	safe = first && MV_BOOT_SAFEM == MV_BOOT_SAFEOK;   /* SRAM keeps it over a reset: cleared here, set again by run() */
	MV_BOOT_SAFEM = 0;
	for (;;) {
		/* the disk: present, FAT */
		if (!mv_blk_present()) {
			frame(L("No disk: choose an image in the menu (Disk)", "\xd0\x9d\xd0\xb5\xd1\x82 \xd0\xb4\xd0\xb8\xd1\x81\xd0\xba\xd0\xb0: \xd0\xbf\xd0\xbe\xd0\xb4\xd0\xba\xd0\xbb\xd1\x8e\xd1\x87\xd0\xb8\xd1\x82\xd0\xb5 \xd0\xbe\xd0\xb1\xd1\x80\xd0\xb0\xd0\xb7 \xd0\xb2 \xd0\xbc\xd0\xb5\xd0\xbd\xd1\x8e (Disk)"));  /* Нет диска: подключите образ в меню (Disk) */
			show();
			dputs("loader: no disk\n");
			while (!mv_blk_present()) wait_ms(100);
			first = 1;
		}
		if (f_mount(&fs, "", 1) != FR_OK) {
			frame(L("No FAT16 / FAT32 on the disk", "\xd0\x9d\xd0\xb0 \xd0\xb4\xd0\xb8\xd1\x81\xd0\xba\xd0\xb5 \xd0\xbd\xd0\xb5\xd1\x82 FAT16 / FAT32"));  /* На диске нет FAT16 / FAT32 */
			show();
			dputs("loader: no FAT on the disk\n");
			uint32_t n = mv_blk_sectors();
			while (mv_blk_present() && mv_blk_sectors() == n) wait_ms(200);
			continue;
		}
		lang_read();
		scan();
		int autorun = -1;
		for (int i = 0; i < count; i++) if (is_autorun(names[i])) autorun = i;
		/* AUTORUN.MVX: run in a second, unless Esc */
		if (autorun >= 0 && first) {
			first = 0;
			uint32_t t0 = mv_us();
			pic_show();                          /* inside the second: Esc pressed meanwhile waits in the queue */
			if (!pic_on) {
				frame(L("AUTORUN.MVX \xe2\x80\x94 Esc: menu", "AUTORUN.MVX \xe2\x80\x94 Esc: \xd0\xbc\xd0\xb5\xd0\xbd\xd1\x8e"));   /* — Esc: меню */
				show();
			}
			int esc = 0;
			while (!esc && !safe && mv_us() - t0 < AUTORUN_US) {
				int k = key();
				esc = k == MV_KEY_ESC;
				safe = k == MV_KEY_F8;
			}
			if (esc) pic_on = 0;                 /* the menu takes the screen */
			if (!esc) {
				const char *err = run(autorun, 1);
				pic_on = 0;
				frame(err);
				show();
				wait_ms(1500);
			}
		}
		first = 0;
		/* the menu */
		frame(count ? L("Programs on the disk:", "\xd0\x9f\xd1\x80\xd0\xbe\xd0\xb3\xd1\x80\xd0\xb0\xd0\xbc\xd0\xbc\xd1\x8b \xd0\xbd\xd0\xb0 \xd0\xb4\xd0\xb8\xd1\x81\xd0\xba\xd0\xb5:")
		      : L("No programs (.mvx) on the disk", "\xd0\x9d\xd0\xb0 \xd0\xb4\xd0\xb8\xd1\x81\xd0\xba\xd0\xb5 \xd0\xbd\xd0\xb5\xd1\x82 \xd0\xbf\xd1\x80\xd0\xbe\xd0\xb3\xd1\x80\xd0\xb0\xd0\xbc\xd0\xbc (.mvx)"));   /* Программы на диске: / На диске нет программ (.mvx) */
		if (sel >= count) sel = 0;
		draw_list();
		show();
		dputs("loader: programs\n");
		for (int i = 0; i < count; i++) {
			char n[3] = { (char)(i < 9 ? '1' + i : ' '), ' ', 0 };
			dputs(n); dputs(names[i]); dputs("\n");
		}
		uint32_t secs = mv_blk_sectors();
		for (;;) {
			if (!mv_blk_present() || mv_blk_sectors() != secs) { first = 1; break; }   /* another disk */
			int k = key();
			if (!k) continue;
			int go = -1;
			if (k == MV_KEY_UP && sel > 0) sel--;
			else if (k == MV_KEY_DOWN && sel + 1 < count) sel++;
			else if (k == MV_KEY_ENTER && count) go = sel;
			else if (k == MV_KEY_F1 + 4) break;   /* F5: read the disk again (BLK cannot tell a new image of the same size) */
			else if (k >= MV_KEY_1 && k < MV_KEY_1 + 9 && k - MV_KEY_1 < count) go = sel = k - MV_KEY_1;
			else continue;
			draw_list();
			if (go >= 0) {
				const char *err = run(go, 0);
				frame(err);
				draw_list();
				dputs("loader: failed\n");
			}
		}
	}
}
