/* О70.3 the FTP client's core, shared by the command ftp and Malvina Commander: BSD sockets only, no windows, no dos (tests/o70ftp
 * runs it on the PC). Passive mode, binary. A wait is cut into 0.1 s pieces, tick() called in each and after each piece of
 * data: not 0 stops (FTP_STOP). */
#ifndef FTPCORE_H
#define FTPCORE_H
#include <stddef.h>
#include <stdint.h>

enum { FTP_LOST = -1,           /* the connection is gone (err: errno, 0 closed by the server) */
       FTP_NOHOST = -2,         /* no such name (err: getaddrinfo's) */
       FTP_NOLINK = -3,         /* no connection (err: errno) */
       FTP_NO = -4,             /* the server refused (last: its words) */
       FTP_LOGIN = -5,          /* the name or the password not taken */
       FTP_STOP = -6,           /* tick() said so */
       FTP_DISK = -7,           /* our side: the file not read / written (err: errno) */
       FTP_BAD = -8 };          /* a name that cannot be sent (a line end in it, too long) */
struct ftp {
	int fd;                 /* the control connection, -1 none */
	char host[128], port[8], user[64], pass[64];
	int (*tick)(void *ctx);
	void (*say)(void *ctx, const char *line);       /* each line of the server's answers, 0: not wanted */
	void *ctx;
	int err;
	char last[512];         /* the last line of the last answer */
	int mlsd, cp1251;       /* the server lists by MLSD; its names are in CP1251 (seen by a name that is not UTF-8) */
	int took;               /* the last download: ended by an error of the server, but all of it came */
	char rb[1024];
	size_t rn;
};
struct ftp_ent { char name[256]; int dir, link; uint64_t bytes; int64_t mtime; };       /* mtime 0: not known */

void ftp_init(struct ftp *f);
int ftp_open(struct ftp *f);                            /* host, port: connected, greeted; 0 or FTP_* */
int ftp_login(struct ftp *f, const char *user, const char *pass);      /* pass 0: only if not asked for; 0 (binary set), 1: a password asked, FTP_* */
int ftp_ask(struct ftp *f);                             /* what the server can: MLSD, UTF-8 */
int ftp_cmd(struct ftp *f, const char *verb, const char *arg);         /* the answer's code, FTP_* below 0 */
int64_t ftp_size(struct ftp *f, const char *path);      /* -1: not told; below: FTP_* - 100 */
/* a download (put gets the pieces, not 0: FTP_DISK, err set by it) and an upload (get: bytes given, 0 the end, below 0 FTP_DISK): the bytes, FTP_* */
int64_t ftp_get(struct ftp *f, const char *verb, const char *path, int (*put)(void *c, const char *b, size_t n), void *c, int64_t want);
int64_t ftp_put(struct ftp *f, const char *path, long (*get)(void *c, char *b, size_t n), void *c);
/* the folder path: each name to one(), not 0 stops (FTP_DISK); now: the machine's time (a listing may leave the year out) */
int ftp_list(struct ftp *f, const char *path, int64_t now, int (*one)(void *c, const struct ftp_ent *e), void *c);
void ftp_close(struct ftp *f, int bye);                 /* bye: QUIT said first */

int ftp_line(const char *l, int mlsd, int64_t now, struct ftp_ent *e);  /* a line of a listing: 1 a name, 0 none */
int ftp_1251(char *o, size_t n, const char *s);         /* CP1251 to UTF-8, 0 too long */
int ftp_utf8(const char *s);                            /* is it UTF-8 */
#endif
