/* О52 o49bbs: apps/bbs/zmodem.c on the PC: its two sides against each other over a line that damages, loses, stops; headers as
 * the paper's programs write them. ZMC: the source (a mutant's), included: its own functions make the other side's headers. */
#include <stdlib.h>
#include ZMC

static int bad;
static void ok(const char *what, long g, long want)
{
	printf("%-74s %s\n", what, g == want ? "ok" : "WRONG");
	if (g != want) { printf("  got %ld, want %ld\n", g, want); bad++; }
}

/* ---------------------------------------------------------------- a side: what it has, what it got, the line from it */
#define BIG 200000
struct side {
	struct zm z;
	uint8_t line[1 << 20], got[BIG], *src;
	uint32_t w, r, ngot, total, nsrc;
	int opened, closed, whole, refuse, full, bad_end;
	uint8_t all[1 << 21];
	uint32_t nall;
	char name[200], names[400];
	uint8_t kept[4][BIG];
	uint32_t nkept[4];
};
static struct side A, B;                /* A sends, B receives */
static void s_send(void *c, const uint8_t *b, uint32_t n)
{
	struct side *s = c;
	for (; n; n--, b++) {
		s->line[s->w++ % sizeof s->line] = *b;
		if (s->nall < sizeof s->all) s->all[s->nall++] = *b;
	}
}
static int s_open(void *c, const char *name, uint32_t size)
{
	struct side *s = c;
	if (s->refuse) return s->refuse;
	snprintf(s->name, sizeof s->name, "%s", name);
	snprintf(s->names + strlen(s->names), sizeof s->names - strlen(s->names), "%s:%u ", name, (unsigned)size);
	s->opened++;
	s->ngot = 0;
	return 0;
}
static int s_write(void *c, const uint8_t *b, uint32_t n)
{
	struct side *s = c;
	if (s->full || s->ngot + n > BIG) return -1;
	memcpy(s->got + s->ngot, b, n);
	s->ngot += n;
	return 0;
}
static int s_close(void *c, int whole)
{
	struct side *s = c;
	s->closed++;
	if (whole && s->bad_end) return -1;
	if (whole && s->whole < 4) { memcpy(s->kept[s->whole], s->got, s->ngot); s->nkept[s->whole] = s->ngot; }
	s->whole += whole;
	return 0;
}
static int32_t s_read(void *c, uint32_t at, uint8_t *b, uint32_t n)
{
	struct side *s = c;
	if (at > s->nsrc) return -1;
	if (n > s->nsrc - at) n = s->nsrc - at;
	memcpy(b, s->src + at, n);
	return (int32_t)n;
}
static struct zm_io io(struct side *s) { return (struct zm_io){ s_send, s_open, s_write, s_close, s_read, s }; }

static uint8_t file[BIG];
static uint32_t now;
static int damage, lose, cut_at;        /* 1 byte of so many damaged / lost; the bytes after which the line is cut */
static uint32_t passed;
static void carry(struct side *from, struct side *to, int max)
{
	uint8_t b[700];
	uint32_t n = 0, left = from->w - from->r;
	if (left > (uint32_t)max) left = (uint32_t)max;
	for (uint32_t i = 0; i < left; i++) {
		uint8_t c = from->line[from->r++ % sizeof from->line];
		if (cut_at && passed >= (uint32_t)cut_at) continue;
		if (++passed < 40) { b[n++] = c; continue; }    /* the first header: seen by bbscore.c, whole */
		if (lose && rand() % lose == 0) continue;
		if (damage && rand() % damage == 0) c ^= (uint8_t)(1 << rand() % 8);
		b[n++] = c;
	}
	if (n) zm_feed(&to->z, b, n);
}
static void run(void)                   /* until both have ended */
{
	for (long k = 0; k < 4000000 && (A.z.on || B.z.on); k++) {
		int any = A.w != A.r || B.w != B.r;
		carry(&A, &B, 1 + rand() % 700);
		carry(&B, &A, 1 + rand() % 700);
		if (A.w - A.r < 3000 && zm_pump(&A.z)) any = 1;
		now += any ? 1 : 50;
		zm_tick(&A.z, now);
		zm_tick(&B.z, now);
	}
}
static void fresh(uint32_t n)
{
	memset(&A, 0, sizeof A);
	memset(&B, 0, sizeof B);
	damage = lose = cut_at = 0;
	passed = 0;
	A.src = file;
	A.nsrc = n;
	struct zm_io ia = io(&A), ib = io(&B);
	zm_send(&A.z, &ia, "my file.zip", n, 0x65000000, now);
	zm_start(&B.z, &ib, ZM_RECV, now);
}
static int same(uint32_t n) { return B.whole == 1 && B.nkept[0] == n && !memcmp(B.kept[0], file, n); }
static int has(const struct side *s, const char *t, uint32_t n)
{
	for (uint32_t i = 0; i + n <= s->nall; i++) if (!memcmp(s->all + i, t, n)) return 1;
	return 0;
}
#define HAS(s, t) has(s, t, sizeof(t) - 1)
/* the other side by hand: a header, a subpacket as z's own functions write them */
static struct side H;
static void hand(int wide) { memset(&H, 0, sizeof H); struct zm_io i = io(&H); zm_start(&H.z, &i, ZM_SEND, now); H.z.caps = wide ? CANFC32 : 0; }
static void hh(int type, uint32_t v) { flush(&H.z); hex(&H.z, type, v); }
static void to(struct side *s)
{
	flush(&H.z);
	uint8_t b[20000];
	uint32_t n = 0;
	while (H.r != H.w) b[n++] = H.line[H.r++ % sizeof H.line];
	zm_feed(&s->z, b, n);
}

int main(void)
{
	srand(7);
	for (uint32_t i = 0; i < BIG; i++) file[i] = (uint8_t)(i % 5000 < 700 ? i : i % 5000 < 900 ? 0x18 : i % 5000 < 1100 ? (uint8_t)"\r\0@\r\n\xFF\x11\x13"[i % 8] : (uint32_t)rand());

	/* the headers, as rz and sz write them */
	fresh(100000);
	run();
	ok("a file there: whole, the same", same(100000), 1);
	ok("both sides: it went well", A.z.why == ZM_OK && B.z.why == ZM_OK && A.z.files == 1 && B.z.files == 1, 1);
	ok("ZRQINIT as sz's", HAS(&A, "**\x18" "B00000000000000\r\n\x11"), 1);
	ok("ZRINIT as rz's: both ways, 32 bits", HAS(&B, "**\x18" "B0100000023be50\r\n\x11"), 1);
	ok("ZFIN as sz's, no XON", HAS(&A, "**\x18" "B0800000000022d\r\nOO"), 1);
	ok("ZRPOS 0", HAS(&B, "**\x18" "B0900000000a87c\r\n\x11"), 1);
	ok("the name without spaces, the size", strcmp(B.names, "my_file.zip:100000 "), 0);
	ok("no bare XON, XOFF, CR in the file's bytes", !has(&A, "\x13", 1) && !has(&A, "\x91", 1) && !has(&A, "\x93", 1), 1);
	uint32_t crs = 0, lfs = 0;
	for (uint32_t i = 0; i + 1 < A.nall; i++) if (A.all[i] == 13) { crs++; lfs += A.all[i + 1] == 10; }
	ok("a CR in a header's end only", crs == lfs && crs < 8, 1);
	ok("no answers in between: a stream", B.nall < 200, 1);

	fresh(0);
	run();
	ok("an empty file", same(0) && A.z.why == ZM_OK, 1);
	static const uint32_t N[] = { 1, 1023, 1024, 1025, 8192, 65536 };
	int all = 0;
	for (int i = 0; i < 6; i++) { fresh(N[i]); run(); all += same(N[i]); }
	ok("1, 1023, 1024, 1025, 8192, 65536 bytes", all, 6);

	/* a bad line */
	int whole = 0, lies = 0, ends = 0;
	for (int k = 0; k < 60; k++) {
		fresh(20000 + (uint32_t)k * 517);
		if (k & 1) lose = 3000 + k * 100; else damage = 3000 + k * 100;
		run();
		whole += same(A.nsrc);
		if (!same(A.nsrc)) printf("  %d: %s 1 of %d: %d %d at %u of %u, errors %d %d, tries %d %d\n", k, lose ? "lost" : "damaged", lose + damage, A.z.why, B.z.why, (unsigned)B.z.pos, (unsigned)A.nsrc, A.z.errs, B.z.errs, A.z.tries, B.z.tries);
		ends += !A.z.on && !B.z.on;
		lies += B.whole && !same(A.nsrc);
		lies += B.z.why == ZM_OK && B.z.files != B.whole;
	}
	ok("60 bad lines: never a wrong file called whole", lies, 0);
	ok("... all ended", ends, 60);
	ok("... the files got through", whole, 60);
	fresh(30000);
	damage = 40;
	run();
	ok("a hopeless line: given up, nothing kept", B.whole == 0 && B.z.why != ZM_OK && A.z.why != ZM_OK && !A.z.on && !B.z.on, 1);

	/* the line cut, one side silent */
	fresh(50000);
	cut_at = 30000;
	for (int k = 0; k < 200; k++) { carry(&A, &B, 500); carry(&B, &A, 500); zm_pump(&A.z); zm_tick(&A.z, ++now); zm_tick(&B.z, now); }
	zm_gone(&A.z);
	zm_gone(&B.z);
	ok("cut: not whole, closed as broken, both off", B.whole == 0 && B.closed == 1 && B.opened == 1 && !B.z.on && !A.z.on && B.z.why == ZM_PEER, 1);
	fresh(50000);
	cut_at = 30000;
	uint32_t t0 = now;
	run();
	ok("silence: both give up", B.whole == 0 && B.closed == 1 && B.z.why == ZM_SILENT && A.z.why == ZM_SILENT, 1);
	ok("... in a minute or so", (now - t0) / 1000 >= 50 && (now - t0) / 1000 < 200, 1);

	/* given up by hand */
	for (int side = 0; side < 2; side++) {
		fresh(150000);
		for (int k = 0; k < 40; k++) { carry(&A, &B, 700); carry(&B, &A, 700); zm_pump(&A.z); zm_tick(&A.z, ++now); zm_tick(&B.z, now); }
		struct side *me = side ? &A : &B, *it = side ? &B : &A;
		ok("under way", me->z.on && it->z.on && B.ngot > 5000, 1);
		zm_cancel(&me->z);
		ok("cancelled: at once for the caller, eight CAN sent", me->z.why == ZM_CANCEL && HAS(me, "\x18\x18\x18\x18\x18\x18\x18\x18\b\b"), 1);
		run();
		ok("... the other side knows it; the file is broken", it->z.why == ZM_PEER && B.whole == 0 && B.closed == 1, 1);
	}

	/* the disk */
	fresh(5000); B.full = 1; run();
	ok("no room: said, not whole", B.z.why == ZM_DISK && B.whole == 0 && B.closed == 1 && A.z.why == ZM_PEER, 1);
	fresh(5000); B.bad_end = 1; run();
	ok("not closed well: not whole", B.z.why == ZM_DISK && B.z.files == 0 && B.whole == 0 && A.z.why != ZM_OK, 1);
	fresh(5000); B.refuse = 1; run();
	ok("not wanted: skipped, the end as usual", A.z.why == ZM_SKIPPED && B.z.why == ZM_OK && B.z.files == 0 && B.opened == 0, 1);
	fresh(5000); B.refuse = -1; run();
	ok("not opened", B.z.why == ZM_DISK && A.z.why == ZM_PEER, 1);
	fresh(5000); A.nsrc = 3000; run();
	ok("the file sent became shorter: not whole there", A.z.why == ZM_DISK && B.whole == 0, 1);

	/* by hand: what our own sender does not do */
	for (int wide = 0; wide < 2; wide++) {
		struct zm_io ib = io(&B);
		fresh(0);
		hand(wide);
		hh(ZRQINIT, 0); to(&B);
		if (wide) bin(&H.z, ZSINIT, 0); else hh(ZSINIT, 0);
		sub(&H.z, (const uint8_t *)"\x03\xDDX", 4, ZCRCW); to(&B);
		ok("ZSINIT: ZACK, without XON", HAS(&B, "**\x18" "B0301000000") && B.all[B.nall - 1] == '\n', 1);
		for (int f = 0; f < 2; f++) {
			B.nall = 0;
			bin(&H.z, ZFILE, 0); sub(&H.z, (const uint8_t *)(f ? "b.txt\0" "7" : "a.txt\0" "2500 0 0 0 2 9"), f ? 8 : 21, ZCRCW); to(&B);
			if (!f) {
				bin(&H.z, ZFILE, 0); sub(&H.z, (const uint8_t *)"a.txt\0" "2500 0 0 0 2 9", 21, ZCRCW); to(&B);
				ok("ZFILE twice: opened once", B.opened, 1);
			}
			bin(&H.z, ZDATA, 0); to(&B);
			if (!f) {
				sub(&H.z, file, 1000, ZCRCQ); to(&B);
				ok("ZCRCQ: ZACK 1000", HAS(&B, "**\x18" "B03e8030000"), 1);
				sub(&H.z, file + 1000, 1000, ZCRCG);
				H.z.out[500] ^= 4;
				B.nall = 0;
				to(&B);
				ok("damaged: Attn (without its break), ZRPOS 1000", !memcmp(B.all, "\x03X**\x18" "B09e8030000", 16), 1);
				sub(&H.z, file + 2000, 500, ZCRCE); hh(ZEOF, 2500); to(&B);
				ok("ZEOF of another length: not the end", B.whole, 0);
				B.nall = 0;
				bin(&H.z, ZDATA, 2000); sub(&H.z, file + 2000, 500, ZCRCE); to(&B);
				ok("ZDATA from another place: not taken, ZRPOS 1000", B.z.pos == 1000 && HAS(&B, "**\x18" "B09e8030000"), 1);
				bin(&H.z, ZDATA, 1000); sub(&H.z, file + 1000, 1000, ZCRCG); sub(&H.z, file, 0, ZCRCG); sub(&H.z, file + 2000, 500, ZCRCE); to(&B);
				hh(ZEOF, 2500); to(&B);
			} else { sub(&H.z, file, 7, ZCRCW); to(&B); hh(ZEOF, 7); to(&B); }
		}
		ok("two files, a subpacket of 0 bytes", B.whole == 2 && B.nkept[0] == 2500 && !memcmp(B.kept[0], file, 2500) && B.nkept[1] == 7 && !strcmp(B.names, "a.txt:2500 b.txt:7 "), 1);
		hh(ZFIN, 0); to(&B);
		uint32_t used = zm_feed(&B.z, (const uint8_t *)"OO\r\nMenu", 8);
		ok("OO: the end, what follows is text", used == 2 && !B.z.on && B.z.why == ZM_OK && B.z.files == 2, 1);
		zm_start(&B.z, &ib, ZM_RECV, now);
		B.nall = 0;
		hh(ZRQINIT, 0); to(&B);
		hh(ZFIN, 0); to(&B);
		used = zm_feed(&B.z, (const uint8_t *)"Menu", 4);
		ok("no OO: nothing of the text taken", used == 0 && !B.z.on && B.z.why == ZM_OK, 1);
		zm_start(&B.z, &ib, ZM_RECV, now);
		B.nall = 0;
		hh(ZRQINIT, 0); to(&B);
		bin(&H.z, ZCOMMAND, 0); sub(&H.z, (const uint8_t *)"rm -r", 6, ZCRCW); to(&B);
		ok("a command: refused", B.z.why == ZM_ERRORS && HAS(&B, "\x18\x18\x18\x18\x18"), 1);
	}
	struct zm_io ib = io(&B);
	fresh(0);
	hand(1);
	hh(ZRQINIT, 0); to(&B);
	bin(&H.z, ZFILE, 0); sub(&H.z, (const uint8_t *)"a\0" "9", 4, ZCRCW); bin(&H.z, ZDATA, 0); to(&B);
	sub(&H.z, file, 9, ZCRCE); hh(ZFIN, 0); to(&B);
	ok("ZFIN without ZEOF: not whole", B.whole == 0 && B.z.why == ZM_PEER, 1);

	/* a receiver of another kind */
	for (int k = 0; k < 3; k++) {
		fresh(5000);
		hand(0);
		hh(ZRINIT, k == 0 ? 0 : k == 1 ? F0(CANFDX | CANOVIO) | 2048 : F0(CANFDX | CANOVIO | CANFC32 | ESCCTL)); to(&A);
		A.nall = 0;
		hh(ZRPOS, k == 2 ? 3000 : 0); to(&A);
		for (int i = 0; i < 20; i++) zm_pump(&A.z);
		if (k == 0) ok("a receiver without a buffer told: 1024, then ZACK waited for", A.z.pos == 1024 && !HAS(&A, "*\x18" "C"), 1);
		if (k == 1) {
			ok("a buffer of 2048: ZACK waited for", A.z.pos, 2048);
			hh(ZACK, 1024); to(&A); zm_pump(&A.z);
			ok("another ZACK: not that one", A.z.pos, 2048);
			hh(ZACK, 2048); to(&A);
			for (int i = 0; i < 20; i++) zm_pump(&A.z);
			ok("... then on", A.z.pos, 4096);
		}
		if (k == 2) {
			int low = 0;
			for (uint32_t i = 0; i < A.nall; i++) low += A.all[i] < 32 && A.all[i] != 0x18;
			ok("from 3000 on, every control byte escaped", A.z.pos == 5000 && low == 3, 1);
			hh(ZRPOS, 1000); to(&A);
			A.nall = 0;
			zm_pump(&A.z);
			ok("back to 1000", A.z.pos == 2024 && !memcmp(A.all, "*\x18" "C", 3), 1);
			hh(ZCHALLENGE, 0x12345678); to(&A);
			ok("ZCHALLENGE: the same back", HAS(&A, "**\x18" "B0378563412"), 1);
		}
	}
	fresh(5000);
	hand(0);
	hh(ZRINIT, F0(CANFDX | CANOVIO | CANFC32)); hh(ZCRC, 0); to(&A);
	A.nall = 0;
	for (int i = 0; i < 20; i++) zm_pump(&A.z);
	char want[40];
	uint32_t c = ~crc32(0xFFFFFFFFu, file, 5000);
	sprintf(want, "**\x18" "B0d%02x%02x%02x%02x", (int)(c & 255), (int)(c >> 8 & 255), (int)(c >> 16 & 255), (int)(c >> 24));
	ok("the file's CRC told", has(&A, want, 14), 1);
	ok("CRC-32 of 123456789", crc32(0xFFFFFFFFu, (const uint8_t *)"123456789", 9) == ~0xCBF43926u, 1);
	ok("CRC-16 of 123456789", crc16(0, (const uint8_t *)"123456789", 9), 0x31C3);

	/* one header only */
	zm_start(&B.z, &ib, ZM_PEEK, now);
	uint32_t used = zm_feed(&B.z, (const uint8_t *)"**\x18" "B0100000023be50\r\n\x11Send", 25);
	ok("ZRINIT looked at: its end taken too, not the text", used == 21 && B.z.why == ZM_OK && !B.z.on, 1);
	zm_start(&B.z, &ib, ZM_PEEK, now);
	used = zm_feed(&B.z, (const uint8_t *)"**\x18" "B0100000023be50\r\x8A\x11Send", 25);
	ok("... its LF with the top bit set: the same", used == 21 && B.z.why == ZM_OK && !B.z.on, 1);
	zm_start(&B.z, &ib, ZM_RECV, now);
	zm_feed(&B.z, (const uint8_t *)"**\x18" "B00000000000000\r\x8A\x11", 21);
	used = zm_feed(&B.z, (const uint8_t *)"**\x18" "B0800000000022d\r\x8AOOMenu", 26);
	ok("... ZFIN with it: OO taken, the text left", used == 22 && B.z.why == ZM_OK && !B.z.on, 1);
	fresh(0);
	hand(1);
	A.z.st = S_FIN;
	used = zm_feed(&A.z, (const uint8_t *)"**\x18" "B0800000000022d\r\x8AMenu", 24);
	ok("... ZFIN answered with it: the text left", used == 20 && A.z.why == ZM_OK && !A.z.on, 1);
	zm_start(&B.z, &ib, ZM_PEEK, now);
	used = zm_feed(&B.z, (const uint8_t *)"**\x18" "B01 is a header", 20);
	ok("not a header: the text back", used == 6 && B.z.why == ZM_NOT && !B.z.on, 1);
	zm_start(&B.z, &ib, ZM_RECV, now);
	B.nall = 0;
	zm_feed(&B.z, (const uint8_t *)"**\x18" "B0000000000000f\r\n", 20);
	ok("a wrong check at the start: nothing begun, nothing sent", !B.z.on && B.z.why == ZM_NOT && B.nall == 0, 1);
	zm_start(&B.z, &ib, ZM_RECV, now);
	zm_feed(&B.z, (const uint8_t *)"**\x18" "B000", 7);
	zm_tick(&B.z, now + 2500);
	ok("half a header, then nothing: off", !B.z.on && B.z.why == ZM_NOT, 1);
	now += 2500;

	/* names */
	static const struct { const char *in, *out; } NM[] = {
		{ "malvina.zip", "malvina.zip" }, { "../../etc/passwd", "passwd" }, { "C:\\DOS\\A.EXE", "A.EXE" }, { "d:b.c", "b.c" }, { "", "file" }, { "dir/", "file" },
		{ "..", "file" }, { ".profile", "profile" }, { "a?*\"<>|b.t\x01x", "a______b.t_x" }, { "\x90\x91.ZIP", "__.ZIP" }, { "end. . ", "end" }, { "a b (1).txt", "a b (1).txt" },
		{ "0123456789012345678901234567890123456789.tar", "01234567890123456789.tar" }, { "x.0123456789012345678901234567890123456789", "x.0123456789012345678901" },
	};
	for (unsigned i = 0; i < sizeof NM / sizeof NM[0]; i++) {
		char o[25];
		zm_name(o, sizeof o, NM[i].in);
		if (strcmp(o, NM[i].out)) printf("  \"%s\" -> \"%s\", want \"%s\"\n", NM[i].in, o, NM[i].out);
		ok("a name", strcmp(o, NM[i].out), 0);
	}

	/* anything at all */
	for (int k = 0; k < 3000; k++) {
		fresh(3000);
		hand(k & 1);
		struct side *s = k & 2 ? &A : &B;
		for (int i = 0; i < 12; i++) {
			int t = rand() % 20;
			if (rand() % 2) hh(t, rand() % 3 ? (uint32_t)(rand() % 4000) : (uint32_t)rand() * 5u);
			else { bin(&H.z, t, rand() % 3 ? 0 : (uint32_t)rand()); }
			if (rand() % 2) sub(&H.z, file + rand() % 9000, (uint32_t)(rand() % 900), ZCRCE + rand() % 4);
			for (int j = rand() % 4; j > 1; j--) H.z.out[(unsigned)rand() % (H.z.nout + 1)] = (uint8_t)rand();
			to(s);
			while (rand() % 3) zm_pump(&s->z);
			zm_tick(&s->z, now += (uint32_t)(rand() % 3000));
		}
	}
	static uint8_t j[ZM_MAX * 3];
	memset(j, 'x', sizeof j);
	fresh(0);
	hand(1);
	hh(ZRQINIT, 0); to(&B);
	bin(&H.z, ZFILE, 0); sub(&H.z, (const uint8_t *)"a", 2, ZCRCW); bin(&H.z, ZDATA, 0); to(&B);
	zm_feed(&B.z, j, sizeof j);
	ok("a subpacket without its end: damaged", B.z.on && B.z.errs == 1 && B.ngot == 0, 1);
	return bad != 0;
}
