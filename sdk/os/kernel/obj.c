/* Malvina OS kernel (О1.4): message ports, semaphores, timers, video memory, the wall clock.
 * Kernel objects belong to the task that created them and go when it ends (k_obj_task_end).
 * Handles given by tasks are checked against the kernel's lists: a stale or wrong pointer is
 * MV_EINVAL (or NULL), never a crash of the kernel. */
#include "kernel.h"
#include "mv/hw.h"

/* ---------------------------------------------------------------- ports and messages */
struct k_port {
	struct k_port *next;            /* every port */
	mv_tid_t owner;
	uint32_t mask;                  /* the owner's signal bit for "a message came" */
	struct mv_msg *head, *tail;
	char name[32];                  /* "" = private */
};
static struct k_port *ports;

static struct k_port *port_ok(const void *p)
{
	for (struct k_port *q = ports; q; q = q->next)
		if (q == p) return q;
	return 0;
}

static int same_name(const char *a, const char *b)
{
	int i;
	for (i = 0; i < 31 && a[i] && a[i] == b[i]; i++) ;
	return i == 31 || a[i] == b[i];
}

static void put(struct k_port *p, struct mv_msg *m)
{
	m->next = 0;
	if (p->tail) p->tail->next = m; else p->head = m;
	p->tail = m;
	struct k_task *o = k_find(p->owner);
	if (o) k_signal_task(o, p->mask);
}

static void port_free(struct k_port *p)
{
	for (struct k_port **q = &ports; *q; q = &(*q)->next)
		if (*q == p) { *q = p->next; break; }
	for (struct mv_msg *m = p->head, *n; m; m = n) {   /* back to their reply ports */
		n = m->next;
		struct k_port *r = port_ok(m->reply);
		if (r) put(r, m);
	}
	struct k_task *o = k_find(p->owner);
	if (o) o->sig_alloc &= ~p->mask;
	k_free(p);
}

static int32_t c_port_create(uint32_t *a, struct k_task *c)
{
	const char *name = (const char *)a[0];
	if (name && name[0])
		for (struct k_port *q = ports; q; q = q->next)
			if (q->name[0] && same_name(q->name, name)) return 0;
	int32_t bit = k_sig_alloc(c);
	if (bit < 0) return 0;
	struct k_port *p = k_alloc(sizeof *p, MV_MEM_CLEAR, c->id);
	if (!p) { c->sig_alloc &= ~(1u << bit); return 0; }
	p->owner = c->id;
	p->mask = 1u << bit;
	for (int i = 0; name && name[i] && i < 31; i++) p->name[i] = name[i];
	p->next = ports;
	ports = p;
	return (int32_t)p;
}

static int32_t c_port_delete(uint32_t *a, struct k_task *c)
{
	struct k_port *p = port_ok((void *)a[0]);
	if (!p) return MV_EINVAL;
	if (p->owner != c->id) return MV_EPERM;
	port_free(p);
	return 0;
}

static int32_t c_port_find(uint32_t *a, struct k_task *c)
{
	(void)c;
	const char *name = (const char *)a[0];
	if (!name || !name[0]) return 0;
	for (struct k_port *q = ports; q; q = q->next)
		if (q->name[0] && same_name(q->name, name)) return (int32_t)q;
	return 0;
}

static int32_t c_port_signal(uint32_t *a, struct k_task *c)
{
	(void)c;
	struct k_port *p = port_ok((void *)a[0]);
	return p ? (int32_t)p->mask : 0;
}

static int32_t c_msg_put(uint32_t *a, struct k_task *c)
{
	struct k_port *p = port_ok((void *)a[0]);
	struct mv_msg *m = (struct mv_msg *)a[1];
	if (!p || !m) return MV_EINVAL;
	m->sender = c->id;
	put(p, m);
	return 0;
}

static int32_t c_msg_get(uint32_t *a, struct k_task *c)
{
	(void)c;
	struct k_port *p = port_ok((void *)a[0]);
	if (!p || !p->head) return 0;
	struct mv_msg *m = p->head;
	p->head = m->next;
	if (!p->head) p->tail = 0;
	m->next = 0;
	return (int32_t)m;
}

/* Б1.2: is m still waiting in p (not taken)? fs's mv_dir_watch sends a folder's next message only when not:
 * at most one unread a port. Called inside mv_forbid (the lists do not change meanwhile). */
int __mv_msg_queued(const void *port, const struct mv_msg *m)
{
	struct k_port *p = port_ok(port);
	if (!p || !m) return 0;
	for (struct mv_msg *q = p->head; q; q = q->next) if (q == m) return 1;
	return 0;
}

static int32_t c_msg_reply(uint32_t *a, struct k_task *c)
{
	(void)c;
	struct mv_msg *m = (struct mv_msg *)a[0];
	if (!m) return MV_EINVAL;
	struct k_port *r = port_ok(m->reply);
	if (r) put(r, m);
	return 0;
}

/* ---------------------------------------------------------------- semaphores */
struct k_sem {
	struct k_sem *next;             /* every semaphore */
	mv_tid_t creator;
	mv_tid_t holder;                /* 0: free */
	int32_t count;                  /* nested obtains of the holder */
	struct k_task *waiters;         /* by priority, linked through k_task.next */
};
static struct k_sem *sems;

static struct k_sem *sem_ok(const void *s)
{
	for (struct k_sem *q = sems; q; q = q->next)
		if (q == s) return q;
	return 0;
}

static struct k_sem *sem_of_waiter(struct k_task *t)
{
	for (struct k_sem *q = sems; q; q = q->next)
		if (q == t->wait_obj) return q;
	return 0;
}

static void sem_handover(struct k_sem *s)   /* the holder let go: the first waiter takes it */
{
	uint16_t l = k_lock();
	struct k_task *w = s->waiters;
	if (w) {
		s->waiters = w->next;
		s->holder = w->id;
		s->count = 1;
		k_unblock(w, 0);
	} else {
		s->holder = 0;
		s->count = 0;
	}
	k_unlock(l);
}

static void sem_free(struct k_sem *s)
{
	for (struct k_sem **q = &sems; *q; q = &(*q)->next)
		if (*q == s) { *q = s->next; break; }
	while (s->waiters) {
		struct k_task *w = s->waiters;
		s->waiters = w->next;
		k_unblock(w, MV_EINVAL);
	}
	k_free(s);
}

static int32_t c_sem_create(uint32_t *a, struct k_task *c)
{
	(void)a;
	struct k_sem *s = k_alloc(sizeof *s, MV_MEM_CLEAR, c->id);
	if (!s) return 0;
	s->creator = c->id;
	s->next = sems;
	sems = s;
	return (int32_t)s;
}

static int32_t c_sem_delete(uint32_t *a, struct k_task *c)
{
	struct k_sem *s = sem_ok((void *)a[0]);
	if (!s) return MV_EINVAL;
	if (s->creator != c->id) return MV_EPERM;
	sem_free(s);
	return 0;
}

static int32_t sem_take(struct k_sem *s, struct k_task *c)
{
	if (!s->holder) { s->holder = c->id; s->count = 1; return 0; }
	if (s->holder == c->id) { s->count++; return 0; }
	return MV_EBUSY;
}

static int32_t c_sem_obtain(uint32_t *a, struct k_task *c)   /* (s, timeout_us) */
{
	struct k_sem *s = sem_ok((void *)a[0]);
	if (!s) return MV_EINVAL;
	uint16_t l = k_lock();
	int32_t r = sem_take(s, c);
	if (r == 0 || !a[1]) { k_unlock(l); return r ? MV_ETIMEDOUT : 0; }
	struct k_task **p = &s->waiters;
	while (*p && (*p)->priority >= c->priority) p = &(*p)->next;
	c->next = *p;
	*p = c;
	r = k_block(c, a[1], MV_ETIMEDOUT, s);    /* still masked while it joins the waiters */
	k_unlock(l);
	return r;
}

static int32_t c_sem_try(uint32_t *a, struct k_task *c)
{
	struct k_sem *s = sem_ok((void *)a[0]);
	if (!s) return MV_EINVAL;
	uint16_t l = k_lock();
	int32_t r = sem_take(s, c);
	k_unlock(l);
	return r;
}

static int32_t c_sem_release(uint32_t *a, struct k_task *c)
{
	struct k_sem *s = sem_ok((void *)a[0]);
	if (!s) return MV_EINVAL;
	if (s->holder != c->id) return MV_EPERM;
	if (--s->count > 0) return 0;
	sem_handover(s);
	return 0;
}

/* ---------------------------------------------------------------- timers */
#define K_TIMERS 64
struct k_timer {
	struct k_timer *next;           /* the running ones, by due time */
	int32_t id;                     /* slot | generation << 8; 0 = free */
	mv_tid_t owner;
	uint64_t due;
	uint32_t period, mask;
};
static struct k_timer timers[K_TIMERS], *running;

static void timer_insert(struct k_timer *t)
{
	struct k_timer **p = &running;
	while (*p && (*p)->due <= t->due) p = &(*p)->next;
	t->next = *p;
	*p = t;
}

static void timer_remove(struct k_timer *t)
{
	for (struct k_timer **p = &running; *p; p = &(*p)->next)
		if (*p == t) { *p = t->next; break; }
	t->id = 0;
}

void k_obj_tick(uint64_t now)
{
	while (running && running->due <= now) {
		struct k_timer *t = running;
		running = t->next;
		struct k_task *o = k_find(t->owner);
		if (o) k_signal_task(o, t->mask);
		if (t->period && o) {
			t->due += t->period;
			if (t->due <= now) t->due = now + t->period;   /* fell behind: no burst of signals */
			timer_insert(t);
		} else {
			t->id = 0;
		}
	}
}

static int32_t c_timer_start(uint32_t *a, struct k_task *c)  /* (us, repeat_us, mask) */
{
	int i;
	for (i = 0; i < K_TIMERS && timers[i].id; i++) ;
	if (i == K_TIMERS) return MV_EBUSY;
	struct k_timer *t = &timers[i];
	static uint32_t gen[K_TIMERS];
	if (++gen[i] > 0x7FFFFF) gen[i] = 1;
	uint16_t l = k_lock();
	t->id = (int32_t)(gen[i] << 8 | (uint32_t)i);
	t->owner = c->id;
	t->period = a[1];
	t->mask = a[2] ? a[2] : MV_SIG_TIMER;
	t->due = k_time() + a[0];
	timer_insert(t);
	k_unlock(l);
	return t->id;
}

static int32_t c_timer_stop(uint32_t *a, struct k_task *c)
{
	int32_t id = (int32_t)a[0];
	if (id <= 0 || (id & 0xFF) >= K_TIMERS) return MV_EINVAL;
	struct k_timer *t = &timers[id & 0xFF];
	if (t->id != id) return MV_EINVAL;
	if (t->owner != c->id) return MV_EPERM;
	uint16_t l = k_lock();
	timer_remove(t);
	k_unlock(l);
	return 0;
}

/* ---------------------------------------------------------------- video memory */
#define VRAM_SIZE  0x2000000u
#define VRAM_BANK  0x400000u
#define K_VBLOCKS  512
#define K_VSPARE   64                   /* О61: the last blocks of the table are the system's (init, fs, wm, snd): a program with hundreds of surfaces leaves the menus and the Dock */
struct vblk { uint32_t addr, size; mv_tid_t owner; };
static struct vblk vb[K_VBLOCKS];       /* by address */
static int nvb;
/* О4: a block freed (or its owner gone) while the blitter runs may be the one it writes: it stays taken
 * (owner VDEAD) until the blitter is idle, so no new owner sees the old operation land in it */
#define VDEAD ((mv_tid_t)-1)
/* О8: the boot ROM's boot screen (include/mv/hw.h MV_BOOT_PIC): taken from the start, nobody's until wm takes it
 * (K_BOOTPIC); mkmvx.py sets MVX_F_BOOTPIC by this symbol: the loader leaves the screen shown */
#define VBOOT ((mv_tid_t)-2)
__attribute__((used)) const int __mvx_bootpic = 1;
static void vremove(int i);
static void vpurge(void)
{
	if (BLT_STATUS & 1) return;
	for (int i = nvb - 1; i >= 0; i--)
		if (vb[i].owner == VDEAD) vremove(i);
}
static void vdrop(int i)
{
	if (BLT_STATUS & 1) vb[i].owner = VDEAD;
	else vremove(i);
}

static int32_t c_valloc(uint32_t *a, struct k_task *c)       /* (size, flags) */
{
	uint32_t size = (a[0] + 31) & ~31u;
	if (!size || size > VRAM_SIZE) return -1;
	if ((a[1] & MV_VRAM_SURFACE) && size > VRAM_BANK) return -1;
	vpurge();
	if (nvb >= K_VBLOCKS - K_VSPARE) {      /* a thread of wm counts as wm: its process's first task tells */
		struct k_task *p = k_find(c->process);
		if (nvb == K_VBLOCKS || !p || !(p->flags & K_TF_SYSTEM)) return -1;
	}
	if (a[1] & MV_VRAM_SHARED) {    /* the system's, never freed: from the top, out of the windows' way */
		for (int i = nvb; i >= 0; i--) {
			uint32_t lo = i ? vb[i - 1].addr + vb[i - 1].size : 0, hi = i < nvb ? vb[i].addr : VRAM_SIZE;
			if (hi - lo < size) continue;
			uint32_t x = hi - size;
			if ((a[1] & MV_VRAM_SURFACE) && x / VRAM_BANK != (hi - 1) / VRAM_BANK) {
				uint32_t b = (hi - 1) / VRAM_BANK * VRAM_BANK;   /* the bank below the top one */
				if (b < lo + size) continue;
				x = b - size;
			}
			for (int j = nvb; j > i; j--) vb[j] = vb[j - 1];
			vb[i] = (struct vblk){ x, size, 0 };
			nvb++;
			return (int32_t)x;
		}
		return -1;
	}
	uint32_t start = 0;
	for (int i = 0; i <= nvb; i++) {
		uint32_t end = i < nvb ? vb[i].addr : VRAM_SIZE;
		uint32_t x = start;
		if ((a[1] & MV_VRAM_SURFACE) && x / VRAM_BANK != (x + size - 1) / VRAM_BANK)
			x = (x / VRAM_BANK + 1) * VRAM_BANK;      /* a surface stays in one 4 MB bank */
		if (x + size <= end) {
			for (int j = nvb; j > i; j--) vb[j] = vb[j - 1];
			vb[i].addr = x;
			vb[i].size = size;
			vb[i].owner = (a[1] & MV_VRAM_PROCESS) ? c->process : c->id;   /* correction 66 */
			nvb++;
			return (int32_t)x;
		}
		if (i < nvb) start = vb[i].addr + vb[i].size;
	}
	return -1;
}

static void vremove(int i)
{
	for (int j = i; j < nvb - 1; j++) vb[j] = vb[j + 1];
	nvb--;
}

static int32_t c_vfree(uint32_t *a, struct k_task *c)
{
	for (int i = 0; i < nvb; i++)
		if (vb[i].addr == a[0]) {
			if (vb[i].owner != c->id && vb[i].owner != c->process) return MV_EPERM;   /* its own, its process's */
			vdrop(i);
			return 0;
		}
	return MV_EINVAL;
}

void k_vram_info(struct mv_mem_info *mi)
{
	uint32_t used = 0, start = 0, largest = 0;
	vpurge();
	for (int i = 0; i <= nvb; i++) {
		uint32_t end = i < nvb ? vb[i].addr : VRAM_SIZE;
		if (end - start > largest) largest = end - start;
		if (i < nvb) { used += vb[i].size; start = vb[i].addr + vb[i].size; }
	}
	mi->vram_total = VRAM_SIZE;
	mi->vram_free = VRAM_SIZE - used;
	mi->vram_largest = largest;
}

uint32_t k_vram_owned(mv_tid_t owner)
{
	uint32_t n = 0;
	for (int i = 0; i < nvb; i++)
		if (vb[i].owner == owner) n += vb[i].size;
	return n;
}

/* ---------------------------------------------------------------- the wall clock (the RTC) */
static int64_t clock_base_s;            /* the clock at clock_base_us */
static uint64_t clock_base_us;
static uint8_t clock_ok;                /* the RTC gave a date (the board: its registers come from the MCU some time after a reset) */
static uint64_t clock_try_us;
#define CLOCK_RETRY_US 250000           /* no date yet: mv_clock reads the RTC again at most this often */
/* О39: the time runs by SYS.US between looks at the RTC (seconds only, its registers filled by the MCU one by one);
 * every CLOCK_SYNC_US mv_clock reads it (twice the same) and takes its time when it is 2 s or more off ours by the
 * same (±1 s) at two looks in a row: the crystal's drift, a time set in the board's menu. An RTC that stands still
 * (the MCU's I2C hung: its last time sent on and on) is off by 10 s more at each look: not taken. */
#define CLOCK_SYNC_US 10000000
static uint64_t clock_sync_us;
static int64_t rtc_off;                 /* the RTC's time - ours at the last look */
static uint8_t rtc_off_ok;              /* rtc_off is there (0: no look yet since the start / a set) */

static int from_reg(uint8_t v, int bin) { return bin ? v : (v >> 4) * 10 + (v & 15); }
static uint8_t to_reg(int v, int bin) { return (uint8_t)(bin ? v : (v / 10) << 4 | v % 10); }

static int64_t days_from_civil(int y, int m, int d)
{
	y -= m <= 2;
	int era = (y >= 0 ? y : y - 399) / 400;
	int yoe = y - era * 400;
	int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return (int64_t)era * 146097 + doe - 719468;
}

static int rtc_get(int64_t *t)          /* the RTC's time: 0 = none (empty, or changing under both reads) */
{
	uint8_t r[10], q[10];
	int same = 0;
	for (int n = 0; n < 4 && !same; n++) {  /* the MCU writes the registers one by one: two reads the same */
		for (int i = 0; i < 10; i++) r[i] = (uint8_t)RTC_REG(i);
		same = 1;
		for (int i = 0; i < 10; i++) if ((q[i] = (uint8_t)RTC_REG(i)) != r[i]) same = 0;
	}
	if (!same) return 0;
	uint8_t b = (uint8_t)RTC_REG(0x0B);
	int bin = (b & 4) != 0;
	int h = from_reg(r[4] & 0x7F, bin);
	if (!(b & 2)) { if (h == 12) h = 0; if (r[4] & 0x80) h += 12; }
	int y = 2000 + from_reg(r[9], bin), mo = from_reg(r[8], bin), d = from_reg(r[7], bin);
	int mi = from_reg(r[2], bin), s = from_reg(r[0], bin);
	if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || s > 59) return 0;
	*t = days_from_civil(y, mo, d) * 86400 + h * 3600 + mi * 60 + s;
	return 1;
}

static void rtc_read(void)              /* the start, and while the RTC has no date */
{
	int64_t t;
	clock_ok = (uint8_t)rtc_get(&t);
	if (!clock_ok) t = days_from_civil(2026, 1, 1) * 86400;   /* no clock (yet): a sane date, read again later */
	rtc_off_ok = 0;
	clock_base_s = t;
	clock_try_us = clock_sync_us = clock_base_us = k_time();
}

static void rtc_sync(uint64_t now)      /* О39: the RTC's time when ours is 2 s or more off it, the same at two looks */
{
	int64_t t;
	clock_sync_us = now;
	if (!rtc_get(&t)) return;
	int64_t d = t - (clock_base_s + (int64_t)((now - clock_base_us) / 1000000u));
	int same = rtc_off_ok && d - rtc_off <= 1 && rtc_off - d <= 1;
	rtc_off = d;
	rtc_off_ok = 1;
	if (same && (d >= 2 || d <= -2)) { clock_base_s = t; clock_base_us = now; rtc_off = 0; }
}

static int32_t c_clock(uint32_t *a, struct k_task *c)      /* int64: d0 high, d1 low */
{
	(void)a;
	uint64_t now = k_time();
	if (!clock_ok && now - clock_try_us >= CLOCK_RETRY_US) rtc_read();
	else if (clock_ok && now - clock_sync_us >= CLOCK_SYNC_US) rtc_sync(now);
	int64_t t = clock_base_s + (int64_t)((k_time() - clock_base_us) / 1000000u);
	c->ctx.d[1] = (uint32_t)t;
	return (int32_t)(t >> 32);
}

static int32_t c_clockset(uint32_t *a, struct k_task *c)   /* (int64 t: high word first) */
{
	(void)c;
	int64_t t = (int64_t)((uint64_t)a[0] << 32 | a[1]);
	if (t < 946684800 || t >= 4102444800LL) return MV_EINVAL;   /* the RTC keeps 2000..2099 */
	int64_t days = t / 86400;
	int32_t sec = (int32_t)(t % 86400);
	/* civil from days (H. Hinnant) */
	int64_t z = days + 719468;
	int64_t era = z / 146097;
	int32_t doe = (int32_t)(z - era * 146097);
	int32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	int32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	int32_t mp = (5 * doy + 2) / 153;
	int32_t d = doy - (153 * mp + 2) / 5 + 1;
	int32_t m = mp + (mp < 10 ? 3 : -9);
	int32_t y = (int32_t)(yoe + era * 400) + (m <= 2);
	uint8_t b = (uint8_t)RTC_REG(0x0B);
	int bin = (b & 4) != 0;
	RTC_REG(0x0B) = (uint16_t)(b | 0x82);
	RTC_REG(0) = to_reg(sec % 60, bin);
	RTC_REG(2) = to_reg(sec / 60 % 60, bin);
	RTC_REG(4) = to_reg(sec / 3600, bin);
	RTC_REG(6) = (uint16_t)((days + 4) % 7 + 1);       /* 1970-01-01 was a Thursday; 1 = Sunday */
	RTC_REG(7) = to_reg(d, bin);
	RTC_REG(8) = to_reg(m, bin);
	RTC_REG(9) = to_reg(y - 2000, bin);
	RTC_REG(0x0B) = (uint16_t)((b | 0x02) & 0x7F);
	clock_base_s = t;
	clock_base_us = clock_sync_us = k_time();   /* the next look 10 s on (one at once: two looks needed anyway) */
	clock_ok = 1;
	return 0;
}

/* K_BOOTPIC (wm, О8): the boot screen's block becomes the caller's process's; its address, or -1 (none, or taken) */
int32_t c_bootpic(uint32_t *a, struct k_task *c)
{
	(void)a;
	for (int i = 0; i < nvb; i++)
		if (vb[i].owner == VBOOT) { vb[i].owner = c->process; return (int32_t)vb[i].addr; }
	return -1;
}

/* ---------------------------------------------------------------- the kernel's side */
void k_obj_init(void)
{
	rtc_read();
	if (MV_BOOT_PICM == MV_BOOT_PICOK) {    /* О8: before any block: the screen shown stays whole */
		uint32_t a = MV_BOOT_PIC, n = (MV_BOOT_PICN + 31) & ~31u;
		MV_BOOT_PICM = 0;
		if (n && n <= 0x200000 && !(a & 31) && a + n <= VRAM_SIZE && a / VRAM_BANK == (a + n - 1) / VRAM_BANK) {
			vb[0] = (struct vblk){ a, n, VBOOT };
			nvb = 1;
			if (a + n <= K_DIAG_VRAM) {     /* О47: the start of the system, not a test's: diag.c watches, its strip's memory is kept */
				vb[nvb++] = (struct vblk){ K_DIAG_VRAM, K_DIAG_BYTES, 0 };
				k_diag_init(a);
			}
			kprintf("boot screen: %d KB of video memory at %06x\n", (int)(n / 1024), (unsigned)a);
		}
	}
	struct k_sem *s = k_alloc(sizeof *s, MV_MEM_CLEAR, 0);   /* the blitter's lock: creator 0, no task ends it */
	if (s) { s->next = sems; sems = s; }
	K_PUB->blit_sem = s;
	s = k_alloc(sizeof *s, MV_MEM_CLEAR, 0);   /* О4.6: the font cache's lock, the same kind */
	if (s) { s->next = sems; sems = s; }
	K_PUB->font_sem = s;
	s = k_alloc(sizeof *s, MV_MEM_CLEAR, 0);   /* О7.2: the MIDI out's lock, the same kind */
	if (s) { s->next = sems; sems = s; }
	K_PUB->midi_sem = s;
}

void k_obj_unwait(struct k_task *t)
{
	struct k_sem *s = sem_of_waiter(t);
	if (s)
		for (struct k_task **p = &s->waiters; *p; p = &(*p)->next)
			if (*p == t) { *p = t->next; break; }
	t->wait_obj = 0;
}

void k_obj_task_end(struct k_task *t)
{
	mv_tid_t id = t->id;
	for (struct k_sem *s = sems, *n; s; s = n) {
		n = s->next;
		if (s->creator == id) sem_free(s);
		else if (s->holder == id) sem_handover(s);
	}
	for (struct k_port *p = ports, *n; p; p = n) {
		n = p->next;
		if (p->owner == id) { port_free(p); continue; }
		/* its messages waiting in other ports: their memory is about to go */
		struct mv_msg **m = &p->head;
		p->tail = 0;
		while (*m) {
			if (k_mem_owner_at(*m) == id) *m = (*m)->next;
			else { p->tail = *m; m = &(*m)->next; }
		}
	}
	uint16_t l = k_lock();
	for (int i = 0; i < K_TIMERS; i++)
		if (timers[i].id && timers[i].owner == id) timer_remove(&timers[i]);
	k_unlock(l);
	for (int i = nvb - 1; i >= 0; i--)
		if (vb[i].owner == id) vdrop(i);
}

const k_fn k_obj_calls[K_CLOCKSET + 1 - K_PORT_CREATE] = {
	c_port_create, c_port_delete, c_port_find, c_port_signal, c_msg_put, c_msg_get, c_msg_reply,
	c_sem_create, c_sem_delete, c_sem_obtain, c_sem_try, c_sem_release,
	c_valloc, c_vfree, c_timer_start, c_timer_stop, c_clock, c_clockset,
};
