/* Malvina Code (О19): the answers of its own little model (llm.c), one token a call so the spinner turns and Esc
 * stops it between tokens. The model file is loaded at the first question (~540 KB: a second or two from the disk). */
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "llm.h"
#include "mcode.h"

#define QTOK 48                         /* tokens of the question at most (its start) */

static llm_t L;
static uint8_t *file;
static int loaded, nq, fed, gen, done, temp_q8 = 205, topk = 20;
static uint16_t q[QTOK + 2];
static uint32_t rng;
static char text[MC_RMAX];              /* the answer: tag bytes 2-7 + text */
static int ntext;

int mc_local_load(const char *path)
{
	if (loaded) return 0;
	int fd = open(path, O_RDONLY);         /* read() in big pieces: stdio's would be 1 KB each */
	if (fd < 0) return -1;
	long n = (long)lseek(fd, 0, SEEK_END), got = 0;
	lseek(fd, 0, SEEK_SET);
	file = n > 0 ? malloc((size_t)n) : 0;
	if (!file) { close(fd); return -3; }
	while (got < n) {
		ssize_t k = read(fd, file + got, (size_t)(n - got > 65536 ? 65536 : n - got));
		if (k <= 0) break;
		got += k;
	}
	close(fd);
	int e = got == n ? llm_init(&L, file, n) : -2;
	if (e) { llm_free(&L); free(file); file = 0; return e == -3 ? -3 : -2; }
	loaded = 1;
	return 0;
}

int mc_local_ready(void) { return loaded; }
long mc_local_params(void)
{
	long D = L.dim, F = L.hidden;
	return L.layers * (4 * D * D + 3 * D * F + 2 * D) + (long)L.vocab * D + D;
}

void mc_local_begin(const char *question, uint32_t seed, int t_q8)
{
	char b[MC_QMAX + 2];
	b[0] = LLM_TAG_Q;
	strncpy(b + 1, question, sizeof b - 2);
	b[sizeof b - 1] = 0;
	nq = llm_encode(&L, b, q, QTOK + 1);
	llm_reset(&L);
	fed = gen = done = ntext = 0;
	rng = seed ? seed : 1;
	temp_q8 = t_q8;
}

/* one token; 1 when the answer is complete */
int mc_local_step(void)
{
	if (done) return 1;
	if (fed < nq) { llm_step(&L, q[fed++]); return 0; }
	if (!gen) {                             /* the first: a tag (say, a tool, ...) */
		for (int i = 0; i < L.vocab; i++) if (i < 2 || i > 7) L.logit[i] = -0x3FFFFFFF;
	} else L.logit[LLM_TAG_Q] = -0x3FFFFFFF;
	int t = llm_pick(&L, temp_q8, topk, &rng);
	gen++;
	int n;
	const char *p = llm_piece(&L, t, &n);
	if (t == LLM_TAG_END) { done = 1; return 1; }
	if (ntext + n >= (int)sizeof text - 1 || L.pos >= L.ctx) {   /* out of room: the unfinished line dropped */
		int k = ntext;
		while (k > 0 && !(text[k - 1] >= 2 && text[k - 1] <= 7) && text[k - 1] != '\n') k--;
		if (k > 1) ntext = k - 1;               /* (the only line: kept as it is) */
		done = 1;
		return 1;
	}
	memcpy(text + ntext, p, (size_t)n);
	ntext += n;
	llm_step(&L, t);
	return 0;
}

int mc_local_tokens(void) { return gen; }
const char *mc_local_text(int *n) { *n = ntext; return text; }

/* the answer as the server's reply: a line a tag, a SAY split at its new lines */
void mc_local_reply(struct mc_reply *r)
{
	memset(r, 0, sizeof *r);
	int kind = -1, len = 0;
	for (int i = 0; i <= ntext; i++) {
		int c = i < ntext ? (unsigned char)text[i] : 0;
		if (c == 0 || (c >= 2 && c <= 7) || (c == '\n' && kind == MC_SAY)) {
			if (kind >= 0 && r->n < MC_RLINES) {
				char *s = r->line[r->n].text;
				s[len] = 0;
				if (len || kind != MC_SAY) { r->line[r->n].kind = (char)kind; r->n++; }
			}
			len = 0;
			if (c >= 2 && c <= 7) kind = c - 2;
			else if (c == '\n') kind = MC_SAY;
			continue;
		}
		if (kind < 0 || r->n >= MC_RLINES) continue;
		if (len < (int)sizeof r->line[0].text - 1 && (c >= 0x20 || c == '\t')) r->line[r->n].text[len++] = (char)c;
	}
}
