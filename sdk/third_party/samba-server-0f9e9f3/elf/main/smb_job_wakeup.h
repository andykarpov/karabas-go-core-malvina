#pragma once

// Private loopback notification, never an SMB socket and never a data channel.
// Two descriptors avoid concurrent readers/writers on one lwIP netconn.
// All failures fall back to the existing bounded completion poll.
struct smb_job_wakeup {
    int reader=-1, writer=-1;

    void finish() {
        if (writer>=0) close(writer);
        if (reader>=0) close(reader);
        reader=writer=-1;
    }
    bool init(uint32_t seed) {
        finish();
        reader=socket(AF_INET,SOCK_DGRAM,0);
        if (reader<0 || reader>=FD_SETSIZE) { finish(); return false; }
        sockaddr_in address={};
        address.sin_family=AF_INET;
        address.sin_addr.s_addr=htonl(0x7f000001u);
        bool bound=false;
        for (unsigned attempt=0;attempt<16;++attempt) {
            address.sin_port=htons(49152+((seed+attempt)&16383));
            if (!bind(reader,(const sockaddr*)&address,sizeof(address))) {
                bound=true; break;
            }
        }
        if (!bound || fcntl(reader,F_SETFL,O_NONBLOCK)<0) { finish(); return false; }
        writer=socket(AF_INET,SOCK_DGRAM,0);
        if (writer<0 || writer>=FD_SETSIZE ||
            fcntl(writer,F_SETFL,O_NONBLOCK)<0 ||
            connect(writer,(const sockaddr*)&address,sizeof(address))<0) {
            finish(); return false;
        }
        return true;
    }
    void add(fd_set *readers,int *maxfd) const {
        if (reader<0) return;
        FD_SET(reader,readers);
        if (*maxfd<reader) *maxfd=reader;
    }
    void signal() const {
        if (writer>=0) {
            const uint8_t byte=1;
            (void)write(writer,&byte,1); // nonblocking; a lost hint is harmless
        }
    }
    void consume(const fd_set *readers) const {
        if (reader<0 || !readers || !FD_ISSET(reader,readers)) return;
        uint8_t byte;
        // Bound work even if another local task sends unsolicited datagrams.
        for (unsigned i=0;i<8;++i) if (read(reader,&byte,1)<=0) break;
    }
};
