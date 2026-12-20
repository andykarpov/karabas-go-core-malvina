/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О23: where the user's documents are. With the second card they live on it (/sd2/malvina/Documents, made by the system at
 * its start), so a new system image does not take them away; without it in /disk/Documents. Asked each time: the card may
 * come and go. /disk/Documents keeps the examples of the image. */
#ifndef OS_DOCS_H
#define OS_DOCS_H
#include "dos.h"
#define MV_DOCS_DISK "/disk/Documents"
#define MV_DOCS_SD2 "/sd2/malvina/Documents"
static inline const char *mv_docs_dir(void)
{
	struct mv_stat st;
	st.size = sizeof st;
	return mv_stat(MV_DOCS_SD2, &st) == 0 && (st.mode & MV_S_IFMT) == MV_S_IFDIR ? MV_DOCS_SD2 : MV_DOCS_DISK;
}
#endif
