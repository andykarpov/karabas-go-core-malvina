/* Malvina OS kernel (О47): what went wrong, on the screen itself (the debug port is seen by nobody at a board): a photo of
 * it tells where the system stands. Text in a strip at the foot of the screen, in the topmost window:
 *	a panic: always; the machine stops;
 *	while the system runs (only a system started from the boot screen: diag_on), looked at by the tick 4 times a second:
 *	  the start stands (О55: no new stage and no disk request for START_US; a slow one that goes on shows nothing until START_MAX):
 *	  its stage (K_PUB->stage) and the disk;
 *	  disk requests failing one after another for BAD_US; on the desktop: the wm task kept from the CPU, or not taking its input;
 *	  a task of the system crashed (stays).
 * Drawn by the CPU: the blitter may be what is stuck. The strip's video memory is the top 256 KB, kept from every program. */
#include <stdarg.h>
#include "kernel.h"
#include "mv/hw.h"
#include "kfont.h"

#define DIAG_W 800
#define DIAG_LH 16
#define DIAG_MAX 9                      /* lines */
#define START_US 12000000u
#define START_MAX 60000000u
#define BAD_US 5000000u
#define STUCK_US 10000000u
#define LOOK_TICKS 250

extern hw_win_t __mv_wm_hw[8] __attribute__((weak));    /* wm's copy of the registers (they are only written): put back after a strip */
static int diag_on, shown, lines, dead, crashed;
static uint16_t ticks;
static char crash_s[100];
static uint32_t bad_us, starved_us, input_us, input_tail, last_draw, start_us, start_blk;
static const char *start_stage;

static uint32_t boot_pic;               /* the ROM's screen: in layer 0 until wm writes the registers */
void k_diag_init(uint32_t pic) { diag_on = 1; boot_pic = pic; }

/* ---------------------------------------------------------------- text */
static char *fmt_num(char *p, char *e, uint32_t v, unsigned base, int width, char pad)
{
	char b[12];
	int n = 0;
	do { b[n++] = "0123456789abcdef"[v % base]; v /= base; } while (v);
	while (n < width && p < e) { *p++ = pad; width--; }
	while (n && p < e) *p++ = b[--n];
	return p;
}
static void fmt(char *p, uint32_t size, const char *f, va_list ap)      /* %s %d %u %x with 0 and a width */
{
	char *e = p + size - 1;
	for (; *f && p < e; f++) {
		if (*f != '%') { *p++ = *f; continue; }
		f++;
		char pad = ' ';
		int width = 0;
		if (*f == '0') { pad = '0'; f++; }
		while (*f >= '0' && *f <= '9') width = width * 10 + *f++ - '0';
		if (*f == 's') { const char *s = va_arg(ap, const char *); while (s && *s && p < e) *p++ = *s++; }
		else if (*f == 'd') { int32_t v = va_arg(ap, int32_t); if (v < 0) *p++ = '-'; p = fmt_num(p, e, v < 0 ? -(uint32_t)v : (uint32_t)v, 10, width, pad); }
		else p = fmt_num(p, e, va_arg(ap, uint32_t), *f == 'x' ? 16 : 10, width, pad);
	}
	*p = 0;
}
static const struct kglyph *glyph(uint32_t c)
{
	for (int i = 0; i < k_font.count; i++) if (k_font.g[i].code == c) return &k_font.g[i];
	return k_font.g;
}
static uint16_t grey(unsigned a, int bright)    /* the ink over the ground, a 0 .. 15 */
{
	unsigned r = 24 + a * (bright ? 15 : 13), g = 28 + a * (bright ? 15 : 13), b = 48 + a * (bright ? 9 : 12);
	return (uint16_t)((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3);
}
static void line(int n, int bright, const char *f, ...)         /* a line of the strip, its whole width */
{
	char t[200];
	uint16_t ink[16], bank = VID_VRAM_BANK;
	va_list ap;
	va_start(ap, f);
	fmt(t, sizeof t, f, ap);
	va_end(ap);
	for (unsigned a = 0; a < 16; a++) ink[a] = grey(a, bright);
	VID_VRAM_BANK = K_DIAG_VRAM >> 22;
	volatile uint16_t *row = (volatile uint16_t *)(0x800000u + (K_DIAG_VRAM & 0x3FFFFFu)) + (uint32_t)n * DIAG_LH * DIAG_W;
	for (uint32_t i = 0; i < DIAG_LH * DIAG_W; i++) row[i] = ink[0];
	int x = 8;
	for (const uint8_t *s = (const uint8_t *)t; *s;) {
		uint32_t c = *s++;
		if (c >= 0xC0 && *s) c = (c & 31) << 6 | (*s++ & 63);   /* Cyrillic: two bytes */
		const struct kglyph *g = glyph(c);
		if (x + g->adv > DIAG_W - 8) break;
		const unsigned char *d = k_font.data + g->off;
		for (int y = 0; y < g->h; y++, d += (g->w + 1) / 2) {
			int yy = y + g->yoff + 1;
			if (yy < 0 || yy >= DIAG_LH) continue;
			volatile uint16_t *q = row + yy * DIAG_W + x + g->xoff;
			for (int i = 0; i < g->w; i++) q[i] = ink[(i & 1 ? d[i / 2] : d[i / 2] >> 4) & 15];
		}
		x += g->adv;
	}
	VID_VRAM_BANK = bank;
}
static void pic_at(int i)
{
	volatile hw_win_t *v = &VID_WIN[i];
	v->x = 0; v->y = 0; v->w = 800; v->h = 600; v->base = boot_pic; v->stride = 1600; v->ctrl = 1 | WIN_ALPHA(255);
}
static void window(int n)               /* n lines shown at the foot; 0: gone */
{
	volatile hw_win_t *v = &VID_WIN[0];
	int wm = !boot_pic;                     /* wm has the registers */
	for (int i = 0; i < 8 && __mv_wm_hw; i++) wm |= __mv_wm_hw[i].ctrl & 1;
	if (!wm) pic_at(n ? 7 : 0);
	if (!n) {
		if (!wm) { VID_WIN[7].ctrl = 0; return; }
		hw_win_t *o = __mv_wm_hw;
		v->ctrl = 0;
		if (o && (o->ctrl & 1)) { v->x = o->x; v->y = o->y; v->w = o->w; v->h = o->h; v->base = o->base; v->stride = o->stride; v->ctrl = o->ctrl; }
		return;
	}
	int small = VID_MODE & 1;
	v->x = 0;
	v->y = (int16_t)((small ? 480 : 600) - n * DIAG_LH);
	v->w = small ? 640 : DIAG_W;
	v->h = (uint16_t)(n * DIAG_LH);
	v->base = K_DIAG_VRAM;
	v->stride = DIAG_W * 2;
	v->ctrl = 1 | WIN_ALPHA(255);
}
void k_diag_vbl(void) { if (shown) window(lines); }     /* wm may have written layer 0 */

/* ---------------------------------------------------------------- the disk's and the machine's state */
static void disk(int n)
{
	struct k_pub *p = K_PUB;
	line(n, 0, "Disk: %u requests, %u errors (%u in a row, last at %08x); %s %08x, %u ms; status %x", p->blk_n, p->blk_errs, p->blk_row, p->blk_bad,
	     p->blk_busy ? "waiting for" : "last", p->blk_lba, (p->blk_busy ? SYS_US - p->blk_us : p->blk_took) / 1000, BLK_STATUS);
}
static void state(int n)
{
	struct k_pub *p = K_PUB;
	struct k_task *c = p->cur, *w = k_find(p->input_task);
	line(n, 0, "Task '%s', forbid %d, interrupts %u, mask %02x; wm %d, pc %x; input %u ms ago", c ? c->name : "-", p->forbid, p->irqs, SYS_IRQ_MASK,
	     w ? w->state : -1, w ? w->ctx.pc : 0, (SYS_US - p->input_us) / 1000);
}

/* ---------------------------------------------------------------- the panic: interrupts masked, nothing of the system runs any more */
void k_diag_panic(const char *why, uint32_t vector, uint32_t pc, uint32_t sr, const uint16_t *f, uint32_t d0, uint32_t version, uint32_t patch)
{
	if (dead++) return;             /* a panic in here */
	struct k_task *c = K_PUB->cur;
	uint32_t s = (uint32_t)(k_time() / 1000000);
	int n = 0;
	line(n++, 1, "Malvina %u.%u.%u: система остановилась. Сфотографируйте это; F12: перезапуск.", version >> 8, version & 255, patch);
	line(n++, 1, "The system has stopped. Please take a photo of this; F12 restarts.");
	line(n++, 1, "PANIC %u: %s, at %08x, SR %04x, d0 %08x, %u:%02u:%02u", vector, why, pc, sr, d0, s / 3600, s / 60 % 60, s % 60);
	if (c) line(n++, 0, "Task %x '%s' state %d: PC %08x SR %04x USP %08x d0 %08x", c->id, c->name, c->state, c->ctx.pc, c->ctx.sr, c->ctx.usp, c->ctx.d[0]);
	else line(n++, 0, "No task (the idle)");
	line(n++, 0, "Frame %08x: %04x %04x %04x %04x %04x %04x %04x %04x %04x %04x %04x %04x", (uint32_t)f, f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7],
	     f[8], f[9], f[10], f[11]);
	disk(n++);
	state(n++);
	if (*crash_s) line(n++, 0, "%s", crash_s);
	else if (K_PUB->stage) line(n++, 0, "Start: %s", K_PUB->stage);
	for (int i = 0; i < 4; i++) VID_SPR[i].ctrl = 0;
	window(n);
}
void k_diag_crash(const struct k_task *t, const char *why, uint32_t vector)     /* a task's end by a crash (task.c) */
{
	const char *s = "Crash: '";
	char *p = crash_s, *e = crash_s + sizeof crash_s - 12;
	while (*s) *p++ = *s++;
	for (s = t->name; *s && p < e; ) *p++ = *s++;
	for (s = "', "; *s && p < e; ) *p++ = *s++;
	for (s = why; *s && p < e; ) *p++ = *s++;
	for (s = " at "; *s && p < e; ) *p++ = *s++;
	p = fmt_num(p, crash_s + sizeof crash_s - 1, t->ctx.pc, 16, 8, '0');
	*p = 0;
	(void)vector;
	if (t->flags & K_TF_SYSTEM) crashed = 1;
}

/* ---------------------------------------------------------------- the running system (the tick) */
static int long_for(uint32_t *since, int is, uint32_t us)       /* "is" for so long without a break */
{
	uint32_t now = SYS_US | 1;
	if (!is) { *since = 0; return 0; }
	if (!*since) *since = now;
	return now - *since >= us;
}
void k_diag_tick(uint64_t now)
{
	struct k_pub *p = K_PUB;
	if (!diag_on || dead || ++ticks < LOOK_TICKS) return;
	ticks = 0;
	struct k_task *w = k_find(p->input_task);
	const struct k_input *in = p->input;
	int tail_same = in && in->head != in->tail && in->tail == input_tail;
	if (in) input_tail = in->tail;
	int stands = p->stage && p->stage == start_stage && p->blk_n == start_blk;      /* since the last look */
	start_stage = p->stage;
	start_blk = p->blk_n;
	int starting = long_for(&start_us, stands, START_US) || (p->stage && now >= START_MAX);
	int bad = long_for(&bad_us, p->blk_row >= 8, BAD_US);
	int starved = long_for(&starved_us, !p->stage && w && w->state == T_READY, BAD_US);
	int stuck = long_for(&input_us, !p->stage && w && tail_same, STUCK_US);
	if (!starting && !bad && !starved && !stuck && !crashed) {
		if (shown) { shown = 0; window(0); }
		return;
	}
	if (shown && SYS_US - last_draw < 1000000) return;
	last_draw = SYS_US;
	uint32_t s = (uint32_t)(now / 1000000);
	const char *what = crashed ? "a part of the system has crashed" : starting ? "the start takes long" : bad ? "the disk does not answer" :
		starved ? "the desktop gets no processor time" : "the desktop does not answer";
	int n = 0;
	line(n++, 1, "Malvina: %s, %u s. %s%s", what, s, p->stage ? "Now: " : "Please take a photo.", p->stage ? p->stage : "");
	disk(n++);
	state(n++);
	if (*crash_s) line(n++, 0, "%s", crash_s);
	lines = n;
	shown = 1;
}
