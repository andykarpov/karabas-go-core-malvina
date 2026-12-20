/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS (Н1.2): byte order (the 68000 is big-endian: the network's) and IPv4 text (os/libc/sock.c).
 * In place of picolibc's arpa/inet.h, which has the byte order only. */
#ifndef __ARPA_INET_H__
#define __ARPA_INET_H__
#include <stdint.h>
#define htonl(x) ((uint32_t)(x))
#define htons(x) ((uint16_t)(x))
#define ntohl(x) ((uint32_t)(x))
#define ntohs(x) ((uint16_t)(x))
struct in_addr;
uint32_t inet_addr(const char *s);                       /* network order; INADDR_NONE: not one */
int inet_aton(const char *s, struct in_addr *a);
char *inet_ntoa(struct in_addr a);                       /* a static buffer of the process */
int inet_pton(int af, const char *s, void *dst);
const char *inet_ntop(int af, const void *src, char *dst, uint32_t size);
#endif
