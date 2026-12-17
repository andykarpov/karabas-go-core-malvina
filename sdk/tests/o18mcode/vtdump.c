/* О18 o18mcode: the bytes a program wrote to its terminal (stdin) through apps/term/vt.c, the screen out: per row
 * "T <text>" (trailing blanks cut) and "F <colours>" (a hex digit a cell: its foreground 0-15, '.' a blank cell); last
 * "C x y v" the cursor and whether it is shown, "R top bottom" the scroll region (1-based).   vtdump COLS ROWS < bytes */
#include <stdio.h>
#include <stdlib.h>
#include "vt.h"

int main(int argc, char **argv)
{
	static struct vt V;
	int cols = argc > 2 ? atoi(argv[1]) : 80, rows = argc > 2 ? atoi(argv[2]) : 25;
	void *mem = malloc(vt_size());
	vt_init(&V, mem, cols, rows);
	static uint8_t b[1 << 22];
	size_t n;
	while ((n = fread(b, 1, sizeof b, stdin)) > 0) vt_write(&V, b, (uint32_t)n);
	for (int r = 0; r < rows; r++) {
		const struct vt_cell *c = vt_line(&V, r, 0);
		char t[VT_MAXC * 3 + 1], f[VT_MAXC + 1];
		int k = 0, end = 0, fk = 0, fend = 0;
		for (int i = 0; i < cols; i++) {
			uint32_t u = c[i].ch;
			if (u < 0x80) t[k++] = (char)u;
			else if (u < 0x800) { t[k++] = (char)(0xC0 | u >> 6); t[k++] = (char)(0x80 | (u & 63)); }
			else { t[k++] = (char)(0xE0 | u >> 12); t[k++] = (char)(0x80 | (u >> 6 & 63)); t[k++] = (char)(0x80 | (u & 63)); }
			if (u != ' ') { end = k; fend = fk + 1; }
			f[fk++] = u == ' ' ? '.' : "0123456789abcdef"[c[i].fg & 15];
		}
		t[end] = 0;
		f[fend] = 0;
		printf("T %s\nF %s\n", t, f);
	}
	printf("C %d %d %d\nR %d %d\n", V.cx, V.cy, V.cursor_on, V.st + 1, V.sb + 1);
	return 0;
}
