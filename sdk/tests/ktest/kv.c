/* О1 ktest: exec called from vbcc code. vbcc reads a pointer result in d0 (gcc: a0): the kernel and
 * exec put it in both; 64-bit results come in d0:d1 for both compilers. */
#include "vbcc_pre.h"
#include "exec.h"

int32_t kv_check(void)
{
	char *p = mv_alloc(100, MV_MEM_CLEAR);
	if (!p || p[99]) return 1;
	p[0] = 5;
	p = mv_realloc(p, 5000);
	if (!p || p[0] != 5) return 2;
	mv_free(p);
	uint64_t t1 = mv_time_us(), t2;
	mv_sleep_us(2000);
	t2 = mv_time_us();
	if (t2 - t1 < 2000 || t2 - t1 > 4000) return 3;
	if (mv_task_self() <= 0) return 4;
	mv_port_t *port = mv_port_create(0);
	if (!port || mv_msg_get(port)) return 5;
	mv_port_delete(port);
	if (mv_clock() < 1767225600LL) return 6;
	/* vbcc's division helpers (vbcc_rt.S: % is jsr __divs / __divu, the remainder in d1) */
	volatile unsigned long ua = 6000, ub = 8, uc = 9876543;
	volatile long sa = -9876543, sb = 1000;
	if (ua % ub != 0 || ua / ub != 750) return 7;           /* a remainder of 0 */
	if (uc % 1000 != 543 || uc / 1000 != 9876) return 8;
	if (sa % sb != -543 || sa / sb != -9876) return 9;
	return 0;
}
