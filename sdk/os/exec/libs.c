/* Malvina OS exec (О2): the library registry, mv_lib_open / mv_lib_slot / mv_lib_close.
 *
 * Runs in user mode in the calling task. The registry is a table in exec's data; mv_forbid guards
 * every change of it (short: no loading inside a forbid). A library is loaded by the task that needs it
 * first, preemptibly: its entry says "loading, by task N" meanwhile, and its block belongs to that task
 * until the library is ready (then to the system, in the same forbid as the state change). So a loader
 * that dies (crash, kill) leaves nothing behind: the kernel frees the block with the task, and the
 * registry forgets the entry at its next look (gc). Another task that needs a library being loaded
 * waits for it (1 ms steps); a task that would wait for itself (a cycle of requires, also across
 * tasks) gets MV_ELIBBAD.
 *
 * References: a process holds a count per library (mv_lib_open, the requires of its program); a library
 * holds the libraries it requires. A process that ended (DONE included: memory gone, only the exit code
 * kept) holds nothing: gc drops its counts, then unloads every library nobody holds, unless it is
 * resident (MVX2_F_RESIDENT) or built in (exec, dos: in the OS image). gc runs at every registry call
 * and after a child process is reaped (proc.c), so a library goes at a known point.
 * c is resident (spec correction 35): the first task of the OS loads it at the start
 * (__mv_lib_preload), so no program start pays its load (137 ms in the emulator, 4 ms with it loaded). */
#include "exec.h"
#include "../kernel/kernel.h"
#include "os/mvx2.h"
#include "libs.h"
#include "pack.h"

extern const uint8_t __lib_table_exec[], __lib_table_dos[], __lib_table_gfx[], __lib_table_wm[], __lib_table_locale[], __lib_table_ui[], __lib_table_snd[],
	__lib_table_net[];
void __mv_pause_us(uint32_t us);

#define L_MAX 16
#define R_MAX 64
enum { L_FREE, L_LOADING, L_READY };

struct lib {
	uint8_t state;                  /* L_* */
	int8_t waits;                   /* L_LOADING: the entry its loader waits for, -1: none */
	uint16_t flags;                 /* MVX2_F_* */
	mv_tid_t loader;                /* L_LOADING: the task loading it */
	uint32_t deps;                  /* the entries it requires (each counts it in users) */
	uint16_t users;                 /* libraries that require it */
	void *mem;                      /* its block; NULL: built in */
	struct mvx2_lib ml;             /* id, slots, table */
};
static struct lib libs[L_MAX];
static struct { mv_tid_t proc; int8_t lib; uint16_t count; } refs[R_MAX];
static uint32_t loads;
static int ready;

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

int __mv_alive(mv_tid_t id)
{
	if (id <= 0 || (id & 0xFF) >= (mv_tid_t)K_PUB->ntasks) return 0;
	const struct k_task *t = &K_PUB->tasks[id & 0xFF];
	return t->id == id && (t->state == T_RUN || t->state == T_READY || t->state == T_WAIT);
}

const uint8_t *__mv_file(const char *path, uint32_t *size) { return __mv_pack_find(path, size); }

static mv_tid_t self(void) { return K_PUB->cur->id; }

/* forbidden: the built-in libraries */
static void init(void)
{
	if (ready) return;
	ready = 1;
	static const struct { uint8_t id; const uint8_t *t; } b[] = {   /* by number: not in order (ui is 8, OS-API 51; locale 6, OS-API 59; net 10, Н1.2) */
		{ 1, __lib_table_exec }, { 2, __lib_table_dos }, { 3, __lib_table_gfx }, { 4, __lib_table_wm }, { 5, __lib_table_snd }, { 6, __lib_table_locale }, { 8, __lib_table_ui },
		{ 10, __lib_table_net } };   /* Н1.2 */
	for (int i = 0; i < (int)(sizeof b / sizeof b[0]); i++) {
		libs[i].state = L_READY;
		libs[i].waits = -1;
		libs[i].flags = MVX2_F_LIBRARY | MVX2_F_RESIDENT;
		libs[i].ml.id = b[i].id;
		libs[i].ml.nslots = be32(b[i].t);
		libs[i].ml.table = b[i].t;
	}
}

static int find(uint8_t id)
{
	for (int i = 0; i < L_MAX; i++)
		if (libs[i].state != L_FREE && libs[i].ml.id == id) return i;
	return -1;
}

const struct mvx2_lib *__mv_lib_find(uint8_t id, void *ctx)
{
	(void)ctx;
	int i = find(id);
	return i >= 0 && libs[i].state == L_READY ? &libs[i].ml : 0;
}

/* forbidden: an entry goes; its block only if this task still owns it (a dead loader's went with it) */
static void drop(int i, int free_mem)
{
	for (int d = 0; d < L_MAX; d++)
		if (libs[i].deps & (1u << d)) libs[d].users--;
	if (free_mem && libs[i].mem) mv_free(libs[i].mem);
	libs[i] = (struct lib){ 0 };
}

static int held(int i)
{
	if (libs[i].users) return 1;
	for (int r = 0; r < R_MAX; r++)
		if (refs[r].proc && refs[r].lib == i) return 1;
	return 0;
}

static void gc_locked(void)
{
	for (int r = 0; r < R_MAX; r++)
		if (refs[r].proc && !__mv_alive(refs[r].proc)) refs[r].proc = 0;
	for (int again = 1; again; ) {
		again = 0;
		for (int i = 0; i < L_MAX; i++) {
			struct lib *l = &libs[i];
			if (l->state == L_LOADING && !__mv_alive(l->loader)) { drop(i, 0); again = 1; }
			else if (l->state == L_READY && l->mem && !(l->flags & MVX2_F_RESIDENT) && !held(i)) { drop(i, 1); again = 1; }
		}
	}
}

void __mv_lib_gc(void)
{
	mv_forbid();
	init();
	gc_locked();
	mv_permit();
}

int32_t __mv_lib_loaded(uint32_t *n)
{
	mv_forbid();
	init();
	gc_locked();
	int32_t c = 0;
	for (int i = 0; i < L_MAX; i++) c += libs[i].state != L_FREE;
	if (n) *n = loads;
	mv_permit();
	return c;
}

/* forbidden: `holder` (> 0 a process, < 0 the entry -holder - 1, 0 nobody: a preload) holds the ready
 * library i */
static int32_t hold(int i, int32_t holder)
{
	if (!holder) return 0;
	if (holder < 0) {
		struct lib *d = &libs[-holder - 1];
		if (!(d->deps & (1u << i))) { d->deps |= 1u << i; libs[i].users++; }
		return 0;
	}
	int f = -1;
	for (int r = 0; r < R_MAX; r++) {
		if (refs[r].proc == holder && refs[r].lib == i) { refs[r].count++; return 0; }
		if (!refs[r].proc && f < 0) f = r;
	}
	if (f < 0) return MV_ENOMEM;
	refs[f].proc = holder;
	refs[f].lib = (int8_t)i;
	refs[f].count = 1;
	return 0;
}

/* forbidden: does the loader of entry e wait, through others, for an entry this task loads? */
static int cycle(int e)
{
	for (int step = 0; step < L_MAX && e >= 0 && libs[e].state == L_LOADING; step++) {
		mv_tid_t l = libs[e].loader;
		if (l == self()) return 1;
		int next = -1;
		for (int k = 0; k < L_MAX; k++)
			if (libs[k].state == L_LOADING && libs[k].loader == l && libs[k].waits >= 0) next = libs[k].waits;
		e = next;
	}
	return 0;
}

static void set_waits(int8_t e)
{
	for (int k = 0; k < L_MAX; k++)
		if (libs[k].state == L_LOADING && libs[k].loader == self()) libs[k].waits = e;
}

/* the library file with this id (until О3: the pack, names *.lib) */
static const uint8_t *lib_file(uint8_t id, uint32_t *len)
{
	const char *name;
	const uint8_t *f;
	for (int i = 0; __mv_pack_entry(i, &name, &f, len); i++) {
		int n = 0;
		while (n < 24 && name[n]) n++;
		if (n < 5 || name[n - 4] != '.' || name[n - 3] != 'l' || name[n - 2] != 'i' || name[n - 1] != 'b') continue;
		uint32_t st;
		uint16_t fl;
		uint8_t lid;
		if (!mvx2_peek(f, *len, &st, &fl, &lid) && (fl & MVX2_F_LIBRARY) && lid == id) return f;
	}
	return 0;
}

static int32_t get(uint8_t id, uint16_t slots, int32_t holder);

static int32_t need(uint8_t id, uint16_t slots, void *ctx)
{
	int32_t r = get(id, slots, -(*(int *)ctx) - 1);
	return r < 0 ? r : 0;
}

static void *e_alloc(uint32_t size, void *ctx)
{
	struct lib *l = ctx;
	l->mem = mv_alloc(size, 0);             /* the loader's until the library is ready */
	return l->mem;
}
static void e_free(void *p, void *ctx) { ((struct lib *)ctx)->mem = 0; mv_free(p); }
static uint32_t e_addr(const void *p, void *ctx) { (void)ctx; return (uint32_t)p; }

/* load entry i (L_LOADING, ours): preemptible; 0 or MV_E* */
static int32_t load(int i)
{
	uint32_t len;
	const uint8_t *f = lib_file(libs[i].ml.id, &len);
	if (!f) return MV_ELIBBAD;
	int32_t r = mvx2_requires(f, len, need, &i);
	if (r) return r;
	struct mvx2_env env = { e_alloc, e_free, __mv_lib_find, e_addr, &libs[i] };
	struct mvx2_loaded L;
	r = mvx2_load(f, len, &env, &L);
	if (r) return r;
	if (L.entry) {                          /* the library's init, in the loading task */
		r = ((int32_t (*)(void))L.entry)();
		if (r < 0) return r;
	}
	libs[i].flags = L.flags;
	libs[i].ml.nslots = L.nslots;
	libs[i].ml.table = (const uint8_t *)L.table;
	loads++;
	return 0;
}

static int32_t get(uint8_t id, uint16_t slots, int32_t holder)
{
	for (;;) {
		mv_forbid();
		init();
		gc_locked();
		int i = find(id);
		if (i >= 0 && libs[i].state == L_READY) {
			int32_t r = libs[i].ml.nslots < slots ? MV_ELIBBAD : hold(i, holder);
			mv_permit();
			return r ? r : i;
		}
		if (i >= 0) {                   /* loading, by a living task */
			if (cycle(i)) { mv_permit(); return MV_ELIBBAD; }
			set_waits((int8_t)i);
			mv_permit();
			__mv_pause_us(1000);
			mv_forbid();
			set_waits(-1);
			mv_permit();
			continue;
		}
		for (i = 0; i < L_MAX && libs[i].state != L_FREE; i++) ;
		if (i == L_MAX) { mv_permit(); return MV_ENOMEM; }
		libs[i] = (struct lib){ .state = L_LOADING, .waits = -1, .loader = self(), .ml = { .id = id } };
		mv_permit();
		int32_t r = load(i);
		mv_forbid();
		if (r) {
			drop(i, 1);
		} else {
			if (libs[i].mem) mv_mem_give(libs[i].mem, 0);   /* the system's now */
			libs[i].state = L_READY;
			r = libs[i].ml.nslots < slots ? MV_ELIBBAD : hold(i, holder);
		}
		mv_permit();
		return r ? r : i;
	}
}

int32_t __mv_lib_get(uint8_t id, uint16_t slots, mv_tid_t proc) { return get(id, slots, proc); }

/* the id of the library file <name>.lib, or MV_E* */
static int32_t lib_id(const char *name)
{
	char path[24];
	int n = 0;
	while (name && name[n] && n < 19) { path[n] = name[n]; n++; }
	if (!name || !n || name[n]) return MV_EINVAL;
	path[n] = '.'; path[n + 1] = 'l'; path[n + 2] = 'i'; path[n + 3] = 'b'; path[n + 4] = 0;
	uint32_t len, st;
	uint16_t fl;
	uint8_t id;
	const uint8_t *f = __mv_file(path, &len);
	if (!f) return MV_ENOENT;
	if (mvx2_peek(f, len, &st, &fl, &id) || !(fl & MVX2_F_LIBRARY)) return MV_ENOEXEC;
	return id;
}

int32_t __mv_lib_preload(const char *name)
{
	int32_t id = lib_id(name);
	if (id < 0) return id;
	int32_t i = get((uint8_t)id, 0, 0);
	if (i < 0) return i;
	return (libs[i].flags & MVX2_F_RESIDENT) ? 0 : MV_EINVAL;   /* gc would take it again */
}

/* --- the exec slots */
mv_lib_t *mv_lib_open(const char *name, uint32_t slots)
{
	int32_t id = lib_id(name);
	if (id < 0 || slots > 65535) return 0;
	int32_t i = get((uint8_t)id, (uint16_t)slots, K_PUB->cur->process);
	return i < 0 ? 0 : (mv_lib_t *)&libs[i];
}

static int index_of(mv_lib_t *h)
{
	struct lib *l = (struct lib *)h;
	if (l < libs || l >= libs + L_MAX || (uint32_t)((uint8_t *)l - (uint8_t *)libs) % sizeof *l) return -1;
	return l->state == L_READY ? (int)(l - libs) : -1;
}

void *mv_lib_slot(mv_lib_t *h, uint32_t slot)
{
	int i = index_of(h);
	if (i < 0 || slot < 1 || slot > libs[i].ml.nslots) return 0;
	return (void *)be32(libs[i].ml.table + 4 * slot);
}

void mv_lib_close(mv_lib_t *h)
{
	mv_forbid();
	int i = index_of(h);
	mv_tid_t p = K_PUB->cur->process;
	for (int r = 0; i >= 0 && r < R_MAX; r++)
		if (refs[r].proc == p && refs[r].lib == i) {
			if (!--refs[r].count) refs[r].proc = 0;
			break;
		}
	gc_locked();
	mv_permit();
}
