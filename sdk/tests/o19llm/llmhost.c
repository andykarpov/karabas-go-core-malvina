/* О19: the host side of Malvina Code's model (sdk/apps/mcode/llm.c built with LLM_CHECK: every accumulator is
 * checked against int64).
 *   llmhost MODEL ask "question" [temp_q8 seed]        an answer as Malvina Code makes it (apps/mcode/local.c: the
 *                                                       question's start, a tag first; tags shown as | [tool] [res] ...)
 *   llmhost MODEL enc "text"                           token ids
 *   llmhost MODEL eval CORPUS N                        teacher-forced loss / top-1 of the int model on N samples
 *   llmhost MODEL bench                                 the MACs of one token at the full context */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "llm.h"
#include "mcode.h"

static uint8_t *slurp(const char *path, long *n)
{
	FILE *f = fopen(path, "rb");
	if (!f) { perror(path); exit(1); }
	fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
	uint8_t *b = malloc((size_t)*n + 1);
	if (fread(b, 1, (size_t)*n, f) != (size_t)*n) { perror(path); exit(1); }
	fclose(f);
	b[*n] = 0;
	return b;
}

static void show(const llm_t *m, int id)
{
	static const char *tag[] = { "", "<q>", " | ", " [tool] ", " [res] ", " [-] ", " [+] ", " [note] ", "" };
	if (id >= 1 && id <= 8) { fputs(tag[id], stdout); return; }
	int n;
	const char *p = llm_piece(m, id, &n);
	fwrite(p, 1, (size_t)n, stdout);
}

int main(int argc, char **argv)
{
	if (argc < 3) { fprintf(stderr, "usage: llmhost MODEL ask|enc|eval|bench ...\n"); return 2; }
	long n;
	uint8_t *d = slurp(argv[1], &n);
	llm_t m;
	int e = llm_init(&m, d, n);
	if (e) { fprintf(stderr, "llm_init: %d\n", e); llm_free(&m); free(d); return 1; }
	uint16_t ids[512];
	if (!strcmp(argv[2], "enc") && argc > 3) {
		int k = llm_encode(&m, argv[3], ids, 512);
		for (int i = 0; i < k; i++) printf("%d%c", ids[i], i + 1 < k ? ' ' : '\n');
	} else if (!strcmp(argv[2], "ask") && argc > 3) {
		int temp = argc > 4 ? atoi(argv[4]) : 0;
		uint32_t seed = argc > 5 ? (uint32_t)strtoul(argv[5], 0, 0) : 1;
		if (mc_local_load(argv[1])) { fprintf(stderr, "mc_local_load failed\n"); return 1; }
		mc_local_begin(argv[3], seed, temp);
		while (!mc_local_step()) ;
		int n;
		const char *t = mc_local_text(&n);
		for (int i = 0; i < n; i++) {
			if (t[i] >= 2 && t[i] <= 8) show(&m, t[i]);
			else putchar(t[i]);
		}
		printf("  (%d tokens)\n", mc_local_tokens());
	} else if (!strcmp(argv[2], "eval") && argc > 4) {
		long cn;
		char *c = (char *)slurp(argv[3], &cn);
		int want = atoi(argv[4]), done = 0;
		double nll = 0; long tok = 0, hit = 0;
		for (char *s = c; *s && done < want; ) {
			char *end = strstr(s, "\x08\n");
			if (!end) break;
			end[1] = 0;
			int k = llm_encode(&m, s, ids, 512);
			s = end + 2;
			if (k > m.ctx) continue;
			int a = 1;
			while (a < k && !(ids[a] >= 2 && ids[a] <= 8)) a++;
			llm_reset(&m);
			for (int i = 0; i + 1 < k; i++) {
				llm_step(&m, ids[i]);
				if (i + 1 < a) continue;
				double mx = -1e30, z = 0;
				int best = 1;
				for (int v = 1; v < m.vocab; v++) if (m.logit[v] / 256.0 > mx) { mx = m.logit[v] / 256.0; best = v; }
				for (int v = 1; v < m.vocab; v++) z += exp(m.logit[v] / 256.0 - mx);
				nll += -(m.logit[ids[i + 1]] / 256.0 - mx - log(z));
				hit += best == ids[i + 1];
				tok++;
			}
			done++;
		}
		printf("samples %d tokens %ld loss %.4f top1 %.4f\n", done, tok, nll / tok, (double)hit / tok);
		free(c);
	} else if (!strcmp(argv[2], "bench")) {
		long D = m.dim, F = m.hidden, L = m.layers;
		long mac = L * (4 * D * D + 3 * D * F + 2 * (long)m.ctx * D) + (long)m.vocab * D;
		printf("dim %ld layers %ld hidden %ld vocab %d ctx %d: %ld MAC per token at the full context, %ld at 64\n",
		       D, L, F, m.vocab, m.ctx, mac, mac - L * 2 * (long)(m.ctx - 64) * D);
	}
	llm_free(&m);
	free(d);
	return 0;
}
