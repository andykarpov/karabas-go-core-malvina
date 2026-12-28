#pragma once
#include <stdint.h>
#include <string.h>

// One physical Z80 stream: retain one bounded SPI block, never whole files.
// Mutations and physical-context changes must clear this window.
struct smb_read_window {
    const void *owner;
    uint64_t base;
    uint16_t length;
    static constexpr uint32_t capacity=16384;
    uint8_t bytes[capacity];
    void clear() { owner=nullptr; length=0; }
    bool contains(const void *who,uint64_t offset,uint32_t want) const {
        return who==owner && offset>=base && offset-base<=length &&
               want<=length-(offset-base);
    }
    uint32_t copy(const void *who,uint64_t offset,uint8_t *out,uint32_t want) const {
        if (who!=owner || offset<base || offset-base>=length) return 0;
        uint32_t skip=(uint32_t)(offset-base), n=length-skip;
        if(n>want) n=want;
        memcpy(out,bytes+skip,n);
        return n;
    }
    void remember(const void *who,uint64_t aligned,const uint8_t *data,uint32_t count) {
        if (!count) { clear(); return; }
        uint32_t tail=count>capacity ? count-capacity : 0;
        owner=who; base=aligned+tail; length=(uint16_t)(count-tail);
        memcpy(bytes,data+tail,length);
    }
};
