#!/bin/bash
# О70.4 by hand, not in make check: common/sshcore.c on the PC against the real OpenSSH and Dropbear, in docker (alpine; needs the network once for
# their packages). Their containers are removed at the end, the image malvina-o70ssh stays.
#   real.sh <libbearssl.a of the PC>
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d)
C=
trap 'for c in $C; do docker rm -f "$c" > /dev/null 2>&1 || true; done; rm -r -- "${T:?}"' EXIT
docker image inspect malvina-o70ssh > /dev/null 2>&1 || docker build -q -t malvina-o70ssh - << 'E' > /dev/null
FROM alpine:3.20
RUN apk add --no-cache openssh-server dropbear bash ncurses && ssh-keygen -A && adduser -D -s /bin/bash user && echo user:secret | chpasswd \
 && mkdir -p /etc/dropbear && dropbearkey -t rsa -s 2048 -f /etc/dropbear/rsa > /dev/null && dropbearkey -t ecdsa -f /etc/dropbear/ec > /dev/null
E
gcc -O1 -g -D_GNU_SOURCE -fsanitize=address,undefined -fno-sanitize-recover=all -iquote "$SDK/apps/common" -I"$SDK/third_party/bearssl-7bea48e/inc" \
	-o "$T/sshhost" "$HERE/sshhost.c" "$SDK/apps/common/sshcore.c" "$1"
up() {   # $1 = a name, then its command: PORT is set
	local c
	c=$(docker run -d --rm -p 127.0.0.1::22 malvina-o70ssh "${@:2}")
	C="$C $c"
	PORT=$(docker port "$c" 22 | head -1 | sed 's/.*://')
	NAME=$1
	for i in $(seq 100); do timeout 1 bash -c "read -r l < /dev/tcp/127.0.0.1/$PORT; [[ \$l == SSH-* ]]" 2>/dev/null && break; sleep 0.1; done
}
check() {   # $1 = what, $2 = the last line's pattern, $3.. = sshhost's words after the port
	local w=$1 r=$2
	shift 2
	timeout 60 "$T/sshhost" "$PORT" "$@" > "$T/out" 2> "$T/err" || true
	[[ "$(tail -1 "$T/err")" == $r ]] || { echo "$NAME: $w: $(tail -3 "$T/err")  WRONG"; exit 1; }
	echo "$NAME: $w  ok"
}
head -c 3000000 /dev/urandom > "$T/in"
all() {
	check "a command ($(uname -s) there)" "R 1 0 " user secret - - 'uname -a' < /dev/null; cat "$T/out"
	grep '^server\|^key' "$T/err"
	check "its ECDSA key, a code" "R 1 5 " user secret ecdsa-sha2-nistp256 - 'exit 5' < /dev/null; grep '^key' "$T/err"
	check "a wrong password" "R -5 *" user bad,bad,bad - - 'id' < /dev/null
	check "3 MB there and back" "R 1 0 " user secret - - cat < "$T/in"; cmp "$T/in" "$T/out"
	{ printf 'tty\rstty size\rtput colors\rexit 3\r'; sleep 2; } | check "a shell in a terminal" "R 1 3 " user secret - xterm-color - 90x30; tr -d '\r' < "$T/out"
}
up OpenSSH /usr/sbin/sshd -D -e; all
up "OpenSSH, new keys every 200 KB" /usr/sbin/sshd -D -e -o "RekeyLimit 200K"; check "3 MB there and back" "R 1 0 " user secret - - cat < "$T/in"; cmp "$T/in" "$T/out"
up "OpenSSH, questions only" /usr/sbin/sshd -D -e -o PasswordAuthentication=no -o KbdInteractiveAuthentication=yes; check "the way in" "R *" user secret - - id < /dev/null; tail -2 "$T/err"
up Dropbear dropbear -F -E -r /etc/dropbear/rsa -r /etc/dropbear/ec -p 22; all
