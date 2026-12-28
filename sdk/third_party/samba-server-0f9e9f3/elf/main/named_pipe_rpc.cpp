// See named_pipe_rpc.h. Minimal MS-RPCE (bind/bind_ack/request/response/
// fault) plus just enough MS-WKST NetrWkstaGetInfo and MS-SRVS
// NetrShareGetInfo/NetrServerGetInfo to answer what Windows Explorer asks
// before it will browse a share. Field layouts follow the standard NDR
// wire rules (conformant/varying strings, deferred pointer data,
// embedded-union encoding). A packet capture confirmed Explorer really
// does require a working reply here (clean STATUS_NOT_IMPLEMENTED
// rejections just get retried forever) and confirmed which two pipes/
// opnums are being probed - but this specific bind/response encoding is
// new and not yet verified against a real exchange; the opnum logging
// below is there to check that on the next capture.

#include <string.h>
#include <stdlib.h>

#include "esp_log.h"

#include "named_pipe_rpc.h"

static const char *TAG = "rpc_pipe";

// ---- DCE/RPC wire constants -----------------------------------------

#define RPC_PTYPE_REQUEST   0
#define RPC_PTYPE_RESPONSE  2
#define RPC_PTYPE_FAULT     3
#define RPC_PTYPE_BIND      11
#define RPC_PTYPE_BIND_ACK  12
#define RPC_PTYPE_BIND_NAK  13

#define PFC_FIRST_FRAG 0x01
#define PFC_LAST_FRAG  0x02

// UUID 8a885d04-1ceb-11c9-9fe8-08002b104860 v2.0 - the classic NDR transfer
// syntax essentially every DCE/RPC client/server supports.
static const uint8_t NDR_TRANSFER_SYNTAX_UUID[16] = {
  0x04, 0x5d, 0x88, 0x8a, 0xeb, 0x1c, 0xc9, 0x11,
  0x9f, 0xe8, 0x08, 0x00, 0x2b, 0x10, 0x48, 0x60
};
#define NDR_TRANSFER_SYNTAX_VERSION 2

// ---- tiny append-only byte buffer for building replies ---------------

#define RPC_BUF_MAX 512

struct rpc_buf
{
  uint8_t data[RPC_BUF_MAX];
  uint32_t len;
};

static void buf_reset(rpc_buf *b) { b->len = 0; }

static void buf_put(rpc_buf *b, const void *src, uint32_t n)
{
  if (b->len + n > RPC_BUF_MAX) n = RPC_BUF_MAX - b->len;
  memcpy(b->data + b->len, src, n);
  b->len += n;
}

static void buf_u8(rpc_buf *b, uint8_t v)  { buf_put(b, &v, 1); }
static void buf_u16(rpc_buf *b, uint16_t v) { buf_put(b, &v, 2); }
static void buf_u32(rpc_buf *b, uint32_t v) { buf_put(b, &v, 4); }

static void buf_align4(rpc_buf *b)
{
  while (b->len % 4) buf_u8(b, 0);
}

// NDR conformant+varying WCHAR string: max_count, offset(=0), actual_count
// (all in WCHARs, including the NUL terminator), then the UTF-16LE bytes,
// padded to a 4-byte boundary.
static void buf_ndr_string(rpc_buf *b, const char *s)
{
  uint32_t n = (uint32_t)strlen(s) + 1; // include NUL
  buf_u32(b, n); // max_count
  buf_u32(b, 0); // offset
  buf_u32(b, n); // actual_count
  for (uint32_t i = 0; i < n; i++)
  {
    buf_u16(b, (uint8_t)s[i]); // ASCII-safe names only, widened to UTF-16LE
  }
  buf_align4(b);
}

// ---- per-handle pipe state --------------------------------------------

#define MAX_RPC_PIPES 4

struct rpc_pipe_state
{
  bool in_use;
  smb2_file_id file_id;
  rpc_pipe_type type;
  uint32_t call_id;
  rpc_buf reply;
  bool reply_pending;
  struct smb2_context *owner;
};

static rpc_pipe_state s_pipes[MAX_RPC_PIPES];

static rpc_pipe_state *find_pipe(const smb2_file_id file_id)
{
  for (int i = 0; i < MAX_RPC_PIPES; i++)
    if (s_pipes[i].in_use && !memcmp(s_pipes[i].file_id, file_id, sizeof(smb2_file_id)))
      return &s_pipes[i];
  return NULL;
}

rpc_pipe_type rpc_pipe_type_for_name(const char *name)
{
  if (!name) return RPC_PIPE_NONE;
  if (!strcmp(name, "wkssvc")) return RPC_PIPE_WKSSVC;
  if (!strcmp(name, "srvsvc")) return RPC_PIPE_SRVSVC;
  return RPC_PIPE_NONE;
}

void rpc_pipe_open(const smb2_file_id file_id, rpc_pipe_type type, struct smb2_context *owner)
{
  rpc_pipe_state *slot = find_pipe(file_id);
  if (!slot)
  {
    for (int i = 0; i < MAX_RPC_PIPES; i++)
      if (!s_pipes[i].in_use) { slot = &s_pipes[i]; break; }
  }
  if (!slot)
  {
    ESP_LOGW(TAG, "rpc_pipe_open: no free slot");
    return;
  }
  memset(slot, 0, sizeof(*slot));
  slot->in_use = true;
  memcpy(slot->file_id, file_id, sizeof(smb2_file_id));
  slot->type = type;
  slot->owner = owner;
}

void rpc_pipe_close(const smb2_file_id file_id)
{
  rpc_pipe_state *slot = find_pipe(file_id);
  if (slot) slot->in_use = false;
}

bool rpc_pipe_is_open(const smb2_file_id file_id)
{
  return find_pipe(file_id) != NULL;
}

void rpc_pipe_reset_for_owner(struct smb2_context *owner)
{
  for (int i = 0; i < MAX_RPC_PIPES; i++)
    if (s_pipes[i].in_use && s_pipes[i].owner == owner)
      s_pipes[i].in_use = false;
}

// ---- DCE/RPC common header helpers ------------------------------------

static void put_rpc_header(rpc_buf *b, uint8_t ptype, uint32_t call_id)
{
  buf_u8(b, 5);           // rpc_vers
  buf_u8(b, 0);           // rpc_vers_minor
  buf_u8(b, ptype);
  buf_u8(b, PFC_FIRST_FRAG | PFC_LAST_FRAG);
  buf_u8(b, 0x10); buf_u8(b, 0x00); buf_u8(b, 0x00); buf_u8(b, 0x00); // drep: little-endian/ASCII/IEEE
  buf_u16(b, 0);          // frag_length - patched in fixup_frag_length()
  buf_u16(b, 0);          // auth_length
  buf_u32(b, call_id);
}

static void fixup_frag_length(rpc_buf *b)
{
  uint16_t len = (uint16_t)b->len;
  memcpy(b->data + 8, &len, 2); // frag_length is at header offset 8
}

// ---- BIND handling ------------------------------------------------------

// Parses one client bind PDU (after the 16-byte common header) and builds
// a bind_ack accepting the first context whose offered transfer syntax
// matches classic NDR, rejecting (per-context) any others - modern Windows
// clients routinely offer NDR64 and a "bind time feature negotiation"
// pseudo-context alongside classic NDR in the same bind.
static void handle_bind(rpc_pipe_state *pipe, const uint8_t *body, uint32_t body_len)
{
  rpc_buf *out = &pipe->reply;
  buf_reset(out);
  put_rpc_header(out, RPC_PTYPE_BIND_ACK, pipe->call_id);

  if (body_len < 12) { fixup_frag_length(out); pipe->reply_pending = true; return; }

  uint16_t max_xmit; memcpy(&max_xmit, body + 0, 2);
  uint16_t max_recv; memcpy(&max_recv, body + 2, 2);
  uint8_t n_context = body[8];

  buf_u16(out, max_xmit);
  buf_u16(out, max_recv);
  buf_u32(out, 0x12345678); // assoc_group_id - arbitrary nonzero

  // Secondary address string: a real Windows server sends "\PIPE\<name>\0"
  // here (confirmed via packet capture); we sent an empty string before.
  const char *sec_addr = (pipe->type == RPC_PIPE_SRVSVC) ? "\\PIPE\\srvsvc" : "\\PIPE\\wkssvc";
  uint16_t sec_addr_len = (uint16_t)strlen(sec_addr) + 1; // include NUL
  buf_u16(out, sec_addr_len);
  buf_put(out, sec_addr, sec_addr_len);
  buf_align4(out);          // realign before results array
  if (n_context > 32) n_context = 0; // sanity guard
  buf_u8(out, n_context);
  buf_u8(out, 0); buf_u8(out, 0); buf_u8(out, 0); // pad

  uint32_t off = 12;
  for (uint8_t c = 0; c < n_context; c++)
  {
    if (off + 4 > body_len) break;
    uint8_t n_transfer = body[off + 2];
    // p_cont_id(2) + n_transfer_syn(1) + reserved(1) + abstract uuid(16) + abstract version(4)
    uint32_t ts_base = off + 4 + 16 + 4;

    bool accepted = false;
    for (uint8_t t = 0; t < n_transfer; t++)
    {
      uint32_t ts_off = ts_base + (uint32_t)t * 20;
      if (ts_off + 16 > body_len) break;
      if (!memcmp(body + ts_off, NDR_TRANSFER_SYNTAX_UUID, 16))
      {
        accepted = true;
        break;
      }
    }

    if (accepted)
    {
      buf_u16(out, 0); // ack_result: acceptance
      buf_u16(out, 0); // ack_reason
      buf_put(out, NDR_TRANSFER_SYNTAX_UUID, 16);
      buf_u32(out, NDR_TRANSFER_SYNTAX_VERSION);
    }
    else
    {
      buf_u16(out, 2); // ack_result: provider_rejection
      buf_u16(out, 2); // ack_reason: transfer syntaxes not supported
      uint8_t zero_uuid[16] = {0};
      buf_put(out, zero_uuid, 16);
      buf_u32(out, 0);
    }

    // Advance past every transfer syntax offered for this context (not
    // just however many we scanned before matching/giving up), so the
    // next context element is found at the right offset.
    off = ts_base + (uint32_t)n_transfer * 20;
  }

  fixup_frag_length(out);
  pipe->reply_pending = true;
}

// ---- WKSSVC: NetrWkstaGetInfo (opnum 0) --------------------------------

static void wkssvc_dispatch(rpc_pipe_state *pipe, uint16_t opnum, uint16_t context_id,
                             const uint8_t *stub, uint32_t stub_len)
{
  rpc_buf *out = &pipe->reply;
  buf_reset(out);

  if (opnum != 0)
  {
    put_rpc_header(out, RPC_PTYPE_FAULT, pipe->call_id);
    buf_u32(out, 0); buf_u16(out, context_id); buf_u8(out, 0); buf_u8(out, 0);
    buf_u32(out, 0x1c010002); // nca_s_op_rng_error
    fixup_frag_length(out);
    pipe->reply_pending = true;
    return;
  }

  put_rpc_header(out, RPC_PTYPE_RESPONSE, pipe->call_id);
  buf_u32(out, 0); // alloc_hint - patched below
  buf_u16(out, context_id);
  buf_u8(out, 0); buf_u8(out, 0); // cancel_count, reserved

  uint32_t stub_start = out->len;

  // WkstaInfo is a top-level [out, switch_is(Level)] pointer parameter - a
  // ref pointer by default, which NDR does NOT prefix with a referent ID
  // (only unique/embedded pointers get one). A stray extra referent here
  // shifted every field after it by 4 bytes for any strict NDR client -
  // confirmed via Wireshark's own MS-SRVS/MS-WKST dissector misreading our
  // "referent" value as the Level field ("Level: 262144" = 0x00040000, our
  // old srvsvc referent) and flagging the rest of the packet malformed.
  // Real Windows Explorer's RPC runtime is equally strict; only Samba's
  // permissive smbclient tolerated this, which is why Day-1 testing looked
  // fine. The union's own switch value is the first real stub byte.
  buf_u32(out, 100);        // encapsulated union switch: level 100
  buf_u32(out, 500);        // wki100_platform_id = PLATFORM_ID_NT
  buf_u32(out, 0x00020004); // referent: computer_name
  buf_u32(out, 0x00020008); // referent: langroup
  buf_u32(out, 10);         // wki100_ver_major
  buf_u32(out, 0);          // wki100_ver_minor
  buf_ndr_string(out, "ZXEVO");      // deferred: computer_name
  buf_ndr_string(out, "WORKGROUP");  // deferred: langroup
  buf_u32(out, 0);          // NET_API_STATUS return: NERR_Success

  uint32_t stub_len_out = out->len - stub_start;
  memcpy(out->data + 16, &stub_len_out, 4); // alloc_hint field, right after the 16-byte common header
  fixup_frag_length(out);
  pipe->reply_pending = true;
  (void)stub; (void)stub_len;
}

// ---- SRVSVC: NetrShareGetInfo (16) / NetrServerGetInfo (21) ------------

static void srvsvc_dispatch(rpc_pipe_state *pipe, uint16_t opnum, uint16_t context_id,
                             const uint8_t *stub, uint32_t stub_len)
{
  rpc_buf *out = &pipe->reply;
  buf_reset(out);

  if (opnum != 15 && opnum != 16 && opnum != 21)
  {
    put_rpc_header(out, RPC_PTYPE_FAULT, pipe->call_id);
    buf_u32(out, 0); buf_u16(out, context_id); buf_u8(out, 0); buf_u8(out, 0);
    buf_u32(out, 0x1c010002); // nca_s_op_rng_error
    fixup_frag_length(out);
    pipe->reply_pending = true;
    return;
  }

  put_rpc_header(out, RPC_PTYPE_RESPONSE, pipe->call_id);
  buf_u32(out, 0); // alloc_hint placeholder
  buf_u16(out, context_id);
  buf_u8(out, 0); buf_u8(out, 0);

  uint32_t stub_start = out->len;

  if (opnum == 15)
  {
    // NetrShareEnum -> [in,out] LPSHARE_ENUM_STRUCT InfoStruct, level 1,
    // one entry. Explorer cross-checks the share it navigated to actually
    // appears in this list before it will browse it - this used to say
    // "test" (a leftover from Phase 1's own fake test share, never updated
    // once tree_connect_handler started accepting real share names) while
    // the real share is named "share" (see smbvfs's own share_name[] and
    // what clients actually tree_connect to, \\<esp32-ip>\share) - the
    // mismatch was confirmed on real hardware to make Explorer repeatedly
    // re-open and re-query srvsvc many times (never trusting the mismatch
    // enough to actually browse the share) before eventually giving up
    // entirely, while a real TREE_CONNECT to "share" itself kept
    // succeeding cleanly the whole time.
    // InfoStruct is a top-level [in,out] ref pointer parameter - no
    // referent ID at this level (see wkssvc_dispatch's comment above);
    // Level is the first real stub byte. Everything below this - the
    // union's embedded Ctr1 pointer, the Buffer array pointer, the
    // per-entry name/remark pointers - are genuinely embedded/unique
    // pointers and correctly keep their referent IDs.
    buf_u32(out, 1);          // SHARE_ENUM_STRUCT.Level
    buf_u32(out, 1);          // encapsulated union switch (repeats Level)
    buf_u32(out, 0x00040004); // referent: SHARE_INFO_1_CONTAINER*
    buf_u32(out, 1);          // container.EntriesRead
    buf_u32(out, 0x00040008); // referent: Buffer (array of SHARE_INFO_1)
    buf_u32(out, 1);          // conformant array max_count
    buf_u32(out, 0x0004000c); // entry[0] referent: shi1_netname
    buf_u32(out, 0);          // entry[0] shi1_type: STYPE_DISKTREE
    buf_u32(out, 0x00040010); // entry[0] referent: shi1_remark
    buf_ndr_string(out, "share");
    buf_ndr_string(out, "ZX Evolution share");
    buf_u32(out, 1);          // [out] TotalEntries
    buf_u32(out, 0);          // [in,out, unique] ResumeHandle: NULL (done)
  }
  else if (opnum == 16)
  {
    // NetrShareGetInfo -> LPSHARE_INFO union, level 1 (SHARE_INFO_1).
    // Top-level [out, switch_is(Level)] ref pointer - no referent ID here
    // either (see wkssvc_dispatch's comment); the union's switch value is
    // the first real stub byte.
    buf_u32(out, 1);          // switch: level 1
    buf_u32(out, 0x00030004); // referent: shi1_netname
    buf_u32(out, 0);          // shi1_type: STYPE_DISKTREE
    buf_u32(out, 0x00030008); // referent: shi1_remark
    buf_ndr_string(out, "share");
    buf_ndr_string(out, "ZX Evolution share");
  }
  else
  {
    // NetrServerGetInfo -> LPSERVER_INFO union, level 100 (SERVER_INFO_100).
    // Same top-level-ref-pointer-has-no-referent rule as above.
    buf_u32(out, 100);        // switch: level 100
    buf_u32(out, 500);        // sv100_platform_id = PLATFORM_ID_NT
    buf_u32(out, 0x00030014); // referent: sv100_name
    buf_ndr_string(out, "ZXEVO");
  }
  buf_u32(out, 0); // NET_API_STATUS return: NERR_Success

  uint32_t stub_len_out = out->len - stub_start;
  memcpy(out->data + 16, &stub_len_out, 4);
  fixup_frag_length(out);
  pipe->reply_pending = true;
  (void)stub; (void)stub_len;
}

// ---- entry points -------------------------------------------------------

int rpc_pipe_write(const smb2_file_id file_id, const uint8_t *data, uint32_t len)
{
  rpc_pipe_state *pipe = find_pipe(file_id);
  if (!pipe) return -1;
  if (!data) return -1;
  if (len < 16)
  {
    ESP_LOGW(TAG, "rpc_pipe_write: PDU too short (%u)", (unsigned)len);
    return -1;
  }

  uint8_t ptype = data[2];
  uint32_t call_id; memcpy(&call_id, data + 12, 4);
  pipe->call_id = call_id;

  const uint8_t *body = data + 16;
  uint32_t body_len = len - 16;

  if (ptype == RPC_PTYPE_BIND)
  {
    handle_bind(pipe, body, body_len);
  }
  else if (ptype == RPC_PTYPE_REQUEST)
  {
    if (body_len < 8)
    {
      ESP_LOGW(TAG, "rpc request: body too short");
      return -1;
    }
    uint16_t context_id; memcpy(&context_id, body + 4, 2);
    uint16_t opnum; memcpy(&opnum, body + 6, 2);
    const uint8_t *stub = body + 8;
    uint32_t stub_len = body_len - 8;

    if (pipe->type == RPC_PIPE_WKSSVC)
      wkssvc_dispatch(pipe, opnum, context_id, stub, stub_len);
    else if (pipe->type == RPC_PIPE_SRVSVC)
      srvsvc_dispatch(pipe, opnum, context_id, stub, stub_len);
    else
      ESP_LOGW(TAG, "rpc request: pipe type=%d not wkssvc/srvsvc, opnum=%u ignored", (int)pipe->type, (unsigned)opnum);

    ESP_LOGI(TAG, "rpc request: type=%d opnum=%u reply_pending=%d reply_len=%u",
             (int)pipe->type, (unsigned)opnum, (int)pipe->reply_pending, (unsigned)pipe->reply.len);
  }
  else
  {
    ESP_LOGW(TAG, "rpc_pipe_write: unhandled ptype=%u", (unsigned)ptype);
    return -1;
  }

  return 0;
}

int rpc_pipe_read(const smb2_file_id file_id, const uint8_t **out_data, uint32_t *out_len)
{
  rpc_pipe_state *pipe = find_pipe(file_id);
  if (!pipe || !pipe->reply_pending)
  {
    if (out_len) *out_len = 0;
    return 0;
  }
  *out_data = pipe->reply.data;
  *out_len = pipe->reply.len;
  pipe->reply_pending = false;
  return 0;
}
