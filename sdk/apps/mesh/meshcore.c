/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О64: meshcore.h. A frame: 94 C3, the length (2 bytes, the high one first, up to 512), a protobuf message: ToRadio out, FromRadio in;
 * between the frames the node may print text. There is no checksum: a frame which is not a whole FromRadio is thrown away from its
 * first two bytes on, and the search goes on inside it (bytes were lost: the next frame's start may be there). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "meshcore.h"

#define ASK_MS     5000                 /* no answer: ask again */
#define BEAT_MS   60000                 /* a sign of life asked for; the node answers with its queue's state */
#define ANSWER_MS 10000                 /* nothing came for so long after it: the node is gone */
#define RESTART_MS 15000                /* a new name: it saves it, waits for 7 s and starts anew, telling so; no word: asked */
#define PART_MS    1000                 /* a frame without its end */
#define WAIT_S      300                 /* the state of a sent message: not waited for longer */

/* ---- protobuf, read: numbers of the wire in any byte order of the machine */
struct pb { const uint8_t *p, *e, *s; uint32_t f, w, v, n; int bad; };         /* a field: number, wire type, value or bytes s, n */
static struct pb pb_of(const uint8_t *p, uint32_t n) { struct pb b = { p, p + n, 0, 0, 0, 0, 0, 0 }; return b; }
static struct pb pb_in(const struct pb *b) { return pb_of(b->s, b->n); }
static uint32_t varint(struct pb *b)    /* the low 32 bits */
{
	uint32_t v = 0;
	for (int k = 0; k < 10; k++) {
		if (b->p == b->e) break;
		uint8_t c = *b->p++;
		if (k < 5) v |= (uint32_t)(c & 0x7F) << (7 * k);
		if (!(c & 0x80)) return v;
	}
	b->bad = 1;
	return 0;
}
static int pb_next(struct pb *b)        /* 1: a field; 0: the end, or bad */
{
	if (b->bad || b->p == b->e) return 0;
	uint32_t t = varint(b), room, k;
	b->f = t >> 3;
	b->w = t & 7;
	b->s = b->p;
	b->n = b->v = 0;
	if (b->bad || !b->f) { b->bad = 1; return 0; }
	if (b->w == 0) { b->v = varint(b); return !b->bad; }
	if (b->w == 2) { b->n = varint(b); if (b->bad) return 0; b->s = b->p; k = b->n; }
	else if (b->w == 5) k = 4;
	else if (b->w == 1) k = 8;
	else { b->bad = 1; return 0; }
	room = (uint32_t)(b->e - b->p);
	if (k > room) { b->bad = 1; return 0; }
	if (b->w == 5) b->v = b->p[0] | (uint32_t)b->p[1] << 8 | (uint32_t)b->p[2] << 16 | (uint32_t)b->p[3] << 24;
	b->p += k;
	return 1;
}
static int sub(const struct pb *b, uint32_t f) { return b->f == f && b->w == 2; }
static int num(const struct pb *b, uint32_t f) { return b->f == f && b->w == 0; }
static int fix(const struct pb *b, uint32_t f) { return b->f == f && b->w == 5; }

int mc_f10(uint32_t v)
{
	int e = (int)(v >> 23 & 0xFF) - 127;
	if (e < -5) return 0;
	if (e > 11) return v >> 31 ? -32000 : 32000;
	uint32_t m = ((v & 0x7FFFFF) | 0x800000) * 10, d = (uint32_t)(23 - e);
	m = (m + (1u << (d - 1))) >> d;
	return v >> 31 ? -(int)m : (int)m;
}

/* the text of somebody else: whole letters of UTF-8 only, no control characters; its length */
static int text(char *to, int size, const uint8_t *s, uint32_t n)
{
	int k = 0;
	while (n) {
		uint32_t c = *s, l = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
		uint32_t i = 1;
		if (!l || l > n) i = 0;
		else while (i < l && (s[i] & 0xC0) == 0x80) i++;
		if (i != l || !l) { s++; n--; if (k + 1 >= size) break; to[k++] = '?'; continue; }
		if (k + (int)l >= size) break;
		if (l == 1) to[k++] = c < 0x20 || c == 0x7F ? ' ' : (char)c;
		else { memcpy(to + k, s, l); k += (int)l; }
		s += l;
		n -= l;
	}
	to[k] = 0;
	return k;
}

/* ---- out */
static uint8_t *put_v(uint8_t *p, uint32_t v) { while (v > 0x7F) { *p++ = (uint8_t)(v | 0x80); v >>= 7; } *p++ = (uint8_t)v; return p; }
static uint8_t *put_4(uint8_t *p, uint8_t tag, uint32_t v)
{
	*p++ = tag;
	for (int k = 0; k < 4; k++, v >>= 8) *p++ = (uint8_t)v;
	return p;
}
static int frame(struct mc *m, uint8_t *f, uint8_t *e, uint32_t ms)     /* f: 4 bytes for the head, then the message up to e */
{
	int n = (int)(e - f) - 4;
	f[0] = 0x94; f[1] = 0xC3; f[2] = (uint8_t)(n >> 8); f[3] = (uint8_t)n;
	m->t_out = ms;
	return m->out(m->ctx, f, n + 4) == n + 4;
}

void mc_init(struct mc *m, int (*out)(void *, const uint8_t *, int), void *ctx, uint32_t seed)
{
	memset(m, 0, sizeof *m);
	m->out = out;
	m->ctx = ctx;
	m->seed = seed ? seed : 1;
	m->open = MC_ALL;
	m->hop_limit = 3;
}
static uint32_t rnd(struct mc *m)
{
	uint32_t v = m->seed;
	v ^= v << 13; v ^= v >> 17; v ^= v << 5;
	return m->seed = v;
}
void mc_ask(struct mc *m, uint32_t ms)
{
	uint8_t w[32], f[16], *p = f + 4;
	memset(w, 0xC3, sizeof w);              /* wakes a sleeping node; no frame begins so */
	m->out(m->ctx, w, sizeof w);
	do m->nonce = rnd(m) >> 4; while (m->nonce == 69420 || m->nonce == 69421);      /* those two: a part of the settings */
	*p++ = 0x18;
	frame(m, f, put_v(p, m->nonce), ms);
	m->t_ask = ms;
	m->waits = m->restart = 0;
	if (m->link == MC_READY) m->link = MC_ASKED;
}

/* ---- nodes, talks, messages */
struct mc_node *mc_node_of(struct mc *m, uint32_t n)
{
	for (int i = 0; i < m->nnodes; i++) if (m->node[i].num == n) return &m->node[i];
	return 0;
}
uint32_t mc_heard(const struct mc *m, const struct mc_node *n)
{
	return !n->heard ? 0 : n->here || !m->has_skew ? n->heard : n->heard + (uint32_t)m->skew;
}
static struct mc_node *node_new(struct mc *m, uint32_t n)       /* found or made; full: in place of the one silent for the longest time */
{
	struct mc_node *d = mc_node_of(m, n);
	if (d) return d;
	if (m->nnodes < MC_NODES) d = &m->node[m->nnodes++];
	else {
		for (int i = 0; i < m->nnodes; i++)
			if (m->node[i].num != m->my && (!d || mc_heard(m, &m->node[i]) < mc_heard(m, d))) d = &m->node[i];
	}
	memset(d, 0, sizeof *d);
	d->num = n;
	d->hops = d->battery = 255;
	return d;
}
const char *mc_name(struct mc *m, uint32_t n, char b[40])
{
	struct mc_node *d = mc_node_of(m, n);
	if (d && d->name[0]) return strcpy(b, d->name);
	b[0] = '!';
	for (int i = 0; i < 8; i++) b[1 + i] = "0123456789abcdef"[n >> (28 - 4 * i) & 15];
	b[9] = 0;
	return b;
}
static const char *const regions[] = { "", "US", "EU_433", "EU_868", "CN", "JP", "ANZ", "KR", "TW", "RU", "IN", "NZ_865", "TH", "LORA_24", "UA_433", "UA_868",
	"MY_433", "MY_919", "SG_923", "PH_433", "PH_868", "PH_915", "ANZ_433", "KZ_433", "KZ_863", "NP_865", "BR_902", "ITU1_2M", "ITU2_2M", "EU_866", "EU_874",
	"EU_917", "EU_N_868", "ITU3_2M", "ITU1_70CM", "ITU2_70CM", "ITU3_70CM", "ITU2_125CM" };
static const char *const presets[] = { "LongFast", "LongSlow", "VeryLongSlow", "MediumSlow", "MediumFast", "ShortSlow", "ShortFast", "LongMod", "ShortTurbo",
	"LongTurbo", "LiteFast", "LiteSlow", "NarrowFast", "NarrowSlow", "TinyFast", "TinySlow", "MediumTurbo" };
const char *mc_region(const struct mc *m) { return m->region < sizeof regions / sizeof *regions ? regions[m->region] : "?"; }
const char *mc_preset(const struct mc *m) { return !m->use_preset ? "Custom" : m->preset < sizeof presets / sizeof *presets ? presets[m->preset] : "?"; }
const char *mc_chan_name(const struct mc *m, int i) { return m->chan[i].name[0] ? m->chan[i].name : mc_preset(m); }

int mc_open(struct mc *m, uint32_t key)
{
	int i;
	if (key == MC_ALL) { m->open = key; return -1; }
	for (i = 0; i < m->ntalks && m->talk[i].key != key; i++) {}
	if (i == m->ntalks) {
		if (i == MC_TALKS) return -1;
		int at = i;                                             /* the channels first, by their numbers; then the private ones as they came */
		while (key < MC_CHANS && at > 0 && m->talk[at - 1].key > key) { m->talk[at] = m->talk[at - 1]; at--; }
		m->talk[i = at].key = key;
		m->ntalks++;
	}
	m->talk[i].unread = 0;
	m->open = key;
	return i;
}
static struct mc_talk *talk_new(struct mc *m, uint32_t key)     /* found or made, without opening it */
{
	uint32_t was = m->open;
	for (int i = 0; i < m->ntalks; i++) if (m->talk[i].key == key) return &m->talk[i];
	int i = mc_open(m, key);
	m->open = was;
	return i < 0 ? 0 : &m->talk[i];
}
struct mc_msg *mc_msg_at(struct mc *m, int i) { return &m->msg[(m->first + i) % MC_MSGS]; }
static struct mc_msg *msg_new(struct mc *m)
{
	if (m->nmsgs == MC_MSGS) { m->first = (m->first + 1) % MC_MSGS; m->nmsgs--; }
	struct mc_msg *g = mc_msg_at(m, m->nmsgs++);
	memset(g, 0, sizeof *g);
	return g;
}

void mc_close(struct mc *m, uint32_t key)
{
	int k = 0;
	for (int i = 0; i < m->ntalks; i++) if (m->talk[i].key != key) m->talk[k++] = m->talk[i];
	m->ntalks = k;
	if (m->open == key) m->open = MC_ALL;
}
struct mc_msg *mc_note(struct mc *m, uint32_t key, const char *s, uint32_t now)
{
	if (!talk_new(m, key)) return 0;
	struct mc_msg *g = msg_new(m);
	g->key = key;
	g->time = now;
	g->state = MC_NOTE;
	g->hops = 255;
	g->len = (uint8_t)text(g->text, sizeof g->text, (const uint8_t *)s, (uint32_t)strlen(s));
	return g;
}

void mc_forget(struct mc *m)
{
	int k = 0;
	for (int i = 0; i < m->ntalks; i++) if (m->talk[i].key < MC_CHANS) { m->talk[k] = m->talk[i]; m->talk[k++].unread = 0; }
	m->ntalks = k;
	m->first = m->nmsgs = 0;
	if (m->open != MC_ALL && m->open >= MC_CHANS) m->open = MC_ALL;
}
int mc_line(const struct mc_msg *g, char b[MC_LINE])
{
	char snr[12] = "-";
	if (g->has_snr) snprintf(snr, sizeof snr, "%d", g->snr);
	return snprintf(b, MC_LINE, "m %lu %lx %lx %lx %x %x %x %s %s", (unsigned long)g->time, (unsigned long)g->key, (unsigned long)g->from, (unsigned long)g->id,
	                (unsigned)g->state, (unsigned)g->err, (unsigned)g->hops, snr, g->text);
}
int mc_line_state(const struct mc_msg *g, char b[MC_LINE])
{
	return snprintf(b, MC_LINE, "s %lx %lx %x %x", (unsigned long)g->from, (unsigned long)g->id, (unsigned)g->state, (unsigned)g->err);
}
int mc_line_in(struct mc *m, const char *s)
{
	char c = *s, *e;
	unsigned long v[7];
	int want = c == 'm' ? 7 : c == 's' ? 4 : c == 'c' ? 1 : 0;
	if (!want || *++s != ' ') return 0;
	for (int i = 0; i < want; i++) {
		if (*s != ' ') return 0;
		s++;
		if (!((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f'))) return 0;
		v[i] = strtoul(s, &e, c == 'm' && !i ? 10 : 16);
		s = e;
	}
	if (c == 'c') {
		if (*s || v[0] < MC_CHANS) return 0;
		mc_close(m, (uint32_t)v[0]);
		return 1;
	}
	if (c == 's') {
		if (*s || v[2] > MC_FAILED || v[3] > 255) return 0;
		for (int i = m->nmsgs - 1; i >= 0; i--) {
			struct mc_msg *g = mc_msg_at(m, i);
			if (g->from != v[0] || g->id != v[1] || g->state > MC_FAILED) continue;
			g->state = (uint8_t)v[2];
			g->err = (uint8_t)v[3];
			g->kept = (uint8_t)(g->state + 1);
			break;
		}
		return 1;
	}
	int has = 0;
	long snr = 0;
	if (*s++ != ' ' || v[4] >= MC_NOTE || v[5] > 255 || v[6] > 255) return 0;
	if (*s == '-' && s[1] == ' ') s++;
	else {
		snr = strtol(s, &e, 10);
		if (e == s || snr < -2000 || snr > 2000) return 0;
		has = 1;
		s = e;
	}
	if (*s++ != ' ' || !talk_new(m, (uint32_t)v[1])) return 0;
	struct mc_msg *g = msg_new(m);
	g->time = (uint32_t)v[0];
	g->key = (uint32_t)v[1];
	g->from = (uint32_t)v[2];
	g->id = (uint32_t)v[3];
	g->state = (uint8_t)v[4];
	g->err = (uint8_t)v[5];
	g->hops = (uint8_t)v[6];
	g->snr = (int16_t)snr;
	g->has_snr = (uint8_t)has;
	g->told = 1;
	g->kept = (uint8_t)(g->state + 1);
	g->len = (uint8_t)text(g->text, sizeof g->text, (const uint8_t *)s, (uint32_t)strlen(s));
	return 1;
}

/* ToRadio.packet, decoded: Data of this port */
static int data_out(struct mc *m, uint32_t to, uint32_t chan, uint32_t id, uint8_t port, const void *s, uint32_t n, uint32_t ms)
{
	uint8_t f[4 + 300], in[MC_SEND + 8], *p = in, *q;
	*p++ = 0x08; *p++ = port;                                       /* Data: portnum, payload */
	*p++ = 0x12; p = put_v(p, n);
	memcpy(p, s, n); p += n;
	uint32_t dn = (uint32_t)(p - in);
	q = put_4(f + 7, 0x15, to);                                     /* MeshPacket: to, channel, decoded, id, hop_limit, want_ack */
	if (chan) { *q++ = 0x18; q = put_v(q, chan); }
	*q++ = 0x22; q = put_v(q, dn);
	memcpy(q, in, dn); q += dn;
	q = put_4(q, 0x35, id);
	*q++ = 0x48; q = put_v(q, m->hop_limit);
	*q++ = 0x50; *q++ = 1;
	uint32_t pn = (uint32_t)(q - f) - 7;                            /* ToRadio.packet; its length takes one byte or two */
	uint8_t *b = pn > 127 ? f : f + 1;
	b[4] = 0x0A;
	put_v(b + 5, pn);
	return frame(m, b, q, ms);
}
static uint8_t *put_s(uint8_t *p, uint8_t tag, const char *s, uint32_t n) { *p++ = tag; *p++ = (uint8_t)n; memcpy(p, s, n); return p + n; }
int mc_rename(struct mc *m, const char *name, const char *sname, uint32_t ms)
{
	uint8_t b[64], *p = b + 3;
	size_t n = name ? strlen(name) : 0, k = sname ? strlen(sname) : 0;
	uint32_t id;
	if (m->link != MC_READY || !(n + k) || n > MC_NAME || k > MC_SNAME) return 0;
	if (n) p = put_s(p, 0x12, name, (uint32_t)n);                   /* User: long_name, short_name; one left out stays, the flags do not */
	if (k) p = put_s(p, 0x1A, sname, (uint32_t)k);
	if (m->mine & 1) { *p++ = 0x30; *p++ = 1; }
	if (m->mine & 2) { *p++ = 0x48; *p++ = m->mine >> 2 & 1; }
	b[0] = 0x82; b[1] = 0x02;                                       /* AdminMessage.set_owner */
	b[2] = (uint8_t)(p - b - 3);
	do id = rnd(m); while (!id);
	if (!data_out(m, m->my, 0, id, 6, b, 3u + b[2], ms)) return 0;
	m->link = MC_NONE;
	m->restart = 1;
	return 1;
}
int mc_send(struct mc *m, uint32_t key, const char *s, uint32_t now, uint32_t ms)
{
	size_t n = strlen(s);
	if (!n || n > MC_SEND || m->link != MC_READY) return 0;
	struct mc_node *d = key < MC_CHANS ? 0 : mc_node_of(m, key);
	struct mc_msg *g;
	if (!talk_new(m, key)) return 0;
	g = msg_new(m);
	do g->id = rnd(m); while (!g->id);
	g->from = m->my;
	g->key = key;
	g->time = now;
	g->hops = 255;
	g->len = (uint8_t)n;
	memcpy(g->text, s, n + 1);
	if (!data_out(m, key < MC_CHANS ? MC_ALL : key, key < MC_CHANS ? key : d ? d->chan : 0, g->id, 1, s, (uint32_t)n, ms)) { g->state = MC_FAILED; g->err = MC_E_LINK; }
	return 1;
}

/* ---- in: 1 and *ev, or 0: not a whole message (nothing of it is taken when "take" is 0) */
struct pkt { uint32_t from, to, id, time, req, port; uint8_t chan, hop_limit, hop_start, has_snr, sealed; int16_t snr; const uint8_t *s; uint32_t n; };

static uint8_t flags(struct pb b)       /* of User: mc.mine */
{
	uint8_t f = 0;
	while (pb_next(&b)) {
		if (num(&b, 6) && b.v) f |= 1;
		else if (num(&b, 9)) f |= b.v ? 6 : 2;
	}
	return f;
}
static int user(struct pb b, struct mc_node *d)
{
	while (pb_next(&b)) {
		if (!d) continue;
		if (sub(&b, 2)) text(d->name, sizeof d->name, b.s, b.n);
		else if (sub(&b, 3)) text(d->sname, sizeof d->sname, b.s, b.n);
	}
	return !b.bad;
}
static int metrics(struct pb b, struct mc_node *d)      /* DeviceMetrics */
{
	while (pb_next(&b)) if (d && num(&b, 1)) d->battery = b.v > 101 ? 101 : (uint8_t)b.v;
	return !b.bad;
}
static int node_info(struct mc *m, struct pb b, int take)
{
	struct pb c = b;
	struct mc_node *d = 0;
	uint32_t n = 0;
	while (pb_next(&c)) if (num(&c, 1)) n = c.v;
	if (c.bad) return 0;
	if (take && n) d = node_new(m, n);
	while (pb_next(&b)) {
		if (sub(&b, 2)) { if (!user(pb_in(&b), d)) return 0; if (d && n == m->my) m->mine = flags(pb_in(&b)); }
		else if (sub(&b, 6)) { if (!metrics(pb_in(&b), d)) return 0; }
		else if (!d) continue;
		else if (fix(&b, 4)) { d->snr = (int16_t)mc_f10(b.v); d->has_snr = b.v != 0; }
		else if (fix(&b, 5)) { d->heard = b.v; d->here = 0; }
		else if (num(&b, 7)) d->chan = b.v < MC_CHANS ? (uint8_t)b.v : 0;
		else if (num(&b, 9)) d->hops = b.v < 255 ? (uint8_t)b.v : 255;
	}
	return !b.bad;
}
static int channel(struct mc *m, struct pb b, int take)
{
	uint32_t at = 0, role = 0;
	char name[12] = "";
	while (pb_next(&b)) {
		if (num(&b, 1)) at = b.v;
		else if (num(&b, 3)) role = b.v;
		else if (sub(&b, 2)) {
			struct pb c = pb_in(&b);
			while (pb_next(&c)) if (sub(&c, 3)) text(name, sizeof name, c.s, c.n);
			if (c.bad) return 0;
		}
	}
	if (b.bad) return 0;
	if (take && at < MC_CHANS) {
		m->chan[at].role = (uint8_t)role;
		strcpy(m->chan[at].name, name);
		if (role) talk_new(m, at);
	}
	return 1;
}
static int config(struct mc *m, struct pb b, int take)
{
	while (pb_next(&b)) {
		if (!sub(&b, 6)) continue;                              /* lora; its zeros are not sent */
		struct pb c = pb_in(&b);
		uint32_t v[9] = { 0 };
		while (pb_next(&c)) if (c.f < 9 && !c.w) v[c.f] = c.v;
		if (c.bad) return 0;
		if (!take) continue;
		m->use_preset = (uint8_t)v[1];
		m->preset = (uint8_t)v[2];
		m->region = (uint8_t)v[7];
		m->hop_limit = v[8] && v[8] < 8 ? (uint8_t)v[8] : 3;
	}
	return !b.bad;
}

static void routed(struct mc *m, const struct pkt *k, int *ev)  /* the fate of a message of ours */
{
	struct pb b = pb_of(k->s, k->n);
	uint32_t err = 0;
	while (pb_next(&b)) { if (num(&b, 3)) err = b.v; else if (b.f < 3) return; }    /* 1, 2: a route, not a fate */
	if (b.bad) return;
	for (int i = m->nmsgs - 1; i >= 0; i--) {
		struct mc_msg *g = mc_msg_at(m, i);
		if (g->id != k->req || g->state > MC_FAILED) continue;
		int priv = g->key >= MC_CHANS, st;
		if (g->state == MC_DONE) return;
		if (!err) st = priv && k->from == g->key ? MC_DONE : MC_AIR;
		else st = !priv && err == MC_E_NOACK ? MC_AIR : MC_FAILED;      /* a channel: on the air, though nobody passed it on */
		if (g->state == MC_FAILED && st == MC_AIR) return;
		g->state = (uint8_t)st;
		g->err = st == MC_FAILED ? (uint8_t)err : 0;
		*ev |= MC_EV_STATE;
		return;
	}
}
static void message(struct mc *m, const struct pkt *k, uint32_t now, int *ev)
{
	uint32_t key = k->to == MC_ALL ? k->chan : k->from;
	if ((k->to != MC_ALL && k->to != m->my) || k->from == m->my || (k->to == MC_ALL && key >= MC_CHANS)) return;
	for (int i = m->nmsgs - 1; i >= 0; i--) {                       /* told twice */
		struct mc_msg *g = mc_msg_at(m, i);
		if (g->id == k->id && g->from == k->from && (k->sealed || g->state != MC_SEALED)) return;
	}
	struct mc_talk *t = talk_new(m, key);
	if (!t) return;
	struct mc_msg *g = msg_new(m);
	g->id = k->id;
	g->from = k->from;
	g->key = key;
	g->time = k->time && m->has_skew ? k->time + (uint32_t)m->skew : now;
	g->state = k->sealed ? MC_SEALED : MC_IN;
	g->snr = k->snr;
	g->has_snr = k->has_snr;
	g->hops = k->hop_start && k->hop_start >= k->hop_limit ? k->hop_start - k->hop_limit : 255;
	g->len = (uint8_t)text(g->text, sizeof g->text, k->s, k->n);
	*ev |= MC_EV_MSG;
	if (key != m->open && t->unread < 999) t->unread++;
	*ev |= MC_EV_TALKS;
}
static int packet(struct mc *m, struct pb b, int take, uint32_t now, int *ev)
{
	struct pkt k;
	memset(&k, 0, sizeof k);
	while (pb_next(&b)) {
		if (fix(&b, 1)) k.from = b.v;
		else if (fix(&b, 2)) k.to = b.v;
		else if (num(&b, 3)) k.chan = b.v > 255 ? 255 : (uint8_t)b.v;
		else if (sub(&b, 4)) {
			struct pb c = pb_in(&b);
			while (pb_next(&c)) {
				if (num(&c, 1)) k.port = c.v;
				else if (sub(&c, 2)) { k.s = c.s; k.n = c.n; }
				else if (fix(&c, 6)) k.req = c.v;
			}
			if (c.bad) return 0;
		}
		else if (sub(&b, 5)) k.sealed = 1;
		else if (fix(&b, 6)) k.id = b.v;
		else if (fix(&b, 7)) k.time = b.v;
		else if (fix(&b, 8)) { k.snr = (int16_t)mc_f10(b.v); k.has_snr = b.v != 0; }
		else if (num(&b, 9)) k.hop_limit = b.v > 7 ? 7 : (uint8_t)b.v;
		else if (num(&b, 15)) k.hop_start = b.v > 7 ? 7 : (uint8_t)b.v;
	}
	if (b.bad) return 0;
	if (!take) return 1;
	if (!k.from) k.from = m->my;
	if (k.time) { m->skew = (int32_t)(now - k.time); m->has_skew = 1; }
	if (k.from != m->my) {
		struct mc_node *d = node_new(m, k.from);
		d->heard = now;
		d->here = 1;
		if (k.has_snr) { d->snr = k.snr; d->has_snr = 1; }
		if (k.hop_start && k.hop_start >= k.hop_limit) d->hops = k.hop_start - k.hop_limit;
		*ev |= MC_EV_NODES;
	}
	if (k.sealed) { if (k.to == m->my && k.from != m->my) { m->sealed++; message(m, &k, now, ev); } return 1; }
	if (!k.s) return 1;                                             /* nothing in it */
	if (k.port == 1 || k.port == 11) message(m, &k, now, ev);       /* a text, an alert */
	else if (k.port == 5) { if (k.req) routed(m, &k, ev); }
	else if (k.port == 4 && user(pb_of(k.s, k.n), 0)) { user(pb_of(k.s, k.n), node_new(m, k.from)); *ev |= MC_EV_NODES; }
	else if (k.port == 67) {
		struct pb c = pb_of(k.s, k.n);
		while (pb_next(&c)) if (sub(&c, 2) && metrics(pb_in(&c), 0)) { metrics(pb_in(&c), node_new(m, k.from)); *ev |= MC_EV_NODES; }
	}
	return 1;
}
static int from_radio(struct mc *m, const uint8_t *s, uint32_t n, int take, uint32_t now, uint32_t ms, int *ev)
{
	struct pb b = pb_of(s, n);
	while (pb_next(&b)) {
		struct pb c = pb_in(&b);
		if (sub(&b, 2)) { if (!packet(m, c, take, now, ev)) return 0; }
		else if (sub(&b, 3)) {                                  /* my_info: the settings begin */
			uint32_t my = 0;
			while (pb_next(&c)) {
				if (num(&c, 1)) my = c.v;
				else if (take && sub(&c, 13)) text(m->hw_env, sizeof m->hw_env, c.s, c.n);
			}
			if (c.bad) return 0;
			if (!take) continue;
			if (my != m->my) {                              /* another node was plugged in */
				m->nnodes = 0;
				m->has_skew = 0;
			}
			m->my = my;
			memset(m->chan, 0, sizeof m->chan);
			m->link = MC_ASKED;
			*ev |= MC_EV_LINK;
		}
		else if (sub(&b, 4)) { if (!node_info(m, c, take)) return 0; if (take) *ev |= MC_EV_NODES; }
		else if (sub(&b, 5)) { if (!config(m, c, take)) return 0; }
		else if (sub(&b, 10)) { if (!channel(m, c, take)) return 0; if (take) *ev |= MC_EV_TALKS; }
		else if (sub(&b, 13)) {
			while (pb_next(&c)) if (take && sub(&c, 1)) text(m->fw, sizeof m->fw, c.s, c.n);
			if (c.bad) return 0;
		}
		else if (sub(&b, 11)) {                                 /* the queue: refused at once */
			uint32_t res = 0, id = 0;
			while (pb_next(&c)) { if (num(&c, 1)) res = c.v; else if (num(&c, 4)) id = c.v; }
			if (c.bad) return 0;
			if (take && res && id) for (int i = m->nmsgs - 1; i >= 0; i--) {
				struct mc_msg *g = mc_msg_at(m, i);
				if (g->id == id && g->state == MC_SENDING) { g->state = MC_FAILED; g->err = (uint8_t)res; *ev |= MC_EV_STATE; break; }
			}
		}
		else if (num(&b, 7)) { if (take && b.v == m->nonce && m->my && m->link != MC_READY) {
			m->link = MC_READY;
			for (uint32_t i = 0; i < MC_CHANS; i++) if (!m->chan[i].role) mc_close(m, i);   /* channels it has no more */
			*ev |= MC_EV_LINK | MC_EV_TALKS;
		} }
		else if (num(&b, 8)) { if (take && b.v) { mc_ask(m, ms); *ev |= MC_EV_LINK; } }          /* it began anew: ask anew */
	}
	return !b.bad;
}

static int frames(struct mc *m, int late, uint32_t now, uint32_t ms)    /* late: no more bytes come, an unfinished frame is none */
{
	int at = 0, ev = 0, n = m->have;
	uint8_t *b = m->buf;
	while (at < n) {
		if (b[at] != 0x94) { at++; continue; }
		if (n - at < 4 && !late) break;
		if (n - at < 4 || b[at + 1] != 0xC3) { at++; continue; }
		int l = b[at + 2] << 8 | b[at + 3];
		if (l > MC_FRAME) { at += 2; m->bad++; continue; }
		if (n - at < l + 4) { if (!late) break; at += 2; m->bad++; continue; }
		if (!from_radio(m, b + at + 4, (uint32_t)l, 0, now, ms, &ev)) { at += 2; m->bad++; continue; }
		from_radio(m, b + at + 4, (uint32_t)l, 1, now, ms, &ev);
		at += l + 4;
	}
	memmove(b, b + at, (size_t)(n - at));
	m->have = n - at;
	return ev;
}
int mc_feed(struct mc *m, const uint8_t *b, int n, uint32_t now, uint32_t ms)
{
	int ev = 0;
	if (n > 0) { m->t_in = ms; m->waits = 0; }
	while (n > 0) {
		int k = (int)sizeof m->buf - m->have;                   /* never 0: a whole frame is taken out at once */
		if (k > n) k = n;
		memcpy(m->buf + m->have, b, (size_t)k);
		m->have += k;
		b += k;
		n -= k;
		ev |= frames(m, 0, now, ms);
	}
	return ev;
}
int mc_tick(struct mc *m, uint32_t now, uint32_t ms)
{
	int ev = 0;
	if (m->have && ms - m->t_in >= PART_MS) ev = frames(m, 1, now, ms);
	if (m->restart) {
		if (ms - m->t_out >= RESTART_MS) { mc_ask(m, ms); ev |= MC_EV_LINK; }
	} else if (m->link != MC_READY) {
		uint32_t t = m->link == MC_ASKED && m->t_in - m->t_ask < 0x80000000u ? m->t_in : m->t_ask;     /* a long list comes: not disturbed */
		if (ms - t >= ASK_MS) {
			if (m->link != MC_NONE) { m->link = MC_NONE; ev |= MC_EV_LINK; }
			mc_ask(m, ms);
		}
	} else if (m->waits) {
		if (ms - m->t_out >= ANSWER_MS) { m->link = MC_NONE; ev |= MC_EV_LINK; mc_ask(m, ms); }
	} else if (ms - m->t_in >= BEAT_MS) {
		static const uint8_t beat[2] = { 0x3A, 0 };
		uint8_t f[8];
		memcpy(f + 4, beat, 2);
		frame(m, f, f + 6, ms);
		m->waits = 1;
	}
	for (int i = 0; i < m->nmsgs; i++) {
		struct mc_msg *g = mc_msg_at(m, i);
		if (g->state == MC_SENDING && now - g->time >= WAIT_S && now - g->time < 0x80000000u) {
			g->state = MC_FAILED;
			g->err = MC_E_TIMEOUT;
			ev |= MC_EV_STATE;
		}
	}
	return ev;
}
