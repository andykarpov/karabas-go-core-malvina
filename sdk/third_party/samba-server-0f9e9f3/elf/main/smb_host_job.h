#pragma once

// Host ABI 1.1. One task-owned job at a time; the module's network task is
// the sole submit/poll/drain caller. A callback must not touch SMB sockets or
// protocol state. Its code/context must remain alive until poll or drain.
// Completion is a publication barrier for the callback's result fields.
#ifdef __cplusplus
extern "C" {
#else
#include <stdbool.h>
#endif
bool smb_host_job_submit(void (*callback)(void *), void *context);
bool smb_host_job_poll(void);
void smb_host_job_drain(void);
#ifdef __cplusplus
}
void smb_host_job_init();
#endif
