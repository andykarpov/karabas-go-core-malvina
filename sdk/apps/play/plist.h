/* Malvina OS: the player's texts of files (Н2.3, the sketch n23-play.png): M3U / PLS lists, an MP3's ID3v2 title,
 * a tracker module's name and kind. No OS calls: built on the PC too (tests/n23play/plisttest.c). */
#ifndef PLIST_H
#define PLIST_H
#include <stdint.h>
#include <stddef.h>

struct pl_entry { char *where; char *title; };   /* where: a path (absolute) or http(s)://; title: NULL = none */

/* the list's entries (malloc'd strings; the caller frees with pl_free): data of n bytes, M3U or PLS (by "[playlist]"),
 * base: the list's folder or URL (with its last '/'), relative entries resolved against it. The count (up to max). */
int pl_parse(const char *data, size_t n, const char *base, struct pl_entry *out, int max);
void pl_free(struct pl_entry *e, int n);

/* an MP3's ID3v2 tag: "artist — title" (or one of them) as UTF-8 into b; its size in bytes (0: no tag) */
uint32_t pl_id3(const uint8_t *h, size_t n, char *b, size_t bn);

/* a tracker module's header (its first 1084 bytes or fewer): 16 XM, 18 S3M, 17 MOD, 19 IT (MV_PLAY_* and IT's own),
 * 0 none; its name (ASCII, trimmed) into b */
int pl_module(const uint8_t *h, size_t n, char *b, size_t bn);
#define PL_IT 19

/* 1: an http:// or https:// address */
int pl_is_url(const char *s);
/* Н2.4: an Ogg file's length in ms from its start (the rate of the Vorbis / Opus head) and its end (the granule of
 * the last page; Opus: less its pre-skip), 0 not known (the firmware's BITRATE of an Ogg is its nominal one) */
uint32_t pl_ogg_ms(const uint8_t *head, size_t hn, const uint8_t *tail, size_t tn);
#endif
