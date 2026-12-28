#!/bin/bash
# Н1.6 n16cmd: the network commands in the emulator (tests/n16cmd/cmdmain.c) against servers on this PC
# (servers.py), in three modes: esp (the ESP8266 joined: sockets, lib tls), zifi (the ZiFi32 joined too), none (no
# network). Then the same against broken commands (each must fail). ~1 min (mutants: a few more).
#   run.sh <build dir> <emulator> "<make>"
set -e
. "$(dirname "$0")/../mutgate.sh"
B=$1; EMU=$2; MK=${3:-make}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
python3 -u "$HERE/servers.py" > "$T/ports" &
SRV=$!
for i in $(seq 100); do [ -s "$T/ports" ] && break; sleep 0.05; done
read -r _ PH PS PG PL PU PT PF < "$T/ports"
PN=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')   # nobody listens
printf '%s %s %s %s %s %s %s %s\n' "$PH" "$PS" "$PG" "$PL" "$PU" "$PN" "$PT" "$PF" > "$T/ports.txt"
export MTOOLS_SKIP_CHECK=1 TZ=UTC

passes() {   # $1 = build dir, $2 = mode: "N16CMD <mode> END 0 WRONG", the kernel halts, no panic
	local D=$1 m=$2 o
	cp "$D/disk.img" "$T/disk.img"
	date +%s > "$T/now.txt"
	echo "$m" > "$T/mode.txt"
	mcopy -i "$T/disk.img" "$T/ports.txt" "$T/now.txt" "$T/mode.txt" ::
	local opt=()
	case $m in
		zifi) opt=(--zifi --zifi-net simnet --zifi-state 1 --zifi-log "$B/n16_zifi.log") ;;
		none) opt=(--esp-net "") ;;
	esac
	o=$B/n16_out_$m.txt
	timeout "${N16_TIMEOUT:-300}" "$EMU" --load "$D/n16cmd.mvx" --disk "$T/disk.img" --frames 40000 --quiet --debug-fifo 8 \
		--esp-log "$B/n16_at_$m.log" "${opt[@]}" > "$o" 2>&1 || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH' "$o" && [ "$(grep -c '^N16CMD' "$o")" = 1 ] \
		&& grep -qx "N16CMD $m END 0 WRONG" "$o" && grep -qx 'KERNEL HALT 0' "$o"
}
for m in esp zifi none; do
	s=$SECONDS
	passes "$B" $m || { grep -v ' ok$' "$B/n16_out_$m.txt" | grep -v '^EMU '; echo "n16cmd: FAILED ($m)"; exit 1; }
	echo "n16cmd: $m: $(grep -c ' ok$' "$B/n16_out_$m.txt") checks ok ($((SECONDS - s)) s)"
done
grep -h 'https\|curl https' "$B/n16_out_esp.txt" | sed 's/^/n16cmd: /'

[ -n "$N1_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = the command's source (apps/cmd), $3 = sed script, $4 = the mode that must fail
	local what=$1 f=$2 sc=$3 m=$4
	local dir=apps/cmd
	[ "$f" != ftpcore.c ] || dir=apps/common
	mut_gate "$SDK/$dir/$f" || return 0
	rm -rf -- "${T:?}/m" "${T:?}/a"
	mkdir -p "$T/m" "$T/a"
	cp "$SDK"/apps/cmd/*.c "$SDK"/apps/cmd/*.h "$T/a/"
	sed "$sc" "$SDK/$dir/$f" > "$T/a/$f"
	cmp -s "$SDK/$dir/$f" "$T/a/$f" && { echo "n16cmd: mutation '$what' changed nothing"; exit 1; }
	$MK -s -C "$SDK" O5C="$T/m" CMDAPP="$T/a" FTPCORE="$( [ $dir = apps/cmd ] && echo apps/common/ftpcore.c || echo "$T/a/ftpcore.c")" N16="$T/m" "$T/m/n16cmd.mvx" "$T/m/disk.img" > "$T/mk.log" 2>&1 || { cat "$T/mk.log"; echo "n16cmd: mutation '$what' does not build"; exit 1; }
	if MALVINA_EMU_STOP_WRONG=1 N16_TIMEOUT=120 passes "$T/m" "$m"; then echo "n16cmd: mutation '$what' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "ping: no wait between pings"            ping.c     's/(el = mv_time_us() - t0) < 1000000/(el = mv_time_us() - t0) < 1/' esp
mutant "ping: Ctrl+C not seen in the sleep"      ping.c     's/== MV_EINTR || cmd_break()) stop = 1/== 12345) stop = 1/' esp
mutant "host: not found = generic error"         host.c     's/if (r == MV_EHOSTUNREACH) errs/if (0) errs/' esp
mutant "host: a DNS timeout said as an error"   host.c     's/else if (r == MV_ETIMEDOUT) errs/else if (0) errs/' esp
mutant "ifconfig: zifi bit"                      ifconfig.c 's/s.modules >> m \& 1/s.modules \& 1/' none
mutant "wget: redirects not followed"            wget.c     's/code >= 300 \&\& code < 400 \&\& loc\[0\]/0/' esp
mutant "wget: no redirect limit"                 wget.c     's/hop >= REDIRECTS/hop >= 50/' esp
mutant "wget: length not checked"                wget.c     's/!bad \&\& len >= 0 \&\& got != len/0/' esp
mutant "wget: header end off by 2"               wget.c     's/end + 4 - c->pre/end + 2 - c->pre/' esp
mutant "wget: 404 taken"                         wget.c     's/code < 200 || code >= 300/code < 200 || code >= 500/' esp
mutant "wget: ZiFi32 never used"                 wget.c     's/(st.joined >> MV_NET_ESP32 \& 1)/0/' zifi
mutant "wget: https without TLS"                 wget.c     's/if (!strcmp(u->scheme, "https")) {/if (0) {/' esp
mutant "wget: gopher selector with its type"     wget.c     's/u->path + 2 : ""/u->path + 1 : ""/' esp
mutant "nc: stdin end stops reading"             nc.c       's/if (!k) { in = 0; continue; }/if (!k) break;/' esp
mutant "nc: UDP waits forever"                   nc.c       's/!in \&\& udp ? 1000 : -1/-1/' esp
mutant "date -n: zone not added"                 date.c     's/t + (local ? c.tz : 0)/t/' esp
mutant "date -n: zone in UTC too"                date.c     's/int local = c.rtc != MV_RTC_UTC;/int local = 1;/' esp
mutant "telnet: TTYPE not VT100"                telnet.c   's/0, .V., .T., .1., .0., .0., IAC, SE/0, '"'"'V'"'"', '"'"'T'"'"', '"'"'5'"'"', '"'"'2'"'"', '"'"'0'"'"', IAC, SE/' esp
mutant "telnet: IAC IAC dropped"                telnet.c   's/if (c == IAC) { outc((char)IAC); st = 0; }/if (c == IAC) { st = 0; }/' esp
mutant "telnet: 0xFF typed not doubled"         telnet.c   's/if (c == IAC) { o\[n++\] = IAC; o\[n++\] = IAC; }/if (c == IAC) o[n++] = IAC;/' esp
mutant "telnet: no NAWS"                        telnet.c   's/opt(WILL, c); } naws(); }/opt(WILL, c); } }/' esp
mutant "telnet: Ctrl+] q ignored"               telnet.c   "s/if (c == 'q' || c == 'Q')/if (0)/" esp
mutant "telnet: the server's echo refused"      telnet.c   's/if (!remote_echo) { remote_echo = 1; opt(DO, c); }/opt(DONT, c);/' esp
mutant "ftp: the PASV port bytes swapped"       ftpcore.c  's/a\[4\] \* 256 + a\[5\]/a[5] * 256 + a[4]/' esp
mutant "ftp: a multi-line reply not read whole"  ftpcore.c  "s/l\[3\] == '-'/l[3] == '#'/" esp
mutant "ftp: no TYPE I"                          ftp.c      's/if (c == 230 \&\& send_cmd("TYPE", "I") < 0) return -1;//' esp
mutant "ftp: put sends nothing"                  ftpcore.c 's/long k = get(c, b, sizeof b);/long k = 0;/' esp
mutant "ftp: the data to PASV's address"         ftpcore.c 's/return dial(f, port);/snprintf(f->host, sizeof f->host, "%u.%u.%u.%u", a[0], a[1], a[2], a[3]); return dial(f, port);/' esp
mutant "ftp: a name cut at its space"           ftp.c      's/else a\[1\] = rest(s); /else a[1] = word(\&s); /' esp
mutant "ftp: quotes kept in a name"             ftp.c      's/^\tif (\*p == ...) {$/\tif (0) {/' esp
mutant "ftp: 426 never taken"                    ftpcore.c 's/if (code == 426 \&\& want >= 0 \&\& n == want)/if (0)/' esp
mutant "ftp: 426 taken whatever came"           ftpcore.c 's/code == 426 \&\& want >= 0 \&\& n == want/code == 426/' esp
mutant "ftp: SIZE shown"                        ftp.c      's/^\t\t\tquiet = 1;$//' esp
mutant "ftp: a failed get leaves its file"       ftp.c      's/if (k < 0) unlink(to);//' esp
echo "n16cmd: $n mutations caught"
