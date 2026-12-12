/* Б3 b3less: the bytes a program wrote to its terminal (stdin) through apps/term/vt.c, the screen out: per row
 * "T <text>" (trailing blanks cut) and, when the row has cells black on yellow (less's found words), "M <mask>"
 * ('^' those cells); "S" before the status row (light grey background); last "C x y" the cursor, "A n" the alternate
 * screen on (1) or off.   vtdump COLS ROWS < bytes */
#include <stdio.h>
#include <stdlib.h>
#include "vt.h"

int main(int argc, char **argv)
{
	static struct vt V;
	int cols = argc > 2 ? atoi(argv[1]) : 80, rows = argc > 2 ? atoi(argv[2]) : 25;
	void *mem = malloc(vt_size());
	vt_init(&V, mem, cols, rows);
	static uint8_t b[1 << 20];
	size_t n;
	while ((n = fread(b, 1, sizeof b, stdin)) > 0) vt_write(&V, b, (uint32_t)n);
	for (int r = 0; r < rows; r++) {
		const struct vt_cell *c = vt_line(&V, r, 0);
		char t[VT_MAXC * 3 + 1], m[VT_MAXC + 1];
		int k = 0, end = 0, mk = 0, mend = 0, grey = 0;
		for (int i = 0; i < cols; i++) {
			uint32_t u = c[i].ch;
			if (u < 0x80) t[k++] = (char)u;
			else if (u < 0x800) { t[k++] = (char)(0xC0 | u >> 6); t[k++] = (char)(0x80 | (u & 63)); }
			else { t[k++] = (char)(0xE0 | u >> 12); t[k++] = (char)(0x80 | (u >> 6 & 63)); t[k++] = (char)(0x80 | (u & 63)); }
			if (u != ' ') end = k;
			int hit = c[i].bg == 3 && c[i].fg == 0;
			m[mk++] = hit ? '^' : ' ';
			if (hit) mend = mk;
			if (c[i].bg == 7) grey++;
		}
		t[end] = 0;
		m[mend] = 0;
		if (grey > cols / 2) printf("S\n");
		printf("T %s\n", t);
		if (mend) printf("M %s\n", m);
	}
	printf("C %d %d\nA %d\n", V.cx, V.cy, V.alt);
	return 0;
}
