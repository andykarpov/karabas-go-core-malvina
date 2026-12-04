/* О2 o2proc: library 11 requires slow (8) and cycb (12), which requires it back */
int slow_fn(void);
int cycb(void);
int cyca(void) { return cycb() + slow_fn(); }
