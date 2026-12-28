#pragma once
#include <errno.h>
#ifdef __cplusplus
extern "C" {
#endif
/* SDK errno is TLS. Its ELF symbol is an offset, never an absolute pointer.
 * Ask firmware for the calling task's errno instead of importing that offset. */
int *smb_module_errno(void);
#ifdef __cplusplus
}
#endif
#undef errno
#define errno (*smb_module_errno())

#ifdef SMB_ELF_MODULE
// Give the VFS callback a stable C ABI name instead of a C++ mangled import.
#ifdef __cplusplus
#include "vfs_request.h"
extern "C" bool smb_host_vfs_command(uint8_t, const uint8_t *, uint32_t,
    uint32_t, uint8_t *, const uint8_t **, uint32_t *);
#define vfs_command_sync smb_host_vfs_command
#endif
#include <stdlib.h>
#include <string.h>
#include "esp_heap_caps.h"
/* Small libc allocations otherwise prefer internal SRAM. SMB metadata must
 * not consume the scarce DMA-capable heap needed by the Wi-Fi RX driver.
 * Do not fall back to internal memory when external RAM is exhausted. */
static inline __attribute__((always_inline)) void *smb_psram_malloc(size_t size) {
    return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}
static inline __attribute__((always_inline)) void *smb_psram_calloc(size_t count, size_t size) {
    return heap_caps_calloc(count, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}
static inline __attribute__((always_inline)) void *smb_psram_realloc(void *ptr, size_t size) {
    return heap_caps_realloc(ptr, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}
static inline __attribute__((always_inline)) char *smb_psram_strdup(const char *text) {
    size_t size = strlen(text) + 1;
    char *copy = (char *)smb_psram_malloc(size);
    if (copy) memcpy(copy, text, size);
    return copy;
}
#define malloc smb_psram_malloc
#define calloc smb_psram_calloc
#define realloc smb_psram_realloc
#define strdup smb_psram_strdup
#endif
