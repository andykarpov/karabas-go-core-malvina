#pragma once

// SPI-side half of the VFS bridge (see project plan, "Phase 2"). Turns an
// SMB2 filesystem callback (from vfs_bridge.cpp) into one request/response
// round trip over the existing SPI-slave protocol, answered by whatever is
// polling ESP_CMD_VFS_POLL on the Z80 side - a hardcoded test responder for
// now (test_spi_esp32), the real Wild Commander plugin once vfs.asm is
// ported (Phase 3).
//
// Wire format (all multi-byte fields little-endian; this is our own
// convention for now, not yet matched to vfs.asm's - revisit when porting
// it in Phase 3):
//
// Request (from ESP_CMD_VFS_GET_REQUEST_DATA), path-based ops
// (STAT/OPEN/DELETE/MKDIR/RMDIR/READDIR):
//   u8  op            (VFS_OP_*)
//   u16 path_len
//   u8  path[path_len]  (WC CP866, no NUL terminator; SMB converts at boundary)
//
// Request, handle-based ops:
//   READ:  u8 op, u32 handle, u64 offset, u32 size
//   WRITE: u8 op, u32 handle, u64 offset, u32 size, u8 data[size]
//   CLOSE: u8 op, u32 handle
//
// Result (to ESP_CMD_VFS_SUBMIT_RESULT): status travels in ESP_REG_VFS_STATUS
// (0 = success), separate from the DMA payload below, which on error is empty:
//   STAT:            u8 is_dir, u64 size
//   READDIR:         u16 count, then count * { u8 name_len, u8 name[name_len], u8 is_dir, u64 size }
//   OPEN:            u32 handle
//   READ:            u8 data[N]           (N inferred from the transfer size)
//   WRITE:           u32 written
//   CLOSE/DELETE/MKDIR/RMDIR: (empty)

#include <stdint.h>
#include <stddef.h>

#define VFS_REQUEST_MAX  15872 // 15 KiB payload + header, rounded to 512-byte DMA sectors.
// Result buffer is sized to DMA_BUF_SIZE (spi_slave.h, 16384) inside
// vfs_request.cpp - not redeclared here to avoid a second source of truth.

void vfs_request_init();

// Called from the SMB2 server task (vfs_bridge.cpp) for every filesystem
// operation. Builds the request payload, blocks until the Z80 side answers
// via ESP_CMD_VFS_SUBMIT_RESULT (or times out), and returns the raw result
// bytes. Returns false on timeout (no answer within timeout_ms); *out_data
// is only valid until the next call to vfs_command_sync (single shared
// buffer, single in-flight request at a time - matches this codebase's
// existing single-session philosophy).
// After a timeout, new calls are rejected until the outstanding WC result
// is drained. This recovers without restart but never mistakes that late
// result for a new request. An operation that never finishes remains blocked.
bool vfs_command_sync(uint8_t op, const uint8_t *req_payload, uint32_t req_len,
                       uint32_t timeout_ms, uint8_t *out_status,
                       const uint8_t **out_data, uint32_t *out_len);

// ---- Called from spi_slave.cpp's ISR dispatch / DREQ handlers -----------

// ESP_CMD_VFS_POLL: cheap, answered directly in the ISR.
bool vfs_spi_poll(uint8_t *out_op, uint32_t *out_size);

// DREQ_VFS_REQUEST (prepare_tx_data, transmitter task ONLY): copies the pending
// PSRAM request into internal dma_buf. Never call with cache disabled/from ISR.
// Returns the number of bytes copied.
uint32_t vfs_spi_get_request_data(uint8_t *dma_buf, uint32_t max_size);

// DREQ_VFS_RESULT (receiver task ONLY, never cache-disabled/ISR): copies the
// internal dma_buf into the PSRAM result buffer
// and wakes up the waiting vfs_command_sync() call.
void vfs_spi_submit_result(uint8_t status, const uint8_t *dma_buf, uint32_t size);

#ifdef SMB_IO_PROFILE
// Test-only event timestamps: ISR callbacks never print or allocate.
void vfs_profile_event(unsigned event);
void vfs_profile_reset();
void vfs_profile_report();
#endif
