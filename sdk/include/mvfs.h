/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* libmvfs — files on the disk image (FAT16 / FAT32), Ф6.5. The C library's stdio and POSIX calls work on
 * it (fopen, fread, fprintf, fseek, remove, rename, stat, mkdir, chdir, getcwd); names are UTF-8, long
 * names and Cyrillic included. Directory listings and other FAT things: FatFs itself (ff.h: f_opendir,
 * f_readdir, f_getfree, f_mkfs ...). The disk is mounted at the first file call. At the end of a program
 * the FILEs still open are flushed and closed. */
#ifndef MVFS_H
#define MVFS_H
#include "ff.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A program that lets the user put another image in (the OSD "Disk"): call it after the change; the
 * files still open are closed, the next file call mounts the new disk. */
void mvfs_unmount(void);

#ifdef __cplusplus
}
#endif
#endif
