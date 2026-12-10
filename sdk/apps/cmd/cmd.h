/* Malvina OS (О5.6): what the commands share - options, buffered output that stops at a write error,
 * messages "name: what: why", lines of any length, Ctrl+C, paths. POSIX only (the OS's libc), so every
 * command but ps / kill / df / date also builds on the PC (tests/o5cmd/cmd.sh); the OS's own calls are
 * under __MALVINA_OS. Exit codes: 0 done, 1 an error on some operand (the others are still done),
 * 2 bad usage, 130 Ctrl+C. */
#ifndef CMD_H
#define CMD_H
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

extern const char *cmd_name;

/* the options: spec lists the letters, "n:" takes a value (-n 5, -n5). Letters may be grouped (-rf);
 * "--" ends them, "-" alone is an operand. on['x'] counts -x, val['x'] its last value. A letter not
 * in spec: "name: bad option -x", usage, exit 2. The index of the first operand. */
int cmd_opts(int argc, char **argv, const char *spec, const char *usage, unsigned char on[128], char *val[128]);
void cmd_usage(const char *usage);               /* "usage: ..." to stderr, exit 2 */

/* stdout through a buffer; flushed when full, before a read (cmd_read, struct lines) and at the end.
 * A write that fails ends the program: quietly for a reader gone (a pipe to head), else a message. */
void out(const void *p, size_t n);
void outs(const char *s);
void outc(char c);
void outf(const char *f, ...) __attribute__((format(printf, 1, 2)));
void out_flush(void);

int err(const char *what, int e);               /* "name: what: why" to stderr; 1 */
int errs(const char *what, const char *why);    /* "name: what: why"; 1 */
const char *cmd_strerror(int e);

/* Ctrl+C: 1 when it came (a long walk checks it, a read sees it as EINTR); cmd_stop() leaves with 130 */
int cmd_break(void);
void cmd_stop(void) __attribute__((noreturn));

ssize_t cmd_read(int fd, void *p, size_t n);    /* flushes stdout first; EINTR (Ctrl+C): cmd_stop */

/* a file's lines, any length: the line with its '\n' (not the last one's if missing), its length, 0 at the end,
 * -1 an error (errno). The byte after the line may be set (to 0) until the next call. */
struct lines { int fd; char *buf; size_t cap, at, n, len; int end; };
void lines_open(struct lines *l, int fd);
ssize_t lines_next(struct lines *l, char **line);
void lines_close(struct lines *l);

int cmd_open_in(const char *path);              /* "-": 0; else open, -1 with a message */

/* paths: joined (malloc'd: a + "/" + b, no double '/'), the last part, absolute and plain (no . .. //) */
char *path_join(const char *a, const char *b);
const char *path_base(const char *p);
char *path_abs(const char *p);
int path_under(const char *dir, const char *p); /* p is dir or inside it (both absolute plain), ASCII case ignored (FAT) */

int is_dir(const char *p);
int term_cols(int fd);                          /* the columns of the terminal on fd, 0: not a terminal */
void u8_fold(char *s, size_t n);               /* to lower case in place: A-Z, Cyrillic А-Я Ё Ѐ-Џ (same lengths in UTF-8) */
size_t u8_cols(const char *s);                  /* characters of a UTF-8 text (each one column) */
void *xmalloc(size_t n);                        /* out of memory: a message, exit 1 */

/* О9.6а: programs. The file for a name as sh takes it: with '/' the name; else each directory of PATH, the name,
 * then (on Malvina) with .mvx. cmd_run: runs argv (envp NULL: ours) on our 0-2, waits; Ctrl+C passed on; its exit
 * code, 127 not found, 126 not run (a message). cmd_environ: "NAME=value"..., NULL-ended. */
int cmd_which(const char *name, char *out, size_t n);   /* 1 found */
int cmd_run(char *const *argv, char *const *envp);
char *const *cmd_environ(void);
#endif
