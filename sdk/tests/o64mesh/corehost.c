/* О64 o64mesh: apps/mesh/meshcore.c on the PC (and by qemu as a big-endian machine). real.bin: what a real node said (meshtasticd
 * 2.7.26, a simulated radio, a second node beside it; real.sh), the frames sent to it made by Meshtastic's own library. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "meshcore.h"

static int bad;
static void check(const char *what, long got, long want)
{
	printf("%-64s %8ld %8ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	bad += got != want;
}
static uint8_t sent[70000];
static int nsent, refuse;
static int out(void *ctx, const uint8_t *b, int n)
{
	(void)ctx;
	if (refuse) return 0;
	if (nsent + n > (int)sizeof sent) nsent = 0;
	memcpy(sent + nsent, b, (size_t)n);
	nsent += n;
	return n;
}
static struct mc M;
static uint8_t real[20000];
static int nreal;

static int hex(uint8_t *b, const char *s) { int n = 0; unsigned v; for (; sscanf(s, "%2x", &v) == 1; s += 2) b[n++] = (uint8_t)v; return n; }
static void as_sent(const char *what, uint32_t key, const char *text, uint32_t id, const char *want)    /* the frame = the library's, but for the number */
{
	uint8_t w[400];
	int n = hex(w, want), at = -1;
	nsent = 0;
	check(what, mc_send(&M, key, text, 1000, 1), 1);
	for (int i = 0; i + 5 < nsent; i++) if (sent[i] == 0x35 && sent[i + 5] == 0x48) at = i;
	if (at >= 0) for (int k = 0; k < 4; k++) sent[at + 1 + k] = (uint8_t)(id >> (8 * k));
	check("  as the library makes it", nsent == n && at >= 0 && !memcmp(sent, w, (size_t)n), 1);
	mc_msg_at(&M, M.nmsgs - 1)->id = id;
}
static void begin(void)
{
	mc_init(&M, out, 0, 77);
	mc_ask(&M, 0);
	M.nonce = 0x4D560001;
}
static struct mc_msg *by_id(uint32_t id)
{
	for (int i = 0; i < M.nmsgs; i++) if (mc_msg_at(&M, i)->id == id) return mc_msg_at(&M, i);
	return 0;
}
/* the end of the settings in real.bin */
static int settings(void)
{
	int at = 0;
	while (at + 4 < nreal) {
		int l = real[at + 2] << 8 | real[at + 3];
		if (real[at + 4] == 0x38) return at + 4 + l;
		at += 4 + l;
	}
	return 0;
}
static uint8_t F[600];
static int put(const char *h) { int n = hex(F + 4, h); F[0] = 0x94; F[1] = 0xC3; F[2] = (uint8_t)(n >> 8); F[3] = (uint8_t)n; return n + 4; }
static int told(const char *h, uint32_t now, uint32_t ms) { int n = put(h); return mc_feed(&M, F, n, now, ms); }
static int packet(const char *h, uint32_t now, uint32_t ms)     /* FromRadio.packet of these bytes (fewer than 128) */
{
	char b[300];
	sprintf(b, "12%02x%s", (unsigned)strlen(h) / 2, h);
	return told(b, now, ms);
}

int main(int argc, char **argv)
{
	FILE *f = argc > 1 ? fopen(argv[1], "rb") : 0;
	if (!f) return 2;
	nreal = (int)fread(real, 1, sizeof real, f);
	fclose(f);
	int cfg = settings();
	char b[40];

	/* ---- the real node */
	begin();
	check("asked: the waking bytes, the question", nsent > 36 && sent[0] == 0xC3 && sent[31] == 0xC3 && sent[32] == 0x94 && sent[36] == 0x18, 1);
	check("not asked for a part of the settings", M.nonce != 69420 && M.nonce != 69421, 1);
	int ev = 0;
	for (int i = 0; i < cfg; i++) ev |= mc_feed(&M, real + i, 1, 1000, 1);         /* a byte at a time */
	check("the settings: ready", M.link, MC_READY);
	check("  told", (ev & (MC_EV_LINK | MC_EV_NODES | MC_EV_TALKS)) == (MC_EV_LINK | MC_EV_NODES | MC_EV_TALKS), 1);
	check("  nothing thrown away", M.bad, 0);
	check("  our number", M.my, 0xA01);
	check("  nodes", M.nnodes, 2);
	check("  our name", strcmp(mc_name(&M, 0xA01, b), "Малина"), 0);
	check("  the neighbour", strcmp(mc_name(&M, 0xB02, b), "xDACH"), 0);
	check("  its hops", mc_node_of(&M, 0xB02)->hops, 0);
	check("  the region", strcmp(mc_region(&M), "EU_868"), 0);
	check("  the channel by its preset", strcmp(mc_chan_name(&M, 0), "LongFast"), 0);
	check("  one talk: the channel", M.ntalks == 1 && M.talk[0].key == 0, 1);
	check("  the board", strcmp(M.hw_env, "native"), 0);
	check("  the firmware", strcmp(M.fw, "2.7.26.54e0d8d"), 0);
	as_sent("to the channel", 0, "привет из Malvina OS", 0x11110001,
		"94c300320a3015ffffffff22200801121cd0bfd180d0b8d0b2d0b5d18220d0b8d0b7204d616c76696e61204f53350100111148035001");
	as_sent("to a node", 0xB02, "полил помидоры?", 0x11110002,
		"94c300320a3015020b000022200801121cd0bfd0bed0bbd0b8d0bb20d0bfd0bed0bcd0b8d0b4d0bed180d18b3f350200111148035001");
	as_sent("to it again", 0xB02, "полил помидоры? (2)", 0x11110003,
		"94c300360a3415020b0000222408011220d0bfd0bed0bbd0b8d0bb20d0bfd0bed0bcd0b8d0b4d0bed180d18b3f20283229350300111148035001");
	as_sent("to nobody", 0xDEAD, "есть кто?", 0x11110004,
		"94c300260a2415adde0000221408011210d0b5d181d182d18c20d0bad182d0be3f350400111148035001");
	mc_open(&M, 0xB02);
	mc_feed(&M, real + cfg, nreal - cfg, 1010, 5000);
	check("the channel: on the air", by_id(0x11110001)->state, MC_AIR);
	check("the first private one: no key yet", by_id(0x11110002)->state * 1000 + by_id(0x11110002)->err, MC_FAILED * 1000 + MC_E_NOKEY);
	check("the second: delivered", by_id(0x11110003)->state, MC_DONE);
	check("to nobody: failed", by_id(0x11110004)->state * 1000 + by_id(0x11110004)->err, MC_FAILED * 1000 + 39);
	check("six messages", M.nmsgs, 6);
	int ch = -1, pr = -1;
	for (int i = 0; i < M.nmsgs; i++) if (mc_msg_at(&M, i)->state == MC_IN) { if (mc_msg_at(&M, i)->key == 0) ch = i; else pr = i; }
	check("  one came in the channel", ch >= 0 && !strcmp(mc_msg_at(&M, ch)->text, "всем привет, кто слышит?") && mc_msg_at(&M, ch)->hops == 0, 1);
	check("  one privately", pr >= 0 && !strcmp(mc_msg_at(&M, pr)->text, "да, утром") && mc_msg_at(&M, pr)->key == 0xB02, 1);
	check("  unread: the channel's, not the open talk's", M.talk[0].unread * 10 + M.talk[1].unread, 10);
	check("  none thrown away, none sealed", (long)(M.bad + M.sealed), 0);

	/* ---- a byte lost at every place: no more than the frame it was in and the next one. Lost are the settings when it was in the
	 * first frame (who we are), in the last one, or in the one before it, whose inside is not read: it takes the last one's first byte */
	long lost = 0, deaf = 0;
	for (int i = 0; i < cfg; i++) {
		begin();
		mc_feed(&M, real, i, 1000, 1);
		mc_feed(&M, real + i + 1, cfg - i - 1, 1000, 1);
		mc_tick(&M, 1001, 1500);
		int was = M.link;
		mc_feed(&M, real, cfg, 1000, 2);                                /* the node tells it all again */
		mc_tick(&M, 1002, 2000);
		mc_feed(&M, real + cfg, nreal - cfg, 1003, 2001);
		lost += was != MC_READY;
		deaf += M.link != MC_READY || M.nnodes < 2 || M.nmsgs != 2;
	}
	check("a byte lost: the settings not whole", lost, 23 + 10 + 25);
	check("  deaf after it", deaf, 0);

	/* ---- broken bytes: nothing falls (the sanitizers), the next whole frame is heard */
	srand(5);
	deaf = 0;
	for (int k = 0; k < 3000; k++) {
		static uint8_t x[sizeof real];
		memcpy(x, real, (size_t)nreal);
		for (int j = 0; j < 1 + k % 40; j++) x[rand() % nreal] = (uint8_t)rand();
		begin();
		for (int at = 0; at < nreal;) { int n = 1 + rand() % 300; if (n > nreal - at) n = nreal - at; mc_feed(&M, x + at, n, 1000, 1); at += n; }
		mc_tick(&M, 1002, 1500);
		mc_open(&M, 0);
		int n = M.nmsgs, my = M.my != 0;
		packet("0d99000000" "15ffffffff" "220b" "0801" "12077465737431" "3233" "3577000000", 1003, 1501);
		if (my && M.nmsgs != n + 1 && n < MC_MSGS) deaf++;
	}
	check("broken bytes: deaf after them", deaf, 0);

	/* ---- the numbers of the air */
	check("6.5", mc_f10(0x40D00000), 65);
	check("-4.2", mc_f10(0xC0866666), -42);
	check("11", mc_f10(0x41300000), 110);
	check("-19.75", mc_f10(0xC19E0000), -198);
	check("0.05", mc_f10(0x3D4CCCCD), 1);
	check("0, an endless one", mc_f10(0) * 100000 + mc_f10(0x7F800000), 32000);

	/* ---- made by hand */
	begin();
	mc_feed(&M, real, cfg, 5000, 1);
	/* packet: from 99, to all, Data { text "hi" }, id 5, rx_time 1000, snr -4.2, hop_limit 1, hop_start 3 */
	ev = packet("0d9900000015ffffffff2206080112026869" "3505000000" "3de8030000" "45666686c0" "4801" "7803", 5000, 2);
	struct mc_msg *g = mc_msg_at(&M, 0);
	check("a message: told", ev & (MC_EV_MSG | MC_EV_TALKS | MC_EV_NODES), MC_EV_MSG | MC_EV_TALKS | MC_EV_NODES);
	check("  its hops, SNR", M.nmsgs == 1 ? g->hops * 1000 + g->snr : -1, 2000 - 42);
	check("  its time by our clock", g->time, 5000);
	check("  who has no name", strcmp(mc_name(&M, g->from, b), "!00000099"), 0);
	packet("0d9900000015ffffffff2206080112026869" "3505000000" "3de8030000" "45666686c0" "4801" "7803", 5000, 2);
	check("  the same again: once", M.nmsgs, 1);
	/* node_info 0x55, heard at 900 of the node's clock (100 s before) */
	told("2207" "0855" "2d84030000", 5001, 3);
	check("heard: by our clock", mc_node_of(&M, 0x55) ? (long)mc_heard(&M, mc_node_of(&M, 0x55)) : -1, 4900);
	packet("0d5500000015010a0000220a08011206d0b0ff0ac3281a", 5001, 3);
	check("a bad wire type inside: not a frame", M.nmsgs, 1);
	packet("0d5500000015010a0000220908011205d0b0ff0ac33507000000", 5001, 3);
	check("broken letters: ?, a new line: a space", M.nmsgs == 2 ? strcmp(mc_msg_at(&M, 1)->text, "а? ?") : -1, 0);
	packet("0d5500000015020b0000220508011201613508000000", 5001, 3);
	check("to another: not ours", M.nmsgs, 2);
	packet("0d5500000015010a00002a026162" "3509000000", 5001, 3);
	check("a sealed one: counted, a line without a text", M.sealed == 1 && M.nmsgs == 3 && mc_msg_at(&M, 2)->state == MC_SEALED && !mc_msg_at(&M, 2)->len, 1);
	packet("0d5500000015010a00002206080112026869" "3509000000", 5001, 3);
	check("  told again, now open", M.nmsgs == 4 && mc_msg_at(&M, 3)->state == MC_IN, 1);
	mc_close(&M, 0x55);
	check("a talk closed: out of the list, its lines stay", M.ntalks == 1 && M.nmsgs == 4, 1);
	packet("0d5500000015010a00002206080112026869" "350a000000", 5001, 3);
	check("  a new message brings it back", M.ntalks == 2 && M.talk[1].key == 0x55 && M.talk[1].unread == 1, 1);
	mc_open(&M, 5);
	M.link = MC_ASKED;
	mc_feed(&M, real, cfg, 5001, 3);
	check("a channel the node has no more: out", M.link == MC_READY && M.ntalks == 2 && M.talk[0].key == 0, 1);
	check("the program's own line", mc_note(&M, 0, "ok", 5001) && mc_msg_at(&M, M.nmsgs - 1)->state == MC_NOTE, 1);
	check("a stranger with the text of a debug console", told("", 0, 3) | mc_feed(&M, (const uint8_t *)"INFO | \x94 boot\r\n\x94", 16, 0, 3), 0);
	ev = told("0a00" "4001", 5002, 4);
	check("it began anew: asked anew", M.link == MC_ASKED && (ev & MC_EV_LINK), 1);

	/* ---- the link */
	begin();
	nsent = 0;
	mc_tick(&M, 1, 4999);
	check("silence: waited for 5 s", nsent, 0);
	mc_tick(&M, 5, 5000);
	check("  asked again", nsent > 0, 1);
	mc_feed(&M, real, 40, 6, 6000);
	nsent = 0;
	mc_tick(&M, 10, 10500);
	check("the settings come: not disturbed", nsent, 0);
	mc_tick(&M, 11, 11000);
	check("  they stopped: asked again", nsent > 0 && M.link == MC_NONE, 1);
	M.nonce = 0x4D560001;
	mc_feed(&M, real, cfg, 12, 12000);
	nsent = 0;
	mc_tick(&M, 71, 71999);
	check("quiet for less than a minute: nothing", nsent, 0);
	mc_tick(&M, 72, 72000);
	check("  for a minute: a sign of life asked", nsent, 6);
	mc_tick(&M, 81, 81999);
	check("  waited for", M.link, MC_READY);
	uint8_t q[] = { 0x94, 0xC3, 0, 6, 0x5A, 4, 0x10, 0x10, 0x18, 0x10 };
	mc_feed(&M, q, 10, 81, 81999);
	mc_tick(&M, 82, 82000);
	check("  it answered", M.link, MC_READY);
	mc_tick(&M, 142, 142000);
	ev = mc_tick(&M, 152, 152000);
	check("  no answer: the link is gone", M.link == MC_NONE && (ev & MC_EV_LINK), 1);
	check("nothing is sent without a node", mc_send(&M, 0, "x", 152, 152000), 0);
	M.nonce = 0x4D560001;
	mc_feed(&M, real, cfg, 153, 153000);
	check("it is back", M.link, MC_READY);
	char big[MC_SEND + 2];
	memset(big, 'x', sizeof big);
	big[MC_SEND + 1] = 0;
	check("201 bytes: refused", mc_send(&M, 0, big, 153, 153000), 0);
	big[MC_SEND] = 0;
	nsent = 0;
	check("200 bytes: sent, the length in two bytes", mc_send(&M, 0, big, 153, 153000) && sent[4] == 0x0A && (sent[2] << 8 | sent[3]) == nsent - 4
		&& (sent[5] & 0x7F) + (sent[6] << 7) == nsent - 7, 1);
	ev = mc_tick(&M, 453, 153001);
	check("no word of it for 5 minutes: failed", mc_msg_at(&M, 0)->state * 10 + mc_msg_at(&M, 0)->err + (ev & MC_EV_STATE ? 0 : 100), MC_FAILED * 10 + MC_E_TIMEOUT);
	refuse = 1;
	mc_send(&M, 0, "x", 453, 153002);
	refuse = 0;
	check("the port takes nothing: failed", mc_msg_at(&M, 1)->state * 1000 + mc_msg_at(&M, 1)->err, MC_FAILED * 1000 + MC_E_LINK);

	/* ---- a new name of the node */
	M.nonce = 0x4D560001;
	mc_ask(&M, 160000);
	M.nonce = 0x4D560001;
	mc_feed(&M, real, cfg, 160, 160000);
	uint8_t mine = M.mine;
	M.mine = 3;
	{
		static const char *const want[2] = { "94c3003f0a3d15010a0000222d08061229820226121ad09cd0b0d0bbd0b8d0bdd0b020d0bdd0b020d0b4d0b0d187d0b51a044d4c444130014800350500111148035001",
		                                     "94c3001f0a1d15010a0000220d080612098202061a04d094d090350500111148035001" };
		uint8_t want_b[100];
		for (int k = 0; k < 2; k++) {
			int n = hex(want_b, want[k]), at = n - 9;
			nsent = 0;
			check(k ? "the short name alone" : "a new name, the flags given back", mc_rename(&M, k ? 0 : "Малина на даче", k ? "ДА" : "MLDA", 161000), 1);
			if (nsent == n) for (int i = 0; i < 4; i++) sent[at + 1 + i] = (uint8_t)(0x11110005 >> (8 * i));
			check("  as the library makes it", nsent == n && !memcmp(sent, want_b, (size_t)n), 1);
			check("  the node restarts: no link", M.link == MC_NONE && M.restart, 1);
			M.link = MC_READY;
			M.mine = 0;
		}
	}
	M.link = MC_NONE;
	nsent = 0;
	mc_tick(&M, 175, 175999);
	check("  not asked for 15 s", nsent, 0);
	mc_tick(&M, 176, 176000);
	check("  then asked", nsent > 0 && !M.restart, 1);
	M.nonce = 0x4D560001;
	mc_feed(&M, real, cfg, 177, 177000);
	check("  the flags as the node tells them", M.link == MC_READY && M.mine == mine, 1);
	mc_rename(&M, "x", 0, 178000);
	nsent = 0;
	told("4001", 180, 180000);
	check("  it says it began anew: asked at once", nsent > 0 && !M.restart, 1);
	M.nonce = 0x4D560001;
	mc_feed(&M, real, cfg, 181, 181000);
	nsent = 0;
	check("a name of 40 bytes, a short one of 5, none: refused", mc_rename(&M, "1234567890123456789012345678901234567890", 0, 1) + mc_rename(&M, 0, "12345", 1)
		+ mc_rename(&M, "", 0, 1) + nsent, 0);
	check("  39 and 4 are taken", mc_rename(&M, "123456789012345678901234567890123456789", "1234", 182000), 1);
	check("  not while it restarts", mc_rename(&M, "y", 0, 182000), 0);
	{
		told("220c0881141207120161" "30014801", 183, 183000);
		check("  licensed, not messagable: known", M.mine, 7);
		told("220a0881141205120161" "4800", 183, 183000);
		check("  only told that it is messagable", M.mine, 2);
		told("220a0882161205120161" "3001", 183, 183000);
		check("  another's flags: not ours", M.mine, 2);
	}
	mc_ask(&M, 184000);
	M.nonce = 0x4D560001;
	mc_feed(&M, real, cfg, 184, 184000);

	/* ---- the history's lines */
	{
		static struct mc H;
		char b[MC_LINE], c[MC_LINE];
		struct mc_msg g = { .id = 0xFFFFFFFE, .from = 0xDA0A, .key = 0xDA0A, .time = 4000000000u, .snr = -42, .has_snr = 1, .hops = 2, .state = MC_IN };
		mc_init(&H, 0, 0, 1);
		strcpy(g.text, " да, утром  ");
		mc_line(&g, b);
		check("a line", strcmp(b, "m 4000000000 da0a da0a fffffffe 4 0 2 -42  да, утром  "), 0);
		check("  in again, the same", mc_line_in(&H, b) && mc_line(mc_msg_at(&H, 0), c) && !strcmp(b, c) && H.ntalks == 1 && !H.talk[0].unread, 1);
		check("ours, on its way; then its state", mc_line_in(&H, "m 5 1 a01 77 0 0 ff - x") && mc_line_in(&H, "s a01 77 3 5"), 1);
		check("  a state of one that is not here", mc_line_in(&H, "s a01 78 2 0") && mc_msg_at(&H, 1)->state == MC_FAILED, 1);
		check("  failed, no answer", mc_msg_at(&H, 1)->state * 10 + mc_msg_at(&H, 1)->err, MC_FAILED * 10 + MC_E_NOACK);
		mc_line_state(mc_msg_at(&H, 1), b);
		check("  its line", strcmp(b, "s a01 77 3 5"), 0);
		static const char *const no[] = { "", "m", "m 5", "m 5 1 a01 77 0 0 ff", "m 5 1 a01 77 6 0 ff - x", "m 5 1 a01 77 0 0 100 - x", "m 5 1 a01 77 0 0 ff z x", "m  1 a01 77 0 0 ff - x",
		                                  "s a01 77 4 0", "s a01 77 3", "s a01 77 3 5 x", "c 1", "c", "x 1 2 3", "m 5 1 a01 77 0 0 ff 99999 x" };
		int took = 0;
		for (unsigned i = 0; i < sizeof no / sizeof no[0]; i++) took += mc_line_in(&H, no[i]);
		check("broken lines: none taken", took * 1000 + H.nmsgs, 2);
		memset(c, 'w', sizeof c);
		memcpy(c, "m 5 1 a01 77 0 0 ff - ", 22);
		c[sizeof c - 1] = 0;
		check("a line too long: cut", mc_line_in(&H, c) && mc_msg_at(&H, 2)->len == MC_TEXT - 1, 1);
		check("a talk closed", mc_line_in(&H, "c da0a") && H.ntalks == 1 && H.talk[0].key == 1, 1);
		mc_line_in(&H, "m 6 da0a da0a 9 4 0 2 - y");
		mc_forget(&H);
		check("another node: the channels alone", H.nmsgs == 0 && H.ntalks == 1 && H.talk[0].key == 1, 1);
	}

	/* ---- full tables */
	for (uint32_t i = 0; i < 260; i++) {
		char h[80];
		sprintf(h, "0d%02x%02x000015ffffffff220508011201%02x35%02x%02x0000", (int)(i & 255), 0x10 + (int)(i >> 8), 0x61, (int)(i & 255), 1 + (int)(i >> 8));
		packet(h, 1000 + i, 153003);
	}
	check("260 nodes: the table is full, the last is there", M.nnodes == MC_NODES && mc_node_of(&M, 0x1103), 1);
	check("  we are there, the first is not", mc_node_of(&M, 0xA01) && !mc_node_of(&M, 0x1000), 1);
	for (uint32_t i = 0; i < 500; i++) mc_send(&M, 0, i == 499 ? "last" : "m", 2000, 153004);
	check("messages: the last 400", M.nmsgs == MC_MSGS && !strcmp(mc_msg_at(&M, MC_MSGS - 1)->text, "last"), 1);
	for (uint32_t i = 0; i < 100; i++) mc_open(&M, 0x7000 + i);
	check("talks: no more than there is room", M.ntalks, MC_TALKS);
	check("a channel stands before the private ones", (M.ntalks = 0, mc_open(&M, 0xB02), mc_open(&M, 3), mc_open(&M, 1)) == 0 && M.talk[1].key == 3 && M.talk[2].key == 0xB02, 1);
	printf("corehost END %d WRONG\n", bad);
	return bad != 0;
}
