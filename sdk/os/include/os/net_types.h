/* Malvina OS: types of the net library (Н1.2, user 2026-12-12). The net task alone talks to the modules: the
 * ESP8266 (AT on the UART of NET, up to 5 links) and, from Н1.4, the ZiFi32 = ESP32 (SPI: its Wi-Fi, mv_net_fetch). A socket is a descriptor of the
 * process like a pipe's end: mv_read / mv_write / mv_poll / mv_close / mv_fcntl (MV_O_NONBLOCK) / mv_dup, inherited
 * by mv_exec. TCP and connected UDP, no incoming connections yet. */
#ifndef OS_NET_TYPES_H
#define OS_NET_TYPES_H
#include "os/types.h"

#define MV_NET_TCP      1               /* mv_net_socket */
#define MV_NET_UDP      2               /* a write = one datagram (at most MV_NET_DGRAM bytes), a read = one */
#define MV_NET_DGRAM    1472
#define MV_NET_FETCH    3               /* Н1.4: a stream of mv_net_fetch (read only; mv_net_socket refuses it) */

#define MV_NET_ESP8266  0               /* the modules: mv_net_scan, mv_net_join; bits 1 << m in mv_net_status */
#define MV_NET_ESP32    1

#define MV_NET_IP(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))

struct mv_net_status {
	uint32_t size;
	uint32_t modules;               /* 1 << MV_NET_*: the module answers */
	uint32_t joined;                /* 1 << MV_NET_*: it has a network and an address */
	uint32_t ip[2];                 /* its address (MV_NET_IP order), 0 none */
	char ssid[2][36];               /* its network, "" none */
	uint32_t links;                 /* open links (sockets with a link of the module) */
	uint32_t speed;                 /* the UART to the ESP8266, bits per second */
};

struct mv_net_ap {                      /* fixed */
	char ssid[36];
	int16_t rssi;                   /* dBm */
	uint8_t channel;
	uint8_t secure;                 /* 0 open, 1 a password */
};

struct mv_net_fetch {                   /* Н1.4: mv_net_fetch fills it */
	uint32_t size;
	uint32_t length;                /* Content-Length, MV_NET_FETCH_UNKNOWN: not given (gopher, chunked) */
};
#define MV_NET_FETCH_UNKNOWN 0xFFFFFFFFu

#endif
