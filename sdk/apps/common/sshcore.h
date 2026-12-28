/* О70.4 a client of SSH 2 (RFC 4251-4254), without sockets, a terminal or files: the command ssh; on the PC too (tests/o70ssh).
 * What it speaks: curve25519-sha256; the server's key rsa-sha2-256 or ecdsa-sha2-nistp256 (BearSSL has no Ed25519); chacha20-poly1305@openssh.com
 * both ways, strict key exchange; no compression; the password and keyboard-interactive ways in; one session channel.
 * All calls wait for the server but ssh_pump. A result below 0 is SSH_*; s->err says it in words, the connection is of no more use. */
#ifndef SSHCORE_H
#define SSHCORE_H
#include <stddef.h>
#include <stdint.h>

#define SSH_LOST   -1                   /* the connection is closed, or cannot be written to */
#define SSH_PROTO  -2                   /* the server's words cannot be understood; a packet changed on its way */
#define SSH_NOCOMMON -3                 /* no common algorithm */
#define SSH_KEY    -4                   /* the server's key: not its signature, or not accepted by hostkey() */
#define SSH_DENIED -5                   /* the name or the password */
#define SSH_BYE    -6                   /* the server ended it (DISCONNECT) */

#define SSH_PKT 16384                   /* a packet at most, whole */
struct ssh {
	/* the caller's, set before ssh_start */
	void *ctx;
	int (*send)(void *ctx, const void *p, size_t n);        /* all of it: 0, else -1 */
	long (*recv)(void *ctx, void *p, size_t n);             /* waits for some: > 0; 0 the end; -1 an error */
	void (*rnd)(void *ctx, void *p, size_t n);
	int (*hostkey)(void *ctx, const char *alg, const uint8_t fp[32]);       /* the server's key (its SHA-256), signed right: 0 go on */
	int (*ask)(void *ctx, const char *prompt, char *b, size_t n, int echo); /* a line, 0-ended: its length, -1 none */
	void (*say)(void *ctx, const char *p, size_t n);        /* the server's banner, instructions (cleaned) */
	void (*data)(void *ctx, int err, const uint8_t *p, size_t n);           /* the session's output (err: its stderr) */
	const char *known;                                      /* the key's kind known of this server: asked for first; or NULL */
	/* told */
	char err[160];
	char server[64];                                        /* its version: "OpenSSH_9.6" */
	int code;                                               /* the command's exit code, -1 not told (a signal) */
	int done, eof;                                          /* the session is over; its output has ended */
	/* its own */
	uint8_t rx[SSH_PKT + 32], tx[2048], ktx[64], krx[64], sid[32], hk[32];
	size_t rn, used, want, pn;      /* bytes in rx, of the packet looked at, of the one being waited for; its payload */
	uint8_t *p;
	size_t tn;
	uint32_t sseq, rseq, peer, rwin, rmax, lwin;
	uint8_t enc_tx, enc_rx, have_sid, strict, in_kex, open, sent_close, sent_eof, reply;
	char vs[256];
};
int ssh_start(struct ssh *s);                           /* the versions, the keys: 0 */
int ssh_login(struct ssh *s, const char *user);         /* asks for what the server wants, 3 times at most: 0 */
int ssh_session(struct ssh *s, const char *cmd, const char *term, int cols, int rows, int erase);       /* cmd NULL: the shell; term NULL: no terminal: 0, 1 it is over already */
int ssh_pump(struct ssh *s);                            /* something came: one recv(), what is whole is handled (data()): 0, 1 the session is over */
long ssh_write(struct ssh *s, const void *p, size_t n); /* its input: how much was taken (0: the server takes no more now) */
int ssh_eof(struct ssh *s);
int ssh_size(struct ssh *s, int cols, int rows);
void ssh_bye(struct ssh *s);
void ssh_b64(char *o, const uint8_t *p, size_t n);      /* without "=", 0-ended: 43 characters of 32 bytes */
void ssh_poly1305(uint8_t tag[16], const uint8_t key[32], const uint8_t *p, size_t n);
#endif
