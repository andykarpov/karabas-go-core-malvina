/* Н3.2 Audius: the client's core (aucore.h). karabas: karabas-audius 1863bce src/audius.c, src/hosts.c, src/ui.c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aucore.h"

/* ================================================================ the hosts */
#define GOOD  0x80                      /* state: answered (a failure clears it) */
#define FAILS 0x0F                      /*   failures to open in a row */
#define BAD   2                         /*   this many: left out */

void au_hosts_reset(struct au_hosts *h) { memset(h, 0, sizeof *h); }

size_t au_url_path(const char *url)
{
	int n = 0;
	for (size_t i = 0; url[i]; i++)
		if (url[i] == '/' && ++n == 3) return i;
	return 0;
}

int au_host_add(struct au_hosts *h, const char *url)
{
	size_t len = au_url_path(url);
	if (!len) len = strlen(url);
	if (!len || len >= AU_HOST_LEN) return AU_HOST_NONE;
	for (int i = 0; i < h->n; i++)
		if (!memcmp(h->name[i], url, len) && !h->name[i][len]) return i;
	if (h->n == AU_HOSTS) return AU_HOST_NONE;
	memcpy(h->name[h->n], url, len);
	h->name[h->n][len] = 0;
	h->state[h->n] = 0;
	return h->n++;
}

void au_host_result(struct au_hosts *h, int i, int r)
{
	if (i < 0 || i >= h->n || r == AU_HR_MISSING) return;
	uint8_t s = h->state[i];
	if (r == AU_HR_OK) s = GOOD;
	else if ((s & FAILS) < FAILS) s = (uint8_t)((s & FAILS) + 1);   /* GOOD cleared */
	h->state[i] = s;
}

static int rank(const struct au_hosts *h, int i)   /* 0 answered, 1 + its failures otherwise */
{
	uint8_t s = h->state[i];
	return s & GOOD ? 0 : 1 + (s & FAILS);
}

int au_host_order(const struct au_hosts *h, const uint8_t *in, int n, uint8_t *out, int keep_bad)
{
	int m = 0, last = keep_bad ? 1 + FAILS : BAD;
	for (int r = 0; r <= last; r++)
		for (int k = 0; k < n; k++) {
			int x = in[k], dup = 0;
			if (x >= h->n || rank(h, x) != r) continue;
			for (int i = 0; i < m; i++) dup |= out[i] == x;
			if (!dup) out[m++] = (uint8_t)x;
		}
	return m;
}

/* ================================================================ the tracks */
void au_list_free(struct au_list *l)
{
	free(l->t);
	memset(l, 0, sizeof *l);
}

int au_list_find(const struct au_list *l, const char *id)
{
	for (size_t i = 0; i < l->n; i++)
		if (!strcmp(l->t[i].id, id)) return (int)i;
	return -1;
}

/* s into d of size n, cut where a character starts */
static void copy(char *d, size_t n, const char *s)
{
	size_t k = strlen(s);
	if (k > n - 1) {
		k = n - 1;
		while (k && ((uint8_t)s[k] & 0xC0) == 0x80) k--;
	}
	memcpy(d, s, k);
	d[k] = 0;
}

static uint32_t num(const char *s)
{
	uint32_t v = 0;
	while (*s >= '0' && *s <= '9') v = v * 10 + (uint32_t)(*s++ - '0');
	return v;
}

static void pic_hosts(struct au_hosts *h, struct au_pic *p, char m[][AU_HOST_LEN], int nm)
{
	int k = 0;
	memset(p->host, AU_HOST_NONE, sizeof p->host);
	if (!p->url[0] || !au_url_path(p->url)) return;
	p->host[k++] = (uint8_t)au_host_add(h, p->url);
	for (int i = 0; i < nm && k < AU_PIC_HOSTS; i++) p->host[k++] = (uint8_t)au_host_add(h, m[i]);
}

static void track_end(struct au_parse *p)
{
	struct au_track *t = &p->cur;
	p->seen++;
	if (!p->access || !p->streamable || p->gone || !t->id[0]) return;
	if (p->stream) *p->stream = p->st;
	if (au_list_find(p->list, t->id) >= 0) return;
	struct au_list *l = p->list;
	if (l->n == l->cap) {
		size_t c = l->cap ? l->cap * 2 : 32;
		struct au_track *nt = realloc(l->t, c * sizeof *nt);
		if (!nt) { p->nomem = 1; return; }
		l->t = nt;
		l->cap = c;
	}
	pic_hosts(p->hosts, &t->art, p->art_m, p->art_n);
	pic_hosts(p->hosts, &t->avatar, p->av_m, p->av_n);
	if (t->art.url[0]) t->flags |= AU_TF_ART;
	if (t->avatar.url[0]) t->flags |= AU_TF_AVATAR;
	l->t[l->n++] = *t;
	p->added++;
}

#define IS(k, lit) (!strcmp((k), (lit)))

static void on_event(struct aj *j, int ev)
{
	struct au_parse *p = j->user;
	struct au_track *t = &p->cur;
	int d = j->depth;
	if (d == 2) {
		if (j->arr[2] && IS(j->key[2], "data")) {
			if (ev == AJ_ARR_START) p->in_data = p->data_seen = 1;
			else if (ev == AJ_ARR_END) p->in_data = 0;
		}
		return;
	}
	if (!p->in_data || d < 3) return;
	if (ev < AJ_STRING) {                 /* containers: only a track starts or ends */
		if (d != 3 || j->arr[3]) return;
		if (ev == AJ_OBJ_START) {
			memset(t, 0, sizeof *t);
			p->access = p->streamable = p->gone = 0;
			p->art_n = p->av_n = 0;
			p->st.url[0] = 0; p->st.mirrors = 0; p->st.cut = 0;
		} else if (ev == AJ_OBJ_END) track_end(p);
		return;
	}
	const char *k;
	if (d == 3) {                         /* a field of the track */
		k = j->key[4];
		if (IS(k, "id")) { if (ev == AJ_STRING) copy(t->id, sizeof t->id, j->val); }
		else if (IS(k, "title")) { if (ev == AJ_STRING) copy(t->title, sizeof t->title, j->val); }
		else if (IS(k, "genre")) { if (ev == AJ_STRING) copy(t->genre, sizeof t->genre, j->val); }
		else if (IS(k, "duration")) { if (ev == AJ_NUMBER) t->duration = num(j->val); }
		else if (IS(k, "play_count")) { if (ev == AJ_NUMBER) t->plays = num(j->val); }
		else if (IS(k, "is_streamable")) p->streamable = ev == AJ_TRUE;
		else if (IS(k, "is_delete")) p->gone |= ev == AJ_TRUE;
		else if (IS(k, "is_available")) p->gone |= ev == AJ_FALSE;
		return;
	}
	const char *o = j->key[4];
	int mirror = ev == AJ_STRING && !j->cut && j->vlen < AU_HOST_LEN;
	if (d == 4) {                         /* user / artwork / access / stream */
		k = j->key[5];
		if (IS(o, "user")) {
			if (ev == AJ_STRING) {
				if (IS(k, "name")) copy(t->artist, sizeof t->artist, j->val);
				else if (IS(k, "handle")) copy(t->handle, sizeof t->handle, j->val);
				else if (IS(k, "id")) copy(t->user_id, sizeof t->user_id, j->val);
			} else if (ev == AJ_NUMBER) {
				if (IS(k, "follower_count")) t->followers = num(j->val);
				else if (IS(k, "track_count")) t->user_tracks = num(j->val);
			}
		} else if (IS(o, "artwork")) {
			if (IS(k, "150x150") && ev == AJ_STRING && !j->cut && j->vlen < sizeof t->art.url) copy(t->art.url, sizeof t->art.url, j->val);
		} else if (IS(o, "access")) {
			if (IS(k, "stream")) p->access = ev == AJ_TRUE;
		} else if (IS(o, "stream")) {
			if (IS(k, "url") && ev == AJ_LONG) p->st.cut = j->lcut;
		}
		return;
	}
	if (d == 5 && IS(j->key[5], "mirrors") && mirror) {   /* artwork.mirrors, stream.mirrors */
		if (IS(o, "artwork") && p->art_n < AU_MIRRORS) copy(p->art_m[p->art_n++], AU_HOST_LEN, j->val);
		else if (IS(o, "stream") && p->st.mirrors < AU_MIRRORS) copy(p->st.mirror[p->st.mirrors++], AU_HOST_LEN, j->val);
		return;
	}
	if (IS(o, "user") && IS(j->key[5], "profile_picture")) {   /* user.profile_picture */
		if (d == 5 && IS(j->key[6], "150x150") && ev == AJ_STRING && !j->cut && j->vlen < sizeof t->avatar.url)
			copy(t->avatar.url, sizeof t->avatar.url, j->val);
		else if (d == 6 && IS(j->key[6], "mirrors") && mirror && p->av_n < AU_MIRRORS) copy(p->av_m[p->av_n++], AU_HOST_LEN, j->val);
	}
}

/* the keys whose values are wanted; the rest is skipped whole (a track has ~90 keys, its user alone ~2.8 KB) */
static int want(struct aj *j)
{
	struct au_parse *p = j->user;
	int d = j->depth;
	const char *k = j->key[d + 1];
	if (d == 1) return IS(k, "data");
	if (!p->in_data || d < 3) return 0;
	if (d == 3)
		return IS(k, "id") || IS(k, "title") || IS(k, "genre") || IS(k, "duration") || IS(k, "play_count")
		    || IS(k, "is_streamable") || IS(k, "is_delete") || IS(k, "is_available") || IS(k, "user")
		    || IS(k, "artwork") || IS(k, "access") || (p->stream && IS(k, "stream"));
	const char *o = j->key[4];
	if (d == 4) {
		if (IS(o, "user"))
			return IS(k, "name") || IS(k, "handle") || IS(k, "id") || IS(k, "follower_count") || IS(k, "track_count")
			    || IS(k, "profile_picture");
		if (IS(o, "artwork")) return IS(k, "150x150") || IS(k, "mirrors");
		if (IS(o, "access")) return IS(k, "stream");
		if (IS(o, "stream")) return IS(k, "url") ? 2 : IS(k, "mirrors");
		return 0;
	}
	if (d == 5 && IS(o, "user") && IS(j->key[5], "profile_picture")) return IS(k, "150x150") || IS(k, "mirrors");
	return 0;
}

void au_parse_begin(struct au_parse *p, struct au_list *list, struct au_hosts *hosts, struct au_stream *stream)
{
	memset(p, 0, sizeof *p);
	p->list = list;
	p->hosts = hosts;
	p->stream = stream;
	if (stream) { stream->url[0] = 0; stream->mirrors = 0; stream->cut = 0; }
	aj_init(&p->j, on_event, want, p);
	aj_long(&p->j, p->st.url, sizeof p->st.url - 1);
}

void au_parse_feed(struct au_parse *p, const void *b, size_t n) { aj_feed(&p->j, b, n); }

int au_parse_end(struct au_parse *p)
{
	aj_end(&p->j);
	if (p->nomem) return -2;
	return p->j.err || !p->data_seen ? -1 : 0;
}

/* ================================================================ the requests */
const char *const au_genres[] = {
	"Electronic", "House", "Techno", "Tech House", "Deep House", "Trance", "Drum & Bass", "Dubstep",
	"Trap", "Hip-Hop/Rap", "Pop", "Rock", "Alternative", "Metal", "Punk", "Experimental", "Ambient",
	"Downtempo", "Lo-Fi", "Jazz", "Funk", "R&B/Soul", "Disco", "Electro", "Future Bass",
	"Future House", "Progressive House", "Tropical House", "Hardstyle", "Glitch Hop", "Jungle",
	"Moombahton", "Dancehall", "Reggae", "Latin", "World", "Folk", "Acoustic", "Country", "Blues",
	"Classical", "Soundtrack", "Vaporwave", "Hyperpop", "Jersey Club", "Devotional", "Kids",
	"Comedy", "Spoken Word", "Podcasts", "Audiobooks",
};
const int au_ngenres = (int)(sizeof au_genres / sizeof au_genres[0]);
static const char *const periods[3] = { "week", "month", "allTime" };

int au_genre_index(const char *name)
{
	for (int i = 0; i < au_ngenres; i++)
		if (!strcmp(au_genres[i], name)) return i;
	return -1;
}

/* a URL put together: d, its size, the length so far (-1: over) */
struct out { char *d; size_t n, len; int over; };

static void put(struct out *o, const char *s, size_t k)
{
	if (o->over || k >= o->n - o->len) { o->over = 1; return; }
	memcpy(o->d + o->len, s, k);
	o->len += k;
	o->d[o->len] = 0;
}
static void puts_(struct out *o, const char *s) { put(o, s, strlen(s)); }
static void putenc(struct out *o, const char *s)
{
	static const char hex[] = "0123456789ABCDEF";
	for (; *s; s++) {
		uint8_t c = (uint8_t)*s;
		if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~')
			put(o, (const char *)&c, 1);
		else {
			char e[3] = { '%', hex[c >> 4], hex[c & 15] };
			put(o, e, 3);
		}
	}
}
static void putnum(struct out *o, size_t v) { char b[24]; snprintf(b, sizeof b, "%lu", (unsigned long)v); puts_(o, b); }
static int done(struct out *o, const char *app)
{
	puts_(o, "app_name=");
	putenc(o, app);
	if (o->over) { if (o->n) o->d[0] = 0; return -1; }
	return (int)o->len;
}
static struct out start(char *d, size_t n, const char *base)
{
	struct out o = { d, n, 0, n == 0 };
	if (n) d[0] = 0;
	puts_(&o, base);
	return o;
}

int au_urlenc(char *d, size_t n, const char *s)
{
	struct out o = { d, n, 0, n == 0 };
	if (n) d[0] = 0;
	putenc(&o, s);
	if (o.over) { if (n) d[0] = 0; return -1; }
	return (int)o.len;
}

static void page(struct out *o, size_t offset)
{
	puts_(o, "limit=");
	putnum(o, AU_PAGE);
	puts_(o, "&offset=");
	putnum(o, offset);
	puts_(o, "&");
}

int au_req_trending(char *d, size_t n, const char *base, const char *app, int period, int genre, size_t offset)
{
	if (period < 0 || period > 2 || genre < -1 || genre >= au_ngenres) { if (n) d[0] = 0; return -1; }
	struct out o = start(d, n, base);
	puts_(&o, "/tracks/trending?time=");
	puts_(&o, periods[period]);
	if (genre >= 0) { puts_(&o, "&genre="); putenc(&o, au_genres[genre]); }
	puts_(&o, "&");
	page(&o, offset);
	return done(&o, app);
}

int au_req_search(char *d, size_t n, const char *base, const char *app, const char *query, size_t offset)
{
	struct out o = start(d, n, base);
	puts_(&o, "/tracks/search?query=");
	putenc(&o, query);
	puts_(&o, "&");
	page(&o, offset);
	return done(&o, app);
}

int au_req_user(char *d, size_t n, const char *base, const char *app, const char *user_id, size_t offset)
{
	struct out o = start(d, n, base);
	puts_(&o, "/users/");
	putenc(&o, user_id);
	puts_(&o, "/tracks?sort=date&");
	page(&o, offset);
	return done(&o, app);
}

int au_req_track(char *d, size_t n, const char *base, const char *app, const char *id)
{
	struct out o = start(d, n, base);
	puts_(&o, "/tracks?id=");
	putenc(&o, id);
	puts_(&o, "&");
	return done(&o, app);
}

static int source(char *d, size_t n, const char *host, const char *path)
{
	struct out o = { d, n, 0, n == 0 };
	if (n) d[0] = 0;
	puts_(&o, host);
	puts_(&o, path);
	if (o.over) { if (n) d[0] = 0; return -1; }
	return 0;
}

int au_stream_source(const struct au_stream *s, struct au_hosts *h, int k, char *d, size_t n)
{
	uint8_t in[1 + AU_MIRRORS], out[1 + AU_MIRRORS];
	int m = 0;
	size_t path = au_url_path(s->url);
	if (n) d[0] = 0;
	if (s->cut || !s->url[0] || !path) return -1;
	int own = au_host_add(h, s->url);
	if (own != AU_HOST_NONE) in[m++] = (uint8_t)own;
	for (int i = 0; i < s->mirrors; i++) {
		int x = au_host_add(h, s->mirror[i]);
		if (x != AU_HOST_NONE) in[m++] = (uint8_t)x;
	}
	m = au_host_order(h, in, m, out, 1);  /* a stream: every source tried, the bad ones last */
	if (k < 0 || k >= m) return -1;
	if (out[k] == own) { if (strlen(s->url) >= n) return -1; strcpy(d, s->url); return own; }
	return source(d, n, h->name[out[k]], s->url + path) ? -1 : out[k];
}

int au_pic_source(const struct au_pic *p, const struct au_hosts *h, int big, int k, char *d, size_t n)
{
	uint8_t in[AU_PIC_HOSTS], out[AU_PIC_HOSTS];
	int m = 0;
	size_t path = au_url_path(p->url);
	if (n) d[0] = 0;
	if (!p->url[0] || !path) return -1;
	for (int i = 0; i < AU_PIC_HOSTS; i++)
		if (p->host[i] != AU_HOST_NONE) in[m++] = p->host[i];
	m = au_host_order(h, in, m, out, 0);
	if (k < 0 || k >= m) return -1;
	if (source(d, n, h->name[out[k]], p->url + path)) return -1;
	char *q = big ? strstr(d + strlen(h->name[out[k]]), "150x150") : 0;
	if (q) memcpy(q, "480x480", 7);
	return out[k];
}

/* ================================================================ the cover cache */
struct au_centry {
	struct au_centry *prev, *next;
	size_t size;
	void *data;
	char key[];
};
#define COST(e) ((e)->size + sizeof *(e) + strlen((e)->key) + 1)

void au_cache_init(struct au_cache *c, size_t budget)
{
	memset(c, 0, sizeof *c);
	c->budget = budget;
}

static void unlink_(struct au_cache *c, struct au_centry *e)
{
	if (e->prev) e->prev->next = e->next; else c->head = e->next;
	if (e->next) e->next->prev = e->prev; else c->tail = e->prev;
	e->prev = e->next = 0;
}

static void push_front(struct au_cache *c, struct au_centry *e)
{
	e->prev = 0;
	e->next = c->head;
	if (c->head) c->head->prev = e; else c->tail = e;
	c->head = e;
}

static void drop(struct au_cache *c, struct au_centry *e)
{
	unlink_(c, e);
	c->used -= COST(e);
	c->n--;
	free(e->data);
	free(e);
}

void au_cache_free(struct au_cache *c)
{
	while (c->head) drop(c, c->head);
}

static struct au_centry *find(struct au_cache *c, const char *key)
{
	for (struct au_centry *e = c->head; e; e = e->next)
		if (!strcmp(e->key, key)) return e;
	return 0;
}

int au_cache_get(struct au_cache *c, const char *key, const void **data, size_t *size)
{
	struct au_centry *e = find(c, key);
	if (!e) return 0;
	unlink_(c, e);
	push_front(c, e);
	*data = e->data;
	*size = e->size;
	return 1;
}

int au_cache_put(struct au_cache *c, const char *key, const void *data, size_t size)
{
	size_t kl = strlen(key);
	struct au_centry *old = find(c, key);
	if (old) drop(c, old);
	if (size + sizeof(struct au_centry) + kl + 1 > c->budget) return -1;
	struct au_centry *e = malloc(sizeof *e + kl + 1);
	void *b = size ? malloc(size) : 0;
	if (!e || (size && !b)) { free(e); free(b); return -1; }
	memcpy(e->key, key, kl + 1);
	e->size = size;
	e->data = b;
	if (size) memcpy(b, data, size);
	while (c->tail && c->used + COST(e) > c->budget) drop(c, c->tail);
	push_front(c, e);
	c->used += COST(e);
	c->n++;
	return 0;
}

/* ================================================================ numbers */
void au_fmt_time(char *d, size_t n, uint32_t sec)
{
	uint32_t h = sec / 3600, m = sec / 60 % 60, s = sec % 60;
	if (h) snprintf(d, n, "%lu:%02lu:%02lu", (unsigned long)h, (unsigned long)m, (unsigned long)s);
	else snprintf(d, n, "%lu:%02lu", (unsigned long)(sec / 60), (unsigned long)s);
}

void au_fmt_count(char *d, size_t n, uint32_t v, const char *k, const char *m, char comma)
{
	if (v < 1000) { snprintf(d, n, "%lu", (unsigned long)v); return; }
	uint32_t t10 = (uint32_t)(((uint64_t)v + 50) / 100);   /* tenths of a thousand */
	if (t10 < 100) { snprintf(d, n, "%lu%c%lu %s", (unsigned long)(t10 / 10), comma, (unsigned long)(t10 % 10), k); return; }
	uint32_t t = (uint32_t)(((uint64_t)v + 500) / 1000);
	if (t < 1000) { snprintf(d, n, "%lu %s", (unsigned long)t, k); return; }
	uint32_t m10 = (uint32_t)(((uint64_t)v + 50000) / 100000);
	if (m10 < 100) { snprintf(d, n, "%lu%c%lu %s", (unsigned long)(m10 / 10), comma, (unsigned long)(m10 % 10), m); return; }
	snprintf(d, n, "%lu %s", (unsigned long)(((uint64_t)v + 500000) / 1000000), m);
}
