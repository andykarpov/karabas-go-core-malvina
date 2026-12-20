/* Malvina OS: kernel call numbers (TRAP #0, d0). Private to the kernel and exec: not part of the ABI.
 * Included by C and by assembler. */
#ifndef MV_KCALLS_H
#define MV_KCALLS_H
#define K_YIELD      0
#define K_SPAWN      1
#define K_EXIT       2
#define K_REAP       3
#define K_KILL       4
#define K_INFO       5
#define K_LIST       6
#define K_PRIORITY   7
#define K_SIGALLOC   8
#define K_SIGFREE    9
#define K_SIGNAL    10
#define K_WAIT      11
#define K_SIGCHECK  12
#define K_ALLOC     13
#define K_FREE      14
#define K_REALLOC   15
#define K_MEMGIVE   16
#define K_MEMINFO   17
#define K_OSINFO    18
#define K_DEBUG     19
#define K_PORT_CREATE 20
#define K_PORT_DELETE 21
#define K_PORT_FIND 22
#define K_PORT_SIGNAL 23
#define K_MSG_PUT   24
#define K_MSG_GET   25
#define K_MSG_REPLY 26
#define K_SEM_CREATE 27
#define K_SEM_DELETE 28
#define K_SEM_OBTAIN 29
#define K_SEM_TRY   30
#define K_SEM_RELEASE 31
#define K_VALLOC    32
#define K_VFREE     33
#define K_TIMER_START 34
#define K_TIMER_STOP 35
#define K_CLOCK     36
#define K_CLOCKSET  37
#define K_PEXIT     38
#define K_DETACH    39              /* exec: a child process nobody will wait for (MV_EXEC_DETACH) */
#define K_BOOTPIC   40              /* wm: the boot screen's video memory (О8, include/mv/hw.h MV_BOOT_PIC) */
#define K_PROCCPU   41              /* О10.2 (correction 83): the CPU time of a process, cheap (mv_proc_cpu) */
#define K_BOOT      42              /* dos's mv_boot (correction 91): a bare program (MVX1) instead of the system */
#define K_SHUTDOWN      43              /* dos's mv_shutdown (correction 96): the system ends: the last screen, a restart */
#define K_NCALLS    44
#endif
