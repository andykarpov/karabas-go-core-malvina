/* Н1.6 n16irc: apps/irc/irccore.c on the PC: the protocol fed as the server sends it (lines split across reads, several
 * in one), what goes out, the talks, the nicks, the unread counts, the typed commands, the ring of lines. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "irccore.h"

static int bad, n;
static char sent[64][600];
static int nsent;
static void out(void *ctx, const char *l)
{
	(void)ctx;
	if (nsent < 64) snprintf(sent[nsent++], sizeof sent[0], "%s", l);
}
static void check(const char *what, int ok)
{
	n++;
	if (!ok) { printf("irchost: WRONG: %s\n", what); bad++; }
}
static int was_sent(const char *l)
{
	for (int i = 0; i < nsent; i++) if (!strcmp(sent[i], l)) return 1;
	return 0;
}
static void feed(struct irc *c, const char *s) { irc_feed(c, s, (uint32_t)strlen(s)); }
static int last(struct irc *c, int i, int kind, const char *who, const char *text)
{
	struct irc_rec r;
	if (i < 0 || !c->t[i] || !irc_rec(c->t[i], 0, &r)) return 0;
	return r.kind == kind && !strcmp(r.who, who ? who : "") && !strcmp(r.text, text);
}
static void dump(struct irc *c, int i)
{
	struct irc_rec r;
	for (uint32_t k = 0; i >= 0 && c->t[i] && irc_rec(c->t[i], k, &r) && k < 5; k++) printf("   [%d] %x %s <%s> %s\n", i, r.kind, r.time, r.who, r.text);
}

int main(void)
{
	static struct irc c;
	irc_init(&c, "irc.test", "malvina", "#karabas #zx", out, 0);
	memcpy(c.now, "14:02", 6);
	irc_register(&c, 0);
	check("NICK, USER sent", nsent == 2 && !strcmp(sent[0], "NICK malvina") && !strcmp(sent[1], "USER malvina 0 * :Malvina IRC"));
	nsent = 0;
	/* the nick taken before 001: "_" added; a line split over three reads, two in one */
	feed(&c, ":srv.test 433 * malvina :Nickname is already in use\r\n:srv.te");
	feed(&c, "st 001 malvina_ :Welcome to the test");
	feed(&c, " network\r\nPING :tok123\r\n");
	check("433: NICK malvina_", was_sent("NICK malvina_"));
	check("001: registered as malvina_", c.registered && !strcmp(c.nick, "malvina_"));
	check("001: the server's name", !strcmp(c.t[0]->name, "srv.test"));
	check("001: the channels joined at once", was_sent("JOIN #karabas,#zx"));
	check("PING -> PONG", was_sent("PONG :tok123"));
	check("001's text in the server's talk", last(&c, 0, IRC_L_SYS, 0, "Welcome to the test network"));
	/* JOIN, the topic, the names (two 353), others joining */
	feed(&c, ":malvina_!u@h JOIN #karabas\r\n:srv.test 332 malvina_ #karabas :Karabas \0034Go\003, Mini\r\n");
	feed(&c, ":srv.test 353 malvina_ = #karabas :malvina_ +zxbit @andyk\r\n:srv.test 353 malvina_ = #karabas :retro_vlad Speccy48\r\n");
	feed(&c, ":srv.test 366 malvina_ #karabas :End of /NAMES list.\r\n");
	int k = irc_find(&c, "#KARABAS");
	check("JOIN: the channel's talk (found without case), shown", k > 0 && c.cur == k && c.t[k]->joined && c.t[k]->kind == IRC_CHAN);
	check("332: the topic without colours", k > 0 && !strcmp(c.t[k]->topic, "Karabas Go, Mini"));
	check("353 + 366: the nicks sorted (ops, voiced, the rest)", k > 0 && !strcmp(c.t[k]->names, "@andyk +zxbit malvina_ retro_vlad Speccy48") && c.t[k]->nnames == 5);
	feed(&c, ":newbie!x@y JOIN :#karabas\r\n");
	check("JOIN of another: in the list, said", strstr(c.t[k]->names, "newbie") && last(&c, k, IRC_L_SYS, 0, "newbie joined"));
	/* messages: the channel shown (no unread), another channel (unread), private (a new talk, hl), ACTION, CTCP VERSION */
	feed(&c, ":andyk!a@b PRIVMSG #karabas :hello malvina_, see this\r\n");
	check("PRIVMSG: in the channel, our nick marked", last(&c, k, IRC_L_MSG | IRC_L_HL, "andyk", "hello malvina_, see this"));
	check("the talk shown: nothing unread", c.t[k]->unread == 0);
	feed(&c, ":malvina_!u@h JOIN #zx\r\n");
	int z = irc_find(&c, "#zx");
	check("001's second channel joined: the first stays shown", z > 0 && c.cur == k);
	irc_show(&c, k);
	feed(&c, ":zxbit!a@b PRIVMSG #zx :one\r\n:zxbit!a@b PRIVMSG #zx :\001ACTION waves\001\r\n");
	check("another channel: 2 unread, no hl", z > 0 && c.t[z]->unread == 2 && !c.t[z]->hl);
	check("ACTION: a line of its kind", last(&c, z, IRC_L_ACT, "zxbit", "waves"));
	feed(&c, ":Zxbit!a@b PRIVMSG malvina_ :hi there\r\n");
	int p = irc_find(&c, "zxbit");
	check("private: its talk, 1 unread, hl", p > 0 && c.t[p]->kind == IRC_PRIV && c.t[p]->unread == 1 && c.t[p]->hl);
	nsent = 0;
	feed(&c, ":zxbit!a@b PRIVMSG malvina_ :\001VERSION\001\r\n");
	check("CTCP VERSION answered", nsent == 1 && !strncmp(sent[0], "NOTICE zxbit :\001VERSION Malvina", 30));
	irc_show(&c, p);
	check("shown: unread and hl cleared", c.t[p]->unread == 0 && !c.t[p]->hl);
	/* NICK, QUIT, PART, KICK, MODE */
	feed(&c, ":zxbit!a@b NICK zx_bit\r\n");
	check("NICK: renamed in the list (its + kept)", strstr(c.t[k]->names, "+zx_bit") && !strstr(c.t[k]->names, "+zxbit "));
	check("NICK: the private talk renamed", !strcmp(c.t[p]->name, "zx_bit") && last(&c, p, IRC_L_SYS, 0, "zxbit is now zx_bit"));
	feed(&c, ":retro_vlad!a@b QUIT :Ping timeout\r\n");
	check("QUIT: out of the list, said in the channel", !strstr(c.t[k]->names, "retro_vlad") && last(&c, k, IRC_L_SYS, 0, "retro_vlad quit (Ping timeout)"));
	check("QUIT: not said in a channel without the nick", !last(&c, z, IRC_L_SYS, 0, "retro_vlad quit (Ping timeout)"));
	feed(&c, ":andyk!a@b MODE #karabas +o-v newbie zx_bit\r\n");
	check("MODE +o-v: the marks in the list", !strcmp(c.t[k]->names, "@andyk @newbie malvina_ Speccy48 zx_bit"));
	feed(&c, ":andyk!a@b KICK #karabas newbie :spam\r\n");
	check("KICK of another", !strstr(c.t[k]->names, "newbie") && last(&c, k, IRC_L_SYS, 0, "newbie was kicked by andyk (spam)"));
	feed(&c, ":andyk!a@b TOPIC #karabas :new topic\r\n");
	check("TOPIC", !strcmp(c.t[k]->topic, "new topic") && last(&c, k, IRC_L_SYS, 0, "andyk set the topic: new topic"));
	/* typing */
	irc_show(&c, k);
	nsent = 0;
	irc_input(&c, "hello all");
	check("a line: PRIVMSG to the channel, ours in the talk", was_sent("PRIVMSG #karabas :hello all") && last(&c, k, IRC_L_MSG | IRC_L_SELF, "malvina_", "hello all"));
	irc_input(&c, "/me waves back");
	check("/me", was_sent("PRIVMSG #karabas :\001ACTION waves back\001") && last(&c, k, IRC_L_ACT | IRC_L_SELF, "malvina_", "waves back"));
	irc_input(&c, "//slash");
	check("//text: sent with one /", was_sent("PRIVMSG #karabas :/slash"));
	irc_input(&c, "/msg newfriend hi you");
	int f = irc_find(&c, "newfriend");
	check("/msg: a private talk, shown, sent", f > 0 && c.cur == f && was_sent("PRIVMSG newfriend :hi you"));
	irc_input(&c, "/msg NickServ identify secret");
	check("/msg NickServ: no talk, said where we are", irc_find(&c, "NickServ") < 0 && was_sent("PRIVMSG NickServ :identify secret"));
	irc_show(&c, k);
	irc_input(&c, "/JOIN linux");
	check("/JOIN linux: # added", was_sent("JOIN #linux"));
	feed(&c, ":malvina_!u@h JOIN #linux\r\n");
	check("/join: the channel shown when joined", c.cur == irc_find(&c, "#linux"));
	irc_show(&c, k);
	irc_input(&c, "/part bye now");
	check("/part with a message", was_sent("PART #karabas :bye now"));
	irc_input(&c, "/topic");
	check("/topic asks", was_sent("TOPIC #karabas"));
	irc_input(&c, "/frob x");
	check("/frob: unknown", last(&c, k, IRC_L_ERR, 0, "Unknown command: frob (/join, /part, /msg, /query, /me, /nick, /topic, /quit, /close)"));
	irc_show(&c, 0);
	irc_input(&c, "text here");
	check("text in the server's talk: said how", last(&c, 0, IRC_L_ERR, 0, irc_text[M_NOT_CHAN]) && !was_sent("PRIVMSG srv.test :text here"));
	feed(&c, ":malvina_!u@h PART #karabas\r\n");
	check("our PART: the talk closed", irc_find(&c, "#karabas") < 0);
	/* the nick taken after 001: said, no "_" */
	nsent = 0;
	feed(&c, ":srv.test 433 malvina_ andyk :Nickname is already in use\r\n");
	check("433 after 001: said, nothing sent", nsent == 0 && !strcmp(c.nick, "malvina_"));
	/* a line too long: cut at 510, the next one whole */
	char lng[1200];
	strcpy(lng, ":a!b@c PRIVMSG #zx :");
	memset(lng + strlen(lng), 'x', 1000);
	strcpy(lng + 20 + 1000, "\r\n:a!b@c PRIVMSG #zx :after\r\n");
	feed(&c, lng);
	struct irc_rec r;
	check("a line over 512: cut, kept", irc_rec(c.t[z], 1, &r) && strlen(r.text) == 510 - 20 && last(&c, z, IRC_L_MSG, "a", "after"));
	/* what goes out: never over 510 */
	char big[700];
	memset(big, 'y', 650);
	big[650] = 0;
	nsent = 0;
	irc_show(&c, z);
	irc_input(&c, big);
	check("a typed line over 512: cut at 510", nsent == 1 && strlen(sent[0]) == 510);
	/* the ring: 500 lines at most, the newest kept, in order */
	for (int j = 0; j < 1300; j++) {
		char b[80];
		snprintf(b, sizeof b, ":q!q@q PRIVMSG #zx :line %d with some text to fill", j);
		feed(&c, b);
		feed(&c, "\n");
	}
	check("the ring: at most 500 lines", c.t[z]->nlines <= IRC_LINES && c.t[z]->nlines >= 300);
	check("the ring: the newest last", last(&c, z, IRC_L_MSG, "q", "line 1299 with some text to fill"));
	int order = 1;
	for (uint32_t j = 0; j < c.t[z]->nlines && order; j++) {
		char want[80];
		snprintf(want, sizeof want, "line %u with some text to fill", 1299 - j);
		order = irc_rec(c.t[z], j, &r) && !strcmp(r.text, want);
	}
	check("the ring: all in order", order);
	/* the connection lost: said in the server's talk and the joined channels */
	irc_lost(&c, "connection lost");
	check("lost: said, not registered, channels not joined", !c.registered && last(&c, 0, IRC_L_ERR, 0, "connection lost") &&
	      last(&c, z, IRC_L_ERR, 0, "connection lost") && !c.t[z]->joined && !c.t[z]->nnames);
	irc_input(&c, "hello?");
	check("typed when not connected: said", last(&c, z, IRC_L_ERR, 0, "Not connected"));
	/* again: NICK, the channels joined again */
	nsent = 0;
	irc_register(&c, "pw");
	feed(&c, ":srv.test 001 malvina :hi\r\n");
	check("again: PASS, NICK as asked, channels joined", was_sent("PASS pw") && was_sent("NICK malvina") && was_sent("JOIN #karabas,#zx"));
	check("again: a channel of /join joined too", was_sent("JOIN #linux"));
	/* О43: not let in (Ergo's FAIL before 001, 464): said once, denied until the next try; FAIL after 001: its text */
	nsent = 0;
	irc_register(&c, "malvina:bad");
	check("PASS before NICK", nsent >= 2 && !strcmp(sent[0], "PASS malvina:bad") && !strcmp(sent[1], "NICK malvina") && !c.denied);
	feed(&c, ":srv.test FAIL * ACCOUNT_REQUIRED :You must log in with SASL to join this server\r\n");
	check("FAIL ACCOUNT_REQUIRED: denied, said", c.denied && last(&c, 0, IRC_L_ERR, 0, irc_text[M_DENIED]));
	feed(&c, "ERROR :Bye\r\n");
	check("ERROR after it: the server's text", last(&c, 0, IRC_L_ERR, 0, "Bye"));
	irc_register(&c, 0);
	check("the next try: not denied", !c.denied);
	feed(&c, ":srv.test 464 malvina :Password incorrect\r\n");
	check("464: denied", c.denied && last(&c, 0, IRC_L_ERR, 0, irc_text[M_DENIED]));
	irc_register(&c, 0);
	feed(&c, ":srv.test 001 malvina :hi\r\n:srv.test FAIL JOIN SOME_CODE #x :No such thing\r\n");
	check("FAIL after 001: its text, not denied", !c.denied && last(&c, c.cur, IRC_L_ERR, 0, "No such thing"));
	/* talks: 16 at most */
	int full = 0;
	for (int j = 0; j < 20; j++) {
		char b[32];
		snprintf(b, sizeof b, "p%d", j);
		if (irc_open(&c, b, IRC_PRIV) < 0) full = 1;
	}
	check("16 talks at most: said", full && last(&c, c.cur, IRC_L_ERR, 0, irc_text[M_FULL]));
	if (bad) { dump(&c, 0); dump(&c, z); }
	irc_free(&c);
	printf("irchost: %d checks, %d wrong\n", n, bad);
	return bad != 0;
}
