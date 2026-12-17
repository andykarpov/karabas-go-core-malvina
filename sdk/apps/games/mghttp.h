/* Malvina OS (О21): HTTP GET for MG1 (mgsess.h's transport): the ZiFi32 joined — mv_net_fetch; else a TCP socket
 * (the ESP8266 on Malvina, the host's own on the PC), HTTP/1.0. Waits at most tmo_ms, gives up when *stop is set
 * (polled each second). As apps/mcode/net.c (О18.2), without its task: the caller is the game's net task. */
#ifndef MGHTTP_H
#define MGHTTP_H
struct mg_http_ctx {
	int tmo_ms;                     /* 0: 15 s */
	volatile int *stop;             /* may be NULL */
};
int mg_http(void *ctx, const char *url, char *body, int max);  /* the body's bytes (status 200), -1 none */
#endif
