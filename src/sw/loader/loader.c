/* Malvina boot ROM (Ф6.6): the program loader. The programs (.mvx, sdk/tools/mkmvx.py) are files on the
 * disk image (FAT16 / FAT32, mounted in the OSD as "Disk"):
 *  - /AUTORUN.MVX runs by itself after a second (Esc: the menu instead);
 *  - else a menu of the .mvx files of the root: arrows + Enter, or the number keys; the same list goes to
 *    the debug console;
 *  - no disk / no FAT: a message, and the loader waits for one; F5 reads the disk again (another image of
 *    the same size is not noticed by itself: BLK has no media-change flag).
 * A program returns here when it ends: its _exit leaves MV_BOOT_EXIT in the boot mailbox and jumps to the
 * reset vector of the ROM; then the menu shows with the program selected (AUTORUN runs after a reset only).
 * The loader lives below 010000 (data, bss, stack: loader.ld); the programs load at 010000 and up. */
#include <string.h>
#include "mv.h"
#include "mv/hw.h"
#include "ff.h"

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
	mv_text(&ui, &mv_font_ui, 16, UI_H - 22, "\xe2\x86\x91\xe2\x86\x93  Enter \xe2\x80\x94 \xd0\xb7\xd0\xb0\xd0\xbf\xd1\x83\xd1\x81\xd0\xba    F5 \xe2\x80\x94 \xd0\xbe\xd0\xb1\xd0\xbd\xd0\xbe\xd0\xb2\xd0\xb8\xd1\x82\xd1\x8c", 0xFF606060);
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

/* loads the program; on success does not return */
static const char *run(int idx)
{
	const char *name = names[idx];
	static uint8_t h[32];
	UINT got;
	dputs("loader: "); dputs(name); dputs("\n");
	if (f_open(&fil, paths[idx], FA_READ) != FR_OK) return failed(name, "\xd0\xbd\xd0\xb5 \xd0\xbe\xd1\x82\xd0\xba\xd1\x80\xd1\x8b\xd0\xb2\xd0\xb0\xd0\xb5\xd1\x82\xd1\x81\xd1\x8f");   /* не открывается */
	if (f_read(&fil, h, 32, &got) != FR_OK || got != 32 || memcmp(h, "MVX1", 4)) { f_close(&fil); return failed(name, "\xd0\xbd\xd0\xb5 .mvx"); }
	uint32_t load = be32(h + 4), entry = be32(h + 8), size = be32(h + 12), bss = be32(h + 16), stack = be32(h + 20);
	if (load < 0x10000 || load + size + bss > stack || stack > 0x400000 || entry < load || entry >= load + size) {
		f_close(&fil);
		return failed(name, "\xd0\xbd\xd0\xb5 \xd0\xbf\xd0\xbe\xd0\xbc\xd0\xb5\xd1\x89\xd0\xb0\xd0\xb5\xd1\x82\xd1\x81\xd1\x8f");   /* не помещается */
	}
	if (f_read(&fil, (void *)load, size, &got) != FR_OK || got != size) { f_close(&fil); return failed(name, "\xd0\xbe\xd1\x88\xd0\xb8\xd0\xb1\xd0\xba\xd0\xb0 \xd1\x87\xd1\x82\xd0\xb5\xd0\xbd\xd0\xb8\xd1\x8f"); }
	f_close(&fil);
	MV_BOOT_PROG = (uint32_t)idx;
	/* a clean machine for the program */
	mv_blit_wait();                          /* no blits of the menu into video memory it will reuse */
	mv_irq_disable();
	SYS_IRQ_MASK = 0; SYS_TIMER = 0; SYS_IRQ_STAT = 0x3F;
	for (int i = 0; i < MV_NWIN; i++) VID_WIN[i].ctrl = 0;
	for (int i = 0; i < MV_NSPR; i++) VID_SPR[i].ctrl = 0;
	VID_BACKCOL = 0;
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
	for (;;) {
		/* the disk: present, FAT */
		if (!mv_blk_present()) {
			frame("\xd0\x9d\xd0\xb5\xd1\x82 \xd0\xb4\xd0\xb8\xd1\x81\xd0\xba\xd0\xb0: \xd0\xbf\xd0\xbe\xd0\xb4\xd0\xba\xd0\xbb\xd1\x8e\xd1\x87\xd0\xb8\xd1\x82\xd0\xb5 \xd0\xbe\xd0\xb1\xd1\x80\xd0\xb0\xd0\xb7 \xd0\xb2 \xd0\xbc\xd0\xb5\xd0\xbd\xd1\x8e (Disk)");  /* Нет диска: подключите образ в меню (Disk) */
			show();
			dputs("loader: no disk\n");
			while (!mv_blk_present()) wait_ms(100);
			first = 1;
		}
		if (f_mount(&fs, "", 1) != FR_OK) {
			frame("\xd0\x9d\xd0\xb0 \xd0\xb4\xd0\xb8\xd1\x81\xd0\xba\xd0\xb5 \xd0\xbd\xd0\xb5\xd1\x82 FAT16 / FAT32");  /* На диске нет FAT16 / FAT32 */
			show();
			dputs("loader: no FAT on the disk\n");
			uint32_t n = mv_blk_sectors();
			while (mv_blk_present() && mv_blk_sectors() == n) wait_ms(200);
			continue;
		}
		scan();
		int autorun = -1;
		for (int i = 0; i < count; i++) if (is_autorun(names[i])) autorun = i;
		/* AUTORUN.MVX: run in a second, unless Esc */
		if (autorun >= 0 && first) {
			first = 0;
			frame("AUTORUN.MVX \xe2\x80\x94 Esc: \xd0\xbc\xd0\xb5\xd0\xbd\xd1\x8e");   /* — Esc: меню */
			show();
			int esc = 0;
			for (uint32_t t = mv_us(); !esc && mv_us() - t < AUTORUN_US;) esc = key() == MV_KEY_ESC;
			if (!esc) {
				const char *err = run(autorun);
				frame(err);
				show();
				wait_ms(1500);
			}
		}
		first = 0;
		/* the menu */
		frame(count ? "\xd0\x9f\xd1\x80\xd0\xbe\xd0\xb3\xd1\x80\xd0\xb0\xd0\xbc\xd0\xbc\xd1\x8b \xd0\xbd\xd0\xb0 \xd0\xb4\xd0\xb8\xd1\x81\xd0\xba\xd0\xb5:" : "\xd0\x9d\xd0\xb0 \xd0\xb4\xd0\xb8\xd1\x81\xd0\xba\xd0\xb5 \xd0\xbd\xd0\xb5\xd1\x82 \xd0\xbf\xd1\x80\xd0\xbe\xd0\xb3\xd1\x80\xd0\xb0\xd0\xbc\xd0\xbc (.mvx)");   /* Программы на диске: / На диске нет программ (.mvx) */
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
				const char *err = run(go);
				frame(err);
				draw_list();
				dputs("loader: failed\n");
			}
		}
	}
}
