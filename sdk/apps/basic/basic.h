/* Malvina OS: BASIC (О10, docs/BASIC.md). The text of a .bas is translated into Lua (tr.c) and run by the library
 * lua with the runtime rt.c. lex.c and tr.c call no OS: the same files are tested on the PC (tests/o10lang). */
#ifndef BASIC_H
#define BASIC_H
#include <stddef.h>
#include <stdint.h>

/* --- lex.c: tokens of a text in memory (UTF-8, zero-ended) */
enum { TK_EOF, TK_NL, TK_NUM, TK_STR, TK_ID, TK_OP, TK_BAD };
struct lex {
	const char *src, *p;            /* the text, the next character */
	int line;                       /* of the current token */
	int nextline;                   /* of the next character */
	int kind;                       /* TK_ */
	const char *s;                  /* TK_NUM, TK_STR (with its quotes, "" inside), TK_OP: where it starts */
	int len;                        /* its bytes */
	char id[64];                    /* TK_ID: the name folded to lower case (Cyrillic too), with its $ */
	int op;                         /* TK_OP: one of the OP_ below */
	int isfloat;                    /* TK_NUM: has a point or an exponent */
	const char *bad;                /* TK_BAD: what is wrong (English), its text id - 100 (tr.c) */
	int badid;
};
enum { OP_LE = 256, OP_GE, OP_NE };    /* else the character itself: + - * / \ ^ & = < > ( ) , ; : . # */
void lex_init(struct lex *x, const char *src);
void lex_next(struct lex *x);

/* --- tr.c: the translation */
struct tr_out {
	char *lua;                      /* the Lua text (malloc), zero-ended */
	size_t len;
	int *lines;                     /* the BASIC line of each Lua line (1..), [0] unused (malloc) */
	int nlines;                     /* Lua lines */
	int err_line;                   /* on an error: its line, and the text */
	char err[160];
	int incomplete;                 /* the error is a block not closed at the end: the dialogue reads on */
	char *names;                    /* the main program's names, " "-separated (malloc; the dialogue keeps them) */
};
/* flags */
#define TR_REPL 1                       /* a line of the dialogue: names are the session's (R.g), not locals */
/* names: NULL, or the dialogue's names so far (" "-separated): the main program's, shared by its subprograms */
int tr_translate(const char *src, int flags, const char *names, struct tr_out *o);   /* 0, -1: o->err */
void tr_free(struct tr_out *o);

/* --- the texts: the English in the code, the catalog's (apps/basic/ru.cat) when there is one. The translator's
 * are 100 + n, the runtime's 1..99 and 200.. Given by the program (main.c on the machine, the test on the PC). */
const char *basic_text(int id, const char *en);

/* --- rt.c: the runtime and the run of a program */
struct lua_State;
int bas_run(struct lua_State *L, const char *name, const char *src, int argc, char **argv);  /* the exit code */
/* the dialogue's parts: the runtime once, then the pieces (TR_REPL); name NULL: errors without the file's name,
 * lines above line0 (the subprograms said before) shown without a line. *ended: END ran (its code returned) */
void bas_open(struct lua_State *L, int argc, char **argv);
int bas_exec(struct lua_State *L, const char *name, const struct tr_out *o, int line0, int *ended);
void bas_close_files(struct lua_State *L);          /* the end of a run / of the dialogue */
int bas_break(struct lua_State *L);                 /* raises Ctrl+C's stop (TRY does not catch it) */
int bas_array(struct lua_State *L);                 /* the sequence on the top made an array from 0 */
/* basui.c: windows (О10.3) - os/script's module mv in R, the error box, the end */
void bas_ui_open(struct lua_State *L);              /* R on the top */
void bas_ui_sync(struct lua_State *L);          /* what changed in the windows shown (SLEEP) */
void bas_ui_end(struct lua_State *L);           /* the windows closed */
void bas_ui_error(struct lua_State *L, const char *name, int line, const char *text);   /* a runtime error: a box over the windows */
int bas_ui_message(const char *m, char *out, size_t size);         /* mv's error in the language: its code, 0 */
/* repl.c: the dialogue (basic without a file) on stdin / stdout; the exit code */
int bas_repl(struct lua_State *L);

/* --- the machine under the runtime (sys_mv.c on Malvina, tests/o10lang/sys_host.c on the PC) */
uint32_t bsys_ticks(void);                          /* ms from the start */
int bsys_sleep(uint32_t ms);                        /* 1: cut by Ctrl+C (taken) */
int bsys_inkey(char *buf, int size);                /* the bytes of a key pressed (no wait), 0: none; the terminal raw */
void bsys_cooked(void);                             /* the terminal back as before INKEY$ (a line is read next) */
void bsys_term_size(int *w, int *h);
int bsys_shell(const char *cmd);                    /* its exit code, -1: not run */
int bsys_stat(const char *path, int *isdir, long *size);    /* 0, -1: none */
int bsys_dir(const char *dir, int (*f)(void *u, const char *name, int isdir), void *u);   /* 0, -1 */
int bsys_mkdir(const char *path);                   /* 0, -1 (each) */
int bsys_rmdir(const char *path);
int bsys_chdir(const char *path);
int bsys_getcwd(char *buf, int size);
int bsys_remove(const char *path);
int bsys_rename(const char *from, const char *to);
int bsys_break(void);                               /* Ctrl+C came (and is taken) */
int bsys_readline(char *buf, int size, const char *prompt);   /* 1 a line, 0 the end, -1 Ctrl+C (a new prompt) */
struct lua_State *bsys_newstate(void);              /* a Lua with its libraries; NULL: no memory */
void bsys_close(struct lua_State *L);               /* lua_close and the memory of its allocator */
/* Ctrl+C without slowing Lua down (a count hook makes it trace every instruction): arm(L) is called now and then
 * (Malvina: a task of the process, every 100 ms) and sets a one-instruction hook that looks for Ctrl+C */
void bsys_watch_start(struct lua_State *L, void (*arm)(struct lua_State *L));
void bsys_watch_stop(void);
#endif
