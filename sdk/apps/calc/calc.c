/* Malvina OS: /disk/Programs/Calculator.mvx, «Калькулятор» (Б1.1, the approved sketch docs/sketches/b11-calc.png).
 * Three modes (the menu «Вид», Ctrl+1/2/3; the window takes the mode's size): standard, scientific, programmer. The keys
 * are drawn here (gfx: the sketch's colours and sizes), the numbers are calccore.c's. The mouse: a key pressed and
 * released over it; the keyboard: digits, + - * /, Enter / = equals, Esc C, Backspace ⌫, Delete CE, F9 ±, ( ), ^, %;
 * the programmer's A-F, & | ^ ~ < > as AND OR XOR NOT << >>. Ctrl+C / Ctrl+V: the number to / from the clipboard.
 * The history (Ctrl+H): a window beside, the latest on top; a click puts its result back. The mode, the angle unit,
 * the base, the word, the groups and the history: /disk/System/Settings/calc.cfg (written at the end).
 * The texts: English, the catalog "calculator" (as the file: Calculator.mvx; ru: apps/calc/ru.cat). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "locale.h"
#include "l10n.h"
#include "calccore.h"
#include "cicon.h"

static mv_catalog_t *l10n_cat;

#define CFG "/disk/System/Settings/calc.cfg"
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_WHITE TH(0xFFFFFFFFu, TD_FIELD)
#define C_LINE TH(0xFF969EAAu, TD_LINE)              /* TK.LINE */
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_OFF TH(0xFF969AA0u, TD_OFF)
#define C_DIM TH(0xFF646A74u, TD_DIM)
#define C_SEP TH(0xFFD6DAE0u, TD_SEP)
#define C_HIST_SEL TH(0xFFE2E9F4u, TD_SEL)

enum { KD_NUM, KD_OP, KD_FN, KD_EQ, KD_OFF, KD_ON };
static const uint32_t K_TOP_D[] = { 0xFF3C4A64u, 0xFF32405Au, 0xFF2E384Cu, 0xFF5474AAu, 0xFF273144u, 0xFF4468A8u };
static const uint32_t K_BOT_D[] = { 0xFF2E3A50u, 0xFF283448u, 0xFF273144u, 0xFF3C5A8Cu, 0xFF242D3Fu, 0xFF34528Au };
static const uint32_t K_TOP[] = { 0xFFFFFFFFu, 0xFFECF0F7u, 0xFFF2F3F5u, 0xFF5474AAu, 0xFFF3F4F6u, 0xFFC4D2E8u };
static const uint32_t K_BOT[] = { 0xFFEEF0F4u, 0xFFDBE2EDu, 0xFFE2E5EAu, 0xFF3C5A8Cu, 0xFFEEEFF1u, 0xFFACC0DEu };

/* ---------------------------------------------------------------- the keys of a mode */
enum { A_KEY, A_DEG, A_RAD, A_GRAD, A_BITS8, A_BITS16, A_BITS32, A_SIGN, A_HEX, A_DEC, A_OCT, A_BIN, A_BIT };
struct key {
	int16_t x, y, w, h;
	uint8_t kind, px, act;          /* KD_*, the text's size, A_* */
	int16_t arg;                    /* A_KEY: the core's key; A_BIT: the bit */
	const char *text, *text2;       /* text2: with 2nd */
};
#define KEYS_MAX 96
static struct key keys[KEYS_MAX];
static int nkeys;
static int32_t cw, ch;                  /* the content */

static struct calc C;
static int grouping = 1;
static mv_win_t *w, *hw;                /* the window, the history's */
static mv_font_t *f12, *f13, *f14, *f16, *b16, *b20, *b24, *r10, *b10, *mb13;
static int hover = -1, pressed = -1;

static void add(int x, int y, int ww, int hh, int kind, int px, int act, int arg, const char *t, const char *t2)
{
	if (nkeys >= KEYS_MAX) return;
	keys[nkeys++] = (struct key){ (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh, (uint8_t)kind, (uint8_t)px, (uint8_t)act, (int16_t)arg, t, t2 };
}
static void K(int x, int y, int ww, int hh, int kind, int px, int key, const char *t) { add(x, y, ww, hh, kind, px, A_KEY, key, t, 0); }

static void mem_row(int x, int y, int width)
{
	static const int mk[5] = { K_MC, K_MR, K_MADD, K_MSUB, K_MS };
	static const char *mt[5] = { "MC", "MR", "M+", "M\xe2\x88\x92", "MS" };
	int kw = (width - 4 * 4) / 5;
	for (int k = 0; k < 5; k++) K(x + k * (kw + 4), y, kw, 24, KD_FN, 12, mk[k], mt[k]);
}

#define MINUS "\xe2\x88\x92"
#define TIMES "\xc3\x97"
#define DIVIDE "\xc3\xb7"
#define BACKSP "\xe2\x86\x90"
#define PLUSMINUS "\xc2\xb1"

static void layout_std(void)
{
	const int kw = 58, kh = 40, g = 4;
	cw = 4 * kw + 3 * g + 16;
	ch = 72 + 8 + 24 + 8 + 6 * kh + 5 * g + 16;
	mem_row(8, 88, cw - 16);
	static const struct { int k, kind; const char *t; } g6[6][4] = {
		{ { K_PCT, KD_FN, "%" }, { K_CE, KD_FN, "CE" }, { K_C, KD_FN, "C" }, { K_BACK, KD_FN, BACKSP } },
		{ { K_INV, KD_FN, "1/x" }, { K_SQR, KD_FN, "x\xc2\xb2" }, { K_SQRT, KD_FN, "\xe2\x88\x9ax" }, { K_DIV, KD_OP, DIVIDE } },
		{ { 7, KD_NUM, "7" }, { 8, KD_NUM, "8" }, { 9, KD_NUM, "9" }, { K_MUL, KD_OP, TIMES } },
		{ { 4, KD_NUM, "4" }, { 5, KD_NUM, "5" }, { 6, KD_NUM, "6" }, { K_SUB, KD_OP, MINUS } },
		{ { 1, KD_NUM, "1" }, { 2, KD_NUM, "2" }, { 3, KD_NUM, "3" }, { K_ADD, KD_OP, "+" } },
		{ { K_SIGN, KD_FN, PLUSMINUS }, { 0, KD_NUM, "0" }, { K_POINT, KD_NUM, "," }, { K_EQ, KD_EQ, "=" } },
	};
	for (int r = 0; r < 6; r++)
		for (int c = 0; c < 4; c++) K(8 + c * (kw + g), 120 + r * (kh + g), kw, kh, g6[r][c].kind, 16, g6[r][c].k, g6[r][c].t);
}

static const struct { int k, kind; const char *t; } NUM5[5][4] = {
	{ { K_CE, KD_FN, "CE" }, { K_C, KD_FN, "C" }, { K_BACK, KD_FN, BACKSP }, { K_DIV, KD_OP, DIVIDE } },
	{ { 7, KD_NUM, "7" }, { 8, KD_NUM, "8" }, { 9, KD_NUM, "9" }, { K_MUL, KD_OP, TIMES } },
	{ { 4, KD_NUM, "4" }, { 5, KD_NUM, "5" }, { 6, KD_NUM, "6" }, { K_SUB, KD_OP, MINUS } },
	{ { 1, KD_NUM, "1" }, { 2, KD_NUM, "2" }, { 3, KD_NUM, "3" }, { K_ADD, KD_OP, "+" } },
	{ { K_SIGN, KD_FN, PLUSMINUS }, { 0, KD_NUM, "0" }, { K_POINT, KD_NUM, "," }, { K_EQ, KD_EQ, "=" } },
};

static void layout_eng(void)
{
	const int kw = 54, kh = 36, g = 4, nx = 8 + 5 * (kw + g) + 12;
	cw = 9 * kw + 8 * g + 12 + 16;
	ch = 72 + 8 + 24 + 8 + 5 * kh + 4 * g + 16;
	add(8, 88, 50, 24, KD_FN, 12, A_DEG, 0, "DEG", 0);
	add(62, 88, 50, 24, KD_FN, 12, A_RAD, 0, "RAD", 0);
	add(116, 88, 50, 24, KD_FN, 12, A_GRAD, 0, "GRAD", 0);
	mem_row(nx, 88, 4 * kw + 3 * g);
	static const struct { int k; const char *t, *t2; } fn[5][5] = {
		{ { K_2ND, "2nd", 0 }, { K_PI, "\xcf\x80", 0 }, { K_E, "e", 0 }, { K_LP, "(", 0 }, { K_RP, ")", 0 } },
		{ { K_SIN, "sin", "asin" }, { K_COS, "cos", "acos" }, { K_TAN, "tan", "atan" }, { K_FACT, "n!", 0 }, { K_MOD, "mod", 0 } },
		{ { K_SQR, "x\xc2\xb2", "\xe2\x88\x9ax" }, { K_CUBE, "x\xc2\xb3", "\xc2\xb3\xe2\x88\x9ax" }, { K_POW, "x\xca\xb8", "\xca\xb8\xe2\x88\x9ax" },
		  { K_ABS, "|x|", 0 }, { K_EXP, "Exp", 0 } },
		{ { K_SQRT, "\xe2\x88\x9ax", 0 }, { K_CBRT, "\xc2\xb3\xe2\x88\x9ax", 0 }, { K_ROOT, "\xca\xb8\xe2\x88\x9ax", 0 }, { K_INV, "1/x", 0 }, { K_INT, "int", 0 } },
		{ { K_EXP10, "10\xcb\xa3", 0 }, { K_LOG, "log", "10\xcb\xa3" }, { K_EXPE, "e\xcb\xa3", 0 }, { K_LN, "ln", "e\xcb\xa3" }, { K_LOG2, "log\xe2\x82\x82", 0 } },
	};
	for (int r = 0; r < 5; r++)
		for (int c = 0; c < 5; c++) add(8 + c * (kw + g), 120 + r * (kh + g), kw, kh, KD_FN, 14, A_KEY, fn[r][c].k, fn[r][c].t, fn[r][c].t2);
	for (int r = 0; r < 5; r++)
		for (int c = 0; c < 4; c++) K(nx + c * (kw + g), 120 + r * (kh + g), kw, kh, NUM5[r][c].kind, 16, NUM5[r][c].k, NUM5[r][c].t);
}

static void layout_prog(void)
{
	const int kw = 54, kh = 34, g = 4;
	cw = 5 * kw + 4 * g + 16 + 264;
	ch = 396;
	add(8, 124, 60, 24, KD_FN, 12, A_BITS8, 0, "8", 0);
	add(72, 124, 60, 24, KD_FN, 12, A_BITS16, 0, "16", 0);
	add(136, 124, 60, 24, KD_FN, 12, A_BITS32, 0, 0, 0);           /* "32 бита": the catalog's */
	add(208, 124, 96, 24, KD_FN, 12, A_SIGN, 0, 0, 0);
	static const char *bn[4] = { "HEX", "DEC", "OCT", "BIN" };
	for (int k = 0; k < 4; k++) add(cw - 8 - (4 - k) * 54 + 4, 124, 50, 24, KD_FN, 12, A_HEX + k, 0, bn[k], 0);
	static const struct { int k, kind; const char *t; } pk[6][5] = {
		{ { 10, KD_NUM, "A" }, { K_SHL, KD_FN, "<<" }, { K_SHR, KD_FN, ">>" }, { K_CE, KD_FN, "CE" }, { K_BACK, KD_FN, BACKSP } },
		{ { 11, KD_NUM, "B" }, { K_AND, KD_FN, "AND" }, { K_OR, KD_FN, "OR" }, { K_XOR, KD_FN, "XOR" }, { K_DIV, KD_OP, DIVIDE } },
		{ { 12, KD_NUM, "C" }, { 7, KD_NUM, "7" }, { 8, KD_NUM, "8" }, { 9, KD_NUM, "9" }, { K_MUL, KD_OP, TIMES } },
		{ { 13, KD_NUM, "D" }, { 4, KD_NUM, "4" }, { 5, KD_NUM, "5" }, { 6, KD_NUM, "6" }, { K_SUB, KD_OP, MINUS } },
		{ { 14, KD_NUM, "E" }, { 1, KD_NUM, "1" }, { 2, KD_NUM, "2" }, { 3, KD_NUM, "3" }, { K_ADD, KD_OP, "+" } },
		{ { 15, KD_NUM, "F" }, { K_NOT, KD_FN, "NOT" }, { 0, KD_NUM, "0" }, { K_MOD, KD_FN, "mod" }, { K_EQ, KD_EQ, "=" } },
	};
	for (int r = 0; r < 6; r++)
		for (int c = 0; c < 5; c++) K(8 + c * (kw + g), 156 + r * (kh + g), kw, kh, pk[r][c].kind, 14, pk[r][c].k, pk[r][c].t);
	int bx = 8 + 5 * (kw + g) + 12, by = 156;
	for (int r = 0; r < 4; r++)
		for (int i = 0; i < 8; i++)
			add(bx + i * 30 + (i >= 4 ? 4 : 0), by + r * 52 + 16, 26, 26, KD_FN, 13, A_BIT, 31 - r * 8 - i, 0, 0);
}

static void layout(void)
{
	nkeys = 0;
	if (C.mode == CM_STD) layout_std();
	else if (C.mode == CM_ENG) layout_eng();
	else layout_prog();
}

/* ---------------------------------------------------------------- drawing */
static mv_surface_t *S;

static void fill(int x, int y, int ww, int hh, uint32_t c) { mv_rect_t r = { x, y, ww, hh }; mv_fill(S, &r, c); }
static void frame_cut(int x, int y, int ww, int hh, uint32_t c)
{
	fill(x + 1, y, ww - 2, 1, c);
	fill(x + 1, y + hh - 1, ww - 2, 1, c);
	fill(x, y + 1, 1, hh - 2, c);
	fill(x + ww - 1, y + 1, 1, hh - 2, c);
}
static mv_font_t *font_of(int px, int bold)
{
	if (bold) return px >= 24 ? b24 : px >= 20 ? b20 : b16;
	return px >= 16 ? f16 : px >= 14 ? f14 : px >= 13 ? f13 : f12;
}
static void text_mid(mv_font_t *f, int px, int x, int y, int ww, int hh, const char *s, uint32_t c)
{
	int tw = mv_text_width(f, s, -1);
	mv_text(S, f, x + (ww - tw) / 2, y + hh / 2 + px * 5 / 14, s, -1, c);
}

static int key_on(const struct key *k)
{
	switch (k->act) {
	case A_DEG: return C.angle == ANG_DEG;
	case A_RAD: return C.angle == ANG_RAD;
	case A_GRAD: return C.angle == ANG_GRAD;
	case A_BITS8: return C.bits == 8;
	case A_BITS16: return C.bits == 16;
	case A_BITS32: return C.bits == 32;
	case A_SIGN: return C.sign;
	case A_HEX: return C.base == 16;
	case A_DEC: return C.base == 10;
	case A_OCT: return C.base == 8;
	case A_BIN: return C.base == 2;
	case A_BIT: return k->arg < C.bits && (calc_bits_value(&C) >> k->arg) & 1;
	case A_KEY: return k->arg == K_2ND && C.inv;
	}
	return 0;
}
static int key_off(const struct key *k)
{
	if (k->act == A_BIT) return k->arg >= C.bits;
	if (k->act != A_KEY) return 0;
	if (C.mode == CM_PROG && k->arg < 16) return k->arg >= C.base;
	if (k->arg == K_MR) return !C.has_mem;
	if (k->arg == K_MC) return !C.has_mem;
	return 0;
}

static void draw_key(int i)
{
	const struct key *k = &keys[i];
	int kind = k->kind;
	if (key_off(k)) kind = KD_OFF;
	else if (key_on(k)) kind = KD_ON;
	uint32_t top = (th_look.dark ? K_TOP_D : K_TOP)[kind], bot = (th_look.dark ? K_BOT_D : K_BOT)[kind];
	if (kind != KD_OFF && i == pressed && i == hover) { top = TH(0xFFC4CCD8u, 0xFF1E2636u); bot = TH(0xFFD4DAE4u, 0xFF283246u); }
	else if (kind != KD_OFF && kind != KD_EQ && i == hover && pressed < 0) { top = TH(0xFFFCFDFFu, 0xFF4A5A78u); bot = TH(0xFFDEE7F5u, 0xFF3A4864u); }
	fill(k->x, k->y, k->w, k->h, C_PAGE);
	mv_rect_t r = { k->x + 1, k->y + 1, k->w - 2, k->h - 2 };
	mv_gradient(S, &r, top, bot);
	frame_cut(k->x, k->y, k->w, k->h, kind == KD_EQ ? 0xFF24385Cu : kind == KD_OFF ? TH(0xFFC8CCD2u, 0xFF364358u) : C_LINE);
	const char *t = C.inv && k->text2 ? k->text2 : k->text;
	char b[24];
	if (k->act == A_BIT) { snprintf(b, sizeof b, "%d", key_on(k)); t = b; }
	else if (k->act == A_BITS32) t = T(20, "32 bits");
	else if (k->act == A_SIGN) t = T(21, "signed");
	else if (k->act == A_KEY && k->arg == K_POINT) { b[0] = C.dec; b[1] = 0; t = b; }
	uint32_t tc = kind == KD_EQ ? 0xFFFFFFFFu : kind == KD_OFF ? C_OFF : C_TXT;
	mv_font_t *f = k->act == A_BIT ? mb13 : kind == KD_EQ ? b16 : font_of(k->px, 0);
	text_mid(f, k->px, k->x + (i == pressed && i == hover), k->y + (i == pressed && i == hover), k->w, k->h, t, tc);
}

/* the expression line cut from the left to width ("…" first) */
static const char *tail_fit(mv_font_t *f, const char *s, int width, char *buf, int size)
{
	if (mv_text_width(f, s, -1) <= width) return s;
	const char *p = s;
	while (*p) {
		p++;
		while (((unsigned char)*p & 0xC0) == 0x80) p++;
		snprintf(buf, (size_t)size, "\xe2\x80\xa6%s", p);
		if (mv_text_width(f, buf, -1) <= width) return buf;
	}
	return "";
}

static void draw_display(void)
{
	int x = 8, y = 8, dw = cw - 16, dh = C.mode == CM_PROG ? 108 : 72;
	fill(x, y, dw, dh, C_WHITE);
	mv_rect_t r = { x, y, dw, dh };
	mv_frame(S, &r, C_LINE);
	char cut[220], res[100];
	const char *e = tail_fit(f13, C.expr, dw - 20, cut, sizeof cut);
	mv_text(S, f13, x + dw - 10 - mv_text_width(f13, e, -1), y + 20, e, -1, C_DIM);
	if (C.err) snprintf(res, sizeof res, "%s", T(10, "Error"));
	else calc_result(&C, res, sizeof res);
	mv_font_t *f = b24;
	if (mv_text_width(f, res, -1) > dw - 20) f = b20;
	if (mv_text_width(f, res, -1) > dw - 20) f = b16;
	int by = C.mode == CM_PROG ? y + 48 : y + dh - 12;
	mv_text(S, f, x + dw - 10 - mv_text_width(f, res, -1), by, res, -1, C_TXT);
	if (C.mode == CM_PROG) {
		static const char *bn[4] = { "HEX", "DEC", "OCT", "BIN" };
		static const int bs[4] = { 16, 10, 8, 2 };
		for (int k = 0; k < 4; k++) {
			char v[100];
			if (C.err) v[0] = 0;
			else calc_int_text(&C, C.iv, bs[k], v, sizeof v);
			int cur = C.base == bs[k];
			uint32_t col = cur ? TH(0xFF3C5A8Cu, TD_ACC) : C_DIM;
			mv_text(S, cur ? b10 : r10, x + 10, y + 60 + k * 11 + 9, bn[k], -1, col);
			mv_text(S, cur ? b10 : r10, x + 44, y + 60 + k * 11 + 9, v, -1, col);
		}
	}
}

static void redraw(void)
{
	S = mv_win_surface(w);
	if (!S) return;
	fill(0, 0, cw, ch, C_PAGE);
	draw_display();
	for (int i = 0; i < nkeys; i++) draw_key(i);
	if (C.mode == CM_ENG) fill(8 + 5 * 58 + 4, 120, 1, 5 * 36 + 4 * 4, C_SEP);
	if (C.mode == CM_PROG) {
		int bx = 8 + 5 * 58 + 12, by = 156;
		fill(bx - 6, by, 1, 6 * 34 + 5 * 4, C_SEP);
		for (int rr = 0; rr < 4; rr++) {
			char s[8];
			snprintf(s, sizeof s, "%d", 31 - rr * 8);
			mv_text(S, r10, bx, by + rr * 52 + 10, s, -1, C_DIM);
			snprintf(s, sizeof s, "%d", 24 - rr * 8);
			mv_text(S, r10, bx + 7 * 30 + 4, by + rr * 52 + 10, s, -1, C_DIM);
		}
		mv_text(S, f12, bx, by + 4 * 52 + 14, T(22, "click a bit to toggle it"), -1, C_DIM);
	}
	mv_win_update(w, 0);
}

static void redraw_key(int i)
{
	if (i < 0 || i >= nkeys || !(S = mv_win_surface(w))) return;
	draw_key(i);
	mv_rect_t r = { keys[i].x, keys[i].y, keys[i].w, keys[i].h };
	mv_win_update(w, &r);
}

/* ---------------------------------------------------------------- the history */
#define HIST_MAX 20
static char hexpr[HIST_MAX][200], hres[HIST_MAX][64];
static double hval[HIST_MAX];          /* the result as a number: put back in any mode */
static int nhist;
#define HW 200
#define HROW 46

static void hist_draw(void)
{
	if (!hw) return;
	mv_surface_t *s = mv_win_surface(hw);
	if (!s) return;
	S = s;
	fill(0, 0, HW, ch, C_PAGE);
	int rows = (ch - 30) / HROW;
	for (int k = 0; k < nhist && k < rows; k++) {
		int y = 10 + k * HROW;
		if (k == 0) fill(4, y - 4, HW - 8, 42, C_HIST_SEL);
		char cut[220];
		const char *e = tail_fit(f12, hexpr[k], HW - 24, cut, sizeof cut);
		mv_text(s, f12, HW - 12 - mv_text_width(f12, e, -1), y + 12, e, -1, C_DIM);
		mv_text(s, b16, HW - 12 - mv_text_width(b16, hres[k], -1), y + 32, hres[k], -1, C_TXT);
	}
	if (!nhist) mv_text(s, f12, 10, 24, T(23, "No calculations yet"), -1, C_DIM);
	mv_text(s, f12, 10, ch - 12, T(24, "click: back into the calculation"), -1, C_DIM);
	mv_win_update(hw, 0);
	S = mv_win_surface(w);
}

static void hist_xy(int *x, int *y)    /* right of the window, 10 px off; no room: left of it */
{
	mv_rect_t o;
	struct mv_screen_info si = { .size = sizeof si };
	*x = *y = MV_WIN_CENTER;
	if (mv_win_rect(w, 0, &o)) return;
	mv_screen_info(&si);
	*x = o.x + o.w + 10;
	*y = o.y;
	if (si.work.w > 0 && *x + HW + 2 > si.work.x + si.work.w) {
		if (o.x - 10 - (HW + 2) >= si.work.x) *x = o.x - 10 - (HW + 2);
		else if (o.w + 10 + HW + 2 <= si.work.w) {     /* no room either side: the window moved left, both shown */
			int nx = si.work.x + si.work.w - (HW + 2) - 10 - o.w;
			mv_win_move(w, nx, o.y);
			*x = nx + o.w + 10;
		} else *x = si.work.x + si.work.w - (HW + 2);   /* too wide for both: over its edge */
	}
}

static void hist_place(void)
{
	if (!hw) return;
	int x, y;
	hist_xy(&x, &y);
	if (x != MV_WIN_CENTER) mv_win_move(hw, x, y);
	mv_rect_t c;
	if (mv_win_rect(hw, &c, 0) || c.h != ch) mv_win_resize(hw, HW, ch);   /* MV_EV_RESIZE draws it */
}

static void hist_toggle(void)
{
	if (hw) { mv_win_close(hw); hw = 0; return; }
	int x, y;
	hist_xy(&x, &y);
	struct mv_win_new n = { sizeof n, T(11, "History"), x, y, HW, ch, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	hw = mv_win_open(&n);
	hist_draw();
}

static void hist_take(void)
{
	char e[200], r[64];
	double v;
	if (!calc_take_history(&C, e, sizeof e, r, sizeof r, &v)) return;
	if (nhist == HIST_MAX) nhist--;
	memmove(hexpr + 1, hexpr, sizeof hexpr[0] * (size_t)nhist);
	memmove(hres + 1, hres, sizeof hres[0] * (size_t)nhist);
	memmove(hval + 1, hval, sizeof hval[0] * (size_t)nhist);
	hval[0] = v;
	snprintf(hexpr[0], sizeof hexpr[0], "%s", e);
	snprintf(hres[0], sizeof hres[0], "%s", r);
	nhist++;
	hist_draw();
}

/* ---------------------------------------------------------------- settings */
static char cfgbuf[HIST_MAX * 280 + 256];

static void cfg_read(void)
{
	int32_t fd = mv_open(CFG, MV_O_RDONLY, 0), n = fd < 0 ? fd : mv_read(fd, cfgbuf, sizeof cfgbuf - 1);
	if (fd >= 0) mv_close(fd);
	if (n <= 0) return;
	cfgbuf[n] = 0;
	for (char *ln = cfgbuf, *nl; *ln; ln = nl + 1) {
		if (!(nl = strchr(ln, '\n'))) nl = ln + strlen(ln) - 1;
		else *nl = 0;
		int v;
		if (sscanf(ln, "mode = %d", &v) == 1 && v >= CM_STD && v <= CM_PROG) C.mode = v;
		else if (sscanf(ln, "angle = %d", &v) == 1 && v >= 0 && v <= 2) C.angle = v;
		else if (sscanf(ln, "base = %d", &v) == 1 && (v == 16 || v == 10 || v == 8 || v == 2)) C.base = v;
		else if (sscanf(ln, "bits = %d", &v) == 1 && (v == 8 || v == 16 || v == 32)) C.bits = v;
		else if (sscanf(ln, "signed = %d", &v) == 1) C.sign = v != 0;
		else if (sscanf(ln, "groups = %d", &v) == 1) grouping = v != 0;
		else if (!strncmp(ln, "history = ", 10) && nhist < HIST_MAX) {
			char *tab = strchr(ln + 10, '\t'), *tab2 = tab ? strchr(tab + 1, '\t') : 0;
			if (!tab2) continue;
			*tab = *tab2 = 0;
			snprintf(hexpr[nhist], sizeof hexpr[0], "%s", ln + 10);
			snprintf(hres[nhist], sizeof hres[0], "%s", tab + 1);
			hval[nhist] = strtod(tab2 + 1, 0);
			nhist++;
		}
	}
}

static void cfg_write(void)
{
	int n = snprintf(cfgbuf, sizeof cfgbuf, "# the Calculator's settings (it writes them at its end)\nmode = %d\nangle = %d\nbase = %d\nbits = %d\nsigned = %d\ngroups = %d\n",
		C.mode, C.angle, C.base, C.bits, C.sign, grouping);
	for (int k = 0; k < nhist && n < (int)sizeof cfgbuf; k++)
		n += snprintf(cfgbuf + n, sizeof cfgbuf - (size_t)n, "history = %s\t%s\t%.17g\n", hexpr[k], hres[k], hval[k]);
	if (n > (int)sizeof cfgbuf - 1) n = (int)sizeof cfgbuf - 1;
	mv_mkdir("/disk/System/Settings", 0755);
	int32_t fd = mv_open(CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, cfgbuf, (uint32_t)n); mv_close(fd); }
}

/* ---------------------------------------------------------------- the menu */
enum { M_COPY = 1001, M_PASTE, M_STD, M_ENG, M_PROG, M_HIST, M_GROUPS, M_ABOUT };
static struct mv_menu_item menu[] = {   /* the texts at the start (the catalog's) */
	{ 0, 1, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_COPY, 0, 1, 0, 0x06, MV_MOD_CTRL, 0, 0 },        /* C */
	{ 0, M_PASTE, 0, 1, 0, 0x19, MV_MOD_CTRL, 0, 0 },       /* V */
	{ 0, 2, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_STD, 0, 1, 0, 0x1E, MV_MOD_CTRL, 0, 0 },         /* 1 */
	{ 0, M_ENG, 0, 1, 0, 0x1F, MV_MOD_CTRL, 0, 0 },
	{ 0, M_PROG, 0, 1, 0, 0x20, MV_MOD_CTRL, 0, 0 },
	{ 0, 90, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_HIST, 0, 1, 0, 0x0B, MV_MOD_CTRL, 0, 0 },        /* H */
	{ 0, M_GROUPS, 0, 1, 0, 0, 0, 0, 0 },
	{ 0, 3, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_ABOUT, 0, 1, 0, 0, 0, 0, 0 },
};
#define NMENU (sizeof menu / sizeof menu[0])

static void menu_marks(void)
{
	mv_win_menu_state(w, M_STD, C.mode == CM_STD ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_ENG, C.mode == CM_ENG ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_PROG, C.mode == CM_PROG ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_HIST, hw ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_GROUPS, grouping ? MV_MENU_CHECKED : 0);
}

static const char *title_of(int mode)
{
	return mode == CM_ENG ? T(12, "Calculator \xe2\x80\x94 scientific") : mode == CM_PROG ? T(13, "Calculator \xe2\x80\x94 programmer") : T(0, "Calculator");
}

static void set_mode(int mode)
{
	calc_mode(&C, mode);
	layout();
	hover = pressed = -1;
	mv_win_title(w, title_of(mode));
	mv_win_resize(w, cw, ch);           /* MV_EV_RESIZE redraws */
	struct mv_screen_info si = { .size = sizeof si };
	mv_rect_t o;
	mv_screen_info(&si);
	if (mv_win_rect(w, 0, &o) == 0 && si.work.w > 0) {        /* grown: kept on the screen */
		int x = o.x, y = o.y;
		if (x + o.w > si.work.x + si.work.w) x = si.work.x + si.work.w - o.w;
		if (y + o.h > si.work.y + si.work.h) y = si.work.y + si.work.h - o.h;
		if (x < si.work.x) x = si.work.x;
		if (y < si.work.y) y = si.work.y;
		if (x != o.x || y != o.y) mv_win_move(w, x, y);
	}
	hist_place();
	hist_draw();
	menu_marks();
	redraw();
}

static void about(void)
{
	struct mv_win_new n = { sizeof n, T(31, "About"), MV_WIN_CENTER, MV_WIN_CENTER, 318, 144, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&n);
	if (!d) return;
	mv_ui_t *u = mv_ui_new(d);
	mv_font_t *b13 = mv_font_open(0, TH_PX(13), MV_FONT_BOLD);
	mv_surface_t *ic = mv_surface_new(48, 48, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	int32_t ok = -1;
	if (u) {
		struct mv_ui_item it = { sizeof it, MV_UI_BUTTON, MV_UI_DEFAULT, 318 - 96, 144 - 40, 80, 0, 0, 0, 0, "OK", 0, 0, 0, 0, 0 };
		ok = mv_ui_add(u, &it);
		mv_ui_draw(u);
	}
	mv_surface_t *s = mv_win_surface(d);
	if (s) {
		if (ic) { mv_put(ic, 0, 0, cicon48, 48, 48, 96, MV_FMT_ARGB4444); mv_blend(s, 16, 16, ic, 0); }
		mv_text(s, b13, 80, 34, T(0, "Calculator"), -1, C_TXT);
		mv_text(s, f13, 80, 54, T(32, "Standard, scientific, programmer"), -1, C_DIM);
		mv_text(s, f13, 80, 72, "Malvina, 2026", -1, C_DIM);
		mv_win_update(d, 0);
	}
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	for (;;) {
		int got = mv_event(&e, u ? mv_ui_timeout(u) : MV_FOREVER) == 1;
		if (got && e.win != d) continue;                /* modal */
		if (got && e.type == MV_EV_CLOSE) break;
		if (got && e.type == MV_EV_KEY_DOWN && (e.key == 0x29 || e.key == 0x28)) break;
		if (u && mv_ui_event(u, got ? &e : 0, &a) == 1 && a.id == ok && a.what == MV_UI_PRESS) break;
	}
	if (ic) mv_surface_free(ic);
	if (u) mv_ui_free(u);
	mv_win_close(d);
	redraw();
}

/* ---------------------------------------------------------------- input */
static void press(int key)
{
	calc_key(&C, key);
	hist_take();
	redraw();
}

static void act(int i)
{
	const struct key *k = &keys[i];
	if (key_off(k)) return;
	switch (k->act) {
	case A_KEY: calc_key(&C, k->arg); hist_take(); break;
	case A_DEG: C.angle = ANG_DEG; break;
	case A_RAD: C.angle = ANG_RAD; break;
	case A_GRAD: C.angle = ANG_GRAD; break;
	case A_BITS8: calc_bits(&C, 8, C.sign); break;
	case A_BITS16: calc_bits(&C, 16, C.sign); break;
	case A_BITS32: calc_bits(&C, 32, C.sign); break;
	case A_SIGN: calc_bits(&C, C.bits, !C.sign); break;
	case A_HEX: calc_base(&C, 16); break;
	case A_DEC: calc_base(&C, 10); break;
	case A_OCT: calc_base(&C, 8); break;
	case A_BIN: calc_base(&C, 2); break;
	case A_BIT: calc_toggle_bit(&C, k->arg); break;
	}
	redraw();
}

static int key_at(int x, int y)
{
	for (int i = 0; i < nkeys; i++)
		if (x >= keys[i].x && x < keys[i].x + keys[i].w && y >= keys[i].y && y < keys[i].y + keys[i].h) return i;
	return -1;
}

/* a HID key (no Ctrl / Alt / GUI) -> the core's key, -1 none */
static int key_of(uint32_t hid, int sh)
{
	int prog = C.mode == CM_PROG;
	if (hid >= 0x1E && hid <= 0x27 && !sh) return hid == 0x27 ? 0 : (int)hid - 0x1D;     /* 1..9, 0 */
	if (hid >= 0x59 && hid <= 0x62) return hid == 0x62 ? 0 : (int)hid - 0x58;           /* the keypad */
	if (prog && hid >= 0x04 && hid <= 0x09 && !sh) return 10 + (int)hid - 0x04;          /* A..F */
	switch (hid) {
	case 0x28: case 0x58: return K_EQ;                      /* Enter */
	case 0x29: return K_C;                                  /* Esc */
	case 0x2A: return K_BACK;
	case 0x4C: return K_CE;                                 /* Delete */
	case 0x42: return K_SIGN;                               /* F9 */
	case 0x54: return K_DIV;
	case 0x55: return K_MUL;
	case 0x56: return K_SUB;
	case 0x57: return K_ADD;
	case 0x63: return prog ? -1 : K_POINT;
	case 0x36: return sh ? (prog ? K_SHL : -1) : prog ? -1 : K_POINT;   /* , < */
	case 0x37: return sh ? (prog ? K_SHR : -1) : prog ? -1 : K_POINT;   /* . > */
	case 0x38: return sh ? -1 : K_DIV;                      /* / */
	case 0x2D: return sh ? -1 : K_SUB;                      /* - */
	case 0x2E: return sh ? K_ADD : K_EQ;                    /* = + */
	case 0x25: return sh ? K_MUL : -1;                      /* 8 * */
	case 0x26: return sh ? K_LP : -1;                       /* 9 ( */
	case 0x27: return sh ? K_RP : -1;                       /* 0 ) */
	case 0x23: return sh ? (prog ? K_XOR : K_POW) : -1;     /* 6 ^ */
	case 0x22: return sh ? (prog ? K_MOD : K_PCT) : -1;     /* 5 % */
	case 0x24: return sh && prog ? K_AND : -1;              /* 7 & */
	case 0x31: return sh && prog ? K_OR : -1;               /* \ | */
	case 0x35: return sh && prog ? K_NOT : -1;              /* ` ~ */
	}
	return -1;
}

static void copy(void)
{
	char b[80];
	int n = calc_copy(&C, b, sizeof b);
	if (n > 0) mv_clip_put("text/plain", b, (uint32_t)n);
}

static void paste(void)
{
	char b[80];
	int n = mv_clip_get("text/plain", b, sizeof b - 1);
	if (n <= 0 || n >= (int)sizeof b) return;
	b[n] = 0;
	if (calc_paste(&C, b) == 0) redraw();
}

static void locale_marks(void)          /* the language's marks: its catalog's (as Files' sizes) */
{
	C.dec = T(14, "0.5")[1];          /* the mark in it */
	C.grp = grouping ? T(15, "1,000")[1] : 0;
}

static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&f12, 0, 12, 0);
	th_font(&f13, 0, 13, 0);
	th_font(&f14, 0, 14, 0);
	th_font(&f16, 0, 16, 0);
	th_font(&b16, 0, 16, MV_FONT_BOLD);
	th_font(&b20, 0, 20, MV_FONT_BOLD);
	th_font(&b24, 0, 24, MV_FONT_BOLD);
	th_font(&r10, 0, 10, 0);
	th_font(&b10, 0, 10, MV_FONT_BOLD);
	th_font(&mb13, "Malvina Mono", 13, MV_FONT_BOLD);
}
int main(int argc, char **argv)
{
	(void)argc; (void)argv;
	l10n_cat = mv_cat_open("calculator");   /* named as its file (mvx2_local_name: the top bar, the menus) */
	menu[0].text = T(1, "Edit");
	menu[1].text = T(2, "Copy");
	menu[2].text = T(3, "Paste");
	menu[3].text = T(4, "View");
	menu[4].text = T(5, "Standard");
	menu[5].text = T(6, "Scientific");
	menu[6].text = T(7, "Programmer");
	menu[8].text = T(11, "History");
	menu[9].text = T(8, "Digit grouping");
	menu[10].text = T(30, "Help");
	menu[11].text = T(31, "About");
	calc_init(&C, CM_STD, '.', ' ');
	C.base = 16;                        /* the programmer's: HEX first (the sketch) */
	cfg_read();
	int mode = C.mode;
	C.mode = CM_STD;
	locale_marks();
	calc_mode(&C, mode);
	th_take();
	fonts();
	layout();
	struct mv_win_new n = { sizeof n, title_of(C.mode), MV_WIN_CENTER, MV_WIN_CENTER, cw, ch, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	if (!(w = mv_win_open(&n))) return 1;
	mv_win_menu(w, menu, NMENU);
	redraw();
	menu_marks();
	struct mv_event e = { .size = sizeof e };
	for (;;) {
		if (mv_event(&e, MV_FOREVER) != 1) continue;
		if (th_new()) { fonts(); redraw(); if (hw) hist_draw(); }
		if (e.win == hw && hw) {
			if (e.type == MV_EV_CLOSE) { mv_win_close(hw); hw = 0; menu_marks(); }
			else if (e.type == MV_EV_RESIZE) hist_draw();   /* a new surface */
			else if (e.type == MV_EV_BUTTON_DOWN && e.button == 1) {
				int k = (e.y - 6) / HROW;
				if (k >= 0 && k < nhist && e.y < ch - 30) { calc_put(&C, hval[k]); redraw(); }
				continue;
			}
			if (e.type != MV_EV_KEY_DOWN) continue;
			e.win = w;                      /* its keys: the calculator's (it takes the focus when opened) */
		}
		if (e.win != w) continue;
		switch (e.type) {
		case MV_EV_CLOSE: goto out;
		case MV_EV_RESIZE: redraw(); break;
		case MV_EV_MOVE: hist_place(); break;
		case MV_EV_MENU:
			switch (e.key) {
			case M_COPY: copy(); break;
			case M_PASTE: paste(); break;
			case M_STD: set_mode(CM_STD); break;
			case M_ENG: set_mode(CM_ENG); break;
			case M_PROG: set_mode(CM_PROG); break;
			case M_HIST: hist_toggle(); menu_marks(); break;
			case M_GROUPS: grouping = !grouping; locale_marks(); menu_marks(); redraw(); break;
			case M_ABOUT: about(); break;
			}
			break;
		case MV_EV_KEY_DOWN: {
			if (e.mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI)) break;
			int k = key_of(e.key, (e.mods & MV_MOD_SHIFT) != 0);
			if (k >= 0) press(k);
			break;
		}
		case MV_EV_MOUSE_MOVE: {
			int i = key_at(e.x, e.y);
			if (i != hover) { int o = hover; hover = i; redraw_key(o); redraw_key(i); }
			break;
		}
		case MV_EV_LEAVE: { int o = hover; hover = -1; redraw_key(o); break; }
		case MV_EV_BUTTON_DOWN:
			if (e.button != 1) break;
			pressed = key_at(e.x, e.y);
			hover = pressed;
			redraw_key(pressed);
			break;
		case MV_EV_BUTTON_UP: {
			if (e.button != 1 || pressed < 0) break;
			int i = pressed, in = key_at(e.x, e.y) == i;
			pressed = -1;
			if (in) act(i);
			else redraw_key(i);
			break;
		}
		}
	}
out:
	cfg_write();
	if (hw) mv_win_close(hw);
	mv_win_close(w);
	return 0;
}
