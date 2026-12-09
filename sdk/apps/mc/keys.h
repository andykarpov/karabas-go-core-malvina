/* Malvina Commander (О9.3): the terminal's input as keys, no calls of the OS (tests/o9mc/schost.c). Bytes in
 * (kd_feed), keys out: a character (Unicode, K_ALT with Alt: "ESC x") or a key below K_KEY with K_SHIFT / K_ALT /
 * K_CTRL. A lone ESC is a key only when nothing follows it in time: the caller says so (kd_timeout, ~50 ms). */
#ifndef KEYS_H
#define KEYS_H
#include <stdint.h>

#define K_SHIFT 0x01000000u
#define K_ALT   0x02000000u
#define K_CTRL  0x04000000u
#define K_MODS  0x07000000u
#define K_KEY   0x00110000u             /* above Unicode: the keys */
enum {
	K_UP = K_KEY, K_DOWN, K_RIGHT, K_LEFT, K_HOME, K_END, K_INS, K_DEL, K_PGUP, K_PGDN,
	K_F1, K_F2, K_F3, K_F4, K_F5, K_F6, K_F7, K_F8, K_F9, K_F10, K_F11, K_F12,
	K_ESC, K_ENTER, K_TAB, K_BS, K_UNKNOWN
};

struct kd {
	int st;                         /* 0 ground, 1 after ESC, 2 CSI, 3 SS3, 4 UTF-8 */
	int32_t par[4];
	int np;
	uint32_t u, need;
};
void kd_init(struct kd *d);
/* one byte: the keys it ends go to put (0..2 of them) */
void kd_feed(struct kd *d, uint8_t c, void (*put)(void *ctx, uint32_t key), void *ctx);
int kd_pending(const struct kd *d);     /* in the middle of a sequence (an ESC waiting) */
void kd_timeout(struct kd *d, void (*put)(void *ctx, uint32_t key), void *ctx);   /* nothing came: ESC alone */
#endif
