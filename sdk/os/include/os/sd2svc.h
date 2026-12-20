/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: the two disks behind BLK (О0 specification, docs/OS-PLAN.md 3.6, needs a firmware PR).
 * With "img_sd2" in core.json the MCU firmware serves BLK slot 0 as two devices:
 *   sectors 0 .. 7FFFFFFF         the image on SD1 (mounted in the OSD)
 *   sectors 80000000 .. FFFFFFFD  the whole SD2 card, sector n at 80000000 + n
 *   sector  FFFFFFFE              this service sector (read only)
 * BLK.SECTORS then reads FFFFFFFF; the real sizes come from here. Big-endian.
 * The write latch (О3.6, correction 39): after a change of a medium, writes to that disk fail until this
 * sector is read; every change sets it but a medium's first mount since the core was loaded (a program
 * that never reads this sector writes until a change, then gets errors). It outlives a machine reset (F12
 * is the core's, the MCU does not see it): a program that writes reads this sector first (the SDK's FatFs
 * disk init does); the ROM loader only reads. */
#ifndef OS_SD2SVC_H
#define OS_SD2SVC_H
#include <stdint.h>

#define SD2SVC_SECTOR   0xFFFFFFFEu
#define SD2SVC_SD2_BASE 0x80000000u
#define SD2SVC_MAGIC    0x4D564432u     /* 'MVD2' */

struct sd2svc {                         /* fixed: 512 bytes, versioned by its own version / size fields; added fields go into reserved */
	uint32_t magic;                 /* SD2SVC_MAGIC; anything else: the firmware has no two-disk mode */
	uint16_t version;               /* 1 */
	uint16_t size;                  /* bytes of this structure that are valid */
	uint32_t img_sectors;           /* the image on SD1, 0 = none */
	uint32_t img_changes;           /* + 1 at every mount / eject of the image */
	uint32_t sd2_sectors;           /* the SD2 card, 0 = no card */
	uint32_t sd2_changes;           /* + 1 at every insert / removal of the card */
	uint8_t  img_wp, sd2_wp;        /* write protected */
	uint8_t  reserved[486];
};

#endif
