/* О63 o49bbs: apps/bbs/xfer.c on the PC: a sender and a receiver against each other through a line that spoils, loses and adds bytes,
 * and what goes wrong. Other people's programs: xfreal.py. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef XFC
#define XFC "xfer.c"
#endif
#include XFC

static int bad;
static void num(const char *what, long g, long want) { printf("%-72s %8ld %8ld %s\n", what, g, want, g == want ? "ok" : "WRONG"); if (g != want) bad++; }
struct side { struct xf x; uint8_t q[1 << 16]; uint32_t n; uint8_t *f; uint32_t size, got; int opened, closed, whole, full; };
static struct side S, R;
static int spoil, drop, extra;          /* one byte in so many */
static uint32_t now;
static void tx(void *c, const uint8_t *b, uint32_t n)
{
	struct side *me = c, *to = me == &S ? &R : &S;
	for (; n--; b++) {
		uint8_t v = *b;
		if (spoil && rand() % spoil == 0) v ^= (uint8_t)(1 << rand() % 8);
		if (drop && rand() % drop == 0) continue;
		if (to->n < sizeof to->q) to->q[to->n++] = v;
		if (extra && rand() % extra == 0 && to->n < sizeof to->q) to->q[to->n++] = (uint8_t)rand();
	}
}
static int op(void *c, const char *name, uint32_t size) { struct side *s = c; (void)name; (void)size; s->opened++; return s->full == 2 ? -1 : 0; }
static int wr(void *c, const uint8_t *b, uint32_t n)
{
	struct side *s = c;
	if (s->full == 1 && s->got > 500) return -1;
	memcpy(s->f + s->got, b, n);
	s->got += n;
	return 0;
}
static int cl(void *c, int whole) { struct side *s = c; s->closed++; s->whole = whole; return 0; }
static int32_t rd(void *c, uint32_t at, uint8_t *b, uint32_t n)
{
	struct side *s = c;
	if (s->full == 1 && at > 500) return -1;
	if (at >= s->size) return 0;
	if (n > s->size - at) n = s->size - at;
	if (n > 100) n = 100;                   /* a read may give less */
	memcpy(b, s->f + at, n);
	return (int32_t)n;
}
static void set(int proto, uint32_t size)
{
	static uint8_t a[200000], b[200000];
	const struct zm_io s = { tx, op, wr, cl, rd, &S }, r = { tx, op, wr, cl, rd, &R };
	int fs = S.full, fr = R.full;
	memset(&S, 0, sizeof S);
	memset(&R, 0, sizeof R);
	S.full = fs; R.full = fr;
	S.f = a; R.f = b;
	S.size = size;
	for (uint32_t i = 0; i < size; i++) a[i] = (uint8_t)(rand() >> 5);
	now = 1000;
	xf_recv(&R.x, &r, proto, "f", now);
	xf_send(&S.x, &s, proto, size, 1, now);
}
static void pass(struct side *s)
{
	static uint8_t t[1 << 16];
	uint32_t n = s->n;
	memcpy(t, s->q, n);
	s->n = 0;
	xf_feed(&s->x, t, n);
}
static void run(uint32_t ms) { for (uint32_t e = now + ms; now < e && (S.x.on || R.x.on); now += 20) { if (S.x.on) pass(&S); if (R.x.on) pass(&R); xf_tick(&S.x, now); xf_tick(&R.x, now); } }
static int same(int proto)
{
	uint32_t want = proto == XF_XMODEM ? (S.size + 127) / 128 * 128 : S.size;
	if (R.got != want || memcmp(R.f, S.f, S.size)) return 0;
	for (uint32_t i = S.size; i < want; i++) if (R.f[i] != 0x1A) return 0;
	return S.x.why == ZM_OK && R.x.why == ZM_OK && R.closed == 1 && R.whole;
}
int main(void)
{
	static const uint32_t L[] = { 1, 127, 128, 129, 247, 248, 249, 496, 497, 5000, 70000 };
	char t[100];
	srand(7);
	for (int p = 0; p < 2; p++) {
		const char *name = p ? "Punter" : "XMODEM";
		for (unsigned i = 0; i < sizeof L / sizeof L[0]; i++) {
			set(p, L[i]);
			run(3000000);
			snprintf(t, sizeof t, "%s: %lu bytes", name, (unsigned long)L[i]);
			num(t, same(p), 1);
		}
		int good = 0, lied = 0;
		for (int i = 0; i < 60; i++) {
			set(p, 3000);
			spoil = 2000; drop = i % 3 == 1 ? 3000 : 0; extra = i % 3 == 2 ? 3000 : 0;
			run(3000000);
			good += same(p);
			lied += R.x.why == ZM_OK && !(R.got >= S.size && !memcmp(R.f, S.f, S.size));
		}
		spoil = drop = extra = 0;
		snprintf(t, sizeof t, "%s: a bad line, 60 files: most come", name);
		num(t, good >= 50, 1);
		snprintf(t, sizeof t, "%s: ... none is called whole and is not", name);
		num(t, lied, 0);
		set(p, 70000);
		run(1000);
		xf_cancel(&R.x);
		run(100000);
		snprintf(t, sizeof t, "%s: cancelled: not kept, the sender ends", name);
		num(t, R.closed == 1 && !R.whole && R.x.why == ZM_CANCEL && !S.x.on && S.x.why != ZM_OK, 1);
		R.full = 1;
		set(p, 5000);
		run(100000);
		snprintf(t, sizeof t, "%s: the card is full", name);
		num(t, R.x.why == ZM_DISK && !R.whole && S.x.why != ZM_OK, 1);
		R.full = 2;
		set(p, 5000);
		snprintf(t, sizeof t, "%s: the file cannot be made", name);
		num(t, R.x.why == ZM_DISK && !R.closed, 1);
		R.full = 0;
		S.full = 1;
		set(p, 5000);
		run(100000);
		snprintf(t, sizeof t, "%s: the file cannot be read", name);
		num(t, S.x.why == ZM_DISK && R.x.why != ZM_OK && !R.whole, 1);
		S.full = 0;
		set(p, 500);
		S.x.on = 0;
		run(300000);
		snprintf(t, sizeof t, "%s: nobody there: it ends", name);
		num(t, R.x.why == ZM_SILENT && !R.whole, 1);
		set(p, 500);
		R.x.on = 0;
		run(300000);
		snprintf(t, sizeof t, "%s: nobody takes it: it ends", name);
		num(t, S.x.why == ZM_SILENT, 1);
	}
	set(XF_PUNTER, 500);
	while (S.x.on && R.x.on) run(20);
	xf_gone(&S.x);
	num("Punter: the BBS goes right after the last word: sent", S.x.why, ZM_OK);
	set(XF_PUNTER, 500);
	while (S.x.on && !(S.x.phase && S.x.seq == S_OFF)) run(20);
	num("... its text at once: not eaten", xf_feed(&S.x, (const uint8_t *)"\r\nDONE", 6), 0);
	num("... sent", S.x.why, ZM_OK);
	set(XF_PUNTER, 70000);
	run(5000);
	xf_gone(&S.x);
	num("... in the middle: not", S.x.why, ZM_PEER);
	num("Punter: the type", (set(XF_PUNTER, 10), run(100000), R.x.type), 1);
	set(XF_XMODEM, 1000);
	S.x.on = 0;
	R.x.t = R.x.t0 = now;
	S.n = 0;
	run(15000);
	int c = 0, nak = 0;
	for (uint32_t i = 0; i < S.n; i++) { c += S.q[i] == 'C'; nak += S.q[i] == NAK; }
	num("XMODEM: asks for the CRC first", c, 3);
	num("... then for the sum", nak > 0, 1);
	S.n = 0;
	uint8_t b[132] = { SOH, 1, 254 };
	for (int i = 0; i < 128; i++) b[3 + i] = (uint8_t)i;
	b[131] = sum8(b + 3, 128);
	xf_feed(&R.x, b, 132);
	num("... a block with it is taken", R.got == 128 && S.n == 1 && S.q[0] == ACK, 1);
	S.n = 0;
	xf_feed(&R.x, b, 132);
	num("... the same once more: answered, not written", R.got == 128 && S.n == 1 && S.q[0] == ACK, 1);
	b[1] = 3; b[2] = 252;
	xf_feed(&R.x, b, 132);
	num("... one that jumps: the end", R.x.why, ZM_ERRORS);
	set(XF_XMODEM, 1000);
	num("CAN CAN: the end, what follows is text", xf_feed(&R.x, (const uint8_t *)"\30\30text", 6), 2);
	num("... the other side's word", R.x.why, ZM_PEER);
	return bad != 0;
}
