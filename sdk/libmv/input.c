/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* libmv: keyboard and mouse events (Ф6.4). Polled: the INPUT registers are read when the program asks;
 * keys wait in the 16-event FIFO of the hardware, the mouse is a set of counters (nothing is lost). */
#include "mv.h"
#include "mv/hw.h"

static uint8_t down[32];                        /* key states, one bit per HID usage */
static uint8_t mods, caps, mouse_init;
static uint16_t mx, my, mw;
static uint8_t mb;
static int px = 400, py = 300;

/* US layout: usages 0x04.. (letters handled apart) */
static const char plain[] = "1234567890\n\033\b\t -=[]\\#;'`,./";
static const char shifted[] = "!@#$%^&*()\n\033\b\t _+{}|~:\"~<>?";

static int to_char(int k, int m)
{
	int shift = (m & MV_MOD_SHIFT) != 0;
	if (k >= 0x04 && k <= 0x1D) {
		if (m & MV_MOD_CTRL) return k - 0x04 + 1;
		return (shift ^ caps) ? 'A' + k - 0x04 : 'a' + k - 0x04;
	}
	if (k >= 0x1E && k <= 0x38) return (shift ? shifted : plain)[k - 0x1E];
	if (k == 0x4C) return 127;                  /* Delete */
	if (k >= 0x54 && k <= 0x63) return "/*-+\n1234567890."[k - 0x54];   /* keypad */
	return 0;
}

static int mod_bit(int k)
{
	switch (k) {
	case 0xE0: case 0xE4: return MV_MOD_CTRL;
	case 0xE1: case 0xE5: return MV_MOD_SHIFT;
	case 0xE2: case 0xE6: return MV_MOD_ALT;
	case 0xE3: case 0xE7: return MV_MOD_GUI;
	}
	return 0;
}

int mv_event_poll(mv_event_t *e)
{
	*e = (mv_event_t){ 0 };
	if (!mouse_init) { mx = MOUSE_X; my = MOUSE_Y; mw = MOUSE_WHEEL; mb = (uint8_t)MOUSE_BTN; mouse_init = 1; }
	while (KBD_COUNT) {
		uint16_t v = KBD_DATA;
		if (!v) break;
		int k = v & 0xFF, up = (v & 0x8000) != 0;
		if (up) { down[k >> 3] &= (uint8_t)~(1u << (k & 7)); mods &= (uint8_t)~mod_bit(k); }
		else {
			down[k >> 3] |= (uint8_t)(1u << (k & 7)); mods |= (uint8_t)mod_bit(k);
			if (k == 0x39) caps ^= 1;
		}
		/* a modifier released while the other one (left / right) is held stays on */
		if (up && mod_bit(k)) {
			int other = k < 0xE4 ? k + 4 : k - 4;
			if (down[other >> 3] & (1u << (other & 7))) mods |= (uint8_t)mod_bit(k);
		}
		e->type = up ? MV_EV_KEY_UP : MV_EV_KEY_DOWN;
		e->key = (uint8_t)k; e->mods = mods;
		e->ch = up ? 0 : to_char(k, mods);
		e->x = (int16_t)px; e->y = (int16_t)py; e->buttons = mb;
		return 1;
	}
	uint16_t x = MOUSE_X, y = MOUSE_Y, w = MOUSE_WHEEL;
	uint8_t b = (uint8_t)MOUSE_BTN;
	if (x != mx || y != my || w != mw || b != mb) {
		e->type = MV_EV_MOUSE;
		e->dx = (int16_t)(x - mx); e->dy = (int16_t)(y - my); e->wheel = (int16_t)(w - mw);
		e->buttons = b; e->mods = mods;
		mx = x; my = y; mw = w; mb = b;
		px += e->dx; py += e->dy;
		int sw = mv_screen_w(), sh = mv_screen_h();
		if (px < 0) px = 0;
		if (py < 0) py = 0;
		if (px >= sw) px = sw - 1;
		if (py >= sh) py = sh - 1;
		e->x = (int16_t)px; e->y = (int16_t)py;
		return 1;
	}
	return 0;
}

void mv_event_wait(mv_event_t *e) { while (!mv_event_poll(e)) ; }

int mv_key_pressed(int k) { return k >= 0 && k < 256 && (down[k >> 3] >> (k & 7) & 1); }

void mv_mouse_pos(int x, int y) { px = x; py = y; }

int mv_getchar(void)
{
	mv_event_t e;
	for (;;) {
		mv_event_wait(&e);
		if (e.type == MV_EV_KEY_DOWN && e.ch) return e.ch;
	}
}
