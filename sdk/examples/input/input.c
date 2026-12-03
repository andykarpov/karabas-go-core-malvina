/* Keyboard and mouse: events with the key code, modifiers and the character (US layout), mouse
 * movement and the pointer position. Ends on Esc. */
#include <stdio.h>
#include "mv.h"

int main(void)
{
	printf("press keys, move the mouse; Esc ends\n");
	for (;;) {
		mv_event_t e;
		mv_event_wait(&e);
		if (e.type == MV_EV_KEY_DOWN) {
			printf("key %02x down", e.key);
			if (e.ch >= 32 && e.ch < 127) printf(" '%c'", e.ch);
			if (e.mods & MV_MOD_SHIFT) printf(" shift");
			if (e.mods & MV_MOD_CTRL) printf(" ctrl");
			printf("\n");
			if (e.key == MV_KEY_ESC) break;
		} else if (e.type == MV_EV_KEY_UP) {
			printf("key %02x up\n", e.key);
		} else if (e.type == MV_EV_MOUSE) {
			printf("mouse %+d %+d -> %d,%d buttons %d wheel %d\n", e.dx, e.dy, e.x, e.y, e.buttons, e.wheel);
		}
	}
	return 0;
}
