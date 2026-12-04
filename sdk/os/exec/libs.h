/* Malvina OS exec (О2): the library registry (libs.c), shared with proc.c. Private to exec. */
#ifndef MV_LIBS_H
#define MV_LIBS_H
#include <stdint.h>
#include "os/types.h"
#include "mvx2load.h"

/* a file of the OS (until О3: the pack in the OS image) */
const uint8_t *__mv_file(const char *path, uint32_t *size);

/* a task / process that is still running (not ended, not freed); reads the kernel's table (k_pub) */
int __mv_alive(mv_tid_t id);

/* the library `id` with at least `slots` slots for the process `proc`: loaded if needed (by the calling
 * task, preemptible), referenced by proc. The registry index, or MV_ELIBBAD / MV_ENOEXEC / MV_ENOMEM. */
int32_t __mv_lib_get(uint8_t id, uint16_t slots, mv_tid_t proc);
const struct mvx2_lib *__mv_lib_find(uint8_t id, void *ctx);   /* a loaded library (mvx2_env.find) */
/* the OS's start: load the resident library <name>.lib (c) with no holder; 0, or MV_E* (MV_EINVAL: not
 * resident, it would go at the next gc) */
int32_t __mv_lib_preload(const char *name);
/* drop the references of ended processes, unload what nobody uses (also after a reap: proc.c) */
void __mv_lib_gc(void);
/* for tests: libraries in the registry (built-in, loaded and being loaded) and loads done so far */
int32_t __mv_lib_loaded(uint32_t *loads);
#endif
