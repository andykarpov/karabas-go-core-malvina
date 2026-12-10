#!/bin/bash
# О5.1 o5pipe: pipes (os/exec/stream.c) in the emulator, then the same test against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O5=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O5PIPE END 0 WRONG", no WRONG line, the kernel halts, nothing lost, no panic
	cp "$O5/disk.img" "$T/disk.img"
	timeout "${O5_TIMEOUT:-60}" "$EMU" --load "$1" --disk "$T/disk.img" --frames 600 --quiet --debug-fifo 8 > "$O5/pipe_out.txt" 2>&1 || true
	local o=$O5/pipe_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O5PIPE END' "$o")" = 1 ] \
		&& grep -qx 'O5PIPE END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o"
}

passes "$O5/o5pipe.mvx" || { grep -v ' ok$' "$O5/pipe_out.txt" | grep -v '^EMU '; echo "o5pipe: FAILED"; exit 1; }
grep -c ' ok$' "$O5/pipe_out.txt" | sed 's/^/o5pipe: /; s/$/ checks ok/'
grep '^memory:' "$O5/pipe_out.txt" | sed 's/^/o5pipe: /'

[ -n "$O5_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	case "$2" in exec/exec.c) obj=exec_c.o ;; exec/stubs.S) obj=exec_s.o ;; *) obj=${base%.*}.o ;; esac
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o5pipe: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o5pipe: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o5pipe: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "fs gives a pipe's number to a file"      dos/fs.c 's/uint32_t c = __mv_con_of(proc) | __mv_loc_of(proc);/uint32_t c = __mv_con_of(proc);/'
mutant "FS_RESERVE does not claim"               dos/fs.c 's/^\t__mv_loc_claim(proc, fd);$/\t(void)0;/'
mutant "a partial write when the room is short"  exec/stream.c 's/uint32_t k = n <= RING ? (room >= left ? left : 0) : (left < room ? left : room);/uint32_t k = left < room ? left : room;/'
mutant "the reader not woken by a write"         exec/stream.c 's/^\t\t\twake(e->obj);$/\t\t\t(void)0;/'
mutant "the writers not woken by a read"         exec/stream.c 's/^\t\t\twake(e->obj);                   \/\* room for the writers \*\//\t\t\t(void)0;/'
mutant "an end closed: no wake"                  exec/stream.c 's/^\twake(e->obj);$/\t(void)0;/'
mutant "a blocked wait never bounded"            exec/stream.c 's/^#define WAIT_US 20000/#define WAIT_US MV_FOREVER/'
mutant "dead processes' ends kept"               exec/stream.c 's/if (ends\[i\].proc \&\& !__mv_alive(ends\[i\].proc)) end_free(\&ends\[i\]);/(void)0;/'
mutant "MV_SIG_BREAK eaten"                      exec/stream.c 's/if (s \& MV_SIG_BREAK) { mv_signal(mv_task_self(), MV_SIG_BREAK); return 1; }/if (s \& MV_SIG_BREAK) return 1;/'
mutant "MV_SIG_BREAK ignored"                    exec/stream.c 's/uint32_t s = mv_wait(MV_SIG_STREAM | MV_SIG_BREAK, us);/uint32_t s = mv_wait(MV_SIG_STREAM, us);/; s/^\tif (!(s \& MV_SIG_BREAK)) s |= mv_wait(MV_SIG_BREAK, 0);/\t(void)0;/'
mutant "the ring never freed"                    exec/stream.c 's/if (p->buf) mv_free(p->buf);/(void)0;/'
mutant "nonblock ignored on read"                exec/stream.c 's/if (e->fl \& E_NONBLOCK) { mv_permit(); return MV_EAGAIN; }/(void)0;/'
mutant "dup keeps cloexec"                       exec/stream.c 's/d->fl \&= (uint8_t)~E_CLOEXEC;/(void)0;/'
mutant "dup does not count the end"              exec/stream.c 's/if (e->side == S_READ) pipes\[e->obj\].readers++; else pipes\[e->obj\].writers++;/(void)0;/'
mutant "no reader: no MV_EPIPE"                  exec/stream.c 's/if (!p->readers) { mv_permit(); return done ? (int32_t)done : MV_EPIPE; }/(void)0;/'
mutant "poll: no wait"                           exec/stream.c 's/if (count || timeout_us == 0 ||/if (1 ||/'
mutant "the child adopts nothing"                exec/proc.c 's/if (b->sside\[i\]) { mv_err_t r = __mv_stream_adopt/if (0) { mv_err_t r = __mv_stream_adopt/'
mutant "the child's end not counted"             exec/stream.c 's/^\t\tif (side == S_READ) p->readers++; else p->writers++;/\t\t(void)0;/'
mutant "no MV_POLL_HUP for a reader"              exec/stream.c 's/if (!p->writers) r |= MV_POLL_HUP;/(void)0;/'
mutant "the ring of the maker's task"           exec/stream.c 's/mv_alloc(RING, MV_MEM_SHARED)/mv_alloc(RING, 0)/'
mutant "a pipe's end passed as a file"           exec/proc.c 's/if (mystr >> src \& 1) {            \/\* a pipe/if (0) {            \/* a pipe/'
mutant "seek on a pipe goes to fs"               exec/fd.c 's/if (is_str(fd)) return MV_ESPIPE;/(void)0;/'
mutant "dup2 onto an end leaves it open"         dos/dos.c 's/^\t\t__mv_stream_close(to);$/\t\t(void)0;/'
echo "o5pipe: $n mutations of the pipes caught"
