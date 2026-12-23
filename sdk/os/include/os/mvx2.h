/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: the MVX2 file - a relocatable program or library (О0 specification, docs/OS-PLAN.md 3.3).
 * Big-endian. Made from an ELF linked at address 0 with --emit-relocs: on the PC by mkmvx.py, on the
 * machine by the same converter after vlink.
 *
 *   header (struct mvx2_header) | image (code + data, image_size) | relocations (uint32_t each) |
 *   imports (struct mvx2_import each) | requires (struct mvx2_require each) | strings | [icon]
 *
 * The loader: allocates image_size + bss_size (+ stack for a program) in one block at some base,
 * copies the image, clears the bss, then
 *   - for every relocation offset R (sorted ascending, R < image_size, even): the 32-bit word at
 *     image + R += base (the file was linked at 0);
 *   - for every import (site, lib, slot): the 32-bit word at image + site holds the addend (any value:
 *     'table - 1', 'big + 5000'); it becomes the address in that slot of that library + the addend.
 * The converter knows an import by its symbol (the import symbols of a library, mklib.py), so the
 * addend is free and slots go up to 65535. References to absolute symbols and to undefined weak
 * symbols (0, tested by the code) are neither relocated nor imports. Any other reference that is not
 * a 32-bit absolute word (an 8 / 16-bit absolute address inside the image, a PC-relative reference to
 * an import) is refused by the converter. Prototype: tools/bind.py, tests/linktest (two bases).
 * Every library an import uses is listed in 'requires' with the number of slots the program needs
 * (= the highest one it uses: О28, OS-API 96); a library with fewer slots: the program does not start.
 * A library file also has a slot table (lib_table: number of slots, then one address per slot, 0 =
 * an empty slot, as offsets in the image; relocated like any other word). */
#ifndef OS_MVX2_H
#define OS_MVX2_H
#include <stdint.h>

#define MVX2_MAGIC  0x4D565832u         /* 'MVX2' */
#define MVX1_MAGIC  0x4D565831u         /* 'MVX1': a program for the bare machine (mv_boot) */

#define MVX2_F_LIBRARY  0x0001          /* a library: lib_id, lib_table are valid */
#define MVX2_F_GUI      0x0002          /* a program that opens windows (the desktop starts it without a terminal) */
#define MVX2_F_RESIDENT 0x0004          /* a library that stays loaded when unused */

/* the program's group in "Programs" of the sign's menu (OS-API 101; 0 before 0.18): others and 0: in the list itself */
#define MVX2_G_NONE      0
#define MVX2_G_INTERNET  1
#define MVX2_G_MEDIA     2
#define MVX2_G_UTILITIES 3

/* the icon: 48 x 48 (Alt+Tab), then 40 x 40 (the Dock), ARGB4444 big-endian, rows without gaps */
#define MVX2_ICON_BYTES (48 * 48 * 2 + 40 * 40 * 2)

struct mvx2_header {                    /* fixed: a new version of the format gets a new magic / version */
	uint32_t magic;                 /* MVX2_MAGIC */
	uint16_t version;               /* of the format: 1 */
	uint16_t flags;                 /* MVX2_F_* */
	uint32_t header_size;           /* sizeof(struct mvx2_header) of this version: 64 */
	uint32_t image_size;            /* bytes of code + data */
	uint32_t bss_size;
	uint32_t stack_size;            /* a program: the stack of its first task (0 = the default, 16 KB) */
	uint32_t entry;                 /* offset in the image: a program's start, a library's init (0 = none) */
	uint32_t reloc_count;           /* uint32_t offsets after the image */
	uint32_t import_count;          /* struct mvx2_import after the relocations */
	uint32_t require_count;         /* struct mvx2_require after the imports */
	uint32_t strings_size;          /* after the requires: name, then version text, zero-terminated */
	uint16_t os_version;            /* the oldest OS that runs it: major << 8 | minor */
	uint8_t  lib_id;                /* a library: its id (1..255) */
	uint8_t  group;                 /* a program: its group in the sign's menu, MVX2_G_* (OS-API 101); a library: 0 */
	uint32_t lib_table;             /* a library: offset of its slot table in the image */
	uint32_t tls_size;              /* reserved for TLS of the file itself (0; libc's TLS is the OS's) */
	uint32_t icon;                  /* the program's icon (correction 52): its offset in the file, 0 = none */
	uint32_t reserved;              /* 0 */
};

struct mvx2_import {                    /* fixed */
	uint32_t site;                  /* offset in the image of the word to bind */
	uint8_t  lib_id;
	uint8_t  reserved;
	uint16_t slot;                  /* 1..65535 */
};

struct mvx2_require {                   /* fixed */
	uint8_t  lib_id;
	uint8_t  reserved;
	uint16_t slots;                 /* at least this many slots */
};

#endif
