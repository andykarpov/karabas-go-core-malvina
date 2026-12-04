/* О2.1 slice: a program as an MVX2 file, built by gcc and by vbcc from this one source. Its state in
 * libc (strtok, rand, errno) must stay its own while other tasks run the same calls: every libc call
 * is followed by a yield. No headers: vbcc needs none, the prototypes are the libc / exec ones. */
struct job { long seed; char text[40]; char out[200]; volatile long done; };
char *strtok(char *s, const char *delim);
int rand(void);
void srand(unsigned int seed);
int snprintf(char *s, unsigned long n, const char *fmt, ...);
long strtol(const char *s, char **end, int base);
unsigned long strlen(const char *s);
void mv_yield(void);
long *__mv_errno(void);

int _start(void *arg)
{
	struct job *j = arg;
	char *t;
	unsigned long len;
	srand((unsigned int)j->seed);
	mv_yield();
	snprintf(j->out, sizeof j->out, "r%d", rand());
	mv_yield();
	for (t = strtok(j->text, " "); t; t = strtok(0, " ")) {
		mv_yield();
		len = strlen(j->out);
		snprintf(j->out + len, sizeof j->out - len, " %s/%d", t, rand() % 1000);
		mv_yield();
	}
	*__mv_errno() = 0;
	mv_yield();
	strtol(j->seed & 1 ? "99999999999" : "12", 0, 10);
	mv_yield();
	len = strlen(j->out);
	snprintf(j->out + len, sizeof j->out - len, " e%ld", *__mv_errno());
	j->done = 1;
	return 0;
}
