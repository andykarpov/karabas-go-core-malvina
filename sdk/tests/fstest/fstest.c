/* libmvfs check (Ф6.5), on an image the host made (mkfs.fat + mcopy of HOST.TXT); run_fstest.sh reads
 * the image back on the host with mtools: what Malvina wrote must be there, byte for byte.
 *  - read the host's file; stdio: write / append / read / seek / ftell; a 600 KB file (several clusters,
 *    odd buffer addresses); directories, a Cyrillic long name, rename, remove, stat, opendir. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>
#include "ff.h"
#include "mv.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t big[4097];
static int ctor_ran;
__attribute__((constructor)) static void ctor(void) { ctor_ran = 1; }
static void at_end(void) { printf("atexit ran\n"); }

int main(void)
{
	char line[128];
	printf("disk: %lu sectors\n", (unsigned long)mv_blk_sectors());   /* the two-disk mode too: the image's own size */
	/* the host's file */
	FILE *f = fopen("HOST.TXT", "r");
	CHECK(f, "open HOST.TXT: errno %d", errno);
	if (f) { CHECK(fgets(line, sizeof line, f) && !strcmp(line, "written by the host\n"), "HOST.TXT: '%s'", line); fclose(f); }
	/* stdio write, append, read, seek */
	f = fopen("notes.txt", "w");
	for (int i = 0; i < 100; i++) fprintf(f, "line %03d %s\n", i, i & 1 ? "odd" : "even");
	fclose(f);
	f = fopen("notes.txt", "a");
	fputs("appended\n", f);
	fclose(f);
	f = fopen("notes.txt", "r+");
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	CHECK(size == 50 * 14 + 50 * 13 + 9, "size %ld", size);   /* "line 000 even\n" 14, "... odd\n" 13, "appended\n" */
	fseek(f, 3 * 14 + 3 * 13, SEEK_SET);                /* line 6 */
	fgets(line, sizeof line, f);
	CHECK(!strcmp(line, "line 006 even\n"), "line 6: '%s'", line);
	fseek(f, 5, SEEK_SET);
	fputs("XYZ", f);                                     /* overwrite in the middle */
	fclose(f);
	printf("notes.txt: %ld bytes\n", size);
	/* a big file in odd-sized pieces from odd addresses */
	for (int i = 0; i < 4097; i++) big[i] = (uint8_t)(i * 7 + 3);
	f = fopen("big.bin", "wb");
	size_t total = 0;
	for (int k = 0; total < 600000; k++) {
		size_t n = 1 + (k * 977) % 4095;
		if (total + n > 600000) n = 600000 - total;
		fwrite(big + (k & 1), 1, n, f);
		total += n;
	}
	fclose(f);
	struct stat st;
	CHECK(!stat("big.bin", &st) && st.st_size == 600000, "big.bin size %ld", (long)st.st_size);
	f = fopen("big.bin", "rb");
	uint32_t sum = 0; size_t got = 0;
	static uint8_t rb[3001];
	size_t n;
	while ((n = fread(rb + 1, 1, 3000, f)) > 0) { for (size_t i = 0; i < n; i++) sum = sum * 31 + rb[1 + i]; got += n; }
	fclose(f);
	printf("big.bin: %lu bytes, sum %08lx\n", (unsigned long)got, (unsigned long)sum);
	/* directories, Cyrillic name, rename, remove; what a run before left (a persistent disk: the
	 * AUTORUN of the board's SD image runs after every reset) goes first */
	remove("Документы/Привет.txt");
	remove("Документы/notes2.txt");
	rmdir("Документы");
	CHECK(!mkdir("Документы", 0), "mkdir: errno %d", errno);
	f = fopen("Документы/Привет.txt", "w");
	CHECK(f, "open cyrillic: errno %d", errno);
	if (f) { fputs("Привет, Malvina!\n", f); fclose(f); }
	/* rename over an existing file; a missing source and rename(a, a) must not lose anything */
	f = fopen("Документы/notes2.txt", "w"); fputs("old target\n", f); fclose(f);
	CHECK(!rename("notes.txt", "Документы/notes2.txt"), "rename: errno %d", errno);
	CHECK(rename("nothere.txt", "Документы/notes2.txt") && errno == ENOENT, "rename of a missing file: errno %d", errno);
	CHECK(!rename("Документы/notes2.txt", "Документы/notes2.txt"), "rename(a, a): errno %d", errno);
	CHECK(!stat("Документы/notes2.txt", &st) && st.st_size == size, "after rename(a, a): size %ld", (long)st.st_size);
	CHECK(stat("notes.txt", &st) && errno == ENOENT, "notes.txt still there");
	f = fopen("tmp.del", "w"); fputs("x", f); fclose(f);
	CHECK(!remove("tmp.del"), "remove: errno %d", errno);
	CHECK(!fopen("nothere.txt", "r") && errno == ENOENT, "nothere: errno %d", errno);
	CHECK(!chdir("Документы"), "chdir: errno %d", errno);
	CHECK(getcwd(line, sizeof line) && !strcmp(line, "/Документы"), "getcwd '%s'", line);
	f = fopen("notes2.txt", "r");
	CHECK(f && fgets(line, sizeof line, f) && !strcmp(line, "line XYZ even\n"), "notes2 line 1: '%s'", line);
	if (f) fclose(f);
	chdir("/");
	/* the directory, by FatFs itself */
	DIR d; FILINFO fi;
	int count = 0;
	if (f_opendir(&d, "/Документы") == FR_OK) {
		while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) { printf("  %s %lu\n", fi.fname, (unsigned long)fi.fsize); count++; }
		f_closedir(&d);
	}
	CHECK(count == 2, "%d entries", count);
	CHECK(ctor_ran, "constructor not run");
	atexit(at_end);
	printf("FSTEST %s\n", fails ? "FAIL" : "OK");
	/* left open: exit() flushes the FILE, _exit closes the file (the host must see the bytes) */
	FILE *keep = fopen("unclosed.txt", "w");
	fputs("not closed\n", keep);
	return 0;
}
