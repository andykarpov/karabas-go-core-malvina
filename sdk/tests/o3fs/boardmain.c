/* О3.8 o3board, the first task of the OS image, ON THE BOARD (Mini G, firmware with the two-disk mode):
 * AUTORUN.MVX of image A (/malvina_o3a.img, tests/o3fs/mk_board_img.sh). SD2 is only READ (the card in the
 * slot holds the user's files). The host changes the image when the console asks ("BOARD <step>"):
 *   SWAP B     mount disk /malvina_o3b.img      SWAP A   mount disk /malvina_o3a.img
 *   EJECT      eject disk                        INSERT   mount disk /malvina_o3a.img
 *   SWAP B UNSEEN  mount disk /malvina_o3b.img (fs does not look: the firmware's latch refuses the write)
 * Each change must reach fs as a new medium WITHOUT a reset of the machine (a reset would start the loader
 * on image B, which has no AUTORUN): this program goes on through all of them. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "fs.h"

void __mv_kdebug(const char *s);
mv_err_t __mv_fs_quit(void);
extern uint32_t __mv_fs_blk_timeouts, __mv_fs_blk_errors, __mv_fs_media_poll_us;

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
static struct mv_volume vi;
static int32_t vinfo(uint32_t id) { memset(&vi, 0, sizeof vi); vi.size = sizeof vi; return mv_volume_info(id, &vi); }

/* the host changes the medium: wait until fs counts the change (or 120 s) */
static int step(const char *what)
{
	vinfo(1);
	uint32_t c0 = vi.changes;
	say("BOARD %s\n", what);
#ifdef O3BOARD_EMU      /* a rehearsal in the emulator (--disk A --disk-alt B --sd2 card): it changes the image itself */
	say("EMU MEDIA disk %s\n", !strcmp(what, "EJECT") ? "eject" : !strcmp(what, "INSERT") ? "insert" : "swap");
#endif
	uint64_t t0 = mv_time_us();
	while (mv_time_us() - t0 < 120000000u) {
		mv_sleep_us(200000);
		vinfo(1);
		if (vi.changes != c0) { say("  seen after %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000)); return 1; }
	}
	return 0;
}

static uint8_t buf[16384];

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	uint32_t ids[4] = { 0 };
	check("mv_volumes: /disk, /sd2, /ram (the two-disk mode)", mv_volumes(ids, 4), 3);
	check("/disk: info", vinfo(1), 0);
	check("  present", (vi.flags & MV_VOL_PRESENT) != 0, 1);
	check_s("  file system", vi.fs, "FAT16");
	check_s("/disk/A.TXT: image A", cat("/disk/A.TXT"), "A");

	/* SD2: read only */
	check("/sd2: info", vinfo(2), 0);
	say("/sd2: flags %lx, %s, label '%s', %lu MB, %lu MB free, changes %lu\n", (unsigned long)vi.flags, vi.fs, vi.label,
	    (unsigned long)(vi.total_bytes >> 20), (unsigned long)(vi.free_bytes >> 20), (unsigned long)vi.changes);
	int card = (vi.flags & MV_VOL_PRESENT) != 0;
	check("  a card is in", card, 1);
	if (card) {
		int32_t dd = mv_opendir("/sd2");
		check("  open the root", dd >= 0, 1);
		char big[300] = "";
		uint64_t big_n = 0;
		int n = 0;
		struct mv_dirent e;
		while (dd >= 0) {
			e.size = sizeof e;
			if (mv_readdir(dd, &e)) break;
			if (n++ < 12) say("    %s%s %lu\n", e.name, (e.mode & MV_S_IFMT) == MV_S_IFDIR ? "/" : "", (unsigned long)e.bytes);
			if ((e.mode & MV_S_IFMT) == MV_S_IFREG && e.bytes > big_n) { big_n = e.bytes; snprintf(big, sizeof big, "/sd2/%s", e.name); }
		}
		if (dd >= 0) mv_close(dd);
		say("  %d entries in the root\n", n);
		if (big_n) {
			uint32_t want = big_n > 1048576 ? 1048576 : (uint32_t)big_n, got = 0;
			int32_t fd = mv_open(big, MV_O_RDONLY, 0);
			check("  open its biggest file", fd >= 0, 1);
			uint64_t t0 = mv_time_us();
			while (fd >= 0 && got < want) {
				int32_t r = mv_read(fd, buf, want - got > sizeof buf ? sizeof buf : want - got);
				if (r <= 0) break;
				got += (uint32_t)r;
			}
			uint64_t us = mv_time_us() - t0;
			if (fd >= 0) mv_close(fd);
			check("  read it (up to 1 MB)", got, want);
			say("cost: /sd2 read %lu bytes in %lu ms: %lu KB/s\n", (unsigned long)got, (unsigned long)(us / 1000),
			    (unsigned long)(us ? (uint64_t)got * 1000000u / 1024u / us : 0));
		}
	}

	/* the image: write, read back, speed */
	for (uint32_t i = 0; i < sizeof buf; i++) buf[i] = (uint8_t)(i * 7 + 3);
	int32_t fd = mv_open("/disk/W.BIN", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	uint64_t t0 = mv_time_us();
	int wok = fd >= 0;
	for (int k = 0; wok && k < 7; k++) wok = mv_write(fd, buf, sizeof buf) == (int32_t)sizeof buf;
	if (fd >= 0) mv_close(fd);
	uint64_t us = mv_time_us() - t0;
	check("/disk: write 112 KB", wok, 1);
	say("cost: /disk write %u bytes in %lu ms\n", 7u * (unsigned)sizeof buf, (unsigned long)(us / 1000));
	fd = mv_open("/disk/W.BIN", MV_O_RDONLY, 0);
	int rok = fd >= 0;
	t0 = mv_time_us();
	for (int k = 0; rok && k < 7; k++) {
		memset(buf, 0, sizeof buf);
		rok = mv_read(fd, buf, sizeof buf) == (int32_t)sizeof buf;
		for (uint32_t i = 0; rok && i < sizeof buf; i++) rok = buf[i] == (uint8_t)(i * 7 + 3);
	}
	us = mv_time_us() - t0;
	if (fd >= 0) mv_close(fd);
	check("  read back the same", rok, 1);
	say("cost: /disk read %u bytes in %lu ms\n", 7u * (unsigned)sizeof buf, (unsigned long)(us / 1000));
	check("  unlink", mv_unlink("/disk/W.BIN"), 0);

	/* the image changes under the running machine */
	check("SWAP B: fs sees a new image", step("SWAP B"), 1);
	check_s("  /disk/B.TXT: image B", cat("/disk/B.TXT"), "B");
	check_s("  no A.TXT there", cat("/disk/A.TXT"), "(-2)");
	check("  write on image B (the latch lifted by fs)", put("/disk/W.TXT", "written on B"), 0);
	check_s("  read back", cat("/disk/W.TXT"), "written on B");
	check("SWAP A", step("SWAP A"), 1);
	check_s("  /disk/A.TXT: image A", cat("/disk/A.TXT"), "A");
	check("EJECT", step("EJECT"), 1);
	vinfo(1);
	check("  /disk: no medium", (vi.flags & MV_VOL_PRESENT) != 0, 0);
	check("  open fails", mv_open("/disk/A.TXT", MV_O_RDONLY, 0) < 0, 1);
	check("INSERT", step("INSERT"), 1);
	check_s("  /disk/A.TXT again", cat("/disk/A.TXT"), "A");
	check("  write after the insert", put("/disk/W.TXT", "on A"), 0);
	check_s("  read back", cat("/disk/W.TXT"), "on A");

	/* a change fs has not looked for: the firmware refuses the first write (the latch, an error answer that
	 * kg_l2_img asks again 3 times, then sdc_error); fs reads the service sector, sees image B, writes there.
	 * Nothing may read the service sector between the change and the write (mv_volume_info does) */
	__mv_fs_media_poll_us = 0xFFFFFFFFu;
	check_s("unseen: /disk/A.TXT in the cache", cat("/disk/A.TXT"), "A");
	vinfo(1);
	uint32_t c0 = vi.changes;
	say("BOARD SWAP B UNSEEN\n");
#ifdef O3BOARD_EMU
	say("EMU MEDIA disk swap\n");
	mv_sleep_us(200000);        /* the emulator acts on the line when the console drains it */
#else
	mv_sleep_us(15000000);      /* the host's swap took 1.3-1.7 s */
#endif
	uint32_t e0 = __mv_fs_blk_errors;
	uint64_t tw = mv_time_us();
	check("  mkdir /disk/U: refused, fs finds image B, makes it there", mv_mkdir("/disk/U", 0755), 0);
	say("  the refused write and the call again: %lu ms\n", (unsigned long)((mv_time_us() - tw) / 1000));
	check("  the write was refused (a BLK error)", __mv_fs_blk_errors - e0 >= 1, 1);
	vinfo(1);
	check("  the change counted", vi.changes, c0 + 1);
	check_s("  /disk/B.TXT: image B", cat("/disk/B.TXT"), "B");
	struct mv_stat su = { sizeof su };
	check("  /disk/U on B, a directory", mv_stat("/disk/U", &su) == 0 && (su.mode & MV_S_IFMT) == MV_S_IFDIR, 1);
	check_s("  no A.TXT", cat("/disk/A.TXT"), "(-2)");
	__mv_fs_media_poll_us = 100000;
	check("SWAP A (the end on image A)", step("SWAP A"), 1);
	check_s("  /disk/A.TXT", cat("/disk/A.TXT"), "A");

	check("every BLK transfer ended by its interrupt", (long)__mv_fs_blk_timeouts, 0);
	check("fs ends", __mv_fs_quit(), 0);
	say("O3BOARD END %d WRONG\n", bad);
	return bad;
}
