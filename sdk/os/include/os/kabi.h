/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: the few kernel offsets code outside the kernel reads directly (static asserts in
 * os/kernel/kernel.h keep them true): the libc module's TLS pointer (__m68k_read_tp), gdb.c's threads. */
#ifndef OS_KABI_H
#define OS_KABI_H
#define MV_KPUB          0x400          /* struct k_pub */
#define MV_KPUB_CUR      0x408          /* struct k_task *cur: the running task */
#define MV_KPUB_USB      156            /* its usb_open: a program has /dev/usb (the emulator's --usb-net) */
#define MV_KTASK_ID      80             /* mv_tid_t id */
#define MV_KTASK_STATE   88             /* uint8_t state */
#define MV_KTASK_TLS     160            /* void *tls: the task's TLS pointer (block + 0x7000), 0 until libc needs it */
#endif
