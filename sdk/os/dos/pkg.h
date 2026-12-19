/* Malvina OS (О24): the packages on SD2 - what the catalogue of programs installs (apps/catalog), and what the system's
 * start does with them before any program runs. One code for both: linked into the kernel (os/dos/dos.c) and Catalog.mvx.
 *
 * /sd2/malvina/Packages/<id>.pkg  installed: lines "ver N", "show 1.4" (its version for people), "os H.L" (the
 *                                 oldest OS that runs it), "file <path>" (as under
 *                                 /disk: Programs/Paint.mvx), written last
 *                       <id>.do   the same text while its files go to their places: an install that was cut is finished
 *                       <id>.del  the same while they are deleted
 *                       <id>.new/ the files fetched, named 0, 1, ... by their place in the list
 * /disk/System/packages.txt       the image's own: lines "<id> <ver> <show>". */
#ifndef OS_DOS_PKG_H
#define OS_DOS_PKG_H
#include <stdint.h>

#define PKG_DIR "/sd2/malvina/Packages"
#define PKG_ROOT "/sd2/malvina/"
#define PKG_IMAGE "/disk/System/packages.txt"
#define PKG_ID 24                       /* an id: a-z 0-9 -, at most */
#define PKG_PATH 80                     /* a path in a package, at most */
#define PKG_FILES 16
#define PKG_TEXT 1600                   /* a .pkg at most: 16 paths and the three lines */

#define PKG_SHOW 11
struct pkg { char show[PKG_SHOW + 1]; int32_t ver; int32_t os; int32_t nfiles; char file[PKG_FILES][PKG_PATH + 1]; };

int pkg_id_ok(const char *id);
int pkg_path_ok(const char *p);         /* only where the card's files are read over the image's (fs.c over_path); no .., no odd characters */
int pkg_parse(const char *text, struct pkg *p);         /* 1: whole and allowed */
int32_t pkg_read(const char *id, const char *ext, struct pkg *p);   /* MV_E*; a broken one: MV_EINVAL */
int32_t pkg_commit(const char *id);     /* <id>.do: its files put from <id>.new in their places; MV_EBUSY: one is open (a program runs): the start finishes it */
int32_t pkg_remove(const char *id);     /* the same: MV_EBUSY, the start finishes it */
int32_t pkg_image_ver(const char *id);  /* 0: not in the image */
int32_t pkg_start(int32_t os);          /* finishes what was cut; takes away what the image has as new or newer and what
                                         * this OS (its version) does not run; the number taken away, MV_E* (no card) */
#endif
