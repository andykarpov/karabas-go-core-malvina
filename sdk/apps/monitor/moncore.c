/* Malvina OS: the core of «Системный монитор» (moncore.h); no OS calls, no allocation. */
#include <string.h>
#include "moncore.h"

void mon_init(struct mon *m)
{
	memset(m, 0, sizeof *m);
}

static int32_t share10(uint64_t part, uint64_t whole)   /* tenths of a per cent, at most 1000 */
{
	if (!whole) return 0;
	uint64_t v = (part * 1000 + whole / 2) / whole;
	return v > 1000 ? 1000 : (int32_t)v;
}

static void hist_push(int16_t *h, int32_t n, int16_t v)
{
	if (n == MON_HIST) memmove(h, h + 1, (MON_HIST - 1) * sizeof *h);
	h[n == MON_HIST ? MON_HIST - 1 : n] = v;
}

int mon_sample(struct mon *m, const struct mon_task *t, int32_t n, uint64_t now_us, uint32_t sram_used, uint32_t sram_total)
{
	memcpy(m->prev, m->t, (size_t)m->nt * sizeof *m->t);
	m->np = m->nt;
	m->prev_us = m->at_us;
	int32_t k = 0;
	for (int32_t i = 0; i < n && k < MON_TASKS; i++)
		if (t[i].state != MON_DONE) m->t[k++] = t[i];
	m->nt = k;
	m->at_us = now_us;
	uint64_t iv = m->np && now_us > m->prev_us ? now_us - m->prev_us : 0, sum = 0;
	for (int32_t i = 0; i < m->nt; i++) {
		m->cpu10[i] = 0;
		for (int32_t j = 0; j < m->np && iv; j++)
			if (m->prev[j].id == m->t[i].id) {          /* the same task (an id is not reused at once) */
				uint64_t d = m->t[i].cpu_us > m->prev[j].cpu_us ? m->t[i].cpu_us - m->prev[j].cpu_us : 0;
				m->cpu10[i] = share10(d, iv);
				sum += d;
				break;
			}
	}
	m->total10 = share10(sum, iv);
	/* the processes: in the order their first tasks come */
	m->npr = 0;
	for (int32_t i = 0; i < m->nt; i++) {
		const struct mon_task *a = &m->t[i];
		struct mon_proc *p = 0;
		for (int32_t j = 0; j < m->npr; j++) if (m->p[j].pid == a->process) { p = &m->p[j]; break; }
		if (!p) {
			p = &m->p[m->npr++];
			memset(p, 0, sizeof *p);
			p->pid = a->process;
			p->name = a->name;
			p->sys = a->flags & MON_F_SYSTEM;
		}
		if (a->id == a->process) { p->name = a->name; p->sys = a->flags & MON_F_SYSTEM; }   /* its first task names it */
		p->ntasks++;
		p->cpu10 += m->cpu10[i];
		p->mem += a->mem;
		p->vram += a->vram;
	}
	for (int32_t j = 0; j < m->npr; j++) if (m->p[j].cpu10 > 1000) m->p[j].cpu10 = 1000;
	if (iv) {                               /* the first sample has no interval: no point */
		hist_push(m->hist_cpu, m->nhist, (int16_t)m->total10);
		hist_push(m->hist_mem, m->nhist, (int16_t)share10(sram_used, sram_total));
		if (m->nhist < MON_HIST) m->nhist++;
	}
	return iv != 0;
}

static int s_key, s_down;
static int ncmp(const char *a, const char *b)   /* by the name, ASCII letters without case */
{
	for (;; a++, b++) {
		int x = (unsigned char)*a, y = (unsigned char)*b;
		if (x >= 'A' && x <= 'Z') x += 32;
		if (y >= 'A' && y <= 'Z') y += 32;
		if (x != y || !x) return x - y;
	}
}
static int pcmp(const struct mon_proc *a, const struct mon_proc *b)
{
	int64_t d = 0;
	switch (s_key) {
	case MON_K_NAME: d = ncmp(a->shown ? a->shown : a->name, b->shown ? b->shown : b->name); break;
	case MON_K_CPU: d = a->cpu10 - b->cpu10; break;
	case MON_K_MEM: d = (int64_t)a->mem - b->mem; break;
	case MON_K_VRAM: d = (int64_t)a->vram - b->vram; break;
	case MON_K_TASKS: d = a->ntasks - b->ntasks; break;
	case MON_K_PID: d = a->pid - b->pid; break;
	}
	if (s_down) d = -d;
	if (!d) d = a->pid - b->pid;            /* ties: by the id, up */
	return d > 0 ? 1 : -(d < 0);
}
void mon_sort(struct mon *m, int key, int down)
{
	s_key = key;
	s_down = down;
	for (int32_t i = 1; i < m->npr; i++) {          /* few: insertion */
		struct mon_proc v = m->p[i];
		int32_t j = i;
		while (j > 0 && pcmp(&m->p[j - 1], &v) > 0) { m->p[j] = m->p[j - 1]; j--; }
		m->p[j] = v;
	}
}

int32_t mon_rows(const struct mon *m, int tasks, int sys, struct mon_row *r, int32_t max)
{
	int32_t n = 0;
	for (int32_t j = 0; j < m->npr && n < max; j++) {
		const struct mon_proc *p = &m->p[j];
		if (p->sys && !sys) continue;
		struct mon_row *w = &r[n++];
		memset(w, 0, sizeof *w);
		w->id = w->pid = p->pid;
		w->sys = p->sys;
		w->cpu10 = p->cpu10;
		w->ntasks = p->ntasks;
		w->mem = p->mem;
		w->vram = p->vram;
		w->name = p->shown ? p->shown : p->name;
		if (!tasks) continue;
		for (int32_t i = 0; i < m->nt && n < max; i++) {     /* the sample is by id: its tasks in that order */
			const struct mon_task *a = &m->t[i];
			if (a->process != p->pid) continue;
			w = &r[n++];
			memset(w, 0, sizeof *w);
			w->id = a->id;
			w->pid = p->pid;
			w->task = 1;
			w->sys = a->flags & MON_F_SYSTEM;
			w->state = a->state;
			w->cpu10 = m->cpu10[i];
			w->mem = a->mem;
			w->vram = a->vram;
			w->stack_size = a->stack_size;
			w->stack_used = a->stack_used;
			w->name = a->name;
		}
	}
	return n;
}

int32_t mon_find(const struct mon_row *r, int32_t n, int32_t id, int task)
{
	for (int32_t i = 0; i < n; i++) if (r[i].id == id && r[i].task == task) return i;
	return -1;
}

const struct mon_proc *mon_proc_of(const struct mon *m, int32_t pid)
{
	for (int32_t j = 0; j < m->npr; j++) if (m->p[j].pid == pid) return &m->p[j];
	return 0;
}

void mon_vram_parts(const struct mon *m, uint32_t used, uint32_t part[3])
{
	uint64_t wm = 0, prog = 0;
	for (int32_t j = 0; j < m->npr; j++) {
		if (m->p[j].sys && !strcmp(m->p[j].name, "wm")) wm += m->p[j].vram;
		else prog += m->p[j].vram;
	}
	if (wm > used) wm = used;
	if (prog > used - wm) prog = used - wm;
	part[0] = (uint32_t)wm;
	part[1] = (uint32_t)prog;
	part[2] = used - (uint32_t)wm - (uint32_t)prog;
}

static int put_u(char *b, uint32_t n, uint32_t v)       /* decimal; its length */
{
	char t[12];
	int k = 0;
	do t[k++] = (char)('0' + v % 10); while ((v /= 10) && k < 11);
	int i = 0;
	for (; i < k && (uint32_t)i + 1 < n; i++) b[i] = t[k - 1 - i];
	b[i < (int)n ? i : (int)n - 1] = 0;
	return i;
}
static void put_fix(char *b, uint32_t n, uint64_t tenths, char dec, const char *unit)   /* "2,8 MB" */
{
	int k = put_u(b, n, (uint32_t)(tenths / 10));
	if ((uint32_t)k + 3 < n) { b[k++] = dec; b[k++] = (char)('0' + tenths % 10); b[k] = 0; }
	if (unit && (uint32_t)k + 1 + strlen(unit) < n) { b[k++] = ' '; strcpy(b + k, unit); }
}
void mon_size(char *b, uint32_t n, uint64_t bytes, char dec, const char *kb, const char *mb, const char *gb)
{
	if (!n) return;
	if (!bytes) { strncpy(b, "\xE2\x80\x94", n); b[n - 1] = 0; return; }     /* — */
	if (bytes < 1024 * 1024) {                      /* whole KB, at least 1 */
		uint32_t k = (uint32_t)((bytes + 1023) / 1024);
		int l = put_u(b, n, k);
		if ((uint32_t)l + 1 + strlen(kb) < n) { b[l++] = ' '; strcpy(b + l, kb); }
		return;
	}
	if (bytes < (uint64_t)1024 * 1024 * 1024) put_fix(b, n, (bytes * 10 + 512 * 1024) / (1024 * 1024), dec, mb);
	else put_fix(b, n, (bytes * 10 + 512 * 1024 * 1024) / ((uint64_t)1024 * 1024 * 1024), dec, gb);
}
void mon_pct(char *b, uint32_t n, int32_t tenths, char dec)
{
	if (!n) return;
	if (tenths <= 0) { strncpy(b, "0", n); b[n - 1] = 0; return; }
	put_fix(b, n, (uint64_t)tenths, dec, "%");
}
