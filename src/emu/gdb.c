/* Malvina emulator: gdb remote stub (О1.2). --gdb PORT: listens on 127.0.0.1, the machine waits
 * stopped at its first instruction until gdb connects (gdb-multiarch: target remote :PORT).
 *   - registers d0-d7 a0-a7 sr pc (target description org.gnu.gdb.m68k.core), memory: SRAM and ROM
 *     (device registers are not read: reading them has side effects);
 *   - breakpoints (Z0 / Z1: the code is not changed), single steps, continue, Ctrl+C;
 *   - threads = the tasks of Malvina OS (struct k_pub at 0x000400, sdk/os/kernel/kernel.h): the
 *     running task gets the CPU's registers, the others those saved in their struct k_task;
 *     thread 1 = "kernel": the CPU when no task is on it (boot, the idle stop, a kernel panic).
 * Without --gdb nothing here runs: the CPU loop of main.c calls m68k_execute as before. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include "malvina.h"
#include "m68k.h"
#include "gdb.h"

#define MAX_BP 64
static int sock = -1, stopped = 1, step_req, resuming;
static uint32_t resume_pc;              /* a breakpoint here does not stop the first instruction after 'c' */
static uint32_t bps[MAX_BP];
static int nbp;
static int32_t gthread;                 /* Hg: the task whose registers g / G / p / P use (0 = the CPU) */

/* ---- struct k_pub / struct k_task, read from SRAM (big-endian) */
#include "../../sdk/os/include/os/kabi.h"
#define KPUB MV_KPUB
#define KPUB_MAGIC 0x4D564B50u
static uint32_t rd32(uint32_t a) { return a + 3 < SRAM_SIZE ? (uint32_t)M->sram[a] << 24 | M->sram[a + 1] << 16 | M->sram[a + 2] << 8 | M->sram[a + 3] : 0; }
static uint16_t rd16(uint32_t a) { return a + 1 < SRAM_SIZE ? (uint16_t)(M->sram[a] << 8 | M->sram[a + 1]) : 0; }
static void wr32(uint32_t a, uint32_t v) { if (a + 3 < SRAM_SIZE) { M->sram[a] = v >> 24; M->sram[a + 1] = v >> 16; M->sram[a + 2] = v >> 8; M->sram[a + 3] = v; } }
static int kernel_up(void) { return rd32(KPUB) == KPUB_MAGIC && rd16(KPUB + 4) == 1; }
/* k_pub: magic 0, version 4, task_size 6, cur 8, forbid 12, resched 16, tasks 20, ntasks 24 */
static uint32_t task_size(void) { return rd16(KPUB + 6); }
static uint32_t task_addr(int i) { return rd32(KPUB + 20) + (uint32_t)i * task_size(); }
static int ntasks(void) { uint32_t n = rd32(KPUB + 24); return n > 255 ? 0 : (int)n; }
/* k_task: ctx (d 0, a 32, usp 60, pc 64, sr 68), forbid 72, errno 76, id 80, process 84, state 88 ... name: last 32 bytes */
#define T_ID MV_KTASK_ID
#define T_STATE MV_KTASK_STATE
static uint32_t cur_task(void) { return kernel_up() ? rd32(KPUB + 8) : 0; }
static uint32_t task_by_id(int32_t id)
{
	if (!kernel_up()) return 0;
	for (int i = 0; i < ntasks(); i++) {
		uint32_t t = task_addr(i);
		if (M->sram[t + T_STATE] && (int32_t)rd32(t + T_ID) == id) return t;
	}
	return 0;
}
/* task ids are slot | generation << 8 with generation >= 1: id 1 is never a task */
static int32_t cur_id(void) { uint32_t t = cur_task(); return t ? (int32_t)rd32(t + T_ID) : 1; }

/* ---- packets */
static void put_raw(const char *s, size_t n) { while (n) { ssize_t w = send(sock, s, n, MSG_NOSIGNAL); if (w <= 0) return; s += w; n -= (size_t)w; } }

static void put_packet(const char *p)
{
	static char buf[8192];
	unsigned sum = 0;
	size_t n = strlen(p);
	for (size_t i = 0; i < n; i++) sum += (uint8_t)p[i];
	int len = snprintf(buf, sizeof buf, "$%s#%02x", p, sum & 0xFF);
	put_raw(buf, (size_t)len);
}

static int get_char(int wait)
{
	uint8_t c;
	if (!wait) {
		ssize_t r = recv(sock, &c, 1, MSG_DONTWAIT);
		if (r == 1) return c;
		if (r == 0 || (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) return -2;
		return -1;
	}
	ssize_t r = recv(sock, &c, 1, 0);
	return r == 1 ? c : -2;
}

/* one packet into buf ("" = none); -2: gdb went away; 3: a Ctrl+C */
static int get_packet(char *buf, size_t max)
{
	int c;
	for (;;) {
		c = get_char(1);
		if (c == -2) return -2;
		if (c == 3) return 3;
		if (c == '$') break;
	}
	size_t n = 0;
	while ((c = get_char(1)) >= 0 && c != '#') if (n + 1 < max) buf[n++] = (char)c;
	buf[n] = 0;
	if (c < 0) return -2;
	get_char(1); get_char(1);           /* the checksum: TCP already checks */
	put_raw("+", 1);
	return 0;
}

static const char hexd[] = "0123456789abcdef";
static void hex32(char *o, uint32_t v) { for (int i = 0; i < 8; i++) o[i] = hexd[(v >> (28 - 4 * i)) & 15]; }
static uint32_t unhex(const char **p)
{
	uint32_t v = 0;
	for (;;) {
		char c = **p;
		int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
		if (d < 0) return v;
		v = v << 4 | (uint32_t)d;
		(*p)++;
	}
}

/* ---- registers: 0-7 d, 8-15 a (15 = sp), 16 sr, 17 pc */
static uint32_t reg_get(int r)
{
	uint32_t t = gthread ? task_by_id(gthread) : 0;
	if (t && t != cur_task()) {                  /* a task that is not on the CPU: its saved context */
		if (r < 15) return rd32(t + 4 * (uint32_t)r);
		if (r == 15) return rd32(t + 60);
		if (r == 16) return rd16(t + 68);
		return rd32(t + 64);
	}
	static const int map[18] = { M68K_REG_D0, M68K_REG_D1, M68K_REG_D2, M68K_REG_D3, M68K_REG_D4, M68K_REG_D5,
		M68K_REG_D6, M68K_REG_D7, M68K_REG_A0, M68K_REG_A1, M68K_REG_A2, M68K_REG_A3, M68K_REG_A4, M68K_REG_A5,
		M68K_REG_A6, M68K_REG_A7, M68K_REG_SR, M68K_REG_PC };
	return m68k_get_reg(NULL, (m68k_register_t)map[r]);
}

static void reg_set(int r, uint32_t v)
{
	uint32_t t = gthread ? task_by_id(gthread) : 0;
	if (t && t != cur_task()) {
		if (r < 15) wr32(t + 4 * (uint32_t)r, v);
		else if (r == 15) wr32(t + 60, v);
		else if (r == 16) { M->sram[t + 68] = v >> 8; M->sram[t + 69] = v; }
		else wr32(t + 64, v);
		return;
	}
	static const int map[18] = { M68K_REG_D0, M68K_REG_D1, M68K_REG_D2, M68K_REG_D3, M68K_REG_D4, M68K_REG_D5,
		M68K_REG_D6, M68K_REG_D7, M68K_REG_A0, M68K_REG_A1, M68K_REG_A2, M68K_REG_A3, M68K_REG_A4, M68K_REG_A5,
		M68K_REG_A6, M68K_REG_A7, M68K_REG_SR, M68K_REG_PC };
	m68k_set_reg((m68k_register_t)map[r], v);
}

/* ---- memory: SRAM (the overlay is off once a program runs) and the ROM */
static int mem_byte(uint32_t a, uint8_t *v)
{
	a &= 0xFFFFFF;
	if (a < SRAM_SIZE) { *v = M->sram[a]; return 1; }
	if (a >= 0xF00000 && a < 0xF00000 + ROM_SIZE) { *v = M->rom[a - 0xF00000]; return 1; }
	return 0;
}

static const char target_xml[] =
	"<?xml version=\"1.0\"?><!DOCTYPE target SYSTEM \"gdb-target.dtd\"><target><architecture>m68k:68000</architecture>"
	"<feature name=\"org.gnu.gdb.m68k.core\">"
	"<reg name=\"d0\" bitsize=\"32\"/><reg name=\"d1\" bitsize=\"32\"/><reg name=\"d2\" bitsize=\"32\"/><reg name=\"d3\" bitsize=\"32\"/>"
	"<reg name=\"d4\" bitsize=\"32\"/><reg name=\"d5\" bitsize=\"32\"/><reg name=\"d6\" bitsize=\"32\"/><reg name=\"d7\" bitsize=\"32\"/>"
	"<reg name=\"a0\" bitsize=\"32\" type=\"data_ptr\"/><reg name=\"a1\" bitsize=\"32\" type=\"data_ptr\"/>"
	"<reg name=\"a2\" bitsize=\"32\" type=\"data_ptr\"/><reg name=\"a3\" bitsize=\"32\" type=\"data_ptr\"/>"
	"<reg name=\"a4\" bitsize=\"32\" type=\"data_ptr\"/><reg name=\"a5\" bitsize=\"32\" type=\"data_ptr\"/>"
	"<reg name=\"fp\" bitsize=\"32\" type=\"data_ptr\"/><reg name=\"sp\" bitsize=\"32\" type=\"data_ptr\"/>"
	"<reg name=\"ps\" bitsize=\"32\"/><reg name=\"pc\" bitsize=\"32\" type=\"code_ptr\"/>"
	"</feature></target>";

static void stop_reply(void)
{
	char b[64];
	gthread = 0;                    /* gdb takes the thread of a stop reply as its register thread */
	snprintf(b, sizeof b, "T05thread:%x;", (unsigned)cur_id());
	put_packet(b);
}

static void thread_list(char *o)
{
	strcpy(o, "m1");                /* thread 1 only while no task is on the CPU */
	int n = 2;
	if (!kernel_up()) return;
	if (cur_task()) n = 1;
	for (int i = 0; i < ntasks(); i++) {
		uint32_t t = task_addr(i);
		if (!M->sram[t + T_STATE]) continue;
		n += sprintf(o + n, "%s%x", n > 1 ? "," : "", (unsigned)rd32(t + T_ID));
	}
}

/* serve gdb while stopped; returns when it says continue / step (or goes away) */
static void serve(void)
{
	static char in[8192], out[8192];
	for (;;) {
		int r = get_packet(in, sizeof in);
		if (r == -2) { close(sock); sock = -1; stopped = 0; return; }
		if (r == 3) { stop_reply(); continue; }
		const char *p = in + 1;
		out[0] = 0;
		switch (in[0]) {
		case '?': stop_reply(); continue;
		case 'g':
			for (int i = 0; i < 18; i++) hex32(out + 8 * i, reg_get(i));
			out[144] = 0;
			break;
		case 'G':
			for (int i = 0; i < 18 && strlen(p) >= 8; i++) { char h[9]; memcpy(h, p, 8); h[8] = 0; const char *q = h; reg_set(i, unhex(&q)); p += 8; }
			strcpy(out, "OK");
			break;
		case 'p': { int rn = (int)unhex(&p); if (rn < 18) { hex32(out, reg_get(rn)); out[8] = 0; } else strcpy(out, "E01"); break; }
		case 'P': { int rn = (int)unhex(&p); p++; uint32_t v = unhex(&p); if (rn < 18) { reg_set(rn, v); strcpy(out, "OK"); } else strcpy(out, "E01"); break; }
		case 'm': {
			uint32_t a = unhex(&p); p++;
			uint32_t n = unhex(&p), i;
			if (n > 2000) n = 2000;
			for (i = 0; i < n; i++) { uint8_t v; if (!mem_byte(a + i, &v)) break; out[2 * i] = hexd[v >> 4]; out[2 * i + 1] = hexd[v & 15]; }
			out[2 * i] = 0;
			if (!i && n) strcpy(out, "E14");
			break;
		}
		case 'M': {
			uint32_t a = unhex(&p); p++;
			uint32_t n = unhex(&p); p++;
			int ok = 1;
			for (uint32_t i = 0; i < n; i++) {
				char h[3] = { p[2 * i], p[2 * i + 1], 0 }; const char *q = h;
				uint32_t aa = (a + i) & 0xFFFFFF;
				if (aa < SRAM_SIZE) M->sram[aa] = (uint8_t)unhex(&q); else ok = 0;
			}
			strcpy(out, ok ? "OK" : "E14");
			break;
		}
		case 'c':
			if (*p) m68k_set_reg(M68K_REG_PC, unhex(&p));
			stopped = 0; step_req = 0;
			resuming = 1; resume_pc = m68k_get_reg(NULL, M68K_REG_PC);
			return;
		case 's': if (*p) m68k_set_reg(M68K_REG_PC, unhex(&p)); stopped = 0; step_req = 1; return;
		case 'Z': case 'z':
			if (in[1] == '0' || in[1] == '1') {
				p = in + 3;
				uint32_t a = unhex(&p);
				if (in[0] == 'Z') { if (nbp < MAX_BP) bps[nbp++] = a; }
				else for (int i = 0; i < nbp; i++) if (bps[i] == a) { bps[i] = bps[--nbp]; break; }
				strcpy(out, "OK");
			}
			break;
		case 'H':
			if (in[1] == 'g') {             /* Hg<id>: -1 / 0 = any (the CPU) */
				p = in + 2;
				gthread = *p == '-' ? 0 : (int32_t)unhex(&p);
			}
			strcpy(out, "OK");
			break;
		case 'T': { int32_t id = (int32_t)unhex(&p); strcpy(out, !kernel_up() || task_by_id(id) ? "OK" : "E01"); break; }
		case 'k': exit(0);
		case 'D': put_packet("OK"); close(sock); sock = -1; stopped = 0; return;
		case 'q':
			if (!strncmp(in, "qSupported", 10)) strcpy(out, "PacketSize=1f00;qXfer:features:read+");
			else if (!strncmp(in, "qXfer:features:read:target.xml:", 31)) {
				p = in + 31;
				uint32_t off = unhex(&p); p++;
				uint32_t len = unhex(&p), total = sizeof target_xml - 1;
				if (off >= total) strcpy(out, "l");
				else {
					uint32_t n = total - off < len ? total - off : len;
					if (n > sizeof out - 2) n = sizeof out - 2;
					out[0] = off + n >= total ? 'l' : 'm';
					memcpy(out + 1, target_xml + off, n);
					out[n + 1] = 0;
				}
			}
			else if (!strcmp(in, "qfThreadInfo")) thread_list(out);
			else if (!strcmp(in, "qsThreadInfo")) strcpy(out, "l");
			else if (!strcmp(in, "qC")) sprintf(out, "QC%x", (unsigned)cur_id());
			else if (!strcmp(in, "qAttached")) strcpy(out, "1");
			else if (!strncmp(in, "qThreadExtraInfo,", 17)) {
				p = in + 17;
				uint32_t t = task_by_id((int32_t)unhex(&p));
				char txt[96] = "kernel";
				if (!t && !cur_task()) strcpy(txt, kernel_up() ? "kernel (idle, on the CPU)" : "boot (on the CPU)");
				if (t) {
					static const char *st[] = { "free", "running", "ready", "waiting", "done" };
					uint8_t s = M->sram[t + T_STATE];
					uint32_t nm = t + task_size() - 32;
					char name[33];
					for (int i = 0; i < 32; i++) name[i] = (char)M->sram[nm + i];
					name[32] = 0;
					snprintf(txt, sizeof txt, "%s, %s%s", name, s < 5 ? st[s] : "?", t == cur_task() ? " (on the CPU)" : "");
				}
				for (int i = 0; txt[i]; i++) { out[2 * i] = hexd[(uint8_t)txt[i] >> 4]; out[2 * i + 1] = hexd[txt[i] & 15]; out[2 * i + 2] = 0; }
			}
			break;
		case 'v':
			if (!strncmp(in, "vMustReplyEmpty", 15)) out[0] = 0;
			break;
		}
		put_packet(out);
	}
}

int gdb_listen(int port)
{
	int ls = socket(AF_INET, SOCK_STREAM, 0);
	int one = 1;
	setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	struct sockaddr_in a = { 0 };
	a.sin_family = AF_INET;
	a.sin_port = htons((uint16_t)port);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (bind(ls, (struct sockaddr *)&a, sizeof a) || listen(ls, 1)) { perror("gdb: listen"); return 1; }
	fprintf(stderr, "gdb: waiting on 127.0.0.1:%d (gdb-multiarch: target remote :%d)\n", port, port);
	sock = accept(ls, 0, 0);
	close(ls);
	if (sock < 0) { perror("gdb: accept"); return 1; }
	setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
	stopped = 1;
	return 0;
}

/* the CPU for 'cycles' with gdb attached: instruction by instruction, breakpoints before each */
int gdb_execute(int cycles)
{
	if (sock < 0) return m68k_execute(cycles);
	int ran = 0, n = 0;   /* n: instructions, for the Ctrl+C poll */
	while (ran < cycles) {
		if (stopped) { serve(); if (sock < 0) return ran + m68k_execute(cycles - ran); }
		uint32_t pc = m68k_get_reg(NULL, M68K_REG_PC);
		if (!step_req) {
			int hit = 0;
			for (int i = 0; i < nbp; i++) if (bps[i] == pc) hit = 1;
			if (hit && !(resuming && pc == resume_pc)) { stopped = 1; stop_reply(); continue; }
		}
		ran += m68k_execute(1);
		resuming = 0;
		n++;
		if (step_req) { step_req = 0; stopped = 1; stop_reply(); continue; }
		if (!(n & 1023)) {               /* Ctrl+C from gdb */
			int c = get_char(0);
			if (c == 3) { stopped = 1; stop_reply(); }
			else if (c == -2) { close(sock); sock = -1; }
		}
	}
	return ran;
}

int gdb_attached(void) { return sock >= 0; }

/* the machine stops (EOT, the frames are over): gdb hears that the program exited */
void gdb_finish(void)
{
	if (sock < 0) return;
	put_packet("W00");
	close(sock);
	sock = -1;
}
