/* О23 o23state, the first task of the OS image: the settings on SD2 (os/dos/fs.c, FS_STATE). What it does is the first
 * word of /disk/mode.txt (tests/o23state/run.sh); the host then looks at both media. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "fs.h"

void __mv_kdebug(const char *s);
mv_err_t __mv_fs_quit(void);
#define SET "/disk/System/Settings"
#define NET "/disk/System/esp32.net"
#define WR (MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC)
static int bad;
static void say(const char *f, ...)
{
	char b[256];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-56s %6ld %6ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static char txt[300];
static const char *cat(const char *path)
{
	memset(txt, 0, sizeof txt);
	int32_t fd = mv_open(path, MV_O_RDONLY, 0);
	if (fd < 0) { snprintf(txt, sizeof txt, "(%ld)", (long)fd); return txt; }
	mv_read(fd, txt, sizeof txt - 1);
	mv_close(fd);
	return txt;
}
static void is(const char *path, const char *want)
{
	int ok = !strcmp(cat(path), want);
	for (char *c = txt; *c; c++) if (*c == '\n') *c = '|';
	say("%-44s = %.40s  %s\n", path, txt, ok ? "ok" : "WRONG");
	if (!ok) bad++;
}
static int32_t put(const char *path, const char *s)
{
	int32_t fd = mv_open(path, WR, 0644);
	if (fd < 0) return fd;
	int32_t n = mv_write(fd, s, (uint32_t)strlen(s)), c = mv_close(fd);
	return n < 0 ? n : c;
}
static uint32_t vol_of(const char *p) { struct mv_stat s; s.size = sizeof s; return mv_stat(p, &s) ? 0 : s.volume; }
static int32_t entries(const char *dir)
{
	int32_t dd = mv_opendir(dir), n = 0;
	struct mv_dirent e;
	if (dd < 0) return dd;
	while (e.size = sizeof e, !mv_readdir(dd, &e)) if (e.name[0] != '.') n++;
	mv_close(dd);
	return n;
}
static void media(const char *what) { say("EMU MEDIA sd2 %s\n", what); mv_sleep_us(130000); }

int32_t k_init_task(void *arg)
{
	(void)arg;
	char mode[16];
	check("the fs task starts", __mv_fs_start(), 0);
	is(SET "/a.cfg", "a = image\n");        /* before the start's choice: the disk's own */
	strncpy(mode, cat("/disk/mode.txt"), sizeof mode - 1); mode[sizeof mode - 1] = 0;
	int32_t s = __mv_state_start();
	if (!strcmp(mode, "first")) {           /* a card without /malvina: the settings go there */
		check("on SD2", s, 1);
		is(SET "/a.cfg", "a = image\n"); is(NET, "ssid = home\n");
		check("  from SD2", vol_of(SET "/a.cfg") * 100 + vol_of(NET) * 10 + vol_of(SET), 222);
		check("  the rest of /disk is /disk", vol_of("/disk/System/other.txt") * 10 + vol_of("/disk/System"), 11);
		check("  a name that only begins so", vol_of("/disk/System/Settings2/x"), 1);
		check("  as many as on the disk, and the net", entries(SET), 4);
		check("/sd2/malvina/Documents is made", vol_of("/sd2/malvina/Documents"), 2);
		check("a setting written", put(SET "/a.cfg", "a = mine\n"), 0);
		is("/sd2/malvina/Settings/a.cfg", "a = mine\n");
		is("/DISK/system/SETTINGS/A.CFG", "(-2)");      /* a volume's name: its case counts (as before) */
		is("/disk/system/SETTINGS/A.CFG", "a = mine\n");
		is("/disk/Documents/../System//Settings/./a.cfg", "a = mine\n");
		check("chdir there", mv_chdir(SET), 0);
		is("a.cfg", "a = mine\n"); is("../other.txt", "other\n");
		check("a relative name written", put("new.cfg", "new\n"), 0);
		check("chdir away", mv_chdir("/disk"), 0);
		check("renamed in it", mv_rename(SET "/new.cfg", SET "/new2.cfg"), 0);
		check("to /disk: another volume", mv_rename(SET "/new2.cfg", "/disk/new2.cfg"), MV_EXDEV);
		check("the net written", put(NET, "ssid = work\n"), 0);
		check("mkdir of what is there", mv_mkdir(SET, 0755), MV_EEXIST);
		check("removed", mv_unlink(SET "/gone.cfg"), 0);
		check("once more: the same answer", __mv_state_start(), 1);
		/* the card taken out, put back */
		int32_t fd = mv_open(SET "/a.cfg", MV_O_RDONLY, 0);
		media("eject");
		check("out: a read", mv_open(SET "/a.cfg", MV_O_RDONLY, 0), MV_ENOMEDIUM);
		check("out: a write", put(SET "/a.cfg", "a = lost\n"), MV_ENOMEDIUM);
		check("out: the net", put(NET, "lost\n"), MV_ENOMEDIUM);
		check("out: an open file", mv_read(fd, txt, 4), MV_ESTALE);
		mv_close(fd);
		media("insert");
		is(SET "/a.cfg", "a = mine\n");
		check("back: a write", put(SET "/b2.cfg", "back\n"), 0);
	} else if (!strcmp(mode, "over")) {     /* О23.4: the card's programs over the image's */
		check("on SD2", s, 1);
		check("/sd2/malvina/Programs is made", vol_of("/sd2/malvina/Programs"), 2);
		is("/disk/Programs/p.mvx", "image\n"); check("  of the image", vol_of("/disk/Programs/p.mvx"), 1);
		check("an update comes", put("/sd2/malvina/Programs/P.MVX", "card, newer\n"), 0);
		check("a new one", put("/sd2/malvina/Programs/n.mvx", "new\n"), 0);
		is("/disk/Programs/p.mvx", "card, newer\n"); is("/disk/Programs/n.mvx", "new\n");
		struct mv_stat st = { .size = sizeof st };
		check("  stat: the card's", mv_stat("/disk/Programs/p.mvx", &st) == 0 && st.volume == 2 ? (long)st.bytes : -1, 12);
		check("  the folder is /disk's, as it is", entries("/disk/Programs") * 10 + (long)vol_of("/disk/Programs"), 21);
		mv_mkdir("/sd2/malvina/Programs/sub", 0755); mv_mkdir("/sd2/malvina/System", 0755); mv_mkdir("/sd2/malvina/System/Games", 0755);
		check("  a folder of the card: not here", vol_of("/disk/Programs/sub"), 0);
		check("its data", put("/sd2/malvina/System/Games/d.dat", "data\n"), 0);
		is("/disk/System/Games/d.dat", "data\n");
		check("other folders: never", put("/sd2/malvina/System/other.txt", "wrong\n"), 0);
		is("/disk/System/other.txt", "other\n");
		check("written: the image's own", put("/disk/Programs/p.mvx", "image 2\n"), 0);
		is("/sd2/malvina/Programs/P.MVX", "card, newer\n");
		check("deleted: the image's own", mv_unlink("/disk/Programs/p.mvx"), 0);
		is("/disk/Programs/p.mvx", "card, newer\n");
		check("  the card's only: not by this name", mv_unlink("/disk/Programs/n.mvx"), MV_ENOENT);
		check("  (put back)", put("/disk/Programs/p.mvx", "image 3\n"), 0);
		media("eject");
		is("/disk/Programs/p.mvx", "image 3\n");
		is("/disk/Programs/n.mvx", "(-2)");
		media("insert");
		is("/disk/Programs/p.mvx", "card, newer\n");
	} else if (!strcmp(mode, "again")) {    /* the same card, a new image */
		check("on SD2", s, 1);
		is(SET "/a.cfg", "a = mine\n"); is(NET, "ssid = work\n"); is(SET "/b2.cfg", "back\n");
		check("what was removed stays so", vol_of(SET "/gone.cfg"), 0);
		is("/sd2/malvina/Documents/d.txt", "doc\n");
	} else if (!strcmp(mode, "none")) {     /* no card at the start; one put in later changes nothing */
		check("on /disk", s, 0);
		check("waited for, not long", mv_time_us() >= 1400000 && mv_time_us() < 2200000, 1);
		media("swap");
		check("the card is there", vol_of("/sd2"), 2);
		check("a setting written", put(SET "/a.cfg", "a = disk\n"), 0);
		check("  on /disk", vol_of(SET "/a.cfg"), 1);
		check("no /sd2/malvina", vol_of("/sd2/malvina"), 0);
	} else if (!strcmp(mode, "full")) {     /* no room on the card: as without one */
		check("an error", s < 0, 1);
		check("a setting written", put(SET "/a.cfg", "a = disk\n"), 0);
		check("  on /disk", vol_of(SET "/a.cfg"), 1);
	} else if (!strcmp(mode, "start")) {    /* the power cuts: only the start */
		check("on SD2", s, 1);
	} else check("an unknown mode", 1, 0);
	__mv_fs_quit();
	say("O23STATE END %d WRONG\n", bad);
	return bad;
}
