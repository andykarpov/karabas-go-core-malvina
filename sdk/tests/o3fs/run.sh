#!/bin/bash
# О3 o3fs: dos's files through the fs task in the emulator (a fresh copy of the FAT image as BLK), then
# the same test against broken os/dos / exec / kernel sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O3=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx [$2 = more emulator options]: exactly one "O3FS END 0 WRONG", the kernel halts, nothing lost, no panic; the image still clean
	cp "$O3/disk.img" "$T/disk.img"
	timeout 120 "$EMU" --load "$1" --disk "$T/disk.img" $2 --frames 1200 --quiet --debug-fifo 8 > "$O3/run_out.txt" 2>&1 || true
	local o=$O3/run_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:' "$o" && [ "$(grep -c '^O3FS END' "$o")" = 1 ] \
		&& grep -qx 'O3FS END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" && fsck.fat -n "$T/disk.img" > /dev/null 2>&1 \
		&& host_sees "$T/disk.img"
}
host_sees() {   # what the machine wrote, read on the host (mtools)
	local img=$1
	MTOOLS_SKIP_CHECK=1 mcopy -n -i "$img" ::keep.bin "$T/keep.bin" 2>/dev/null || return 1
	python3 -c "
import sys
x = 1; b = bytearray()
for i in range(50000):
    x = (x * 1103515245 + 12345) & 0xFFFFFFFF; b.append((x >> 16) & 0xFF)
sys.exit(0 if open(sys.argv[1], 'rb').read() == bytes(b[1:]) else 1)" "$T/keep.bin" || return 1
	[ "$(MTOOLS_SKIP_CHECK=1 mtype -i "$img" '::Новый файл.txt' 2>/dev/null)" = "новый" ] || return 1
	! MTOOLS_SKIP_CHECK=1 mdir -b -i "$img" ::renamed.txt > /dev/null 2>&1 || return 1
	# utime 2020-01-02 03:04:06 UTC in the zone +3 h: FAT holds 06:04
	MTOOLS_SKIP_CHECK=1 mdir -i "$img" ::tz.txt 2>/dev/null | grep -q '2020-01-02 *6:04'
}

# BLK in the two-disk mode of the firmware (О3.6, no SD2 card): the service sector, the 100 ms look at it
passes "$O3/o3fs.mvx" "--sd2 none" || { grep -v ' ok$' "$O3/run_out.txt"; echo "o3fs: FAILED in the two-disk mode"; exit 1; }
grep -c ' ok$' "$O3/run_out.txt" | sed 's/^/o3fs: /; s/$/ checks ok in the two-disk mode/'
grep '^cost: open' "$O3/run_out.txt" | sed 's/^/o3fs: two disks: /'
passes "$O3/o3fs.mvx" || { grep -v ' ok$' "$O3/run_out.txt"; echo "o3fs: FAILED"; exit 1; }
grep -c ' ok$' "$O3/run_out.txt" | sed 's/^/o3fs: /; s/$/ checks ok/'
grep '^cost: open' "$O3/run_out.txt" | sed 's/^/o3fs: one disk:  /'

n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	case "$2" in exec/exec.c) obj=exec_c.o ;; exec/stubs.S) obj=exec_s.o ;; *) obj=${base%.*}.o ;; esac
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o3fs: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o3fs: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o3fs: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "files of an ended process stay open"  dos/fs.c 's/if (fde\[i\].proc \&\& !__mv_alive(fde\[i\].proc)) drop_fd/if (0) drop_fd/'
mutant "descriptors not per process"          dos/fs.c 's/int i = fdix\[proc \& 0xFF\]\[fd\];/int i = fdix[0][fd];/; s/fdix\[proc \& 0xFF\]\[fd\] = /fdix[0][fd] = /; s/if (i \&\& fde\[i - 1\].proc == proc \&\& /if (i \&\& fde[i - 1].proc \&\& /'
mutant "BLK done before its interrupt"        dos/fs.c 's/while (BLK_STATUS \& 1) /if (0) /'
mutant "a read past 4 KB stops"               dos/fs.c 's/if (got < want) break;/break;/'
mutant "no pointer check"                     dos/fs.c 's/static int in_ram(const void \*p, uint32_t n) { return/static int in_ram(const void *p, uint32_t n) { return 1 || /'
mutant "the BLK interrupt signals nobody"     kernel/drv.c 's/if (t) k_signal_task(t, K_PUB->blk_mask);/(void)t;/'
mutant "a program from a volume not freed"    exec/proc.c 's/if (b->file) { mv_free(b->file); b->file = 0; }/(void)0;/'
mutant "fs copies to a dead caller"           dos/fs.c 's/int ok = __mv_alive(t);\n\tif (ok) memcpy/XX/; /^static int to_caller/,/^}/ s/\tint ok = __mv_alive(t);/\tint ok = 1;/'
mutant "a system task can be killed"          kernel/task.c 's/if (t->flags \& K_TF_SYSTEM) return MV_EPERM;//'
mutant "a closed slot never used again"       dos/fs.c 's/^\t\tif (!fde\[i\].proc) {$/\t\tif (!fde[i].proc \&\& !fde[i].fd) {/'
mutant "a directory left open by a dead process"  dos/fs.c 's/if (o->kind == O_DIR \&\& !o->stale) { f_closedir(o->d); mv_free(o->d); }/if (o->kind == O_DIR \&\& !o->stale) f_closedir(o->d);/'
mutant "rewinddir does nothing"               dos/fs.c 's/if (o->kind == O_DIR) res = fr_err(f_rewinddir(o->d));/if (o->kind == O_DIR) res = 0;/'
mutant "an odd address straight to BLK"       dos/fs.c 's/if (!((uint32_t)buff \& 1)) return blk_io(2/if (1) return blk_io(2/'
mutant "a name does not see open writes"      dos/fs.c 's/^\t\t\t\tsync_all();             \/\* a name sees/\t\t\t\t(void)0; \/* a name sees/'
mutant "O_APPEND ignored"                     dos/fs.c 's/if (o->append) f_lseek/if (0) f_lseek/'
mutant "rename does not replace"              dos/fs.c 's/FRESULT u = f_unlink(path2);/FRESULT u = FR_OK;/'
mutant "rename: the target goes before the source is checked" dos/fs.c 's/if (r != FR_EXIST) return fr_err(r);/if (r != FR_EXIST \&\& r != FR_LOCKED) return fr_err(r);/'
mutant "rename: a directory into its own subtree" dos/fs.c 's/if (c == cl) return 1;/(void)c;/'
mutant "a dead writer's file not closed"      dos/fs.c 's/if (o->kind == O_FILE \&\& !o->stale) { f_close(o->f); mv_free(o->f); }/if (o->kind == O_FILE \&\& !o->stale) mv_free(o->f);/'
mutant "write access not checked"             dos/fs.c 's/else if (o \&\& ((wr_op \&\& !o->wr) ||/else if (o \&\& ((0) ||/'
mutant "the sector cache never hits"          dos/fs.c 's/int i = cache_find(lba);$/int i = -1;/'
mutant "a write does not refresh the cache"   dos/fs.c 's/if (r == RES_OK) memcpy(cache_data\[i\], buff + 512 \* k, 512);/if (r == RES_OK) (void)0;/'
mutant "a child's console mask not set"       exec/proc.c 's/__mv_con_set(me0, b->con);/(void)me0;/'
mutant "inherit ignores the parent's files"   dos/fs.c 's/if (!pe) continue;/continue;/'
mutant "a file gets a console number"         dos/fs.c 's/((c >> fd \& 1) || fd_of(proc, fd))/(fd_of(proc, fd))/'
mutant "relative paths from /, not the cwd"   dos/fs.c 's/norm_path(cwd_get(cur_proc), tmp, norm)/norm_path("\/", tmp, norm)/'
mutant ".. does not go up"                    dos/fs.c 's/\t\t\tif (o) o--;/\t\t\t(void)0;/'
mutant "a child's directory not set"          dos/fs.c 's/return r < 0 ? r : cwd_put(proc, norm);/return r < 0 ? r : 0;/'
mutant "mv_exec takes a closed descriptor"    exec/proc.c 's/else if (e.fd\[i\] != -1) return r == MV_ENOSYS ? MV_EBADF : r;/else if (0) return r;/'
mutant "closing the console not recorded"     exec/fd.c 's/__mv_con_set(p, __mv_con_of(p) \& ~(1u << fd));/(void)p;/'
mutant "the child does not inherit"           exec/proc.c 's/int32_t r = __mv_fs_inherit(b->map, b->cwd);/int32_t r = 0;/'
mutant "fs never looks for dead owners"       dos/fs.c 's/if (e == reaped_at) return;/return;/'
mutant "the kernel does not count ended tasks"  kernel/task.c 's/^\tK_PUB->ended++;$/\t(void)0;/'
mutant "fd_of: no owner check"                 dos/fs.c 's/if (i \&\& fde\[i - 1\].proc == proc \&\& fde\[i - 1\].fd == fd) return/if (i) return/'
mutant "dup2 leaves the old one open"           dos/fs.c 's/if (old) drop_fd(old);  \/\*/(void)old; \/\*/'
mutant "dup of the console is no console"       dos/fs.c 's/if (console) con |= 1u << to;/(void)0;/'
mutant "dup: the lowest number not taken"       dos/fs.c 's/for (to = 0; to < FD_MAX \&\& /for (to = 3; to < FD_MAX \&\& /'
mutant "detach leaves a zombie"               kernel/task.c 's/^\tt->pproc = 0;\n//; /^static int32_t c_detach/,/^}/ s/^\tt->pproc = 0;/\t(void)0;/'
mutant "a detached child can be waited for"   exec/proc.c 's/if (procs\[t \& 0xFF\].id == t) procs\[t \& 0xFF\].pproc = 0;/(void)0;/'
mutant "getenv ignores what setenv set"       exec/proc.c 's/if (envs\[p \& 0xFF\].proc == p \&\& envs\[p \& 0xFF\].env) return/if (0) return/'
mutant "setenv keeps the replaced string"     exec/proc.c 's/if (gone \&\& !(b \&\& gone >= (const char \*)b \&\& gone < b->end)) mv_free((void \*)gone);/(void)gone;/'
mutant "a child gets the envp of its block"   exec/proc.c 's/const char \*const \*envp = e.envp ? e.envp : env_of(self);/const char *const *envp = e.envp ? e.envp : none;/'
mutant "PATH: no .mvx tried"                  exec/proc.c 's/if ((r == MV_ENOENT || r == MV_ENOTDIR || r == MV_EISDIR) \&\& !ext) {/if (0) {/'
mutant "PATH: the first directory only"       exec/proc.c 's/while (cand \&\& \*pp \&\& r == MV_ENOENT) {/while (cand \&\& *pp \&\& r == MV_ENOENT \&\& pp == mv_getenv("PATH")) {/'
mutant "FAT times: no zone on reading"        dos/fs.c 's/return local - tz_at(local - tz_at(local));/return local;/'
mutant "FAT times: no zone on writing"        dos/fs.c 's/^\tt += tz_at(t);/\t(void)0;/'
mutant "PATH: a directory stops the search"   exec/proc.c 's/if (r == MV_ENOTDIR || r == MV_EISDIR) r = MV_ENOENT;/if (r == MV_ENOTDIR) r = MV_ENOENT;/'
mutant "/ram: VRAM_BANK not set"              dos/fs.c 's/^\t\tVID_VRAM_BANK = (uint16_t)(a >> 22);/\t\t(void)0;/'
mutant "/ram: not in one bank"                dos/fs.c 's/mv_vram_alloc(RAM_BYTES, MV_VRAM_SURFACE)/mv_vram_alloc(RAM_BYTES, 0)/'
mutant "/ram: info takes the memory"          dos/fs.c 's/if (d != RAMV) media_poll();/if (d != RAMV) media_poll(); else ram_ready();/'
mutant "/ram: a stat of it takes the memory"  dos/fs.c 's/if (d == RAMV \&\& (\*p || !bare_stat))/if (d == RAMV)/'
mutant "init not of the system" kernel/task.c 's/	if (init > 0) k_find(init)->flags |= K_TF_SYSTEM;/	(void)init;/'
mutant "mv_task_info: no system flag" kernel/task.c 's/in.flags = (t->flags \& K_TF_SYSTEM) ? MV_TASK_F_SYSTEM : 0;/in.flags = 0;/'
mutant "OS-API 74: a relative path kept" exec/proc.c 's/^\t\t\t\tpath = cand;$/\t\t\t\t(void)0;/'
mutant "OS-API 74: the name lost" exec/proc.c 's/for (uint32_t i = b + 1; i <= nl; i++) cand\[k++\] = path\[i\];/cand[k] = 0;/'
echo "o3fs: $n mutations of dos / exec / the kernel caught"
