#pragma once
#include <stdint.h>
#include <string.h>

// Exclusive mounted filesystem: WC cannot mutate it while the plugin runs.
// Exact path bytes (not a hash) avoid aliases/collisions. Only successful raw
// STAT responses are retained. Any possibly mutating command invalidates ALL
// entries before dispatch, including failures and renames of parent folders.
// Access is serialized by the existing filesystem worker/dispatch barrier.
struct smb_stat_cache {
  struct entry { uint32_t generation; uint8_t length, path[255], result[41]; };
  entry entries[16];
  uint32_t generation;
  unsigned cursor;
  void clear() {
    if (++generation==0) { memset(entries,0,sizeof(entries)); generation=1; }
  }
  const uint8_t *get(const uint8_t *path,unsigned length) const {
    if (!generation || length>255) return nullptr;
    for (const auto &e:entries)
      if (e.generation==generation && e.length==length && !memcmp(e.path,path,length)) return e.result;
    return nullptr;
  }
  void put(const uint8_t *path,unsigned length,const uint8_t *result) {
    if (length>255) return;
    if (!generation) clear();
    auto &e=entries[cursor++%16];
    e.generation=generation; e.length=length;
    memcpy(e.path,path,length); memcpy(e.result,result,41);
  }
};
