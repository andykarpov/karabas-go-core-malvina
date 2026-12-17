/* О19 o19llm: Malvina Code's model (apps/mcode/llm.c) gives the same bytes on the host and on the 68000 (the emulator):
 * the token ids of a few questions, greedy and sampled answers, as text. The model: a tiny one (tests/o19llm/tiny.mvl,
 * 45 K parameters, barely trained: the answers are nonsense, the arithmetic is the real one), linked in (blob.S).
 * No libc output on the target: the text goes to SYS.DEBUG. */
#include <stdint.h>
#include <string.h>
#include "llm.h"
#ifdef HOST
#include <stdio.h>
static void out(char c) { putchar(c); }
#else
static void out(char c) { *(volatile unsigned char *)0xE00019 = (unsigned char)c; }
#endif
extern const uint8_t llm_blob[], llm_blob_end[];

static void puts_(const char *s) { while (*s) out(*s++); }
static void num(long v)
{
	char b[12];
	int n = 0;
	if (v < 0) { out('-'); v = -v; }
	do b[n++] = (char)('0' + v % 10); while ((v /= 10) && n < 11);
	while (n) out(b[--n]);
}

static const char *Q[] = {
	"\x01привет",
	"\x01What is the blitter?",
	"\x01почини баг, пожалуйста!!",
	"\x01 two  spaces, digits 1234, ёЁ, «кавычки» — and ∞ ☃ (not in the font)",
};

#ifdef SPEED
/* run_soc.sh llm: the real model (sdk/llm/code.mvl) on TG68K, SPEED steps; "us" lines: the microseconds of a step
 * (the machine's SYS.US; not on the host), the rest = the host */
#ifndef HOST
#include "mv/hw.h"
#endif
int main(void)
{
	static llm_t m;
	int e = llm_init(&m, llm_blob, (long)(llm_blob_end - llm_blob));
	puts_("init "); num(e); out('\n');
	if (e) return 1;
	uint16_t ids[16];
	int n = llm_encode(&m, "\x01привет", ids, 16), tok = ids[0];
	llm_reset(&m);
	for (int i = 0; i < SPEED; i++) {
#ifndef HOST
		uint32_t t0 = SYS_US;
#endif
		llm_step(&m, tok);
#ifndef HOST
		uint32_t t1 = SYS_US;
		puts_("us "); num((long)(t1 - t0)); out('\n');
#endif
		tok = i + 1 < n ? ids[i + 1] : llm_pick(&m, 0, 1, 0);
		puts_("step "); num(i); puts_(" next "); num(tok); out('\n');
	}
	puts_("END\n");
	return 0;
}
#else
int main(void)
{
	static llm_t m;
	int e = llm_init(&m, llm_blob, (long)(llm_blob_end - llm_blob));
	puts_("init "); num(e); out('\n');
	if (e) return 1;
	uint16_t ids[200];
	uint32_t h = 2166136261u;
	for (unsigned k = 0; k < sizeof Q / sizeof Q[0]; k++) {
		int n = llm_encode(&m, Q[k], ids, 200);
		puts_("q"); num(k); out(':');
		for (int i = 0; i < n; i++) { out(' '); num(ids[i]); }
		out('\n');
		for (int pass = 0; pass < 2; pass++) {
			uint32_t rng = 19 + k;
			llm_reset(&m);
			for (int i = 0; i < n; i++) llm_step(&m, ids[i]);
			puts_(pass ? " sampled:" : " greedy:");
			for (int t = 0; t < 24 && m.pos < m.ctx; t++) {
				for (int i = 0; i < m.vocab; i++) h = (h ^ (uint32_t)m.logit[i]) * 16777619u;
				int id = llm_pick(&m, pass ? 205 : 0, 20, &rng);
				int len;
				const char *p = llm_piece(&m, id, &len);
				out(' '); num(id); out('=');
				for (int i = 0; i < len; i++) out((unsigned char)p[i] < 0x20 ? '^' : p[i]);
				llm_step(&m, id);
			}
			out('\n');
		}
	}
	puts_("logits hash "); num((long)(h & 0x7FFFFFFF)); out('\n');
	llm_free(&m);
	puts_("END\n");
	return 0;
}
#endif
