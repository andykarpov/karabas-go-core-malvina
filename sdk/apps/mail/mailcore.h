/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: the core of «Почта» (О68): IMAP4rev1 (RFC 3501, MOVE, UIDPLUS, SPECIAL-USE / XLIST), SMTP, the letters' headers, parts and
 * charsets, a letter composed. No calls of the OS: built on the PC too (tests/o68mail). The charsets and HTML: burrow/webcore.c.
 * The calls wait for the server (the program's net task); a stop comes through the io (MC_ESTOP), the connection is then of no use. */
#ifndef MAILCORE_H
#define MAILCORE_H
#include <stddef.h>
#include <stdint.h>
#include "webcore.h"

enum {
	MC_ENET = -1,                   /* the connection ended */
	MC_ESTOP = -2, MC_EMEM = -3,
	MC_ENO = -4,                    /* the server refused: said */
	MC_EBAD = -5,                   /* not the protocol */
	MC_EAUTH = -6,                  /* the name or the password refused: said */
	MC_EPLAIN = -7,                 /* the server takes no password at all */
	MC_EGONE = -8,                  /* the letter is no more */
	MC_ERCPT = -9,                  /* an address refused: said */
	MC_EMAYBE = -10                 /* the connection ended after the letter was given: not known whether it goes */
};
struct mc_io {
	void *c;
	int (*send)(void *c, const char *b, int n);     /* 0, or an error (passed on) */
	int (*recv)(void *c, char *b, int max);         /* bytes, 0 the end, or an error */
	int (*tls)(void *c);                            /* SMTP's STARTTLS: from here on encrypted */
};
typedef int (*mc_sink)(void *c, const char *b, int n);  /* not 0: stops, passed on */

/* ---- headers, addresses, dates */
int mc_header(const char *b, uint32_t n, const char *name, char *o, size_t max);      /* a field's value, unfolded, raw: its length, -1 none */
void mc_words(const char *s, char *o, size_t max);              /* =?..?= and bare 8 bits to UTF-8, no control characters */
int mc_addr(const char **s, char *name, size_t nn, char *addr, size_t na);     /* the next address of a raw list: 1, 0 the end; name "" none */
int mc_addr_ok(const char *a);                                  /* something@something, nothing odd in it */
uint32_t mc_date(const char *s);                                /* a Date: or an INTERNALDATE, seconds since 1970; 0 not one */
void mc_local(char *o, int max, const char *s);                 /* a name FAT takes */
void mc_box_shown(const char *raw, char *o, size_t max);        /* a folder's name: modified UTF-7 */

/* ---- parts */
enum { MC_7BIT, MC_QP, MC_B64 };
struct mc_part {
	char id[24], type[48], charset[24], name[120];          /* type "text/html", small letters; name UTF-8, "" none */
	uint32_t size;                  /* on the way (base64: a third more than the file) */
	uint8_t enc, attach;            /* attach: told to be a file */
};
#define MC_PARTS 32
struct mc_struct { struct mc_part p[MC_PARTS]; int n, plain, html; };          /* plain, html: the letter's text, -1 none */
struct mc_dec { int enc, n; uint32_t v; char q[3]; };          /* base64, quoted-printable by pieces: zeroed, enc set */
int mc_decode(struct mc_dec *d, const char *b, int n, mc_sink put, void *c);
char *mc_utf8(const char *b, uint32_t n, const char *charset, uint32_t *on);   /* malloc'd, zero-ended; 0 no memory */
char *mc_text_html(const char *b, uint32_t n);                  /* a plain text as HTML (webcore.h draws both), malloc'd */
char *mc_doc_text(const struct bh_doc *d);                      /* HTML as a plain text, malloc'd */
char *mc_quote(const char *t, const char *head);                /* an answer's text: an empty place, head, "> " lines; malloc'd */

/* ---- the folder as shown: letters first..exists by their numbers; the program applies the events in their order */
#define MC_SEEN 1
#define MC_ANSWERED 2
#define MC_FLAGGED 4
#define MC_DELETED 8
struct mc_letter {
	uint32_t uid, date;             /* uid 0: not come yet */
	char *who, *addr, *subj;        /* one malloc, at who */
	uint8_t flags, file;            /* file: likely with files */
};
struct mc_box { struct mc_letter *l; uint32_t first, n, cap, exists; };
enum { ME_SELECTED, ME_ROOM, ME_EXISTS, ME_GONE, ME_FLAGS, ME_LETTER, ME_FOLDER, ME_UNSEEN, ME_FOLDERS };
struct mc_ev {
	uint8_t what, flags, file, role;
	uint32_t n, uid, date;          /* n: a letter's number, exists, the first's number, not seen */
	const char *s, *s2, *s3;        /* LETTER: who, addr, subj; FOLDER: the raw name, the shown; UNSEEN, SELECTED: the raw name */
};
int mc_apply(struct mc_box *b, const struct mc_ev *e);          /* 0, MC_EMEM; the folders' events are the program's */
void mc_box_free(struct mc_box *b);
struct mc_letter *mc_by_uid(struct mc_box *b, uint32_t uid);

/* ---- IMAP */
enum { MR_NONE, MR_INBOX, MR_SENT, MR_DRAFTS, MR_SPAM, MR_TRASH, MR_ARCHIVE };
#define MC_IDLE 1
#define MC_MOVE 2
#define MC_UIDPLUS 4
#define MC_SPECIAL 8
#define MC_XLIST 16
#define MC_PLAIN 32
#define MC_NOLOGIN 64
struct mc_imap {
	struct mc_io io;
	int (*ev)(void *c, const struct mc_ev *e);      /* from inside the calls; not 0: passed on */
	void *c;
	uint32_t caps, exists, first, have;     /* the letters first..have were asked for */
	uint32_t valid;                 /* UIDVALIDITY */
	volatile int halt;              /* set by another task: im_part ends between two pieces (MC_ESTOP), the connection stays good */
	char said[160];                 /* the server's words, UTF-8 */
	/* its own */
	char in[1024]; int ip, in_n;
	char *b; uint32_t n, cap;
	int tag, sel;
	struct mc_struct *st;           /* what the running command waits for */
	char *hd; uint32_t hmax;
	mc_sink put; void *pc; uint32_t got; int found;
};
int im_hello(struct mc_imap *m);                                /* the greeting, the capabilities */
int im_login(struct mc_imap *m, const char *user, const char *pass);
int im_folders(struct mc_imap *m);                              /* ME_FOLDER for each, ME_FOLDERS at the end */
int im_unseen(struct mc_imap *m, const char *box);
int im_select(struct mc_imap *m, const char *box, int role);    /* ME_SELECTED; role: in MR_SENT the letters show whom to */
int im_older(struct mc_imap *m, uint32_t n);                    /* the next n letters down: ME_ROOM, ME_LETTER... */
int im_check(struct mc_imap *m);                                /* what is new: the letters too */
int im_open(struct mc_imap *m, uint32_t uid, struct mc_struct *st, char *head, uint32_t max);  /* the parts; the fields an answer needs */
int im_part(struct mc_imap *m, uint32_t uid, const struct mc_part *p, uint32_t max, mc_sink put, void *c);     /* decoded; max: of its size, 0 all */
int im_flag(struct mc_imap *m, uint32_t uid, const char *flag, int on);        /* "\\Seen" */
int im_move(struct mc_imap *m, uint32_t uid, const char *box);  /* box 0: deleted for ever */
int im_append(struct mc_imap *m, const char *box, uint32_t size);              /* then the letter by io.send, then: */
int im_append_end(struct mc_imap *m);
void im_logout(struct mc_imap *m);                              /* not waited for */
void im_free(struct mc_imap *m);

/* ---- a letter composed */
struct mc_file { char path[256], name[100]; uint32_t size; };
struct mc_msg {
	const char *from, *to, *subj, *text;    /* UTF-8; to: a list */
	const char *irt, *refs;         /* Message-ID, References of the letter answered, "" none */
	uint32_t date; int32_t zone;    /* zone: seconds */
	uint32_t salt;                  /* a random number: the Message-ID, the boundary */
	const struct mc_file *f; int nf;
	int (*open)(void *c, const char *path);         /* a file read from its start: 0 or an error */
	int (*read)(void *c, char *b, int max);         /* its next bytes, 0 the end, or an error */
	void *fc;
};
int mc_compose(const struct mc_msg *m, mc_sink put, void *c);   /* the same bytes each time */

/* ---- SMTP: the greeting, STARTTLS (starttls), the name and password, the letter; box: the server's words */
int sm_send(struct mc_io *io, int starttls, const char *user, const char *pass, const struct mc_msg *m, char *said, size_t max);
#endif
