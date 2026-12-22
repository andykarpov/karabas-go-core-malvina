/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: types of the tls library (Н1.3, user 2026-12-12). A TLS 1.2 client (BearSSL) over a connected TCP socket
 * of lib net: the library runs in the calling task, so a connection is a handle of the process (not a descriptor:
 * not inherited by mv_exec, no mv_dup). Waiting: mv_poll on the socket, plus mv_tls_pending for what is already
 * decrypted. The handshake takes seconds (TG68K 25 MHz: ~8 s with the Let's Encrypt intermediates among the roots,
 * ~20 s without; a resumed session: a fraction of a second): a program with a window does it in a task of its own. */
#ifndef OS_TLS_TYPES_H
#define OS_TLS_TYPES_H
#include "os/types.h"

typedef struct mv_tls mv_tls_t;


/* mv_tls_open flags */
#define MV_TLS_MONO     1               /* one buffer for both directions (~16 KB less): request, then answer (HTTP) */
#define MV_TLS_NOVERIFY 2               /* no check of the certificate (own servers, tests): a program must show it */
#define MV_TLS_KEEP     4               /* OS-API 98, with NOVERIFY only: the session kept all the same (a program that checks the
                                         * certificate itself, by mv_tls_info's peer; a resumed one brings none); such a session is
                                         * resumed only with NOVERIFY again. An older system: MV_EINVAL (open again without it) */

/* why (mv_tls_info.reason) */
#define MV_TLS_OK        0
#define MV_TLS_UNTRUSTED 1              /* the chain ends in none of the roots */
#define MV_TLS_NAME      2              /* the certificate is for another name */
#define MV_TLS_EXPIRED   3              /* not valid at this time (expired or not yet) */
#define MV_TLS_CLOCK     4              /* the clock is not set (earlier than the roots file) and the module gave no time */
#define MV_TLS_PROTO     5              /* a protocol error (bearssl: the engine's code) */
#define MV_TLS_TRUNCATED 6              /* the socket ended without close_notify (data may be cut) */
#define MV_TLS_ROOTS     7              /* no roots file (/disk/System/Certs/roots.ta) or a bad one */
#define MV_TLS_IO        8              /* the socket failed (sockerr) */
#define MV_TLS_ALERT     9              /* the server sent a fatal alert (bearssl: 256 + its code) */

/* a session to resume (the program keeps it between connections to the same host); size = sizeof before the first use */
struct mv_tls_session {
	uint32_t size;
	char host[64];                  /* "" none yet */
	uint8_t data[96];
};

struct mv_tls_info {
	uint32_t size;                  /* sizeof, set by the caller */
	uint32_t reason;                /* MV_TLS_* */
	int32_t bearssl;                /* BearSSL's error code (0 none) */
	int32_t sockerr;                /* the socket's MV_E* (MV_TLS_IO) */
	uint16_t version;               /* 0x0303 = TLS 1.2 */
	uint16_t suite;                 /* the cipher suite (IANA number) */
	uint32_t flags;                 /* as opened */
	uint32_t resumed;               /* 1: the session was resumed */
	uint32_t handshake_ms;
	int64_t time;                   /* the time the certificate was checked at (seconds since 1970) */
	uint32_t time_from_net;         /* 1: the clock was not set, the time came from the module (mv_net_time) */
	/* OS-API 98 (О37): a program older than it passes a smaller size and gets none of these */
	uint8_t peer[32];               /* the SHA-256 of the server's certificate (DER) as it came, checked or not (MV_TLS_NOVERIFY);
	                                 * zeros: none came (a resumed session: the one of the session's first handshake) */
	int64_t peer_until;             /* its notAfter, seconds since 1970; 0: unknown */
};

#endif
