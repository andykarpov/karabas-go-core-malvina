/* О51: the calls of the OS that apps/games/gamepak.c makes, on the PC */
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#define MV_O_RDONLY 0
#define MV_SEEK_SET 0
#define MV_EIO (-5)
#define MV_ENOMEM (-12)
#define MV_EINVAL (-22)
extern int gp_nomem, gp_open_now, gp_held;
static inline int32_t mv_open(const char *p, uint32_t f, uint32_t m) { (void)f; (void)m; int d = open(p, O_RDONLY); if (d >= 0) gp_open_now++; return d < 0 ? -2 : d; }
static inline int32_t mv_read(int32_t d, void *b, uint32_t n) { return (int32_t)read(d, b, n); }
static inline int32_t mv_seek(int32_t d, int64_t at, int32_t w, int64_t *pos) { (void)w; (void)pos; return lseek(d, at, SEEK_SET) < 0 ? -22 : 0; }
static inline void mv_close(int32_t d) { close(d); gp_open_now--; }
static inline void *mv_alloc(uint32_t n, uint32_t f) { (void)f; if (gp_nomem) return 0; gp_held++; return malloc(n); }
static inline void mv_free(void *p) { free(p); gp_held--; }
