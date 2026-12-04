# Malvina emulator (host build). make -> build/malvina-emu
CC ?= gcc
CFLAGS ?= -O2 -g -Wall -Wextra
B := build
MUS := musashi
OBJS := $(B)/main.o $(B)/gdb.o $(B)/machine.o $(B)/gpu.o $(B)/snd.o $(B)/m68kcpu.o $(B)/m68kops.o $(B)/m68kdasm.o $(B)/softfloat.o

all: $(B)/malvina-emu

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

$(B)/%.o: %.c malvina.h gdb.h | $(B)
	$(CC) $(CFLAGS) -I$(MUS) -I$(B) -c -o $@ $<

$(B):
	mkdir -p $(B)

clean:
	rm -rf build

.PHONY: all clean
