#pragma once
#include <stddef.h>
#include <stdint.h>

/* SMBABI02 metadata declares the host ABI, not a firmware SHA256. Imports
 * resolve through frozen smb_host_slots.def slots before module execution. */
#define SMB_MODULE_MAGIC 0x31424d53u
struct SmbModule {
    uint32_t magic;
    uint32_t bytes;
    void (*prepare)(const char *share);
    int (*run)();
    void (*stop)();
};
int smb_module_check_image(void *image, size_t size);
bool smb_module_bind_image(void *image, size_t size);
bool smb_module_attach(int handle);
bool smb_module_detach(int handle);
