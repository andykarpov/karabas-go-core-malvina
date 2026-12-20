/* Files: the programs' own icons (icons.h).
 * IC_FILE: 256 entries of 4 words, then 255 records of IC_REC bytes (the pixels 16 x 16, 32 x 32). Entry 0: IC_MAGIC,
 * IC_VER, the record to go next when all are taken, 0. Entry k: the path's hash (0: empty), the program's size, its time,
 * the pixels' sum (0: the program has no icon of its own). A record is written before its entry and the sum is looked
 * at: a cut or damaged one is read from the program again. */
#include <string.h>
#include <strings.h>
#include "exec.h"
#include "dos.h"
#include "os/mvx2info.h"
#include "icon32.h"
#include "icons.h"

#define IC_MAGIC 0x4D564943u            /* 'MVIC' */
#define IC_VER 1                        /* up when the pixels are made another way */
#define IC_REC 2560
#define IC_N 256

enum { FREE, ASKED, READY };
static struct { uint32_t hash, bytes, mtime, pass, seq; int32_t ent; uint8_t state, keep, save, own; } ic[ICS];
static uint32_t pass, seq;
static int asked, saves;
static union { uint32_t w[IC_REC / 4]; uint16_t p[IC_REC / 2]; } px;    /* 256 of the 16 x 16, 1024 of the 32 x 32 */

static uint32_t fnv(uint32_t h, const char *s, int fold)
{
	for (; *s; s++) h = (h ^ (uint8_t)(fold && *s >= 'A' && *s <= 'Z' ? *s + 32 : *s)) * 16777619u;
	return h;
}
static uint32_t sum_of(void)
{
	uint32_t s = IC_MAGIC;
	for (int k = 0; k < IC_REC / 4; k++) s = (s << 5 | s >> 27) + px.w[k];
	return s ? s : 1;
}

/* ---------------------------------------------------------------- the programs of SD2 over the image's (О23.4)
 * /disk/Programs lists the image's files, but the card's of the same name are opened: their size and time count */
#define OVERS 64
static struct { uint32_t name, bytes, mtime; } over[OVERS];
static int novers;
static int in(const char *dir, const char *top)
{
	size_t n = strlen(top);
	return !strncasecmp(dir, top, n) && (!dir[n] || dir[n] == '/');
}
static void overs(const char *dir)
{
	static char p[300];
	novers = 0;
	if ((!in(dir, "/disk/Programs") && !in(dir, "/disk/System/Bin")) || strlen(dir) + 16 > sizeof p) return;
	strcpy(p, "/sd2/malvina");
	strcat(p, dir + 5);
	int32_t d = mv_opendir(p);
	if (d < 0) return;
	struct mv_dirent de = { .size = sizeof de };
	while (novers < OVERS && mv_readdir(d, &de) == 0) {
		if ((de.mode & MV_S_IFMT) == MV_S_IFDIR) continue;
		over[novers].name = fnv(0, de.name, 1);
		over[novers].bytes = (uint32_t)de.bytes;
		over[novers++].mtime = (uint32_t)de.mtime;
	}
	mv_close(d);
}

/* ---------------------------------------------------------------- the file on SD2 */
static uint32_t idx[IC_N][4];
static int known;                       /* idx is the file's */
static int32_t fd = -1;
static int writing;
static void file_end(void) { if (fd >= 0) mv_close(fd); fd = -1; writing = 0; }
static int at(uint32_t off, void *b, uint32_t n, int wr)
{
	return mv_seek(fd, off, 0, 0) == 0 && (wr ? mv_write(fd, b, n) : mv_read(fd, b, n)) == (int32_t)n;
}
static int idx_read(void)
{
	if (fd >= 0 && at(0, idx, sizeof idx, 0) && idx[0][0] == IC_MAGIC && idx[0][1] == IC_VER) return 1;
	memset(idx, 0, sizeof idx);
	return 0;
}
static uint32_t rec_at(int k) { return sizeof idx + (uint32_t)(k - 1) * IC_REC; }
static int file_get(int i)              /* the place's pixels from the file: 1, px has them (own set); 0: not there */
{
	if (!known) { file_end(); fd = mv_open(IC_FILE, MV_O_RDONLY, 0); idx_read(); known = 1; }
	for (int k = 1; k < IC_N; k++) {
		if (idx[k][0] != ic[i].hash || idx[k][1] != ic[i].bytes || idx[k][2] != ic[i].mtime) continue;
		if (!(ic[i].own = idx[k][3] != 0)) return 1;
		if (fd < 0) fd = mv_open(IC_FILE, MV_O_RDONLY, 0);
		if (fd >= 0 && at(rec_at(k), px.w, IC_REC, 0) && sum_of() == idx[k][3]) return 1;
		idx[k][0] = 0;
		return 0;
	}
	return 0;
}
static int file_put(int i)              /* px kept: 1, or 0: no card, no room, another Files at it */
{
	if (!writing) {
		file_end();
		mv_mkdir(IC_DIR, 0755);
		if ((fd = mv_open(IC_FILE, MV_O_RDWR | MV_O_CREAT, 0644)) < 0) return 0;
		writing = 1;
		if (!idx_read()) {              /* a new one, or not ours */
			idx[0][0] = IC_MAGIC; idx[0][1] = IC_VER; idx[0][2] = 1;
			if (!at(0, idx, sizeof idx, 1)) return 0;
		}
		known = 1;
	}
	int k = 0, empty = 0;
	for (int j = IC_N - 1; j > 0; j--) { if (idx[j][0] == ic[i].hash) k = j; if (!idx[j][0]) empty = j; }
	if (!k) k = empty;
	if (!k) {                               /* full: one after another */
		k = idx[0][2] >= 1 && idx[0][2] < IC_N ? (int)idx[0][2] : 1;
		idx[0][2] = k + 1 < IC_N ? (uint32_t)k + 1 : 1;
		if (!at(0, idx[0], sizeof idx[0], 1)) return 0;
	}
	idx[k][0] = ic[i].hash; idx[k][1] = ic[i].bytes; idx[k][2] = ic[i].mtime; idx[k][3] = ic[i].own ? sum_of() : 0;
	return at(rec_at(k), px.w, IC_REC, 1) && at((uint32_t)k * sizeof idx[0], idx[k], sizeof idx[0], 1);
}

/* ---------------------------------------------------------------- the places */
void ic_begin(const char *dir)
{
	pass++;
	for (int i = 0; i < ICS; i++) if (ic[i].state == ASKED) { ic[i].state = FREE; ic[i].pass = 0; }
	asked = 0;
	overs(dir);
}
int ic_place(int32_t ent, const char *dir, const char *name, uint32_t bytes, uint32_t mtime)
{
	uint32_t h = fnv(fnv(fnv(2166136261u, dir, 0), "/", 0), name, 0), low = novers ? fnv(0, name, 1) : 0;
	if (!h) h = 1;
	for (int k = 0; k < novers; k++) if (over[k].name == low) { bytes = over[k].bytes; mtime = over[k].mtime; }
	int old = -1;
	for (int i = 0; i < ICS; i++) {
		if (ic[i].hash == h && ic[i].state != FREE && ic[i].bytes == bytes && ic[i].mtime == mtime) { ic[i].pass = pass; return i; }
		if (ic[i].pass != pass && (old < 0 || ic[i].pass < ic[old].pass)) old = i;
	}
	if (old < 0) return -1;
	if (ic[old].save) saves--;
	ic[old].hash = h; ic[old].bytes = bytes; ic[old].mtime = mtime; ic[old].pass = pass; ic[old].seq = seq++;
	ic[old].ent = ent; ic[old].state = ASKED; ic[old].save = 0; ic[old].own = 0;
	ic[old].keep = in(dir, "/disk") || in(dir, "/sd2");
	asked++;
	ic_show(old, 0, 0);
	return old;
}
int ic_left(void) { return asked; }
int ic_work(void) { return asked || saves; }
static int read_one(int i)              /* 1: the place has its own icon now */
{
	static uint16_t big[48 * 48];
	static char p[300];
	ic[i].state = READY;
	asked--;
	if (!ic[i].keep || !ic[i].hash || !file_get(i)) {
		int32_t r = ic_path(ic[i].ent, p, sizeof p) ? mvx2_info(p, 0, 0, px.p, big) : MV_EINVAL;
		if (r < 0 && r != MV_ENOEXEC) { ic[i].hash = 0; return 0; }     /* busy, gone: asked again with the next rows */
		ic[i].own = 0;
		if (r >= 0) for (int k = 0; k < 48 * 48 && !ic[i].own; k++) ic[i].own = big[k] != 0;
		if (ic[i].own) third(big, px.p + 256);
		if (ic[i].keep && ic[i].hash) { ic[i].save = 1; saves++; }
	}
	if (ic[i].own) ic_show(i, px.p, px.p + 256);
	return ic[i].own;
}
int ic_step(void)
{
	int n = -1;
	if (asked) {
		for (int i = 0; i < ICS; i++) if (ic[i].state == ASKED && (n < 0 || ic[i].seq < ic[n].seq)) n = i;
		if (n < 0) { asked = 0; return 0; }
		int r = read_one(n);
		if (!asked && !saves) file_end();       /* not kept open: another Files may write it */
		return r;
	}
	for (int i = 0; i < ICS && n < 0; i++) if (ic[i].save) n = i;
	if (n >= 0) {
		ic[n].save = 0;
		saves--;
		memset(&px, 0, sizeof px);
		if (ic[n].own) ic_pixels(n, px.p, px.p + 256);
		if (!file_put(n)) {                     /* no file, then: the rest not tried either */
			for (int i = 0; i < ICS; i++) ic[i].save = 0;
			saves = 0;
			known = 0;
		}
	}
	if (!saves) file_end();
	return 0;
}
void ic_forget(void)
{
	file_end();
	known = 0;
	saves = 0;
	for (int i = 0; i < ICS; i++) { ic[i].hash = 0; ic[i].save = 0; }
}
void ic_end(void) { file_end(); }
