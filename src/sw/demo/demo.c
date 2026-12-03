/* Ф1 boot ROM demo: wallpaper, three windows with soft shadows, a translucent dock, anti-aliased
 * text (Latin + Cyrillic), mouse cursor sprite; a window is dragged by its title with the mouse.
 * Everything drawn by the blitter into per-window buffers; moving = window registers at vblank. */
#include "../hw.h"
#include "../lib.h"
#include "../gfx.h"

#define SCR_W 800
#define SCR_H 600
#define TITLE_H 28

typedef struct { surf_t s; int x, y; uint16_t flags; const char *title; } window_t;

static window_t wall = { { 0x0000000, 1600, SCR_W, SCR_H }, 0, 0, 0, 0 };
static window_t wins[3] = {
	{ { 0x0100000, 2 * 420, 420, 260 }, 70, 70, WIN_SHADOW | WIN_ALPHA(255), "Malvina" },
	{ { 0x0200000, 2 * 360, 360, 220 }, 380, 200, WIN_SHADOW | WIN_ALPHA(255), "Файлы" },
	{ { 0x0300000, 2 * 300, 300, 150 }, 160, 360, WIN_SHADOW | WIN_ALPHA(255), "Часы" },
};
static window_t dock = { { 0x0400000, 2 * 520, 520, 56 }, 140, 530, WIN_SHADOW | WIN_ALPHA(200), 0 };
static int order[3] = { 0, 1, 2 };     /* order[0] = top window */

#define CURSOR_VRAM 0x1F00000u
static int cur_x = 400, cur_y = 300;
static uint16_t last_mx, last_my, last_btn;
static int drag = -1, drag_dx, drag_dy;

static volatile uint32_t ticks;        /* VBL count */
static volatile int need_regs = 1;

/* ---------------------------------------------------------------- drawing */

static void draw_window(window_t *w)
{
	surf_t *s = &w->s;
	gfx_gradv(s, 0, 0, s->w, TITLE_H, 0xFF4A6FA5, 0xFF2F4E7E);
	gfx_fill(s, 0, TITLE_H, s->w, s->h - TITLE_H, 0xFFF4F1EC);
	gfx_fill(s, 0, TITLE_H - 1, s->w, 1, 0xFF223A60);
	/* close / minimise dots */
	for (int i = 0; i < 2; i++)
		gfx_fill(s, s->w - 22 - i * 20, 9, 11, 11, i ? 0xFFE0B040 : 0xFFE06050);
	gfx_text(s, &font_bold, 12, 6, w->title, 0xFFFFFFFF);
}

static void body_malvina(void)
{
	surf_t *s = &wins[0].s;
	int y = TITLE_H + 12;
	gfx_text(s, &font_bold, 16, y, "Привет! Это Malvina.", 0xFF1B1B1F); y += 26;
	static const char *lines[] = {
		"Процессор 68000 (TG68K), 4 МБ быстрой памяти",
		"Видео 800×600, 65536 цветов, 32 МБ видеопамяти",
		"Окна собирает композитор — двигаются бесплатно",
		"Текст сглажен: глифы по 16 уровней альфы",
		"The quick brown fox jumps over the lazy dog.",
	};
	for (unsigned i = 0; i < sizeof lines / sizeof *lines; i++, y += 20)
		gfx_text(s, &font_ui, 16, y, lines[i], i == 4 ? 0xFF5A5A66 : 0xFF2A2A33);
	gfx_fill(s, 16, y + 10, 200, 28, 0xFF3D7BD9);
	int tw = gfx_text_width(&font_bold, "Кнопка");
	gfx_text(s, &font_bold, 16 + (200 - tw) / 2, y + 15, "Кнопка", 0xFFFFFFFF);
}

static void body_files(void)
{
	surf_t *s = &wins[1].s;
	static const char *names[] = { "Документы", "Картинки", "Музыка", "system.cfg", "readme.txt", "malvina.rom" };
	for (int i = 0; i < 6; i++) {
		int y = TITLE_H + 10 + i * 30;
		if (i == 2) gfx_fill(s, 6, y - 3, s->w - 12, 26, 0xFFCFE0F7);
		gfx_fill(s, 14, y + 2, 16, 14, i < 3 ? 0xFFE8B848 : 0xFF9AA4B4);
		gfx_text(s, &font_ui, 40, y, names[i], 0xFF20242C);
	}
}

static void body_clock(void)
{
	surf_t *s = &wins[2].s;
	char buf[40], *p = buf;
	uint32_t t = ticks / 60;
	gfx_fill(s, 0, TITLE_H, s->w, s->h - TITLE_H, 0xFFF4F1EC);
	p = fmt_dec(p, t / 60); *p++ = ':';
	if (t % 60 < 10) *p++ = '0';
	p = fmt_dec(p, t % 60);
	gfx_text(s, &font_bold, 20, TITLE_H + 20, "Время работы", 0xFF2A2A33);
	gfx_text(s, &font_bold, 20, TITLE_H + 48, buf, 0xFF3D7BD9);
	p = fmt_dec(buf, ticks); memcpy(p, " кадров", 14);
	gfx_text(s, &font_ui, 20, TITLE_H + 80, buf, 0xFF5A5A66);
}

static void draw_dock(void)
{
	surf_t *s = &dock.s;
	gfx_gradv(s, 0, 0, s->w, s->h, 0xFFFDFDFF, 0xFFD8DEE8);
	static const uint32_t icon[] = { 0xFF3D7BD9, 0xFFE8B848, 0xFF55B07A, 0xFFD9574B, 0xFF8E6CD0, 0xFF4BB8C8 };
	for (int i = 0; i < 6; i++)
		gfx_gradv(s, 20 + i * 84, 8, 40, 40, icon[i] | 0x00202020, icon[i]);
}

static void make_cursor(void)
{
	/* 32x32 ARGB4444 arrow: white body, dark outline, soft shadow */
	static uint16_t px[32 * 32];
	static const char *shape[] = {
		"X", "XX", "X.X", "X..X", "X...X", "X....X", "X.....X", "X......X", "X.......X", "X........X",
		"X.........X", "X......XXXXX", "X...X..X", "X..XX..X", "X.X  X..X", "XX   X..X", "X     X..X",
		"      X..X", "       XX",
	};
	for (unsigned y = 0; y < sizeof shape / sizeof *shape; y++)
		for (int x = 0; shape[y][x]; x++) {
			char c = shape[y][x];
			if (c == 'X') px[y * 32 + x] = 0xF222;
			else if (c == '.') px[y * 32 + x] = 0xFFFF;
			if (c != ' ' && y + 2 < 32 && x + 1 < 32 && !px[(y + 2) * 32 + x + 1])
				px[(y + 2) * 32 + x + 1] = 0x5000;
		}
	vram_write(CURSOR_VRAM, px, sizeof px);
}

/* ---------------------------------------------------------------- compositor */

static void set_regs(void)
{
	volatile hw_win_t *hw = VID_WIN;
	int n = 0;
	for (int i = 0; i < 3; i++) {
		window_t *w = &wins[order[i]];
		hw[n].x = (int16_t)w->x; hw[n].y = (int16_t)w->y; hw[n].w = w->s.w; hw[n].h = w->s.h;
		hw[n].base = w->s.base; hw[n].stride = w->s.stride;
		hw[n].ctrl = WIN_EN | WIN_RGB565 | w->flags;
		n++;
	}
	/* dock under the windows, wallpaper last */
	hw[n].x = (int16_t)dock.x; hw[n].y = (int16_t)dock.y; hw[n].w = dock.s.w; hw[n].h = dock.s.h;
	hw[n].base = dock.s.base; hw[n].stride = dock.s.stride; hw[n].ctrl = WIN_EN | dock.flags; n++;
	hw[VID_NWIN - 1].x = 0; hw[VID_NWIN - 1].y = 0; hw[VID_NWIN - 1].w = SCR_W; hw[VID_NWIN - 1].h = SCR_H;
	hw[VID_NWIN - 1].base = wall.s.base; hw[VID_NWIN - 1].stride = wall.s.stride; hw[VID_NWIN - 1].ctrl = WIN_EN | WIN_ALPHA(255);
	VID_SPR[0].x = (int16_t)cur_x; VID_SPR[0].y = (int16_t)cur_y;
	VID_SPR[0].base = CURSOR_VRAM; VID_SPR[0].ctrl = 1;
}

/* ---------------------------------------------------------------- input */

static void mouse(void)
{
	uint16_t mx = MOUSE_X, my = MOUSE_Y, b = MOUSE_BTN;
	int dx = (int16_t)(mx - last_mx), dy = (int16_t)(my - last_my);
	last_mx = mx; last_my = my;
	cur_x += dx; cur_y += dy;
	if (cur_x < 0) cur_x = 0;
	if (cur_y < 0) cur_y = 0;
	if (cur_x > SCR_W - 1) cur_x = SCR_W - 1;
	if (cur_y > SCR_H - 1) cur_y = SCR_H - 1;
	if ((b & 1) && !(last_btn & 1)) {          /* press: topmost window under the cursor */
		for (int i = 0; i < 3; i++) {
			window_t *w = &wins[order[i]];
			if (cur_x >= w->x && cur_x < w->x + w->s.w && cur_y >= w->y && cur_y < w->y + w->s.h) {
				int k = order[i];
				for (int j = i; j > 0; j--) order[j] = order[j - 1];
				order[0] = k;                    /* raise */
				if (cur_y < w->y + TITLE_H) { drag = k; drag_dx = cur_x - w->x; drag_dy = cur_y - w->y; }
				break;
			}
		}
	}
	if (!(b & 1)) drag = -1;
	if (drag >= 0) { wins[drag].x = cur_x - drag_dx; wins[drag].y = cur_y - drag_dy; }
	last_btn = b;
	need_regs = 1;
}

/* ---------------------------------------------------------------- interrupts */

void irq_dispatch(int level)
{
	uint16_t st = SYS_IRQ_STAT;
	if (level == 2 && (st & IRQ_INPUT)) {
		SYS_IRQ_STAT = IRQ_INPUT;
		while (KBD_COUNT) (void)KBD_DATA;
		mouse();
	}
	if (level == 4 && (st & IRQ_VBL)) {
		SYS_IRQ_STAT = IRQ_VBL;
		ticks++;
		if (need_regs) { set_regs(); need_regs = 0; }
	}
}

void exc_handler(uint32_t pc)
{
	dbg_puts("\nexception at "); dbg_hex(pc); dbg_puts("\n");
	SYS_DEBUG = 4;
	for (;;) ;
}

int main(void)
{
	dbg_puts("Malvina boot ROM demo, ID ");
	dbg_hex(SYS_ID);
	dbg_puts("\n");
	VID_MODE = 0;
	VID_BACKCOL = 0x202020;
	gfx_init();
	make_cursor();
	uint32_t t0 = SYS_US;
	gfx_gradv(&wall.s, 0, 0, SCR_W, SCR_H, 0xFF1D3B6E, 0xFF6B3A78);
	for (int i = 0; i < 3; i++) draw_window(&wins[i]);
	body_malvina();
	body_files();
	draw_dock();
	blt_wait();
	uint32_t t1 = SYS_US;
	dbg_puts("first screen drawn in "); dbg_dec(t1 - t0); dbg_puts(" us\n");
	set_regs();
	last_mx = MOUSE_X; last_my = MOUSE_Y;
	SYS_IRQ_MASK = IRQ_VBL | IRQ_INPUT;
	__asm__ volatile("move.w #0x2000,%%sr" ::: "cc");
	uint32_t shown = 0xFFFFFFFF;
	for (;;) {
		__asm__ volatile("stop #0x2000");
		if (ticks / 30 != shown) {        /* clock window: redraw twice a second */
			shown = ticks / 30;
			uint32_t a = SYS_US;
			body_clock();
			blt_wait();
			if (shown == 2) { dbg_puts("clock redraw "); dbg_dec(SYS_US - a); dbg_puts(" us\n"); }
		}
	}
}
