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
#define K_NCALLS    20
#endif
