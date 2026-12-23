/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS (OS-API 61): a program's name and icon read from its MVX2 file, without starting it (the
 * menu at the sign, "Files"; "All programs" until О30). Plain file reads (os/mvx2.h is the format); not a slot of the
 * OS - the code is linked into who uses it (wm in the kernel image, the programs). */
#ifndef OS_MVX2INFO_H
#define OS_MVX2INFO_H
#include <stdint.h>

/* name: the header's name (OS-API 58), empty - the file's name without ".mvx"; size bytes at most (cut at a
 * whole character). icon16 (256 pixels ARGB4444) / icon48 (2304), each may be NULL: the file's 48 x 48 icon
 * (icon16: 3 x 3 averaged, the colours weighted by their alpha); no icon in the file: zeros. The MVX2 flags
 * (MVX2_F_*: MVX2_F_GUI ...) and, OS-API 101, the program's group (MVX2_INFO_GROUP of it: MVX2_G_*); the name in the language (mvx2_local_name). Or MV_E*: no file, not MVX2 (MV_ENOEXEC), a library (MV_ENOEXEC). */
int32_t mvx2_info(const char *path, char *name, uint32_t size, uint16_t *icon16, uint16_t *icon48);
#define MVX2_INFO_GROUP(r) ((r) >> 16 & 0xFF)
/* О6.3: name in the current language - text 0 of the program's catalog (os/include/l10n.h), the catalog named as
 * the file in lowercase without .mvx ("Files.mvx": "files"); 1: name written, 0: none (name as it was). mvx2_info
 * calls it: the users link locale. */
int32_t mvx2_local_name(const char *path, char *name, uint32_t size);

/* OS-API 61 р: the files a program opens, the header's third string ("txt md:open lua sh:run": extensions, then
 * ":" and a verb, open / show / run), size bytes at most; none: "". Its length, or MV_E* (as mvx2_info). */
int32_t mvx2_opens(const char *path, char *buf, uint32_t size);
/* the verb of extension ext (no dot; the case does not matter) in such a string: "open" / "show" / "run", 0: none */
const char *mvx2_verb(const char *opens, const char *ext);
#endif
