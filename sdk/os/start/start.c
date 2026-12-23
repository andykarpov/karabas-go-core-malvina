/* Malvina OS (О31): the starter, /AUTORUN.MVX of the image: starts the system of the image (/Malvina.mvx) or the newer
 * one on the SD2 card (os/sysslot.h). The boot ROM is frozen and knows only /AUTORUN.MVX of the image; this program is
 * small, reads both disks and lies high in SRAM (START_AT), clear of the kernels it loads.
 *  - safe mode (F8 in the ROM or here, or asked by the OS): always the image's system;
 *  - a newly installed system is tried once: the mark SYS_TRY is written just before it starts, and it writes SYS_GOOD
 *    at its desktop. The mark still there at the next start: the one before is started, with a line about it;
 *  - anything wrong with the card's system (no card, no file, another image): the image's.
 * The ROM's boot screen goes on: its bar from 60 % to 80 %, where the OS takes it (os/wm/wm.c boot_step). */
#include <string.h>
#include "mv.h"
#include "mv/hw.h"
#include "ff.h"
#include "bootlook.h"
#include "startfont.h"
#include "os/sd2svc.h"
#include "os/sysslot.h"

#define CARD_US 1500000                 /* the firmware finds the card a little after a cold start: looked for until this (as os/dos __mv_state_start) */
#define TOLD_US 3000000                 /* the line about a system that did not start: at least so long */
#define BAR_FROM 60
#define BAR_TO 80

const char __mvx_bootpic = 1;           /* MVX_F_BOOTPIC: the ROM's screen stays */
extern char __start_at[];               /* the starter's own beginning (ld/start.ld) */

static FATFS fs[2];
static FIL fil;
static mv_surf_t pic;
static int pic_on, ru, safe, bar_f;
static uint32_t state_at;               /* the sector of state.bin, 0: none */
static struct sysstate st __attribute__((aligned(4)));
struct ver { uint32_t ver, base; char show[12]; };
static struct ver v_img, v_slot[3];
static uint32_t entry, stack, flags;

static void dputs(const char *s) { while (*s) mv_debug_putc(*s++); }

/* ---------------------------------------------------------------- the boot screen (as src/sw/loader/loader.c) */
static uint32_t mix(uint32_t a, uint32_t b, int i, int n)
{
	uint32_t c = 0xFF000000u;
	for (int k = 0; k < 24; k += 8) {
		int x = (int)(a >> k & 255), y = (int)(b >> k & 255);
		c |= (uint32_t)(x + (y - x) * i / n) << k;
	}
	return c;
}
static void bar(int part)               /* only the new columns: no flicker */
{
	int f = BOOT_BAR_W * part / 100;
	if (!pic_on || f <= bar_f) return;
	for (int i = bar_f - 1; i < f; i++) {
		int e = i == f - 1;
		mv_fill(&pic, BOOT_BAR_X + i, BOOT_BAR_Y + (e ? 2 : 1), 1, e ? 4 : 6, mix(BOOT_BAR_L, BOOT_BAR_R, i, BOOT_BAR_W - 1));
	}
	bar_f = f;
}
static void step(const char *t, uint32_t col)
{
	if (!pic_on) return;
	mv_copy(&pic, 0, BOOT_STRIP_Y, &pic, 0, 600, 800, BOOT_STRIP_H);
	mv_text(&pic, &start_font, (800 - mv_text_width(&start_font, t)) / 2, BOOT_STEP_TOP, t, col);
}
void exc_handler(uint32_t pc)            /* О47: said on the screen, too */
{
	static const char h[] = "0123456789";
	char t[13];                     /* only digits have letters in start_font: the address in decimal */
	int n = 12;
	t[n] = 0;
	do { t[--n] = h[pc % 10]; pc /= 10; } while (pc);
	dputs("start: exception at "); dputs(t + n); dputs("\n");
	step(t + n, 0xFFFFFFFFu);
	for (;;) ;
}
static void look(void)
{
	pic_on = MV_BOOT_PICM == MV_BOOT_PICOK;
	pic = (mv_surf_t){ MV_BOOT_PIC, 1600, 800, 600 + BOOT_STRIP_H };
	bar_f = BOOT_BAR_W * BAR_FROM / 100;
}

/* ---------------------------------------------------------------- files */
static int text(const char *path, char *b, UINT max)    /* the file, with a 0 after it; 0: none */
{
	UINT got = 0;
	b[0] = 0;
	if (f_open(&fil, path, FA_READ) != FR_OK) return 0;
	if (f_read(&fil, b, max - 1, &got) != FR_OK) got = 0;
	f_close(&fil);
	b[got] = 0;
	return got > 0;
}
static const char *after(const char *b, const char *key)        /* what follows the line's key; NULL none */
{
	size_t n = strlen(key);
	for (const char *p = b; p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : 0)
		if (!strncmp(p, key, n)) return p + n;
	return 0;
}
static uint32_t number(const char *p)
{
	uint32_t v = 0;
	while (p && *p >= '0' && *p <= '9') v = v * 10 + (uint32_t)(*p++ - '0');
	return v;
}
static void version(const char *path, struct ver *v)
{
	char b[256];
	const char *s;
	memset(v, 0, sizeof *v);
	if (!text(path, b, sizeof b)) return;
	v->ver = number(after(b, "ver "));
	v->base = number(after(b, "base "));
	if ((s = after(b, "show "))) for (int i = 0; i < 11 && s[i] > ' '; i++) v->show[i] = s[i];
}
static int lang(const char *path)       /* "lang = ru" of locale.cfg (uk, ol, zm: Russian here too): 1, another: 0, no file: -1 */
{
	char b[256];
	if (!text(path, b, sizeof b)) return -1;
	const char *s = after(b, "lang");
	while (s && (*s == ' ' || *s == '\t' || *s == '=')) s++;
	return s && (!strncmp(s, "ru", 2) || !strncmp(s, "uk", 2) || !strncmp(s, "ol", 2) || !strncmp(s, "zm", 2)) && (s[2] < 'a' || s[2] > 'z');
}

/* ---------------------------------------------------------------- the card */
static int card(void)                   /* the card's file system is there; the service sector read lifts the write latch */
{
	static struct sd2svc sv __attribute__((aligned(4)));
	for (;;) {
		if (mv_blk_read(SD2SVC_SECTOR, &sv, 1) || sv.magic != SD2SVC_MAGIC) return 0;
		if (sv.sd2_sectors) return f_mount(&fs[1], "1:", 1) == FR_OK;
		if (mv_us() >= CARD_US) return 0;
	}
}
static void state_read(void)
{
	UINT got;
	state_at = 0;
	if (f_open(&fil, "1:" SYS_STATE, FA_READ) != FR_OK) return;
	if (f_size(&fil) == sizeof st && f_read(&fil, &st, sizeof st, &got) == FR_OK && got == sizeof st && sys_ok(&st))
		state_at = SD2SVC_SD2_BASE + fs[1].database + (fil.obj.sclust - 2) * fs[1].csize;
	f_close(&fil);
}
static int state_put(uint8_t phase)     /* 0: not written */
{
	static struct sysstate b __attribute__((aligned(4)));
	st.phase = phase;
	st.told = 0;
	st.sum = sys_sum(&st);
	if (mv_blk_write(state_at, &st, 1)) return 0;
	return !mv_blk_read(state_at, &b, 1) && !memcmp(&b, &st, sizeof st);
}
static int usable(int k) { return k && v_slot[k].ver > v_img.ver && v_slot[k].base == v_img.ver; }

/* ---------------------------------------------------------------- a kernel */
static int load(int sys)                /* 1: in its place, entry and stack known; 0: not a program or not whole; -1: F8 */
{
	static uint32_t h[8];
	UINT got;
	char p[] = "1:" SYS_DIR "/A/kernel.mvx";
	p[sizeof "1:" SYS_DIR] = (char)('A' + sys - 1);
	if (f_open(&fil, sys ? p : "0:/Malvina.mvx", FA_READ) != FR_OK) return 0;
	int ok = f_read(&fil, h, 32, &got) == FR_OK && got == 32 && h[0] == 0x4D565831u;
	uint32_t at = h[1], size = h[3];
	if (ok) ok = at >= 0x10000 && size <= 0x400000 && at + size <= (uint32_t)__start_at && h[4] <= 0x400000 && at + size + h[4] <= h[5] && h[5] <= 0x400000 &&
		h[2] >= at && h[2] < at + size && !((at | h[2] | h[5]) & 1) && f_size(&fil) >= 32 + size;
	for (uint32_t done = 0; ok == 1 && done < size; done += got) {
		uint32_t k = size - done < 0x4000 ? size - done : 0x4000;
		if (f_read(&fil, (uint8_t *)at + done, k, &got) != FR_OK || got != k) ok = 0;
		else bar(BAR_FROM + (int)((done + k) / 64 * (BAR_TO - BAR_FROM) / (size / 64 + 1)));
		for (mv_event_t e; !safe && mv_event_poll(&e); )
			if (e.type == MV_EV_KEY_DOWN && e.key == MV_KEY_F8) { safe = 1; step(ru ? BOOT_S_SAFE_RU : BOOT_S_SAFE, BOOT_STEP_COL); if (sys) ok = -1; }
	}
	f_close(&fil);
	entry = h[2]; stack = h[5]; flags = h[6];
	return ok;
}
static void go(int sys)
{
	char n[2] = { (char)('0' + sys), 0 };
	dputs("start: system "); dputs(n); dputs(safe ? ", safe mode\n" : "\n");
	MV_BOOT_SAFEM = safe ? MV_BOOT_SAFEOK : 0;
	MV_BOOT_SYS = SYS_TOLD | (uint32_t)sys;
	bar(BAR_TO);                            /* О47: 80 %: the starter's work is done (79 %: it stands here) */
	mv_blit_wait();
	mv_irq_disable();
	SYS_IRQ_MASK = 0; SYS_TIMER = 0; SYS_IRQ_STAT = 0x3F;
	if (!(flags & MVX_F_BOOTPIC)) { MV_BOOT_PICM = 0; for (int i = 0; i < MV_NWIN; i++) VID_WIN[i].ctrl = 0; }
	register uint32_t a_sp __asm__("a1") = stack;
	register uint32_t a_pc __asm__("a0") = entry;
	__asm__ volatile("move.l %0,%%sp\n\tjmp (%1)" : : "a"(a_sp), "a"(a_pc) : "memory");
}

static void say(const struct ver *bad, const struct ver *now)   /* «Malvina 0.11 не запустилась. Включаю прежнюю, 0.10.1» */
{
	char b[200];
	strcpy(b, "Malvina ");
	strcat(b, bad->show);
	strcat(b, ru ? START_S_FAIL_RU : START_S_FAIL);
	strcat(b, now->show);
	step(b, 0xFFFFFFFFu);
	dputs("start: "); dputs(bad->show); dputs(" did not start\n");
}
int main(void)
{
	int fell = 0, sys = SYS_IMAGE;
	uint32_t t0 = 0;
	look();
	safe = MV_BOOT_SAFEM == MV_BOOT_SAFEOK;
	MV_BOOT_SAFEM = 0;
	dputs("start: Malvina\n");
	if (f_mount(&fs[0], "0:", 1) != FR_OK) dputs("start: no image\n");
	version("0:/System/version.txt", &v_img);
	int l = -1;
	if (card()) {
		state_read();
		version("1:" SYS_DIR "/A/version.txt", &v_slot[SYS_A]);
		version("1:" SYS_DIR "/B/version.txt", &v_slot[SYS_B]);
		l = lang("1:/malvina/Settings/locale.cfg");
	}
	ru = (l < 0 ? lang("0:/System/Settings/locale.cfg") : l) == 1;
	if (state_at && !safe) {
		int prev = usable(st.prev) ? st.prev : SYS_IMAGE;
		sys = usable(st.slot) ? st.slot : prev;
		if (sys == st.slot && st.phase == SYS_TRY) { fell = 1; (void)state_put(SYS_BAD); }      /* not written: the same next time */
		if (sys == st.slot && (fell || st.phase == SYS_BAD)) sys = prev;
		if (fell) { say(&v_slot[st.slot], sys ? &v_slot[sys] : &v_img); t0 = mv_us(); }
		while (sys) {
			int r = load(sys);
			if (r > 0 && sys == st.slot && st.phase == SYS_NEW && !state_put(SYS_TRY)) r = 0;       /* no mark, no trial */
			if (r > 0) break;
			sys = r < 0 || sys == prev ? SYS_IMAGE : prev;
		}
	}
	if (!sys && load(SYS_IMAGE) < 1) {
		dputs("start: no system in the image\n");
		step("Malvina.mvx ?", 0xFFFFFFFFu);
		mv_blit_wait();
		while (mv_us() < CARD_US * 4) ;
		return 1;                       /* the ROM's menu */
	}
	while (fell && mv_us() - t0 < TOLD_US) ;
	go(sys);
	return 1;
}
