#pragma once
#include <stddef.h>
#include <stdint.h>

/* Append-only slots. Incompatible signatures, SDK structures or calling
 * conventions require a new major. v1: little-endian Xtensa windowed ABI,
 * 32-bit pointers/size_t, ESP-IDF 6.1 newlib/lwIP socket ABI. Not a promise
 * of compatibility across SDKs. Bind symbolic slots before module entry. */
#define SMB_HOST_ABI_MAGIC 0x31494241u
#define SMB_HOST_ABI_MAJOR 1u
#define SMB_HOST_ABI_MINOR 1u
#define SMB_HOST_IMPORT_BASE 0xf1000000u
struct SmbHostApi {
    uint32_t magic, major, minor, count;
    const void *const *functions;
};
const SmbHostApi *smb_host_api();
// 0 ordinary ELF, 1 compatible SMB ELF, -1 rejected. Validate before writes.
int smb_resolve_image(void *image, size_t size, const SmbHostApi *api, bool bind);
