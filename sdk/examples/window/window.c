/* A window: a surface in video memory, drawn by the blitter (gradient title, text), shown as a hardware
 * layer with a soft shadow, then moved across the screen one frame at a time. Moving costs nothing:
 * only the window's position registers change, the pixels stay where they are. */
#include <stdio.h>
#include "mv.h"

int main(void)
{
	mv_video_mode(MV_MODE_800x600);
	mv_backcol(0x204060);

	mv_surf_t s;
	if (mv_surf_alloc(&s, 360, 200)) { printf("no video memory\n"); return 1; }
	mv_gradv(&s, 0, 0, s.w, 28, 0xFF4A6FA5, 0xFF2F4E7E);          /* title bar */
	mv_fill(&s, 0, 28, s.w, s.h - 28, 0xFFF4F1EC);                 /* body */
	mv_text(&s, &mv_font_bold, 12, 7, "Окно Malvina", 0xFFFFFFFF);
	mv_text(&s, &mv_font_ui, 16, 48, "Hello, world! Привет, мир!", 0xFF202020);
	mv_fill(&s, 16, 80, 120, 32, 0xFF3A7BD5);                      /* a button */
	mv_text(&s, &mv_font_bold, 16 + (120 - mv_text_width(&mv_font_bold, "OK")) / 2, 88, "OK", 0xFFFFFFFF);
	mv_blit_wait();

	mv_win_t w = { .x = 40, .y = 60, .surf = s, .fmt = MV_FMT_RGB565, .alpha = 255, .shadow = 1, .visible = 1 };
	mv_win_set(0, &w);
	for (int i = 0; i < 60; i++) {                                 /* one second of movement */
		mv_wait_frame();
		mv_win_move(0, 40 + i * 5, 60 + i * 2);
	}
	mv_wait_frame();
	printf("window at %d,%d\n", mv_win_get(0)->x, mv_win_get(0)->y);
	return 0;
}
