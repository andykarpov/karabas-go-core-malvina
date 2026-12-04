/* О2 o2proc: a program that needs a library that cannot load (-DFN=its function): none in the pack,
 * a crashing init, a cycle of requires */
int FN(void);
int main(void) { return FN(); }
