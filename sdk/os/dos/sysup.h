/* Malvina OS (О31): the system on the SD2 card, the OS's side of os/sysslot.h: the mark of a system that came up, the one
 * that did not, taking a system away. One code for the kernel (os/dos/dos.c), Power.mvx and Catalog.mvx, as pkg.h. */
#ifndef OS_DOS_SYSUP_H
#define OS_DOS_SYSUP_H
#include <stdint.h>
#include "os/sysslot.h"

#define SYS_CARD "/sd2" SYS_DIR
struct sys_ver { uint32_t ver, base; char show[12]; };

int32_t sys_state(struct sysstate *s);                  /* 0, MV_E*: no card, no state; MV_EINVAL: a broken one */
int32_t sys_state_put(struct sysstate *s);              /* its sum made; over the old one in its place, a first one renamed there */
int32_t sys_version(int k, struct sys_ver *v);          /* of the system k (SYS_IMAGE..), all 0 with the error */
int32_t sys_drop(int k);                                /* the files of the card's system k */
int32_t sys_take(int now);                              /* the card's chosen system taken away: the one before is chosen, or the image's; now: the system that runs: its files stay till sys_clean */
int32_t sys_clean(int now);                             /* the files of systems that nothing starts, but the running one's */
int32_t sys_up(int now);                                /* the system "now" is at its desktop: SYS_GOOD, if it was being tried */
int32_t sys_fell(void);                                 /* the card's system that did not come up, not told about yet; 0 none */
#endif
