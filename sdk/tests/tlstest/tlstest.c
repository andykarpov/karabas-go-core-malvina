/* О0 tlstest: can one libc serve several tasks? picolibc with TLS (build_picolibc_tls.sh): each
 * "task" has its own TLS block; a switch sets __tls (what the kernel will do), errno comes from an
 * OS function (__mv_errno). Two contexts interleave strtok / rand / strtol and must not see each other. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <picotls.h>

void _set_tls(void *tls);
extern char __tls_size[];

struct ctx { int err; char tls[256] __attribute__((aligned(4))); };
static struct ctx ctx[2], *cur = &ctx[0];
int *__mv_errno(void) { return &cur->err; }
static void sw(int i) { cur = &ctx[i]; _set_tls(cur->tls); }

static int bad;
static void check(const char *what, long got, long want)
{
	printf("%-30s %6ld %6ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}

int main(void)
{
	/* the kernel does this before a task starts: libc (printf: the locale) already needs it */
	if ((size_t)__tls_size > sizeof ctx[0].tls) return 1;
	_init_tls(ctx[0].tls); sw(0);
	printf("TLS block %ld bytes\n", (long)(size_t)__tls_size);
	/* the reference sequences of rand, one context alone */
	srand(1); int r1a = rand(), r1b = rand();
	srand(2); int r2a = rand(), r2b = rand();
	_init_tls(ctx[0].tls); _init_tls(ctx[1].tls);
	static char s0[] = "a b c", s1[] = "x y";
	sw(0); srand(1); char *t0 = strtok(s0, " "); int a0 = rand();
	sw(1); srand(2); char *t1 = strtok(s1, " "); int a1 = rand();
	sw(0); char *t0b = strtok(NULL, " "); int b0 = rand();
	sw(1); char *t1b = strtok(NULL, " "); int b1 = rand();
	check("strtok 0", *t0, 'a'); check("strtok 1", *t1, 'x');
	check("strtok 0 again", *t0b, 'b'); check("strtok 1 again", *t1b, 'y');
	check("rand 0", a0, r1a); check("rand 0 again", b0, r1b);
	check("rand 1", a1, r2a); check("rand 1 again", b1, r2b);
	sw(0); errno = 0; strtol("99999999999999", NULL, 10);
	sw(1); errno = 0; strtol("12", NULL, 10);
	sw(0); check("errno 0 (ERANGE)", errno, ERANGE);
	sw(1); check("errno 1 (0)", errno, 0);
	check("TLS blocks differ", ctx[0].tls[0] != ctx[1].tls[0] || memcmp(ctx[0].tls, ctx[1].tls, (size_t)__tls_size) != 0, 1);
	printf("TLSTEST END %d WRONG\n", bad);
	return 0;
}
