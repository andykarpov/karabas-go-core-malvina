/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О67: the client of TNFS (UDP, port 16384), reading only. Without the system: built on the PC too (tests/o67tnfs).
 * A request is repeated with the same number until its answer comes: the server then answers again and does nothing twice. */
#ifndef TNFSCORE_H
#define TNFSCORE_H
#include <stdint.h>

#define TN_PORT 16384
#define TN_PATH 256                     /* a path on the server with its end */
enum { TN_ENOENT = 0x02, TN_EAGAIN = 0x07, TN_EACCES = 0x09, TN_ENOSYS = 0x16, TN_EOF = 0x21, TN_ESESSION = 0xFF };    /* the server's */
enum { TN_ESILENT = -1, TN_ESTOP = -2, TN_ENET = -3, TN_EBAD = -4, TN_ESHORT = -5, TN_ELONG = -6 };        /* ours */

struct tn_io {
	void *ctx;
	int (*send)(void *ctx, const uint8_t *b, int n);        /* a datagram: 0 or an error (< 0) */
	int (*recv)(void *ctx, uint8_t *b, int max, uint32_t ms);       /* a datagram: its bytes, 0: none in ms, < 0: TN_ESTOP, TN_ENET */
	uint32_t (*ms)(void *ctx);
};
struct tnfs {
	struct tn_io io;
	uint16_t sid;
	uint8_t seq, plain;             /* plain: a server without OPENDIRX */
	uint8_t resent;                 /* the last request went more than once */
	uint32_t retry;                 /* ms to the first repeat: what the server asks, more on a slow line */
	int len;                        /* the last answer after its status */
	uint8_t b[600];
};
struct tn_entry { const char *name; uint32_t size, time; uint8_t dir, known; };         /* known: size and time are */

int tn_mount(struct tnfs *t);           /* all: 0, a status of the server (> 0) or TN_E… (< 0) */
void tn_umount(struct tnfs *t);
int tn_list(struct tnfs *t, const char *path, const char *pattern, int (*put)(void *ctx, const struct tn_entry *e), void *ctx);
	/* pattern 0: all. put(ctx, 0): anew, what came is void; not 0 from put: an error, the list ends with it */
int tn_get(struct tnfs *t, const char *path, uint32_t size, int (*put)(void *ctx, const uint8_t *b, int n), void *ctx);
	/* size: what the list said, 0xFFFFFFFF: unknown */
int tn_join(char *out, int size, const char *dir, const char *name);    /* dir/name: 0, TN_ELONG */
void tn_up(char *path);
void tn_shown(char *out, int size, const char *name);   /* a name as it can be drawn: not UTF-8 and controls are _ */
void tn_local(char *out, int size, const char *name);   /* a name (no '/') a FAT card takes */
int tn_match(const char *name, const char *what);       /* what: a part of the name, or a pattern with * and ?; the case of ASCII does not matter */
#endif
