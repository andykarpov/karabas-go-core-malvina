/* Н2.3: apps/play/plist.c on the PC: M3U / PLS, ID3v2 (v2.2 / 2.3 / 2.4, UTF-16 / UTF-8 / Windows-1251), modules.
 * "PLIST <n> WRONG" at the end. */
#include <stdio.h>
#include <string.h>
#include "plist.h"

static int wrong;
static void eq(const char *what, const char *got, const char *want)
{
	int ok = (!got && !want) || (got && want && !strcmp(got, want));
	if (!ok) wrong++;
	printf("%-44s %s%s\n", what, ok ? "ok" : "WRONG: ", ok ? "" : got ? got : "(null)");
	if (!ok) printf("    want %s\n", want ? want : "(null)");
}
static void num(const char *what, long got, long want)
{
	if (got != want) wrong++;
	printf("%-44s %s", what, got == want ? "ok\n" : "WRONG: ");
	if (got != want) printf("%ld, want %ld\n", got, want);
}

static uint8_t tag[512];
static size_t frame(size_t at, int v, const char *id, const uint8_t *val, size_t n)
{
	size_t hl = v == 2 ? 6 : 10;
	memcpy(tag + at, id, v == 2 ? 3 : 4);
	if (v == 2) { tag[at + 3] = 0; tag[at + 4] = (uint8_t)(n >> 8); tag[at + 5] = (uint8_t)n; }
	else if (v == 4) { tag[at + 4] = 0; tag[at + 5] = 0; tag[at + 6] = (uint8_t)(n >> 7); tag[at + 7] = (uint8_t)(n & 127); tag[at + 8] = tag[at + 9] = 0; }
	else { tag[at + 4] = tag[at + 5] = 0; tag[at + 6] = (uint8_t)(n >> 8); tag[at + 7] = (uint8_t)n; tag[at + 8] = tag[at + 9] = 0; }
	memcpy(tag + at + hl, val, n);
	return at + hl + n;
}
static size_t head(int v, size_t body, uint8_t flags)
{
	memcpy(tag, "ID3", 3);
	tag[3] = (uint8_t)v; tag[4] = 0; tag[5] = flags;
	tag[6] = 0; tag[7] = 0; tag[8] = (uint8_t)(body >> 7); tag[9] = (uint8_t)(body & 127);
	return 10;
}

int main(void)
{
	struct pl_entry e[8];
	const char *m3u = "\xEF\xBB\xBF#EXTM3U\r\n#EXTINF:-1,Радио Мальвина\r\nhttp://radio.example.net/malvina\r\n"
	                  "\r\n# a comment\r\nМузыка\\вечер.mp3\r\n#EXTINF:120,  Space Debris \r\n/disk/m/space_debris.xm\r\n";
	int n = pl_parse(m3u, strlen(m3u), "/disk/Списки/", e, 8);
	num("M3U: entries", n, 3);
	eq("M3U 1: a URL", e[0].where, "http://radio.example.net/malvina");
	eq("M3U 1: its #EXTINF title", e[0].title, "Радио Мальвина");
	eq("M3U 2: relative, backslash", e[1].where, "/disk/Списки/Музыка/вечер.mp3");
	eq("M3U 2: no title", e[1].title, 0);
	eq("M3U 3: absolute", e[2].where, "/disk/m/space_debris.xm");
	eq("M3U 3: title trimmed", e[2].title, "Space Debris");
	pl_free(e, n);
	n = pl_parse(m3u, strlen(m3u), "/disk/", e, 2);
	num("M3U: up to max", n, 2);
	pl_free(e, n);

	const char *pls = "\n[playlist]\nNumberOfEntries=3\nFile2=jazz.mp3\nTitle1=Классика 24\nFile1=https://c.example.org/classic\n"
	                  "Title3=no file\nFile4=file:///disk/a.wav\nLength1=-1\nVersion=2\n";
	n = pl_parse(pls, strlen(pls), "http://example.com/lists/", e, 8);
	num("PLS: entries (3 without a file dropped)", n, 3);
	eq("PLS 1", e[0].where, "https://c.example.org/classic");
	eq("PLS 1 title", e[0].title, "Классика 24");
	eq("PLS 2: relative to a URL", e[1].where, "http://example.com/lists/jazz.mp3");
	eq("PLS 2 no title", e[1].title, 0);
	eq("PLS 4 -> 3: file://", e[2].where, "/disk/a.wav");
	pl_free(e, n);
	num("empty", pl_parse("", 0, "/", e, 8), 0);
	num("PLS past max", pl_parse("[playlist]\nFile9=x\n", 19, "/", e, 8), 0);

	char b[96];
	size_t at = head(3, 0, 0);
	at = frame(at, 3, "TIT2", (const uint8_t *)"\x03Огни", 9);
	at = frame(at, 3, "TPE1", (const uint8_t *)"\x00\xCD\xEE\xF7\xED\xEE\xE9 \xFD\xEA\xF1\xEF\xF0\xE5\xF1\xF1", 17);
	head(3, at - 10 + 20, 0);
	memset(tag + at, 0, 20);                         /* padding */
	num("v2.3: the tag's size", pl_id3(tag, sizeof tag, b, sizeof b), (long)at + 20);
	eq("v2.3: artist (1251) — title (UTF-8)", b, "Ночной экспресс — Огни");
	at = head(4, 0, 0);
	at = frame(at, 4, "TIT2", (const uint8_t *)"\x01\xFF\xFE\x12\x04\x35\x04\x47\x04\x35\x04\x40\x04", 13);
	head(4, at - 10, 0x10);
	num("v2.4 with a footer: size", pl_id3(tag, at, b, sizeof b), (long)at + 10);
	eq("v2.4: UTF-16 LE, title alone", b, "Вечер");
	at = head(2, 0, 0);
	at = frame(at, 2, "TP1", (const uint8_t *)"\x02\x00K\x00v", 5);
	head(2, at - 10, 0);
	pl_id3(tag, at, b, sizeof b);
	eq("v2.2: UTF-16 BE artist alone", b, "Kv");
	at = head(3, 0, 0);
	at = frame(at, 3, "TIT2", (const uint8_t *)"\x00" "caf\xE9", 5);
	head(3, at - 10, 0);
	pl_id3(tag, at, b, sizeof b);
	eq("Latin-1 (not Russian)", b, "café");
	at = head(3, 0, 0);
	at = frame(at, 3, "TIT2", (const uint8_t *)"\x03Очень длинное название", 44);
	head(3, at - 10, 0);
	pl_id3(tag, at, b, 12);
	eq("cut, not in a character", b, "Очень ");
	num("no tag", pl_id3((const uint8_t *)"\xFF\xFB\x90\x00xxxxxxxx", 12, b, sizeof b), 0);
	eq("no tag: empty", b, "");

	uint8_t m[1084] = { 0 };
	memcpy(m, "Extended Module: Space Debris        ", 37);
	num("XM", pl_module(m, 60, b, sizeof b), 16);
	eq("XM name", b, "Space Debris");
	memset(m, 0, sizeof m);
	memcpy(m, " Second Reality", 15); memcpy(m + 44, "SCRM", 4);
	num("S3M", pl_module(m, 96, b, sizeof b), 18);
	eq("S3M name", b, "Second Reality");
	memset(m, 0, sizeof m);
	memcpy(m, "IMPMbeyond", 10);
	num("IT", pl_module(m, 64, b, sizeof b), PL_IT);
	memset(m, 0, sizeof m);
	memcpy(m, "space_debris\x01", 13); memcpy(m + 1080, "M.K.", 4);
	num("MOD", pl_module(m, sizeof m, b, sizeof b), 17);
	eq("MOD name (not printable: a space, trimmed)", b, "space_debris");
	memcpy(m + 1080, "8CHN", 4);
	num("MOD 8CHN", pl_module(m, sizeof m, b, sizeof b), 17);
	memcpy(m + 1080, "abcd", 4);
	num("not a module", pl_module(m, sizeof m, b, sizeof b), 0);
	num("URL http", pl_is_url("HTTP://x"), 1);
	num("URL ftp", pl_is_url("ftp://x"), 0);
	{                                   /* Н2.4: an Ogg's length: Vorbis 44.1 kHz, Opus (48 kHz less the pre-skip) */
		static uint8_t hd[64], tl[64];
		memcpy(hd, "OggS", 4); memcpy(hd + 28, "\x01vorbis", 7);
		hd[28 + 12] = 0x44; hd[28 + 13] = 0xAC;           /* 44100 */
		memcpy(tl + 2, "OggS", 4); tl[2 + 6] = 0x10; tl[2 + 7] = 0x27;   /* 10000 */
		memcpy(tl + 30, "OggS", 4); tl[30 + 6] = 0x40; tl[30 + 7] = 0x6A; tl[30 + 8] = 0x0D;   /* 879168: 19.9 s */
		num("Ogg Vorbis: the last page's granule", (long)pl_ogg_ms(hd, sizeof hd, tl, sizeof tl), 19935);
		memset(tl + 30 + 6, 0xFF, 8);
		num("  a last granule of -1: the page before", (long)pl_ogg_ms(hd, sizeof hd, tl, sizeof tl), 226);
		memset(hd, 0, sizeof hd); memcpy(hd, "OggS", 4); memcpy(hd + 28, "OpusHead", 8); hd[28 + 10] = 0x38; hd[28 + 11] = 0x01;   /* 312 */
		memset(tl, 0, sizeof tl); memcpy(tl + 10, "OggS", 4); tl[10 + 6] = 0x38; tl[10 + 7] = 0x01; tl[10 + 8] = 0x0F;   /* 983352 */
		num("Ogg Opus: less the pre-skip", (long)pl_ogg_ms(hd, sizeof hd, tl, sizeof tl), 20480);
		num("not an Ogg", (long)pl_ogg_ms(tl, sizeof tl, tl, sizeof tl), 0);
	}
	printf("PLIST %d WRONG\n", wrong);
	return wrong != 0;
}
