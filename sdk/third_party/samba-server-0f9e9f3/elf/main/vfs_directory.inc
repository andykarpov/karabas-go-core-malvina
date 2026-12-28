// Shared, bounded PSRAM snapshots, with independent cursors on SMB handles.
// Fetch one WC page per network-loop iteration; never scan an entire folder
// before returning its first matching batch. Closed handles leave warm data
// for a subsequent open; mutations invalidate only affected directories.
static constexpr unsigned DIRECTORY_SNAPSHOTS=VFS_MAX_OPEN+4;
static constexpr uint32_t DIRECTORY_MEMORY_LIMIT=1024*1024;
struct directory_snapshot {
  char path[256];
  uint8_t *raw;
  uint32_t length, capacity, used;
  uint16_t count, references;
  bool valid, complete;
};
static directory_snapshot directories[DIRECTORY_SNAPSHOTS];
static uint32_t directory_memory, directory_clock;
static struct {
  smb2_context *owner;
  vfs_open_entry *slot;
  uint64_t mid;
  smb2_query_directory_request request;
} directory_job;

static void directory_evict(directory_snapshot &d) {
  directory_memory-=d.capacity; free(d.raw); memset(&d,0,sizeof(d));
}
static bool directory_make_room(uint32_t bytes,directory_snapshot *keep) {
  while (bytes>DIRECTORY_MEMORY_LIMIT-directory_memory) {
    directory_snapshot *victim=nullptr;
    for (auto &d:directories)
      if (&d!=keep && !d.references && d.capacity && (!victim || d.used<victim->used)) victim=&d;
    if (!victim) return false;
    directory_evict(*victim);
  }
  return true;
}
static void directory_release(vfs_open_entry *slot) {
  if (slot->directory) { --slot->directory->references; slot->directory=nullptr; }
}
static directory_snapshot *directory_acquire(const char *path) {
  directory_snapshot *victim=nullptr;
  for (auto &d:directories) {
    if (d.valid && same_path(d.path,path)) {
      ++d.references; d.used=++directory_clock; return &d;
    }
    if (!d.references && (!victim || d.used<victim->used)) victim=&d;
  }
  if (!victim) return nullptr;
  directory_evict(*victim); strcpy(victim->path,path);
  victim->valid=true; victim->references=1; victim->length=2;
  victim->used=++directory_clock;
  return victim;
}
static void directory_invalidate(const char *path,bool tree) {
  char parent[256]; strcpy(parent,path);
  char *last=nullptr;
  for (char *p=parent;*p;++p) if (*p=='/' || *p=='\\') last=p;
  if (last) *last=0; else parent[0]=0;
  for (auto &d:directories)
    if (d.valid && (same_path(d.path,parent) || (tree &&
        (same_path(d.path,path) || path_suffix(d.path,path)>=0)))) d.valid=false;
}
static void directory_reset() {
  for (auto &d:directories) directory_evict(d);
  directory_clock=0;
}
static int directory_fetch(directory_snapshot &d) {
  uint16_t n=strlen(d.path);
  uint8_t wire[5+255]={VFS_OP_READDIR},status;
  memcpy(wire+1,&n,2); memcpy(wire+3,d.path,n); memcpy(wire+3+n,&d.count,2);
  const uint8_t *data; uint32_t length;
  if (!vfs_command_sync(wire[0],wire,5+n,5000,&status,&data,&length) || status || length<2) return -EIO;
  uint16_t count=rd16(data); uint32_t pos=2;
  for (unsigned i=0;i<count;++i) {
    if (pos>=length || !data[pos] || pos+14+data[pos]>length) return -EIO;
    pos+=14+data[pos];
  }
  if (pos!=length) return -EIO;
  if (uint32_t(d.count)+count>65533 || length-2>DIRECTORY_MEMORY_LIMIT-d.length) return -ENOMEM;
  uint32_t required=d.length+length-2;
  if (required>d.capacity) {
    uint32_t capacity=(required+4095)&~4095u;
    if (!directory_make_room(capacity-d.capacity,&d)) return -ENOMEM;
    auto *raw=(uint8_t*)realloc(d.raw,capacity);
    if (!raw) return -ENOMEM;
    directory_memory+=capacity-d.capacity; d.capacity=capacity; d.raw=raw;
  }
  memcpy(d.raw+d.length,data+2,length-2); d.length=required; d.count+=count;
  memcpy(d.raw,&d.count,2); d.complete=!count; d.used=++directory_clock;
  return 0;
}
static int directory_build(vfs_open_entry *slot,smb2_query_directory_request *req,
                            smb2_query_directory_reply *rep) {
  auto &d=*slot->directory;
  if (!d.raw) return 1;
  int bytes=build_dir_entries(d.raw,d.length,&slot->dir_raw_pos,&slot->dir_next_index,
      (req->flags&SMB2_RETURN_SINGLE_ENTRY)!=0,slot->dir_pattern,req->output_buffer_length,
      req->file_information_class,&rep->output_buffer,slot->path);
  if (bytes<0) return bytes;
  rep->output_buffer_length=bytes;
  if (bytes) return 0;
  if (!d.complete) return 1; // no matching entry YET, not end-of-directory
  slot->dir_done=true; return 0;
}
static void directory_finish(uint32_t status,smb2_query_directory_reply *reply=nullptr) {
  auto job=directory_job; memset(&directory_job,0,sizeof(directory_job));
  if (!job.owner || smb2_get_fd(job.owner)<0) { if (reply) free(reply->output_buffer); return; }
  smb2_pdu *pdu;
  if (!status && reply && reply->output_buffer_length)
    pdu=smb2_cmd_query_directory_reply_async(job.owner,&job.request,reply,nullptr,nullptr);
  else {
    smb2_error_reply error={};
    pdu=smb2_cmd_error_reply_async(job.owner,&error,SMB2_QUERY_DIRECTORY,
        status?status:SMB2_STATUS_NO_MORE_FILES,nullptr,nullptr);
  }
  if (reply) free(reply->output_buffer); // encoder copies records/names
  if (!pdu) { smb2_close_context(job.owner); return; }
  smb2_set_pdu_message_id(job.owner,pdu,job.mid); smb2_queue_pdu(job.owner,pdu);
}
static void directory_service(smb2_server *server) {
  if (!directory_job.owner) return;
  if (smb2_get_fd(directory_job.owner)<0) { memset(&directory_job,0,sizeof(directory_job)); return; }
  if (server->stop_requested) { directory_finish(SMB2_STATUS_CANCELLED); return; }
  int ret=directory_fetch(*directory_job.slot->directory);
  smb2_query_directory_reply reply={};
  if (!ret) ret=directory_build(directory_job.slot,&directory_job.request,&reply);
  if (ret<=0) directory_finish(ret ? (ret==-ENOMEM ? SMB2_STATUS_INSUFFICIENT_RESOURCES :
      ret==-ENOBUFS ? SMB2_STATUS_BUFFER_TOO_SMALL :
      ret==-EINVAL ? SMB2_STATUS_INVALID_PARAMETER : SMB2_STATUS_IO_DEVICE_ERROR) : 0,&reply);
}
static void directory_disconnect(smb2_context *owner) {
  if (directory_job.owner==owner) memset(&directory_job,0,sizeof(directory_job));
}
static int query_directory_handler(smb2_server *server,smb2_context *owner,
                                    smb2_query_directory_request *req,smb2_query_directory_reply *rep) {
  auto *stats=(conn_stats*)smb2_get_opaque(owner);
  if (!stats) return -ENOMEM;
  free(stats->query_reply); stats->query_reply=nullptr;
  auto *slot=vfs_find_slot(req->file_id);
  if (!slot || slot->owner!=owner || slot->orphaned) return -EBADF;
  if (!slot->is_dir) return -ENOTDIR;
  if (!slot->dir_pattern[0] || (req->flags&SMB2_REOPEN)) {
    const char *pattern=req->name && *req->name ? req->name : "*";
    if (strlen(pattern)>=sizeof(slot->dir_pattern)) return -EINVAL;
    strcpy(slot->dir_pattern,pattern);
  }
  bool restart=(req->flags&(SMB2_RESTART_SCANS|SMB2_REOPEN))!=0;
  if (slot->directory && !slot->directory->valid &&
      (restart || !same_path(slot->directory->path,slot->path))) {
    directory_release(slot); restart=true;
  }
  if (!slot->directory) {
    slot->directory=directory_acquire(slot->path); restart=true;
    if (!slot->directory) return -ENOMEM;
  }
  if (restart) { slot->dir_raw_pos=2; slot->dir_next_index=0; slot->dir_done=false; }
  if (slot->dir_done) return 0;
  int result=directory_build(slot,req,rep);
  if (result!=1) { stats->query_reply=rep->output_buffer; return result; }
  if (directory_job.owner) return -EBUSY;
  smb2_error_reply error={};
  auto *pending=smb2_cmd_error_reply_async(owner,&error,SMB2_QUERY_DIRECTORY,SMB2_STATUS_PENDING,nullptr,nullptr);
  if (!pending) return -ENOMEM;
  directory_job.owner=owner; directory_job.slot=slot;
  directory_job.mid=smb2_get_last_request_message_id(owner);
  directory_job.request=*req; directory_job.request.name=nullptr;
  smb2_set_pdu_message_id(owner,pending,directory_job.mid); smb2_queue_pdu(owner,pending);
  server->extra_service_timeout_ms=1;
  return 1;
}
