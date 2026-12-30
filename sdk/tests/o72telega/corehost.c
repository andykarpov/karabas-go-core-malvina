/* О72 o72telega: telegacore.c on the PC against the gateway itself (a file of its answers: core.py), then what a test makes up */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "telegacore.h"

static int bad, n;
static void check(const char *what, long got, long want)
{
	n++;
	if (got == want) return;
	bad++;
	printf("corehost: %s: %ld, not %ld  WRONG\n", what, got, want);
}
static void same(const char *what, const char *got, const char *want)
{
	n++;
	if (!strcmp(got, want)) return;
	bad++;
	printf("corehost: %s: \"%s\", not \"%s\"  WRONG\n", what, got, want);
}
static struct tl T;
static int say(const char *s, int what, const char *chat)
{
	char *b = strdup(s);
	int r = tl_answer(&T, b, what, chat);
	free(b);
	return r;
}
static char *slurp(const char *p)
{
	FILE *f = fopen(p, "rb");
	static char b[65536];
	size_t k = f ? fread(b, 1, sizeof b - 1, f) : 0;
	if (f) fclose(f);
	b[k] = 0;
	return b;
}
#define H "TG ok abcd1234 "
int main(int ac, char **av)
{
	char o[1100], p[300];
	if (ac > 1) {                           /* the real gateway's */
		snprintf(p, sizeof p, "%s/since", av[1]);
		check("gateway: the chats", tl_answer(&T, slurp(p), TL_SINCE, ""), TL_EV_CHATS);
		check("  all", T.nchats, 5);
		same("  the pinned is first", T.chat[0]->title, "Клуб ретромашин");
		check("  its unread", T.chat[0]->unread, 12);
		same("  then the latest", T.chat[1]->title, "Алиса");
		same("  a number as text", T.chat[1]->id, "5000000001");
		snprintf(p, sizeof p, "%s/last", av[1]);
		tl_open(&T, "5000000001");
		check("gateway: a history", tl_answer(&T, slurp(p), TL_LAST, "5000000001"), TL_EV_MSGS);
		same("  a new line in a text", T.msg[2]->text, "Ничего себе.\nА картинки она показывает?");
		check("  mine, read", T.msg[1]->flags, TL_MINE | TL_READ);
		tl_forget(&T);
		check("forgotten", T.nchats + T.nmsgs + (int)T.bytes + (int)T.seq, 0);
	}
	/* rows */
	check("chats", say(H "3 0 1 1000\nc 1 u 0 0 100\tA\tw\t\t\tt\nc -5 g 0 2 300\tB\t\tfile\t7 a\\\\b\\tc.zip\t\nc 2 u 1 0 50\tC\t\t\t\t\n", TL_SINCE, ""), TL_EV_CHATS);
	check("  more, seq, now", T.more * 1000000 + (long)T.seq * 10000 + (long)T.now, 1031000);
	same("  the order", (snprintf(o, sizeof o, "%s%s%s", T.chat[0]->title, T.chat[1]->title, T.chat[2]->title), o), "CBA");
	same("  a backslash, a tab", T.chat[1]->info, "7 a\\b\tc.zip");
	uint32_t v;
	same("  a file's name", tl_info(T.chat[1]->info, &v), "a\\b\tc.zip");
	check("  its size", (long)v, 7);
	T.chat[2]->draft = strdup("not yet");
	say(H "4 0 0 1000\nc 1 u 0 1 400\tA\tw\t\t\tnew\n", TL_SINCE, "");
	same("  moved up", T.chat[1]->text, "new");
	same("  what was typed stays", T.chat[1]->draft, "not yet");
	say(H "5 0 0 1000\nc -5 - 0 0 0\t\t\t\t\t\n", TL_SINCE, "");
	check("  no more", T.nchats, 2);
	check("a row cut", say(H "6 0 0 1000\nc 9 u 0\tA\n", TL_SINCE, ""), 0);
	check("an answer cut", say(H "7 0 0 1000\nc 9 u 0 0 1\tA\t\t\t", TL_SINCE, ""), TL_E_NET);
	check("  not counted", (long)T.seq, 6);
	#define M(id, text) "m " id " 0 5 0\tw\t\t\t\t\t\t" text "\n"
	tl_open(&T, "1");
	check("a history", say(H "9 0 0 1000\n" M("20", "b") M("30", "c"), TL_LAST, "1"), TL_EV_MSGS);
	check("  its seq is not the changes'", (long)T.seq, 6);
	say(H "9 0 0 1000\n" M("10", "a"), TL_OLDER, "1");
	say(H "9 0 0 1000\n" M("20", "B") M("40", "d") M("25", "e") M("5", "z") "d 30\n", TL_SINCE, "1");
	o[0] = 0;
	for (int i = 0; i < T.nmsgs; i++) strcat(o, T.msg[i]->text);
	same("  older, changed, new, between, deleted", o, "aBed");
	check("of another chat", say(H "10 0 0 1000\n" M("50", "x"), TL_SINCE, "2"), 0);
	check("  not taken", T.nmsgs, 4);
	say(H "10 0 0 1000\n", TL_OLDER, "2");
	check("  nor its beginning", T.whole, 0);
	say(H "10 0 0 1000\n", TL_OLDER, "1");
	check("the first is here", T.whole, 1);
	for (int i = 100; i < 500; i++) { snprintf(o, sizeof o, H "10 0 0 1000\nm %d 0 5 0\tw\t\t\t\t\t\tx\n", i); say(o, TL_SINCE, "1"); }
	check("many: the last ones", T.nmsgs * 1000L + (long)T.msg[0]->id, 300200);
	check("  the first is not here", T.whole, 0);
	say(H "10 0 0 1000\n" M("90", "x"), TL_OLDER, "1");
	check("  no room for older", T.full * 1000L + (long)T.msg[0]->id, 1200);
	{
		static char big[30000];
		int k = snprintf(big, sizeof big, H "10 0 0 1000\nm 600 0 5 0\tw\t\t\t\t\t\t");
		memset(big + k, 'y', 25000);
		strcpy(big + k + 25000, "\n");
		for (int i = 0; i < 9; i++) { big[strlen(H "10 0 0 1000\nm 60")] = (char)('0' + i); say(big, TL_SINCE, "1"); }
	}
	check("long ones: room is made", T.nmsgs, 7);
	check("  as told", T.bytes <= TL_BYTES, 1);
	say(H "10 0 0 1000\nm 608 1 5 0\tw\t\t\t\t\t\ty\n", TL_SINCE, "1");
	uint32_t sum = 0;
	for (int i = 0; i < T.nmsgs; i++) sum += T.msg[i]->bytes;
	check("  counted right after a change", (long)T.bytes, (long)sum);
	/* words */
	check("another gateway", say("TG ok 00000000 1 0 0 1000\n", TL_SINCE, ""), TL_E_AGAIN);
	static const char *const w[] = { "token", "code", "again", "login", "off", "net", "wait 30", "no", "gone", "big", "part", "busy", "bad" };
	for (int i = 0; i < 13; i++) { snprintf(o, sizeof o, "TG %s\n", w[i]); check(w[i], say(o, TL_WORD, 0), TL_E_TOKEN + i); }
	check("  the seconds", (long)T.wait, 30);
	check("sent", say("TG sent 77\n", TL_WORD, 0) + (long)T.sent, 77);
	check("a token", say("TG token 0011aabb\n", TL_WORD, 0), 0);
	same("  it", T.token, "0011aabb");
	check("not the gateway", say("<html>", TL_SINCE, "") * 100L + say("TG \n", TL_WORD, 0), TL_E_JUNK * 101L);
	/* the address */
	static const char *const a[][2] = { { "192.168.1.5", "http://192.168.1.5:8059" }, { " http://pc.local:81/ ", "http://pc.local:81" }, { "", 0 }, { "a b", 0 }, { "h:0", 0 }, { "h:99999", 0 }, { "https://h", 0 }, { "h/x", 0 }, { "дом", 0 } };
	for (size_t i = 0; i < sizeof a / sizeof *a; i++) { o[0] = 0; check(a[i][0], tl_gate(a[i][0], o, 90), a[i][1] ? 0 : -1); if (a[i][1]) same(a[i][0], o, a[i][1]); }
	check("a code", tl_url_pair(o, sizeof o, "G", "4821 0937"), 0);
	same("  asked", o, "G/g/pair?c=48210937&w=Malvina");
	check("no code", tl_url_pair(o, sizeof o, "G", "4821 093") + tl_url_pair(o, sizeof o, "G", "482109371") + tl_url_pair(o, sizeof o, "G", "4821093x"), -3);
	T.epoch[0] = 0;
	say(H "1 0 0 1000\ni u -1\n", TL_WORD, "1");
	check("online", T.ikind == 'u' && T.inum == TL_ONLINE, 1);
	say(H "1 0 0 1000\ni g 148\n", TL_WORD, "1");
	check("members", T.ikind == 'g' ? (long)T.inum : -1, 148);
	/* a text in parts */
	char t[2001];
	memset(t, '~', 2000);
	t[2000] = 0;
	check("parts", tl_parts(0) * 1000 + tl_parts(576) * 100 + tl_parts(577) * 10 + tl_parts(2000), 1124);
	int k = tl_url_part(o, TL_URL, "http://192.168.100.100:65535", "0123456789abcdef0123456789abcdef", "abcd1234", "-1001234567890123", "0123456789abcdef", 4294967295u, t, 1);
	check("the longest address fits", k > 768 && k < TL_URL, 1);
	k = tl_url_part(o, 1100, "G", "T", "E", "C", "Q", 7, "Привет?>", 1);
	same("an address", o, "G/g/m?k=T&e=E&c=C&q=Q&r=7&i=1&n=1&d=0J_RgNC40LLQtdGCPz4");
	check("no room", tl_url_part(o, 60, "G", "T", "E", "C", "Q", 7, t, 1), -1);
	/* the rest */
	check("found", tl_like("Клуб Ретромашин", "ретро") * 1000 + tl_like("Ёлка", "ёЛ") * 100 + tl_like("Bob", "OB") * 10 + tl_like("Bob", ""), 1111);
	check("not found", tl_like("Bob", "bobb") + tl_like("", "a"), 0);
	strcpy(o, "Да\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBB \xE2\x9D\xA4 \xF0\x9F\x98\x82\xF0\x9F\xA6\x80 \xF0\x9F\x87\xB5\xF0\x9F\x87\xB1 №5…");
	tl_plain(o);
	same("emoji as signs", o, "Да(+) <3 :'D• PL №5…");
	strcpy(o, "\xE2\x9D\xA4\xEF\xB8\x8F! \xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9 1\xEF\xB8\x8F\xE2\x83\xA3 \xE2\x98\x95 «→»");
	tl_plain(o);
	same("  what joins them goes", o, "<3! •• 1 • «→»");
	static const uint8_t em[] = { 0, 3, 0x27, 0x64, 0xF4, 0x4D, 0xF6, 0x02 };       /* a heart, a thumb, laughter */
	tl_emoji = em;
	strcpy(o, "\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBB\xE2\x9D\xA4\xEF\xB8\x8F \xF0\x9F\xA6\x80 \xF0\x9F\x98\x82! \xEE\x80\x81 \xEF\x91\x8D");
	tl_plain(o);
	same("emoji as pictures; a stranger's code is none", o, "\xEE\x80\x81\xEE\x80\x80 • \xEE\x80\x82! • •");
	check("  their numbers", tl_emoji_no(o) * 100 + tl_emoji_no(o + 3) * 10 + tl_emoji_no("a") + tl_emoji_no("\xEE\x80\x83"), 98);
	char tru[60];
	tl_true(tru, sizeof tru, o, 0);
	same("  back for the clipboard", tru, "\xF0\x9F\x91\x8D\xE2\x9D\xA4 • \xF0\x9F\x98\x82! • •");
	tl_true(tru, sizeof tru, o, 1);
	same("  as signs for the title", tru, "(+)<3 • :'D! • •");
	tl_true(tru, 7, o, 0);
	same("  cut between letters", tru, "\xF0\x9F\x91\x8D");
	tl_name(tru, "\xEE\x80\x81.txt");
	same("  not in a file's name", tru, "_.txt");
	tl_emoji = 0;
	/* files */
	uint32_t z = 0;
	check("data", tl_data("TG data 421888\nPK", 17, &z) * 1000000L + (long)z, 15421888);
	check("  a word of the gateway is not", tl_data("TG gone\n", 8, &z) + tl_data("TG data \n1", 10, &z) + tl_data("TG data 12", 10, &z) + tl_data("TG data 1x\n", 11, &z), 0);
	static const char *const nm[][2] = { { "../../Settings/telega.cfg", "___.._Settings_telega.cfg" }, { "a\\b:c*?.txt", "a_b_c__.txt" }, { ".hidden", "_hidden" }, { "name. .", "name" }, { "..", "file" }, { "", "file" },
		{ "a\nb\xC2\x85" "c", "a_b_c" }, { "exe\xE2\x80\xAEgpj.bat", "exe_gpj.bat" }, { "Схема платы.bin", "Схема платы.bin" }, { "\xFFx", "_x" } };
	for (size_t i = 0; i < sizeof nm / sizeof *nm; i++) { tl_name(o, nm[i][0]); same(nm[i][0], o, nm[i][1]); }
	char ln[400] = "";
	for (int i = 0; i < 90; i++) strcat(ln, "Ж");
	strcat(ln, ".zip");
	tl_name(o, ln);
	check("a long name: its end is kept", (long)strlen(o) <= TL_NAME && strlen(o) > TL_NAME - 3 && !strcmp(o + strlen(o) - 4, ".zip") && !strncmp(o, "ЖЖ", 4) && ((strlen(o) - 4) & 1) == 0, 1);
	k = tl_url_up(o, TL_URL, "http://192.168.100.100:65535", "0123456789abcdef0123456789abcdef", "abcd1234", "-1001234567890123", "0123456789abcdef", 4294967295u, ln);
	check("  its address fits", k > 300 && k < TL_URL, 1);
	tl_url_up(o, TL_URL, "G", "T", "E", "C", "Q", 7, "a b&Я.c");
	same("  the letters of it", o, "G/g/u?k=T&e=E&c=C&q=Q&r=7&w=a%20b%26%D0%AF.c");
	int bw = 0, bh = 0;
	check("a photo's place", tl_box("1280 960", 200, 160, &bw, &bh) * 1000000L + bw * 1000 + bh, 1200150);
	check("  a tall one", tl_box("600 1200", 200, 160, &bw, &bh) * 1000000L + bw * 1000 + bh, 1080160);
	check("  a small one", tl_box("90 60", 200, 160, &bw, &bh) * 1000000L + bw * 1000 + bh, 1090060);
	check("  a thread", tl_box("60000 1", 200, 160, &bw, &bh) * 1000000L + bw * 1000 + bh, 1200001);
	check("  no size", tl_box("", 200, 160, &bw, &bh) + tl_box("5", 200, 160, &bw, &bh), 0);
	int y, m, d;
	tl_date(1798632000u, &y, &m, &d);
	check("a date", y * 10000L + m * 100 + d, 20261230);
	tl_date(1709164800u, &y, &m, &d);
	check("a leap one", y * 10000L + m * 100 + d, 20240229);
	tl_forget(&T);
	printf("corehost: %d checks, %d WRONG\n", n, bad);
	return bad != 0;
}
