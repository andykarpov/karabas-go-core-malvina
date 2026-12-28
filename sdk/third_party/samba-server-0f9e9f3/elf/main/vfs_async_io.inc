// Bounded FIFO, inspired by ZiFi-ESP32-S3-Zero's async filesystem dispatch.
// Only this network task owns libsmb2. One firmware worker owns WC during
// READ/WRITE; metadata and CLOSE cannot overtake it. No speculative WRITE ACK.
#ifdef SMB_ELF_MODULE
static constexpr unsigned FS_QUEUE_CAPACITY = 8;
struct filesystem_request {
  smb2_context *owner;
  uint64_t mid;
  uint16_t command;
};
static filesystem_request filesystem_queue[FS_QUEUE_CAPACITY];
static unsigned filesystem_count;
static std::atomic<bool> io_cancelled{false};
static std::atomic<bool> file_job_finished{false};
static smb_job_wakeup filesystem_wakeup;
static void filesystem_fdset(smb2_server *,fd_set *readers,fd_set *,int *maxfd) {
  filesystem_wakeup.add(readers,maxfd);
}
static struct {
  bool active, pending;
  smb2_context *owner; // network task only; detached before context destruction
  smb2_server *server;
  uint64_t mid;
  uint16_t command;
  int64_t started;
#ifdef SMB_PROFILE_VFS
  int64_t worker_started, worker_finished;
#endif
  uint64_t old_size;
  smb2_read_request read;
  smb2_write_request write;
  smb2_read_reply read_reply;
  smb2_write_reply write_reply;
  uint8_t *input; // independent of request PDU: survives disconnect
  int result;
} file_job;

static bool filesystem_worker_active() { return file_job.active; }
static bool file_io_cancelled(smb2_server *) {
  return io_cancelled.load(std::memory_order_relaxed);
}
static void filesystem_error(smb2_context *owner, uint64_t mid,
                             uint16_t command, uint32_t status) {
  smb2_error_reply error = {};
  auto *reply = smb2_cmd_error_reply_async(owner, &error, command, status, nullptr, nullptr);
  if (!reply) { smb2_close_context(owner); return; }
  smb2_set_pdu_message_id(owner, reply, mid);
  smb2_queue_pdu(owner, reply);
}
static void remove_filesystem_request(unsigned at) {
  for (unsigned i=at+1; i<filesystem_count; ++i)
    filesystem_queue[i-1]=filesystem_queue[i];
  --filesystem_count;
}
static int defer_filesystem_request(smb2_server *server, smb2_context *owner,
                                    uint16_t command, uint64_t mid) {
  switch (command) {
    case SMB2_CREATE: case SMB2_CLOSE: case SMB2_FLUSH:
    case SMB2_READ: case SMB2_WRITE: case SMB2_LOCK: case SMB2_IOCTL:
    case SMB2_QUERY_DIRECTORY: case SMB2_QUERY_INFO: case SMB2_SET_INFO:
    case SMB2_CHANGE_NOTIFY: case SMB2_TREE_DISCONNECT: case SMB2_LOGOFF:
      break;
    default: return 0; // ECHO, CANCEL and authentication remain responsive
  }
  if (filesystem_count == FS_QUEUE_CAPACITY) return -1;
  filesystem_queue[filesystem_count++]={owner,mid,command};
  server->extra_service_timeout_ms=1;
  return 1;
}
static void cancel_filesystem_requests(smb2_context *owner) {
  for (unsigned i=0; i<filesystem_count; ) {
    if (filesystem_queue[i].owner==owner) remove_filesystem_request(i);
    else ++i;
  }
  if (file_job.active && file_job.owner==owner) {
    file_job.owner=nullptr;
    io_cancelled.store(true, std::memory_order_relaxed);
  }
}
static bool cancel_file_io(smb2_context *owner, uint64_t mid) {
  if (file_job.active && file_job.owner==owner && file_job.mid==mid) {
    io_cancelled.store(true, std::memory_order_relaxed);
    return true;
  }
  for (unsigned i=0; i<filesystem_count; ++i) {
    const auto request=filesystem_queue[i];
    if (request.owner==owner && request.mid==mid) {
      // Keep its FIFO position: a cancelled CREATE must still break related
      // FileId inheritance before subsequent compound requests are replayed.
      return smb2_cancel_server_request(owner,mid)==0;
    }
  }
  return false;
}
static void execute_file_job(void *) {
  // Do not dereference owner here. It can be destroyed on the other core.
#ifdef SMB_PROFILE_VFS
  file_job.worker_started=esp_timer_get_time();
#endif
  if (file_io_cancelled(nullptr)) file_job.result=-ECANCELED;
  else if (file_job.command==SMB2_READ)
    file_job.result=read_file_handler(file_job.server,nullptr,&file_job.read,&file_job.read_reply);
  else
    file_job.result=write_file_handler(file_job.server,nullptr,&file_job.write,&file_job.write_reply);
#ifdef SMB_PROFILE_VFS
  file_job.worker_finished=esp_timer_get_time();
#endif
  // Publish only after ALL disk work and result writes. The wake can reach
  // select before the host publishes its semaphore: the network task must
  // still poll/drain the host before freeing the job or unloading this code.
  file_job_finished.store(true,std::memory_order_release);
  filesystem_wakeup.signal();
}
static void complete_file_job() {
  // Called only after poll/drain acquired the worker's completion semaphore.
#ifdef SMB_PROFILE_VFS
  struct JobCounter { uint64_t bytes, jobs, schedule, work, completion; uint32_t reports; };
  static JobCounter counters[2]={};
  auto &p=counters[file_job.command==SMB2_WRITE];
  p.bytes+=file_job.command==SMB2_WRITE ? file_job.write_reply.count : file_job.read_reply.data_length;
  ++p.jobs;
  p.schedule+=file_job.worker_started-file_job.started;
  p.work+=file_job.worker_finished-file_job.worker_started;
  p.completion+=esp_timer_get_time()-file_job.worker_finished;
  if ((p.bytes>>20)>p.reports) {
    p.reports=p.bytes>>20;
    printf("SMBPERF JOB_%s bytes=%llu jobs=%llu schedule_us=%llu work_us=%llu completion_us=%llu\n",
      file_job.command==SMB2_WRITE ? "WRITE" : "READ",(unsigned long long)p.bytes,
      (unsigned long long)p.jobs,(unsigned long long)p.schedule,
      (unsigned long long)p.work,(unsigned long long)p.completion);
  }
#endif
  if (file_job.command==SMB2_WRITE && file_job.write_reply.count) {
    auto *slot=vfs_find_slot(file_job.write.file_id);
    if (slot) filesystem_changed(slot->path,false,3,16|(slot->size!=file_job.old_size?8:0));
  }
  if (file_job.owner) {
    auto *owner=file_job.owner;
    uint32_t error=0;
    if (file_job.result==-ECANCELED || io_cancelled.load(std::memory_order_relaxed))
      error=SMB2_STATUS_CANCELLED;
    else if (file_job.result==-ENOMEM) error=SMB2_STATUS_INSUFFICIENT_RESOURCES;
    else if (file_job.result==-EINVAL) error=SMB2_STATUS_INVALID_PARAMETER;
    else if (file_job.result==-EACCES) error=SMB2_STATUS_ACCESS_DENIED;
    else if (file_job.result) error=SMB2_STATUS_IO_DEVICE_ERROR;
    if (error) filesystem_error(owner,file_job.mid,file_job.command,error);
    else {
      smb2_pdu *reply=file_job.command==SMB2_READ ?
        smb2_cmd_read_reply_async(owner,&file_job.read_reply,nullptr,nullptr) :
        smb2_cmd_write_reply_async(owner,&file_job.write_reply,nullptr,nullptr);
      if (!reply) smb2_close_context(owner);
      else {
        smb2_set_pdu_message_id(owner,reply,file_job.mid);
        smb2_queue_pdu(owner,reply);
      }
    }
  }
  free(file_job.read_reply.data); // encoder nulls this when ownership transfers
  free(file_job.input);
  memset(&file_job,0,sizeof(file_job));
  cleanup_orphaned_handles();
}
static void filesystem_service(smb2_server *server, fd_set *read, fd_set *write) {
  filesystem_wakeup.consume(read);
  // libsmb2 culls only one disconnected context per network-loop iteration.
  // Stop work on other closed sockets immediately, before their destructor.
  if (file_job.active && file_job.owner && smb2_get_fd(file_job.owner)<0)
    cancel_filesystem_requests(file_job.owner);
  if (file_job.active) {
    if (server->stop_requested) io_cancelled.store(true,std::memory_order_relaxed);
    bool completed=smb_host_job_poll();
    if (!completed && file_job_finished.load(std::memory_order_acquire)) {
      // Only a nonblocking loopback send / callback epilogue may remain.
      // Drain is the host's publication and module-lifetime barrier. Never
      // wait here for disk I/O, and never treat a UDP hint as success itself.
      smb_host_job_drain(); completed=true;
    }
    if (completed) complete_file_job();
    else if (file_job.owner && !file_job.pending &&
             esp_timer_get_time()-file_job.started>=500000) {
      filesystem_error(file_job.owner,file_job.mid,file_job.command,SMB2_STATUS_PENDING);
      file_job.pending=true;
    }
  }
  if (!file_job.active) {
    if (directory_job.owner) directory_service(server);
    else if (resize_job.owner) resize_service(server,read,write);
    else if (filesystem_count && !server->stop_requested) {
      const auto request=filesystem_queue[0];
      remove_filesystem_request(0);
      if (smb2_get_fd(request.owner)<0) cancel_filesystem_requests(request.owner);
      else if (smb2_resume_server_request(request.owner,request.mid))
        smb2_close_context(request.owner);
    }
  }
  if (!file_job.active) statfs_service(server);
  notify_service();
  server->extra_service_timeout_ms=(file_job.active || directory_job.owner || resize_job.owner || filesystem_count || statfs_active()) ? 1 : 0;
}
static void finish_filesystem_worker() {
  io_cancelled.store(true,std::memory_order_relaxed);
  if (file_job.active) {
    // serve_port has detached all clients first. Drain before ELF unload.
    file_job.owner=nullptr;
    smb_host_job_drain();
    complete_file_job();
  }
  filesystem_count=0;
  memset(&directory_job,0,sizeof(directory_job));
  cleanup_orphaned_handles();
}
static int start_file_job(smb2_server *server, smb2_context *owner,
                          smb2_read_request *read, smb2_write_request *write) {
  if (file_job.active) return -EBUSY;
  if (write && (write->length>65536 || (write->length && !write->buf))) return -EINVAL;
  const auto *id=read ? &read->file_id : &write->file_id;
  auto *slot=vfs_find_slot(*id);
  if (!slot || slot->owner!=owner || slot->orphaned || slot->is_dir) return -EINVAL;
  memset(&file_job,0,sizeof(file_job));
  file_job.owner=owner; file_job.server=server;
  file_job.old_size=slot->size;
  file_job.mid=smb2_get_last_request_message_id(owner);
  file_job.command=read ? SMB2_READ : SMB2_WRITE;
  if (read) file_job.read=*read;
  else {
    file_job.write=*write;
    if (write->length) {
      file_job.input=(uint8_t*)malloc(write->length);
      if (!file_job.input) return -ENOMEM;
      memcpy(file_job.input,write->buf,write->length);
    }
    file_job.write.buf=file_job.input;
  }
  io_cancelled.store(server->stop_requested!=0,std::memory_order_relaxed);
  file_job_finished.store(false,std::memory_order_relaxed);
  file_job.started=esp_timer_get_time();
  file_job.active=true;
  if (!smb_host_job_submit(execute_file_job,nullptr)) {
    free(file_job.input); memset(&file_job,0,sizeof(file_job));
    return -ENOMEM;
  }
  server->extra_service_timeout_ms=1;
  return 1; // no final reply until the worker has physically completed I/O
}
#else
static bool filesystem_worker_active() { return false; }
static bool file_io_cancelled(smb2_server *server) { return server->stop_requested!=0; }
static void cancel_filesystem_requests(smb2_context *) {}
static bool cancel_file_io(smb2_context *, uint64_t) { return false; }
static void synchronous_filesystem_service(smb2_server *server,fd_set *read,fd_set *write) {
  if (directory_job.owner) directory_service(server);
  else resize_service(server,read,write);
  statfs_service(server);
  notify_service();
  server->extra_service_timeout_ms=(directory_job.owner || resize_job.owner || statfs_active())?1:0;
}
#endif

static int read_handler(smb2_server *server, smb2_context *owner,
                        smb2_read_request *request, smb2_read_reply *reply) {
  const uint8_t *data=nullptr; uint32_t length=0;
  if (rpc_pipe_read(request->file_id,&data,&length)==0 && length) {
    reply->data=(uint8_t*)malloc(length);
    if (!reply->data) return -ENOMEM;
    memcpy(reply->data,data,length); reply->data_length=length;
    return 0;
  }
#ifdef SMB_ELF_MODULE
  // The FIFO has already preserved request ordering. Do not hand a pure
  // PSRAM copy to the disk worker and wait another select timeout for it.
  if (!file_job.active) {
    int cached=read_file_cached(server,owner,request,reply);
    if (cached!=1) return cached;
  }
  return start_file_job(server,owner,request,nullptr);
#else
  return read_file_handler(server,owner,request,reply);
#endif
}
static int write_handler(smb2_server *server, smb2_context *owner,
                         smb2_write_request *request, smb2_write_reply *reply) {
  if (rpc_pipe_is_open(request->file_id)) {
    rpc_pipe_write(request->file_id,request->buf,request->length);
    reply->count=request->length;
    return 0;
  }
#ifdef SMB_ELF_MODULE
  return start_file_job(server,owner,nullptr,request);
#else
  int result=write_file_handler(server,owner,request,reply);
  if (reply->count) {
    auto *slot=vfs_find_slot(request->file_id);
    if (slot) filesystem_changed(slot->path,false,3,0x18);
  }
  return result;
#endif
}
