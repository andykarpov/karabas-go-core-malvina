/* О2 o2proc: a program started by mv_exec, built by gcc and by vbcc from this source (no headers: the
 * prototypes are the libc / exec / dos ones). argv[1] = the address (hex) of the parent's buffer: it
 * gets "argc|argv[0]|...|HOME|LANG"; the exit code is 40 + argc.
 * argv[2] "!": an illegal instruction; "~": sleeps 50 ms first (two children alive at once). */
int snprintf(char *s, unsigned long n, const char *fmt, ...);
long strtol(const char *s, char **end, int base);
unsigned long strlen(const char *s);
int strcmp(const char *a, const char *b);
const char *mv_getenv(const char *name);
long mv_sleep_us(unsigned long us);

static const unsigned short illegal[2] = { 0x4AFC, 0x4E75 };

int main(int argc, char **argv)
{
	char *out;
	unsigned long n;
	int i;
	const char *h, *l;
	if (argc < 2) return 1;
	out = (char *)strtol(argv[1], 0, 16);
	if (argc > 2 && !strcmp(argv[2], "!")) ((void (*)(void))illegal)();
	if (argc > 2 && !strcmp(argv[2], "~")) mv_sleep_us(50000);
	snprintf(out, 200, "%d", argc);
	for (i = 0; i < argc; i++) {
		n = strlen(out);
		snprintf(out + n, 200 - n, "|%s", argv[i]);
	}
	h = mv_getenv("HOME");
	l = mv_getenv("LANG");
	n = strlen(out);
	snprintf(out + n, 200 - n, "|%s|%s", h ? h : "-", l ? l : "-");
	return 40 + argc;
}
