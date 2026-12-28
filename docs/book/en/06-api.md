# API reference

Here are all the functions of the OS libraries, by library and group. The signatures come from the files
`sdk/os/lib/<name>.def` the OS itself is built from; the book's check makes sure no function is missing and no
signature drifts. Structures and constants are described in the headers `sdk/os/include/os/<name>_types.h`; a
program includes the library's header — `exec.h`, `dos.h`, `gfx.h`, `wm.h`, `ui.h`, `snd.h`, `locale.h`, `net.h`,
`tls.h` — which the SDK makes.

## Common rules

- **Results.** `>= 0` is success (a value or 0), `< 0` an error `MV_E*`. The error codes are minus picolibc's
  `errno`, so `MV_ENOENT` = `-ENOENT`. Functions that give a pointer give NULL on an error; where the description says "NULL and `errno`", `errno` tells why.
- **Timeouts** — `timeout_us` in microseconds; `MV_FOREVER` means no limit. A wait broken by Ctrl+C ends with
  `MV_EINTR`.
- **Time.** Since the machine started: microseconds (`uint64_t`); by the clock: seconds since 1970-01-01 UTC
  (`int64_t`).
- **Strings** are UTF-8 with a zero at the end; sizes are in bytes unless the name says otherwise.
- **Structures.** An extensible structure starts with `uint32_t size`, which the program sets: `s.size = sizeof s`.
  Structures are passed only by pointer.
- **Owners.** Everything a function gave out (memory, a window, a stream, a port, a socket) belongs to a task or a
  process and is freed when that ends.

| error | means |
|---|---|
| `MV_EPERM`, `MV_EACCES` | not allowed: not the owner, a system object, read only |
| `MV_ENOENT`, `MV_ESRCH` | no such file or name; no such task |
| `MV_EINVAL`, `MV_EBADF`, `MV_EFAULT` | a bad argument, descriptor or pointer |
| `MV_ENOMEM`, `MV_ENOSPC` | no memory; no space on the volume |
| `MV_EBUSY`, `MV_EAGAIN` | in use (a layer, a sprite, a volume); nothing ready (`MV_O_NONBLOCK`) |
| `MV_EINTR`, `MV_ETIMEDOUT` | the wait was broken; the time ran out |
| `MV_EIO`, `MV_ENOMEDIUM`, `MV_ESTALE` | a device error; no card; the medium was changed under an open file |
| `MV_ENOSYS`, `MV_ENODEV` | not in this OS version or the service is not running; no such module on the board |
| `MV_ENOEXEC`, `MV_ELIBBAD` | not an MVX2 program; a library it needs is missing or too old |
| `MV_ENETDOWN`, `MV_EHOSTUNREACH`, `MV_ECONNREFUSED`, `MV_ECONNRESET` | no network; unreachable; refused; the link broke |
| `MV_EPROTO` | TLS failed: `mv_tls_info` tells why |

## exec — tasks, memory, signals

Library 1: everything about tasks, waiting and memory. The slots that need the kernel enter it themselves; a
program never uses `TRAP`. Signals 0–15 are the system's (`MV_SIG_BREAK` is Ctrl+C, `MV_SIG_CHILD`,
`MV_SIG_TIMER`, `MV_SIG_WINDOW`, `MV_SIG_IO`), 16–31 are the task's own.

<!-- api: exec -->

**The system**

`void mv_os_info(struct mv_os_info *info)`
:   About the system: name, version and build, the CPU clock, boot flags; fills `info->size` bytes.

**Tasks**

`mv_tid_t mv_task_spawn(const struct mv_spawn *sp)`
:   A new task (thread) of this process: entry, argument, stack, priority. The answer is the task id or `MV_ENOMEM`.

`mv_tid_t mv_task_self(void)`
:   The calling task's id.

`void mv_task_exit(int32_t code)`
:   Ends the calling task with a code; does not return. The process's first task ends the whole process.

`mv_err_t mv_task_wait(mv_tid_t t, int32_t *code, uint32_t timeout_us)`
:   Waits for a task of its own process to end and gives its code; `MV_ETIMEDOUT`.

`mv_err_t mv_task_kill(mv_tid_t id)`
:   Stops a task, and a process all of it; system tasks cannot be stopped (`MV_EPERM`).

`mv_err_t mv_task_info(mv_tid_t id, struct mv_task_info *info)`
:   About a task: name, process, state, priority, stack size and how much is used, CPU time, its SRAM and video memory, exit code and crash address; `id` 0 is the caller.

`int32_t mv_task_list(uint32_t *ids, uint32_t max)`
:   The ids of all tasks into `ids` (up to `max`); the answer is how many there are.

`mv_err_t mv_task_priority(mv_tid_t t, int32_t priority)`
:   A task's new priority.

**Scheduling and time**

`void mv_yield(void)`
:   Gives the CPU to tasks of the same priority.

`mv_err_t mv_sleep_us(uint32_t us)`
:   Sleeps `us` microseconds; `MV_EINTR` when `MV_SIG_BREAK` (Ctrl+C) came.

`uint64_t mv_time_us(void)`
:   Microseconds since the machine started.

`void mv_forbid(void)`
:   Forbids task switches until `mv_permit` (nested); interrupts go on. For short spots only.

`void mv_permit(void)`
:   Undoes one `mv_forbid`.

**Signals**

`int32_t mv_signal_alloc(void)`
:   A free signal bit 16–31 of the calling task, or `MV_EBUSY`.

`void mv_signal_free(int32_t bit)`
:   Gives a signal bit back.

`mv_err_t mv_signal(mv_tid_t t, uint32_t mask)`
:   Sends signals `mask` to a task; also from a driver's interrupt handler. `MV_ESRCH`: no such task.

`uint32_t mv_wait(uint32_t mask, uint32_t timeout_us)`
:   Waits for any of the signals `mask` at most `timeout_us` (`MV_FOREVER`: no limit). The answer is the bits that came (they are cleared), 0 the time ran out.

`uint32_t mv_signal_check(uint32_t mask)`
:   The same without waiting: which of the signals `mask` have come (clears them).

**Message ports**

`mv_port_t *mv_port_create(const char *name)`
:   A port: a message queue and its owner's signal bit. `name` NULL: private, else a unique public name.

`void mv_port_delete(mv_port_t *p)`
:   Deletes a port; messages still in it go to their reply ports.

`mv_port_t *mv_port_find(const char *name)`
:   A public port by name, or NULL; call it inside `mv_forbid` / `mv_permit` if the port may go away.

`uint32_t mv_port_signal(mv_port_t *p)`
:   The port's signal mask, to `mv_wait` for together with others.

`void mv_msg_put(mv_port_t *p, struct mv_msg *m)`
:   Puts a message into a port and wakes its owner; does not wait. The message's memory stays the sender's.

`struct mv_msg *mv_msg_get(mv_port_t *p)`
:   Takes a message from a port, NULL: empty.

`void mv_msg_reply(struct mv_msg *m)`
:   Sends a message back to its reply port.

`struct mv_msg *mv_msg_wait(mv_port_t *p, uint32_t timeout_us)`
:   Waits for a message in a port; NULL: the time ran out or Ctrl+C came.

**Semaphores**

`mv_sem_t *mv_sem_create(void)`
:   A semaphore: a recursive lock with an owner; waiting tasks queue by priority.

`void mv_sem_delete(mv_sem_t *s)`
:   Deletes a semaphore.

`mv_err_t mv_sem_obtain(mv_sem_t *s, uint32_t timeout_us)`
:   Takes a semaphore, waiting at most `timeout_us`; `MV_ETIMEDOUT`.

`mv_err_t mv_sem_try(mv_sem_t *s)`
:   Takes a semaphore without waiting; `MV_EBUSY` if another task holds it.

`void mv_sem_release(mv_sem_t *s)`
:   Releases a semaphore.

**Memory**

`void *mv_alloc(uint32_t size, uint32_t flags)`
:   An SRAM block; flags `MV_MEM_*`: zeroed, the system's, 16-byte aligned, owned by the process. The owner is the calling task. NULL: no memory.

`void mv_free(void *p)`
:   Frees a block; NULL is fine.

`void *mv_realloc(void *p, uint32_t size)`
:   Resizes a block, keeping its contents.

`mv_err_t mv_mem_give(void *p, mv_tid_t to)`
:   Hands a block over to another task (a message's data, say); `to` 0: to the system.

`void mv_mem_info(struct mv_mem_info *info)`
:   About memory: total, free, the largest piece — SRAM and video memory.

`uint32_t mv_vram_alloc(uint32_t size, uint32_t flags)`
:   A piece of video memory (a byte address 0…1FFFFFF): `MV_VRAM_SURFACE`, `MV_VRAM_SHARED` (the system's, for good), `MV_VRAM_PROCESS`. `0xFFFFFFFF`: no memory.

`void mv_vram_free(uint32_t addr)`
:   Frees a piece of video memory.

**Libraries on demand**

`mv_lib_t *mv_lib_open(const char *name, uint32_t slots)`
:   Opens the library `<name>.lib` (loading it if needed) with at least `slots` slots; NULL: none or too old.

`void *mv_lib_slot(mv_lib_t *l, uint32_t slot)`
:   The address of the function in a slot of an open library.

`void mv_lib_close(mv_lib_t *l)`
:   Closes a library; one no longer needed is unloaded.

**Timers**

`int32_t mv_timer_start(uint32_t us, uint32_t repeat_us, uint32_t mask)`
:   A timer: after `us` it sends the task `MV_SIG_TIMER` (or `mask`), and with `repeat_us` it repeats. The answer is the timer's id.

`void mv_timer_stop(int32_t id)`
:   Stops a timer.

**libc support**

`int32_t *__mv_errno(void)`
:   The address of the calling task's `errno` (libc uses it; programs just write `errno`).

**The clock**

`int64_t mv_clock(void)`
:   The machine's clock: seconds since 1970, UTC.

`mv_err_t mv_clock_set(int64_t t)`
:   Sets the machine's clock, and the board's with it; years 2000–2099, else `MV_EINVAL`.

**Processes**

`void mv_proc_exit(int32_t code)`
:   Ends the whole process with this code (that is libc's `exit()`); does not return.

`void **__mv_proc_libc(void)`
:   The address of the pointer to the process's libc state (for libc; NULL until libc sets it).

`int32_t mv_proc_path(mv_tid_t p, char *buf, uint32_t n)`
:   The full path of a running program's file, and its length; `MV_ESRCH`: not a process, `MV_EINVAL`: does not fit.

`uint32_t mv_entropy(void *buf, uint32_t n)`
:   Up to 32 bytes of raw entropy (interrupt times) to seed a generator; the answer is how many interrupts went into it. Not uniform: hash it.

`mv_err_t mv_proc_cpu(mv_tid_t p, uint64_t *us)`
:   The CPU time of a process with all its tasks, ended ones too, in microseconds; `p` 0: its own.

`mv_err_t mv_hw_info(struct mv_hw_info *i)`
:   The board and its core: `features` is what there is (`MV_HW_JOY`, `MV_HW_MIDI`, `MV_HW_SER`, `MV_HW_MATRIX`, `MV_HW_BTN`, `MV_HW_RELOAD`, `MV_HW_PC`; 0 on an old core), `board`: 1 Karabas Go, 2 Mini, 3 Mini G, 0 not known, `build`: the core's build number.

The example is the `ps` command: the tasks, their memory and CPU time (`mv_task_list`, `mv_task_info`). `outs`,
`outf` and `cmd_opts` come from `cmd.h`, the shell commands' shared helpers, not from the API.

<!-- file: sdk/apps/cmd/ps.c -->
```c
/* ps [-t]: the processes - id, memory (SRAM of all its tasks), time on the CPU, the number of tasks, the
 * name (correction 58); -t: every task - its id, its process, state, priority, stack used / size, name */
#include <string.h>
#include "cmd.h"
#include "exec.h"

#define MAXT 128
static struct mv_task_info inf[MAXT];

static const char *state(int s)
{
	return s == MV_TASK_RUNNING ? "run" : s == MV_TASK_READY ? "ready" : s == MV_TASK_WAITING ? "wait" : "done";
}

int main(int argc, char **argv)
{
	cmd_name = "ps";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "t", "ps [-t]", on, val);
	if (i != argc) cmd_usage("ps [-t]");
	uint32_t ids[MAXT];
	int32_t n = mv_task_list(ids, MAXT), k = 0;
	if (n > MAXT) n = MAXT;
	for (int32_t j = 0; j < n; j++) {
		memset(&inf[k], 0, sizeof inf[k]);
		inf[k].size = sizeof inf[k];
		if (mv_task_info((mv_tid_t)ids[j], &inf[k]) == 0 && inf[k].state != MV_TASK_DONE) k++;
	}
	if (on['t']) {
		outs("  TID   PID STATE PRI  STACK USED / SIZE  NAME\n");
		for (int j = 0; j < k; j++)
			outf("%5ld %5ld %-5s %3d %10lu / %-6lu %s\n", (long)inf[j].id, (long)inf[j].process, state(inf[j].state),
				inf[j].priority, (unsigned long)inf[j].stack_used, (unsigned long)inf[j].stack_size, inf[j].name);
	} else {
		outs("  PID  MEM KB    CPU s  TASKS  NAME\n");
		for (int j = 0; j < k; j++) {
			if (inf[j].id != inf[j].process) continue;
			uint64_t mem = 0, cpu = 0;
			int tasks = 0;
			for (int m = 0; m < k; m++)
				if (inf[m].process == inf[j].id) { mem += inf[m].mem_bytes; cpu += inf[m].cpu_us; tasks++; }
			uint32_t ms = (uint32_t)(cpu / 1000);
			outf("%5ld %7lu %5lu.%02lu %6d  %s\n", (long)inf[j].id, (unsigned long)((mem + 1023) / 1024),
				(unsigned long)(ms / 1000), (unsigned long)(ms % 1000 / 10), tasks, inf[j].name);
		}
	}
	out_flush();
	return 0;
}
```

## dos — files, volumes, processes

Library 2. Descriptors belong to the process; 0, 1, 2 are `stdin`, `stdout`, `stderr`. A program usually calls
libc (`open`, `read`, `printf`), and libc calls these; directly they are needed for volumes, watching folders,
starting programs and terminals.

<!-- api: dos -->

**Files**

`int32_t mv_open(const char *path, uint32_t flags, uint32_t mode)`
:   Opens a file; flags `MV_O_*` as in POSIX (`MV_O_RDONLY`, `MV_O_CREAT`…). The answer is a descriptor or `MV_E*`.

`mv_err_t mv_close(int32_t fd)`
:   Closes a descriptor.

`int32_t mv_read(int32_t fd, void *buf, uint32_t n)`
:   Reads up to `n` bytes; the answer is how many were read, 0 the end of the file.

`int32_t mv_write(int32_t fd, const void *buf, uint32_t n)`
:   Writes `n` bytes; the answer is how many were written.

`mv_err_t mv_seek(int32_t fd, int64_t offset, int32_t whence, int64_t *pos)`
:   A new position (`MV_SEEK_SET`, `_CUR`, `_END`); the result goes to `pos` unless NULL. A pipe or a terminal: `MV_ESPIPE`.

`mv_err_t mv_fstat(int32_t fd, struct mv_stat *st)`
:   About an open file: size, time, attributes, type.

`mv_err_t mv_ftruncate(int32_t fd, uint64_t bytes)`
:   Changes the length of an open file.

`mv_err_t mv_fsync(int32_t fd)`
:   Writes the file's data out to the medium.

`int32_t mv_dup(int32_t fd)`
:   A copy of a descriptor, the lowest free number.

`int32_t mv_dup2(int32_t fd, int32_t to)`
:   A copy of a descriptor numbered `to` (the old `to` is closed).

`int32_t mv_fcntl(int32_t fd, int32_t cmd, int32_t arg)`
:   A descriptor's flags: `F_GETFL` / `F_SETFL` (`MV_O_NONBLOCK`), `F_GETFD` / `F_SETFD`.

`mv_err_t mv_ioctl(int32_t fd, uint32_t cmd, void *arg)`
:   A command to a device; terminals go through `mv_tty_*`.

`int32_t mv_poll(struct mv_pollfd *fds, uint32_t n, uint32_t timeout_us)`
:   Waits until some of several descriptors (files, pipes, terminals, sockets) are ready; the answer is how many, 0 the time ran out.

**Names**

`mv_err_t mv_stat(const char *path, struct mv_stat *st)`
:   About a file or folder by its path.

`mv_err_t mv_unlink(const char *path)`
:   Deletes a file.

`mv_err_t mv_rename(const char *from, const char *to)`
:   Renames or moves within a volume; an existing file is replaced. Across volumes: `MV_EXDEV`.

`mv_err_t mv_mkdir(const char *path, uint32_t mode)`
:   Makes a folder.

`mv_err_t mv_rmdir(const char *path)`
:   Deletes an empty folder (`MV_ENOTEMPTY`).

`mv_err_t mv_chdir(const char *path)`
:   The process's current folder.

`int32_t mv_getcwd(char *buf, uint32_t size)`
:   The current folder into `buf`; the answer is its length, `MV_ERANGE` it does not fit.

`mv_err_t mv_utime(const char *path, int64_t mtime)`
:   A file's modification time (seconds since 1970).

`mv_err_t mv_chattr(const char *path, uint32_t set, uint32_t clear)`
:   FAT attributes: turn on `set`, turn off `clear`.

**Folders**

`int32_t mv_opendir(const char *path)`
:   Opens a folder for reading; the answer is a descriptor.

`mv_err_t mv_readdir(int32_t dd, struct mv_dirent *e)`
:   The folder's next entry; `MV_ENOENT` at the end.

`mv_err_t mv_rewinddir(int32_t dd)`
:   Back to the first entry.

**Volumes**

`int32_t mv_volumes(uint32_t *ids, uint32_t max)`
:   The volume ids (1 `/disk`, 2 `/sd2`, 3 `/ram`), with a medium or not; the answer is how many.

`mv_err_t mv_volume_info(uint32_t id, struct mv_volume *v)`
:   About a volume: mount point, label, file system, size and free space, flags, the media change counter.

`mv_err_t mv_volume_watch(mv_port_t *p, uint32_t type)`
:   A subscription: a message of type `type` to port `p` at every media change; `p` NULL: unsubscribe.

**Processes**

`int32_t mv_exec(const struct mv_exec *e)`
:   Starts a program: path, arguments, environment, folder, descriptors 0–2, flags (`MV_EXEC_DETACH`…), priority. The answer is the new process's id or the error of its loading.

`mv_err_t mv_proc_wait(mv_tid_t id, int32_t *code, uint32_t timeout_us)`
:   Waits for a child process to end (`id` −1: any) and gives its code; the answer is the process's id.

`const char *mv_getenv(const char *name)`
:   The value of an environment variable of the process, or NULL.

`mv_err_t mv_setenv(const char *name, const char *value)`
:   Sets an environment variable; `value` NULL removes it.

`int32_t mv_proc_args(const char *const **argv)`
:   The process's arguments (`argv`); the answer is `argc`. The program's startup code needs it.

**Pipes and terminals**

`mv_err_t mv_pipe(int32_t fd[2])`
:   A pipe: `fd[0]` reads, `fd[1]` writes; a 4 KB buffer.

`mv_err_t mv_pty_open(int32_t *master, int32_t *slave)`
:   A pseudo-terminal: the terminal program holds `master`, `slave` goes to the shell.

`mv_err_t mv_tty_get(int32_t fd, struct mv_tty *t)`
:   A terminal's settings: mode `MV_TTY_*` (line, echo), the size in characters, the foreground process.

`mv_err_t mv_tty_set(int32_t fd, const struct mv_tty *t)`
:   Changes a terminal's settings.

`int32_t mv_isatty(int32_t fd)`
:   1: the descriptor is a terminal, 0: it is not.

**The environment, watching a folder**

`const char *const *mv_environ(void)`
:   The process's whole environment, a NULL-ended list of `"NAME=value"`, read only; good until the next `mv_setenv`.

`mv_err_t mv_dir_watch(mv_port_t *p, uint32_t type, const char *dir)`
:   A subscription to the changes in folder `dir` (a file made, written, deleted, renamed): a message of type `type` to port `p`. One folder a port, at most 16 subscriptions (`MV_EBUSY`); a process does not get its own changes. `dir` NULL: unsubscribe.

**A program instead of the system**

`mv_err_t mv_boot(const char *path)`
:   Starts a program for the bare machine (MVX1) instead of Malvina, just as the boot ROM would. The files all programs have open for writing are saved to the disk, the system stops, the call does not return. An error (`MV_ENOEXEC`: not MVX1 or a wrong header, `MV_ENOMEM`, `MV_EIO` and others): nothing has changed. What the programs have not yet written to their files is lost.

`mv_err_t mv_core_reload(void)`
:   Loads the Malvina core from the card again: the files all programs have open for writing are saved, the machine starts anew. Does not return; `MV_ENOSYS`: the core cannot do it.

`mv_err_t mv_shutdown(uint32_t how)`
:   The end of the work: the files all programs have open for writing are written to the disks, and the system stops. `MV_DOWN_OFF`: the screen "The power can be switched off", any key starts Malvina again; `MV_DOWN_RESTART`: a restart; `MV_DOWN_SAFE`: a restart in safe mode. The call does not return. If a file could not be written, an error comes back and the system goes on; with the flag `MV_DOWN_FORCE` it stops all the same. The programs are not told: `mv_close_all` (`wm`) first.

The USB port is the file `/dev/usb`. `mv_open("/dev/usb", MV_O_RDWR, 0)` opens the board's serial port: `mv_read`, `mv_write`, `mv_poll` and `MV_O_NONBLOCK` work as with a pipe. One opener has the port, a second one gets `MV_EBUSY`; an old core: `MV_ENODEV`. While it is open, the debug console, which writes to the same port, is silent, and its text of that time is lost.

The example is the `df` command: the volumes, their size and free space (`mv_volumes`, `mv_volume_info`).

<!-- file: sdk/apps/cmd/df.c -->
```c
/* df: the volumes - where, file system, size, used, free, use in per cent, label. Sizes: K, M, G (1024). */
#include <string.h>
#include "cmd.h"
#include "dos.h"

static void size(uint64_t b)
{
	static const char u[] = "KMGT";
	uint64_t k = (b + 1023) / 1024;
	int i = 0;
	while (k >= 10240 && i < 3) { k = (k + 512) / 1024; i++; }
	if (k >= 1024 && i < 3) {               /* 1.0 to 9.9 of the next unit */
		uint64_t t = (k * 10 + 512) / 1024;
		outf(" %5lu.%lu%c", (unsigned long)(t / 10), (unsigned long)(t % 10), u[i + 1]);
	} else outf(" %7lu%c", (unsigned long)k, u[i]);
}

int main(int argc, char **argv)
{
	cmd_name = "df";
	(void)argv;
	if (argc > 1) cmd_usage("df");
	uint32_t ids[16];
	int32_t n = mv_volumes(ids, 16);
	if (n > 16) n = 16;
	outs("VOLUME FS         SIZE     USED     FREE USE%  LABEL\n");
	for (int32_t i = 0; i < n; i++) {
		struct mv_volume v;
		memset(&v, 0, sizeof v);
		v.size = sizeof v;
		mv_err_t r = mv_volume_info(ids[i], &v);
		if (r < 0 || !v.total_bytes) {
			outf("%-6s %-6s        -        -        -    -  %s\n", v.mount[0] ? v.mount : "?", "-", r < 0 ? cmd_strerror((int)-r) : "no medium");
			continue;
		}
		uint64_t used = v.total_bytes - v.free_bytes;
		outf("%-6s %-6s", v.mount, v.fs[0] ? v.fs : "-");   /* /ram before its first use: no file system yet */
		size(v.total_bytes);
		size(used);
		size(v.free_bytes);
		outf(" %3lu%%  %s\n", (unsigned long)((used * 100 + v.total_bytes - 1) / v.total_bytes), v.label);
	}
	out_flush();
	return 0;
}
```

## gfx — surfaces, the blitter, fonts

Library 3. Coordinates are in pixels, signed; everything is clipped to the surface and its clip rectangle. A colour
`mv_color_t` is `0xAARRGGBB`. Blitter operations run without the CPU: `mv_sync` waits for them before the result
is shown.

<!-- api: gfx -->

**Surfaces**

`mv_surface_t *mv_surface_new(uint32_t w, uint32_t h, uint32_t format, uint32_t flags)`
:   A surface in video memory `w`×`h` in format `MV_FMT_*` (RGB565, CLUT8, ARGB4444, A4). NULL: no video memory.

`void mv_surface_free(mv_surface_t *s)`
:   Frees a surface this process made (a window's surface belongs to the server).

`mv_err_t mv_surface_info(mv_surface_t *s, struct mv_surface_info *info)`
:   Size, format, row stride, the address in video memory.

`void *mv_surface_lock(mv_surface_t *s)`
:   A CPU pointer to the top left pixel for drawing by hand; waits for the blitter. Keep it short.

`void mv_surface_unlock(mv_surface_t *s)`
:   Releases the pointer of `mv_surface_lock`.

`void mv_clip(mv_surface_t *s, const mv_rect_t *r)`
:   The surface's clip rectangle; NULL: all of it.

**The blitter**

`void mv_fill(mv_surface_t *s, const mv_rect_t *r, mv_color_t c)`
:   Fills a rectangle with a colour; with alpha below 255 it blends.

`void mv_gradient(mv_surface_t *s, const mv_rect_t *r, mv_color_t top, mv_color_t bottom)`
:   A vertical gradient from `top` to `bottom`, dithered.

`void mv_copy(mv_surface_t *dst, int32_t x, int32_t y, mv_surface_t *src, const mv_rect_t *from)`
:   Copies part of an RGB565 surface to the point `x`, `y` of another (or the same: overlap is fine).

`void mv_copy_key(mv_surface_t *dst, int32_t x, int32_t y, mv_surface_t *src, const mv_rect_t *from, uint32_t key)`
:   The same, skipping the pixels of colour `key`.

`void mv_blend(mv_surface_t *dst, int32_t x, int32_t y, mv_surface_t *src, const mv_rect_t *from)`
:   Lays an ARGB4444 source over by its transparency.

`void mv_mask(mv_surface_t *dst, int32_t x, int32_t y, mv_surface_t *src, const mv_rect_t *from, mv_color_t c)`
:   Paints colour `c` through an A4 mask (that is how antialiased text is drawn).

`void mv_sync(void)`
:   Waits until the blitter has done everything this task started.

**CPU drawing**

`void mv_line(mv_surface_t *s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, mv_color_t c)`
:   A 1-pixel line.

`void mv_frame(mv_surface_t *s, const mv_rect_t *r, mv_color_t c)`
:   A 1-pixel frame along a rectangle's edge.

`void mv_plot(mv_surface_t *s, int32_t x, int32_t y, mv_color_t c)`
:   One pixel.

`mv_err_t mv_put(mv_surface_t *dst, int32_t x, int32_t y, const void *pixels, uint32_t w, uint32_t h, uint32_t stride, uint32_t format)`
:   Puts a picture from SRAM into a surface (converting the format).

`mv_err_t mv_get(mv_surface_t *src, const mv_rect_t *r, void *pixels, uint32_t stride)`
:   Copies part of a surface into SRAM, in its format.

**Fonts**

`mv_font_t *mv_font_open(const char *name, uint32_t px, uint32_t flags)`
:   A font from `/System/Fonts` by name, size and flags (`MV_FONT_BOLD`); NULL for the name: the system's. The nearest size is taken.

`void mv_font_close(mv_font_t *f)`
:   Closes a font (its glyphs stay in the shared cache).

`void mv_font_metrics(mv_font_t *f, struct mv_font_metrics *m)`
:   Ascent and descent, line height, the widest glyph's width, the size and style opened.

`int32_t mv_text(mv_surface_t *s, mv_font_t *f, int32_t x, int32_t y, const char *utf8, int32_t bytes, mv_color_t c)`
:   Writes a UTF-8 string (`bytes` −1: up to the zero), `y` is the baseline; the answer is the width written.

`int32_t mv_text_width(mv_font_t *f, const char *utf8, int32_t bytes)`
:   A string's width in pixels.

`int32_t mv_text_fit(mv_font_t *f, const char *utf8, int32_t bytes, int32_t width)`
:   How many bytes of whole characters fit into `width`.

**Pictures**

`mv_surface_t *mv_image_load(const char *path, uint32_t format)`
:   Reads BMP, PNG or JPEG into a new surface of format `format`; over 2047 pixels it is reduced. NULL and `errno`.

`mv_err_t mv_image_save(mv_surface_t *s, const char *path)`
:   Writes a surface to PNG (RGB565 → RGB, ARGB4444 → RGBA); a failed save leaves no file.

`mv_err_t mv_image_info(const char *path, struct mv_image_info *info)`
:   A picture's kind and size from its header, without reading it.

`mv_surface_t *mv_image_load_ex(const struct mv_image_load *how)`
:   Reading reduced to `max_w`×`max_h`, with a callback after every band of rows (for a progress bar).

## wm — windows and events

Library 4. A window belongs to the process that opened it. A program draws into the window's surface and calls
`mv_win_update`; the events of all its windows come into one queue of the task, and the signal `MV_SIG_WINDOW`
tells there is something (for `mv_wait` with other bits).

<!-- api: wm -->

**Windows**

`mv_win_t *mv_win_open(const struct mv_win_new *n)`
:   Opens a window: title, place (`MV_WIN_CENTER`: centred), content size, flags `MV_WIN_*`, format, transparency, minimum size. NULL and `errno`; `MV_EBUSY`: no free layer when one is needed. With the flag `MV_WIN_VISIBILITY` the window gets `MV_EV_VISIBLE`: `key` 0: nothing of it is seen (minimised or wholly covered), no need to draw; 1: seen again, draw what changed. An older system never sends it: take the window as seen until a 0 comes.

`void mv_win_close(mv_win_t *w)`
:   Closes a window.

`mv_surface_t *mv_win_surface(mv_win_t *w)`
:   The surface of the window's content: draw into it, then `mv_win_update`.

`void mv_win_update(mv_win_t *w, const mv_rect_t *r)`
:   Shows the changed part of the window (NULL: all).

`mv_err_t mv_win_move(mv_win_t *w, int32_t x, int32_t y)`
:   Moves a window.

`mv_err_t mv_win_resize(mv_win_t *w, int32_t width, int32_t height)`
:   Changes the content's size; `MV_EV_RESIZE` follows.

`mv_err_t mv_win_show(mv_win_t *w, int32_t show)`
:   0 hide, 1 show, 2 show and focus.

`mv_err_t mv_win_title(mv_win_t *w, const char *title)`
:   A new title.

`mv_err_t mv_win_rect(mv_win_t *w, mv_rect_t *content, mv_rect_t *outer)`
:   The content's and the whole window's rectangles in screen coordinates; either may be NULL.

`mv_err_t mv_win_alpha(mv_win_t *w, uint32_t alpha)`
:   The window's transparency 0–255.

`mv_err_t mv_win_palette(mv_win_t *w, uint32_t first, uint32_t n, const mv_color_t *colors)`
:   A CLUT8 window's palette; the hardware shows the focused window's palette.

**Events**

`int32_t mv_event(struct mv_event *e, uint32_t timeout_us)`
:   The task's next event (a key, the mouse, a menu, a size, closing…), waiting; 1 there is one, 0 the time ran out, `MV_EINTR`.

`int32_t mv_event_peek(struct mv_event *e)`
:   Peeks at the next event without taking it; 1 / 0.

`uint32_t mv_key_down(uint32_t key)`
:   1 if the HID key is held now.

`uint32_t mv_mods(void)`
:   Shift, Ctrl, Alt held (`MV_MOD_*`).

**The pointer**

`mv_err_t mv_win_cursor(mv_win_t *w, uint32_t shape)`
:   The pointer's shape over the window: `MV_CURSOR_*` (arrow, text, wait, hand, sizes…).

`mv_err_t mv_win_cursor_image(mv_win_t *w, mv_surface_t *argb4444_32x32, int32_t hot_x, int32_t hot_y)`
:   An own pointer: an ARGB4444 32×32 picture and its hot spot.

**The screen**

`void mv_screen_info(struct mv_screen_info *i)`
:   The screen's size and refresh rate, the hardware layers and sprites (all and free), the work area: the screen without the panel.

`mv_err_t mv_screen_mode(uint32_t w, uint32_t h)`
:   The screen mode (a system setting); all windows get `MV_EV_SCREEN`.

**Sprites**

`int32_t mv_sprite_get(void)`
:   A free sprite 1–3 (0 is the pointer) or `MV_EBUSY`.

`void mv_sprite_free(int32_t id)`
:   Gives a sprite back.

`mv_err_t mv_sprite_set(int32_t id, mv_surface_t *argb4444_32x32, int32_t x, int32_t y, int32_t show)`
:   A sprite's ARGB4444 32×32 picture, place and visibility.

**The clipboard**

`mv_err_t mv_clip_put(const char *type, const void *data, uint32_t bytes)`
:   Puts one record of type `type` (`"text/plain;charset=utf-8"`, `"image/png"`) on the clipboard, up to 64 KB; the old one is replaced.

`int32_t mv_clip_get(const char *type, void *buf, uint32_t size)`
:   Reads the record of type `type`; the answer is its length (may exceed `size`), `MV_ENOENT` none or another type.

**Menus**

`mv_err_t mv_win_menu(mv_win_t *w, const struct mv_menu_item *items, uint32_t n)`
:   The window's menu in the top bar (copied); a choice comes as an `MV_EV_MENU` event with the item's id. NULL: no menu.

`mv_err_t mv_win_menu_state(mv_win_t *w, uint32_t id, uint32_t flags)`
:   A menu item disabled (`MV_MENU_OFF`) or checked (`MV_MENU_CHECKED`).

`mv_err_t mv_menu_popup(mv_win_t *w, const struct mv_menu_item *items, uint32_t n, int32_t x, int32_t y)`
:   A context menu at a point of the window's content; `MV_EBUSY`: one is open.

**Opening in a running program**

`mv_err_t mv_win_opens(mv_win_t *w, int32_t on)`
:   The window takes `MV_EV_OPEN` for its program (one such window a program, the last one turned on).

`int32_t mv_app_open(const char *path, const char *arg)`
:   Passes an argument to program `path`: if it runs, its window gets `MV_EV_OPEN`, is raised and focused; otherwise the program starts with that argument. The answer is the process id.

**Screenshots**

`mv_err_t mv_screen_grab(mv_surface_t *dst, int32_t x, int32_t y, const mv_rect_t *r, uint32_t flags)`
:   The screen inside `r` (NULL: all) into an RGB565 surface: the desktop, windows with their shadows, menus; not the caller's windows; `MV_GRAB_CURSOR`: with the pointer.

`mv_err_t mv_win_at(int32_t x, int32_t y, mv_rect_t *outer, char *name, uint32_t size)`
:   The topmost window of another program at a screen point: its rectangle and its program's name; `MV_ENOENT`: none.

**Full screen**

`mv_err_t mv_win_fullscreen(mv_win_t *w, int32_t on)`
:   1: the window on the whole screen without a frame, 0: back; `MV_EV_RESIZE` follows. A dialog: `MV_EINVAL`.

**A program's name**

`mv_err_t mv_app_name(const char *name)`
:   The program's name in the top bar, the Dock and Alt+Tab instead of its file's name (up to 63 bytes); NULL or `""`: the file's name again. `MV_EBUSY`: 8 programs are named already.

**Gamepads and the LED matrix**

`uint32_t mv_joy(uint32_t port)`
:   What is pressed now: bits `MV_JOY_ON` (connected), `MV_JOY_UP`, `DOWN`, `LEFT`, `RIGHT`, `START`, `A`, `B`, `C`, `X`, `Y`, `Z`, `MODE`. Ports 0 and 1 are the gamepads, `MV_JOY_PANEL` the buttons: bits 0, 1 on the board, 2–5 on the matrix. No gamepad or an old core: 0. The focused window learns of a change from the event `MV_EV_JOY`: `key` is the port, `buttons` the new state. A gamepad never presses keys.

`mv_err_t mv_matrix(const uint8_t *px, uint32_t bright)`
:   A picture for the LED matrix: 16×8 bytes by rows, `MV_LED_OFF`, `RED`, `YELLOW`, `GREEN`; brightness 1–16, 0: as it is. NULL: the level meter again. One program has the matrix (`MV_EBUSY`), its end gives it back; `MV_ENOSYS`: an old core.

**The look of the system**

`mv_err_t mv_look(struct mv_look *l)`
:   What the user chose: `dark` the dark theme, `small` the small font, `dock` one of `MV_DOCK_BOTTOM`, `LEFT`, `RIGHT`, `hide` the Dock hides. The first call tells the system that the program knows of the look: from there on `ui` draws its elements in it, and its windows hear of a change by the event `MV_EV_LOOK`. A program without this call stays light. Ready to use: `theme.h` (the chapter "SDK").

`mv_err_t mv_look_set(const struct mv_look *l)`
:   Changes the look at once for the whole system and writes it down. `MV_EINVAL`: a wrong value; `MV_ENOMEM`: not enough memory, all as it was.

`int32_t mv_close_all(uint32_t op, struct mv_closing *c)`
:   Asks every program but the caller's to close. `MV_CLOSE_START` sends `MV_EV_CLOSE` to their windows, the same as the close button; `MV_CLOSE_POLL`: how it goes; `MV_CLOSE_STOP`: not followed any more. Returns the number of programs that still have windows; `c` (may be `NULL`) gets the first of them: `proc`, `name` and `state`. `MV_CLOSING_WAIT`: still closing; `MV_CLOSING_ASKS`: it has asked something in a window of its own; `MV_CLOSING_REFUSED`: the question is gone and the program is still there. `MV_EINVAL`: a wrong `op`, or `MV_CLOSE_POLL` without `MV_CLOSE_START`.

The example is the test program `winprog`: a window without a frame, a fill, lines and a frame by the CPU, waiting
for a key. The program's answer is the number of the step that went wrong.

<!-- file: sdk/tests/o4wm/winprog.c -->
```c
/* О4.2 o4wm: a real program (MVX2, from the pack via mv_exec) with a window: gfx and wm through their
 * slot tables. argv: x y colour (hex) end|stay|key. end: returns with its window open; stay: keeps it
 * until killed; key (О4.3, from /disk): waits for a key, its HID code is the exit code. Else the exit
 * code: 0, or what went wrong. */
#include <stdlib.h>
#include "exec.h"
#include "gfx.h"
#include "wm.h"

int main(int argc, char **argv)
{
	if (argc < 5) return 1;
	int32_t x = atoi(argv[1]), y = atoi(argv[2]);
	uint32_t c = (uint32_t)strtoul(argv[3], 0, 16);
	struct mv_win_new n = { sizeof n, "winprog", x, y, 180, 120, MV_WIN_SHADOW | MV_WIN_HIDDEN, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *w = mv_win_open(&n);
	if (!w) return 2;
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return 3;
	mv_fill(s, 0, 0xFF000000u | c);
	for (int i = 0; i < 120; i += 8) mv_line(s, 0, i, 179, 119 - i, 0xFFFFFFFFu);
	mv_frame(s, &(mv_rect_t){ 0, 0, 180, 120 }, 0xFF000000u);
	mv_sync();
	mv_win_update(w, 0);
	if (mv_win_show(w, 2)) return 7;     /* shown once drawn: its layer means "drawn" */
	mv_rect_t r;
	if (mv_win_rect(w, &r, 0) || r.x != x || r.y != y || r.w != 180) return 4;
	if (argv[4][0] == 's') for (;;) mv_sleep_us(1000000);
	if (argv[4][0] == 'k') {
		struct mv_event e = { .size = sizeof e };
		while (mv_event(&e, MV_FOREVER) == 1)
			if (e.type == MV_EV_KEY_DOWN) return e.win == w ? (int)e.key : 5;
		return 6;
	}
	return 0;
}
```

## ui — window elements

Library 8. A set of elements lives in the program's memory and draws in its window. The program gives it every
window event (`mv_ui_event`) and gets actions back: a button pressed, a row chosen, a text changed. Messages and
the file dialog open in their own windows, and the program's window keeps working meanwhile.

<!-- api: ui -->

**A window's set of elements**

`mv_ui_t *mv_ui_new(mv_win_t *w)`
:   A set of elements for a window (in the caller's memory); NULL and `errno`.

`void mv_ui_free(mv_ui_t *u)`
:   Frees the set and closes its messages.

`int32_t mv_ui_add(mv_ui_t *u, const struct mv_ui_item *it)`
:   Adds an element described by `mv_ui_item` (kind, place, text, flags); the answer is the element's id (1…).

`mv_err_t mv_ui_set(mv_ui_t *u, int32_t id, int32_t value)`
:   An element's value: a check box, the selected row, the tab, the scroll position.

`int32_t mv_ui_get(mv_ui_t *u, int32_t id)`
:   An element's value.

`mv_err_t mv_ui_text(mv_ui_t *u, int32_t id, const char *s)`
:   An element's new text (copied).

`int32_t mv_ui_text_get(mv_ui_t *u, int32_t id, char *buf, uint32_t size)`
:   An element's text into `buf`; the answer is its length (may exceed `size`: cut).

`mv_err_t mv_ui_enable(mv_ui_t *u, int32_t id, int32_t on)`
:   Enables or disables an element.

`mv_err_t mv_ui_show(mv_ui_t *u, int32_t id, int32_t on)`
:   Shows or hides an element.

`mv_err_t mv_ui_focus(mv_ui_t *u, int32_t id)`
:   Gives the focus to an element; 0: to none.

`mv_err_t mv_ui_items(mv_ui_t *u, int32_t id, const char *const *rows, uint32_t n)`
:   The rows of a list, the tabs, a drop-down list's rows (copied).

**Input and drawing**

`int32_t mv_ui_event(mv_ui_t *u, const struct mv_event *e, struct mv_ui_act *a)`
:   Gives a window event to the set. 1: an element's action in `a` (a button pressed, a row chosen…), 0: the event was taken or is not about elements.

`mv_err_t mv_ui_edit(mv_ui_t *u, uint32_t op)`
:   Cut, copy, paste, select all in the focused element (`MV_UI_CUT`…; for the Edit menu).

`void mv_ui_draw(mv_ui_t *u)`
:   Draws all elements again (after `mv_ui_new` and the program's own drawing).

**Messages**

`int32_t mv_ui_alert(mv_ui_t *u, const char *title, const char *text, const char *const *buttons, uint32_t n)`
:   A message in its own window with buttons; the answer comes as an `MV_UI_ANSWER` action, the parent window stays usable. The function's answer is the message's id or `MV_EBUSY`.

**Time**

`uint32_t mv_ui_timeout(mv_ui_t *u)`
:   In how many microseconds the set wants a tick (a held scroll arrow repeats): the timeout for `mv_event`; `MV_FOREVER`: none needed. A tick is `mv_ui_event(u, NULL, a)`.

**Rows with icons**

`mv_err_t mv_ui_rows(mv_ui_t *u, int32_t id, const struct mv_ui_row *rows, uint32_t n)`
:   The rows of a list or grid with icons (copied).

`mv_err_t mv_ui_icons(mv_ui_t *u, int32_t id, mv_surface_t *icons)`
:   A grid's icons: the program's ARGB4444 surface, 16 icons a row.

`mv_err_t mv_ui_columns(mv_ui_t *u, int32_t id, const struct mv_ui_col *cols, uint32_t n)`
:   A table's columns: headings, widths, alignment (up to 8).

**A message with a check box**

`int32_t mv_ui_alert_check(mv_ui_t *u, const char *title, const char *text, const char *check, const char *const *buttons, uint32_t n)`
:   Like `mv_ui_alert`, with a check box under the text; `MV_UI_CHECKED` is added to the answer when it is ticked.

**Several rows selected**

`int32_t mv_ui_marked(mv_ui_t *u, int32_t id, int32_t *rows, uint32_t max)`
:   The selected rows of a list, table or grid, ascending; the answer is their count.

`mv_err_t mv_ui_mark(mv_ui_t *u, int32_t id, int32_t row, int32_t on)`
:   Selects a row or clears it (−1: all).

**The file dialog**

`int32_t mv_ui_file(mv_ui_t *u, const struct mv_ui_file *f)`
:   An Open or Save dialog in its own window; the answer comes as an `MV_UI_ANSWER` action (0 chosen, 1 cancelled). `MV_EBUSY`: one is open.

`int32_t mv_ui_file_path(mv_ui_t *u, char *buf, uint32_t size)`
:   The path of the dialog's last answer; `MV_ENOENT`: cancelled.

**A password field**

`mv_err_t mv_ui_secret(mv_ui_t *u, int32_t id, int32_t on)`
:   A password field (`MV_UI_SECRET`): hide as dots or show the text.

The example is the test program `uiprog`: a window with a frame, a button and a field, the value and the text read
back.

<!-- file: sdk/tests/o4ui/uiprog.c -->
```c
/* О4.7 o4ui: a real program (MVX2, from the pack via mv_exec) that reaches ui only through its slot table
 * (library 8): a window, a set, a button and a field, values and text back, freed. Exit code 0, or the step
 * that went wrong. */
#include <string.h>
#include "exec.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"

int main(void)
{
	struct mv_win_new n = { sizeof n, "uiprog", 500, 300, 200, 100, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *w = mv_win_open(&n);
	if (!w) return 2;
	mv_ui_t *u = mv_ui_new(w);
	if (!u) return 3;
	struct mv_ui_item b = { sizeof b, MV_UI_BUTTON, MV_UI_DEFAULT, 10, 60, 80, 0 };
	b.text = "OK";
	struct mv_ui_item f = { sizeof f, MV_UI_FIELD, 0, 10, 10, 180, 0 };
	f.text = "текст";
	if (mv_ui_add(u, &b) != 1 || mv_ui_add(u, &f) != 2) return 4;
	mv_ui_draw(u);
	char t[32];
	if (mv_ui_text_get(u, 2, t, sizeof t) != 10 || strcmp(t, "текст")) return 5;
	if (mv_ui_set(u, 1, 5) || mv_ui_get(u, 1) != 5) return 6;
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
```

## snd — sound and MIDI

Library 5. A stream is a hardware voice: the program writes frames, the voice plays them itself. A frame is a
sample per channel, 16 bits signed (high byte first) or 8 bits unsigned.

<!-- api: snd -->

`mv_stream_t *mv_snd_open(const struct mv_stream_new *n)`
:   A sound stream: rate 8000–48000 (not 48000: resampled), channels, format `MV_SND_S16` / `MV_SND_U8`, buffer size, a signal when frames run short. A hardware voice plays the stream. NULL and `errno`.

`void mv_snd_close(mv_stream_t *s)`
:   Closes a stream; what is queued still plays (`mv_snd_drop` to cut it).

`int32_t mv_snd_write(mv_stream_t *s, const void *frames, uint32_t n, uint32_t timeout_us)`
:   Queues frames, waiting for room at most `timeout_us`; the answer is how many frames were taken.

`int32_t mv_snd_space(mv_stream_t *s)`
:   How many frames fit now.

`void mv_snd_drop(mv_stream_t *s)`
:   Forgets the stream's queue.

`mv_err_t mv_snd_volume(mv_stream_t *s, uint32_t left, uint32_t right)`
:   The stream's volume, left and right 0–256.

`mv_err_t mv_snd_pause(mv_stream_t *s, int32_t pause)`
:   Pauses a stream (1) and resumes it (0).

`uint64_t mv_snd_played(mv_stream_t *s)`
:   How many frames have played, to keep sound and picture together.

`void mv_snd_info(struct mv_snd_info *i)`
:   About sound: the output rate, the latency from a write to the output, the master volume.

`mv_err_t mv_snd_master(uint32_t volume)`
:   The master volume (a system setting).

`mv_err_t mv_midi_write(const void *bytes, uint32_t n)`
:   Sends MIDI bytes to the synthesizer; a task's whole messages are never mixed with another's.

`void mv_beep(uint32_t kind)`
:   A system sound: `MV_BEEP_INFO`, `MV_BEEP_WARNING`, `MV_BEEP_ERROR`.

`mv_err_t mv_snd_get(struct mv_snd_cfg *c)`
:   The sound settings; `MV_ENOSYS`: the `snd` task is not running.

`mv_err_t mv_snd_set(const struct mv_snd_cfg *c)`
:   Changes the sound settings at once and writes them to `sound.cfg` (`MV_EIO`: applied, not written).

`int32_t mv_midi_read(void *buf, uint32_t n, uint32_t timeout_us)`
:   MIDI messages received from a USB keyboard and from the computer: whole ones only, each with its status, as many as fit in `n` (3 or more); the answer is the bytes, 0: the time is out. A SysEx longer than `n` or 1024 bytes comes in pieces, Active Sensing is not passed on. The first call takes the input for the program, others get `MV_EBUSY`; `n` 0 gives it back. While nobody has it, the keyboard plays the board's synthesizer (the field `thru` of `mv_snd_set`).

`mv_err_t mv_midi_send(uint32_t to, const void *bytes, uint32_t n)`
:   As `mv_midi_write`, with an address: `MV_MIDI_SYNTH` the synthesizer, `MV_MIDI_PC` the computer on the USB port (its input "Karabas MIDI"), or both. `MV_ETIMEDOUT`: the computer does not take it.

## locale — the language and keyboard layouts

Library 6. A program's text catalog is the file `/System/Locale/<language>/<name>.cat`: strings by number. The
program keeps the English strings itself and asks the catalog: `mv_str(cat, 12, "Open")`.

<!-- api: locale -->

`const char *mv_lang(void)`
:   The interface language: `"en"`, `"ru"`.

`mv_catalog_t *mv_cat_open(const char *name)`
:   The program's text catalog in the current language; NULL: none (the default strings then).

`void mv_cat_close(mv_catalog_t *c)`
:   Closes a catalog.

`const char *mv_str(mv_catalog_t *c, uint32_t id, const char *def)`
:   String `id` of the catalog, or `def` when it has none (and when `c` is NULL).

`int32_t mv_keymap_count(void)`
:   How many keyboard layouts are loaded (which are on: `mv_locale_get`).

`mv_err_t mv_keymap_name(uint32_t i, char *buf, uint32_t size)`
:   The short name of layout `i`: `"EN"`, `"RU"`.

`int32_t mv_keymap_current(void)`
:   The current layout's number.

`mv_err_t mv_keymap_select(uint32_t i)`
:   Switches the layout.

`uint32_t mv_key_char(uint32_t key, uint32_t mods)`
:   The Unicode character of a HID key with modifiers in the current layout; 0: none.

`int32_t mv_fmt_time(char *buf, uint32_t size, int64_t t, uint32_t style)`
:   Date and time `t` by style `MV_TIME_*` and the language; the answer is the length.

`int32_t mv_fmt_number(char *buf, uint32_t size, int64_t value, uint32_t decimals)`
:   A number with digit groups and `decimals` decimals by the language (`1 234,56` / `1,234.56`).

`int32_t mv_tz_offset(int64_t t)`
:   The time zone offset in seconds east of UTC at moment `t`.

`mv_err_t mv_locale_get(struct mv_locale_cfg *c)`
:   The language, layout and zone settings.

`mv_err_t mv_locale_set(const struct mv_locale_cfg *c)`
:   Changes them at once (the language for programs started afterwards) and writes `locale.cfg`.

`mv_err_t mv_keymap_title(uint32_t i, char *buf, uint32_t size)`
:   A layout's full name: `"русская (ЙЦУКЕН)"`.

The example is the `date` command: the clock (`mv_clock`, `mv_clock_set`), the zone from the settings
(`mv_locale_get`) and the time from the network (`mv_net_time`).

<!-- file: sdk/apps/cmd/date.c -->
```c
/* date [+FORMAT] | date -s "YYYY-MM-DD HH:MM[:SS]" | date -n: the clock's time (as the top bar shows it: no time zones
 * yet), by default "YYYY-MM-DD HH:MM:SS", or as FORMAT says (strftime: %Y %m %d %H %M %S %a %b ...);
 * -s sets the clock; -n (Н1.6) sets it from the network (the ESP8266's SNTP, UTC): the board's clock in UTC takes it as
 * it is, a local one with the zone of locale.cfg ("tz", +00:00 when none: said). */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "cmd.h"
#include "exec.h"
#include "locale.h"
#include "net.h"

#define USAGE "date [+FORMAT] | date -s \"YYYY-MM-DD HH:MM[:SS]\" | date -n"

static int64_t days(int y, int m, int d)        /* since 1970-01-01, the Gregorian calendar */
{
	y -= m <= 2;
	int64_t era = (y >= 0 ? y : y - 399) / 400;
	int64_t yoe = y - era * 400;
	int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + doe - 719468;
}

int main(int argc, char **argv)
{
	cmd_name = "date";
	if (argc == 3 && !strcmp(argv[1], "-s")) {
		int y, mo, d, h, mi, s = 0;
		char extra;
		int k = sscanf(argv[2], "%d-%d-%d %d:%d:%d%c", &y, &mo, &d, &h, &mi, &s, &extra);
		static const int mdays[] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
		int leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
		if ((k != 5 && k != 6) || y < 1980 || y > 2099 || mo < 1 || mo > 12 || d < 1 || d > mdays[mo - 1]
		    || (mo == 2 && d == 29 && !leap) || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 59) {
			errs(argv[2], "not a time");
			cmd_usage(USAGE);
		}
		mv_err_t r = mv_clock_set(days(y, mo, d) * 86400 + h * 3600 + mi * 60 + s);
		return r < 0 ? err("the clock", (int)-r) : 0;
	}
	if (argc == 2 && !strcmp(argv[1], "-n")) {
		int64_t t;
		int32_t r = mv_net_time(&t);
		if (r == MV_EINTR || cmd_break()) cmd_stop();
		if (r < 0) return err("the network's time", (int)-r);
		struct mv_locale_cfg c = { .size = sizeof c };
		mv_locale_get(&c);
		int local = c.rtc != MV_RTC_UTC;
		r = mv_clock_set(t + (local ? c.tz : 0));
		if (r < 0) return err("the clock", (int)-r);
		int32_t a = c.tz < 0 ? -c.tz : c.tz;
		if (local) outf("the board's clock is local: the zone %c%02ld:%02ld of locale.cfg taken\n", c.tz < 0 ? '-' : '+', (long)(a / 3600), (long)(a / 60 % 60));
	}
	const char *fmt = "%Y-%m-%d %H:%M:%S";
	if (argc == 2 && argv[1][0] == '+') fmt = argv[1] + 1;
	else if (argc == 2 && !strcmp(argv[1], "-n")) { }
	else if (argc != 1) cmd_usage(USAGE);
	time_t t = (time_t)mv_clock();
	struct tm tm;
	char b[256];
	if (!gmtime_r(&t, &tm)) return errs("the clock", "out of range");
	size_t n = strftime(b, sizeof b, fmt, &tm);
	out(b, n);
	outc('\n');
	out_flush();
	return 0;
}
```

## net — the network

Library 10. The `net` task talks to the Wi-Fi module; the functions run in the program's task and wait for its
answer. A socket is an ordinary descriptor: `mv_read`, `mv_write`, `mv_poll`, `mv_close` work with it, and libc
gives it `socket`, `connect`, `send`, `recv`. The modules are `MV_NET_ESP8266` and `MV_NET_ESP32` (ZiFi32).

<!-- api: net -->

`int32_t mv_net_socket(uint32_t type)`
:   A socket `MV_NET_TCP` or `MV_NET_UDP`, a descriptor; `MV_ENOSYS`: the `net` task is not running.

`mv_err_t mv_net_connect(int32_t fd, uint32_t ip, uint32_t port)`
:   Connects to an address and port, waiting; with `MV_O_NONBLOCK` it answers `MV_EINPROGRESS` at once. Errors: `MV_ECONNREFUSED`, `MV_ENETDOWN`, `MV_ETIMEDOUT`, `MV_EINTR`.

`mv_err_t mv_net_error(int32_t fd)`
:   The result of a connect that went on without waiting: 0 connected, `MV_EINPROGRESS` still going, `MV_E*`.

`mv_err_t mv_net_resolve(const char *name, uint32_t *ip)`
:   The address of a name (the module's DNS) or of `"a.b.c.d"`; `MV_EHOSTUNREACH`.

`mv_err_t mv_net_status(struct mv_net_status *s)`
:   What the `net` task knows now: which modules answer and have joined a network, their addresses, open
    links, the UART speed; never waits.

`int32_t mv_net_scan(uint32_t module, struct mv_net_ap *ap, uint32_t n)`
:   Looks for Wi-Fi networks with module `module`; the answer is how many were found (up to `n` written). `MV_ENODEV`.

`mv_err_t mv_net_join(uint32_t module, const char *ssid, const char *pwd)`
:   Joins a module to a network (the ESP8266 remembers it itself); `ssid` NULL: leave. `MV_EACCES` wrong
    password, `MV_ENOENT` no such network.

`int32_t mv_net_ping(uint32_t ip)`
:   An address's answer time in milliseconds; `MV_ETIMEDOUT`.

`mv_err_t mv_net_peer(int32_t fd, uint32_t *ip, uint32_t *port)`
:   The address and port a socket is connected to.

`mv_err_t mv_net_time(int64_t *t)`
:   The time by the module's SNTP (waits for its first sync up to 6 s); `MV_ENETDOWN`, `MV_ETIMEDOUT`.

`int32_t mv_net_fetch(const char *url, struct mv_net_fetch *f)`
:   Fetching `https://`, `http://`, `gopher://` through the ZiFi32 (the module does TLS and the request, GET
    only): a descriptor to read. `MV_ENODEV` no ZiFi32, `MV_EBUSY` one is going on, `MV_ENOENT` the answer is
    not 2xx.

`int32_t mv_net_play(uint32_t how, const char *url, uint32_t size)`
:   The ZiFi32's player, one for the system: a stream (the program writes the file), a tracker module, radio
    or a URL; the answer is a descriptor.

`mv_err_t mv_net_play_ctl(int32_t fd, uint32_t op, int32_t arg)`
:   A command to the player: end, pause, volume, seek (`MV_ESPIPE`: not possible).

`mv_err_t mv_net_play_state(int32_t fd, struct mv_net_play *s)`
:   The player's state (updated every 100 ms); never waits.

`int32_t mv_net_play_meta(int32_t fd, uint32_t which, char *buf, uint32_t n)`
:   For radio, the station's name (0) or the song's title (1) in UTF-8; the answer is the length.

`mv_err_t mv_net_play_vis(int32_t fd, uint8_t *lv)`
:   20 bytes for a level meter: 16 bands, left and right peaks, flags, a counter.

`int32_t mv_net_module(const void *elf, uint32_t size, const char *arg)`
:   A program for the ESP32 itself (an ELF of the ZiFi32's module ABI) is loaded and started with the word
    `arg` (1 to 32 bytes): a descriptor, one in the system; `mv_close` stops and unloads it. It takes seconds:
    the Wi-Fi is joined again. `MV_ENODEV`: no ZiFi32, `MV_EBUSY`: another module, a fetch or a sound is open,
    `MV_ENOEXEC`: the firmware refused the module.

`int32_t mv_net_module_next(int32_t fd, void *buf, uint32_t cap, uint32_t ms)`
:   The module's next request, its length (up to 15,872 bytes, the first byte is the request's number); 0: the
    module has ended, `MV_ETIMEDOUT`: no request in `ms`.

`mv_err_t mv_net_module_reply(int32_t fd, uint32_t status, const void *buf, uint32_t n)`
:   The answer to the request taken: a status of 0 to 255 and up to 16,384 bytes; it does not wait.

The example is the `host` command: an address by name (`mv_net_resolve`).

<!-- file: sdk/apps/cmd/host.c -->
```c
/* host NAME... (Н1.6): the module's DNS (AT+CIPDOMAIN of the ESP8266: one IPv4 address a name). nslookup NAME...
 * (nslookup.c) is the same in nslookup's look. Exit 1: some name not found. */
#include <string.h>
#include "cmd.h"
#include "exec.h"
#include "net.h"

#ifndef NSLOOKUP
#define NSLOOKUP 0
#endif
#define USAGE (NSLOOKUP ? "nslookup NAME..." : "host NAME...")

int main(int argc, char **argv)
{
	cmd_name = NSLOOKUP ? "nslookup" : "host";
	unsigned char on[128] = { 0 };
	char *val[128] = { 0 };
	int i = cmd_opts(argc, argv, "", USAGE, on, val), bad = 0;
	if (i >= argc) cmd_usage(USAGE);
	for (; i < argc; i++) {
		uint32_t ip;
		int32_t r = mv_net_resolve(argv[i], &ip);
		if (r == MV_EINTR || cmd_break()) cmd_stop();
		if (r < 0) {
			bad = 1;
			if (r == MV_EHOSTUNREACH) errs(argv[i], "not found");
			else if (r == MV_ETIMEDOUT) errs(argv[i], "not found (no answer from the DNS)");   /* the real module: a name unknown */
			else err(argv[i], (int)-r);
			continue;
		}
		unsigned a = (unsigned)(ip >> 24), b = (unsigned)(ip >> 16 & 255), c = (unsigned)(ip >> 8 & 255), d = (unsigned)(ip & 255);
		if (NSLOOKUP) outf("Name:    %s\nAddress: %u.%u.%u.%u\n", argv[i], a, b, c, d);
		else outf("%s has address %u.%u.%u.%u\n", argv[i], a, b, c, d);
		out_flush();
	}
	return bad;
}
```

## tls — TLS 1.2

Library 15 (BearSSL): an encrypted connection over a connected TCP socket. The root certificates are in
`/System/Certs`. A whole example is the `wget` command (`sdk/apps/cmd/wget.c`): HTTPS through `tls` on the
ESP8266 or through `mv_net_fetch` on the ZiFi32.

<!-- api: tls -->

`mv_err_t mv_tls_open(mv_tls_t **t, int32_t fd, const char *host, uint32_t flags, struct mv_tls_session *sess)`
:   A TLS 1.2 handshake on a connected TCP socket (waits; Ctrl+C: `MV_EINTR`); `host` for SNI and checking the certificate; `sess` to resume a session. On `MV_EPROTO`, `mv_tls_info` tells why.

`int32_t mv_tls_read(mv_tls_t *t, void *buf, uint32_t n)`
:   Reads decrypted bytes; 0: the server closed the connection. `MV_EAGAIN` on a non-blocking socket, `MV_EPROTO`.

`int32_t mv_tls_write(mv_tls_t *t, const void *buf, uint32_t n)`
:   Encrypts and sends; the answer is how many bytes were taken.

`int32_t mv_tls_pending(mv_tls_t *t)`
:   How many decrypted bytes are not read yet.

`mv_err_t mv_tls_close(mv_tls_t *t)`
:   Sends `close_notify` and frees the TLS connection; the socket stays open.

`mv_err_t mv_tls_info(mv_tls_t *t, struct mv_tls_info *i)`
:   Why it failed, the version, the cipher suite, the time of the handshake.

## c, lua, script

**`c`** (library 7) is libc, picolibc: `stdio.h`, `stdlib.h`, `string.h`, `math.h`, `time.h`, `ctype.h`,
`unistd.h`, `dirent.h` and others, about 850 functions in all, and the compilers' helper functions (division,
floating point). How it differs from the usual one:

- the heap, the open `FILE`s and `atexit` belong to the process; `exit()` from any task ends the whole process;
- there is no `fork`, `exec*` or POSIX signals: `mv_exec` starts programs, and Ctrl+C comes as the signal
  `MV_SIG_BREAK`;
- there is no `long double` and no complex numbers (gcc and vbcc differ on them);
- `setlocale` keeps the C locale: the language and formats are the `locale` library's;
- `getopt` and `lldiv` are linked into the program, not called through a slot.

What went into the `c` table, and why some things did not, is written down in `sdk/os/libc/table.txt`.

**`lua`** (library 9) is Lua 5.4 as a shared library: its C API (`lua_*`, `luaL_*`, `luaopen_*`) for programs that
embed Lua. It is loaded on first demand.

**`script`** (library 16) is one slot, `luaopen_mv`: the `mv` module for Lua (`require "mv"`), which BASIC's
windows run on too. What it gives is in the chapter "Scripts".
