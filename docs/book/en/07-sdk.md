# SDK

The SDK is everything needed to write a program for Malvina in C, build it on a PC, check it in the emulator and
move it to the board. It lives in `sdk/` of the core repository: no compiler of your own is needed, and the SDK
builds its libraries, headers and the boot ROM itself.

## What to install

Ubuntu 24.04:

```
sudo apt install gcc-m68k-linux-gnu binutils-m68k-linux-gnu meson ninja-build python3 python3-pil mtools \
    dosfstools libpng-dev git make
```

For the emulator in a window also `libsdl2-dev`, for the debugger `gdb-multiarch`. On its first build the SDK
downloads and builds picolibc 1.8.12; libgcc for the plain 68000 it builds from the sources in `sdk/third_party`
(Ubuntu's is for the 68020 and later, so the system's `-lgcc` never fits).

## Two kinds of programs

| | OS program | program without the OS |
|---|---|---|
| file | MVX2 (`.mvx`), usually in `/Programs` | MVX (`.mvx`) in the disk's root |
| started by | the OS: Files, the Dock, the menu, the Terminal | the boot ROM: `/AUTORUN.MVX` or the menu on Esc |
| what it has | windows, `ui`, files, network, sound: the OS libraries; libc through slots | the whole machine: `libmv` writes the registers itself |
| template | `sdk/template-app`, rules `sdk/mk/app.mk` | `sdk/template`, rules `sdk/mk/program.mk` |

Almost always you want an OS program: it runs beside the others, in its own window. A program without the OS is
for hardware tests, demos and games that need the whole machine; the last section of the chapter is about it.

## The first program

Copy `sdk/template-app` anywhere and set the path to `sdk/` in the `Makefile`:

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

`PROG` is the file name, `NAME` the name in the top bar, the menus and Alt+Tab, `LIBS` the OS libraries the
program calls besides `exec`, `dos` and `c` (out of `gfx wm ui snd locale net`). You can also set `ICON`, a PNG
48 × 48 (another size is scaled), `VERSION`, the version for the window "About" (`os/include/about.h`), `SRCS`, the list of `.c` files (by default all in the folder), and `CFLAGS_EXTRA`.

The program is a window with a text and two buttons:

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

![The template's program after one press of More](../img/en/app-template.png)

The targets:

| command | what it does |
|---|---|
| `make` | `build/<PROG>.mvx` |
| `make disk` | `build/disk.img`: the system image with the program in `/Programs` and first in the Dock |
| `make shot` | no window: the image boots in the emulator, the program is started from the Terminal, the frame is `build/shot.png` |
| `make run` | the emulator in a window with `build/disk.img`: live keyboard, mouse and sound |
| `make clean` | removes `build/` |

The program goes to the board one of two ways: the whole `build/disk.img` is put on the card as
`/malvina/disk.img`, or only the `.mvx` is copied to `/Programs` of your own image (with a card reader or `mcopy`).
`make -C sdk apptemplatetest` in `make check` builds the template as an outside project and compares its window
with a reference.

## How an OS program is built

`app.mk` does what the OS's own rules in `sdk/Makefile` do:

1. **Compiling**: gcc for the 68000 with the OS's picolibc headers and the libraries' headers (`exec.h`,
   `wm.h`…), which `sdk/tools/mklib.py` makes from the `.def` files.
2. **Linking**: `ld` by `sdk/ld/os_mvx2.ld` from address 0, keeping the relocations: `crt0.o`, the program's
   objects, the static part of libc (`libcstatic.a`: `getopt`, `lldiv` and what cannot be called through a slot)
   and `*_imports.ld`, the libraries' functions as import symbols.
3. **MVX2**: `sdk/tools/mkmvx2.py` turns the ELF into MVX2: the relocations, the list of imports, for each library
   the highest slot the program needs (its version), the name, flags, icon. Options: `--name`, `--gui` (its own
   window, not the Terminal), `--icon`, `--opens "txt md:open"` (which files the program opens from Files),
   `--group internet | media | utilities` (the group in the menu "Programs"; none: in the list itself; `GROUP` in the `Makefile`).

At the start the OS loader puts the program into free memory, fixes the relocations, opens the libraries it needs
and writes in the slot addresses. A library newer than needed fits; an older one ends the start with `MV_ELIBBAD`.

## Texts in other languages

A program keeps its own strings in English and takes the translation from the catalog
`/System/Locale/<language>/<name>.cat`. The macros of `sdk/os/include/l10n.h`:

- `T(12, "Open")`: text 12 from the catalog, and without one the English;
- `P(14, n, "object", "objects")`: a number with the word's form (Russian has three forms: 14, 15, 16);
- `TS` and `TT`: the same for static tables.

At its start the program opens the catalog: `l10n_cat = mv_cat_open("hello");` (`locale` is needed in `LIBS`). A
catalog is text: over each line its English original, under it the number and the translation.
`sdk/tools/catcheck.py ru ru.cat main.c --update` writes it again from the code, keeping the translations done, and
finds forgotten, extra and stale lines. If `ru.cat` lies beside the `Makefile`, `make disk` puts it into the image
as `/System/Locale/ru/<PROG>.cat`.

## The dark theme and the small font

The system draws the elements of `ui` in the chosen theme by itself. What the program draws by its own hand goes through
`sdk/os/include/theme.h`:

```c
#include "theme.h"
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)         /* the light colour, the dark one */

th_take();                                      /* at the start, before any drawing */
th_font(&r13, 0, 13, 0);                        /* 11 pixels with the small font */
while (run) {
	int got = mv_event(&e, MV_FOREVER) == 1;
	if (th_new()) { fonts(); draw_all(); }  /* another theme: open the fonts, draw again */
```

The dark theme's colours are there too: `TD_PAGE`, `TD_FIELD`, `TD_TXT`, `TD_LINE` and others. Write them with `TH()` where
you draw, not in a static table: there the colour is chosen only once. Such a program needs a system version that has
`mv_look`.

## The emulator

`make -C src/emu` builds `src/emu/build/malvina-emu`: it runs without a window, writes frames to PNG and sound to
WAV. `make -C src/emu win` builds `malvina-emu-win` with the screen in a window, live keyboard, mouse and sound. The
main options:

| option | what it does |
|---|---|
| `--rom build/sdk/loader.rom --disk image` | the machine's whole way: the ROM, the image's `/AUTORUN.MVX`, the OS |
| `--sd2 image` | the second card, `/sd2` |
| `--frames N` | the run's length in frames (60 a second) |
| `--script file` | keys and the mouse by frame: `frame key down HID_code`, `frame key up HID_code`, `frame mouse dx dy buttons` |
| `--shot N:file.png`, `--final-shot file.png` | screenshots |
| `--wav out.wav`, `--midi out.txt` | the sound and the MIDI bytes |
| `--esp-net`, `--zifi` | the Wi-Fi modules: the emulator's connections go to the PC's network |
| `--gdb PORT` | a gdb stub: the emulator waits until `gdb-multiarch` connects |
| `--prof file`, `--prof-task NAME` | how many times each address ran (the whole machine or one OS task); `sdk/tools/prof.py` sums it by function |

A script that types a text is made by `sdk/tools/typekeys.py FRAME "text"`: that is how `make shot` types the
program's path in the Terminal. The machine's debug console (what the kernel and the loaders write) goes to the
emulator's stdout.

## Debugging

- **`printf`.** For a program started from the Terminal, `stdout` and `stderr` are that Terminal: `make shot`
  starts it just so, and the output shows in the frame.
- **A crash.** If a program crashes (an address error, an unknown instruction, a stack overflow), the OS ends its
  whole process and the others go on. The kernel writes `CRASH task N 'name': reason at address` and the registers
  to the debug console; the exit code and the crash address are also given by `mv_task_info`. An OS program is
  loaded at any address while its ELF is linked from zero: to find the crash place in `build/<PROG>.elf`
  (`m68k-linux-gnu-objdump -d`), subtract the load address, which is `printf("%p", (void *)main)` at the program's
  start minus the address of `main` in the ELF.
- **gdb.** `--gdb 1234`, then in `gdb-multiarch`: `target remote :1234`. The symbols of an OS program are loaded
  with the same offset: `add-symbol-file build/<PROG>.elf -o offset`.
- **Speed.** `--prof` with `prof.py` shows where the time goes; the 68000 has no floating point, so in loops over
  pixels or sound samples integers, fixed point and tables are better.

## Tests and mutants

The whole OS is checked in the emulator. `make -C sdk check CHECK_J=3` runs all tests, about a minute and a half; a
test whose inputs did not change since its last green run is skipped (`CHECK_FORCE=1` runs all). Each test is a
program or a script in `sdk/tests/<name>`: it starts the OS with an image, does something with the keys and the
mouse, and compares the console output, the files on the image and the frames with references.

The tests are checked by mutants: a test's `run.sh` lists `mutant` lines, each an edit of an OS source by `sed`
that the test must notice. `make -C sdk mutants` runs the mutants of the files changed against master; `MUT_ALL=1`
all of them (long). `tests/mutscan.py` checks that each mutant still changes its source.

`make check` also has: the examples without the OS, the book's check (`bookcheck.py`), the API headers for gcc and
vbcc (`apicheck`), the translation catalogs (`catcheck`) and the code in the documents (`docsync.py`).

## The vbcc compiler

The OS libraries can be called from vbcc programs too: gcc and vbcc agree on calls and structure layouts
(`make -C sdk apicheck`, `abitest`), and libc for vbcc is built separately (`libcstaticv.a`). vbcc is not in
Ubuntu: it is built in `build/vbcc-dl` (as `docs/OS-PLAN.md` says). The template knows only gcc so far; vbcc
programs are built by rules in `sdk/Makefile` (their examples: `o2proc`).

## Programs without the OS

Such a program is started by the boot ROM: after a reset it loads `/AUTORUN.MVX`, and Esc in the first second shows
the menu of the `.mvx` files in the disk's root. The program gets the whole machine: `libmv` gives the screen, the
compositor's windows, the blitter, input, sound, MIDI, the disk, the clock, interrupts; `libmvfs` files on FAT;
picolibc as in the OS. It ends by going back to the ROM's menu.
From Malvina it can be started in Files (Enter, then Start) or by `mv_boot`: the system stops, and the program gets
the same machine as from the ROM.

The template is `sdk/template` (`make`, `make run` in the emulator, `make disk` an image with the program as
`AUTORUN.MVX`), the examples are in `sdk/examples`: `hello`, `window`, `input`, `timer`, `sound`, `midi`, `disk`,
`files`, `clock`. The full description of `libmv` with examples is `docs/SDK.md` (in Russian); `make -C sdk check`
runs each example and compares its output.
