/* О7.4 o7mod: the same cases on the PC with upstream micromod: "MOD <file> <rate> <channels> <sum>" as modmain.c.
 * modref <dir> <cases> [<raw>]: also the frames to raw (stereo 16 bit big-endian, o7play); seconds 0: the whole song,
 * up to a whole 1024 (as Play.mvx mixes it). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "micromod.h"

int main(int argc, char **argv)
{
	char file[64], path[512];
	unsigned rate, secs;
	static short out[1024 * 2];
	FILE *c = argc == 3 || argc == 4 ? fopen(argv[2], "r") : 0, *raw = argc == 4 ? fopen(argv[3], "wb") : 0;
	if (!c || (argc == 4 && !raw)) { fprintf(stderr, "modref <dir> <cases.txt> [<raw>]\n"); return 2; }
	while (fscanf(c, "%63s %u %u", file, &rate, &secs) == 3) {
		snprintf(path, sizeof path, "%s/%s", argv[1], file);
		FILE *f = fopen(path, "rb");
		if (!f) { perror(path); return 1; }
		fseek(f, 0, SEEK_END);
		long sz = ftell(f);
		fseek(f, 0, SEEK_SET);
		signed char *mod = malloc(sz);
		if (fread(mod, 1, sz, f) != (size_t)sz) return 1;
		fclose(f);
		long ch = micromod_initialise(mod, rate) == 0 ? micromod_mute_channel(-1) : -1;
		uint32_t sum = 0, frames = rate * secs;
		if (!secs && ch > 0) frames = (uint32_t)(micromod_calculate_song_duration() + 1023) / 1024 * 1024;
		for (uint32_t done = 0; ch > 0 && done < frames; done += 1024) {
			memset(out, 0, sizeof out);
			micromod_get_audio(out, 1024);
			for (int k = 0; k < 2048; k++) sum = (sum << 5) - sum + (uint16_t)out[k];
			for (int k = 0; raw && k < 2048; k++) { fputc((uint16_t)out[k] >> 8, raw); fputc(out[k] & 255, raw); }
		}
		printf("MOD %s %u %ld %08lx\n", file, rate, ch, (unsigned long)sum);
		free(mod);
	}
	if (raw) fclose(raw);
	return 0;
}
