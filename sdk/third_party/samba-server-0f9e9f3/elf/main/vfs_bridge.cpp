// SMB2/3 network-share feature (see project plan). Phase 1 proved libsmb2's
// server role works end-to-end against a real Windows client using a
// hardcoded fake filesystem; Phase 3's second half (below) replaced the
// filesystem-facing handlers (create/close/read/write/query_info/
// query_directory) with real calls through vfs_command_sync() (see
// vfs_request.h) to the Z80 Wild Commander plugin (smbvfs.wmf), which
// serves the ZX Evolution's real SD card via its own FAT engine, including
// reads, writes, directories and metadata. The RPC-pipe plumbing (wkssvc/srvsvc - Explorer won't browse
// any share without it) is untouched fake/protocol-only logic, unrelated to
// the real filesystem.
//
// The handler table and its skeleton are adapted directly from libsmb2's
// own reference example, examples/smb2-server-sync.c (sahlberg/libsmb2,
// LGPL-2.1, Copyright (C) 2024 Brian Dodge), with I/O switched from stdio
// to ESP_LOG and the entry point wrapped as a FreeRTOS task instead of a
// blocking main().

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
#include <time.h> // smb2.h uses time_t without including <ctime> itself

#include "smb2.h"
#include "libsmb2.h"
#include "libsmb2-raw.h"

#include "esp_log.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include "esp_console.h"
#include "argtable3/argtable3.h"
#include "named_pipe_rpc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "esp_spi_defs.h"
#include "vfs_request.h"
#include "vfs_bridge.h"
#include "smb_name_match.h"
#include "smb_wc_encoding.h"
#include "smb_notify_state.h"
#include "smb_read_window.h"
#include "smb_stat_cache.h"
#include "wifi.h"
#include "at_uart.h"
#include "tracker.h"
#include "lwip/sockets.h"
#ifdef SMB_ELF_MODULE
#include <unistd.h>
#include <fcntl.h>
#include "smb_job_wakeup.h"
#include "smb_module.h"
#include "smb_host_job.h"
#include <atomic>
#endif

static const char *TAG = "vfs_bridge";

#ifdef SMB_PROFILE_VFS
// Test-only aggregates: includes WC/SPI/USB service time, excludes network
// delivery outside the handler. No paths or credentials are logged.
static void profile_io(bool write, uint32_t bytes, uint32_t calls,
                       int64_t bridge_us, int64_t handler_us) {
  struct Counter { uint64_t bytes, calls, bridge_us, handler_us; uint32_t reports; };
  static Counter totals[2] = {};
  Counter &p = totals[write ? 1 : 0];
  p.bytes += bytes; p.calls += calls; p.bridge_us += bridge_us; p.handler_us += handler_us;
  if ((p.bytes >> 20) > p.reports) {
    p.reports = p.bytes >> 20;
    printf("SMBPERF %s bytes=%llu calls=%llu bridge_us=%llu handler_us=%llu\n",
           write ? "WRITE" : "READ", (unsigned long long)p.bytes,
           (unsigned long long)p.calls, (unsigned long long)p.bridge_us,
           (unsigned long long)p.handler_us);
  }
}
#endif

#ifdef SMB_PROFILE_VFS
// Diagnostics only: log failed bridge operations, never paths or credentials.
static bool profiled_vfs_command(uint8_t op, const uint8_t *req, uint32_t bytes,
    uint32_t timeout, uint8_t *status, const uint8_t **data, uint32_t *len) {
  int64_t started=esp_timer_get_time();
  bool ok=vfs_command_sync(op,req,bytes,timeout,status,data,len);
  int64_t elapsed=esp_timer_get_time()-started;
  // 0x50 includes the banked append/write protocol (80 calls per MiB).
  // Keep failed-operation diagnostics below, but never UART-log each block.
  if (op!=VFS_OP_READ && op!=VFS_OP_WRITE && op!=VFS_OP_WRITE_ALIGNED && op!=0x50 && elapsed>=5000)
    printf("SMBPERF META op=%u us=%llu answered=%u status=%u\n",
           (unsigned)op,(unsigned long long)elapsed,(unsigned)ok,ok ? (unsigned)*status : 255u);
  if (!ok || *status)
    printf("SMBPERF STATUS op=%u answered=%u status=%u\n",
           (unsigned)op,(unsigned)ok,ok ? (unsigned)*status : 255u);
  if (ok && *status && *len==4 && (*data)[0]==1)
    printf("SMBPERF ATA command=%02x status=%02x error=%02x\n",
           (*data)[1],(*data)[2],(*data)[3]);
  if (ok && *status && *len==4 && (*data)[0]==2)
    printf("SMBPERF SD phase=%u value=%02x cluster_sector=%u\n",
           (*data)[1],(*data)[2],(*data)[3]);
  return ok;
}
#undef vfs_command_sync
#define vfs_command_sync profiled_vfs_command
#endif

// SMB paths stay UTF-8 in the server. Only the WC wire boundary uses CP866.
static EXT_RAM_BSS_ATTR smb_stat_cache stat_cache;
static bool vfs_wc_command_sync(uint8_t op, const uint8_t *req, uint32_t bytes,
    uint32_t timeout, uint8_t *status, const uint8_t **data, uint32_t *len) {
  // Whitelist only read-only operations. Unknown/private WRITE and resize
  // commands must invalidate too, even if they later fail after partial I/O.
  if (op!=VFS_OP_STAT && op!=VFS_OP_READDIR && op!=VFS_OP_READ &&
      op!=VFS_OP_STATFS && op!=VFS_OP_CAPACITY && op!=VFS_OP_OPEN) stat_cache.clear();
  bool path_op = op==VFS_OP_STAT || op==VFS_OP_READDIR || op==VFS_OP_OPEN ||
      op==VFS_OP_DELETE || op==VFS_OP_MKDIR || op==VFS_OP_RMDIR ||
      op==VFS_OP_RENAME || op==VFS_OP_TRUNCATE ||
      op==VFS_OP_TRUNCATE_PROGRESS || op==VFS_OP_SETMETA;
  if (!path_op) return vfs_command_sync(op,req,bytes,timeout,status,data,len);
  if (bytes<3) return false;
  uint16_t old_n; memcpy(&old_n,req+1,2);
  if (3u+old_n>bytes) return false;
  if (op==VFS_OP_OPEN && (bytes<=3u+old_n || req[3+old_n])) stat_cache.clear();
  if (op==VFS_OP_STAT) {
    const uint8_t *cached=stat_cache.get(req+3,old_n);
    if (cached) { *status=0; *data=cached; *len=41; return true; }
  }
  uint8_t *wire=(uint8_t*)malloc(bytes);
  if (!wire) return false;
  int n=smb_utf8_to_wc((const char*)req+3,old_n,wire+3);
  bool ok=false;
  if (n>=0) {
    wire[0]=op; uint16_t path_n=(uint16_t)n; memcpy(wire+1,&path_n,2);
    uint32_t tail=bytes-3-old_n, total=3+n;
    if (op==VFS_OP_RENAME) {
      if (tail>=2 && req[bytes-1]==0) {
        wire[total++]=req[3+old_n]; // replace flag
        int dest_n=smb_utf8_to_wc((const char*)req+4+old_n,tail-2,wire+total);
        if (dest_n>=0) { total+=dest_n; wire[total++]=0;
          ok=vfs_command_sync(op,wire,total,timeout,status,data,len); }
      }
    } else {
      memcpy(wire+total,req+3+old_n,tail); total+=tail;
      ok=vfs_command_sync(op,wire,total,timeout,status,data,len);
    }
  }
  if (op==VFS_OP_STAT && ok && !*status && *len==41)
    stat_cache.put(req+3,old_n,*data);
  free(wire); return ok;
}
#undef vfs_command_sync
#define vfs_command_sync vfs_wc_command_sync

#define PAD_TO_64BIT(len) ((len + 0x07) & 0xfffffff8)

// ---------------------------------------------------------------------
// Phase 3, second half: real files/directories, bridged through
// vfs_command_sync() (vfs_request.cpp) to the Z80 plugin (smbvfs.wmf).
// Operations are dispatched by smbvfs/src/main.c's handle_request().
//
// libsmb2's server callbacks are per-operation (create/read/query.../close)
// and only carry a 16-byte opaque file_id the client echoes back - there's
// no place to stash "which real path/handle does this file_id mean" except
// our own table. The Z80 plugin itself only supports ONE concurrently open
// real file (a single FAT stream, see smbvfs's STREAM_FILE) - a second
// file's READ while one is already open just fails cleanly (Z80 status!=0
// -> we return an I/O error), matching this project's established
// single-session philosophy elsewhere (single VFS request slot, etc).
// Directory handles need no such Z80-side resource (do_readdir() takes a
// path directly, no persistent stream), so several can coexist - and in
// practice DO: confirmed on real hardware that Explorer routinely holds
// multiple directory handles to the same folder open at once (the main
// listing, a CHANGE_NOTIFY watch that stays "open" even though our
// change_notify_cmd is NULL/unimplemented, icon/metadata lookups, ...).
// 4 was way too tight for that and caused real "no free VFS handle slots"
// failures mid-browse; each slot only costs ~270 bytes (path[256] plus a
// few small fields), so being generous here is cheap.
#define VFS_MAX_OPEN 16
struct directory_snapshot;

struct vfs_open_entry
{
  bool          in_use;
  smb2_file_id  file_id;
  char          path[256];   // relative to share root, UTF-8, no leading '/'
  bool          is_dir;
  bool          read_only; // FAT permission snapshot, refreshed by SETMETA
  uint64_t      size;        // as reported by STAT at CREATE time
  bool          reserved_upload;
  bool          tail_normalized; // first mutation after reopening recovers an interrupted reserve
  uint32_t      reserved_capacity, initialized_prefix;
  bool          z80_opened;  // file only: has VFS_OP_OPEN been issued yet
  uint32_t      z80_handle;  // file only, valid once z80_opened
  directory_snapshot *directory;
  uint32_t      dir_raw_pos;    // dir only: byte offset of the next unread real entry in dir_raw
  uint16_t      dir_next_index; // dir only: 0='.', 1='..', 2+=real entries, by overall index
  bool          dir_done;       // dir only: every entry (synthetic + real) has been served
  char          dir_pattern[256]; // search expression belongs to this directory handle
  bool          delete_pending; // set by SET_INFO(FileDispositionInformation); actual VFS_OP_DELETE happens in close_handler()
  struct smb2_context *owner; // which connection this handle belongs to
  uint32_t      access, tree_id;
  smb_notify_state notify;
  bool          orphaned; // cleanup after a disconnected owner's disk job drains
};

// Task-only SMB bookkeeping, never passed to DMA or accessed by an ISR.
// Keep it out of internal SRAM: the executable ELF and FM core need that
// contiguous memory even while the network server is idle. With no external
// BSS configured, EXT_RAM_BSS_ATTR falls back to the normal internal placement.
static EXT_RAM_BSS_ATTR vfs_open_entry open_table[VFS_MAX_OPEN];
static EXT_RAM_BSS_ATTR smb_read_window read_window;
static uint32_t       next_vfs_file_id = 1;

// One disk worker, driven by the server loop, never recursively by dispatch.
static struct {
  struct smb2_context *owner;
  vfs_open_entry *slot;
  uint64_t message_id;
  uint32_t current, target, original;
  bool reserve, allocation_only;
} resize_job;
static void finish_resize(uint32_t status);
static void abandon_resize();
static bool vfs_reserved_upload = false;
static bool cleanup_reservation(vfs_open_entry *slot);
static vfs_open_entry *reservation_for(const char *path);
static void cleanup_orphaned_handles();
static void cancel_filesystem_requests(struct smb2_context *owner);
static bool filesystem_worker_active();
static bool file_io_cancelled(struct smb2_server *server);
static bool cancel_file_io(struct smb2_context *owner, uint64_t message_id);
static void notify_owner(smb2_context *,uint32_t,bool=true,uint32_t=0,bool=false);

// Per-connection request-burst counters (see conn_stats::ioctl_count etc.),
// stored via smb2_set_opaque()/smb2_get_opaque() and printed as one summary
// line in destruction_handler - added to check a suspected-but-unconfirmed
// theory that heavy per-request ESP_LOGI/W traffic (removed elsewhere in
// this file) was itself adding enough latency under a rapid Explorer request
// burst (wkssvc/srvsvc rebinds + repeated DFS_GET_REFERRALS probes) to make
// Windows treat the server as unresponsive and retry. Counting instead of
// logging per-request avoids reintroducing the same overhead while still
// giving real numbers (burst size, duration) once the connection closes.
struct conn_stats
{
  int64_t connect_us;
  uint32_t ioctl_count;              // PIPE_TRANSCEIVE + everything else reaching ioctl_handler
  uint32_t harmless_ioctl_warnings;  // DFS_GET_REFERRALS et al, answered before reaching us
  // Encoders copy query results synchronously. Retain at most one source
  // allocation until the next query, then release it (or on disconnect).
  void *query_reply;
};

static void vfs_assign_file_id(smb2_file_id out)
{
  memset(out, 0, SMB2_FD_SIZE);
  memcpy(out, &next_vfs_file_id, sizeof(next_vfs_file_id));
  next_vfs_file_id++;
}

static vfs_open_entry *vfs_find_slot(const smb2_file_id id)
{
  for (int i = 0; i < VFS_MAX_OPEN; i++)
    if (open_table[i].in_use && !memcmp(open_table[i].file_id, id, SMB2_FD_SIZE))
      return &open_table[i];
  return NULL;
}

static vfs_open_entry *vfs_alloc_slot()
{
  for (int i = 0; i < VFS_MAX_OPEN; i++)
    if (!open_table[i].in_use) return &open_table[i];
  return NULL;
}

// WC has one physical file context. Logical SMB handles can coexist:
// switch the physical context on demand, with positional READ/WRITE.
static bool close_file_context(vfs_open_entry *slot) {
  if (!slot->z80_opened) return true;
  read_window.clear();
  uint8_t req[5] = { VFS_OP_CLOSE }, status;
  const uint8_t *data; uint32_t len;
  memcpy(req+1,&slot->z80_handle,4);
  if (!vfs_command_sync(VFS_OP_CLOSE,req,5,5000,&status,&data,&len)) return false;
  // do_close() performs no disk I/O: 1 means this handle is already absent,
  // not a failed flush. Retire that stale context too, but never hide a
  // transport failure or an unknown status. In particular, delete-on-close
  // must not try to close the same physical handle a second time.
  if (status > 1) return false;
  slot->z80_opened=false;
  slot->z80_handle=0;
  return true;
}

static bool release_file_context(vfs_open_entry *keep = NULL) {
  for (int i = 0; i < VFS_MAX_OPEN; ++i) {
    vfs_open_entry &entry = open_table[i];
    if (!entry.in_use || !entry.z80_opened || &entry == keep) continue;
    if (!close_file_context(&entry)) return false;
  }
  return true;
}

static bool leap_year(int y) { return y%4 == 0 && (y%100 != 0 || y%400 == 0); }
static int month_days(int y, int m) {
  static const uint8_t days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
  return days[m-1] + (m == 2 && leap_year(y));
}
// FAT timestamps have local-time semantics; use the same wall clock in WC
// and SMB. No fabricated "current date" when the disk has real metadata.
static smb2_timeval fat_time(uint16_t date, uint16_t clock) {
  smb2_timeval out = {};
  int y = 1980+(date>>9), m=(date>>5)&15, d=date&31;
  if (!m || m>12 || !d || d>month_days(y,m)) return out;
  int64_t days=0;
  for(int n=1970;n<y;++n) days+=365+leap_year(n);
  for(int n=1;n<m;++n) days+=month_days(y,n);
  out.tv_sec=(days+d-1)*86400+(clock>>11)*3600+((clock>>5)&63)*60+(clock&31)*2;
  return out;
}
static uint16_t rd16(const uint8_t *p) { uint16_t v; memcpy(&v,p,2); return v; }
static void win_to_fat(uint64_t ticks, uint8_t *date_out, uint8_t *time_out) {
  int64_t seconds=(int64_t)(ticks/10000000ULL)-11644473600LL;
  int y=1970, m=1;
  int64_t days=seconds/86400;
  if(seconds<315532800LL) { memset(date_out,0,2); memset(time_out,0,2); return; }
  while(y<2108 && days>=365+leap_year(y)) days-=365+leap_year(y++);
  while(m<12 && days>=month_days(y,m)) days-=month_days(y,m++);
  uint16_t d=y>2107 ? 0 : ((y-1980)<<9)|(m<<5)|(days+1);
  seconds%=86400;
  uint16_t t=((seconds/3600)<<11)|(((seconds/60)%60)<<5)|((seconds%60)/2);
  memcpy(date_out,&d,2); memcpy(time_out,&t,2);
}
static smb2_file_basic_info fat_basic(const uint8_t *e) {
  smb2_file_basic_info b = {};
  b.file_attributes=e[11] ? e[11] : SMB2_FILE_ATTRIBUTE_NORMAL;
  b.creation_time=fat_time(rd16(e+16),rd16(e+14));
  b.creation_time.tv_usec=(e[13]%100)*10000;
  b.creation_time.tv_sec+=e[13]/100;
  b.last_access_time=fat_time(rd16(e+18),0);
  b.last_write_time=fat_time(rd16(e+24),rd16(e+22));
  b.change_time=b.last_write_time;
  return b;
}

static int fill_file_info(struct smb2_context *smb2, uint8_t info_type, uint8_t file_info_class,
                           uint64_t size, bool is_dir, void **out_info)
{
  uint8_t *info = NULL;
  int len = 0;

  switch (info_type)
  {
    case SMB2_0_INFO_FILE:
      switch (file_info_class)
      {
        case SMB2_FILE_BASIC_INFORMATION:
        {
          struct smb2_file_basic_info *fs;
          len = sizeof(struct smb2_file_basic_info);
          fs = (struct smb2_file_basic_info*)malloc(len);
          if (!fs) return -1;
          memset(fs, 0, len);
          fs->file_attributes = is_dir ? SMB2_FILE_ATTRIBUTE_DIRECTORY : SMB2_FILE_ATTRIBUTE_NORMAL;
          info = (uint8_t*)fs;
          break;
        }
        case SMB2_FILE_STANDARD_INFORMATION:
        {
          struct smb2_file_standard_info *fs;
          len = sizeof(struct smb2_file_standard_info);
          fs = (struct smb2_file_standard_info*)malloc(len);
          if (!fs) return -1;
          memset(fs, 0, len);
          fs->allocation_size = size;
          fs->end_of_file = size;
          fs->number_of_links = 1;
          fs->delete_pending = 0;
          fs->directory = is_dir ? 1 : 0;
          info = (uint8_t*)fs;
          break;
        }
        case SMB2_FILE_ALL_INFORMATION:
        {
          struct smb2_file_all_info *fs;
          len = sizeof(struct smb2_file_all_info);
          fs = (struct smb2_file_all_info*)malloc(len);
          if (!fs) return -1;
          memset(fs, 0, len);
          fs->basic.file_attributes = is_dir ? SMB2_FILE_ATTRIBUTE_DIRECTORY : SMB2_FILE_ATTRIBUTE_NORMAL;
          fs->standard.allocation_size = size;
          fs->standard.end_of_file = size;
          fs->standard.number_of_links = 1;
          fs->standard.delete_pending = 0;
          fs->standard.directory = is_dir ? 1 : 0;
          fs->index_number = 1;
          fs->ea_size = 0;
          fs->access_flags = 0xFFFFFFFF;
          fs->current_byte_offset = 0;
          fs->mode = 0;
          fs->alignment_requirement = 0;
          fs->name = (uint8_t*)"file";
          info = (uint8_t*)fs;
          break;
        }
        case SMB2_FILE_EA_INFORMATION:
        {
          // FAT has no extended attributes. Windows queries this while
          // collecting ordinary handle properties (GetFileInformationByHandle).
          len = sizeof(uint32_t);
          info = (uint8_t*)calloc(1, len);
          if (!info) return -ENOMEM;
          break;
        }
        case SMB2_FILE_INTERNAL_INFORMATION:
        {
          len = sizeof(uint64_t);
          info = (uint8_t*)calloc(1, len);
          if (!info) return -1;
          break;
        }
        case SMB2_FILE_NETWORK_OPEN_INFORMATION:
        {
          struct smb2_file_network_open_info *fs;
          len = sizeof(struct smb2_file_network_open_info);
          fs = (struct smb2_file_network_open_info*)malloc(len);
          if (!fs) return -1;
          memset(fs, 0, len);
          fs->file_attributes = is_dir ? SMB2_FILE_ATTRIBUTE_DIRECTORY : SMB2_FILE_ATTRIBUTE_NORMAL;
          fs->allocation_size = size;
          fs->end_of_file = size;
          info = (uint8_t*)fs;
          break;
        }
        default:
          break;
      }
      break;
    case SMB2_0_INFO_FILESYSTEM:
      switch (file_info_class)
      {
        case SMB2_FILE_FS_VOLUME_INFORMATION:
        {
          // Queried by plain `dir`/`net use`-style clients (confirmed on
          // real hardware: the un-handled default case here made a bare
          // `dir` over a mapped drive fail immediately with a generic
          // "invalid function" error, even though Explorer's own dance
          // happened to never ask for this specific class).
          struct smb2_file_fs_volume_info *fs;
          len = sizeof(struct smb2_file_fs_volume_info);
          fs = (struct smb2_file_fs_volume_info*)malloc(len);
          if (!fs) return -1;
          memset(fs, 0, len);
          fs->volume_serial_number = 0x5A455350; // 'ZESP'
          fs->supports_objects = 0;
          fs->volume_label = (uint8_t*)"ZXESP32";
          info = (uint8_t*)fs;
          break;
        }
        case SMB2_FILE_FS_FULL_SIZE_INFORMATION:
        case SMB2_FILE_FS_SIZE_INFORMATION:
        {
          struct smb2_file_fs_size_info *fs;
          len = sizeof(struct smb2_file_fs_full_size_info);
          fs = (struct smb2_file_fs_size_info*)malloc(len);
          if (!fs) return -1;

          // Cooperative ownfs query: bounded FAT scan, status 2 means more
          // work. Never substitute invented capacity or hold the bridge
          // request for a whole large card. Completed counts are cached
          // by the driver/valid FSInfo, adjusted by FAT mutations and invalidated on I/O errors.
          uint8_t status;
          const uint8_t *data;
          uint32_t rlen;
          uint8_t request[2] = { VFS_OP_STATFS, 1 };
          bool answered=vfs_command_sync(VFS_OP_STATFS, request, sizeof(request), 5000, &status, &data, &rlen);
          if (answered && status==2) { free(fs); return -EAGAIN; }
          if (answered &&
              status == 0 && rlen >= 11)
          {
            uint32_t total_clusters, free_clusters;
            uint8_t sectors_per_cluster;
            uint16_t bytes_per_sector;
            memcpy(&total_clusters, data + 0, 4);
            memcpy(&free_clusters, data + 4, 4);
            sectors_per_cluster = data[8];
            memcpy(&bytes_per_sector, data + 9, 2);

            fs->total_allocation_units = total_clusters;
            fs->available_allocation_units = free_clusters;
            fs->sectors_per_allocation_unit = sectors_per_cluster;
            fs->bytes_per_sector = bytes_per_sector;
          }
          else
          {
            free(fs);
            return -EIO;
          }
          if (file_info_class == SMB2_FILE_FS_FULL_SIZE_INFORMATION) {
            uint64_t total=fs->total_allocation_units, available=fs->available_allocation_units;
            uint32_t sectors=fs->sectors_per_allocation_unit, bytes=fs->bytes_per_sector;
            auto *full=(smb2_file_fs_full_size_info*)fs;
            full->total_allocation_units=total;
            full->caller_available_allocation_units=available;
            full->actual_available_allocation_units=available;
            full->sectors_per_allocation_unit=sectors;
            full->bytes_per_sector=bytes;
          }
          info = (uint8_t*)fs;
          break;
        }
        case SMB2_FILE_FS_DEVICE_INFORMATION:
        {
          struct smb2_file_fs_device_info *fs;
          len = sizeof(struct smb2_file_fs_device_info);
          fs = (struct smb2_file_fs_device_info*)malloc(len);
          if (!fs) return -1;
          fs->device_type = FILE_DEVICE_DISK;
          fs->characteristics = 0;
          info = (uint8_t*)fs;
          break;
        }
        case SMB2_FILE_FS_ATTRIBUTE_INFORMATION:
        {
          struct smb2_file_fs_attribute_info *fs;
          len = sizeof(struct smb2_file_fs_attribute_info);
          fs = (struct smb2_file_fs_attribute_info*)malloc(len);
          if (!fs) return -1;
          fs->filesystem_attributes = 0x2; // FILE_CASE_PRESERVED_NAMES
          fs->maximum_component_name_length = 0x100;
          fs->filesystem_name = (uint8_t*)"ZXESP32";
          fs->filesystem_name_length = strlen((char*)fs->filesystem_name);
          info = (uint8_t*)fs;
          break;
        }
        default:
          break;
      }
      break;
    default:
      return 0;
  }

  *out_info = info;
  return len;
}

#include "vfs_statfs.inc"

// Names referenced by struct smb2_fileidbothdirectoryinformation::name must
// stay valid until the framework finishes encoding the whole reply buffer,
// which happens after this handler (and its callee) already returned - a
// loop-local stack buffer would be a dangling pointer by then. Reused/
// overwritten by each new listing; safe since only one client/listing is
// served at a time.
static EXT_RAM_BSS_ATTR char dir_name_pool[12288];

// Builds a struct smb2_fileidbothdirectoryinformation[] blob from one
// VFS_OP_READDIR result (see vfs_request.h's wire format: u16 count, then
// count * { u8 name_len, name[name_len], u8 is_dir, u32 size_lo, u32 size_hi }).
// Returns the blob length in bytes (0 = empty directory), or a negative
// errno on allocation failure.
// Writes one struct smb2_fileidbothdirectoryinformation entry (populated
// from `name`/is_dir/size) at `info + out_pos`, using `pool` (dir_name_pool)
// to keep the C-string `name` field alive until the framework's own
// encoder reads it later (see build_dir_info_from_vfs()'s own header
// comment on dir_name_pool). Returns the new out_pos, or the unchanged
// out_pos if the name pool is exhausted (caller should stop on that).
static uint32_t write_dir_entry(uint8_t *info, uint32_t out_pos, uint32_t *pool_pos,
                                 uint16_t file_index, const char *src_name, uint8_t name_len,
                                 bool is_dir, uint64_t size)
{
  if (*pool_pos + 3u*name_len + 1 > sizeof(dir_name_pool))
    return out_pos;   // name pool exhausted - truncate the listing rather than overflow

  char *name = &dir_name_pool[*pool_pos];
  *pool_pos += smb_wc_to_utf8(src_name, name_len, name) + 1;

  struct smb2_utf16 *fname = smb2_utf8_to_utf16(name);
  if (!fname) return out_pos;

  struct smb2_fileidbothdirectoryinformation *fsb =
    (struct smb2_fileidbothdirectoryinformation*)(info + out_pos);
  fsb->file_index = file_index;
  fsb->file_name_length = 2 * fname->len;
  // FIX (2026-09-04): this used to fill short_name with a byte-truncated
  // copy of the LONG filename and set short_name_length accordingly -
  // producing something that isn't a real 8.3 short name at all (no
  // uppercasing, no ~N suffix, arbitrary mid-name truncation point,
  // wrong charset expectations). A real Samba server serving the exact
  // same class the client asks for (SMB2_FIND_(ID_)BOTH_DIRECTORY_INFO)
  // was captured always sending ShortNameLength=0 (no short name at all)
  // for every real-filesystem entry, confirmed via packet capture side
  // by side with this server's own (structurally-signed-correct, per
  // independent AES-CMAC verification) but still client-rejected replies.
  // short_name/short_name_length left zeroed (already zero from the
  // memset'd info buffer this struct is carved out of) to match.
  fsb->file_attributes = is_dir ? SMB2_FILE_ATTRIBUTE_DIRECTORY : SMB2_FILE_ATTRIBUTE_NORMAL;
  fsb->end_of_file = size;
  fsb->allocation_size = size;
  // Timestamps were left zeroed (this struct is carved out of a memset'd
  // buffer) - the framework's smb2_timeval_to_win() still converts a zero
  // timeval into a real (nonzero) Windows FILETIME, since FILETIME's own
  // epoch is 1601 not 1970 - so every entry silently claimed "01.01.1970"
  // instead of looking unset. Confirmed via a real `dir` against this
  // share: that's the exact date it printed for ".". This board has no
  // synced clock unless the Z80 client explicitly ran an NTP command
  // (never happened in today's testing) - time(NULL) alone would likely
  // still read out near-epoch. Use it only if it looks genuinely synced
  // (year 2020+); otherwise fall back to a fixed, plausible placeholder -
  // wrong but not suspiciously so, unlike 1970.
  time_t now = time(NULL);
  if (now < 1577836800) now = 1704067200; // 2020-01-01 / 2024-01-01 UTC
  fsb->creation_time.tv_sec = now;
  fsb->last_access_time.tv_sec = now;
  fsb->last_write_time.tv_sec = now;
  fsb->change_time.tv_sec = now;
  fsb->name = name;
  free(fname);
  return out_pos + PAD_TO_64BIT(sizeof(struct smb2_fileidbothdirectoryinformation));
}

// Builds the NEXT batch of directory entries starting at *cursor_index
// (0='.', 1='..', 2+=real entries from raw_data/raw_len - see
// vfs_request.h's READDIR wire format: u16 count, then count *
// { u8 name_len, name[name_len], u8 is_dir, u32 size_lo, u32 size_hi }).
// "." and ".." are synthesized here (the Z80 side's READDIR never includes
// them) - real SMB2 clients (confirmed on real hardware: a plain `dir`/
// `net use` via cmd.exe, unlike Explorer, refused to show a directory
// listing at all without them) expect every listing to start with these
// two self/parent entries.
//
// If single_entry is set (SMB2_RETURN_SINGLE_ENTRY - confirmed on real
// hardware to be exactly what cmd.exe's own SMB2 client requests, unlike
// Explorer: sending it every remaining entry in one oversized reply anyway
// looked to it like corrupt/unparseable data and it silently gave up
// rather than showing anything), builds exactly one entry per call and the
// caller must call again for the next one; otherwise builds a bounded batch.
// *raw_pos/*cursor_index are advanced in place. Returns the built blob's
// byte length (0 = genuinely nothing left to serve), or a negative errno.
// The final record in each reply has NextEntryOffset=0; directory completion
// is reported separately by a subsequent empty reply. Respect wire room,
// not the size of the encoder's internal C structures.
static int build_dir_entries(const uint8_t *raw_data, uint32_t raw_len,
                              uint32_t *raw_pos, uint16_t *cursor_index,
                              bool single_entry, const char *pattern, uint32_t room,
                              uint8_t info_class, uint8_t **out_info, const char *parent_path = NULL)
{
  uint32_t header;
  switch (info_class) {
    case SMB2_FILE_ID_FULL_DIRECTORY_INFORMATION: header=SMB2_FILEID_FULL_DIRECTORY_INFORMATION_SIZE; break;
    case SMB2_FILE_ID_BOTH_DIRECTORY_INFORMATION: header=SMB2_FILEID_BOTH_DIRECTORY_INFORMATION_SIZE; break;
    // Private encoder constants in smb2-cmd-query-directory.c.
    case SMB2_FILE_DIRECTORY_INFORMATION: header=64; break;
    case SMB2_FILE_FULL_DIRECTORY_INFORMATION: header=68; break;
    case SMB2_FILE_BOTH_DIRECTORY_INFORMATION: header=94; break;
    case SMB2_FILE_NAMES_INFORMATION: header=12; break;
    default: return -EINVAL;
  }
  uint32_t wire_used=0, pool_used=0;
  uint16_t count = 0;
  if (raw_len >= 2) memcpy(&count, raw_data, 2);

  struct { const char *name; uint8_t name_len; bool is_dir; uint64_t size; uint16_t index; uint8_t attr; uint16_t date, clock; } ent[64] = {};
  int n = 0;

  while (n < 64)
  {
    uint32_t saved_pos=*raw_pos;
    uint16_t saved_index=*cursor_index;
    if (*cursor_index == 0)
    {
      ent[n].name = "."; ent[n].name_len = 1; ent[n].is_dir = true; ent[n].size = 0;
    }
    else if (*cursor_index == 1)
    {
      ent[n].name = ".."; ent[n].name_len = 2; ent[n].is_dir = true; ent[n].size = 0;
    }
    else
    {
      if (*cursor_index - 2 >= count || *raw_pos >= raw_len) break;
      uint32_t pos = *raw_pos;
      uint8_t name_len = raw_data[pos++];
      if (pos + (uint32_t)name_len + 13 > raw_len) break;
      ent[n].name = (const char*)&raw_data[pos];
      ent[n].name_len = name_len;
      pos += name_len;
      ent[n].attr = raw_data[pos++];
      ent[n].is_dir = (ent[n].attr & SMB2_FILE_ATTRIBUTE_DIRECTORY) != 0;
      uint32_t size_lo, size_hi;
      memcpy(&size_lo, raw_data + pos, 4); pos += 4;
      memcpy(&size_hi, raw_data + pos, 4); pos += 4;
      ent[n].size = ((uint64_t)size_hi << 32) | size_lo;
      ent[n].date = rd16(raw_data+pos); pos+=2;
      ent[n].clock = rd16(raw_data+pos); pos+=2;
      *raw_pos = pos;
    }
    ent[n].index = *cursor_index;
    (*cursor_index)++;
    char utf8_name[766];
    size_t utf8_len=smb_wc_to_utf8(ent[n].name,ent[n].name_len,utf8_name);
    if (parent_path && !ent[n].is_dir) {
      char path[1024];
      snprintf(path,sizeof(path),"%s%s%s",parent_path,*parent_path?"/":"",utf8_name);
      if (auto *reserved=reservation_for(path)) ent[n].size=reserved->size;
    }
    if (!smb_name_matches(pattern, utf8_name, utf8_len)) continue;
    // WC names are single-byte characters, each mapping to one UTF-16 unit.
    // The encoder does not enforce the client's room. Do so BEFORE advancing
    // the persistent cursor, including the shared UTF-8 name-pool capacity.
    uint32_t wire_size=PAD_TO_64BIT(header+2u*ent[n].name_len);
    uint32_t pool_size=3u*ent[n].name_len+1;
    if (wire_size>room-wire_used || pool_size>sizeof(dir_name_pool)-pool_used) {
      *raw_pos=saved_pos; *cursor_index=saved_index;
      if (!n) return -ENOBUFS;
      break;
    }
    wire_used+=wire_size; pool_used+=pool_size;
    n++;
    if (single_entry) break;
  }

  if (n == 0) { *out_info = NULL; return 0; }

  uint32_t total = 0;
  for (int i = 0; i < n; i++)
    total += PAD_TO_64BIT(sizeof(struct smb2_fileidbothdirectoryinformation) + 2 * ent[i].name_len);

  uint8_t *info = (uint8_t*)malloc(total);
  if (!info) return -ENOMEM;
  memset(info, 0, total);

  uint32_t out_pos = 0, pool_pos = 0;
  for (int i = 0; i < n; i++)
  {
    uint32_t prev_out_pos = out_pos;
    out_pos = write_dir_entry(info, out_pos, &pool_pos, ent[i].index,
                               ent[i].name, ent[i].name_len, ent[i].is_dir, ent[i].size);
    if (out_pos == prev_out_pos)
      break;   // name pool exhausted - stop rather than silently skip ahead
    auto *f=(smb2_fileidbothdirectoryinformation*)(info+prev_out_pos);
    if (ent[i].index >= 2) {
      f->file_attributes=ent[i].attr ? ent[i].attr : SMB2_FILE_ATTRIBUTE_NORMAL;
      f->last_write_time=fat_time(ent[i].date,ent[i].clock);
      f->creation_time=f->last_write_time; f->change_time=f->last_write_time;
      f->last_access_time=f->last_write_time;
    }
  }

  *out_info = info;
  return (int)out_pos;
}

static int session_handler(struct smb2_server *srvr, struct smb2_context *smb2)
{
  ESP_LOGI(TAG, "Selected dialect %04x", smb2_get_dialect(smb2));
  return 0;
}

static int authorize_handler(struct smb2_server *srvr, struct smb2_context *smb2,
                              const char *user, const char *domain, const char *workstation)
{
  ESP_LOGI(TAG, "authorize_handler: user=%s domain=%s workstation=%s",
           user ? user : "(null)", domain ? domain : "(null)", workstation ? workstation : "(null)");

  // 2026-09-01..05: spent 4 days chasing mandatory NTLMv2 auth + SMB2
  // signing (fixed password "zx", forcing a real non-guest session so
  // Windows would sign/compound requests) as the fix for "Explorer/dir
  // won't show the real listing". That signing was exhaustively, repeatedly
  // proven byte-for-byte correct (independent from-scratch AES-CMAC-128
  // verification of every signed PDU across multiple real sessions,
  // including the exact PDU Windows' own FindNextFile() rejected with
  // NTE_BAD_SIGNATURE) - the server-side crypto was never the bug, yet
  // Windows kept rejecting the large multi-segment QUERY_DIRECTORY reply.
  // Reverting to plain guest/anonymous auth (no smb2_set_password call) so
  // sessions go back to unsigned/uncompounded, per the fallback plan: check
  // whether the original listing mystery is even related to signing at
  // all. See project_smbvfs_plugin.md.
  return 0;
}

static int logoff_handler(struct smb2_server *srvr, struct smb2_context *smb2)
{
  statfs_cancel_owner(smb2,SMB2_STATUS_USER_SESSION_DELETED);
  notify_owner(smb2,SMB2_STATUS_USER_SESSION_DELETED);
  if (resize_job.owner == smb2) finish_resize(SMB2_STATUS_CANCELLED);
  ESP_LOGI(TAG, "logoff_handler");
  return 0;
}

static int tree_connect_handler(struct smb2_server *srvr, struct smb2_context *smb2,
                                 struct smb2_tree_connect_request *req,
                                 struct smb2_tree_connect_reply *rep)
{
  ESP_LOGI(TAG, "tree_connect_handler: path_length=%u", (unsigned)req->path_length);
  rep->share_type = SMB2_SHARE_TYPE_DISK;
  rep->maximal_access = 0x101f01ff;

  // IPC$ (the pipe namespace wkssvc/srvsvc live under) must be reported as
  // SMB2_SHARE_TYPE_PIPE, not DISK - lost when this handler was simplified
  // from the upstream example. path is raw UTF-16LE, not UTF-8.
  if (req->path && req->path_length)
  {
    int ei = (req->path_length / 2) - 4;
    if (ei >= 0 && req->path[ei] == 'I' && req->path[ei + 3] == '$')
    {
      rep->share_type = SMB2_SHARE_TYPE_PIPE;
      rep->maximal_access = 0x1f00a9;
    }
  }
  rep->share_flags = 0;
  rep->capabilities = 0;
  return 0;
}

static int tree_disconnect_handler(struct smb2_server *srvr, struct smb2_context *smb2,
                                    const uint32_t tree_id)
{
  statfs_cancel_owner(smb2,SMB2_STATUS_NETWORK_NAME_DELETED);
  notify_owner(smb2,SMB2_STATUS_NETWORK_NAME_DELETED,true,tree_id,true);
  if (resize_job.owner == smb2) finish_resize(SMB2_STATUS_CANCELLED);
  ESP_LOGI(TAG, "tree_disconnect_handler");
  return 0;
}

// Well-known RPC named pipes Windows probes on IPC$ for server/share
// enumeration. wkssvc/srvsvc are answered by named_pipe_rpc.cpp (Explorer
// won't browse a share without a working reply from these - confirmed via
// packet capture); anything else we still don't implement, so it's
// rejected cleanly rather than accepted-and-then-broken.
static bool is_unimplemented_rpc_pipe_name(const char *name)
{
  static const char *rpc_pipes[] = {
    "lsarpc", "samr", "netlogon", "browser", "epmapper", "spoolss"
  };
  if (!name) return false;
  for (size_t i = 0; i < sizeof(rpc_pipes) / sizeof(rpc_pipes[0]); i++)
    if (!strcmp(name, rpc_pipes[i])) return true;
  return false;
}

// ---- Create-context parsing/response (MxAc/RqLs) -------------------------
//
// Windows Explorer routinely asks for MaximalAccess (MxAc) and a caching
// Lease (RqLs) on CREATE - this server used to ignore create_context
// entirely, which a packet capture confirmed left at least one real CREATE
// (a bare root open carrying MxAc+QFid) completely unanswered: Explorer just
// waited on a context reply that was never coming, instead of getting even
// an error. A real, working reference implementation (ZiFi-ESP32-S3-Zero,
// a sibling project targeting the same kind of hardware) implements both
// fully. This is a minimal version, just enough for a read-only, single-
// client share: MxAc reports our real (read-only) access mask; RqLs always
// grants exactly SMB2_LEASE_READ_CACHING - safe for Explorer to cache reads
// with (no write/handle caching to ever have to invalidate, since nothing
// else can be modifying files concurrently on this share) - rather than
// silently dropping the request.
#define CREATE_CONTEXT_HDR_SIZE    16 // Next(4)+NameOffset(2)+NameLength(2)+Reserved(2)+DataOffset(2)+DataLength(4)
#define CREATE_CONTEXT_NAME_OFFSET 16
#define CREATE_CONTEXT_DATA_OFFSET 24 // name(4) padded up to the next 8-byte boundary
#define CREATE_CONTEXT_REPLY_BUF   128

static size_t pad8(size_t v) { return (v + 7) & ~(size_t)7; }

// Appends one context entry to out[], patching the PREVIOUS entry's Next
// field (if any) to chain to it. Returns the new out_used (unchanged if it
// doesn't fit - callers just skip that context rather than corrupt memory).
static size_t append_create_response_context(uint8_t *out, size_t out_cap, size_t out_used,
                                              size_t prev_offset, bool have_prev,
                                              const char name[4], const uint8_t *data, size_t data_len)
{
  size_t entry_len = pad8(CREATE_CONTEXT_DATA_OFFSET + data_len);
  if (out_used + entry_len > out_cap) return out_used;

  uint8_t *entry = out + out_used;
  memset(entry, 0, entry_len);
  uint16_t name_off = CREATE_CONTEXT_NAME_OFFSET, name_len = 4, data_off = CREATE_CONTEXT_DATA_OFFSET;
  uint32_t data_len32 = (uint32_t)data_len;
  memcpy(entry + 4, &name_off, 2);
  memcpy(entry + 6, &name_len, 2);
  memcpy(entry + 10, &data_off, 2);
  memcpy(entry + 12, &data_len32, 4);
  memcpy(entry + CREATE_CONTEXT_NAME_OFFSET, name, 4);
  if (data_len) memcpy(entry + CREATE_CONTEXT_DATA_OFFSET, data, data_len);

  if (have_prev)
  {
    uint32_t next = (uint32_t)(out_used - prev_offset);
    memcpy(out + prev_offset, &next, 4);
  }
  return out_used + entry_len;
}

// Defensively bounded scan of req->create_context - a malformed chain just
// stops early rather than reading out of bounds.
static void parse_create_context(const uint8_t *ctx, uint32_t ctx_len,
                                  bool *want_mxac, bool *want_lease,
                                  uint8_t lease_key[16], uint32_t *lease_data_len)
{
  *want_mxac = false;
  *want_lease = false;
  if (!ctx || ctx_len < CREATE_CONTEXT_HDR_SIZE) return;

  uint32_t offset = 0;
  while (offset + CREATE_CONTEXT_HDR_SIZE <= ctx_len)
  {
    const uint8_t *entry = ctx + offset;
    uint32_t next;     memcpy(&next, entry + 0, 4);
    uint16_t name_off; memcpy(&name_off, entry + 4, 2);
    uint16_t name_len; memcpy(&name_len, entry + 6, 2);
    uint16_t data_off; memcpy(&data_off, entry + 10, 2);
    uint32_t data_len; memcpy(&data_len, entry + 12, 4);

    uint32_t remaining = ctx_len - offset;
    uint32_t entry_span = next ? next : remaining;
    if (entry_span < CREATE_CONTEXT_HDR_SIZE || entry_span > remaining) break;

    if (name_len == 4 && (uint32_t)name_off + 4 <= entry_span)
    {
      if (!memcmp(entry + name_off, "MxAc", 4))
        *want_mxac = true;
      else if (!memcmp(entry + name_off, "RqLs", 4) &&
               (data_len == 32 || data_len == 52) &&
               (uint32_t)data_off + data_len <= entry_span)
      {
        *want_lease = true;
        memcpy(lease_key, entry + data_off, 16);
        *lease_data_len = data_len;
      }
    }

    if (!next) break;
    offset += next;
  }
}

// Read-only maximal access mask reported for MxAc: FILE_READ_DATA |
// FILE_READ_EA | FILE_READ_ATTRIBUTES | READ_CONTROL | SYNCHRONIZE (the
// standard "generic read" set a real read-only share reports).
#define VFS_MAXIMAL_ACCESS 0x001F01FFu

static void fill_create_context_reply(struct smb2_create_reply *rep,
                                       const uint8_t *req_ctx, uint32_t req_ctx_len)
{
  static uint8_t buf[CREATE_CONTEXT_REPLY_BUF];

  bool want_mxac, want_lease;
  uint8_t lease_key[16];
  uint32_t lease_data_len = 0;
  parse_create_context(req_ctx, req_ctx_len, &want_mxac, &want_lease, lease_key, &lease_data_len);

  if (!want_mxac && !want_lease) return;

  size_t used = 0, prev = 0;
  bool have_prev = false;

  if (want_mxac)
  {
    uint8_t data[8] = {0};
    uint32_t access = VFS_MAXIMAL_ACCESS;
    memcpy(data + 4, &access, 4); // bytes 0-3: QueryStatus=STATUS_SUCCESS(0), bytes 4-7: MaximalAccess
    size_t new_used = append_create_response_context(buf, sizeof(buf), used, prev, have_prev, "MxAc", data, sizeof(data));
    if (new_used != used) { prev = used; have_prev = true; used = new_used; }
  }

  if (want_lease)
  {
    uint8_t data[52] = {0};
    memcpy(data, lease_key, 16);
    uint32_t state = 0; // No cache invalidation/break support: grant no lease.
    memcpy(data + 16, &state, 4); // LeaseState - read-caching only, no write/handle caching
    size_t new_used = append_create_response_context(buf, sizeof(buf), used, prev, have_prev, "RqLs", data, lease_data_len);
    if (new_used != used) { prev = used; have_prev = true; used = new_used; }
  }

  if (used > 0)
  {
    rep->create_context = buf;
    rep->create_context_length = (uint32_t)used;
  }
}

// [MS-SMB2] 3.3.4.2 "Sending an Interim Response for an Asynchronous
// Operation": if a request can't be answered "quickly" (the spec gives a
// sub-millisecond threshold for named-pipe reads, more leeway for regular
// file I/O, but the principle is general), the server MUST send an interim
// STATUS_PENDING response first - flagging the FINAL reply as async so the
// client knows to keep waiting rather than treat this exchange as complete/
// stuck. This server's own handlers are all synchronous (they block right
// here on vfs_command_sync()'s real SPI round trip to the Z80, typically
// 20-70ms - confirmed via this session's own timing logs - well past any
// interim threshold), and never sent one, in violation of that requirement.
// Whether this alone explains the 60-90s stalls seen against a real Windows
// client this session is unconfirmed, but it's a real, unambiguous protocol
// gap either way. libsmb2's own generic PDU-correlation logic (pdu.c's
// smb2_correlate_reply(), used by smb2_queue_pdu() for the server role same
// as the client role) already implements the client-request-stays-in-the-
// waitqueue / final-reply-gets-tagged-async bookkeeping this needs - it was
// just never invoked from any handler in this server. Building the interim
// PDU as a bare STATUS_PENDING error-reply (a real error-reply is exactly
// the empty-body shape MS-SMB2 specifies for an interim response) and
// queuing it BEFORE the slow work starts is all a handler needs to do; the
// eventual real reply (built and returned the normal, synchronous way, same
// as before) gets correlated and flagged async automatically.
// Diagnostic toggle (2026-09-03): our handlers run synchronously inside
// smb2_service()'s single-threaded read path, so queuing this interim PDU
// doesn't actually get it onto the wire before the slow work starts - it
// just sits in the same outgoing buffer as the final reply, queued back-to-
// back with it. Real-world testing this session shows Explorer stalling and
// resetting even though every STAT round trip via the Z80 completes in
// 20-70ms (nowhere near needing an interim response), so this is currently
// disabled to isolate whether it is itself contributing to the stall.
#define VFS_SEND_INTERIM_PENDING 0

#if VFS_SEND_INTERIM_PENDING
static void send_interim_pending(struct smb2_context *smb2, uint8_t command)
{
  struct smb2_error_reply err;
  memset(&err, 0, sizeof(err));
  struct smb2_pdu *pdu = smb2_cmd_error_reply_async(smb2, &err, command, SMB2_STATUS_PENDING, NULL, NULL);
  if (!pdu) return;
  smb2_set_pdu_message_id(smb2, pdu, smb2_get_last_request_message_id(smb2));
  smb2_queue_pdu(smb2, pdu);
}
#else
static inline void send_interim_pending(struct smb2_context *smb2, uint8_t command) {}
#endif

// SET_EOF can take minutes on the Z80. Flush only outgoing PDUs here:
// reading/re-entering dispatch would invalidate the active request/slot.
static bool send_resize_pending(struct smb2_context *smb2)
{
  struct smb2_error_reply err = {};
  struct smb2_pdu *pdu = smb2_cmd_error_reply_async(smb2, &err,
      SMB2_SET_INFO, SMB2_STATUS_PENDING, NULL, NULL);
  if (!pdu) return false;
  smb2_set_pdu_message_id(smb2, pdu, smb2_get_last_request_message_id(smb2));
  smb2_queue_pdu(smb2, pdu);
  return smb2_service(smb2, POLLOUT) >= 0;
}

static bool same_path(const char *a, const char *b) {
  const char *ae=a+strlen(a), *be=b+strlen(b);
  while (a<ae && b<be) {
    uint32_t x=smb_name_fold(smb_name_char(&a,ae)), y=smb_name_fold(smb_name_char(&b,be));
    if (x=='\\') x='/';
    if (y=='\\') y='/';
    if (x!=y) return false;
  }
  return a==ae && b==be;
}
static vfs_open_entry *reservation_for(const char *path) {
  for (auto &entry : open_table)
    if (entry.in_use && entry.reserved_upload && same_path(entry.path,path)) return &entry;
  return NULL;
}

// Match either the object itself or a descendant, never a sibling sharing
// its spelling ("foo" must not match "foobar"). Return the suffix offset.
static int path_suffix(const char *path, const char *parent) {
  size_t n=strlen(parent);
  if (strlen(path)<n || (path[n] && path[n]!='/' && path[n]!='\\')) return -1;
  char prefix[256];
  if (n>=sizeof(prefix)) return -1;
  memcpy(prefix,path,n); prefix[n]=0;
  return same_path(prefix,parent) ? (int)n : -1;
}

#include "vfs_directory.inc"
#include "vfs_notify.inc"

static void publish_size(const char *path, uint64_t size) {
  for (auto &entry : open_table)
    if (entry.in_use && same_path(entry.path,path)) entry.size=size;
}

static bool ensure_file_context(vfs_open_entry *slot) {
  if (slot->z80_opened) return true;
  if (!release_file_context(slot)) return false;
  uint8_t wire[260] = { VFS_OP_OPEN }, status;
  uint16_t n=strlen(slot->path); uint32_t len; const uint8_t *data;
  memcpy(wire+1,&n,2); memcpy(wire+3,slot->path,n); wire[3+n]=0;
  if (!vfs_command_sync(wire[0],wire,4+n,5000,&status,&data,&len) || status || len<4) return false;
  memcpy(&slot->z80_handle,data,4); slot->z80_opened=true;
  return true;
}

static bool reservation_command(vfs_open_entry *slot, uint8_t op,
                                uint32_t target, uint32_t capacity) {
  if (!ensure_file_context(slot)) return false;
  uint8_t wire[16] = {0x50}, status; const uint8_t *data; uint32_t len;
  memcpy(wire+1,&slot->z80_handle,4); wire[5]=op;
  memcpy(wire+6,&target,4); memcpy(wire+10,&capacity,4);
  return vfs_command_sync(wire[0],wire,sizeof(wire),120000,&status,&data,&len) && !status && len==4;
}

static bool cleanup_reservation(vfs_open_entry *slot) {
  if (!slot->reserved_upload) return true;
  if (!reservation_command(slot,0x83,0,0)) return false;
  slot->reserved_upload=false;
  slot->reserved_capacity=0;
  bool changed=slot->size!=slot->initialized_prefix;
  publish_size(slot->path,slot->initialized_prefix);
  if (changed) filesystem_changed(slot->path,false,3,0x18);
  return true;
}

// Windows ignores a late deletion failure on CLOSE after a successful
// disposition request. Validate directories before acknowledging intent.
// Never use a handle's cached listing: other handles may have changed it.
static int check_delete_directory(const char *path)
{
  size_t n = strlen(path);
  if (!n) return -EACCES; // never delete the exported root
  if (n > 255) return -EINVAL;
  if (!release_file_context()) return -EIO;
  uint8_t wire[5 + 255] = { VFS_OP_READDIR };
  uint16_t bytes = (uint16_t)n;
  memcpy(wire + 1, &bytes, 2);
  memcpy(wire + 3, path, n);
  wire[3+n] = wire[4+n] = 0; // first page, skip=0
  uint8_t status;
  const uint8_t *data;
  uint32_t len;
  if (!vfs_command_sync(VFS_OP_READDIR, wire, n+5, 5000, &status, &data, &len) ||
      status || len < 2) return -EIO;
  return (data[0] || data[1]) ? -ENOTEMPTY : 0;
}

static int create_handler(struct smb2_server *srvr, struct smb2_context *smb2,
                           struct smb2_create_request *req,
                           struct smb2_create_reply *rep)
{
  read_window.clear();
  ESP_LOGI(TAG, "create_handler: name=%s", req->name ? req->name : "(null)");
  // Neither branch below used to zero *rep first - fields this function
  // never touches (oplock_level/flags/timestamps, and critically
  // create_context_length/offset/create_context) were left as whatever
  // garbage sat on the stack. Harmless by luck under Phase 1's exact stack
  // layout; a real bug once this function's own locals changed the layout -
  // a nonzero create_context_length paired with a garbage create_context
  // pointer is exactly the kind of thing that would make the framework
  // encode nonsense into the CREATE reply and Explorer choke on it with a
  // generic, unhelpful error.
  memset(rep, 0, sizeof(*rep));

  rpc_pipe_type type = rpc_pipe_type_for_name(req->name);
  if (type != RPC_PIPE_NONE)
  {
    vfs_assign_file_id(rep->file_id);
    rpc_pipe_open(rep->file_id, type, smb2);
    // A real named pipe is being opened (it already "exists"), not
    // created/superseded, and isn't a normal file - the example's generic
    // defaults (FILE_SUPERSEDED, FILE_ATTRIBUTE_NORMAL) don't fit here.
    rep->create_action = 1; // FILE_OPENED (not defined as a constant in smb2.h)
    rep->file_attributes = 0;
    fill_create_context_reply(rep, req->create_context, req->create_context_length);
    return 0;
  }

  if (is_unimplemented_rpc_pipe_name(req->name))
    return -1;

  // Everything else - including the share root itself (req->name empty or
  // NULL) and any well-known housekeeping file like desktop.ini - goes
  // through one real STAT. do_stat("") on the Z80 side already special-
  // cases an empty path as the share root directory, so no separate
  // root-branch is needed here; a nonexistent path (desktop.ini included)
  // just fails STAT and falls through to the same "not found" rejection.
  const char *path = req->name ? req->name : "";
  if (resize_job.owner && same_path(path, resize_job.slot->path)) return -EBUSY;
  // Retry a failed disconnect cleanup when the client reconnects. A failed
  // attempt retains the slot; a successful one needs no ESP restart.
  if (auto *orphan=reservation_for(path)) {
    if (!orphan->owner) {
      send_interim_pending(smb2,SMB2_CREATE);
      if (!cleanup_reservation(orphan) || !release_file_context()) return -EIO;
      directory_release(orphan);
      notify_close(orphan,VFS_NOTIFY_CLEANUP,false);
      memset(orphan,0,sizeof(*orphan));
    }
  }
  // Watches keep directory handles open for a long time. Check capacity
  // BEFORE creating/truncating anything: an out-of-handles failure must
  // never destroy a file even though CREATE is reported as unsuccessful.
  // CREATE runs on the single network executor, so no other CREATE can
  // claim this still-free slot while the synchronous WC commands run.
  vfs_open_entry *slot = vfs_alloc_slot();
  if (!slot) return -ENOMEM;
  if (!release_file_context()) return -1;
  uint16_t path_len = (uint16_t)strlen(path);
  if (path_len > 255) return -1;

  uint8_t sreq[3 + 256];
  sreq[0] = VFS_OP_STAT;
  memcpy(sreq + 1, &path_len, 2);
  memcpy(sreq + 3, path, path_len);

  send_interim_pending(smb2, SMB2_CREATE);

  uint8_t status;
  const uint8_t *data;
  uint32_t len;
  bool is_dir;
  uint64_t size;
  bool created_now = false;
  bool read_only = false;
  bool truncated_now = false;
  uint32_t z80_handle = 0;

  // Mirrors smbvfs/src/main.c's OPEN_CREATE_IF_MISSING/OPEN_TRUNCATE_IF_EXISTS.
  bool want_create = req->create_disposition == SMB2_FILE_CREATE ||
                      req->create_disposition == SMB2_FILE_OPEN_IF ||
                      req->create_disposition == SMB2_FILE_OVERWRITE_IF ||
                      req->create_disposition == SMB2_FILE_SUPERSEDE;
  bool want_truncate = req->create_disposition == SMB2_FILE_OVERWRITE ||
                        req->create_disposition == SMB2_FILE_OVERWRITE_IF ||
                        req->create_disposition == SMB2_FILE_SUPERSEDE;

  if (!vfs_command_sync(VFS_OP_STAT, sreq, 3 + path_len, 5000, &status, &data, &len) ||
      status != 0 || len < 9)
  {
    // Doesn't exist yet - Explorer's file-upload path: FILE_CREATE/
    // FILE_OPEN_IF/FILE_OVERWRITE_IF/FILE_SUPERSEDE all permit making a
    // brand-new file (FILE_OPEN and FILE_OVERWRITE require the file to
    // already exist, matching MS-SMB2's own semantics - correctly fail
    // here since STAT just told us it doesn't).
    if (!want_create) return -1;

    if (req->create_options & SMB2_FILE_DIRECTORY_FILE) {
      sreq[0] = VFS_OP_MKDIR;
      if (!vfs_command_sync(VFS_OP_MKDIR, sreq, 3+path_len, 5000, &status, &data, &len) || status) return -1;
      is_dir = true;
      size = 0;
      created_now = true;
    } else {
    uint8_t oreq[4 + 256];
    oreq[0] = VFS_OP_OPEN;
    memcpy(oreq + 1, &path_len, 2);
    memcpy(oreq + 3, path, path_len);
    oreq[3 + path_len] = 0x01;   // OPEN_CREATE_IF_MISSING

    send_interim_pending(smb2, SMB2_CREATE);
    if (!vfs_command_sync(VFS_OP_OPEN, oreq, 4 + path_len, 5000, &status, &data, &len) ||
        status != 0 || len < 4)
    {
      ESP_LOGW(TAG, "create_handler: create '%s' failed", path);
      return -1;
    }
    memcpy(&z80_handle, data, 4);
    is_dir = false;
    size = 0;
    created_now = true;
    }
  }
  else
  {
    is_dir = data[0] != 0;
    read_only = len>=41 && (data[20]&SMB2_FILE_ATTRIBUTE_READONLY);
    memcpy(&size, data + 1, 8);   // u32 size_lo + u32 size_hi, little-endian -> u64 directly
    if (req->create_disposition == SMB2_FILE_CREATE) return -EEXIST;
    if (is_dir && (req->create_options & SMB2_FILE_NON_DIRECTORY_FILE)) return -EISDIR;
    if (!is_dir && (req->create_options & SMB2_FILE_DIRECTORY_FILE)) return -ENOTDIR;

    // FIX (2026-09-10): an existing file being overwritten (FILE_OVERWRITE/
    // OVERWRITE_IF/SUPERSEDE) used to just open normally with no
    // truncation - do_write() on the Z80 side now only supports APPENDing
    // at the file's own current real end (see its own notes on moving off
    // FILEX WRITE_AT), so re-uploading a file that already has real
    // content would otherwise append the new data AFTER the old bytes
    // instead of replacing them. Wipe it back to empty NOW (eager OPEN
    // with OPEN_TRUNCATE_IF_EXISTS - DELFL + fresh MKFILE on the Z80 side,
    // no FILEX SET_EOF32 needed) so the file genuinely starts from offset
    // 0 before Explorer's WRITE calls arrive.
    if (!is_dir && want_truncate && reservation_for(path)) return -EBUSY;
    if (!is_dir && want_truncate && read_only) return -EACCES;
    if (!is_dir && want_truncate)
    {
      uint8_t oreq[4 + 256];
      oreq[0] = VFS_OP_OPEN;
      memcpy(oreq + 1, &path_len, 2);
      memcpy(oreq + 3, path, path_len);
      oreq[3 + path_len] = 0x02;   // OPEN_TRUNCATE_IF_EXISTS

      send_interim_pending(smb2, SMB2_CREATE);
      if (!vfs_command_sync(VFS_OP_OPEN, oreq, 4 + path_len, 5000, &status, &data, &len) ||
          status != 0 || len < 4)
      {
        ESP_LOGW(TAG, "create_handler: truncate '%s' failed", path);
        return -1;
      }
      memcpy(&z80_handle, data, 4);
      size = 0;
      created_now = true;
      truncated_now = true;
    }
  }

  if (created_now) filesystem_changed(path,is_dir,truncated_now?3:1,
      truncated_now?0x18:(is_dir?2:1));
  if (truncated_now) publish_size(path,0);
  if (auto *reserved = reservation_for(path)) size=reserved->size;
  if (is_dir && (req->create_options & SMB2_FILE_DELETE_ON_CLOSE)) {
    int ret = check_delete_directory(path);
    if (ret) return ret;
  }
  memset(slot, 0, sizeof(*slot));
  slot->in_use = true;
  strncpy(slot->path, path, sizeof(slot->path) - 1);
  slot->is_dir = is_dir;
  slot->read_only = read_only;
  slot->size = size;
  slot->owner = smb2;
  slot->tree_id=smb2_get_server_tree_id(smb2);
  slot->access=req->desired_access;
  if (slot->access & (0x10000000u|0x80000000u|0x02000000u)) slot->access|=SMB2_FILE_LIST_DIRECTORY;
  if (created_now && !is_dir)
  {
    slot->z80_opened = true;
    slot->z80_handle = z80_handle;
  }
  // Windows Explorer deletes files on a REMOTE share this way (bypassing
  // the recycle bin, which network shares don't support) - CREATE with
  // FILE_DELETE_ON_CLOSE set in create_options, then a plain CLOSE, no
  // separate SET_INFO(FileDispositionInformation) at all (confirmed on
  // real hardware: set_info_handler() never fired for a real Explorer
  // "Delete", yet Explorer reported success and the file was never
  // actually removed - CREATE+CLOSE alone, this flag ignored). Latches
  // the same delete_pending flag set_info_handler() also uses, so either
  // mechanism results in a real VFS_OP_DELETE from close_handler().
  // Directories included (2026-09-09) - do_delete() on the Z80 side tries
  // both WC_FILE_FLAG and WC_DIR_FLAG.
  if (req->create_options & SMB2_FILE_DELETE_ON_CLOSE)
    slot->delete_pending = true;
  // TEMP DIAGNOSTIC (2026-09-09): confirm whether Explorer even sets this
  // flag on a directory's own CREATE (as opposed to relying on a later
  // SET_INFO, which set_info_handler() would also latch onto the slot).
  if (is_dir)
    ESP_LOGI(TAG, "create_handler: dir '%s' create_options=0x%x delete_pending=%d",
             path, (unsigned)req->create_options, (int)slot->delete_pending);
  // TEMP DIAGNOSTIC (2026-09-10): tracking down an empty-file-downloaded
  // regression after moving READ off FILEX - confirm what STAT is actually
  // reporting for a nested file's size now.
  if (!is_dir)
    ESP_LOGI(TAG, "create_handler: file '%s' size=%llu created_now=%d",
             path, (unsigned long long)size, (int)created_now);
  vfs_assign_file_id(slot->file_id);
  memcpy(rep->file_id, slot->file_id, SMB2_FD_SIZE);

  rep->create_action = created_now ? 2 : 1; // FILE_CREATED : FILE_OPENED (not defined as constants in smb2.h)
  rep->file_attributes = is_dir ? SMB2_FILE_ATTRIBUTE_DIRECTORY : SMB2_FILE_ATTRIBUTE_NORMAL;
  rep->allocation_size = size;
  rep->end_of_file = size;
  fill_create_context_reply(rep, req->create_context, req->create_context_length);
  return 0;
}

static int close_handler(struct smb2_server *srvr, struct smb2_context *smb2,
                          struct smb2_close_request *req,
                          struct smb2_close_reply *rep)
{
  read_window.clear();
  if (!vfs_find_slot(req->file_id) && !rpc_pipe_is_open(req->file_id)) return -EBADF;
  rpc_pipe_close(req->file_id);

  vfs_open_entry *slot = vfs_find_slot(req->file_id);
  if (slot)
  {
    if (slot->owner!=smb2) return -EBADF;
    if (resize_job.slot == slot) finish_resize(SMB2_STATUS_CANCELLED);
    if (slot->reserved_upload) {
      send_interim_pending(smb2, SMB2_CLOSE);
      if (!cleanup_reservation(slot)) return -EIO;
    }
    uint8_t status;
    const uint8_t *data;
    uint32_t len;

    if (!close_file_context(slot)) return -EIO;

    // SET_INFO(FileDispositionInformation) landed here earlier (see
    // set_info_handler()) - do the real delete now that the Z80 side has
    // already closed its own file stream (if it was ever opened at all;
    // a file whose only READ was e.g. a zero-length probe may never have
    // called VFS_OP_OPEN).
    int delete_ret = 0;
    if (slot->delete_pending) {
      if (auto *reserved=reservation_for(slot->path))
        if (!cleanup_reservation(reserved)) return -EIO;
    }
    if (slot->delete_pending)
    {
      // Cleanup may have switched the physical WC context to another handle
      // of this file. Close that context before unlinking its FAT chain.
      if (!release_file_context()) return -EIO;
      uint16_t path_len = (uint16_t)strlen(slot->path);
      if (path_len > 256) path_len = 256;
      uint8_t dreq[3 + 256];
      dreq[0] = VFS_OP_DELETE;
      memcpy(dreq + 1, &path_len, 2);
      memcpy(dreq + 3, slot->path, path_len);
      // Freeing a 100 MiB FAT chain exceeds 30 seconds at 14 MHz. Keep the
      // bridge request alive until WC finishes, as for large reads/writes.
      // On timeout vfs_request fails closed to reject any late completion.
      bool answered = vfs_command_sync(VFS_OP_DELETE, dreq, 3 + path_len, 120000, &status, &data, &len);
      // FIX (2026-09-09): this used to compute `ok` and only log it - the
      // CLOSE reply always returned 0 (success) regardless, so Explorer
      // reported "deleted" even on failure. Root cause of the directory
      // case turned out to be upstream (WC's DELFL lying about success for
      // non-empty directories, see main.c's do_delete()) - main.c now
      // refuses non-empty directories itself and returns op_status=2 for
      // that case, which we map to a real SMB2_STATUS_DIRECTORY_NOT_EMPTY
      // (via a libsmb2.c patch to smb2_close_request_cb) instead of lying
      // back to Explorer. Any other non-zero status is a generic failure.
      if (!answered || status != 0)
        delete_ret = (answered && status == 2) ? -2 : -1;
      ESP_LOGI(TAG, "close_handler: DELETE '%s' is_dir=%d -> %s",
               slot->path, (int)slot->is_dir,
               delete_ret == 0 ? "ok" : (delete_ret == -2 ? "NOT_EMPTY" : "FAILED"));
    }

    if (slot->delete_pending && !delete_ret)
      filesystem_changed(slot->path,slot->is_dir,2,slot->is_dir?2:1);
    notify_close(slot,VFS_NOTIFY_CLEANUP);
    directory_release(slot);
    slot->in_use = false;

    if (delete_ret != 0)
      return delete_ret;
  }

  memset(rep, 0, sizeof(*rep));
  return 0;
}

// Fires when a client connection is torn down (clean disconnect or a
// dropped/reset TCP connection - the latter never gets a matching CLOSE for
// whatever handles were open at the time). open_table[] and the RPC pipe
// table are both small, fixed-size, and global - persisting across
// connections rather than per-session - so an unclean disconnect used to
// leak its slots forever (confirmed on real hardware: repeated Explorer
// connection attempts during testing gradually exhausted VFS_MAX_OPEN,
// after which new CREATE calls started intermittently failing with
// STATUS_NOT_IMPLEMENTED for no visible reason).
//
// Scoped to THIS `smb2` connection only, not a blanket reset - Explorer can
// have more than one connection open at once (e.g. a brief IPC$ probe
// connection alongside the one it actually browses with), and a first
// attempt at this fix that wiped every slot on ANY disconnect was confirmed
// on real hardware to break things worse: one connection's teardown yanked
// the pipes out from under a DIFFERENT, still-active connection mid-RPC-
// bind, forcing it to restart the whole wkssvc/srvsvc handshake and loop on
// that forever instead of ever reaching the real share.
static int destruction_handler(struct smb2_server *srvr, struct smb2_context *smb2)
{
  cancel_filesystem_requests(smb2);
  statfs_cancel_owner(smb2,0);
  directory_disconnect(smb2);
  notify_owner(smb2,0,false);
  // Drop the job BEFORE releasing slots or destroying its connection.
  if (resize_job.owner == smb2) abandon_resize();
  conn_stats *stats = (conn_stats*)smb2_get_opaque(smb2);
  if (stats)
  {
    int64_t elapsed_ms = (esp_timer_get_time() - stats->connect_us) / 1000;
    ESP_LOGI(TAG, "connection %p closed after %lldms: %u ioctl reqs, %u harmless DFS/etc warnings",
             (void*)smb2, (long long)elapsed_ms,
             (unsigned)stats->ioctl_count, (unsigned)stats->harmless_ioctl_warnings);
    free(stats->query_reply);
    free(stats);
  }

  for (int i = 0; i < VFS_MAX_OPEN; i++)
  {
    if (open_table[i].in_use && open_table[i].owner == smb2)
    {
      // READ/WRITE never changes owner/in_use. Only cleanup is deferred.
      open_table[i].orphaned = true;
    }
  }
  if (!filesystem_worker_active()) cleanup_orphaned_handles();
  rpc_pipe_reset_for_owner(smb2);
  return 0;
}

static void cleanup_orphaned_handles()
{
  for (int i = 0; i < VFS_MAX_OPEN; i++) {
    if (open_table[i].in_use && open_table[i].orphaned) {
      if (!cleanup_reservation(&open_table[i])) {
        // Keep ownership of any uncertain allocation; do not silently reuse
        // this slot or expose its reserved bytes as initialized file data.
        open_table[i].owner=NULL;
        continue;
      }
      if (open_table[i].z80_opened)
      {
        uint8_t creq[5];
        uint8_t status;
        const uint8_t *data;
        uint32_t len;
        creq[0] = VFS_OP_CLOSE;
        memcpy(creq + 1, &open_table[i].z80_handle, 4);
        vfs_command_sync(VFS_OP_CLOSE, creq, 5, 5000, &status, &data, &len);
      }
      directory_release(&open_table[i]);
      memset(&open_table[i], 0, sizeof(open_table[i]));
    }
  }

}

static int flush_handler(struct smb2_server *srvr, struct smb2_context *smb2,
                          struct smb2_flush_request *req)
{
  return 0;
}

// A single SMB2 READ can ask for far more than the Z80's own per-call cap
// (RES_BUF_SIZE, 4096 bytes on the wire) - loop internally. Capped here too
// (rather than serving req->length in full, how ever large) to bound one
// handler call's latency/heap use; a client that wants more just issues
// another READ at the next offset, same as it would for a slower disk.
#define VFS_READ_MAX_PER_CALL 65536

// Network-task-only fast path, called with the filesystem worker idle.
// Return 1 on a miss: no disk operation, mutation or partial reply is allowed
// here. Keep reservations on the ordinary path so initialized-prefix rules
// remain authoritative. Cache identity alone never authorizes another client.
static int read_file_cached(struct smb2_server *server, struct smb2_context *owner,
                            struct smb2_read_request *req, struct smb2_read_reply *rep)
{
  if (server->stop_requested) return 1;
  auto *slot=vfs_find_slot(req->file_id);
  if (!slot || slot->owner!=owner || slot->orphaned || slot->is_dir ||
      !slot->z80_opened || reservation_for(slot->path) ||
      (resize_job.owner && same_path(slot->path,resize_job.slot->path))) return 1;
  uint32_t want=req->length;
  if (want>VFS_READ_MAX_PER_CALL) want=VFS_READ_MAX_PER_CALL;
  if (req->offset>=slot->size) want=0;
  else if (want>slot->size-req->offset) want=(uint32_t)(slot->size-req->offset);
  if (want && !read_window.contains(slot,req->offset,want)) return 1;
  uint8_t *out=want ? (uint8_t*)malloc(want) : nullptr;
  if (want && !out) return -ENOMEM;
  if (want) read_window.copy(slot,req->offset,out,want);
  rep->data=out; rep->data_length=want;
  rep->data_remaining=0; rep->data_offset=0;
  return 0;
}

static int read_file_handler(struct smb2_server *srvr, struct smb2_context *smb2,
                         struct smb2_read_request *req,
                         struct smb2_read_reply *rep)
{
  vfs_open_entry *slot = vfs_find_slot(req->file_id);
  if (!slot || slot->is_dir)
  {
    rep->data = NULL;
    rep->data_length = 0;
    rep->data_remaining = 0;
    return -1;
  }

  if (resize_job.owner && same_path(slot->path, resize_job.slot->path)) return -EBUSY;

  vfs_open_entry *reserved = reservation_for(slot->path);
  if (reserved) slot->size=reserved->size;

  if (req->offset >= slot->size)
  {
    // Real EOF, per the size STAT reported at CREATE time.
    rep->data = NULL;
    rep->data_length = 0;
    rep->data_remaining = 0;
    return 0;
  }

  uint8_t status;
  const uint8_t *data;
  uint32_t len;

  if (!slot->z80_opened)
  {
    if (!release_file_context(slot)) return -1;
    uint16_t path_len = (uint16_t)strlen(slot->path);
    if (path_len > 256) path_len = 256;
    uint8_t oreq[4 + 256];
    oreq[0] = VFS_OP_OPEN;
    memcpy(oreq + 1, &path_len, 2);
    memcpy(oreq + 3, slot->path, path_len);
    oreq[3 + path_len] = 0; // Read-only OPEN must never inherit stale truncate flags.

    if (!vfs_command_sync(VFS_OP_OPEN, oreq, 4 + path_len, 5000, &status, &data, &len) ||
        status != 0 || len < 4)
    {
      // Most likely cause: the Z80 plugin's single real file stream is
      // already open for a different handle (see the file header comment).
      ESP_LOGW(TAG, "read_handler: OPEN '%s' failed", slot->path);
      rep->data = NULL;
      rep->data_length = 0;
      rep->data_remaining = 0;
      return -1;
    }
    memcpy(&slot->z80_handle, data, 4);
    slot->z80_opened = true;
  }

  uint32_t want = req->length;
  if (want > VFS_READ_MAX_PER_CALL) want = VFS_READ_MAX_PER_CALL;
  if (want > slot->size-req->offset) want=(uint32_t)(slot->size-req->offset);

  uint8_t *out = (uint8_t*)malloc(want);
  if (!out) return -ENOMEM;

  uint32_t filled = 0;
  uint64_t offset = req->offset;
#ifdef SMB_PROFILE_VFS
  int64_t profile_start = esp_timer_get_time(), profile_bridge = 0;
  uint32_t profile_calls = 0;
#endif

  while (filled < want)
  {
    if (file_io_cancelled(srvr)) { free(out); return -ECANCELED; }
    uint32_t chunk = want - filled;
    if (reserved) {
      if (offset >= reserved->initialized_prefix) {
        memset(out+filled,0,chunk); filled+=chunk; break;
      }
      if (chunk > reserved->initialized_prefix-offset)
        chunk=(uint32_t)(reserved->initialized_prefix-offset);
    }
    uint32_t cached=read_window.copy(slot,offset,out+filled,chunk);
    if (cached) { filled+=cached; offset+=cached; continue; }
    // Keep Z80 reads sector-aligned even when the SMB client advances by
    // 256 KiB-16, or starts at an odd byte. Only ESP copies the prefix/tail.
    // The following READ consumes the saved block before advancing the stream.
    uint64_t aligned=offset&~uint64_t(511);
    uint32_t skip=(uint32_t)(offset-aligned);
    // Small (e.g. 4 KiB Get-FileHash/gvfs) requests must not pay a complete
    // SPI transaction and CMD18 start/stop for every small network read.
    // Cache one physical block in PSRAM, bounded by the initialized EOF.
    uint32_t wire_size=smb_read_window::capacity;
    uint64_t physical_end=reserved ? reserved->initialized_prefix : slot->size;
    if (wire_size>physical_end-aligned) wire_size=(uint32_t)(physical_end-aligned);
    uint32_t off_lo = (uint32_t)aligned;
    uint32_t off_hi = (uint32_t)(aligned >> 32);
    uint8_t rreq[17];
    // Wire format: u8 op, u32 handle, u32 offset_lo, u32 offset_hi, u32 size
    // Send aligned offsets; the block window above preserves sequential
    // continuation even when the network request ends inside a sector.
    rreq[0] = VFS_OP_READ;
    memcpy(rreq + 1, &slot->z80_handle, 4);
    memcpy(rreq + 5, &off_lo, 4);
    memcpy(rreq + 9, &off_hi, 4);
    memcpy(rreq + 13, &wire_size, 4);

#ifdef SMB_PROFILE_VFS
    int64_t bridge_start = esp_timer_get_time();
#endif
    // WC may need to walk a large FAT chain for Explorer's first tail read.
    // The SMB request already has an interim PENDING reply. Do not abandon
    // that legitimate seek after 5 seconds and enqueue overlapping retries.
    bool answered = vfs_command_sync(VFS_OP_READ, rreq, 17, 120000, &status, &data, &len);
#ifdef SMB_PROFILE_VFS
    profile_bridge += esp_timer_get_time() - bridge_start;
    ++profile_calls;
#endif
    if (!answered || status != 0)
    {
      read_window.clear();
#ifdef SMB_PROFILE_VFS
      printf("SMBPERF READ_FAIL offset=%u size=%u answered=%u status=%u\n",
             (unsigned)off_lo, (unsigned)chunk, (unsigned)answered,
             answered ? (unsigned)status : 255u);
#endif
      if (filled == 0) { free(out); rep->data = NULL; rep->data_length = 0; rep->data_remaining = 0; return -1; }
      break;   // return what we already collected rather than discard it
    }
    if (len <= skip) {
      read_window.clear();
      // An unexpected early EOF is an error, not a successful empty download.
      if (!filled && offset < slot->size) { free(out); return -EIO; }
      break;
    }
    if (len > wire_size) {
      read_window.clear();
      free(out);
      return -EIO;
    }
    uint32_t copied=len-skip;
    if(copied>chunk) copied=chunk;
    if(skip+copied<len) read_window.remember(slot,aligned,data,len);
    else read_window.clear();
    memcpy(out + filled, data+skip, copied);
    filled += copied;
    offset += copied;
  }

  if (filled == 0)
  {
    free(out);
    rep->data = NULL;
    rep->data_length = 0;
    rep->data_remaining = 0;
    return 0;
  }

  rep->data_offset = 0;
  rep->data_length = filled;
  rep->data_remaining = 0;
  rep->data = out;
#ifdef SMB_PROFILE_VFS
  profile_io(false, filled, profile_calls, profile_bridge, esp_timer_get_time()-profile_start);
#endif
  return 0;
}

// One VFS_OP_WRITE request must fit inside REQ_BUF_SIZE/VFS_REQUEST_MAX
// as op(1)+handle(4)+offset_lo(4)+offset_hi(4)+size(4)+data -
// 17 bytes of header, leaving this much room for the payload per round
// trip. Small compared to a typical SMB2 WRITE (Explorer sends up to
// 64KB+ per call) - write_handler() below loops, same idea as
// read_handler()'s VFS_READ_MAX_PER_CALL looping on the way in.
#define VFS_WRITE_MAX_PER_CALL 15360
static_assert(VFS_WRITE_MAX_PER_CALL + 18 <= VFS_REQUEST_MAX, "VFS write capacity");
// The server processes callbacks serially. Keep the larger packet out of
// its 8 KiB task stack. Older addons return unsupported for CAPACITY and
// retain their 2031-byte data limit; never send them an oversized DMA.
static uint8_t vfs_write_packet[18 + VFS_WRITE_MAX_PER_CALL];
static uint32_t vfs_write_limit = 0;
static bool vfs_banked_write = false;
static bool vfs_banked_append = false;
static uint32_t vfs_ordinary_write_limit = 2031;
static uint8_t vfs_write_header = 17;
static bool vfs_resize_progress = false;

static uint32_t negotiated_write_limit()
{
  if (vfs_write_limit) return vfs_write_limit;
  const uint8_t op = VFS_OP_CAPACITY;
  uint8_t status;
  const uint8_t *data;
  uint32_t len, capacity = 0;
  if (!vfs_command_sync(op, &op, 1, 5000, &status, &data, &len)) return 0;
  if (!status && len == 4) memcpy(&capacity, data, 4);
  vfs_write_header = (capacity & VFS_CAP_ALIGNED_WRITE) ? 18 : 17;
  vfs_resize_progress = (capacity & VFS_CAP_RESIZE_PROGRESS) != 0;
  vfs_reserved_upload = (capacity & VFS_CAP_RESERVED_UPLOAD) != 0;
  const bool banked_write = (capacity & VFS_CAP_BANKED_WRITE) != 0;
  const bool large_write = banked_write && (capacity & VFS_CAP_LARGE_WRITE) != 0;
  vfs_banked_write = banked_write;
  vfs_banked_append = banked_write && (capacity & VFS_CAP_BANKED_APPEND) != 0;
  capacity &= ~(VFS_CAP_ALIGNED_WRITE | VFS_CAP_RESIZE_PROGRESS | VFS_CAP_RESERVED_UPLOAD | VFS_CAP_BANKED_WRITE | VFS_CAP_LARGE_WRITE | VFS_CAP_BANKED_APPEND);
  // The banked payload capacity does not describe the resident APPEND buffer.
  // Keep ordinary writes within its advertised size, including the header.
  vfs_ordinary_write_limit = capacity > vfs_write_header ?
    ((capacity-vfs_write_header)/512)*512 : 2031;
  if (!vfs_ordinary_write_limit) vfs_ordinary_write_limit = 2031;
  if (vfs_ordinary_write_limit > 3072) vfs_ordinary_write_limit = 3072;
  vfs_write_limit = (vfs_reserved_upload || vfs_banked_append) ? (large_write ? 15360 : banked_write ? 4096 : 3072) :
    (capacity >= 17 + 4096 ? 4096 : 2031);
  return vfs_write_limit;
}

#ifdef SMB_IO_DIAGNOSTICS
static bool check_write_pattern(const char *stage, const uint8_t *bytes, uint32_t offset, uint32_t size)
{
  for (uint32_t i=0; i<size; ++i) {
    uint32_t n=offset+i;
    uint8_t expected=(n*37u)^(n>>8)^(n>>17);
    uint8_t actual=((const volatile uint8_t *)bytes)[i];
    if (actual != expected) {
      printf("SMBIO stage=%s offset=%u actual=%u expected=%u buffer=%p\n",stage,(unsigned)n,actual,expected,bytes);
      return false;
    }
  }
  return true;
}
#endif

static int write_file_handler(struct smb2_server *srvr, struct smb2_context *smb2,
                          struct smb2_write_request *req,
                          struct smb2_write_reply *rep)
{
  read_window.clear();
  vfs_open_entry *slot = vfs_find_slot(req->file_id);
  if (!slot || slot->is_dir)
  {
    rep->count = 0;
    rep->remaining = 0;
    return -1;
  }

  if (resize_job.owner && same_path(slot->path, resize_job.slot->path)) return -EBUSY;
  if (req->offset > UINT32_MAX || req->length > UINT32_MAX-req->offset ||
      (req->length && !req->buf)) return -EINVAL;
  rep->count=rep->remaining=0;
  if (slot->read_only) return -EACCES;
  if (!req->length) return 0; // a zero-byte WRITE cannot extend EOF

  uint8_t status;
  const uint8_t *data;
  uint32_t len;

  // create_handler() already opens (with create-if-missing) any file it
  // had to make from scratch, so z80_opened is only ever false here for a
  // pre-existing file being written to for the first time this handle.
  if (!slot->z80_opened)
  {
    if (!release_file_context(slot)) return -1;
    uint16_t path_len = (uint16_t)strlen(slot->path);
    if (path_len > 256) path_len = 256;
    uint8_t oreq[4 + 256];
    oreq[0] = VFS_OP_OPEN;
    memcpy(oreq + 1, &path_len, 2);
    memcpy(oreq + 3, slot->path, path_len);
    oreq[3 + path_len] = 0;   // already confirmed to exist by CREATE's STAT

    if (!vfs_command_sync(VFS_OP_OPEN, oreq, 4 + path_len, 5000, &status, &data, &len) ||
        status != 0 || len < 4)
    {
      ESP_LOGW(TAG, "write_handler: OPEN '%s' failed", slot->path);
      rep->count = 0;
      rep->remaining = 0;
      return -1;
    }
    memcpy(&slot->z80_handle, data, 4);
    slot->z80_opened = true;
  }

  uint32_t total_written = 0;
  const uint32_t write_limit = negotiated_write_limit();
  if (!write_limit) return -EIO;
  vfs_open_entry *reserved = reservation_for(slot->path);
  if (!reserved && vfs_reserved_upload && !slot->tail_normalized) {
    // A power loss can leave allocated clusters past the durable EOF. Never
    // feed that chain to legacy APPEND without releasing its unused suffix.
    if (!reservation_command(slot,0x83,0,0)) return -EIO;
    slot->tail_normalized=true;
  }
  if (reserved && (req->offset > reserved->reserved_capacity ||
      req->length > reserved->reserved_capacity-req->offset)) return -EINVAL;
  if (reserved && !reservation_command(slot,0x84,(uint32_t)reserved->size,0)) return -EIO;
#ifdef SMB_PROFILE_VFS
  if (req->offset != slot->size)
    printf("SMBPERF WRITE_ORDER offset=%llu known_size=%llu length=%u\n",
           (unsigned long long)req->offset, (unsigned long long)slot->size,
           (unsigned)req->length);
#endif
  uint64_t offset = req->offset;
  const uint8_t *src = req->buf;
  uint32_t remaining = req->length;
  // CopyFile can send the final block before a middle block (0/128/64 KiB).
  // Initialize only the actual hole, in cancellable write-sized batches,
  // before publishing bytes after it, preserving the runtime's data-before-
  // EOF commit order. Sequential writes and reserve
  // itself do not zero-fill. Internal zeros are NOT acknowledged payload.
  const uint64_t initialized = reserved ? reserved->initialized_prefix : slot->size;
  if (offset > initialized) offset=initialized;
#ifdef SMB_PROFILE_VFS
  int64_t profile_start = esp_timer_get_time(), profile_bridge = 0;
  uint32_t profile_calls = 0;
#endif
#ifdef SMB_IO_DIAGNOSTICS
  bool diagnostic = !strcmp(slot->path, "SMBTEST/SUB/BIG.BIN") || !strcmp(slot->path, "SMBTEST\\SUB\\BIG.BIN");
  if (!offset) printf("SMBIO guard path=%s active=%u\n",slot->path,(unsigned)diagnostic);
  if (diagnostic && !check_write_pattern("SMB-receive",src,(uint32_t)offset,remaining)) return -EIO;
#endif

  while (remaining > 0)
  {
    if (file_io_cancelled(srvr)) return -ECANCELED;
    bool filling_gap=offset < req->offset;
    uint32_t chunk = filling_gap ? (uint32_t)(req->offset-offset) : remaining;
    if (chunk > write_limit) chunk = write_limit;
    // Older addons only support banked reserved writes; never overrun their
    // resident ordinary-write buffer. New ownfs addons grow in banked batches.
    if (!reserved && vfs_banked_write && !vfs_banked_append && chunk > vfs_ordinary_write_limit)
      chunk = vfs_ordinary_write_limit;

    uint8_t *wreq = vfs_write_packet;
    uint32_t off_lo = (uint32_t)offset;
    uint32_t off_hi = (uint32_t)(offset >> 32);
    wreq[0] = vfs_write_header == 18 ? VFS_OP_WRITE_ALIGNED : VFS_OP_WRITE;
    memcpy(wreq + 1, &slot->z80_handle, 4);
    memcpy(wreq + 5, &off_lo, 4);
    memcpy(wreq + 9, &off_hi, 4);
    memcpy(wreq + 13, &chunk, 4);
    wreq[17] = 0;
    uint8_t header = vfs_write_header;
    if (reserved || vfs_banked_append) {
      wreq[0]=0x50; wreq[5]=reserved ? 0x82 : 0x85;
      uint32_t capacity=reserved ? reserved->reserved_capacity : UINT32_MAX;
      memcpy(wreq+6,&off_lo,4); memcpy(wreq+10,&capacity,4);
      uint16_t count=(uint16_t)chunk; memcpy(wreq+14,&count,2);
      header=16;
    }
    if (filling_gap) memset(wreq+header,0,chunk);
    else memcpy(wreq+header,src,chunk);
#ifdef SMB_IO_DIAGNOSTICS
    if (diagnostic && !filling_gap && (!check_write_pattern("SMB-buffer",src,off_lo,chunk) ||
                       !check_write_pattern("VFS-request",wreq+header,off_lo,chunk))) return -EIO;
#endif

#ifdef SMB_PROFILE_VFS
    int64_t bridge_start = esp_timer_get_time();
#endif
    // Positional writes / rebuilding an append context can traverse a long
    // FAT chain. Like READ, WRITE has already sent SMB interim PENDING.
    bool answered = vfs_command_sync(wreq[0], wreq, header + chunk, 120000, &status, &data, &len);
#ifdef SMB_PROFILE_VFS
    int64_t call_us = esp_timer_get_time() - bridge_start;
    profile_bridge += call_us;
    if (call_us >= 1000000)
      printf("SMBPERF WRITE_SLOW offset=%u us=%llu answered=%u status=%u\n",
             (unsigned)off_lo, (unsigned long long)call_us,
             (unsigned)answered, answered ? (unsigned)status : 255u);
    ++profile_calls;
#endif
    if (!answered ||
        status != 0 || len < 4)
    {
#ifdef SMB_PROFILE_VFS
      printf("SMBPERF WRITE_FAIL offset=%u size=%u answered=%u status=%u\n",
             (unsigned)off_lo, (unsigned)chunk, (unsigned)answered,
             answered ? (unsigned)status : 255u);
#endif
#ifdef SMB_IO_DIAGNOSTICS
      if (answered && status == 0xE0 && len == 6) {
        uint32_t bad; memcpy(&bad,data,4);
        printf("SMBIO stage=Z80-receive offset=%u actual=%u expected=%u\n",(unsigned)bad,data[4],data[5]);
      }
#endif
      if (total_written == 0) { rep->count = 0; rep->remaining = 0; return -1; }
      break;   // return the partial write rather than discard it
    }

    uint32_t written;
    memcpy(&written, data, 4);
    if (written > chunk) return -EIO;
    if (written == 0) { if (filling_gap) return -EIO; break; }

    if (!filling_gap) {
      total_written += written;
      rep->count=total_written; // physical payload progress, not gap bytes
      src += written;
      remaining -= written;
    }
    offset += written;
    // Cancellation between chunks must retain the known durable prefix too.
    if (offset > slot->size) publish_size(slot->path,offset);
    if (reserved && offset > reserved->initialized_prefix)
      reserved->initialized_prefix=(uint32_t)offset;
    if (filling_gap && written < chunk) return -EIO;
    if (written < chunk) break;   // short write - stop rather than loop forever
  }

  if (offset > slot->size) publish_size(slot->path,offset);
  if (reserved) {
    if (offset > reserved->size) reserved->size=offset;
    publish_size(slot->path,reserved->size);
  }

  rep->count = total_written;
  rep->remaining = 0;
#ifdef SMB_PROFILE_VFS
  profile_io(true, total_written, profile_calls, profile_bridge, esp_timer_get_time()-profile_start);
#endif
  return 0;
}

static int lock_handler(struct smb2_server *srvr, struct smb2_context *smb2,
                         struct smb2_lock_request *req)
{
  ESP_LOGI(TAG, "lock_handler");
  return 0;
}

static int ioctl_handler(struct smb2_server *srvr, struct smb2_context *smb2,
                          struct smb2_ioctl_request *req,
                          struct smb2_ioctl_reply *rep)
{
  memset(rep, 0, sizeof(*rep));
  rep->ctl_code = req->ctl_code;

  // Temporary diagnostic (2026-09-03): confirm whether every IOCTL Windows
  // sends actually reaches this handler at all - a packet capture showed a
  // second FSCTL_PIPE_TRANSCEIVE (a repeat NetShareEnum call on an
  // already-used srvsvc pipe, DCE/RPC Call ID 2) go completely unanswered,
  // no reply on the wire and no log line from anywhere below, which is the
  // exact request Windows Explorer then waits ~70s for before giving up
  // and resetting the connection.
  ESP_LOGI(TAG, "ioctl_handler: ctl_code=0x%08x input=%p input_count=%u file_id0=%02x%02x",
           (unsigned)req->ctl_code, (void*)req->input, (unsigned)req->input_count,
           req->file_id[0], req->file_id[1]);
  memcpy(rep->file_id, req->file_id, SMB2_FD_SIZE);

  conn_stats *stats = (conn_stats*)smb2_get_opaque(smb2);
  if (stats) stats->ioctl_count++;

  if (req->ctl_code == SMB2_FSCTL_PIPE_TRANSCEIVE)
  {
    // Windows uses this instead of separate WRITE+READ for named-pipe RPC
    // once a pipe is bound - a combined write-then-read in one round trip.
    // Packet capture showed the plain WRITE+READ path working sometimes
    // and this one being used other times; both need to reach the same
    // rpc_pipe_write()/rpc_pipe_read() logic.
    //
    // req->input can be NULL even with a nonzero-looking ctl_code (a
    // TRANSCEIVE that's really just polling for an already-queued reply,
    // with nothing new to write) - confirmed on real hardware as a crash:
    // rpc_pipe_write() unconditionally read data[2], LoadProhibited at
    // EXCVADDR 0x00000002 (NULL+2) the first time a real client session
    // actually exercised this branch.
    if (req->input && req->input_count > 0)
    {
      int wr = rpc_pipe_write(req->file_id, (const uint8_t*)req->input, req->input_count);
      if (wr != 0)
        ESP_LOGW(TAG, "ioctl_handler: rpc_pipe_write FAILED (%d) for input_count=%u, pipe_open=%d",
                 wr, (unsigned)req->input_count, (int)rpc_pipe_is_open(req->file_id));
    }

    // rpc_pipe_read() always "succeeds" (return 0) even when nothing is
    // queued yet - out_len just comes back 0. A packet capture showed
    // Windows repeatedly sending an EMPTY-input TRANSCEIVE purely to poll
    // "is a reply ready yet", and this handler used to treat "nothing
    // queued" as a hard failure (falling through to `return -1`, which the
    // framework reports as STATUS_NOT_IMPLEMENTED) - every single one of
    // those polls failed, so Explorer kept retrying the whole CREATE/BIND
    // sequence from scratch and eventually gave up entirely. Genuinely
    // empty output on a still-open pipe is a normal, successful poll
    // result; only an unrecognized file_id is a real error.
    const uint8_t *rpc_data = NULL;
    uint32_t rpc_len = 0;
    rpc_pipe_read(req->file_id, &rpc_data, &rpc_len);
    if (rpc_len == 0 && req->input && req->input_count > 0)
      ESP_LOGW(TAG, "ioctl_handler: empty reply after a real (non-poll) write, input_count=%u", (unsigned)req->input_count);
    if (rpc_len > 0)
    {
      rep->output = (uint8_t*)malloc(rpc_len);
      if (!rep->output) return -1;
      memcpy(rep->output, rpc_data, rpc_len);
      rep->output_count = rpc_len;
    }
    else
    {
      rep->output = NULL;
      rep->output_count = 0;
    }
    return rpc_pipe_is_open(req->file_id) ? 0 : -1;
  }

  if (req->ctl_code == SMB2_FSCTL_PIPE_WAIT)
  {
    // Explorer sends this (file_id all-0xff - it's asking about a pipe by
    // name/timeout, not a specific open handle) before it will actually
    // browse into a share, to make sure a named-pipe server instance is
    // ready to accept a connection. Our named pipes (wkssvc/srvsvc) are
    // always instantly available - no listen queue to wait on - so an
    // immediate empty-SUCCESS reply is honest and correct. Confirmed on
    // real hardware this was the last unanswered (STATUS_NOT_IMPLEMENTED)
    // request before Explorer gave up with "the specified server cannot
    // perform the requested operation" while trying to open the share.
    rep->output = NULL;
    rep->output_count = 0;
    return 0;
  }

  // SMB2_FSCTL_VALIDATE_NEGOTIATE_INFO and SMB2_FSCTL_DFS_GET_REFERRALS
  // never reach here - libsmb2.c's smb2_ioctl_request_cb() answers both
  // directly from server/context state before this handler is even called
  // (the DFS one is a vendored-file patch: STATUS_NOT_IMPLEMENTED here made
  // Windows retry it in an escalating burst and eventually abandon the
  // whole connection, even with every other operation succeeding - see that
  // patch's own comment in libsmb2.c). Everything else genuinely is
  // unimplemented; must return <0 so the library actually sends a
  // STATUS_NOT_IMPLEMENTED reply - returning a positive "unhandled" value
  // (as the upstream example does) leaves the request unanswered and the
  // client hanging, since libsmb2.c's dispatcher only checks ret==0 or <0.
  return -1;
}

static int cancel_handler(struct smb2_server *srvr, struct smb2_context *smb2)
{
  uint64_t mid=smb2_get_last_request_message_id(smb2);
  statfs_cancel_request(smb2,mid);
  notify_cancel(smb2,mid);
  if (directory_job.owner==smb2 && directory_job.mid==mid) directory_finish(SMB2_STATUS_CANCELLED);
  cancel_file_io(smb2, smb2_get_last_request_message_id(smb2));
  if (resize_job.owner == smb2 && resize_job.message_id == smb2_get_last_request_message_id(smb2))
    finish_resize(SMB2_STATUS_CANCELLED);
  ESP_LOGI(TAG, "cancel_handler");
  return 0;
}

static int echo_handler(struct smb2_server *srvr, struct smb2_context *smb2)
{
  ESP_LOGI(TAG, "echo_handler");
  return 0;
}


static int query_info_handler(struct smb2_server *srvr, struct smb2_context *smb2,
                               struct smb2_query_info_request *req,
                               struct smb2_query_info_reply *rep)
{
  auto *stats=(conn_stats*)smb2_get_opaque(smb2);
  if (!stats) return -ENOMEM;
  free(stats->query_reply); stats->query_reply=NULL;
  if (rpc_pipe_is_open(req->file_id) &&
      req->info_type == SMB2_0_INFO_FILE &&
      req->file_info_class == SMB2_FILE_NETWORK_OPEN_INFORMATION)
  {
    // A real named pipe reports zero size here. Reporting a nonzero
    // end_of_file (the generic fake-file default) made Windows conclude
    // this wasn't really a pipe and close without ever attempting the RPC
    // bind - confirmed by packet capture (CREATE -> QUERY_INFO -> CLOSE
    // looping, WRITE never happened).
    struct smb2_file_network_open_info *fs =
      (struct smb2_file_network_open_info*)malloc(sizeof(*fs));
    if (!fs) return -1;
    memset(fs, 0, sizeof(*fs));
    fs->file_attributes = SMB2_FILE_ATTRIBUTE_NORMAL;
    rep->output_buffer = (uint8_t*)fs;
    stats->query_reply=fs;
    rep->output_buffer_length = sizeof(*fs);
    return 0;
  }

  vfs_open_entry *slot = vfs_find_slot(req->file_id);
  if (!slot) return -1;
  uint64_t size = slot->size;
  bool is_dir = slot->is_dir;

  rep->output_buffer_length=0;
  rep->output_buffer=nullptr;
  int info_length=fill_file_info(smb2, req->info_type, req->file_info_class, size, is_dir, &rep->output_buffer);
  if (info_length==-EAGAIN) return statfs_begin(srvr,smb2,req);
  if (info_length<=0) {
    free(rep->output_buffer); rep->output_buffer=nullptr;
    return info_length<0 ? info_length : -ENOTSUP;
  }
  rep->output_buffer_length=(uint32_t)info_length;
  stats->query_reply=rep->output_buffer;
  if (req->info_type == SMB2_0_INFO_FILE && rep->output_buffer_length > 0 &&
      (req->file_info_class == SMB2_FILE_INTERNAL_INFORMATION ||
       req->file_info_class == SMB2_FILE_ALL_INFORMATION)) {
    // FAT bridge has no persistent inode API. A case-folded path fingerprint
    // is stable across opens of the same path (not across renames).
    uint64_t index = 14695981039346656037ULL;
    const char *p = slot->path, *end = p + strlen(p);
    while (p < end) {
      index ^= smb_name_fold(smb_name_char(&p, end));
      index *= 1099511628211ULL;
    }
    if (req->file_info_class == SMB2_FILE_INTERNAL_INFORMATION)
      *(uint64_t*)rep->output_buffer = index;
    else ((smb2_file_all_info*)rep->output_buffer)->index_number = index;
  }
  if (req->info_type == SMB2_0_INFO_FILE &&
      (req->file_info_class==SMB2_FILE_BASIC_INFORMATION ||
       req->file_info_class==SMB2_FILE_ALL_INFORMATION ||
       req->file_info_class==SMB2_FILE_NETWORK_OPEN_INFORMATION)) {
    uint8_t wire[259], status;
    uint16_t n=strlen(slot->path);
    wire[0]=VFS_OP_STAT; memcpy(wire+1,&n,2); memcpy(wire+3,slot->path,n);
    const uint8_t *data; uint32_t len;
    if (!vfs_command_sync(VFS_OP_STAT,wire,3+n,5000,&status,&data,&len) || status || len<41) {
      free(stats->query_reply); stats->query_reply=nullptr;
      rep->output_buffer=nullptr; rep->output_buffer_length=0;
      return -EIO;
    } else {
      auto b=fat_basic(data+9);
      if (req->file_info_class == SMB2_FILE_BASIC_INFORMATION)
        *(smb2_file_basic_info*)rep->output_buffer=b;
      else if (req->file_info_class == SMB2_FILE_ALL_INFORMATION)
        ((smb2_file_all_info*)rep->output_buffer)->basic=b;
      else if (req->file_info_class == SMB2_FILE_NETWORK_OPEN_INFORMATION) {
        auto *f=(smb2_file_network_open_info*)rep->output_buffer;
        f->creation_time=b.creation_time; f->last_access_time=b.last_access_time;
        f->last_write_time=b.last_write_time; f->change_time=b.change_time;
        f->file_attributes=b.file_attributes;
      }
    }
  }
  return rep->output_buffer_length > 0 ? 0 : -1;
}

// Real Windows clients delete a file via SET_INFO(FileDispositionInformation,
// delete_pending=1) followed by an ordinary CLOSE - not a dedicated SMB2
// command. Just latches the flag on the open handle's slot here; the actual
// VFS_OP_DELETE happens in close_handler() below, once the Z80 side has
// already closed its own file stream (deleting an open file is asking for
// trouble on a FAT engine with no concept of "unlink while open").
// Everything else (rename, real MKDIR/RMDIR via SET_INFO, etc.) is still
// Phase 4/not-yet-implemented and correctly falls through to -1.
static int set_info_handler(struct smb2_server *srvr, struct smb2_context *smb2,
                             struct smb2_set_info_request *req)
{
  read_window.clear();
  vfs_open_entry *slot = vfs_find_slot(req->file_id);
  if (resize_job.owner) return -EBUSY;
  if (!slot || req->info_type != SMB2_0_INFO_FILE) return -1;
  if (req->file_info_class == SMB2_FILE_BASIC_INFORMATION) {
    if (!req->input_data || req->buffer_length<40) return -1;
    auto *raw=(const uint8_t*)req->input_data;
    uint8_t wire[3+255+16] = {}, status;
    uint16_t n=strlen(slot->path);
    wire[0]=VFS_OP_SETMETA; memcpy(wire+1,&n,2); memcpy(wire+3,slot->path,n);
    uint8_t *meta=wire+3+n; meta[0]=16;
    uint32_t attrs; memcpy(&attrs,raw+32,4);
    if(attrs) { meta[1]=0x27; meta[2]=attrs&0x27; }
    for(int i=0;i<3;i++) {
      uint64_t ticks; memcpy(&ticks,raw+8*i,8);
      if(!ticks || ticks==UINT64_MAX) continue;
      meta[3]|=1<<i;
      uint8_t ignored_time[2];
      win_to_fat(ticks,meta+(i==0?7:i==1?9:13),i==1?ignored_time:meta+(i==0?5:11));
    }
    const uint8_t *data; uint32_t len;
    if (!vfs_command_sync(VFS_OP_SETMETA,wire,3+n+16,5000,&status,&data,&len) || status) return -1;
    if (attrs) for (auto &entry : open_table)
      if (entry.in_use && same_path(entry.path,slot->path))
        entry.read_only=(attrs&SMB2_FILE_ATTRIBUTE_READONLY)!=0;
    uint32_t filter=(meta[1]?4:0)|((meta[3]&1)?64:0)|((meta[3]&2)?32:0)|((meta[3]&4)?16:0);
    if (filter) filesystem_changed(slot->path,slot->is_dir,3,filter);
    return 0;
  }
  if (req->file_info_class == SMB2_FILE_END_OF_FILE_INFORMATION ||
      req->file_info_class == SMB2_FILE_ALLOCATION_INFORMATION ||
      req->file_info_class == SMB2_FILE_RENAME_INFORMATION) {
    // Metadata carries at most two 255-byte paths, not a bulk write.
    uint8_t wire[1024], status;
    const uint8_t *data;
    uint32_t len;
    uint16_t n = strlen(slot->path);
    memcpy(wire+1, &n, 2); memcpy(wire+3, slot->path, n);
    uint32_t bytes = 3+n;
    uint64_t eof = 0;
    const char *dest = NULL;
    if (req->file_info_class == SMB2_FILE_END_OF_FILE_INFORMATION ||
        req->file_info_class == SMB2_FILE_ALLOCATION_INFORMATION) {
      if (slot->is_dir || !req->input_data || req->buffer_length < 8) return -1;
      if (slot->read_only) return -EACCES;
      memcpy(&eof, req->input_data, 8);
      if (eof > UINT32_MAX) return -1;
      if (!negotiated_write_limit()) return -EIO;
      if (auto *reserved=reservation_for(slot->path)) {
        if (req->file_info_class == SMB2_FILE_END_OF_FILE_INFORMATION && eof==reserved->size) return 0;
        if (req->file_info_class == SMB2_FILE_ALLOCATION_INFORMATION &&
            eof>=reserved->size && eof<=reserved->reserved_capacity) return 0;
        if (!cleanup_reservation(reserved)) return -EIO;
      }
      // Refresh real size rather than relying on another handle's cached EOF.
      wire[0] = VFS_OP_STAT;
      if (!vfs_command_sync(wire[0],wire,bytes,10000,&status,&data,&len) || status || len < 9 || data[0]) return -1;
      uint64_t current;
      memcpy(&current,data+1,8);
      if (current > UINT32_MAX) return -1;
      // Windows SetEndOfFile follows EOF with an allocation-size request
      // for the same length. FAT already backs every byte of the real EOF.
      // Allocation-only growth beyond EOF is not supported; do not silently
      // change logical size or claim unallocated capacity is reserved.
      bool reserve = vfs_reserved_upload && current==0 && eof>0;
      if (req->file_info_class == SMB2_FILE_ALLOCATION_INFORMATION && eof > current && !reserve) return -ENOTSUP;
      if (current == eof) { slot->size = eof; return 0; }
      if (!negotiated_write_limit()) return -EIO;
      if (!send_resize_pending(smb2)) return -1;
      // Retain a real file context across batches even for an existing file
      // whose SMB handle has not issued READ/WRITE yet. Otherwise every batch
      // redoes FENTRY and APPEND's FAT-tail walk on the Z80.
      if (!slot->z80_opened) {
        if (!release_file_context(slot)) return -EIO;
        wire[0] = VFS_OP_OPEN;
        wire[bytes] = 0; // Existing file, NEVER create/truncate here.
        if (!vfs_command_sync(wire[0],wire,bytes+1,10000,&status,&data,&len) || status || len < 4)
          return -EIO;
        memcpy(&slot->z80_handle,data,4);
        slot->z80_opened = true;
      }
      if (vfs_reserved_upload && !slot->tail_normalized) {
        if (!reservation_command(slot,0x83,0,0)) return -EIO;
        slot->tail_normalized=true;
      }
      resize_job.owner = smb2;
      resize_job.slot = slot;
      resize_job.message_id = smb2_get_last_request_message_id(smb2);
      resize_job.current = (uint32_t)current;
      resize_job.original = (uint32_t)current;
      resize_job.target = (uint32_t)eof;
      resize_job.reserve=reserve;
      resize_job.allocation_only=req->file_info_class == SMB2_FILE_ALLOCATION_INFORMATION;
      if (reserve) {
        slot->reserved_upload=true;
        slot->reserved_capacity=slot->initialized_prefix=0;
        if (!reservation_command(slot,0x84,(uint32_t)eof,0)) {
          memset(&resize_job,0,sizeof(resize_job)); return -EIO;
        }
      }
      srvr->extra_service_timeout_ms = 1;
      return 1; // deferred: dispatcher must not send a final reply yet
    } else {
      auto *raw = (const uint8_t*)req->input_data;
      if (!raw || req->buffer_length < 20) return -1;
      uint32_t name_bytes; memcpy(&name_bytes,raw+16,4);
      uint64_t root_dir; memcpy(&root_dir,raw+8,8);
      if (root_dir || (name_bytes & 1) || name_bytes > req->buffer_length-20) return -1;
      dest = smb2_utf16_to_utf8((const uint16_t*)(raw+20), name_bytes/2);
      if (!dest) return -1;
      size_t d = strlen(dest);
      if (!d || d > 255 || bytes+2+d > sizeof(wire)) { free((void*)dest); return -1; }
      if (!raw[0] && !same_path(slot->path,dest)) {
        uint8_t probe[3+255]={VFS_OP_STAT}; uint16_t dn=(uint16_t)d;
        memcpy(probe+1,&dn,2); memcpy(probe+3,dest,d);
        if (!vfs_command_sync(VFS_OP_STAT,probe,3+d,5000,&status,&data,&len)) {
          free((void*)dest); return -EIO;
        }
        if (!status) { free((void*)dest); return -EEXIST; }
        if (status!=2) { free((void*)dest); return -EIO; }
      }
      for (auto &entry : open_table) {
        if (!entry.in_use) continue;
        int suffix=path_suffix(entry.path,slot->path);
        if (suffix>=0 && d+strlen(entry.path+suffix)>255) {
          free((void*)dest); return -EINVAL;
        }
        // Replacing an open destination would leave its logical handles
        // pointing at the newly renamed file and its reservation state.
        if (suffix<0 && same_path(entry.path,dest)) {
          free((void*)dest); return -EBUSY;
        }
      }
      wire[0] = VFS_OP_RENAME;
      wire[bytes++] = raw[0];
      memcpy(wire+bytes, dest, d+1); bytes += d+1;
    }
    if (!vfs_command_sync(wire[0],wire,bytes,10000,&status,&data,&len) || status) { free((void*)dest); return -1; }
    if (dest) {
      char old_path[256]; strcpy(old_path,slot->path);
      filesystem_changed(old_path,slot->is_dir,4,slot->is_dir?2:1,dest);
      for (auto &entry : open_table) {
        if (!entry.in_use) continue;
        int suffix=path_suffix(entry.path,old_path);
        if (suffix>=0) {
          char updated[256]; strcpy(updated,dest); strcat(updated,entry.path+suffix);
          strcpy(entry.path,updated);
        }
      }
      free((void*)dest);
    }
    else publish_size(slot->path,eof);
    return 0;
  }
  if (req->info_type == SMB2_0_INFO_FILE &&
      req->file_info_class == SMB2_FILE_DISPOSITION_INFORMATION)
  {
    // Directories are allowed here too (2026-09-09) - do_delete() on the
    // Z80 side tries WC_DIR_FLAG as well as WC_FILE_FLAG. WC's own FAT
    // engine does NOT reliably refuse a non-empty directory on its own
    // (confirmed on real hardware - see do_delete()'s comment in main.c),
    // so do_delete() checks emptiness itself before ever calling DELFL on
    // one, and close_handler() below maps its "not empty" status to a real
    // SMB2_STATUS_DIRECTORY_NOT_EMPTY.
    vfs_open_entry *slot = vfs_find_slot(req->file_id);
    if (!slot) return -1;

    struct smb2_file_disposition_info *fdi =
      (struct smb2_file_disposition_info*)req->input_data;
    if (!fdi || req->buffer_length < 1) return -EINVAL;
    if (fdi->delete_pending && slot->is_dir) {
      int ret = check_delete_directory(slot->path);
      if (ret) return ret;
    }
    slot->delete_pending = fdi->delete_pending;
    return 0;
  }
  return -1;
}

static void abandon_resize()
{
  vfs_open_entry *slot = resize_job.slot;
  memset(&resize_job, 0, sizeof(resize_job));
  if (slot) cleanup_reservation(slot);
  if (slot && slot->z80_opened) {
    uint8_t wire[6] = { VFS_OP_CLOSE,0,0,0,0,1 }, status;
    const uint8_t *data; uint32_t len;
    memcpy(wire+1,&slot->z80_handle,4);
    vfs_command_sync(VFS_OP_CLOSE,wire,6,5000,&status,&data,&len);
    slot->z80_opened=false;
  }
}

static void finish_resize(uint32_t status)
{
  if (!resize_job.owner) return;
  struct smb2_context *owner = resize_job.owner;
  uint64_t mid = resize_job.message_id;
  if (!resize_job.allocation_only && resize_job.current!=resize_job.original)
    filesystem_changed(resize_job.slot->path,false,3,0x18);
  if (status) abandon_resize();
  else memset(&resize_job, 0, sizeof(resize_job));
  struct smb2_error_reply err = {};
  struct smb2_set_info_request req = {};
  struct smb2_pdu *pdu = status ?
    smb2_cmd_error_reply_async(owner, &err, SMB2_SET_INFO, status, NULL, NULL) :
    smb2_cmd_set_info_reply_async(owner, &req, NULL, NULL);
  if (!pdu) { smb2_close_context(owner); return; }
  smb2_set_pdu_message_id(owner, pdu, mid);
  smb2_queue_pdu(owner, pdu); // correlates saved MID/AsyncId, not latest request
}

static void resize_service(struct smb2_server *server, fd_set *, fd_set *)
{
  server->extra_service_timeout_ms = resize_job.owner ? 1 : 0;
  if (!resize_job.owner) return;
  if (server->stop_requested) { finish_resize(SMB2_STATUS_CANCELLED); return; }
  vfs_open_entry *slot = resize_job.slot;
  uint16_t n = strlen(slot->path);
  uint8_t wire[3+255+8], status;
  const uint8_t *data; uint32_t len;
  memcpy(wire+1, &n, 2); memcpy(wire+3, slot->path, n);
  // Other requests may have switched the one physical WC file context.
  if (!slot->z80_opened) {
    wire[0] = VFS_OP_OPEN; wire[3+n] = 0;
    if (!release_file_context(slot) ||
        !vfs_command_sync(wire[0],wire,4+n,10000,&status,&data,&len) || status || len<4) {
      finish_resize(SMB2_STATUS_IO_DEVICE_ERROR); return;
    }
    memcpy(&slot->z80_handle,data,4); slot->z80_opened=true;
  }
  uint32_t next = resize_job.target;
  // Amortize select/SPI/WC wakeups while retaining bounded service latency.
  // The Z80 still polls ESC and updates progress every 16 KiB internally.
  if (next > resize_job.current && next-resize_job.current > 262144)
    next = resize_job.current+262144;
  if (resize_job.reserve) {
    if (!reservation_command(slot,0x84,resize_job.target,0) ||
        !reservation_command(slot,0x81,next,resize_job.current)) {
      finish_resize(SMB2_STATUS_IO_DEVICE_ERROR); return;
    }
    resize_job.current=next;
    slot->reserved_capacity=next;
    if (next==resize_job.target) {
      if (!resize_job.allocation_only) publish_size(slot->path,next);
      finish_resize(0);
    }
    return;
  }
  wire[0] = vfs_resize_progress ? VFS_OP_TRUNCATE_PROGRESS : VFS_OP_TRUNCATE;
  memcpy(wire+3+n,&next,4); memcpy(wire+7+n,&resize_job.target,4);
  if (!vfs_command_sync(wire[0],wire,n+(vfs_resize_progress?11:7),120000,&status,&data,&len) || status) {
    finish_resize(SMB2_STATUS_IO_DEVICE_ERROR); return;
  }
  resize_job.current=next; publish_size(slot->path,next);
  if (next==resize_job.target) finish_resize(0);
  // Return to select/dispatch after EACH batch, including when input is queued.
}

#include "vfs_async_io.inc"

static struct smb2_server_request_handlers vfs_bridge_handlers = {
  destruction_handler,
  authorize_handler,
  session_handler,
  logoff_handler,
  tree_connect_handler,
  tree_disconnect_handler,
  create_handler,
  close_handler,
  flush_handler,
  read_handler,
  write_handler,
  NULL,                    // oplock_break_cmd
  NULL,                    // lease_break_cmd
  lock_handler,
  ioctl_handler,
  cancel_handler,
  echo_handler,
  query_directory_handler,
  change_notify_handler,
  query_info_handler,
  set_info_handler,        // FileDispositionInformation (delete) only so far - rename/mkdir still Phase 4
};

static struct smb2_server vfs_bridge_server;

static void on_smb2_error(struct smb2_context *smb2, const char *error_string)
{
  if (!error_string) return;
  // "No handling for ioctl req %x" (smb2-cmd-ioctl.c) fires for every ioctl
  // code that isn't SMB2_FSCTL_VALIDATE_NEGOTIATE_INFO during PDU parsing,
  // regardless of whether the request is actually handled afterward (DFS
  // referrals ARE handled, just later, in libsmb2.c's dispatch) - it's
  // harmless noise, not a real error. Count it instead of printing it.
  if (!strncmp(error_string, "No handling for ioctl req", 25))
  {
    conn_stats *stats = (conn_stats*)smb2_get_opaque(smb2);
    if (stats) stats->harmless_ioctl_warnings++;
    return;
  }
  ESP_LOGW(TAG, "%p: %s", (void*)smb2, error_string);
#ifdef SMB_PROFILE_VFS
  // ELF builds suppress ESP_LOG*. Preserve actual transport/parser failures
  // in diagnostic builds without enabling per-request UART traffic.
  printf("SMBPERF ERROR %s\n", error_string);
#endif
}

static void on_new_client(struct smb2_context *smb2, void *cb_data)
{
  // Was capped at 3.0.2 ("revisit once the simpler dialect path works end
  // to end") - that's now true (confirmed this session: real directory
  // data delivered byte-perfect, multiple times, via packet capture) and a
  // real Samba server on the same network negotiates 3.1.1 with the exact
  // same Windows client - so trying it here too. libsmb2's negotiate
  // handler already builds/parses the SMB2_PREAUTH_INTEGRITY_CAP context
  // (smb2-cmd-negotiate.c) needed for 3.1.1, untested against a real
  // client until now. SMB2_VERSION_ANY3 lets the client pick its own
  // preferred dialect among 3.0/3.0.2/3.1.1 rather than forcing 3.1.1
  // outright.
  // TEMP DIAGNOSTIC (2026-09-03): forcing 0302 again to isolate whether the
  // new "stuck retrying wkssvc/srvsvc/DFS preflight forever" regression -
  // first seen right after the guest-session fix made signing actually
  // turn on for the first time all session - is specific to SMB 3.1.1's
  // signing-key KDF (which uses the preauth integrity hash as context,
  // untested territory) vs. signing in general. Revert to
  // SMB2_VERSION_ANY3 once this is resolved either way.
  // DIAGNOSTIC (2026-09-04): log every accepted TCP client's IP, before any
  // SMB parsing happens - needed to tell apart "client never reached us at
  // all" from "client reached us but negotiate/session-setup failed", since
  // a second test machine is showing a different, earlier-stage Windows
  // error (0x80004005 "check the spelling of the name") than the first.
  {
    struct sockaddr_in peer;
    socklen_t peer_len = sizeof(peer);
    if (getpeername(smb2_get_fd(smb2), (struct sockaddr*)&peer, &peer_len) == 0) {
      ESP_LOGI("vfs_bridge", "on_new_client: peer=%s:%d", inet_ntoa(peer.sin_addr), ntohs(peer.sin_port));
    } else {
      ESP_LOGI("vfs_bridge", "on_new_client: getpeername failed errno=%d", errno);
    }
  }

  // CORRECTION (2026-09-04): the "Count: 0 against Samba-on-0302 proves a
  // client-side 0302 bug" finding above was a false alarm - that test's
  // Samba share (`/home/alex/share`) had just been freshly created and
  // was genuinely empty at the time (the many-entries share seen earlier
  // was the old, since-removed `[sync]` share). Re-tested with real files
  // actually present: `Get-ChildItem` against the same mandatory-signing,
  // non-guest, 0302-forced Samba share returned all 48 real entries
  // correctly. So dialect 0302 is NOT broken client-side after all - back
  // to forcing it here, since it's the one path independently confirmed
  // (now genuinely, with real data) to work end-to-end against a real
  // server. The bug is back in this server's own court - next step is a
  // byte-for-byte comparison of this server's QUERY_DIRECTORY reply
  // against the now-available known-good Samba capture on the identical
  // dialect/session-type, rather than chasing 3.1.1.
  smb2_set_version(smb2, SMB2_VERSION_0302);
  smb2_register_error_callback(smb2, on_smb2_error);

  conn_stats *stats = (conn_stats*)calloc(1, sizeof(conn_stats));
  if (stats)
  {
    stats->connect_us = esp_timer_get_time();
    smb2_set_opaque(smb2, stats);
  }
}

#ifndef SMB_ELF_MODULE
// ---- Phase 2 diagnostic: exercise the SPI VFS bridge from the console ---
//
// Deliberately NOT wired into the SMB2 handlers above yet - those already
// work end to end against a real Windows client (Phase 1, hard-won) and
// touching them risks that. This command lets the poll/fetch/submit round
// trip over ESP_CMD_VFS_POLL/GET_REQUEST_DATA/SUBMIT_RESULT be validated
// independently, from a Z80 test client (test_spi_esp32) answering a
// VFS_OP_STAT request, before Phase 3 wires the real thing in.

// Prints "[<ms since boot>] " before each vfstest line, so timing between
// steps (e.g. how long OPEN/each READ chunk actually takes) is visible
// without having to cross-reference separate ESP_LOG timestamps.
static void vt_printf(const char *fmt, ...)
{
  printf("[%lld] ", (long long)(esp_timer_get_time() / 1000));

  va_list args;
  va_start(args, fmt);
  vprintf(fmt, args);
  va_end(args);
}

struct
{
  struct arg_lit *readdir;
  struct arg_lit *readfile;
  struct arg_str *path;
  struct arg_end *end;
} vfstest_args;

// OPEN the file, READ it in chunks (advancing offset by exactly what each
// READ actually returned, matching the Z80 side's own sequential-only
// tracking), CLOSE it. Prints the first 32 bytes as hex+ASCII (an XM file
// should visibly start with "Extended Module: ") and the total size read,
// which should match a prior `vfstest <path>` STAT result if the whole
// pipe is working.
static int vfstest_readfile(const char *path)
{
  uint16_t path_len = (uint16_t)strlen(path);
  uint8_t req[4 + 256];
  if (path_len > 256) path_len = 256;
  req[0] = VFS_OP_OPEN;
  memcpy(req + 1, &path_len, 2);
  memcpy(req + 3, path, path_len);
  req[3 + path_len] = 0;

  vt_printf("vfstest: OPEN '%s'...\r\n", path);

  uint8_t status;
  const uint8_t *data;
  uint32_t len;
  if (!vfs_command_sync(VFS_OP_OPEN, req, 4 + path_len, 10000, &status, &data, &len))
  {
    vt_printf("vfstest: TIMED OUT on OPEN\r\n");
    return 1;
  }
  if (status != 0 || len < 4)
  {
    vt_printf("vfstest: OPEN failed, status=%u len=%u\r\n", status, (unsigned)len);
    return 1;
  }

  uint32_t handle;
  memcpy(&handle, data, 4);
  vt_printf("vfstest: OPEN ok, handle=%u\r\n", (unsigned)handle);

  uint32_t offset = 0;
  uint8_t first_chunk[32];
  uint32_t first_chunk_len = 0;
  const uint32_t chunk_size = 4096;
  const uint32_t cap = 65536;   // don't flood the console downloading a whole multi-MB file

  while (offset < cap)
  {
    // Wire format: u8 op, u32 handle, u32 offset_lo, u32 offset_hi, u32 size
    uint8_t rreq[17];
    uint32_t offset_hi = 0;
    rreq[0] = VFS_OP_READ;
    memcpy(rreq + 1, &handle, 4);
    memcpy(rreq + 5, &offset, 4);
    memcpy(rreq + 9, &offset_hi, 4);
    memcpy(rreq + 13, &chunk_size, 4);

    if (!vfs_command_sync(VFS_OP_READ, rreq, 17, 10000, &status, &data, &len))
    {
      vt_printf("vfstest: TIMED OUT on READ at offset %u\r\n", (unsigned)offset);
      break;
    }
    if (status != 0)
    {
      vt_printf("vfstest: READ failed at offset %u, status=%u\r\n", (unsigned)offset, status);
      break;
    }
    if (len == 0)
    {
      vt_printf("vfstest: READ returned 0 bytes at offset %u (EOF)\r\n", (unsigned)offset);
      break;
    }

    if (offset == 0)
    {
      first_chunk_len = len < sizeof(first_chunk) ? len : sizeof(first_chunk);
      memcpy(first_chunk, data, first_chunk_len);
    }

    offset += len;
  }

  vt_printf("vfstest: total read = %u bytes\r\n", (unsigned)offset);
  if (first_chunk_len)
  {
    printf("vfstest: first %u bytes: ", (unsigned)first_chunk_len);
    for (uint32_t i = 0; i < first_chunk_len; i++)
      printf("%02x ", first_chunk[i]);
    printf("\r\n  ascii: ");
    for (uint32_t i = 0; i < first_chunk_len; i++)
      putchar((first_chunk[i] >= 32 && first_chunk[i] < 127) ? first_chunk[i] : '.');
    printf("\r\n");
  }

  uint8_t creq[5];
  creq[0] = VFS_OP_CLOSE;
  memcpy(creq + 1, &handle, 4);
  if (!vfs_command_sync(VFS_OP_CLOSE, creq, 5, 10000, &status, &data, &len))
    vt_printf("vfstest: TIMED OUT on CLOSE\r\n");
  else
    vt_printf("vfstest: CLOSE status=%u\r\n", status);

  return 0;
}

static int vfstest_cmd(int argc, char **argv)
{
  int nerrors = arg_parse(argc, argv, (void**)&vfstest_args);
  if (nerrors != 0)
  {
    arg_print_errors(stderr, vfstest_args.end, argv[0]);
    return 1;
  }

  if (vfstest_args.readfile->count > 0)
    return vfstest_readfile(vfstest_args.path->sval[0]);

  bool readdir = vfstest_args.readdir->count > 0;
  uint8_t op = readdir ? VFS_OP_READDIR : VFS_OP_STAT;
  const char *path = vfstest_args.path->sval[0];
  uint16_t path_len = (uint16_t)strlen(path);

  uint8_t req[3 + 256];
  if (path_len > 256) path_len = 256;
  req[0] = op;
  memcpy(req + 1, &path_len, 2);
  memcpy(req + 3, path, path_len);

  vt_printf("vfstest: sending %s for '%s', waiting up to 10s for the Z80 side to answer...\r\n",
    readdir ? "VFS_OP_READDIR" : "VFS_OP_STAT", path);

  uint8_t status;
  const uint8_t *data;
  uint32_t len;
  if (!vfs_command_sync(op, req, 3 + path_len, 10000, &status, &data, &len))
  {
    vt_printf("vfstest: TIMED OUT - nothing polled/answered this request\r\n");
    return 1;
  }

  vt_printf("vfstest: status=%u result_len=%u\r\n", status, (unsigned)len);

  if (readdir && status == 0 && len >= 2)
  {
    uint16_t count;
    memcpy(&count, data, 2);
    uint32_t pos = 2;
    printf("vfstest: %u entries\r\n", count);
    for (uint16_t i = 0; i < count && pos < len; i++)
    {
      uint8_t name_len = data[pos++];
      if (pos + name_len + 9 > len) { printf("vfstest: truncated entry, stopping\r\n"); break; }
      char name[256];
      memcpy(name, data + pos, name_len);
      name[name_len] = 0;
      pos += name_len;
      uint8_t is_dir = data[pos++];
      uint32_t size_lo, size_hi;
      memcpy(&size_lo, data + pos, 4); pos += 4;
      memcpy(&size_hi, data + pos, 4); pos += 4;
      printf("  %s %10u  %s\r\n", is_dir ? "DIR " : "FILE", (unsigned)size_lo, name);
      (void)size_hi;
    }
  }
  else
  {
    for (uint32_t i = 0; i < len; i++)
      printf("%02x ", data[i]);
    printf("\r\n");
  }
  return 0;
}

static void vfs_bridge_register_console_commands()
{
  vfstest_args.readdir = arg_lit0("d", "readdir", "list a directory (VFS_OP_READDIR) instead of STAT");
  vfstest_args.readfile = arg_lit0("r", "read", "OPEN+READ (in 4K chunks, capped at 64K)+CLOSE the file, print first bytes and total size");
  vfstest_args.path = arg_str1(NULL, NULL, "<path>", "path to STAT/list/read");
  vfstest_args.end = arg_end(2);

  const esp_console_cmd_t vfstest_cmd_desc =
  {
    .command  = "vfstest",
    .help     = "Send a VFS_OP_STAT (-d for READDIR, -r for OPEN+READ+CLOSE) request over the SPI VFS bridge and wait for the Z80 side to answer",
    .hint     = NULL,
    .func     = &vfstest_cmd,
    .argtable = &vfstest_args
  };
  ESP_ERROR_CHECK(esp_console_cmd_register(&vfstest_cmd_desc));
}

#endif

void vfs_bridge_init()
{
  vfs_write_limit = 0;
  vfs_banked_write = false;
  memset(&vfs_bridge_server, 0, sizeof(vfs_bridge_server));
  vfs_bridge_server.handlers = &vfs_bridge_handlers;
#ifdef SMB_ELF_MODULE
  vfs_bridge_server.extra_service = filesystem_service;
  vfs_bridge_server.extra_fdset = filesystem_fdset;
  vfs_bridge_server.defer_request = defer_filesystem_request;
#else
  vfs_bridge_server.extra_service = synchronous_filesystem_service;
#endif
  // Real Samba (confirmed via packet capture against this exact client)
  // advertises SIGNING_ENABLED (though not REQUIRED) and Windows' redirector
  // never even probes wkssvc/srvsvc/DFS against it - unlike this server,
  // which previously declared no signing support at all and gets stuck in
  // an escalating preflight-retry loop despite otherwise-correct responses.
  // Testing whether declaring signing support changes that trust behavior;
  // libsmb2's actual signing/verification (smb2_pdu_add_signature() in
  // pdu.c, gated on smb2->sign) is already generic across the client/server
  // roles, so this shouldn't need any other code changes to "just work".
  vfs_bridge_server.signing_enabled = 1;
  vfs_bridge_server.allow_anonymous = 1;
  vfs_bridge_server.port = 445;
  // Bound each network transaction on the embedded bridge. The library's
  // 1 MiB default encourages Windows to submit long, memory-heavy requests;
  // file length is not limited by this negotiated per-request chunk size.
  vfs_bridge_server.max_transact_size = 65536;
  vfs_bridge_server.max_read_size = 65536;
  vfs_bridge_server.max_write_size = 65536;

#ifndef SMB_ELF_MODULE
  vfs_bridge_register_console_commands();
#endif
}

char vfs_share_name[VFS_SHARE_NAME_MAX + 1] = "share";

#ifdef SMB_ELF_MODULE
static void module_prepare(const char *share)
{
  vfs_bridge_init();
  strncpy(vfs_share_name, share, VFS_SHARE_NAME_MAX);
  vfs_share_name[VFS_SHARE_NAME_MAX] = 0;
}
static int module_run()
{
  stat_cache.clear(); // a new plugin invocation can expose another volume
#ifdef SMB_TIMEOUT_RECOVERY_TEST
  // Harmless bench fault injection: expire a metadata-only request while
  // WC is still answering it, then prove a subsequent request can complete.
  // Never compiled into the deployment module, never writes the SD.
  unsigned expired=0;
  int wait_socket=socket(AF_INET,SOCK_DGRAM,0);
  if (wait_socket<0) return -EIO;
  struct pollfd wait_fd={wait_socket,POLLIN,0};
  for (unsigned cycle=0; cycle<6; ++cycle) {
    const uint8_t op=VFS_OP_CAPACITY;
    uint8_t status=255;
    const uint8_t *data=nullptr;
    uint32_t len=0;
    bool answered=vfs_command_sync(op,&op,1,0,&status,&data,&len);
    if (!answered) ++expired;
    bool recovered=false;
    // The first request precedes WC's polling loop (startup still draws UI).
    // Allow that startup independently of the deliberately zero deadline.
    for (unsigned attempt=0; attempt<500; ++attempt) {
      // ESP's VFS poll wrapper requires an actual descriptor; a null poll
      // is not a portable sleep and returns immediately with ENOENT here.
      if (poll(&wait_fd,1,20)<0) { close(wait_socket); return -EIO; }
      if (vfs_command_sync(op,&op,1,100,&status,&data,&len) && !status && len==4) {
        recovered=true; break;
      }
    }
    printf("SMBRECOVER cycle=%u expired=%u recovered=%u\n",cycle,!answered,recovered);
    if (!recovered) { close(wait_socket); return -EIO; }
  }
  close(wait_socket);
  if (!expired) return -EIO;
  printf("SMBRECOVER PASS expired=%u; no ESP reset\n",expired);
#endif
#ifdef SMB_MEMORY_SELF_TEST
  // Explicit diagnostic builds only: startup should not allocate/test 1 MiB
  // on every reconnect. Normal file transfers still verify all I/O results.
  volatile uint32_t *probe=(volatile uint32_t*)malloc(1024*1024);
  if (!probe) return -ENOMEM;
  unsigned errors=0;
  for (unsigned pass=0; pass<4; ++pass) {
    for (unsigned i=0; i<262144; ++i) probe[i]=(i*2654435761u) ^ (pass*0x55555555u);
    for (unsigned i=0; i<262144; ++i) {
      uint32_t expected=(i*2654435761u) ^ (pass*0x55555555u);
      uint32_t actual=probe[i];
      if (actual != expected) {
        if (errors<8) printf("SMBMEM mismatch %u actual=%08x expected=%08x\n",i,(unsigned)actual,(unsigned)expected);
        ++errors;
      }
    }
  }
  free((void*)probe);
  printf("SMBMEM errors=%u\n",errors);
  if (errors) return -EIO;
#endif
  filesystem_wakeup.init(esp_random());
  int result = smb2_serve_port(&vfs_bridge_server, 4, on_new_client, NULL);
  finish_filesystem_worker();
  filesystem_wakeup.finish(); // callback has returned; safe to close its writer
  directory_reset();
  printf("SMBSERVER stopped result=%d errno=%d\n", result, errno);
  return result;
}
static void module_stop() {
  io_cancelled.store(true, std::memory_order_relaxed);
  vfs_bridge_server.stop_requested = 1;
}
extern "C" const SmbModule *smb_module_entry()
{
  static const SmbModule module = {SMB_MODULE_MAGIC, sizeof(SmbModule), module_prepare, module_run, module_stop};
  return &module;
}
#else
static SemaphoreHandle_t s_vfs_server_start_sem = NULL;
static volatile bool elf_vfs_busy = false;
bool vfs_bridge_is_busy() { return elf_vfs_busy; }
unsigned vfs_bridge_state() { return elf_vfs_busy ? 2 : 0; }

void smb_server_task(void *arg)
{
  s_vfs_server_start_sem = xSemaphoreCreateBinary();

  for (;;)
  {
    // Sit here doing nothing until ESP_CMD_VFS_SERVER_START (see
    // vfs_bridge_start_server()) - the server used to start itself the
    // moment WiFi came up, but the Z80 side is single-tasking (it can only
    // ever be running one plugin at a time), so there's no benefit to the
    // SMB server (or the other services it pauses for the duration, see
    // vfs_bridge_start_server()) sitting there ready before the smbvfs.wmf
    // plugin actually wants it.
    xSemaphoreTake(s_vfs_server_start_sem, portMAX_DELAY);

    // Wait for a real WiFi connection before touching the network stack at
    // all - smb2_serve_port()'s socket bind crashes (NULL mailbox deref
    // inside lwIP) if tcpip_task/netif aren't ready yet.
    while (!wifi_is_connected() && !vfs_bridge_server.stop_requested)
      vTaskDelay(pdMS_TO_TICKS(500));
    if (vfs_bridge_server.stop_requested) {
      elf_vfs_busy = false;
      continue;
    }

    ESP_LOGI(TAG, "Starting SMB2/3 server on port %u, share=\"%s\" (real filesystem via smbvfs.wmf, read-only)",
             vfs_bridge_server.port, vfs_share_name);

    stat_cache.clear();
    int err = smb2_serve_port(&vfs_bridge_server, 4, on_new_client, NULL);
    if (err)
      ESP_LOGE(TAG, "smb2_serve_port failed: %d", err);
    else
      ESP_LOGI(TAG, "SMB2/3 server stopped");
    elf_vfs_busy = false;
  }
}

void vfs_bridge_start_server()
{
  elf_vfs_busy = true;
  vfs_bridge_server.stop_requested = 0;
  // Nothing the Z80 could legitimately be doing at the same time as running
  // smbvfs.wmf (it's single-tasking) - pause the AT-command modem interface
  // and XM/SFX/OPL audio rendering for the duration, freeing their CPU time
  // and RAM for the SMB server instead of leaving them idling.
  at_uart_suspend();
  tracker_suspend();

  if (s_vfs_server_start_sem)
    xSemaphoreGive(s_vfs_server_start_sem);
}

void vfs_bridge_stop_server()
{
  vfs_bridge_server.stop_requested = 1;

  at_uart_resume();
  tracker_resume();
}
#endif
