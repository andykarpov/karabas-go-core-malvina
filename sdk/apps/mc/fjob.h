/* О70.3 Malvina Commander: what F5, F8 and F3 do with a server's files (common/ftpcore.h): whole folders both ways, deleting;
 * the names of a server made ours. No screen: the caller's tick() in the struct ftp shows f->... of struct fj and stops it. */
#ifndef FJOB_H
#define FJOB_H
#include "ftpcore.h"
#include "fileops.h"

struct fj_item { const char *name; int dir, link; uint64_t bytes; int64_t mtime; };
struct fj {
	struct ftp *f;
	/* a file of that name is there: CP_REPLACE, CP_SKIP, CP_STOP; there: its size, its time (0: not known) */
	int (*taken)(struct fj *j, const char *dir, const char *name, uint64_t there, int64_t there_time, uint64_t bytes, int64_t mtime);
	const char *name;               /* the file being done, from the first folder: "gnu/README" */
	int32_t files, at;
	uint64_t bytes, done;
	int looking;                    /* the folders are being read: files, bytes are not all yet */
	char failed[256];               /* what it stopped at */
};
int fj_down(struct fj *j, const char *rdir, const struct fj_item *v, int32_t n, const char *ldir);      /* 0, FTP_*; FTP_DISK: f->err is MV_E* */
int fj_up(struct fj *j, const char *ldir, const struct fj_item *v, int32_t n, const char *rdir);
int fj_delete(struct fj *j, const char *rdir, const struct fj_item *v, int32_t n);
int fj_file(struct fj *j, const char *rpath, uint64_t bytes, const char *local);        /* F3: one file, into local */
int64_t fj_now(void);
void fj_local(char *o, size_t n, const char *name);     /* a server's name as FAT takes it: "a:b?" - "a_b_" */
#endif
