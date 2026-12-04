/* О3.6 o3sd2, the first task of the OS image: the two-disk mode of BLK (docs/HW.md) in the emulator:
 * --disk disk.img --disk-alt diskb.img --sd2 none --sd2-alt sd2a.img --sd2-alt sd2b.img (tests/o3fs/sd2.sh).
 * The SD2 slot starts empty; "EMU MEDIA <disk|sd2> <swap|eject|insert>" on the console changes a medium.
 * The host then checks the media: card B as it was made (nothing written to it after it was taken out under
 * open files), card A and the image clean (fsck) with what was written. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "fs.h"

void __mv_kdebug(const char *s);
mv_err_t __mv_fs_quit(void);
extern uint32_t __mv_fs_blk_timeouts, __mv_fs_media_poll_us;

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
	say("%-52s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-52s %s  %s\n", what, got, ok ? "ok" : "WRONG");
	if (!ok) { say("    want %s\n", want); bad++; }
}
static uint32_t sram_free(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m.sram_free; }

/* a medium changes; the console line has left before the next call (the emulator acts on it at once).
 * fs sees it at its next call 100 ms after it last read the service sector (or at a refused write) */
static void media(const char *what)
{
	say("EMU MEDIA %s\n", what);
	mv_sleep_us(20000);
}
static void media_seen(const char *what) { media(what); mv_sleep_us(110000); }
/* the SD2 slot takes the cards in turn: A (1), B (2), C (3), A ...; seen: fs is let look */
static int card_in;
static void card(int n, int seen)
{
	while (card_in != n) { media("sd2 swap"); card_in = card_in % 3 + 1; }
	if (seen) mv_sleep_us(110000);
}

static char txt[256];
static const char *cat(const char *path)
{
	memset(txt, 0, sizeof txt);
	int32_t fd = mv_open(path, MV_O_RDONLY, 0);
	if (fd < 0) { snprintf(txt, sizeof txt, "(%ld)", (long)fd); return txt; }
	int32_t n = mv_read(fd, txt, sizeof txt - 1);
	if (n < 0) snprintf(txt, sizeof txt, "(read %ld)", (long)n);
	mv_close(fd);
	return txt;
}
static int32_t put(const char *path, const char *s)
{
	int32_t fd = mv_open(path, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return fd;
	int32_t n = mv_write(fd, s, (uint32_t)strlen(s));
	int32_t c = mv_close(fd);
	return n < 0 ? n : c;
}
static char names[256];
static const char *list(const char *dir)        /* the names in a directory, sorted as they come, ' ' between */
{
	names[0] = 0;
	int32_t dd = mv_opendir(dir);
	if (dd < 0) { snprintf(names, sizeof names, "(%ld)", (long)dd); return names; }
	struct mv_dirent e;
	for (;;) {
		e.size = sizeof e;
		if (mv_readdir(dd, &e)) break;
		if (names[0]) strcat(names, " ");
		strcat(names, e.name);
	}
	mv_close(dd);
	return names;
}
static struct mv_volume vi;
static int32_t vinfo(uint32_t id) { memset(&vi, 0, sizeof vi); vi.size = sizeof vi; return mv_volume_info(id, &vi); }

/* big.bin of the o3fs image (tests/o3fs/mkimg.sh) */
static int big_same(const uint8_t *b, uint32_t from, uint32_t n)
{
	uint32_t x = 1;
	for (uint32_t i = 0; i < from + n; i++) {
		x = x * 1103515245u + 12345u;
		if (i >= from && b[i - from] != (uint8_t)(x >> 16)) return 0;
	}
	return 1;
}
static uint8_t buf[2000];

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	uint32_t m0 = sram_free();
	struct mv_stat st;

	/* the volumes; no card yet */
	uint32_t ids[4] = { 0 };
	check("mv_volumes: /disk, /sd2, /ram", mv_volumes(ids, 4), 3);
	check("  ids 1, 2, 3", ids[0] * 100 + ids[1] * 10 + ids[2], 123);
	check("mv_volumes(NULL, 0): the count only", mv_volumes(0, 0), 3);
	check("/disk: info", vinfo(1), 0);
	check_s("  mount", vi.mount, "/disk");
	check_s("  file system", vi.fs, "FAT16");
	check_s("  label", vi.label, "O3FS");
	check("  flags: present, removable, the system's", vi.flags, MV_VOL_PRESENT | MV_VOL_REMOVABLE | MV_VOL_SYSTEM);
	check("  total: 16 MB less FAT and root", vi.total_bytes > 16000000 && vi.total_bytes < 16777216, 1);
	check("  free < total", vi.free_bytes > 0 && vi.free_bytes < vi.total_bytes, 1);
	check("/sd2 without a card: info", vinfo(2), 0);
	check_s("  mount", vi.mount, "/sd2");
	check("  flags: not present", vi.flags, MV_VOL_REMOVABLE);
	check("  no file system", vi.fs[0], 0);
	check("volume 4: MV_ENOENT", vinfo(4), MV_ENOENT);
	check_s("/ lists /disk, /ram", list("/"), "disk ram");
	st.size = sizeof st;
	check("stat /sd2: MV_ENOMEDIUM", mv_stat("/sd2", &st), MV_ENOMEDIUM);
	check("open /sd2/a.txt: MV_ENOMEDIUM", mv_open("/sd2/a.txt", MV_O_RDONLY, 0), MV_ENOMEDIUM);

	/* card A goes in */
	card(1, 1);
	check_s("card A in: / lists all three", list("/"), "disk sd2 ram");
	check_s("  /sd2/a.txt", cat("/sd2/a.txt"), "card A");
	check("  info", vinfo(2), 0);
	check_s("  file system (MBR, a partition)", vi.fs, "FAT32");
	check_s("  label", vi.label, "SD2A");
	check("  flags: present, removable", vi.flags, MV_VOL_PRESENT | MV_VOL_REMOVABLE);
	check("  changes: 1", vi.changes, 1);
	check("  total: 40 MB less 1 MB, FAT", vi.total_bytes > 35000000 && vi.total_bytes < 41943040, 1);
	st.size = sizeof st;
	check("stat /sd2/a.txt", mv_stat("/sd2/a.txt", &st), 0);
	check("  on volume 2", st.volume, 2);
	st.size = sizeof st;
	mv_stat("/disk/hello.txt", &st);
	check("stat /disk/hello.txt: on volume 1", st.volume, 1);
	check("write /sd2/new.txt", put("/sd2/new.txt", "written on A"), 0);
	check_s("  read back", cat("/sd2/new.txt"), "written on A");
	check_s("/disk still reads", cat("/disk/hello.txt"), "hello from the fs task :)\n");

	/* rename across volumes: FatFs would take the new name on the old one's volume */
	check("rename /disk/hello.txt -> /sd2/a.txt: MV_EXDEV", mv_rename("/disk/hello.txt", "/sd2/a.txt"), MV_EXDEV);
	check_s("  /sd2/a.txt kept", cat("/sd2/a.txt"), "card A");
	check_s("  /disk/hello.txt kept", cat("/disk/hello.txt"), "hello from the fs task :)\n");
	check("  no /disk/a.txt", mv_stat("/disk/a.txt", &st), MV_ENOENT);
	check("rename /sd2/new.txt -> /disk/x.txt: MV_EXDEV", mv_rename("/sd2/new.txt", "/disk/x.txt"), MV_EXDEV);

	/* the card changes under open files: they go stale, nothing of theirs reaches the new card */
	int32_t fa = mv_open("/sd2/a.txt", MV_O_RDONLY, 0);
	int32_t fw = mv_open("/sd2/w.txt", MV_O_WRONLY | MV_O_CREAT, 0644);
	int32_t dd = mv_opendir("/sd2");
	int32_t fd = mv_open("/disk/big.bin", MV_O_RDONLY, 0);
	check("open files on /sd2 and /disk", fa >= 0 && fw >= 0 && dd >= 0 && fd >= 0, 1);
	check("  write 100 bytes to /sd2/w.txt (held by FatFs)", mv_write(fw, buf, 100), 100);
	check("  read 1000 of /disk/big.bin", mv_read(fd, buf, 1000), 1000);
	card(2, 1);
	check("card B in: write to the old card's file: MV_ESTALE", mv_write(fw, buf, 10), MV_ESTALE);
	check("  read: MV_ESTALE", mv_read(fa, buf, 10), MV_ESTALE);
	st.size = sizeof st;
	check("  fstat: MV_ESTALE", mv_fstat(fw, &st), MV_ESTALE);
	check("  seek: MV_ESTALE", mv_seek(fa, 0, MV_SEEK_SET, 0), MV_ESTALE);
	struct mv_dirent de = { sizeof de };
	check("  readdir: MV_ESTALE", mv_readdir(dd, &de), MV_ESTALE);
	check("  fsync: MV_ESTALE", mv_fsync(fw), MV_ESTALE);
	check("  close: 0", mv_close(fw), 0);
	check("  close: 0", mv_close(fa), 0);
	check("  close dir: 0", mv_close(dd), 0);
	check("  closed: MV_EBADF", mv_read(fa, buf, 1), MV_EBADF);
	check("/disk/big.bin read on from 1000", mv_read(fd, buf, 1000) == 1000 && big_same(buf, 1000, 1000), 1);
	mv_close(fd);
	check_s("/sd2 is card B", list("/sd2"), "b.txt");
	check_s("  /sd2/b.txt", cat("/sd2/b.txt"), "card B");
	check("  /sd2/a.txt: MV_ENOENT", mv_stat("/sd2/a.txt", &st), MV_ENOENT);
	check("  info: changes 2", vinfo(2) == 0 && vi.changes == 2, 1);
	check_s("  label", vi.label, "SD2B");
	check("  /disk: changes 0", vinfo(1) == 0 && vi.changes == 0, 1);

	/* a change fs has not looked for yet: its cache still holds card B's sectors. The firmware refuses the
	 * first write to card A; fs then reads the service sector and does the call again on card A */
	__mv_fs_media_poll_us = 0xFFFFFFFFu;
	st.size = sizeof st;
	mv_stat("/sd2/b.txt", &st);             /* card B's directory and FAT in the cache */
	card(1, 0);                             /* B -> (C) -> A, unseen */
	check("card A back unseen: mkdir /sd2/d", mv_mkdir("/sd2/d", 0755), 0);
	check_s("  /sd2 is card A, with d", list("/sd2"), "a.txt new.txt w.txt d");
	check("  info: changes 3", vinfo(2) == 0 && vi.changes == 3, 1);
	__mv_fs_media_poll_us = 100000;

	/* the same through an open file: its write that reaches the disk is refused, the file goes stale, card B
	 * gets nothing of it */
	int32_t fl = mv_open("/sd2/l.txt", MV_O_WRONLY | MV_O_CREAT, 0644);
	check("card A: open /sd2/l.txt, write 100 bytes (held)", fl >= 0 && mv_write(fl, buf, 100) == 100, 1);
	__mv_fs_media_poll_us = 0xFFFFFFFFu;
	card(2, 0);                             /* A -> B, unseen */
	check("card B unseen: write 1900 more: MV_ESTALE", mv_write(fl, buf, 1900), MV_ESTALE);
	check("  close: 0", mv_close(fl), 0);
	check("  info: changes 4", vinfo(2) == 0 && vi.changes == 4, 1);
	__mv_fs_media_poll_us = 100000;
	card(1, 1);
	check_s("card A again", cat("/sd2/a.txt"), "card A");

	/* the card is pulled out, then put back */
	media_seen("sd2 eject");
	check("card out: stat /sd2/a.txt: MV_ENOMEDIUM", mv_stat("/sd2/a.txt", &st), MV_ENOMEDIUM);
	check_s("  / lists /disk, /ram", list("/"), "disk ram");
	check("  info: not present, changes 6", vinfo(2) == 0 && vi.flags == MV_VOL_REMOVABLE && vi.changes == 6, 1);
	check("  mkdir /sd2/e: MV_ENOMEDIUM", mv_mkdir("/sd2/e", 0755), MV_ENOMEDIUM);
	media_seen("sd2 insert");
	check_s("card back: /sd2/a.txt", cat("/sd2/a.txt"), "card A");

	/* another image in the OSD */
	int32_t fi = mv_open("/disk/hello.txt", MV_O_RDONLY, 0);
	media_seen("disk swap");
	check("another image: its file: MV_ESTALE", mv_read(fi, buf, 1), MV_ESTALE);
	mv_close(fi);
	check_s("  /disk/other.txt", cat("/disk/other.txt"), "the other image");
	check("  info: changes 1", vinfo(1) == 0 && vi.changes == 1, 1);
	check_s("  label", vi.label, "O3FSB");
	check("  write /disk/o.txt", put("/disk/o.txt", "on B"), 0);
	media_seen("disk swap");
	check_s("the first image back: /disk/hello.txt", cat("/disk/hello.txt"), "hello from the fs task :)\n");
	check("  no /disk/o.txt", mv_stat("/disk/o.txt", &st), MV_ENOENT);
	check_s("/sd2 untouched by it", cat("/sd2/a.txt"), "card A");

	/* card C: exFAT */
	card(3, 1);
	check("card C in: info", vinfo(2), 0);
	check_s("  file system", vi.fs, "exFAT");
	check_s("  label", vi.label, "SD2C");
	check("  mkdir /sd2/Папка", mv_mkdir("/sd2/Папка", 0755), 0);
	check("  write /sd2/Папка/x.txt", put("/sd2/Папка/x.txt", "on exFAT"), 0);
	check_s("  read back", cat("/sd2/Папка/x.txt"), "on exFAT");
	st.size = sizeof st;
	check("  stat: 8 bytes", mv_stat("/sd2/ПАПКА/X.TXT", &st) == 0 && st.bytes == 8, 1);
	check("  rename into itself: MV_EINVAL", mv_rename("/sd2/Папка", "/sd2/пАПКА/в"), MV_EINVAL);
	check("  unlink", mv_unlink("/sd2/Папка/x.txt"), 0);
	check("  put it back", put("/sd2/Папка/y.txt", "y"), 0);
	check_s("  /sd2", list("/sd2"), "Папка");

	check("every BLK transfer ended by its interrupt", (long)__mv_fs_blk_timeouts, 0);
	check("memory back", sram_free(), m0);
	check("fs ends", __mv_fs_quit(), 0);
	say("O3SD2 END %d WRONG\n", bad);
	return bad;
}
