/* Malvina emulator: gdb remote stub (gdb.c) */
#ifndef MALVINA_GDB_H
#define MALVINA_GDB_H
int gdb_listen(int port);       /* waits for gdb; the machine starts stopped */
int gdb_execute(int cycles);    /* m68k_execute, with breakpoints / steps / Ctrl+C while gdb is attached */
int gdb_attached(void);
void gdb_finish(void);          /* the run ends: "exited" to gdb */
#endif
