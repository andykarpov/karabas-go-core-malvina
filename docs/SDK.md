# Malvina SDK — программы на C

SDK — это всё, что нужно, чтобы написать для Malvina программу на C, собрать её на ПК, проверить в эмуляторе и запустить на плате.
Состав:

- кросс-компилятор gcc для обычного 68000;
- C-библиотека picolibc;
- `libmv` — слой железа (экран, окна, блиттер, ввод, звук, MIDI, диск, часы, прерывания);
- `libmvfs` — файлы на FAT;
- шаблон проекта и примеры.

Описание регистров — в [HW.md](HW.md). Здесь — то, что видит программа.

Весь код в этом документе взят из файлов `sdk/examples/…` и `sdk/template/…`. `sdk/tools/docsync.py` проверяет, что он совпадает с файлами.
`make check` собирает каждый пример и запускает его в эмуляторе, а вывод сравнивает с `expect.txt`, иногда ещё кадр и байты MIDI.

## Что поставить

Ubuntu 24.04:

```
sudo apt install gcc-m68k-linux-gnu binutils-m68k-linux-gnu meson ninja-build python3 mtools dosfstools libpng-dev git
```

При первой сборке SDK (`make -C sdk`) скачивается и собирается picolibc 1.8.12. Это около 30 с, тег проверяется по коммиту.
Libgcc для 68000 SDK собирает сам из исходников в `sdk/third_party`: в Ubuntu она для 68020+.

## Быстрый старт

Скопируйте `sdk/template` куда угодно и укажите в Makefile путь к `sdk/`:

<!-- file: sdk/template/Makefile -->
```make
# A Malvina program. Copy this directory anywhere, set SDK to the SDK (the sdk/ directory of the core
# repository), rename PROG, write the code. make / make run / make disk / make clean (sdk/mk/program.mk).
SDK  ?= ../sdk
PROG := myprog
include $(SDK)/mk/program.mk
```

<!-- file: sdk/template/main.c -->
```c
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
```

| команда | что делает |
|---|---|
| `make` | собирает `build/myprog.mvx`: все `.c` и `.S` из каталога |
| `make run` | запускает программу в эмуляторе. Вывод `printf` — в терминал, последний кадр — в `build/myprog.png`; аргументы эмулятора задаются в `RUN_ARGS` |
| `make disk` | делает `build/disk.img`: FAT16 на 32 МБ, в которой программа лежит как `AUTORUN.MVX` |
| `make clean` | удаляет `build/` |

Чтобы запустить на плате, положите `.mvx` в корень образа диска и подключите образ в меню ядра (OSD, пункт «Disk»).
Подойдёт свой образ: `mcopy -i disk.img build/myprog.mvx ::`. Подойдёт и карта в картридере.

## Как запускаются программы

Загрузочный ROM — это загрузчик. После сброса он ищет на диске (FAT16 или FAT32) файл `/AUTORUN.MVX` и запускает его через секунду; Esc за эту секунду открывает меню, F8 (и пока программа читается) — запуск системы в безопасном режиме.
Если такого файла нет, загрузчик показывает меню из `.mvx` корня. Управление:

- стрелки и Enter, либо цифры 1–9 — запуск;
- F5 — перечитать диск. Подмену образа того же размера загрузчик сам не замечает: флага смены носителя у диска нет.

Программа, которая закончилась, возвращается в меню, и курсор стоит на ней. AUTORUN снова запускается только после сброса.
Отладочная консоль показывает тот же список, а также что загружено и с каким кодом программа закончилась.

Программа — файл `.mvx`: заголовок в 32 байта и образ. Его делает `sdk/tools/mkmvx.py` из ELF, слинкованного по `sdk/ld/mvx.ld`.

| адрес | что |
|---|---|
| `000000–0003FF` | векторы. Программа ставит свои: `crt0` копирует таблицу и выключает оверлей ROM |
| `000400–00FFDF` | загрузчик (его данные и стек); пока программа работает, свободно, но не трогайте: туда возвращается ROM |
| `00FFE0–00FFFF` | почтовый ящик загрузчика: код выхода программы, картинка загрузки, безопасный режим (`00FFF8`, О28), какая система запущена (`00FFFC`, О31) |
| `010000–…` | программа: код, данные, bss |
| `…–3EFFFF` | куча (`malloc`) — от конца bss до стека |
| `3F0000–3FFFFF` | стек, 64 КБ |

`crt0` по порядку:

1. ставит стек;
2. копирует векторы в `000000`;
3. очищает bss;
4. вызывает конструкторы;
5. вызывает `main()`;
6. передаёт результат в `exit()`. Она вызывает функции `atexit` и сбрасывает незакрытые `FILE`.

Затем `_exit` из libmv:

1. закрывает файлы libmvfs;
2. останавливает таймер, прерывания и звук;
3. ждёт до 20 мс, пока уйдут байты MIDI, чтобы последний note-off не потерялся;
4. уходит в ROM.

Так же кончаются `return` из `main`, `exit()` и `abort()`.

Исключения (адресная ошибка, деление на ноль, неизвестная инструкция) вызывают слабую функцию `mv_exception(vector, pc)`. По умолчанию она печатает в консоль `EXC`, вектор и адрес и останавливается.

## Консоль

`printf`, `puts` и `fprintf(stderr, …)` пишут в отладочную консоль: на плате это последовательный порт USB, в эмуляторе — терминал.
`getchar` и `scanf` читают клавиатуру.

<!-- file: sdk/examples/hello/hello.c -->
```c
/* The smallest program: printf goes to the debug console (USB serial on the board, the terminal in
 * the emulator); returning from main goes back to the loader. */
#include <stdio.h>

int main(void)
{
	printf("Hello from Malvina!\n");
	for (int i = 1; i <= 3; i++) printf("%d x %d = %d\n", i, i, i * i);
	printf("pi = %.6f\n", 3.14159265358979);
	return 0;
}
```

## Экран и окна

Экран 800×600 или 640×480. Изображение собирается на лету из 8 аппаратных окон и 4 спрайтов, кадрового буфера нет.
Окно показывает поверхность — прямоугольник пикселей в видеопамяти (32 МБ). Позицию, прозрачность и тень окна меняет запись пары регистров, сами пиксели не копируются.

Рисует блиттер: заливка, вертикальный градиент, копирование (простое, с ключевым цветом, с альфой) и текст.
Операции ставятся в очередь. Перед чтением пикселей процессором и перед показом нужен `mv_blit_wait()`.

Цвет задаётся в виде `0xAARRGGBB`; если альфа меньше FF, цвет смешивается с фоном. Координаты отсекаются по поверхности, рисовать за краем можно.
Шрифты — DejaVu Sans 13 px, обычный и жирный, со сглаживанием, латиница и кириллица, строки в UTF-8.

<!-- file: sdk/examples/window/window.c -->
```c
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
```

Регистры окон доступны только на запись. Последние заданные значения возвращает `mv_win_get()`.
Видеопамять раздаёт простой распределитель снизу: `mv_vram_alloc()` и `mv_vram_free_all()`. Верхние 2 МБ заняты SDK под шрифты и курсор.
Писать в видеопамять процессором (`mv_vram_write`) медленно. Картинку загружают из SRAM вызовом `mv_upload()`, дальше рисует блиттер.

## Клавиатура и мышь

События приходят в порядке нажатий. В событии клавиши есть:

- код USB HID (`MV_KEY_*`);
- модификаторы на момент нажатия;
- символ в раскладке US.

В событии мыши есть сдвиг, кнопки, колесо и положение указателя в пределах экрана.

<!-- file: sdk/examples/input/input.c -->
```c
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
```

## Время и прерывания

`mv_us()` возвращает микросекунды от сброса, `mv_frame()` — кадры (60 в секунду). `mv_wait_frame()` ждёт начала гашения.
Источники прерываний — INPUT, BLK, VBL, BLIT, TIMER, SND. Обработчик ставится вызовом `mv_irq_set()`, периодический таймер — `mv_timer()`.
Обработчик работает в прерывании, поэтому он должен быть коротким. Общие переменные объявляйте `volatile`.

<!-- file: sdk/examples/timer/timer.c -->
```c
/* Interrupts: a 1 kHz TIMER handler and the VBL (frame) handler counting for one second. */
#include <stdio.h>
#include "mv.h"

static volatile uint32_t ticks, frames;
static void on_timer(void) { ticks++; }
static void on_vbl(void) { frames++; }

int main(void)
{
	mv_timer(1000, on_timer);
	mv_irq_set(MV_IRQ_VBL, on_vbl);
	uint32_t t0 = mv_us();
	while (mv_us() - t0 < 1000000) ;
	mv_timer(0, 0);
	mv_irq_set(MV_IRQ_VBL, 0);
	printf("1 s: timer %s, frames %s\n", ticks >= 998 && ticks <= 1000 ? "~1000" : "wrong",
	       frames >= 59 && frames <= 61 ? "~60" : "wrong");
	return 0;
}
```

## Звук

Звук стерео, 16 бит, 48 кГц. Его можно подавать двумя способами:

- `mv_snd_write()` дописывает кадры в FIFO и ждёт, если места нет;
- колбэк в `mv_snd_start()` сам доливает кадры, когда FIFO пустеет, а программа тем временем свободна.

Одновременно оба способа использовать нельзя. Счётчик опустошений FIFO возвращает `mv_snd_underruns()`.

<!-- file: sdk/examples/sound/sound.c -->
```c
/* Sound by callback: the SND interrupt asks for more frames when the FIFO runs low; here a 440 Hz
 * sine (from a table) for half a second, then a 660 Hz one. The program meanwhile is free. */
#include <stdio.h>
#include <math.h>
#include "mv.h"

static int16_t sine[256];
static uint32_t phase, step;                    /* 8.24 fixed point position in the table */

static void fill(int16_t *lr, int frames, void *user)
{
	(void)user;
	for (int i = 0; i < frames; i++) {
		int16_t v = sine[phase >> 24];
		phase += step;
		lr[2 * i] = v; lr[2 * i + 1] = v;
	}
}

static uint32_t step_for(int hz) { return (uint32_t)((double)hz * 256.0 * 16777216.0 / MV_SND_RATE); }

int main(void)
{
	for (int i = 0; i < 256; i++) sine[i] = (int16_t)(8000.0 * sin(i * 2 * M_PI / 256));
	step = step_for(440);
	uint16_t u0 = mv_snd_underruns();
	mv_snd_start(fill, 0);
	for (int i = 0; i < 30; i++) mv_wait_frame();
	step = step_for(660);
	for (int i = 0; i < 30; i++) mv_wait_frame();
	mv_snd_stop();
	printf("played 1 s, underruns %d\n", (uint16_t)(mv_snd_underruns() - u0));
	return 0;
}
```

## MIDI

Встроенный синтезатор SAM2695 (General MIDI) получает байты через `mv_midi_send()`. Есть обёртки: note on, note off, program change.

<!-- file: sdk/examples/midi/midi.c -->
```c
/* MIDI out to the on-board synthesizer (SAM2695, General MIDI): a C major arpeggio on a piano. */
#include <stdio.h>
#include "mv.h"

int main(void)
{
	static const int notes[] = { 60, 64, 67, 72 };
	mv_midi_program(0, 0);                          /* acoustic grand piano */
	for (int i = 0; i < 4; i++) {
		mv_midi_note_on(0, notes[i], 100);
		mv_delay_us(250000);
		mv_midi_note_off(0, notes[i]);
	}
	printf("4 notes sent\n");
	return 0;
}
```

## Диск: блоки

Диск — образ, подключённый в OSD; сектор 512 байт. Буфер должен лежать в SRAM и начинаться с чётного адреса.
Если запрос выходит за конец диска, возвращается ошибка. Ошибки — отрицательные коды `MV_E*`.

<!-- file: sdk/examples/disk/disk.c -->
```c
/* Disk blocks: the image mounted in the OSD ("Disk"), 512-byte sectors. Reads sector 0, writes the
 * last sector and reads it back. (Files come with the file system library, not with libmv.) */
#include <stdio.h>
#include <string.h>
#include "mv.h"

static uint8_t buf[2 * MV_SECTOR];

int main(void)
{
	if (!mv_blk_present()) { printf("no disk\n"); return 1; }
	uint32_t n = mv_blk_sectors();
	printf("disk: %lu sectors (%lu KB)\n", (unsigned long)n, (unsigned long)(n / 2));
	if (mv_blk_read(0, buf, 1)) { printf("read error\n"); return 1; }
	printf("sector 0: %02x %02x %02x %02x ...\n", buf[0], buf[1], buf[2], buf[3]);
	for (int i = 0; i < MV_SECTOR; i++) buf[i] = (uint8_t)(i ^ 0x5A);
	int r = mv_blk_write(n - 1, buf, 1);
	memset(buf, 0, MV_SECTOR);
	r |= mv_blk_read(n - 1, buf + MV_SECTOR, 1);
	int same = 1;
	for (int i = 0; i < MV_SECTOR; i++) if (buf[MV_SECTOR + i] != (uint8_t)(i ^ 0x5A)) same = 0;
	printf("write + read back: %s\n", r == 0 && same ? "ok" : "FAILED");
	printf("past the end: %d\n", mv_blk_read(n, buf, 1));
	return 0;
}
```

## Файлы

Подключите `mvfs.h`. Работают `fopen`, `fread`, `fwrite`, `fprintf`, `fgets`, `fseek`, `remove`, `rename`, `stat`, `mkdir`, `chdir`, `getcwd`.
Поддерживаются FAT16 и FAT32 (exFAT нет), длинные имена в UTF-8, в том числе кириллица. Одновременно можно открыть до 8 файлов.
Список каталога и прочее, что есть только в FAT (свободное место, метка, форматирование), — через саму FatFs (`ff.h`: `f_opendir`, `f_readdir`, `f_getfree`, `f_mkfs`).
Диск монтируется при первом обращении к файлу. Если программа даёт пользователю сменить образ, после смены вызовите `mvfs_unmount()`.

<!-- file: sdk/examples/files/files.c -->
```c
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
```

Образ готовится на ПК:

```
mkfs.fat -C -F 32 disk.img 262144
mcopy -i disk.img prog.mvx ::
```

Нужен образ на 256 МБ и `mcopy` для копирования файлов (`mdir` и `mtype` — для проверки).
`make fstest` проверяет запись: Malvina пишет файлы, а ПК читает их через mtools побайтно и проверяет образ `fsck.fat`.

## Часы

RTC на плате ведёт MCU. `mv_rtc_get()` и `mv_rtc_set()` работают с полями даты и времени. На тех же часах работают `time()`, `gettimeofday()` и `clock_gettime()` (`CLOCK_REALTIME`, `CLOCK_MONOTONIC`), а значит и `localtime` и `strftime`.

<!-- file: sdk/examples/clock/clock.c -->
```c
/* The clock: the board's real-time clock (kept by the MCU), and the C library's time() / localtime /
 * strftime on top of it. */
#include <stdio.h>
#include <time.h>
#include "mv.h"

int main(void)
{
	mv_time_t t;
	mv_rtc_get(&t);
	time_t now = time(0);
	struct tm *tm = gmtime(&now);
	char s[64];
	strftime(s, sizeof s, "%Y-%m-%d %H:%M:%S", tm);
	/* the output here does not depend on the date: it says whether the two agree */
	int same = tm->tm_year + 1900 == t.year && tm->tm_mon + 1 == t.month && tm->tm_mday == t.day && tm->tm_hour == t.hour;
	printf("rtc and time() agree: %s\n", same ? "yes" : "no");
	printf("year plausible: %s\n", t.year >= 2024 && t.year <= 2099 ? "yes" : "no");
	(void)s;   /* printf("%s\n", s) prints the time */
	return 0;
}
```

## C-библиотека и скорость

Есть почти вся стандартная библиотека picolibc: stdio, строки, `malloc`, `qsort`, `setjmp`, `strtod`, libm. `printf` и `strtod` точны: круговое преобразование `%.17g` ↔ `strtod` даёт то же число.
Одно отличие от glibc сделано в picolibc намеренно: печатаются кратчайшие цифры, которые дают то же число, а дальше нули (`%.17g` от 0.1 — `0.1`).

Чисел с плавающей точкой у 68000 нет: `float` и `double` считаются программно, точно по IEEE. Цены ниже — для 68000 на 25 МГц; TG68K на плате быстрее примерно в 2,3 раза.

| операция | время |
|---|---|
| сложение `double` | 35 мкс |
| умножение `double` | 176 мкс |
| деление `double` | 172 мкс |
| деление `float` | 43 мкс |
| `sin()` | ~1,6 мс |
| `printf("%d")` | 0,31 мс |
| `printf("%lld")` | 0,69 мс |
| `printf("%.14g")` | 2,3 мс |
| `strtod` | 0,8 мс |

Отсюда правило: в циклах на каждый пиксель или звуковой отсчёт используйте целые числа, фиксированную точку и таблицы. Так сделано в примере звука: таблица синуса, фаза 8.24.

## Отладка

Эмулятор (`src/emu/build/malvina-emu`, собирается `make -C src/emu`) работает без окна и пишет кадры в PNG. Флаги:

| флаг | что делает |
|---|---|
| `--load prog.mvx` | запуск программы без ROM |
| `--rom build/sdk/loader.rom --disk disk.img --no-eot` | весь путь через загрузчик |
| `--frames N` | длина прогона в кадрах |
| `--script файл` | нажатия клавиш и движения мыши по кадрам; формат в начале `src/emu/main.c` |
| `--shot N:file.png`, `--final-shot file.png` | снимки экрана |
| `--wav out.wav`, `--midi out.txt` | звук и байты MIDI |
| `--prof out.txt` | число исполнений по адресам; `sdk/tools/prof.py prog.elf out.txt` сводит его в таблицу по функциям |
| `--stats` | эмулированное время и пиксели блиттера по операциям (в stderr) |

Конец программы (байт EOT в консоль) останавливает эмулятор, если не задан `--no-eot`.
Эмулятор и RTL сверяются: тесты из `src/sim/soc/run_soc.sh` гоняют тот же код на TG68K в Verilator.

## Правила

- Перед чтением пикселей процессором и перед показом поверхности — `mv_blit_wait()`.
- Обработчики прерываний короткие. Общие с программой переменные — `volatile`.
- Буферы диска — в SRAM, с чётного адреса.
- Не трогайте память ниже `010000`: туда возвращается загрузчик.
- В горячих циклах никакой плавающей точки.

## Лицензии

Сторонний код и его лицензии перечислены в [sdk/THIRD_PARTY.md](../sdk/THIRD_PARTY.md): picolibc (BSD), FatFs (BSD-стиль), куски libgcc из gcc (GPL с исключением GCC Runtime Library) и compiler-rt (Apache 2.0 с исключением LLVM).

**Свою программу или игру для Malvina можно выпускать под любой лицензией**: открытой или закрытой, с исходниками или
без, бесплатно или за деньги. Свой код Malvina — под GPL 3.0, но для того, что SDK добавляет в программу (запуск,
`libmv`, заголовки, таблицы импорта), и для вызовов системы действует исключение
[sdk/LICENSE-EXCEPTION.txt](../sdk/LICENSE-EXCEPTION.txt). Шаблоны и примеры копируйте и меняйте свободно. Под GPL остаётся
программа, в которую взят другой код Malvina: ядро, окна, `ui`, готовые программы.

Лицензии стороннего кода из SDK на саму программу тоже не распространяются, но при раздаче бинарников нужно соблюдать условия BSD-лицензий о сохранении копирайтов: они перечислены там же.
