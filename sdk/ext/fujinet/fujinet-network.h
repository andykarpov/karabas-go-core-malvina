/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О65: the network calls of fujinet-lib (github.com/FujiNetWIFI/fujinet-lib) on Malvina's own network, without a FujiNet: the
 * same names, arguments and results, written anew, so that a program made for it needs only its screen. Now: an HTTP or HTTPS GET.
 * No TCP, UDP, POST, JSON yet: NETWORK_ERROR_NOT_IMPLEMENTED.
 *
 *	network_init();
 *	if (network_open("N:HTTPS://example.org/list", OPEN_MODE_READ, OPEN_TRANS_NONE) == FN_ERR_OK)
 *		while ((n = network_read("N:", buf, sizeof buf)) > 0) ...
 *	network_close("N:");
 *
 * The device: N: or N1: .. N8:. The answer's status is known at network_open (a FujiNet tells it at the first network_status).
 * The calls wait: a program with a window makes them in a task of its own, one task at a time. fn_malvina_* are ours. */
#ifndef FUJINET_NETWORK_H
#define FUJINET_NETWORK_H
#include "fujinet-err.h"

typedef struct {
	uint16_t avail;                 /* bytes waiting */
	uint8_t status;                 /* 1: more may come, 0: the end */
	uint8_t errcode;                /* NETWORK_* */
} NetworkStatus;
extern NetworkStatus nw_status;         /* the last call's */
#define fn_network_bw    (nw_status.avail)
#define fn_network_conn  (nw_status.status)
#define fn_network_error (nw_status.errcode)

#define OPEN_MODE_READ       0x04
#define OPEN_MODE_WRITE      0x08
#define OPEN_MODE_RW         0x0C
#define OPEN_MODE_HTTP_GET   0x04
#define OPEN_MODE_HTTP_GET_H 0x0C       /* GET, the program may set headers (not here) */
#define OPEN_MODE_HTTP_POST  0x0D
#define OPEN_TRANS_NONE      0          /* the line ends of the server: as they come */
#define OPEN_TRANS_CR        1          /* to \n */
#define OPEN_TRANS_LF        2
#define OPEN_TRANS_CRLF      3

FN_ERR network_init(void);              /* FN_ERR_OFFLINE: no network */
FN_ERR network_open(const char *devicespec, uint8_t mode, uint8_t trans);
FN_ERR network_status(const char *devicespec, uint16_t *bw, uint8_t *c, uint8_t *err);
FN_ERR network_close(const char *devicespec);
int16_t network_read_nb(const char *devicespec, void *buf, uint16_t len);       /* at least a byte waited for; 0: the end */
int16_t network_read(const char *devicespec, void *buf, uint16_t len);          /* len bytes, fewer at the end; negative: FN_ERR_* */
uint8_t network_unit(const char *devicespec);

/* ---- not in fujinet-lib */
enum { FN_IDLE, FN_NAME, FN_CONNECT, FN_TLS, FN_ANSWER };
extern volatile int fn_malvina_stage;   /* what network_open waits for now */
extern int fn_malvina_tls;              /* the TLS failed: MV_TLS_* (os/tls_types.h); 0 */
/* a POST of size bytes: more() gives the next ones (up to n; 0, negative: there are none, the connection is cut), then the answer is read as
 * after network_open. http only, by the ESP8266 only (else NETWORK_ERROR_NOT_IMPLEMENTED) */
FN_ERR fn_malvina_post(const char *devicespec, uint32_t size, int32_t (*more)(char *b, uint32_t n));
void fn_malvina_break(int on);          /* 1: the waiting ends with NETWORK_ERROR_CONNECTION_ABORTED (another task calls it, then
                                         * mv_signal(that task, MV_SIG_BREAK)); 0: before the next open */
#endif
