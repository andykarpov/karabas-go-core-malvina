/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS (О31): a system on the SD2 card, over the one of the image. The image's /AUTORUN.MVX is the starter
 * (os/start/start.c), which starts one of:
 *   /Malvina.mvx of the image, whose version is /System/version.txt;
 *   /sd2/malvina/System/A/kernel.mvx or .../B/kernel.mvx, the version in version.txt beside it.
 * version.txt: lines "ver <release build, YYMMDDNN>", "show <0.11>" and, on the card, "base <ver>": the image it was
 * fetched over (the card has only the files that differ from that image's); another image: not started.
 * /sd2/malvina/System/state.bin says which: one sector, written in its place, so a power cut leaves the old or the new.
 * The starter looks at the FAT only to read; its one write is this sector. */
#ifndef OS_SYSSLOT_H
#define OS_SYSSLOT_H
#include <stdint.h>

#define SYS_DIR     "/malvina/System"           /* on the card */
#define SYS_STATE   SYS_DIR "/state.bin"
#define SYS_MAGIC   0x4D565359u                 /* 'MVSY' */

enum { SYS_IMAGE = 0, SYS_A = 1, SYS_B = 2 };   /* a system: the image's, the card's */
enum {                                          /* of the system "slot": */
	SYS_GOOD = 0,                           /* it came up to the desktop once: started without a write */
	SYS_NEW = 1,                            /* just installed (or to be tried again): SYS_TRY is written, then it starts */
	SYS_TRY = 2,                            /* being tried: the system writes SYS_GOOD at its desktop. Seen by the starter: it did not get there */
	SYS_BAD = 3,                            /* it did not: "prev" is started */
};
struct sysstate {                               /* fixed: big-endian, 512 bytes */
	uint32_t magic;
	uint8_t slot, phase;                    /* SYS_A.., SYS_GOOD.. */
	uint8_t prev;                           /* what works when it does not: the other slot, SYS_IMAGE */
	uint8_t told;                           /* SYS_BAD: the desktop said so */
	uint8_t reserved[500];
	uint32_t sum;                           /* sys_sum */
};
static inline uint32_t sys_sum(const struct sysstate *s)
{
	const uint32_t *p = (const uint32_t *)s;
	uint32_t v = 0x31u;
	for (int i = 0; i < 127; i++) v = (v << 1 | v >> 31) + p[i];
	return v;
}
static inline int sys_ok(const struct sysstate *s)
{
	return s->magic == SYS_MAGIC && s->sum == sys_sum(s) && s->slot >= SYS_A && s->slot <= SYS_B && s->phase <= SYS_BAD && s->prev <= SYS_B && s->prev != s->slot;
}
/* which system runs, told to the kernel in the boot mailbox (mv/hw.h MV_BOOT_SYS): SYS_TOLD | SYS_A..; else SYS_IMAGE */
#define SYS_TOLD    0x53595300u                 /* 'SYS', 0 */

#endif
