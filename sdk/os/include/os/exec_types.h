/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: types of the exec library (tasks, signals, ports, semaphores, memory). О0 specification. */
#ifndef OS_EXEC_TYPES_H
#define OS_EXEC_TYPES_H
#include "os/types.h"

/* Priorities: -128..127, higher runs first; equal ones share the CPU in 5 ms slices. */
#define MV_PRI_IDLE    -128
#define MV_PRI_NORMAL     0
#define MV_PRI_UI        10             /* the window server, the terminal */
#define MV_PRI_AUDIO     20             /* the mixer */

struct mv_spawn {                       /* a new task in the calling process (a thread) */
	uint32_t size;                  /* sizeof(struct mv_spawn) */
	int32_t (*entry)(void *arg);    /* its result is the exit code of the task */
	void *arg;
	uint32_t stack_size;            /* 0 = 16 KB; the OS adds guard words and checks them */
	int8_t priority;
	uint8_t reserved[3];
	const char *name;               /* copied; up to 31 bytes shown */
};

#define MV_TASK_RUNNING  1
#define MV_TASK_READY    2
#define MV_TASK_WAITING  3
#define MV_TASK_DONE     4

#define MV_EXIT_CRASHED  0x40000000     /* bit in an exit code: the task was stopped by an exception;
                                         * bits 16-23: the vector (0: its stack overflowed) */
#define MV_EXIT_KILLED   0x20000000     /* the exit code of a task stopped by mv_task_kill or by the end of its process */

#define MV_TASK_F_SYSTEM 0x01          /* mv_task_info.flags: a task of the system, mv_task_kill refuses it (correction 72) */
struct mv_task_info {
	uint32_t size;
	mv_tid_t id;                    /* the task id (mv_tid_t) */
	mv_tid_t process;               /* the id of the process (its first task) */
	uint8_t state;                  /* MV_TASK_* */
	int8_t priority;
	uint8_t flags;                  /* MV_TASK_F_* (correction 72) */
	uint8_t reserved;
	uint32_t stack_size, stack_used;    /* the deepest the guard words show */
	uint64_t cpu_us;                /* time on the CPU */
	uint32_t mem_bytes;             /* SRAM it owns */
	uint32_t vram_bytes;            /* video memory it owns */
	int32_t exit_code;              /* MV_TASK_DONE: the code; crashed: MV_EXIT_CRASHED | vector << 16 */
	uint32_t crash_pc;              /* crashed: where */
	char name[32];
};

/* Signals: 32 bits per task. 0-15 belong to the OS (below), 16-31 are allocated by mv_signal_alloc. */
#define MV_SIG_BREAK    (1u << 0)       /* Ctrl+C in its terminal / "stop" in the task list */
#define MV_SIG_CHILD    (1u << 1)       /* a child process ended */
#define MV_SIG_TIMER    (1u << 2)       /* mv_timer_* */
#define MV_SIG_WINDOW   (1u << 3)       /* an event for one of its windows (wm) */
#define MV_SIG_IO       (1u << 4)       /* a descriptor became ready (dos: mv_poll) */
#define MV_SIG_WINCH    (1u << 7)       /* its terminal changed its size (mv_tty_get; correction 55); inside: 5 dos, 6 wm, 8 pipes */
#define MV_SIG_USER_FIRST 16

/* A message: the header of anything sent to a port; the payload follows it. */
struct mv_msg {
	uint32_t size;                  /* of the whole message, header included */
	mv_port_t *reply;               /* where mv_msg_reply sends it back (NULL: no reply) */
	uint32_t type;                  /* chosen by the protocol of the port */
	mv_tid_t sender;                /* task id, filled by the OS */
	struct mv_msg *next;            /* the OS's: a message is in one port at a time */
};

/* Memory flags */
#define MV_MEM_CLEAR    0x0001          /* zero the block */
#define MV_MEM_SHARED   0x0002          /* owned by the system: not freed when the task ends (mv_mem_give to hand it over) */
#define MV_MEM_ALIGN16  0x0004          /* 16-byte aligned (default: 4) */
#define MV_MEM_PROCESS  0x0008          /* owned by the process (its first task): freed when the process ends, not
                                         * when the task that got it does (libc's malloc) */
#define MV_VRAM_SURFACE 0x0100          /* video memory for a surface: 32-byte aligned, kept in one 4 MB bank */
#define MV_VRAM_SHARED  0x0200          /* owned by the system: kept when the task ends, never freed (the font cache) */
#define MV_VRAM_PROCESS 0x0400          /* owned by the process (its first task): freed when the process ends, any task
                                         * of it may free it (correction 66: the surfaces) */

struct mv_mem_info {
	uint32_t size;
	uint32_t sram_total, sram_free, sram_largest;
	uint32_t vram_total, vram_free, vram_largest;
};

struct mv_os_info {
	uint32_t size;
	uint16_t version;               /* major << 8 | minor */
	uint16_t build;
	uint32_t cpu_hz;                /* the CPU clock (TG68K, 25 MHz; OS-API 75) */
	uint32_t boot_flags;            /* MV_BOOT_* */
	char name[16];                  /* "Malvina OS" */
	uint32_t release;               /* О15.6 (OS-API 87): the release build YYMMDDNN (mkrelease.sh writes it), 0: a test build */
	uint32_t patch;                 /* О16 (OS-API 90): the third number, 0.2.1 = 1 (fixes-only releases), 0: none */
	uint32_t system;                /* О31 (OS-API 97): which system runs: 0 the image's, 1, 2 one on the SD2 card (os/sysslot.h SYS_A, SYS_B) */
};
struct mv_hw_info {                     /* О25 (OS-API 93): the board and its core */
	uint32_t size;
	uint32_t features;              /* MV_HW_*; 0: a core before them */
	uint32_t board;                 /* 1 Karabas Go, 2 Mini, 3 Mini G; 0: not known */
	char build[12];                 /* the core's build, "YYMMDDNN"; "": not known */
};
#define MV_HW_JOY    0x0001             /* gamepads (wm mv_joy) */
#define MV_HW_MIDI   0x0002             /* MIDI in: a USB keyboard, the PC (snd mv_midi_read) */
#define MV_HW_SER    0x0004             /* the USB serial port's input (/dev/usb) */
#define MV_HW_MATRIX 0x0008             /* the LED matrix (wm mv_matrix) */
#define MV_HW_BTN    0x0010             /* the buttons of the board and of the matrix (mv_joy, MV_JOY_PANEL) */
#define MV_HW_RELOAD 0x0020             /* dos mv_core_reload */
#define MV_HW_PC     0x0040             /* MIDI out to the PC (snd mv_midi_send) */

#define MV_BOOT_SAFE    0x0001          /* safe mode (OS-API 96: F8 at the start, dos mv_shutdown): no autostart, the default look, no programs of the catalogue */

#endif
