/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О72 «Телега»: what the gateway (tools/gate/tg.py: the protocol is described there) says, kept: the chats, the open chat's messages.
 * No OS in it: built on the PC too (tests/o72telega). */
#ifndef TELEGACORE_H
#define TELEGACORE_H
#include <stddef.h>
#include <stdint.h>

#define TL_CHATS 220                    /* the gateway tells 200 */
#define TL_MSGS 300                     /* of the open chat */
#define TL_BYTES 180000u                /* their texts at most */
#define TL_ID 20                        /* a chat's number is kept as text: it has up to 52 bits */
#define TL_URL 1000                     /* an address at most: the ZiFi32 takes 1023 */
#define TL_PART 576                     /* bytes of a text in one question (a multiple of 3) */
#define TL_TEXT 3600                    /* bytes of a message typed here */

enum { TL_PINNED = 1, TL_MUTED = 2, TL_CLOSED = 4 };                    /* a chat's flags */
enum { TL_MINE = 1, TL_READ = 2, TL_EDITED = 4, TL_SYSTEM = 8 };        /* a message's */
struct tl_chat {
	char id[TL_ID], kind;           /* u g c s */
	uint8_t flags;
	int32_t unread;
	uint32_t time;                  /* of its last message, by the gateway's wall clock; 0 none */
	const char *title, *who, *what, *info, *text;
	char *s;                        /* where they are */
	char *draft;                    /* typed, not sent; the program's */
};
struct tl_msg {
	uint32_t id, time, reply;
	uint8_t flags;
	int16_t h;                      /* the program's: its height, 0 not measured */
	uint32_t bytes;
	const char *who, *what, *info, *rwho, *rwhat, *rtext, *text;
	char *s;
};
struct tl {
	char epoch[12];                 /* "" nothing is known yet */
	uint32_t seq, now;              /* now: the gateway's wall clock at the last answer */
	int more;                       /* ask again at once */
	int nchats, nmsgs;
	struct tl_chat *chat[TL_CHATS]; /* as they are shown: the pinned, then the latest */
	char cur[TL_ID];                /* the chat of msg[] */
	struct tl_msg *msg[TL_MSGS];    /* by number */
	uint32_t bytes;
	int whole, full;                /* the chat's first message is here; no room for older ones */
	uint32_t wait, sent;            /* TL_E_WAIT: seconds; "sent": the message's number */
	char token[40];                 /* "token" */
	char ikind;                     /* /g/i: u g c s; 0 not told */
	uint32_t inum;                  /* u: when seen, TL_ONLINE, 0 "recently"; g c: how many */
};
#define TL_ONLINE 0xFFFFFFFFu
enum { TL_OK, TL_E_JUNK, TL_E_TOKEN, TL_E_CODE, TL_E_AGAIN, TL_E_LOGIN, TL_E_OFF, TL_E_NET, TL_E_WAIT, TL_E_NO, TL_E_GONE, TL_E_BIG, TL_E_PART, TL_E_BUSY, TL_E_BAD };
enum { TL_SINCE, TL_LAST, TL_OLDER, TL_WORD };          /* what was asked: /g/s, /g/h, /g/h?b=, the rest */
#define TL_EV_CHATS 0x100               /* + TL_OK: what changed */
#define TL_EV_MSGS 0x200

int tl_answer(struct tl *t, char *b, int what, const char *chat);       /* b: zero-ended, spoilt; chat: of whose messages it tells */
void tl_open(struct tl *t, const char *chat);           /* its messages are to come */
void tl_forget(struct tl *t);           /* all of it: the gateway began anew */
struct tl_chat *tl_find_chat(const struct tl *t, const char *id);
struct tl_msg *tl_find_msg(const struct tl *t, uint32_t id);

int tl_gate(const char *typed, char *o, size_t n);      /* "192.168.1.5" -> "http://192.168.1.5:8059"; 0, -1 no address */
int tl_url_pair(char *o, size_t n, const char *gate, const char *typed);       /* "4821 0937"; 0, -1 not eight digits */
int tl_parts(size_t bytes);
int tl_url_part(char *o, size_t n, const char *gate, const char *token, const char *epoch, const char *chat, const char *nonce, uint32_t reply, const char *text, int part);        /* part: from 1; its length, -1 */
int tl_like(const char *s, const char *part);           /* 1: part is in s, whatever the case (Latin, Cyrillic) */
#define TL_NAME 100                     /* bytes of a file's name kept on the card or told to the gateway */
int tl_data(const char *b, size_t n, uint32_t *size);  /* "TG data SIZE\n" before a file or a picture: its length, 0 it is not there */
void tl_name(char *o, const char *s);   /* another's name for a file made safe for the card: o has TL_NAME + 1 */
/* to send a file; its length, -1 */
int tl_url_up(char *o, size_t n, const char *gate, const char *token, const char *epoch, const char *chat, const char *nonce, uint32_t reply, const char *name);
int tl_box(const char *info, int w, int h, int *bw, int *bh);  /* "1280 960" -> what fits into w x h, never enlarged; 0 no size there */
/* the emoji the fonts do not have: tl_plain makes of one a picture's code, U+E000 + its number in the table */
extern const uint8_t *tl_emoji;          /* emoji.bin (mkemoji.py); 0: signs of text for all of them */
int tl_emoji_no(const char *s);         /* the picture's number; -1 none */
void tl_true(char *o, size_t n, const char *s, int signs);      /* the pictures back as emoji; signs: as signs of text (the window's title) */
void tl_plain(char *s);                 /* the emoji the fonts do not have: the pictures' codes, or signs of text, in place */
void tl_date(uint32_t wall, int *y, int *m, int *d);
const char *tl_info(const char *info, uint32_t *n);     /* its first number; what follows it */
#endif
