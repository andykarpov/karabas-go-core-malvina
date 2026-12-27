/* О68: mailcore.c on the PC: corehost <mode> <IMAP port> <SMTP> <STARTTLS>: against mailsrv.py, the server's words into <mode>.rec;
 * corehost fuzz <file> <n>: those words broken in n ways, the client must end by itself; corehost units */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include "mailcore.h"
static int bad, all;
static void check(const char *what, long got, long want) { all++; bad += got != want; if (got != want) printf("%-60s %8ld %8ld  WRONG\n", what, got, want); }
static void checks(const char *what, const char *got, const char *want) { all++; if (strcmp(got ? got : "(none)", want)) { bad++; printf("%s\n  got  '%s'\n  want '%s'  WRONG\n", what, got ? got : "(none)", want); } }
#define PASSW "secret \"1\\"
#define SENT "&BB4EQgQ,BEAEMAQyBDsENQQ9BD0ESwQ1-"
#define TRASH "&BBoEPgRABDcEOAQ9BDA-"

/* ---- the io: a socket, or a file broken */
static FILE *rec;
static int fd = -1, piece, tls_asked;
static const char *mem; static size_t mem_n, mem_at;
static int snd(void *c, const char *b, int n) { (void)c; if (mem) return 0; return send(fd, b, (size_t)n, MSG_NOSIGNAL) == n ? 0 : MC_ENET; }
static int rcv(void *c, char *b, int max)
{
	(void)c;
	if (piece && max > piece) max = piece;
	if (mem) { size_t k = mem_n - mem_at; if (k > (size_t)max) k = (size_t)max; memcpy(b, mem + mem_at, k); mem_at += k; return (int)k; }
	int n = (int)recv(fd, b, (size_t)max, 0);
	if (n > 0 && rec) fwrite(b, 1, (size_t)n, rec);
	return n < 0 ? MC_ENET : n;
}
static int tls(void *c) { (void)c; tls_asked++; return 0; }
static void dial(int port)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
	if (fd >= 0) close(fd);
	fd = socket(AF_INET, SOCK_STREAM, 0);
	if (connect(fd, (struct sockaddr *)&a, sizeof a)) exit(3);
}

/* ---- the program's side */
static struct mc_box B;
static struct { char raw[100], shown[100]; int role; uint32_t unseen; } fo[40];
static int nfo, ended;
static int ev(void *c, const struct mc_ev *e)
{
	(void)c;
	if (e->what == ME_FOLDER && nfo < 40) { snprintf(fo[nfo].raw, 100, "%.99s", e->s); snprintf(fo[nfo].shown, 100, "%.99s", e->s2); fo[nfo++].role = e->role; }
	if (e->what == ME_UNSEEN) for (int k = 0; k < nfo; k++) if (!strcmp(fo[k].raw, e->s)) fo[k].unseen = e->n;
	ended += e->what == ME_FOLDERS;
	return mc_apply(&B, e);
}
static char got[200000]; static int ngot;
static int take(void *c, const char *b, int n) { (void)c; if (ngot + n >= (int)sizeof got) return MC_EMEM; memcpy(got + ngot, b, (size_t)n); ngot += n; got[ngot] = 0; return 0; }
static unsigned sum(void) { unsigned h = 5381; for (int k = 0; k < ngot; k++) h = h * 33 + (uint8_t)got[k]; return h; }
static struct mc_letter *subj(const char *s) { static struct mc_letter none = { .who = "?", .addr = "?", .subj = "?" }; for (uint32_t k = 0; k < B.n; k++) if (B.l[k].subj && !strcmp(B.l[k].subj, s)) return &B.l[k]; return &none; }
static char *text(struct mc_imap *m, uint32_t uid, const struct mc_part *p)
{
	uint32_t n;
	ngot = 0;
	got[0] = 0;
	check("a text comes", im_part(m, uid, p, 0, take, 0), 0);
	return mc_utf8(got, (uint32_t)ngot, p->charset, &n);
}
static FILE *ff;
static int fopn(void *c, const char *p) { (void)c; if (ff) fclose(ff); ff = fopen(p, "rb"); return ff ? 0 : -50; }
static int frd(void *c, char *b, int max) { (void)c; return (int)fread(b, 1, (size_t)(max > 100 ? 100 : max), ff); }
static uint32_t count; static int cnt(void *c, const char *b, int n) { (void)c; (void)b; count += (uint32_t)n; return 0; }

static void attached(void)               /* a text file beside HTML is a file, not the letter's text */
{
	static struct mc_imap m;
	struct mc_struct st;
	char hd[100];
	m.io = (struct mc_io){ 0, snd, rcv, tls };
	m.ev = ev;
	mem = "* 1 FETCH (UID 1 BODYSTRUCTURE ((\"TEXT\" \"HTML\" NIL NIL NIL \"7BIT\" 5 1)(\"TEXT\" \"PLAIN\" (\"NAME\" \"a.txt\") NIL NIL \"7BIT\" 5 1 NIL"
	      " (\"ATTACHMENT\" (\"FILENAME\" \"a.txt\")) NIL) \"MIXED\"))\r\nA1 OK\r\n";
	mem_n = strlen(mem);
	mem_at = 0;
	check("HTML and a text file", im_open(&m, 1, &st, hd, sizeof hd), 0);
	check("  the HTML", st.html, 0);
	check("  no plain text", st.plain, -1);
	checks("  the file", st.p[1].name, "a.txt");
	im_free(&m);
	mem = 0;
}
static void units(void)
{
	attached();
	char o[200], n[80], a[80];
	const char *s;
	#define W(in, want) mc_words(in, o, sizeof o); checks("words: " in, o, want)
	W("plain  text", "plain  text");
	W("=?utf-8?B?0J8=?= =?utf-8?B?0YDQuA==?=", "При");
	W("=?utf-8?B?0A==?=\t=?utf-8?B?nw==?=", "П");
	W("=?koi8-r?Q?=F0=D2=C9_=D7?= x =?windows-1251?q?=CF?=", "При в x П");
	W("=?utf-8?Q?a?=b =?bad", "ab =?bad");
	W("=?utf-8*ru?Q?=D0=9F?=", "П");
	W("=?iso-8859-5?Q?=BF=E0=D8?=", "При");
	W("a\tb\001c", "a b c");
	W("\xCF\xF0\xE8", "При");
	W("\xF0\xD2\xC9\xD7\xC5\xD4", "Привет");
	W("caf\xE9", "café");
	mc_words("=?utf-8?B?0J/RgNC40LLQtdGC?=", o, 6);
	checks("words: cut between letters", o, "Пр");
	s = "\"Doe, John\" <john@x.org>, ann@y.org (Ann), =?utf-8?B?0J/RgNC4?= <p@z.org>; team: q@w.org";
	check("addresses", mc_addr(&s, n, sizeof n, a, sizeof a), 1); checks("  1 name", n, "Doe, John"); checks("  1", a, "john@x.org");
	mc_addr(&s, n, sizeof n, a, sizeof a); checks("  2 name", n, "Ann"); checks("  2", a, "ann@y.org");
	mc_addr(&s, n, sizeof n, a, sizeof a); checks("  3 name", n, "При"); checks("  3", a, "p@z.org");
	mc_addr(&s, n, sizeof n, a, sizeof a); checks("  4 of a group", a, "q@w.org");
	check("  the end", mc_addr(&s, n, sizeof n, a, sizeof a), 0);
	check("an address", mc_addr_ok("a.b@c.org"), 1);
	check("  none", mc_addr_ok("abc") + mc_addr_ok("@c") + mc_addr_ok("a@") + mc_addr_ok("a@b@c") + mc_addr_ok("a b@c") + mc_addr_ok("a>@c") + mc_addr_ok("я@c"), 0);
	check("a date", mc_date("Sun, 27 Dec 2026 11:20:05 +0300"), 1798359605);
	check("  of a server", mc_date("27-Dec-2026 11:20:05 -0130"), 1798375805);
	check("  no day, two digits, a name", mc_date("1 Jan 70 00:00 GMT"), 0);
	check("  leap", mc_date("29 Feb 2024 00:00:00 +0000"), 1709164800);
	check("  not a date", mc_date("yesterday") + mc_date("") + mc_date("99 Dec 2026 1:1:1 +0000"), 0);
	mc_box_shown("&BCEEPwQwBDw-/A &- B/&2D3eAA-", o, sizeof o); checks("a folder's name", o, "Спам/A & B/😀");
	mc_local(o, sizeof o, "a:b/..\\c?."); checks("a FAT name", o, "a_b_.._c__");
	mc_local(o, 6, "Счёт"); checks("  cut", o, "Сч");
	#define DEC(e, in, want) do { struct mc_dec d = { .enc = e }; ngot = 0; got[0] = 0; for (const char *p = in; *p; p++) mc_decode(&d, p, 1, take, 0); checks("decoded: " in, got, want); } while (0)
	DEC(MC_QP, "a=3Db=\r\nc=\nd=ZZ=4=", "a=bcd=ZZ=4=");
	DEC(MC_B64, "0J/R\r\ngNC4", "При");
	DEC(MC_B64, "YQ==\r\nYg==", "ab");
	const char *th = "a <b>\n  see (http://x.org/a?b=1&c). \n";
	char *h = mc_text_html(th, (uint32_t)strlen(th));
	checks("a text as HTML", h, "<p>a &lt;b&gt;<br>&nbsp;&nbsp;see (<a href=\"http://x.org/a?b=1&amp;c\">http://x.org/a?b=1&amp;c</a>). <br>");
	free(h);
	h = mc_quote("x\r\n\n> y\n\n", "He:");
	checks("a quote", h, "\n\nHe:\n> x\n>\n>> y\n");
	free(h);
	struct bh_doc d = { 0 };
	char t[] = "<p>One <b>two</b><br>three</p><ul><li>a<li>b</ul><blockquote>q</blockquote>  ";
	bh_parse(&d, t, sizeof t - 2);
	h = mc_doc_text(&d);
	checks("HTML as a text", h, "One two\nthree\n\n- a\n- b\n> \n> q\n");
	free(h);
	bh_free(&d);
}

static struct mc_struct st;
static void imap_all(struct mc_imap *m, const char *mode)
{
	int poor = !strcmp(mode, "poor");
	char hd[1000], v[300];
	check("in", im_login(m, "malina", PASSW), 0);
	check("folders", im_folders(m), 0);
	check("  their number", nfo, 7);
	check("  the end told", ended, 1);
	for (int k = 0; k < nfo; k++) {
		static const int role[] = { MR_INBOX, MR_SENT, MR_DRAFTS, MR_SPAM, MR_TRASH, MR_NONE, MR_NONE };
		check("  a role", -1 * (fo[k].role != role[!strcmp(fo[k].shown, "Big") ? 5 : !strcmp(fo[k].shown, "ZX & co") ? 6 : k]), 0);
		check("  not seen", im_unseen(m, fo[k].raw), 0);
	}
	checks("  a name", fo[3].shown, "Спам");
	check("  of spam", fo[3].unseen, 12);
	check("no such folder", im_select(m, "None", 0), MC_ENO);
	checks("  the server's words", m->said, "no such box");
	check("the inbox", im_select(m, "INBOX", MR_INBOX), 0);
	check("  letters", B.exists, 67);
	check("the last letters", im_older(m, 10), 0);
	check("  they are here", B.n, 10);
	check("  all came", B.l[0].uid && B.l[9].uid, 1);
	check("older", im_older(m, 50), 0);
	check("  they are here", B.n, 60);
	checks("  in their order", B.l[0].subj, "Letter 8");
	struct mc_letter *l = subj("Встреча в субботу: программа");
	checks("a subject cut inside a letter: from", l->who, "Клуб «Ретро»");
	check("  with files", l->file, 1);
	check("  its date", l->date, 1798378800);
	check("  not seen", l->flags, 0);
	uint32_t club = l->uid;
	check("opened", im_open(m, club, &st, hd, sizeof hd), 0);
	check("  parts", st.n, 4);
	check("  its text", st.plain, 0);
	checks("  a picture", st.p[1].name, "Проезд.png");
	checks("  its type", st.p[1].type, "image/png");
	checks("  a file", st.p[2].name, "plan (1).pdf");
	check("  a file it is", st.p[2].attach, 1);
	checks("  a letter in it", st.p[3].type, "message/rfc822");
	char *t = text(m, club, &st.p[0]);
	checks("  the text", t, "Здравствуйте!\n\nЖдём всех в субботу в 12:00. Программа и схема проезда — в файлах.\n");
	free(t);
	l = subj("Счёт № 118");
	checks("a name in quotes", l->who, "Мастерская");
	uint32_t shop = l->uid;
	check("opened", im_open(m, shop, &st, hd, sizeof hd), 0);
	checks("  the text's place", st.p[st.plain].id, "1.1");
	checks("  HTML's", st.p[st.html].id, "1.2");
	checks("  a name by pieces", st.p[2].name, "Счёт.bin");
	ngot = 0;
	check("  the file", im_part(m, shop, &st.p[2], 0, take, 0), 0);
	check("  its bytes", ngot, 50001);
	printf("sum %u\n", sum());
	l = subj("Схема блока питания");
	checks("KOI8-R: from", l->who, "Павел");
	im_open(m, l->uid, &st, hd, sizeof hd);
	t = text(m, l->uid, &st.p[0]);
	checks("  the text", t, "Привет!\r\nСхема завтра. 2+2=4\r\n");
	free(t);
	l = subj("Срок книги подходит к концу");
	checks("bare Windows-1251: from", l->who, "Библиотека");
	im_open(m, l->uid, &st, hd, sizeof hd);
	t = text(m, l->uid, &st.p[0]);
	checks("  the text", t, "Книгу пора вернуть до 30 декабря.\r\n");
	free(t);
	l = subj("Re: Во сколько поезд?");
	im_open(m, l->uid, &st, hd, sizeof hd);
	mc_header(hd, (uint32_t)strlen(hd), "reply-to", v, sizeof v); checks("whom to answer", v, "maria.home@example.org");
	mc_header(hd, (uint32_t)strlen(hd), "Message-ID", v, sizeof v); checks("  its number", v, "<train.2@example.org>");
	l = subj("Фото с выставки");
	uint32_t foto = l->uid;
	im_open(m, foto, &st, hd, sizeof hd);
	t = text(m, foto, &st.p[0]);
	check("a long text by pieces", (long)strlen(t), 40865);
	free(t);
	ngot = 0;
	im_part(m, foto, &st.p[0], 1000, take, 0);
	check("  its first piece only", ngot, 16384);
	check("seen", im_flag(m, foto, "\\Seen", 1), 0);
	check("  here too", mc_by_uid(&B, foto)->flags, MC_SEEN);
	check("  not", im_flag(m, foto, "\\Seen", 0), 0);
	check("  here too", mc_by_uid(&B, foto)->flags, 0);
	check("moved", im_move(m, club, TRASH), 0);
	l = mc_by_uid(&B, club);
	check("  gone", l ? l->flags : -1, poor ? MC_DELETED : -1);
	check("  the others there", mc_by_uid(&B, foto) != 0, 1);
	check("no such letter", im_open(m, 99999, &st, hd, sizeof hd), MC_EGONE);
	uint32_t n = B.n, x = B.exists;
	if (system("touch \"$DIR/new\"")) exit(4);
	check("what is new", im_check(m), 0);
	check("  one here", B.n, n + 1);
	check("  the first one's number, as here", m->first, B.first);
	check("  not all came", B.first > 1, 1);
	check("  one gone, one new", B.exists, x);
	checks("  it", B.l[B.n - 1].subj, "Just now");
	check("the trash", im_select(m, TRASH, MR_TRASH), 0);
	check("  one letter", im_older(m, 30), 0);
	check("  it", B.n, 1);
	if (B.n && !poor) { check("for ever", im_move(m, B.l[0].uid, 0), 0); check("  empty", B.n, 0); }
	check("an empty folder", im_select(m, "Big", 0), 0);
	check("  older ones", im_older(m, 30), 0);
	check("  none", B.n, 0);
	check("  what is new", im_check(m), 0);
	struct mc_file f[2] = { { .name = "a.txt" }, { .name = "Счёт за декабрь две тысячи.bin" } };
	snprintf(f[0].path, 256, "%s/a.txt", getenv("DIR"));
	snprintf(f[1].path, 256, "%s/b.bin", getenv("DIR"));
	struct mc_msg q = { "malina@example.org", "\"Иванов, Пётр\" <p@example.org>, ann@example.org", "Ответ: длинная тема, в которой больше сорока двух байт",
		"Привет!\n.точка\nКонец", "<train.2@example.org>", "<train.1@example.org> <train.0@example.org>", 1798359605, 10800, 0xABCD1234u, f, 2, fopn, frd, 0 };
	count = 0;
	check("composed", mc_compose(&q, cnt, 0), 0);
	check("a copy", im_append(m, SENT, count), 0);
	check("  its bytes", mc_compose(&q, (mc_sink)(void *)snd, 0), 0);
	check("  taken", im_append_end(m), 0);
	check("the sent ones", im_select(m, SENT, MR_SENT), 0);
	im_older(m, 5);
	checks("  whom to", B.n ? B.l[0].who : "", "Иванов, Пётр");
	im_logout(m);
}
static void smtp_all(const char *mode, int p1, int p2)
{
	struct mc_io io = { 0, snd, rcv, tls };
	char said[160];
	struct mc_msg q = { "malina@example.org", "p@example.org, Ann <ann@example.org>", "Plain", ".dot\n..\nlast", "", "", 1798359605, -5400, 7, 0, 0, fopn, frd, 0 };
	int want = !strcmp(mode, "lost") ? MC_EMAYBE : 0;
	dial(p2);
	check("sent by STARTTLS", sm_send(&io, 1, "malina", PASSW, &q, said, sizeof said), want);
	check("  encrypted before the password", tls_asked, 1);
	dial(p1);
	check("STARTTLS not offered: no password", sm_send(&io, 1, "malina", PASSW, &q, said, sizeof said), MC_EPLAIN);
	dial(p1);
	check("a wrong password", sm_send(&io, 0, "malina", "x", &q, said, sizeof said), MC_EAUTH);
	checks("  the words", said, "5.7.8 Wrong password");
	q.to = "ann@example.org, nobody@example.org";
	dial(p1);
	check("an address refused", sm_send(&io, 0, "malina", PASSW, &q, said, sizeof said), MC_ERCPT);
	q.to = "ann@example.org, xx";
	dial(p1);
	check("not an address", sm_send(&io, 0, "malina", PASSW, &q, said, sizeof said), MC_ERCPT);
	checks("  which", said, "xx");
	q.to = " ";
	dial(p1);
	check("nobody", sm_send(&io, 0, "malina", PASSW, &q, said, sizeof said), MC_ERCPT);
	q.to = "p@example.org, Ann <ann@example.org>";
	dial(p1);
	check("sent", sm_send(&io, 0, "malina", PASSW, &q, said, sizeof said), want);
}
int main(int c, char **v)
{
	const char *mode = c > 1 ? v[1] : "";
	static struct mc_imap m;
	m.io = (struct mc_io){ 0, snd, rcv, tls };
	m.ev = ev;
	if (!strcmp(mode, "units")) units();
	else if (!strcmp(mode, "dump")) {        /* <port> <password> [move]: a real server's box, to compare with mailsrv.py's (dove.sh) */
		char hd[1000];
		dial(atoi(v[2]));
		if (im_hello(&m) || im_login(&m, "malina", v[3]) || im_folders(&m) || im_select(&m, "INBOX", MR_INBOX) || im_older(&m, 1000)) { printf("no: %s\n", m.said); return 1; }
		for (uint32_t k = 0; k < B.n; k++) {
			struct mc_letter *l = &B.l[k];
			printf("%s|%s|%s|%lu|%d\n", l->who, l->addr, l->subj, (unsigned long)l->date, l->file);
			int r = im_open(&m, l->uid, &st, hd, sizeof hd);
			printf(" %d plain %d html %d head %zu\n", r, st.plain, st.html, strlen(hd));
			for (int j = 0; j < st.n; j++) {
				ngot = 0;
				r = im_part(&m, l->uid, &st.p[j], 0, take, 0);
				printf(" %s %s %s '%s' %lu %d %d: %d, %d bytes, sum %u\n", st.p[j].id, st.p[j].type, st.p[j].charset, st.p[j].name, (unsigned long)st.p[j].size, st.p[j].enc, st.p[j].attach, r, ngot, sum());
			}
		}
		if (c > 4) {
			uint32_t id = B.l[3].uid, n = B.n, sent = 0;
			fprintf(stderr, "caps %lx\n", (unsigned long)m.caps);
			for (int k = 0; k < nfo; k++) { check("unseen", im_unseen(&m, fo[k].raw), 0); fprintf(stderr, "%s: %s, role %d, %lu\n", fo[k].raw, fo[k].shown, fo[k].role, (unsigned long)fo[k].unseen); sent |= fo[k].role == MR_SENT; }
			check("seen", im_flag(&m, id, "\\Seen", 1), 0);
			check("  here", mc_by_uid(&B, id)->flags & MC_SEEN, MC_SEEN);
			check("moved", im_move(&m, id, "Trash"), 0);
			check("  gone", B.n, n - 1);
			check("a copy", im_append(&m, "Sent", 14), 0);
			snd(0, "Subject: x\r\n\r\n", 14);
			check("  taken", im_append_end(&m), 0);
			check("the trash", im_select(&m, "Trash", MR_TRASH), 0);
			im_older(&m, 9);
			check("  one", B.n, 1);
			check("  for ever", im_move(&m, B.l[0].uid, 0), 0);
			check("  empty", B.n, 0);
			check("  none", im_check(&m), 0);
		}
	}
	else if (!strcmp(mode, "fuzz")) {
		static char b[2000000], w[2000000];
		FILE *f = fopen(v[2], "rb");
		size_t n = fread(b, 1, sizeof b, f);
		fclose(f);
		srand(1);
		for (int k = 0; k < atoi(v[3]); k++) {
			memcpy(w, b, n);
			for (int j = 1 + rand() % 12; j--;) { size_t at = (size_t)rand() % (j & 1 ? n : n > 9000 ? 9000 : n); w[at] = "(){}\"\\ \r\n0719[]<*"[rand() % 17]; }
			mem = w; mem_n = (size_t)rand() % n + 1; mem_at = 0;
			piece = 0;
			char hd[300];
			im_hello(&m); im_login(&m, "a", "b"); nfo = 0; im_folders(&m); im_select(&m, "INBOX", 1); im_older(&m, 50);
			for (int j = 0; j < 6; j++) { im_open(&m, 100, &st, hd, sizeof hd); ngot = 0; if (st.n) im_part(&m, 100, &st.p[0], 0, take, 0); im_check(&m); }
			mc_box_free(&B);
			im_free(&m);
			m.ip = m.in_n = 0;
		}
		all = atoi(v[3]);
	} else {
		char name[300];
		snprintf(name, sizeof name, "%s/%s.rec", getenv("DIR"), mode);
		rec = fopen(name, "wb");
		if (strcmp(mode, "lost")) {
			dial(atoi(v[2]));
			check("the greeting", im_hello(&m), 0);
			check("a wrong password", im_login(&m, "malina", "wrong"), MC_EAUTH);
			checks("  the server's words", m.said, "Application-specific password required");
			dial(atoi(v[2]));
			im_free(&m);
			m.ip = m.in_n = 0;
			piece = !strcmp(mode, "poor") ? 7 : 0;
			fclose(rec);
			rec = fopen(name, "wb");
			check("the greeting", im_hello(&m), 0);
			imap_all(&m, mode);
		}
		fclose(rec);
		rec = 0;
		piece = 0;
		smtp_all(mode, atoi(v[3]), atoi(v[4]));
		im_free(&m);
		mc_box_free(&B);
		if (ff) fclose(ff);
		close(fd);
	}
	printf("%s: %d checks, %d WRONG\n", mode, all, bad);
	return bad != 0;
}
