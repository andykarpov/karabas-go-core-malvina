/* the starter's words; its letters: startfont.c, made by
 *   src/tools/mkfont.py LiberationSans-Regular.ttf 14 start_font sdk/os/start/startfont.c --chars "<the words here and of
 *   os/pics/bootlook.h BOOT_S_SAFE, digits, .?>" */
#include "font.h"
extern const mv_font_t start_font;
#define START_S_FAIL " did not start. Starting the one before, "
#define START_S_FAIL_RU " \320\275\320\265 \320\267\320\260\320\277\321\203\321\201\321\202\320\270\320\273\320\260\321\201\321\214. \320\222\320\272\320\273\321\216\321\207\320\260\321\216 \320\277\321\200\320\265\320\266\320\275\321\216\321\216, "   /* не запустилась. Включаю прежнюю, */
