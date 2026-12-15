/* Н3.2 Audius: the client's core, portable C (the PC's test n32audius builds it with gcc too): the tracks of an API
 * answer (fed in pieces), the requests, the hosts of covers and streams, a cache of covers in memory, numbers as the
 * window shows them. No network here: the program fetches (mv_net_fetch, in a task of its own) and feeds the bytes.
 * karabas: from karabas-audius 1863bce (MIT, the same author): src/audius.c (the fields), src/hosts.c (the hosts),
 * the requests of src/ui.c and the genres; the records are the program's (malloc), not the Z80's pages. */
#ifndef AUCORE_H
#define AUCORE_H
#include <stddef.h>
#include <stdint.h>
#include "aujson.h"

#define AU_PAGE      20                 /* tracks a request */
#define AU_PIC_HOSTS 4                  /* a picture: its own host + up to 3 of its mirrors */
#define AU_MIRRORS   3
#define AU_URL       1024               /* the longest URL (the signed one of a stream: ~520) */

/* ---------------------------------------------------------------- the hosts (scheme + host, "https://a.b")
 * A host that answered is tried first; one that failed to open twice in a row is left out; an answer without the
 * file (4xx / 5xx) says nothing of the host. */
#define AU_HOSTS     64
#define AU_HOST_LEN  64                 /* with the 0 */
#define AU_HOST_NONE 0xFF
enum { AU_HR_FAIL, AU_HR_OK, AU_HR_MISSING };
struct au_hosts {
	int n;
	char name[AU_HOSTS][AU_HOST_LEN];
	uint8_t state[AU_HOSTS];
};
void au_hosts_reset(struct au_hosts *h);
int au_host_add(struct au_hosts *h, const char *url);   /* its index; AU_HOST_NONE: full, too long, empty */
void au_host_result(struct au_hosts *h, int i, int r);
/* in[n] -> out: the hosts not bad, those that answered first, then by fewer failures, else in their order; keep_bad:
 * the bad ones last instead of left out. The count. */
int au_host_order(const struct au_hosts *h, const uint8_t *in, int n, uint8_t *out, int keep_bad);
size_t au_url_path(const char *url);   /* the offset of its path (the third '/'), 0 none */

/* ---------------------------------------------------------------- the tracks */
#define AU_TF_ART    0x01               /* art.url: the 150x150 cover (480x480: the same with "480x480") */
#define AU_TF_AVATAR 0x02               /* avatar.url: the artist's 150x150 picture */
struct au_pic {
	char url[256];
	uint8_t host[AU_PIC_HOSTS];         /* in the hosts: url's own, then its mirrors; AU_HOST_NONE */
};
struct au_track {
	char id[24];
	char title[256];
	char genre[64];
	uint32_t duration;                  /* seconds */
	uint32_t plays;
	uint32_t flags;
	struct au_pic art;
	char user_id[24];                   /* user.id: /users/{id}/tracks */
	char artist[128];                   /* user.name */
	char handle[64];                    /* user.handle */
	uint32_t followers, user_tracks;    /* user.follower_count, user.track_count */
	struct au_pic avatar;               /* user.profile_picture */
};
/* a list: the tracks of the requests so far (a track already in it is not added again) */
struct au_list {
	struct au_track *t;
	size_t n, cap;
};
void au_list_free(struct au_list *l);
int au_list_find(const struct au_list *l, const char *id);   /* its index, -1 */

/* the stream of a track (the answer of /tracks?id=, fetched right before playing: the URL is signed for a while):
 * the URL and the mirrors of stream.mirrors, each serving the same path and query */
struct au_stream {
	char url[AU_URL];
	char mirror[AU_MIRRORS][AU_HOST_LEN];
	int mirrors;
	int cut;                            /* the URL did not fit: not to be played */
};

/* the parser of an answer: every track of "data" that can be played (access.stream, is_streamable, not deleted,
 * available) added to list, its pictures' hosts to hosts; stream (or NULL) gets the stream of the last one */
struct au_parse {
	struct aj j;
	struct au_list *list;
	struct au_hosts *hosts;
	struct au_stream *stream;
	struct au_track cur;
	struct au_stream st;                /* the current track's */
	char art_m[AU_MIRRORS][AU_HOST_LEN], av_m[AU_MIRRORS][AU_HOST_LEN];   /* its pictures' mirrors */
	int art_n, av_n;
	int in_data, access, streamable, gone, data_seen;
	size_t added, seen;                 /* tracks added, tracks in "data" */
	int nomem;
};
void au_parse_begin(struct au_parse *p, struct au_list *list, struct au_hosts *hosts, struct au_stream *stream);
void au_parse_feed(struct au_parse *p, const void *b, size_t n);
/* the end: 0, -1 malformed (or no "data" array), -2 out of memory; added / seen tell the rest */
int au_parse_end(struct au_parse *p);

/* ---------------------------------------------------------------- the requests: the URL's length, -1 it does not fit
 * base: "https://api.audius.co/v1" (the program's, a test's server); app: app_name= */
enum { AU_WEEK, AU_MONTH, AU_ALLTIME };
extern const char *const au_genres[];  /* the API's names (the window shows them translated) */
extern const int au_ngenres;
int au_genre_index(const char *name);  /* -1 not one of them */
int au_urlenc(char *d, size_t n, const char *s);   /* RFC 3986: all but A-Z a-z 0-9 - _ . ~ as %XX */
int au_req_trending(char *d, size_t n, const char *base, const char *app, int period, int genre, size_t offset);
int au_req_search(char *d, size_t n, const char *base, const char *app, const char *query, size_t offset);
int au_req_user(char *d, size_t n, const char *base, const char *app, const char *user_id, size_t offset);
int au_req_track(char *d, size_t n, const char *base, const char *app, const char *id);
/* the k-th source of a stream (its URL and the mirrors, in the hosts' order, the bad ones last): its host index (for
 * au_host_result), -1 no more */
int au_stream_source(const struct au_stream *s, struct au_hosts *h, int k, char *d, size_t n);
/* the k-th source of a picture (big: 480x480), the hosts that are not bad, in their order: its host, -1 no more */
int au_pic_source(const struct au_pic *p, const struct au_hosts *h, int big, int k, char *d, size_t n);

/* ---------------------------------------------------------------- the cover cache (in memory, this run only)
 * Opaque blobs by a key, the least recently used go first over budget bytes; a blob of 0 bytes = "no picture there"
 * (asked once). */
struct au_centry;
struct au_cache {
	size_t budget, used;
	struct au_centry *head, *tail;      /* the most recent first */
	size_t n;
};
void au_cache_init(struct au_cache *c, size_t budget);
void au_cache_free(struct au_cache *c);
/* 1: there (*data, *size: 0 = none there), 0 not; it becomes the most recent */
int au_cache_get(struct au_cache *c, const char *key, const void **data, size_t *size);
/* a copy kept (one of the key before replaced); -1 bigger than the budget or no memory */
int au_cache_put(struct au_cache *c, const char *key, const void *data, size_t size);

/* ---------------------------------------------------------------- numbers as the window shows them */
void au_fmt_time(char *d, size_t n, uint32_t sec);   /* 3:56, 1:02:03 */
/* 999, 9,8 <k>, 48 <k>, 1,2 <m>, 12 <m> (k, m: "тыс.", "млн" of the program's texts; comma: its decimal sign) */
void au_fmt_count(char *d, size_t n, uint32_t v, const char *k, const char *m, char comma);
#endif
