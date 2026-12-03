/* Files: the disk image is a FAT16 / FAT32 volume (make it on the PC with mkfs.fat and copy files with
 * mcopy, or with any card reader). The C library's stdio works on it: fopen, fprintf, fgets, fseek;
 * names may be long and in UTF-8 (Cyrillic too). The directory listing uses FatFs (ff.h) itself. */
#include <stdio.h>
#include <sys/stat.h>
#include "mvfs.h"     /* FatFs (ff.h) for the directory listing */

int main(void)
{
	FILE *f = fopen("hello.txt", "w");
	if (!f) { perror("hello.txt"); return 1; }
	fprintf(f, "Привет из Malvina!\n");
	for (int i = 1; i <= 3; i++) fprintf(f, "line %d\n", i);
	fclose(f);

	f = fopen("hello.txt", "r");
	char line[80];
	while (fgets(line, sizeof line, f)) printf("read: %s", line);
	fclose(f);

	mkdir("Музыка", 0);
	rename("hello.txt", "Музыка/привет.txt");

	DIR d;
	FILINFO fi;
	f_opendir(&d, "/Музыка");
	while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) printf("Музыка/%s: %lu bytes\n", fi.fname, (unsigned long)fi.fsize);
	f_closedir(&d);
	return 0;
}
