/* A Malvina program from the template: a window with a title and a text, a key ends it. */
#include <stdio.h>
#include "mv.h"

int main(void)
{
	mv_video_mode(MV_MODE_800x600);
	mv_backcol(0x203040);

	mv_surf_t s;
	if (mv_surf_alloc(&s, 320, 120)) return 1;
	mv_gradv(&s, 0, 0, 320, 24, 0xFF4A6FA5, 0xFF2F4E7E);               /* title bar */
	mv_fill(&s, 0, 24, 320, 96, 0xFFF4F1EC);
	mv_text(&s, &mv_font_bold, 10, 5, "My program", 0xFFFFFFFF);
	mv_text(&s, &mv_font_ui, 16, 50, "Привет! Press a key.", 0xFF202020);
	mv_blit_wait();

	mv_win_t w = { .x = 240, .y = 240, .surf = s, .fmt = MV_FMT_RGB565, .alpha = 255, .shadow = 1, .visible = 1 };
	mv_win_set(0, &w);

	printf("myprog: waiting for a key\n");                              /* the debug console */
	int c = mv_getchar();
	printf("myprog: key '%c', bye\n", c);
	return 0;                                                           /* back to the boot ROM */
}
