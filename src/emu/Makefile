# Malvina emulator (host build). make -> build/malvina-emu
CC ?= gcc
CFLAGS ?= -O2 -g -Wall -Wextra
B := build
MUS := musashi
OBJS := $(B)/main.o $(B)/gdb.o $(B)/machine.o $(B)/gpu.o $(B)/snd.o $(B)/net.o $(B)/esp8266.o $(B)/zifi32.o $(B)/usbnet.o $(B)/m68kcpu.o $(B)/m68kops.o $(B)/m68kdasm.o $(B)/softfloat.o

all: $(B)/malvina-emu

# make win: the window build (О1.1), main.c with WITH_SDL + win.c, linked with SDL2 (libsdl2-dev);
# 'make' and the tests build only the headless malvina-emu, which needs no SDL
win: $(B)/malvina-emu-win
SDLCF = $(shell pkg-config --cflags sdl2)
SDLLIB = $(shell pkg-config --libs sdl2)
$(B)/malvina-emu-win: $(B)/main_win.o $(B)/win.o $(filter-out $(B)/main.o,$(OBJS))
	$(CC) -o $@ $^ -lpng -lm $(SDLLIB)
$(B)/main_win.o: main.c malvina.h gdb.h win.h | $(B)
	$(CC) $(CFLAGS) -DWITH_SDL -I$(MUS) -I$(B) -c -o $@ $<
$(B)/win.o: win.c malvina.h win.h | $(B)
	$(CC) $(CFLAGS) $(SDLCF) -I$(MUS) -I$(B) -c -o $@ $<

$(B)/malvina-emu: $(OBJS)
	$(CC) -o $@ $^ -lpng -lm

$(B)/m68kmake: $(MUS)/m68kmake.c | $(B)
	$(CC) -O2 -o $@ $<

$(B)/m68kops.c $(B)/m68kops.h: $(B)/m68kmake $(MUS)/m68k_in.c
	$(B)/m68kmake $(B) $(MUS)/m68k_in.c >/dev/null

MUSFLAGS := -O2 -g -w -I$(MUS) -I$(B) -include prof_hook.h -DM68K_INSTRUCTION_HOOK=M68K_OPT_SPECIFY_HANDLER \
            '-DM68K_INSTRUCTION_CALLBACK(pc)=malvina_instr_hook(pc)' \
            -DM68K_EMULATE_TRACE=M68K_OPT_ON
# trace on: TG68K takes the trace exception like a 68000 (О0 exctest); address errors stay off: TG68K
# has none either (an odd word access goes through, see docs/OS-PLAN.md)

$(B)/m68kcpu.o: $(MUS)/m68kcpu.c $(B)/m68kops.h $(MUS)/m68kconf.h $(MUS)/m68kfpu.c prof_hook.h Makefile
	$(CC) $(MUSFLAGS) -c -o $@ $<
$(B)/m68kops.o: $(B)/m68kops.c $(MUS)/m68kconf.h Makefile
	$(CC) $(MUSFLAGS) -c -o $@ $<
$(B)/m68kdasm.o: $(MUS)/m68kdasm.c $(MUS)/m68kconf.h
	$(CC) $(MUSFLAGS) -c -o $@ $<
$(B)/softfloat.o: $(MUS)/softfloat/softfloat.c
	$(CC) $(MUSFLAGS) -c -o $@ $<

$(B)/%.o: %.c malvina.h net.h gdb.h ../../sdk/os/include/os/kabi.h | $(B)
	$(CC) $(CFLAGS) -I$(MUS) -I$(B) -c -o $@ $<

$(B):
	mkdir -p $(B)

clean:
	rm -rf build

.PHONY: all win clean
