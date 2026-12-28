/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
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
#define MV_NET_PLAY     4               /* Н2.2: the sound of mv_net_play (write only; mv_net_socket refuses it) */

#define MV_NET_MODULE   5               /* О70: a program's module in the ZiFi32, mv_net_module (mv_net_socket refuses it) */
#define MV_NET_MODULE_REQ   15872       /* the most of a request (mv_net_module_next) and of an answer (.._reply) */
#define MV_NET_MODULE_REPLY 16384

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

/* Н2.2: mv_net_play (how = mode | format << 8), mv_net_play_ctl, mv_net_play_state */
#define MV_PLAY_STREAM  1               /* the program writes the file */
#define MV_PLAY_MODULE  2               /* the program writes a tracker module of size bytes, then it plays once */
#define MV_PLAY_RADIO   3               /* the ESP reads the radio of the URL */
#define MV_PLAY_URL     4               /* the ESP reads the file of the URL (HTTP ranges: seeks) */
#define MV_PLAY_AUTO    0               /* formats (<< 8): from the data / Content-Type / the module's header */
#define MV_PLAY_WAV     1
#define MV_PLAY_MP3     2
#define MV_PLAY_OGG     3
#define MV_PLAY_FLAC    4
#define MV_PLAY_AAC     5
#define MV_PLAY_M4A     6
#define MV_PLAY_XM      16
#define MV_PLAY_MOD     17
#define MV_PLAY_S3M     18
#define MV_PLAY_END     1               /* mv_net_play_ctl: no more data */
#define MV_PLAY_PAUSE   2               /* arg 1 pause, 0 on */
#define MV_PLAY_VOLUME  3               /* arg: attenuation, 0.5 dB steps (0 full, 254 silence) */
#define MV_PLAY_SEEK    4               /* arg: the byte of the file */
#define MV_PLAY_S_IDLE  0               /* states */
#define MV_PLAY_S_WAIT  1               /* started, its headers not decoded yet (a module: being written) */
#define MV_PLAY_S_PLAY  2               /* also paused */
#define MV_PLAY_S_DRAIN 3               /* decoded to the end, the last samples play */
#define MV_PLAY_S_ENDED 4
#define MV_PLAY_S_ERROR 5               /* error tells why */
#define MV_PLAY_F_SEEKABLE   0x01       /* flags (the firmware's) */
#define MV_PLAY_F_PAUSED     0x02
#define MV_PLAY_F_END        0x04
#define MV_PLAY_F_URL        0x08
#define MV_PLAY_F_CONNECTING 0x10
#define MV_PLAY_F_FILE       0x20

struct mv_net_play {                    /* mv_net_play_state fills it */
	uint32_t size;
	uint8_t state, fmt, channels, flags;
	uint32_t rate;                  /* Hz of the source */
	uint32_t played, total;         /* frames of the source since the start / a seek, of the track (0 not known) */
	uint32_t buffered;              /* bytes written, not decoded yet */
	uint32_t bitrate;               /* bits a second, 0 not known */
	uint32_t length, pos;           /* MV_PLAY_URL: bytes of the file (0 not known), the next one decoded */
	uint16_t underruns;
	int16_t error;                  /* MV_PLAY_S_ERROR: MV_ENOEXEC, MV_EIO, MV_EHOSTUNREACH, MV_ENOMEM, MV_ECONNRESET */
	uint8_t bits;                   /* of a sample of the source, 0 compressed */
	uint8_t meta_seq;               /* + 1 at a new station / title (mv_net_play_meta) */
	uint8_t pad[2];
};

#endif
