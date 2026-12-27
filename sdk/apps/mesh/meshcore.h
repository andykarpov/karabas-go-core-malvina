/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О64: «Меш-чат» without the system: a Meshtastic node's stream (Client API over serial), its nodes, channels, talks.
 * Built on the PC too (tests/o64mesh). Written anew from the protocol's description; no code of Meshtastic is in it.
 * now: seconds of the caller's clock (local or not, one for all calls); ms: a free-running millisecond counter. */
#ifndef MESHCORE_H
#define MESHCORE_H
#include <stddef.h>
#include <stdint.h>

#define MC_NODES 200
#define MC_CHANS 8
#define MC_TALKS 48                     /* the channels and the private ones */
#define MC_MSGS 400                     /* of all talks together: the oldest go */
#define MC_SEND 200                     /* bytes of a message sent */
#define MC_TEXT 236                     /* bytes received: at most 233, zero-ended */
#define MC_FRAME 512                    /* the protocol's limit */
#define MC_ALL 0xFFFFFFFFu

struct mc_node {
	uint32_t num, heard;            /* heard: ask mc_heard */
	char name[40], sname[5 * 4 + 1];        /* "" until the node tells itself */
	int16_t snr;                    /* 1/10 dB */
	uint8_t has_snr, hops, battery, chan, here;     /* here: heard is by the caller's clock; hops: 255 unknown; battery: %, 101 and more: from USB, 255 unknown */
};
struct mc_chan { uint8_t role; char name[12]; };        /* role: 0 off, 1 primary, 2 secondary; name "": the preset's (mc_chan_name) */

enum { MC_SENDING, MC_AIR, MC_DONE, MC_FAILED, MC_IN, MC_SEALED, MC_NOTE };    /* ours up to FAILED; SEALED: came, the node could not open it, no text;
                                         * NOTE: a line of the program itself. AIR: a neighbour passed it on; DONE: the addressee has it (private only) */
enum { MC_E_TIMEOUT = 3, MC_E_NOACK = 5, MC_E_NOCHAN = 6, MC_E_LONG = 7, MC_E_DUTY = 9, MC_E_NOPKI = 34, MC_E_NOKEY = 35, MC_E_NOKEY_OURS = 39, MC_E_LINK = 200 };     /* the protocol's Routing.Error; LINK: ours */
struct mc_msg {
	uint32_t id, from, key, time;   /* key: its talk */
	int16_t snr;
	uint8_t has_snr, hops, state, err, len, told, kept;       /* told, kept: the program's own; kept: the state in the history + 1 */
	char text[MC_TEXT];
};
struct mc_talk { uint32_t key; uint16_t unread; };      /* key: < MC_CHANS a channel, else a node's number */

enum { MC_NONE, MC_ASKED, MC_READY };                   /* the link: nobody answers, the settings come, all is there */
enum { MC_EV_LINK = 1, MC_EV_NODES = 2, MC_EV_TALKS = 4, MC_EV_MSG = 8, MC_EV_STATE = 16 };

struct mc {
	int (*out)(void *ctx, const uint8_t *b, int n);         /* a whole frame to the node */
	void *ctx;
	uint8_t link, region, preset, use_preset, hop_limit;
	uint32_t my, seed, nonce;
	char fw[20], hw_env[32];
	struct mc_chan chan[MC_CHANS];
	struct mc_node node[MC_NODES]; int nnodes;
	struct mc_talk talk[MC_TALKS]; int ntalks;
	struct mc_msg msg[MC_MSGS]; int first, nmsgs;           /* a ring */
	uint32_t open;                  /* the talk on the screen: not counted as unread; MC_ALL: none */
	uint32_t bad;                   /* pieces thrown away */
	uint32_t sealed;                /* private messages the node could not open (an old key) */
	uint32_t t_in, t_out, t_ask;    /* ms */
	int32_t skew;                   /* the caller's clock less the node's (UTC), from the packets' times */
	uint8_t has_skew, waits;        /* waits: an answer is due */
	uint8_t mine;                   /* our User's flags, given back with a new name: 1 licensed, 2 "unmessagable" told, 4 it is */
	uint8_t restart;                /* it took a new name and starts anew: not asked meanwhile */
	int have;
	uint8_t buf[2 * (MC_FRAME + 4)];
};

void mc_init(struct mc *m, int (*out)(void *, const uint8_t *, int), void *ctx, uint32_t seed);
void mc_ask(struct mc *m, uint32_t ms);                         /* begin: ask for the settings (also «Проверить сейчас») */
int mc_feed(struct mc *m, const uint8_t *b, int n, uint32_t now, uint32_t ms);          /* bytes of the node: MC_EV_* */
int mc_tick(struct mc *m, uint32_t now, uint32_t ms);                                   /* now and then, at least once a second: MC_EV_* */

int mc_send(struct mc *m, uint32_t key, const char *text, uint32_t now, uint32_t ms);   /* 1; 0: empty, too long or no node */
/* the node's own name (0: that one stays): kept in the node, told to the others; it starts anew then: link is NONE, restart is set until it is back or
 * asked (mc_ask). 1; 0: no node, nothing to change, too long, or the port takes nothing */
#define MC_NAME 39                      /* bytes, the node's limits */
#define MC_SNAME 4
int mc_rename(struct mc *m, const char *name, const char *sname, uint32_t ms);
void mc_close(struct mc *m, uint32_t key);                      /* a private talk out of the list; its messages stay, a new one brings it back */
struct mc_msg *mc_note(struct mc *m, uint32_t key, const char *text, uint32_t now);     /* a line of the program's in a talk; 0: no room */
/* the history, a line each (no line end): a message; its new state; a talk closed. Numbers in hex but the time. mc_line: into b; mc_line_in: one
 * of a file, 1: understood. What was on its way then: failed, no word of it */
#define MC_LINE 320
int mc_line(const struct mc_msg *g, char b[MC_LINE]);
int mc_line_state(const struct mc_msg *g, char b[MC_LINE]);
int mc_line_in(struct mc *m, const char *s);
void mc_forget(struct mc *m);                                   /* another node: no messages, no private talks */
int mc_open(struct mc *m, uint32_t key);                        /* the talk is on the screen (made when new): its index, -1: no room */
struct mc_msg *mc_msg_at(struct mc *m, int i);                  /* 0 .. nmsgs - 1, the oldest first */
struct mc_node *mc_node_of(struct mc *m, uint32_t num);         /* 0: not known */
const char *mc_name(struct mc *m, uint32_t num, char b[40]);    /* a node's name or "!a1b2c3d4" */
/* hw_env: the board as its firmware is named ("heltec-v3") */
uint32_t mc_heard(const struct mc *m, const struct mc_node *n);   /* by the caller's clock; 0: not known */
const char *mc_chan_name(const struct mc *m, int i);
const char *mc_region(const struct mc *m);                      /* "EU_868"; "" not set */
const char *mc_preset(const struct mc *m);                      /* "LongFast" */
int mc_f10(uint32_t bits);                                      /* a float's bits: its tenths, no floating point */
#endif
