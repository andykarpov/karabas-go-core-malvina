/* О2 o2proc: a program that needs a library (-DFN=its function): one that cannot load (none in the pack,
 * a crashing init, a cycle of requires), or slow (not resident: it goes when the program is reaped) */
int FN(void);
int main(void) { return FN(); }
