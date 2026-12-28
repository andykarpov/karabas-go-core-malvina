#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "smb_name_match.h"

// Network-task owned. Bounded even if clients never rearm their watches.
struct smb_notify_request { uint64_t mid; uint32_t room; };
struct smb_notify_state {
  static constexpr unsigned BUFFER_SIZE=4096, MAX_PENDING=8;
  bool active, tree, overflow, deleted;
  uint32_t filter, used, last;
  uint8_t *data;
  unsigned count;
  smb_notify_request pending[MAX_PENDING];
};
static void smb_notify_reset(smb_notify_state &s) {
  free(s.data); memset(&s,0,sizeof(s));
}
static void smb_notify_put32(uint8_t *p,uint32_t v) {
  p[0]=v; p[1]=v>>8; p[2]=v>>16; p[3]=v>>24;
}
static uint32_t smb_notify_get32(const uint8_t *p) {
  return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
}
// FILE_NOTIFY_INFORMATION: byte lengths, UTF-16LE names, 4-byte alignment.
static unsigned smb_notify_encode(uint8_t *out,unsigned capacity,uint32_t action,const char *name) {
  if (!name || !*name || *name=='/' || *name=='\\' || capacity<12) return 0;
  unsigned n=12;
  const char *end=name+strlen(name);
  while (name<end) {
    uint32_t c=smb_name_char(&name,end);
    if (c=='/') c='\\';
    if (!c || c=='"' || c>0x10ffff || (c>=0xd800 && c<=0xdfff)) return 0;
    if (n+(c>=0x10000 ? 4 : 2)>capacity) return 0;
    if (c>=0x10000) {
      c-=0x10000; uint16_t hi=0xd800+(c>>10);
      out[n++]=hi; out[n++]=hi>>8; c=0xdc00+(c&1023);
    }
    out[n++]=c; out[n++]=c>>8;
  }
  unsigned padded=(n+3)&~3u;
  if (padded>capacity) return 0;
  memset(out+n,0,padded-n);
  smb_notify_put32(out,0); smb_notify_put32(out+4,action); smb_notify_put32(out+8,n-12);
  return padded;
}
static void smb_notify_overflow(smb_notify_state &s) { s.used=0; s.overflow=true; }
static void smb_notify_append(smb_notify_state &s,uint32_t action,const char *name,
                              uint32_t action2=0,const char *name2=nullptr) {
  if (s.overflow) return;
  uint8_t entry[1056];
  unsigned n=smb_notify_encode(entry,sizeof(entry),action,name), second=0;
  if (n && action2) {
    second=smb_notify_encode(entry+n,sizeof(entry)-n,action2,name2);
    if (!second) n=0;
    else smb_notify_put32(entry,n);
  }
  if (!n) { smb_notify_overflow(s); return; }
  // Repeated writes to the same file need one outstanding MODIFIED event.
  if (action==3 && !action2 && s.used &&
      smb_notify_get32(s.data+s.last+4)==3 && s.used-s.last==n &&
      !memcmp(s.data+s.last+4,entry+4,n-4)) return;
  if (n+second>smb_notify_state::BUFFER_SIZE-s.used) { smb_notify_overflow(s); return; }
  if (s.used) smb_notify_put32(s.data+s.last,s.used-s.last);
  memcpy(s.data+s.used,entry,n+second);
  s.last=s.used+(second?n:0); s.used+=n+second;
}
static void smb_notify_remove(smb_notify_state &s,unsigned index) {
  for (unsigned i=index+1;i<s.count;++i) s.pending[i-1]=s.pending[i];
  --s.count;
}
