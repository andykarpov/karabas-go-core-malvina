/* Malvina OS: «Норка» (О59.3): the tiles' answer, see tilecore.h */
#include <string.h>
#include "tilecore.h"

static uint32_t be(const uint8_t *p, int k) { uint32_t v = 0; while (k--) v = v << 8 | *p++; return v; }
int32_t tc_record(const uint8_t *b, uint32_t n, uint32_t *zn, uint32_t *raw)
{
	*zn = *raw = 0;
	if (n < 4) return 0;
	uint32_t z = be(b, 4);
	if (!z) return 4;
	if (z > 40000) return -1;
	if (n < 6 + z) return 0;
	*zn = z;
	*raw = be(b + 4, 2);
	return *raw && *raw <= TC_RAW ? (int32_t)(6 + z) : -1;
}
int tc_info(const uint8_t *b, uint32_t n, struct tc_info *i)
{
	if (n < 26) return -1;
	i->sid = be(b, 4); i->seq = (uint16_t)be(b + 4, 2); i->flags = (uint16_t)be(b + 6, 2); i->y = be(b + 8, 4); i->w = (uint16_t)be(b + 12, 2);
	i->h = be(b + 14, 4); i->row = (uint16_t)be(b + 18, 2); i->rows = (uint16_t)be(b + 20, 2); i->cols = (uint16_t)be(b + 22, 2); i->no = (uint16_t)be(b + 24, 2);
	if (!i->h || i->h > 30000 || i->y > 30000 || !i->cols || i->cols > TC_COLS || i->w > i->cols * TC_T || i->w <= (i->cols - 1) * TC_T || !i->rows || i->row + i->rows > TC_ROWS) return -1;
	uint32_t at = 26, m = 2u * i->rows * i->cols;
	if (n - at < m + 2) return -1;
	i->map = b + at; at += m;
	i->ntitle = (uint16_t)be(b + at, 2); at += 2;
	if (n - at < i->ntitle + 2u) return -1;
	i->title = b + at; at += i->ntitle;
	i->nurl = (uint16_t)be(b + at, 2); at += 2;
	if (n - at < i->nurl || n - at - i->nurl != 12u * i->no) return -1;
	i->url = b + at;
	i->places = b + at + i->nurl;
	return 0;
}
int tc_slot(const struct tc_info *i, int k)
{
	uint32_t v = be(i->map + 2 * k, 2);
	return v <= TC_SLOTS ? (int)v : 0;
}
void tc_place(const struct tc_info *i, int k, struct tc_place *p)
{
	const uint8_t *b = i->places + 12 * k;
	p->x = (uint16_t)be(b, 2); p->y = be(b + 2, 4); p->w = (uint16_t)be(b + 6, 2); p->h = (uint16_t)be(b + 8, 2); p->kind = (uint16_t)be(b + 10, 2);
	if (p->y > 30000) p->y = 30000;
	if (p->kind < TC_PRESS || p->kind > TC_LIST) p->kind = TC_PRESS;
}
int tc_tile(const uint8_t *b, uint32_t n, int *slot, int *w, int *h, uint16_t *px)
{
	uint16_t lut[256];
	if (n < 8) return -1;
	uint32_t c = be(b + 6, 2), m;
	*slot = (int)be(b, 2); *w = (int)be(b + 2, 2); *h = (int)be(b + 4, 2);
	if (*slot >= TC_SLOTS || *w < 1 || *w > TC_T || *h < 1 || *h > TC_T || !c || c > 256) return -1;
	m = (uint32_t)(*w * *h);
	if (n != 8 + 2 * c + m) return -1;
	memset(lut, 0, sizeof lut);
	for (uint32_t k = 0; k < c; k++) lut[k] = (uint16_t)be(b + 8 + 2 * k, 2);
	b += 8 + 2 * c;
	while (m--) *px++ = lut[*b++];
	return 0;
}
static int before(const struct tc_place *a, const struct tc_place *b)   /* as they are read: a line of 8 pixels, then x */
{
	uint32_t p = a->y >> 3, q = b->y >> 3;
	return p != q ? p < q : a->x < b->x;
}
int tc_merge(struct tc_place *p, int *n, int max, const struct tc_info *i, int sel)
{
	struct tc_place s = { 0 };
	uint32_t y0 = (uint32_t)i->row * TC_T, y1 = y0 + (uint32_t)i->rows * TC_T;
	int m = 0;
	if (sel >= 0 && sel < *n) s = p[sel]; else sel = -1;
	for (int k = 0; k < *n; k++) if (p[k].y < y0 || p[k].y >= y1) p[m++] = p[k];
	for (int k = 0; k < i->no && m < max; k++) {
		struct tc_place q;
		tc_place(i, k, &q);
		int j = m++;                    /* they come sorted: near the end mostly */
		for (; j > 0 && before(&q, &p[j - 1]); j--) p[j] = p[j - 1];
		p[j] = q;
	}
	*n = m;
	if (sel < 0) return -1;
	for (int k = 0; k < m; k++) if (p[k].x == s.x && p[k].y == s.y && p[k].w == s.w && p[k].h == s.h && p[k].kind == s.kind) return k;
	return -1;
}
