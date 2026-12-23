/* Malvina OS: the core of «Чат IRC» (Н1.6, the sketch docs/sketches/n16-irc.png) without the OS - built on the PC too
 * (tests/n16irc/irchost.c). The talks (the server's, channels, private ones), each with its lines (a ring of bytes:
 * the oldest go first, IRC_LINES at most), the nicks of a channel, the topic, the unread count; the protocol (RFC 1459 /
 * 2812, the part clients use): what comes is fed as bytes (lines put together across reads, cut at 512), what goes
 * is handed to the program's out() a line at a time (no CR LF). The typed line: /join, /part, /msg, /query, /me, /nick,
 * /topic, /quit, /close, //text; the rest of /... said unknown. mIRC's colours and marks are taken out. */
#ifndef IRCCORE_H
#define IRCCORE_H
#include <stdint.h>

#define IRC_TALKS 16                    /* the server's (0), channels, private ones */
#define IRC_LINES 500                   /* lines of a talk at most */
#define IRC_ARENA 24576                 /* bytes of a talk's lines */
#define IRC_NAMES 2048                  /* a channel's nicks ("@a +b c", sorted: ops, voiced, the rest) */
#define IRC_NICK 32

enum { IRC_SRV, IRC_CHAN, IRC_PRIV };   /* a talk's kind */
enum { IRC_L_SYS, IRC_L_MSG, IRC_L_ACT, IRC_L_ERR, IRC_L_NOTICE };   /* a line's kind; MSG / ACT / NOTICE: who */
#define IRC_L_SELF 0x10                 /* | kind: said by us */
#define IRC_L_HL   0x20                 /* | kind: our nick in it (a channel) */

/* the texts said by the core (English; the program puts its catalog's in irc_text[]); %s: a nick, a channel, a text */
enum { M_JOINED, M_JOIN, M_PART, M_QUIT, M_NICK, M_KICK, M_TOPIC, M_TOPIC_SET, M_NO_TOPIC, M_MODE, M_NOT_CHAN, M_UNKNOWN,
       M_NICK_USED, M_NOT_CONN, M_FULL, M_USAGE, M_SELF_KICK, M_SELF_NICK, M_NAMES, M_DENIED, M_COUNT };
extern const char *irc_text[M_COUNT];

struct irc_talk {
	char name[64];                  /* "" the server's: its name (after 001: the server's own) */
	uint8_t kind, joined;           /* joined: a channel we are in */
	uint16_t unread;                /* messages since it was last shown */
	uint8_t hl;                     /* 1: a message to us (private, or our nick in a channel) not seen yet */
	char topic[256];
	char names[IRC_NAMES];
	char names_new[IRC_NAMES];      /* 353 being gathered (up to 366) */
	uint16_t nnames;
	/* the lines: records [kind][hh:mm 5][who\0][text\0][its length: 2 bytes] one after another from arena[0]; when full
	 * the oldest quarter goes (moved down) */
	uint8_t arena[IRC_ARENA];
	uint32_t used;
	uint32_t nlines, gen;           /* gen: grows with every line (the program sees a change) */
};

struct irc {
	struct irc_talk *t[IRC_TALKS];  /* t[0] the server's; NULL: free (talks closed) */
	int cur;                        /* the talk shown */
	char nick[IRC_NICK];            /* ours (asked, then as the server says) */
	char want[IRC_NICK];            /* the one asked for */
	char user[IRC_NICK], real[64];
	char chans[256];                /* to join after 001 ("#a #b") */
	int registered;
	char now[6];                    /* "hh:mm": the time of the lines added (the program sets it) */
	char in[513];                   /* a line being put together */
	uint32_t nin;
	int over;                       /* the line was longer than 512: the rest dropped */
	void (*out)(void *ctx, const char *line);
	void *ctx;
	uint32_t list_gen;              /* grows when talks come / go / change (the side list) */
	int denied;                     /* the server let us not in: the nick / the password (FAIL ACCOUNT_REQUIRED, 464) */
	int quit;                       /* /quit typed: the program closes the connection when the server does */
	char join_show[64];             /* /join typed: that channel shown when joined (the ones of 001: the first only) */
};

void irc_init(struct irc *c, const char *server, const char *nick, const char *chans, void (*out)(void *, const char *), void *ctx);
void irc_free(struct irc *c);
void irc_register(struct irc *c, const char *pass); /* the connection made: (PASS,) NICK, USER */
void irc_lost(struct irc *c, const char *why);      /* the connection gone: said in all talks, channels not joined */
void irc_feed(struct irc *c, const char *b, uint32_t n);
void irc_line(struct irc *c, char *line);           /* one line from the server (changed) */
int irc_input(struct irc *c, const char *text);     /* a typed line for the talk shown: 0 done, 1 not connected (said) */
int irc_find(struct irc *c, const char *name);      /* a talk's index, -1 none (names compared without case) */
int irc_open(struct irc *c, const char *name, int kind);   /* found or a new one; -1 no room (said) */
void irc_close(struct irc *c, int i);               /* a channel: PART first (the program) */
void irc_show(struct irc *c, int i);                /* the talk shown: its unread cleared */
void irc_add(struct irc *c, int i, int kind, const char *who, const char *fmt, ...);

/* the lines of a talk, the newest first: k = 0, 1, ...; 0 when there are no more */
struct irc_rec { int kind; const char *time, *who, *text; };
int irc_rec(const struct irc_talk *t, uint32_t k, struct irc_rec *r);
void irc_strip(char *s);                            /* mIRC colours / marks out */
int irc_cmp(const char *a, const char *b);          /* without case (RFC 1459: []\ = {}|) */
#endif
