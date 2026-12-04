/* О2 o2proc: library 12 requires slow (8) and cyca (11), which requires it back */
int slow_fn(void);
int cyca(void);
int cycb(void) { return cyca() + slow_fn(); }
