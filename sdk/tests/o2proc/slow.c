/* О2 o2proc: library 8, its init sleeps 20 ms (exec's mv_sleep_us) */
long mv_sleep_us(unsigned long us);
int slow_fn(void) { return 8; }
int __lib_init(void) { mv_sleep_us(20000); return 0; }
