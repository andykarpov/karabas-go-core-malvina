/* О2 o2proc: library 10, its init runs an illegal instruction */
int bad_fn(void) { return 1; }
int __lib_init(void) { __asm__ volatile("illegal"); return 0; }
