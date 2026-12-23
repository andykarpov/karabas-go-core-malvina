/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О53: RIPscrip's files, no calls of the OS (tests/o53rip/riphost.c): icons (|1I |1W, the buttons'), pictures played (|1R $>FILE$),
 * the question whether there is one (|1F). A BBS sees one folder, its own; how much it may keep there is counted here. */
#ifndef RIPFILE_H
#define RIPFILE_H
#include "rip.h"

#define RIPF_NAME 32                    /* a name with its 0 */
#define RIPF_FILES 500                  /* a BBS's folder: files, bytes */
#define RIPF_BYTES (4u << 20)
#define RIPF_DEEP 4                     /* pictures played by pictures */
#define RIPF_WORK (512u << 10)          /* bytes played between two ripf_tick() */
#define RIPF_OPEN 4096u                 /* a file opened: as so many bytes */

struct ripf_stat { uint32_t size; int year, mon, day, h, m, s; };
struct ripf {
	struct rip *r;
	/* the caller's; the names: of ripf_name(), nothing else */
	int (*open)(void *ctx, const char *name, int write);    /* a number >= 0, -1; write: a new one or over the old one */
	int32_t (*read)(void *ctx, int h, uint8_t *b, uint32_t n);
	int (*write)(void *ctx, int h, const uint8_t *b, uint32_t n);   /* 0, -1 */
	int (*close)(void *ctx, int h, int whole);              /* whole 0: what was written goes away */
	int (*stat)(void *ctx, const char *name, struct ripf_stat *s);  /* 0, -1: none */
	void (*scan)(void *ctx, uint32_t *files, uint32_t *bytes);      /* what the folder has */
	void *ctx;
	/* inside */
	int known, deep;
	uint32_t files, bytes, work;
	int h;
	uint32_t at, have;
	uint8_t b[1024];
	struct rip_aside a[RIPF_DEEP];
};

int ripf_name(char out[RIPF_NAME], const char *s, int n, const char *ext);      /* a name a BBS sent -> one of ours, capitals, no folder in it; ext: when it has none; 0: not a name */
void ripf_init(struct ripf *f, struct rip *r);  /* the callbacks, ctx: set after it; rip.c's icon: ripf_icon */
void ripf_tick(struct ripf *f);                 /* the program's loop */
int ripf_room(struct ripf *f, const char *name, uint32_t size);  /* 1: a file of this size may be kept */
void ripf_kept(struct ripf *f, const char *name, uint32_t was, int old); /* it is there now; old: there was one, was: its size */
int ripf_icon(struct ripf *f, const char *s, int n, int x, int y, int hot, int *x1, int *y1);  /* a button's (rip.c: icon) */
int ripf_play(struct ripf *f, const char *s, int n);    /* 1: it was there */
int ripf_command(struct ripf *f, const char *s, int n); /* |1I |1W |1R: 1, it is done */
int ripf_query(struct ripf *f, const char *s, int n, char *b, int size);        /* |1F from its mode on: the answer's length */
#endif
