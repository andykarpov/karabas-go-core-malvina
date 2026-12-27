#!/bin/bash
# О68, by hand (docker, the network): mailcore.c against a real server, Dovecot of Alpine: letters.py's box in it; what corehost sees must be
# what it sees in mailsrv.py; flags, moving, a copy, deleting
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
A=$HERE/../../apps
export PYTHONDONTWRITEBYTECODE=1
T=$(mktemp -d)
SRV= BOX=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; [ -n "$BOX" ] && docker rm -f "$BOX" > /dev/null; rm -rf -- "${T:?}"' EXIT
gcc -std=gnu99 -O1 -I"$A/mail" -I"$A/burrow" -o "$T/host" "$HERE/corehost.c" "$A/mail/mailcore.c" "$A/burrow/webcore.c"
mkdir -p "$T/m/new" "$T/m/cur" "$T/m/tmp"
python3 - "$HERE" "$T/m" <<'E'
import sys
sys.path.insert(0, sys.argv[1])
import letters
for k, (b, seen) in enumerate(letters.box(), 1):
    open('%s/cur/%d.M%dP1.box:2,%s' % (sys.argv[2], 1700000000 + k, k, 'S' if seen else ''), 'wb').write(b)
E
cat > "$T/dovecot.conf" <<'E'
protocols = imap
ssl = no
disable_plaintext_auth = no
log_path = /dev/stderr
mail_location = maildir:/home/malina/Maildir
passdb {
  driver = static
  args = password=secret
}
userdb {
  driver = static
  args = uid=1000 gid=1000 home=/home/malina
}
namespace inbox {
  inbox = yes
  separator = /
  mailbox Sent {
    special_use = \Sent
    auto = subscribe
  }
  mailbox Trash {
    special_use = \Trash
    auto = create
  }
}
E
BOX=$(docker run -d -p 127.0.0.1::143 -v "$T:/w:ro" alpine:3.20 sh -c 'apk add -q dovecot && mkdir -p /home/malina && cp -r /w/m /home/malina/Maildir && chown -R 1000:1000 /home/malina && exec dovecot -F -c /w/dovecot.conf')
P=$(docker port "$BOX" 143 | head -1 | sed 's/.*://')
for i in $(seq 60); do python3 -c "import socket; s = socket.create_connection(('127.0.0.1', $P), 2); assert s.recv(9)" 2>/dev/null && break; sleep 1; done
python3 -u "$HERE/mailsrv.py" ok "$T" plain > "$T/ports" &
SRV=$!
sleep 1
"$T/host" dump $(cut -d' ' -f2 "$T/ports") 'secret "1\' > "$T/stub.txt"
"$T/host" dump "$P" secret more > "$T/real.txt" || { tail -20 "$T/real.txt"; docker logs "$BOX" 2>&1 | tail; exit 1; }
tail -1 "$T/real.txt"
diff <(grep -v checks "$T/stub.txt") <(grep -v checks "$T/real.txt" | sed "s/ us-ascii / /; s/plain '/plain  '/") && echo "the same as mailsrv.py: $(wc -l < "$T/stub.txt") lines"
