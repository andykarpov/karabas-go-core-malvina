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
