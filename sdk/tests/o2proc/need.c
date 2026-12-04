/* О2 o2proc: a program that needs a library (-DFN=its function): one that cannot load (none in the pack,
 * a crashing init, a cycle of requires), or slow (not resident: it goes when the program is reaped, after
 * an end and after a crash too). argv[2] "!": an illegal instruction, the library loaded and held. */
int FN(void);
int main(int argc, char **argv)
{
	if (argc > 2 && argv[2][0] == '!' && !argv[2][1]) __asm__ volatile ("illegal");
	return FN();
}
