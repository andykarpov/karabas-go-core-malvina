/* Malvina OS (Н1.2): sockets, the third kind of stream (os/exec/stream.c: descriptors, read / write / poll / close,
 * mv_exec), filled and drained by the net task (os/net/net.c). All fields under mv_forbid. A socket's two rings
 * live in one block of 2 x K_SOCK_RING bytes (MV_NET_PLAY: K_SOCK_RING + K_PLAY_RING); UDP keeps datagrams there as
 * [length: 2 bytes, big-endian][bytes]. */
#ifndef OS_EXEC_SOCK_H
#define OS_EXEC_SOCK_H
#include <stdint.h>
#include "os/net_types.h"

#define K_NSOCK 8                       /* sockets of the system (links of the ESP8266: 5) */
#define K_SOCK_RING 4096
#define K_MOD_BUF 16384                  /* MV_NET_MODULE (О70): one buffer, a request (in_len bytes) or its answer (out_len) */
#define K_PLAY_RING 32768                /* MV_NET_PLAY (Н2.2): its out ring (pieces of up to 16 KB to the module) */
enum { K_SK_FREE, K_SK_NEW, K_SK_CONNECTING, K_SK_OPEN, K_SK_DOWN };

enum { K_MQ_NONE, K_MQ_HERE, K_MQ_TAKEN, K_MQ_REPLY };   /* MV_NET_MODULE: no request, one not read yet, read by the program, answered */

struct k_sock {
	uint8_t state;                  /* K_SK_* */
	uint8_t gen;
	uint8_t type;                   /* MV_NET_TCP / MV_NET_UDP / MV_NET_FETCH (Н1.4: filled from the ZiFi32, read only) /
	                                 * MV_NET_PLAY (Н2.2: the ZiFi32's sound, write only) */
	uint8_t gone;                   /* no ends left: the net task closes its link and frees it */
	uint16_t ends;
	int16_t err;                    /* K_SK_DOWN: why (0 = the peer closed); a connect's MV_E* */
	uint32_t ip;
	uint16_t port;
	uint16_t in_head, in_len;       /* from the network: the net task writes, the readers read */
	uint16_t out_head, out_len;     /* to the network: the writers write, the net task sends */
	uint8_t *buf;                   /* in: buf[0, RING), out: buf[RING, 2 RING) */
	uint32_t total, got;            /* MV_NET_FETCH: its length (MV_NET_FETCH_UNKNOWN) and the bytes come;
	                                 * MV_NET_PLAY: the module's size (else ~0) and the bytes written */
	uint8_t mode;                   /* MV_NET_PLAY: MV_PLAY_STREAM .. MV_PLAY_URL; MV_NET_MODULE: K_MQ_* */
	uint8_t fin;                    /* MV_NET_PLAY: MV_PLAY_END given (no more writes) */
};
extern struct k_sock __mv_socks[K_NSOCK];
static inline uint32_t k_oring(const struct k_sock *s) { return s->type == MV_NET_PLAY ? K_PLAY_RING : K_SOCK_RING; }

int32_t __mv_sock_new(uint32_t type);                    /* a socket and its descriptor (the caller's process) */
struct k_sock *__mv_sock_of(int32_t fd, int *nonblock);  /* forbidden: the caller's socket, NULL: not one */
int __mv_sock_wait(struct k_sock *s, uint32_t us);       /* forbidden on entry, permitted on return: 1 = a break */
void __mv_sock_wake(struct k_sock *s);                   /* forbidden: its waiters (readers, writers, mv_poll) */
void __mv_sock_free(struct k_sock *s);                   /* forbidden, the net task: a gone socket */
void __mv_net_kick(void);                                /* the net task: look at the sockets */
#endif
