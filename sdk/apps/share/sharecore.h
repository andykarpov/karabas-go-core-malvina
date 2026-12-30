/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О70 «Общий доступ»: the answers to the file requests of the SMB server in the ZiFi32 (third_party/samba-server-0f9e9f3). Only dos calls:
 * built on the PC too (tests/o70share/corehost.c). */
#ifndef SHARECORE_H
#define SHARECORE_H
#include <stdint.h>

#define SH_REQ 15872                    /* a request, an answer: the most (MV_NET_MODULE_*) */
#define SH_ANS 16384

enum { SH_NONE, SH_READ, SH_WRITE, SH_DELETED, SH_MADE, SH_RENAMED };
struct sh_info {                        /* what was done last: for the window */
	int what;                       /* SH_* */
	int going;                      /* SH_READ, SH_WRITE: not over yet */
	int failed;                     /* MV_E* of the card, 0 */
	uint32_t got, size;             /* bytes; the size of the file, 0: not known */
	char name[256];                 /* the path in the folder, UTF-8 */
};
void sh_start(const char *root);        /* "/sd2" */
void sh_end(void);                      /* the open file closed */
/* one request -> the status; the answer in an (SH_ANS, even), its length in *n */
int sh_answer(const uint8_t *rq, uint32_t rn, uint8_t *an, uint32_t *n);
extern volatile int sh_readonly;
extern volatile int32_t sh_zone;        /* the card's times less UTC, seconds: a clock in local time, dos has no zone of it then */
extern struct sh_info sh_info;          /* written by the task that answers: a look at it may be a moment old */
extern volatile uint32_t sh_count;      /* + 1 at every change of it */
/* the names: UTF-8 <-> CP866; one CP866 cannot write gets a stand-in, "name~1A2B.ext" */
int sh_name_out(const char *utf8, char *cp, int max);   /* its length; 0: does not fit */
int sh_name_in(const char *cp, int n, char *utf8, int max);
#endif
