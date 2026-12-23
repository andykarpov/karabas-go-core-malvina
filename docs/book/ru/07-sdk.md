# SDK

SDK — всё, что нужно, чтобы написать программу для Malvina на C, собрать её на ПК, проверить в эмуляторе и
перенести на плату. Он лежит в `sdk/` репозитория ядра: компилятор свой брать не нужно, а библиотеки, заголовки и
загрузочное ПЗУ SDK собирает сам.

## Что поставить

Ubuntu 24.04:

```
sudo apt install gcc-m68k-linux-gnu binutils-m68k-linux-gnu meson ninja-build python3 python3-pil mtools \
    dosfstools libpng-dev git make
```

Для эмулятора в окне — ещё `libsdl2-dev`, для отладчика — `gdb-multiarch`. При первой сборке SDK скачивает и
собирает picolibc 1.8.12; libgcc для обычного 68000 он собирает из исходников в `sdk/third_party` (в Ubuntu она для
68020 и новее, поэтому `-lgcc` из системы не годится никогда).

## Два вида программ

| | программа ОС | программа без ОС |
|---|---|---|
| файл | MVX2 (`.mvx`), обычно в `/Programs` | MVX (`.mvx`) в корне диска |
| кто запускает | ОС: Файлы, Dock, меню, Терминал | загрузочное ПЗУ: `/AUTORUN.MVX` или меню по Esc |
| что доступно | окна, `ui`, файлы, сеть, звук — библиотеки ОС; libc по слотам | вся машина: `libmv` пишет регистры сама |
| шаблон | `sdk/template-app`, правила `sdk/mk/app.mk` | `sdk/template`, правила `sdk/mk/program.mk` |

Почти всегда нужна программа ОС: она работает рядом с другими, в своём окне. Программа без ОС — для тестов железа,
демо и игр, которым нужна вся машина; о ней — последний раздел главы.

## Первая программа

Скопируйте `sdk/template-app` куда угодно и укажите в `Makefile` путь к `sdk/`:

<!-- file: sdk/template-app/Makefile -->
```make
# A Malvina OS program. Copy this directory anywhere, set SDK to the SDK (the sdk/ directory of the core repository),
# rename PROG, write the code. make / make disk / make run / make shot / make clean (sdk/mk/app.mk).
SDK  ?= ..
PROG := Hello
NAME := Hello
LIBS := gfx wm ui
include $(SDK)/mk/app.mk
```

`PROG` — имя файла, `NAME` — имя в верхней строке, меню и Alt+Tab, `LIBS` — библиотеки ОС, которые программа
зовёт сверх `exec`, `dos` и `c` (из `gfx wm ui snd locale net`). Ещё можно задать `ICON` — PNG 48 × 48 (другой
размер будет масштабирован), `VERSION` — версия для окна «О программе» (`os/include/about.h`), `SRCS` — список `.c` (по умолчанию все в папке), `CFLAGS_EXTRA`.

Программа — окно с текстом и двумя кнопками:

<!-- file: sdk/template-app/main.c -->
```c
/* A Malvina OS program from the template: a window with a text and two buttons; More counts, Close, Esc or the window's
 * close button end it. */
#include <stdio.h>
#include "exec.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"

#define W 300
#define H 120

int main(void)
{
	struct mv_win_new n = { .size = sizeof n, .title = "Hello", .x = MV_WIN_CENTER, .y = MV_WIN_CENTER, .w = W, .h = H,
	                        .flags = MV_WIN_DECOR, .format = MV_FMT_RGB565, .alpha = 255 };
	mv_win_t *w = mv_win_open(&n);
	if (!w) return 1;
	mv_fill(mv_win_surface(w), 0, 0xFFF7F7F7u);         /* the page: the elements are drawn on it */
	mv_ui_t *u = mv_ui_new(w);
	if (!u) return 1;

	struct mv_ui_item label = { .size = sizeof label, .kind = MV_UI_LABEL, .x = 16, .y = 20, .w = W - 32,
	                            .text = "Hello from a Malvina program." };
	struct mv_ui_item more = { .size = sizeof more, .kind = MV_UI_BUTTON, .flags = MV_UI_DEFAULT,
	                           .x = W - 196, .y = H - 44, .w = 84, .text = "More" };
	struct mv_ui_item close = { .size = sizeof close, .kind = MV_UI_BUTTON, .flags = MV_UI_CANCEL,
	                            .x = W - 100, .y = H - 44, .w = 84, .text = "Close" };
	int32_t id_label = mv_ui_add(u, &label), id_more = mv_ui_add(u, &more), id_close = mv_ui_add(u, &close);
	mv_ui_draw(u);
	mv_win_update(w, 0);

	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	int count = 0;
	for (;;) {
		int got = mv_event(&e, mv_ui_timeout(u));        /* 1 an event, 0 the set's tick, < 0 Ctrl+C */
		if (got < 0) break;
		if (mv_ui_event(u, got ? &e : 0, &a) == 1 && a.what == MV_UI_PRESS) {
			if (a.id == id_close) break;
			if (a.id == id_more) {
				char t[48];
				snprintf(t, sizeof t, "More pressed: %d", ++count);
				mv_ui_text(u, id_label, t);       /* the element draws itself again */
			}
		}
		if (got && e.type == MV_EV_CLOSE) break;
	}
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
```

![Программа из шаблона после одного нажатия More](../img/ru/app-template.png)

Цели:

| команда | что делает |
|---|---|
| `make` | `build/<PROG>.mvx` |
| `make disk` | `build/disk.img`: образ системы с программой в `/Programs` и первой в Dock |
| `make shot` | без окна: образ грузится в эмуляторе, программа запускается из Терминала, кадр — `build/shot.png` |
| `make run` | эмулятор в окне с `build/disk.img`: живые клавиатура, мышь и звук |
| `make clean` | удалить `build/` |

На плату программу переносят двумя путями: весь `build/disk.img` кладут на карту как `/malvina/disk.img`, или
копируют только `.mvx` в `/Programs` своего образа (кардридером или `mcopy`). `make -C sdk apptemplatetest` в
`make check` собирает шаблон как чужой проект и сверяет его окно с эталоном.

## Как собирается программа ОС

`app.mk` делает то же, что правила самой ОС в `sdk/Makefile`:

1. **Компиляция** — gcc для 68000 с заголовками picolibc ОС и заголовками библиотек (`exec.h`, `wm.h`…), которые
   `sdk/tools/mklib.py` делает из `.def`.
2. **Сборка** — `ld` по `sdk/ld/os_mvx2.ld` с адреса 0 и с сохранёнными перемещениями: `crt0.o`, объекты
   программы, статическая часть libc (`libcstatic.a`: `getopt`, `lldiv` и то, что нельзя звать по слоту) и
   `*_imports.ld` — функции библиотек как символы импорта.
3. **MVX2** — `sdk/tools/mkmvx2.py` переводит ELF в MVX2: перемещения, список импортов, для каждой библиотеки —
   старший слот, который программе нужен (её версия), имя, флаги, значок. Ключи: `--name`, `--gui` (своё окно, а не
   Терминал), `--icon`, `--opens "txt md:open"` (какие файлы программа открывает из Файлов),
   `--group internet | media | utilities` (группа в меню «Программы»; без ключа — в самом списке; в `Makefile` — `GROUP`).

При запуске загрузчик ОС кладёт программу в свободную память, правит перемещения, открывает нужные библиотеки и
вписывает адреса слотов. Библиотека старше, чем нужно, подходит; младше — запуск кончается `MV_ELIBBAD`.

## Тексты на других языках

Свои строки программа держит по-английски, а перевод берёт из каталога `/System/Locale/<язык>/<имя>.cat`. Макросы
`sdk/os/include/l10n.h`:

- `T(12, "Open")` — текст 12 из каталога, а без него — английский;
- `P(14, n, "object", "objects")` — число с формой слова (в русском три формы: 14, 15, 16);
- `TS` и `TT` — то же для статических таблиц.

В начале программа открывает каталог: `l10n_cat = mv_cat_open("hello");` (нужна `locale` в `LIBS`). Каталог —
текст: над каждой строкой её английский оригинал, ниже номер и перевод. `sdk/tools/catcheck.py ru ru.cat main.c
--update` пишет его заново по коду, оставляя готовые переводы, и находит забытые, лишние и устаревшие строки. Если
рядом с `Makefile` лежит `ru.cat`, `make disk` кладёт его в образ как `/System/Locale/ru/<PROG>.cat`.

## Тёмная тема и мелкий шрифт

Элементы `ui` система рисует в выбранной теме сама. Что программа рисует своими руками, переводит `sdk/os/include/theme.h`:

```c
#include "theme.h"
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)         /* светлый цвет и тёмный */

th_take();                                      /* в начале, до первого рисования */
th_font(&r13, 0, 13, 0);                        /* с мелким шрифтом — 11 пикселей */
while (run) {
	int got = mv_event(&e, MV_FOREVER) == 1;
	if (th_new()) { fonts(); draw_all(); }  /* тему сменили: открыть шрифты и нарисовать заново */
```

Цвета тёмной темы — `TD_PAGE`, `TD_FIELD`, `TD_TXT`, `TD_LINE` и другие оттуда же. Пишите их через `TH()` в каждом
месте рисования, а не в статической таблице: там цвет выберется один раз. Такой программе нужна версия системы, в которой
есть `mv_look`.

## Эмулятор

`make -C src/emu` собирает `src/emu/build/malvina-emu`: он работает без окна, пишет кадры в PNG и звук в WAV.
`make -C src/emu win` — `malvina-emu-win` с экраном в окне, живыми клавиатурой, мышью и звуком. Главные ключи:

| ключ | что делает |
|---|---|
| `--rom build/sdk/loader.rom --disk образ` | весь путь машины: ПЗУ, `/AUTORUN.MVX` образа, ОС |
| `--sd2 образ` | вторая карта, `/sd2` |
| `--frames N` | длина прогона в кадрах (60 в секунду) |
| `--script файл` | клавиши и мышь по кадрам: `кадр key down код_HID`, `кадр key up код_HID`, `кадр mouse dx dy кнопки` |
| `--shot N:файл.png`, `--final-shot файл.png` | снимки экрана |
| `--wav out.wav`, `--midi out.txt` | звук и байты MIDI |
| `--esp-net`, `--zifi` | модули Wi-Fi: соединения эмулятора идут в сеть ПК |
| `--gdb PORT` | заглушка gdb: эмулятор стоит, пока не подключится `gdb-multiarch` |
| `--prof файл`, `--prof-task ИМЯ` | сколько раз исполнен каждый адрес (вся машина или одна задача ОС); `sdk/tools/prof.py` сводит по функциям |

Сценарий для набора текста делает `sdk/tools/typekeys.py КАДР "текст"`: так `make shot` набирает путь программы в
Терминале. Отладочная консоль машины (что пишут ядро и загрузчик) идёт в stdout эмулятора.

## Отладка

- **`printf`.** У программы, запущенной из Терминала, `stdout` и `stderr` — этот Терминал: `make shot` запускает её
  именно так, и вывод виден на кадре.
- **Сбой.** Если программа падает (адресная ошибка, неизвестная инструкция, переполнение стека), ОС кончает весь
  её процесс, а остальные работают дальше. Ядро пишет в отладочную консоль `CRASH task N 'имя': причина at адрес`
  и регистры; код выхода и адрес сбоя видны и через `mv_task_info`. Программа ОС грузится с любого адреса, а ELF
  собран с нуля: чтобы найти место сбоя в `build/<PROG>.elf` (`m68k-linux-gnu-objdump -d`), вычтите адрес загрузки —
  его покажет `printf("%p", (void *)main)` в начале программы минус адрес `main` в ELF.
- **gdb.** `--gdb 1234`, затем в `gdb-multiarch`: `target remote :1234`. Символы программы ОС загружаются с тем же
  сдвигом: `add-symbol-file build/<PROG>.elf -o сдвиг`.
- **Скорость.** `--prof` с `prof.py` показывает, где уходит время; у 68000 нет плавающей точки, поэтому в циклах
  по точкам или звуковым отсчётам лучше целые числа, фиксированная точка и таблицы.

## Тесты и мутанты

Вся ОС проверяется в эмуляторе. `make -C sdk check CHECK_J=3` гоняет все тесты, около полутора минут; тест, чьи
входы не менялись с последнего зелёного прогона, пропускается (`CHECK_FORCE=1` — гонять все). Каждый тест —
программа или сценарий в `sdk/tests/<имя>`: он запускает ОС с образом, делает что-то клавишами и мышью и сверяет
вывод консоли, файлы на образе и кадры с эталонами.

Тесты проверяются мутантами: `run.sh` теста перечисляет строки `mutant`, каждая — правка исходника ОС через `sed`,
которую тест обязан заметить. `make -C sdk mutants` гоняет мутантов файлов, изменённых против master; `MUT_ALL=1` —
всех (долго). `tests/mutscan.py` проверяет, что каждый мутант ещё меняет исходник.

Ещё в `make check`: примеры без ОС, проверка книги (`bookcheck.py`), заголовков API для gcc и vbcc (`apicheck`),
каталогов переводов (`catcheck`) и кода в документах (`docsync.py`).

## Компилятор vbcc

Библиотеки ОС можно звать и из программ vbcc: соглашение о вызовах и раскладка структур у gcc и vbcc совпадают
(`make -C sdk apicheck`, `abitest`), а libc для vbcc собрана отдельно (`libcstaticv.a`). vbcc не входит в Ubuntu:
его собирают в `build/vbcc-dl` (так написано в `docs/OS-PLAN.md`). Шаблон пока умеет только gcc; программы vbcc
собираются правилами в `sdk/Makefile` (их примеры — `o2proc`).

## Программы без ОС

Такую программу запускает загрузочное ПЗУ: после сброса оно грузит `/AUTORUN.MVX`, а Esc в первую секунду
показывает меню `.mvx` корня диска. Программа получает всю машину: `libmv` — экран, окна композитора, блиттер, ввод,
звук, MIDI, диск, часы, прерывания; `libmvfs` — файлы на FAT; picolibc — как в ОС. Она кончается возвратом в меню ПЗУ.
Из Malvina её можно запустить в «Файлах» (Enter, потом «Запустить») или вызовом `mv_boot`: система останавливается,
программа получает такую же машину, как от ПЗУ.

Шаблон — `sdk/template` (`make`, `make run` — в эмуляторе, `make disk` — образ с программой как `AUTORUN.MVX`),
примеры — `sdk/examples`: `hello`, `window`, `input`, `timer`, `sound`, `midi`, `disk`, `files`, `clock`. Подробное
описание `libmv` с примерами — `docs/SDK.md`; `make -C sdk check` запускает каждый пример и сверяет его вывод.
