// Only the network task calls these functions. READ/WRITE workers publish
// their events after their completion semaphore is acquired, never here.
static constexpr uint32_t VFS_NOTIFY_CLEANUP=0x0000010b, VFS_NOTIFY_ENUM_DIR=0x0000010c;
static void notify_reply(vfs_open_entry *slot,uint64_t mid,uint32_t status,
                         const uint8_t *data=nullptr,uint32_t length=0) {
  if (!slot->owner || slot->orphaned || smb2_get_fd(slot->owner)<0) return;
  smb2_pdu *pdu;
  if (!status || status==VFS_NOTIFY_ENUM_DIR || status==VFS_NOTIFY_CLEANUP) {
    smb2_change_notify_reply reply={};
    reply.output=const_cast<uint8_t*>(data); reply.output_buffer_length=length;
    pdu=smb2_cmd_change_notify_reply_async(slot->owner,&reply,nullptr,nullptr);
    if (pdu && status) smb2_set_pdu_status(slot->owner,pdu,status);
  } else {
    smb2_error_reply error={};
    pdu=smb2_cmd_error_reply_async(slot->owner,&error,SMB2_CHANGE_NOTIFY,status,nullptr,nullptr);
  }
  if (!pdu) { smb2_close_context(slot->owner); return; }
  smb2_set_pdu_message_id(slot->owner,pdu,mid); smb2_queue_pdu(slot->owner,pdu);
}
static void notify_close(vfs_open_entry *slot,uint32_t status,bool send=true) {
  auto &s=slot->notify;
  if (send) for (unsigned i=0;i<s.count;++i) notify_reply(slot,s.pending[i].mid,status);
  smb_notify_reset(s);
}
static void notify_owner(smb2_context *owner,uint32_t status,bool send,
                         uint32_t tree,bool filter_tree) {
  for (auto &slot:open_table)
    if (slot.in_use && slot.owner==owner && (!filter_tree || slot.tree_id==tree))
      notify_close(&slot,status,send);
}
static bool notify_cancel(smb2_context *owner,uint64_t mid) {
  for (auto &slot:open_table) if (slot.in_use && slot.owner==owner) {
    auto &s=slot.notify;
    for (unsigned i=0;i<s.count;++i) if (s.pending[i].mid==mid) {
      notify_reply(&slot,mid,SMB2_STATUS_CANCELLED); smb_notify_remove(s,i); return true;
    }
  }
  return false;
}
static void notify_service() {
  for (auto &slot:open_table) {
    auto &s=slot.notify;
    if (!slot.in_use || !s.count || (!s.used && !s.overflow && !s.deleted)) continue;
    const auto request=s.pending[0];
    uint32_t status=s.deleted ? SMB2_STATUS_DELETE_PENDING :
      s.overflow || s.used>request.room ? VFS_NOTIFY_ENUM_DIR : 0;
    notify_reply(&slot,request.mid,status,status?nullptr:s.data,status?0:s.used);
    smb_notify_remove(s,0); s.used=0; s.overflow=false;
  }
}
static const char *notify_relative(const char *path,const char *directory,bool tree) {
  const char *relative=path;
  if (*directory) {
    int suffix=path_suffix(path,directory);
    if (suffix<0 || !path[suffix]) return nullptr;
    relative=path+suffix+1;
  }
  if (!*relative || (!tree && (strchr(relative,'/') || strchr(relative,'\\')))) return nullptr;
  return relative;
}
static void filesystem_changed(const char *path,bool is_dir,uint32_t action,
                                uint32_t filter,const char *new_path=nullptr) {
  directory_invalidate(path,is_dir && (action==2 || new_path));
  if (new_path) directory_invalidate(new_path,is_dir);
  for (auto &slot:open_table) {
    auto &s=slot.notify;
    if (!slot.in_use || !s.active || slot.orphaned) continue;
    if (action==2 && is_dir && (same_path(slot.path,path) || path_suffix(slot.path,path)>=0))
      s.deleted=true;
    if (!(s.filter&filter)) continue;
    const char *old_name=notify_relative(path,slot.path,s.tree);
    const char *new_name=new_path?notify_relative(new_path,slot.path,s.tree):nullptr;
    if (new_path) {
      if (old_name && new_name) smb_notify_append(s,4,old_name,5,new_name);
      else if (old_name) smb_notify_append(s,2,old_name);
      else if (new_name) smb_notify_append(s,1,new_name);
    } else if (old_name) smb_notify_append(s,action,old_name);
  }
}
static int change_notify_handler(smb2_server *,smb2_context *owner,
                                  smb2_change_notify_request *req,smb2_change_notify_reply *) {
  auto *slot=vfs_find_slot(req->file_id);
  if (!slot || slot->owner!=owner || slot->orphaned) return -EBADF;
  if (!slot->is_dir || req->output_buffer_length>65536) return -EINVAL;
  if (!(slot->access&SMB2_FILE_LIST_DIRECTORY)) return -EACCES;
  auto &s=slot->notify;
  if (s.count==smb_notify_state::MAX_PENDING) return -ENOMEM;
  if (!s.active) {
    s.data=(uint8_t*)malloc(smb_notify_state::BUFFER_SIZE);
    if (!s.data) return -ENOMEM;
    s.active=true; s.filter=req->completion_filter&0xfff;
    s.tree=(req->flags&SMB2_CHANGE_NOTIFY_WATCH_TREE)!=0;
  }
  uint64_t mid=smb2_get_last_request_message_id(owner);
  s.pending[s.count++]={mid,req->output_buffer_length};
  notify_reply(slot,mid,SMB2_STATUS_PENDING);
  return 1;
}
