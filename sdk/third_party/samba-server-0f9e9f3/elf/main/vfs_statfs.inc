// Pending volume queries do not monopolize the filesystem FIFO. Each network
// iteration scans at most one bounded VFS batch, only while the disk worker
// is idle. FAT mutations adjust the driver's partial/cached count in place.
struct statfs_query {
  smb2_context *owner;
  uint64_t mid;
  smb2_query_info_request request;
};
static statfs_query statfs_queries[VFS_MAX_OPEN];
static unsigned statfs_cursor;
static bool statfs_active() {
  for (const auto &q:statfs_queries) if (q.owner) return true;
  return false;
}
static void statfs_finish(statfs_query &q,uint32_t status,smb2_query_info_reply *reply=nullptr) {
  auto job=q; q={};
  smb2_pdu *pdu=nullptr;
  if (job.owner && smb2_get_fd(job.owner)>=0) {
    if (!status && reply)
      pdu=smb2_cmd_query_info_reply_async(job.owner,&job.request,reply,nullptr,nullptr);
    else {
      smb2_error_reply error={};
      pdu=smb2_cmd_error_reply_async(job.owner,&error,SMB2_QUERY_INFO,status,nullptr,nullptr);
    }
    if (pdu) {
      smb2_set_pdu_message_id(job.owner,pdu,job.mid); smb2_queue_pdu(job.owner,pdu);
    } else smb2_close_context(job.owner);
  }
  if (reply) free(reply->output_buffer); // encoder copies, not a borrowed pointer
}
static void statfs_cancel_owner(smb2_context *owner,uint32_t status) {
  for (auto &q:statfs_queries) if (q.owner==owner) {
    if (status) statfs_finish(q,status);
    else q={}; // destruction: never send to an already detached connection
  }
}
static void statfs_cancel_request(smb2_context *owner,uint64_t mid) {
  for (auto &q:statfs_queries)
    if (q.owner==owner && q.mid==mid) statfs_finish(q,SMB2_STATUS_CANCELLED);
}
static int statfs_begin(smb2_server *server,smb2_context *owner,smb2_query_info_request *req) {
  for (auto &q:statfs_queries) if (!q.owner) {
    smb2_error_reply error={};
    auto *pending=smb2_cmd_error_reply_async(owner,&error,SMB2_QUERY_INFO,SMB2_STATUS_PENDING,nullptr,nullptr);
    if (!pending) return -ENOMEM;
    q.owner=owner; q.mid=smb2_get_last_request_message_id(owner); q.request=*req;
    q.request.input_buffer=nullptr; q.request.input=nullptr;
    q.request.input_buffer_length=0;
    smb2_set_pdu_message_id(owner,pending,q.mid); smb2_queue_pdu(owner,pending);
    server->extra_service_timeout_ms=1;
    return 1;
  }
  return -ENOMEM;
}
static void statfs_service(smb2_server *server) {
  for (unsigned i=0;i<VFS_MAX_OPEN;++i) {
    auto &q=statfs_queries[statfs_cursor++%VFS_MAX_OPEN];
    if (!q.owner) continue;
    if (smb2_get_fd(q.owner)<0) { q={}; continue; }
    if (server->stop_requested) { statfs_finish(q,SMB2_STATUS_CANCELLED); continue; }
    auto *slot=vfs_find_slot(q.request.file_id);
    if (!slot || slot->owner!=q.owner || slot->orphaned) {
      statfs_finish(q,SMB2_STATUS_FILE_CLOSED); continue;
    }
    smb2_query_info_reply reply={};
    int len=fill_file_info(q.owner,q.request.info_type,q.request.file_info_class,0,true,&reply.output_buffer);
    if (len==-EAGAIN) return;
    if (len>0) reply.output_buffer_length=(uint32_t)len;
    statfs_finish(q,len>0 ? 0 : len==-ENOMEM ? SMB2_STATUS_INSUFFICIENT_RESOURCES :
                  SMB2_STATUS_IO_DEVICE_ERROR,&reply);
    return;
  }
}
