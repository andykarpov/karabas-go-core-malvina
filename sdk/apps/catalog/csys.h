/* Malvina OS (О31): the system fetched to the SD2 card (os/sysslot.h): the files of a new version into the place that does
 * not run, the image made one with the starter, then the word to the starter. No network here: the files come by sys_io
 * (cstore.c), so all of it runs on the PC too, cut at each write (tests/o31inst). */
#ifndef CSYS_H
#define CSYS_H
#include "ccore.h"
#include "../../os/dos/sysup.h"

struct sys_io {
	int (*have)(const char *p, const struct cat_file *f);                   /* 1: that file is there, whole */
	int (*copy)(const char *from, const char *to, const struct cat_file *f);        /* 1: done, the same file */
	int (*fetch)(const char *to, const struct cat_file *f);                 /* 0, CSE_*: nothing under that name then */
	int (*room)(uint32_t need);                                             /* 0, CSE_* */
	int (*halt)(void);                                                      /* 1: not wanted any more */
	void (*done)(const struct cat_file *f);                                 /* counted: it was there */
};
struct sys_now {                        /* what is here */
	int run;                        /* the system that runs: SYS_IMAGE, SYS_A.. */
	int next;                       /* what the next start takes, as the starter does */
	struct sys_ver img, card;       /* the image's; the card's that "next" is, or the one of a state not started yet */
	struct sys_ver back;            /* what works when the card's is taken away */
	char fell_show[12];
	uint32_t fell;                  /* the version that did not come up, 0 none */
};
void csys_now(struct sys_now *n);
int csys_install(const struct sysd *d, const struct sys_now *n, const struct sys_io *io);      /* 0, CSE_*; on the card, to be tried at the next start */
void csys_drop(const struct sys_now *n);        /* a fetch not wanted: what came of it goes */
#endif
