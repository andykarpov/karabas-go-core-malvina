/* О70.2 the module of traceroute for the ZiFi32's ESP32-S3 (its own code; loaded by mv_net_module, OS-API 104). The word of the start:
 * "HOST MAX". ICMP echo requests with a growing TTL, three a hop, 50 ms apart; what comes back is read from a raw socket: lwIP gives it every
 * ICMP packet, "time exceeded" too. Each hop is told to the machine (smb_host_vfs_command: a request, its number first, its answer awaited):
 *   70h START: u32 the address     71h HOP: u8 ttl, u8 what the last word is (W_*), 3 x { u32 address, u32 us }: 0 0 no answer
 *   72h END: u8 why (E_*), u32 errno
 * Addresses: in the net's order, numbers little-endian. The firmware's calls: elf/main/smb_host_slots.def of samba-server (ABI 1), no libraries.
 * The same source is built for the PC: tests/o70trace/host.c (its net is made up there). build.sh makes trace.elf. */
#include <stddef.h>
#include <stdint.h>

struct SmbModule { uint32_t magic, bytes; void (*prepare)(const char *); int (*run)(void); void (*stop)(void); };
struct sin { uint8_t len, family; uint16_t port; uint32_t addr; uint8_t zero[8]; };
struct addrinfo { int flags, family, socktype, protocol; uint32_t addrlen; struct sin *addr; char *name; struct addrinfo *next; };
struct pollfd { int fd; short events, revents; };
enum { INET = 2, RAW = 3, ICMP = 1, IP_LEVEL = 0, IP_TTL_OPT = 2, IN = 1 };
enum { W_NONE, W_HOP, W_THERE, W_NET, W_HOST, W_DENIED };
enum { E_THERE, E_MAX, E_REFUSED, E_NONAME, E_SOCKET };

_Bool smb_host_vfs_command(uint8_t op, const uint8_t *rq, uint32_t n, uint32_t ms, uint8_t *status, const uint8_t **data, uint32_t *len);
int lwip_socket(int, int, int);
int lwip_connect(int, const void *, uint32_t);
int lwip_setsockopt(int, int, int, const void *, uint32_t);
int lwip_getaddrinfo(const char *, const char *, const struct addrinfo *, struct addrinfo **);
void lwip_freeaddrinfo(struct addrinfo *);
int poll(struct pollfd *, unsigned, int);
ptrdiff_t read(int, void *, size_t);
ptrdiff_t write(int, const void *, size_t);
int close(int);
int64_t esp_timer_get_time(void);
uint32_t esp_random(void);
int *smb_module_errno(void);

static char word[40];
static volatile int quit;
static uint8_t p[600];

static void prepare(const char *w)
{
	int i = 0;
	for (; w[i] && i < 39; i++) word[i] = w[i];
	word[i] = 0;
	quit = 0;
}
static void stop(void) { quit = 1; }
static void put(uint8_t *b, uint32_t v) { for (int i = 0; i < 4; i++) b[i] = (uint8_t)(v >> 8 * i); }
static int tell(uint8_t op, const uint8_t *b, uint32_t n)       /* 0: go on */
{
	static uint8_t m[32];                                   /* the request's own first byte is its number */
	uint8_t st = 1;
	const uint8_t *d;
	uint32_t l;
	m[0] = op;
	for (uint32_t i = 0; i < n; i++) m[1 + i] = b[i];
	return !smb_host_vfs_command(op, m, n + 1, 20000, &st, &d, &l) || st || quit;
}
static uint32_t addr_of(const uint8_t *b) { uint32_t a; uint8_t *o = (uint8_t *)&a; for (int i = 0; i < 4; i++) o[i] = b[i]; return a; }
static int echo(int fd, uint16_t id, uint16_t seq)
{
	uint8_t b[40] = { 8 };
	uint32_t s = 0;
	b[4] = (uint8_t)(id >> 8); b[5] = (uint8_t)id; b[6] = (uint8_t)(seq >> 8); b[7] = (uint8_t)seq;
	for (int i = 8; i < 40; i++) b[i] = (uint8_t)(i + 0x38);
	for (int i = 0; i < 40; i += 2) s += (uint32_t)(b[i] << 8 | b[i + 1]);
	while (s >> 16) s = (s & 0xFFFF) + (s >> 16);
	b[2] = (uint8_t)(~s >> 8); b[3] = (uint8_t)~s;
	return write(fd, b, sizeof b) == (ptrdiff_t)sizeof b;
}
/* an IP packet of n bytes: which of our requests it is about (its seq), what it says; -1 not ours */
static int about(int n, uint32_t to, uint16_t id, int *what, uint32_t *from)
{
	int h = (p[0] & 15) * 4;
	if (n < 20 || p[0] >> 4 != 4 || h < 20 || n < h + 8 || p[9] != ICMP) return -1;
	const uint8_t *c = p + h;
	int type = c[0], code = c[1];
	*from = addr_of(p + 12);
	if (type == 0) {
		if (*from != to) return -1;
		*what = W_THERE;
	} else if ((type == 11 && code == 0) || type == 3) {
		const uint8_t *i = c + 8;                       /* our packet's header and its first 8 bytes */
		int m = n - h - 8, k;
		if (m < 28 || i[0] >> 4 != 4 || (k = (i[0] & 15) * 4) < 20 || m < k + 8 || i[9] != ICMP || addr_of(i + 16) != to) return -1;
		c = i + k;
		if (c[0] != 8) return -1;
		*what = type == 11 ? W_HOP : code == 0 || code == 6 ? W_NET : code == 9 || code == 10 || code == 13 ? W_DENIED : W_HOST;
	} else return -1;
	return (c[4] << 8 | c[5]) == id ? c[6] << 8 | c[7] : -1;
}
static int run(void)
{
	struct addrinfo hint = { 0 }, *ai = 0;
	struct sin to = { 0 };
	uint8_t e[5] = { E_NONAME }, b[26];
	int max = 0, i = 0, in = -1, out = -1, why = E_MAX;
	while (word[i] && word[i] != ' ') i++;
	if (word[i]) for (word[i++] = 0; word[i] >= '0' && word[i] <= '9'; i++) max = max * 10 + word[i] - '0';
	hint.family = INET;
	if (lwip_getaddrinfo(word, 0, &hint, &ai) || !ai) { tell(0x72, e, 5); return 0; }
	to.len = sizeof to;
	to.family = INET;
	to.addr = ai->addr->addr;
	lwip_freeaddrinfo(ai);
	uint16_t id = (uint16_t)esp_random();
	if (tell(0x70, (const uint8_t *)&to.addr, 4)) return 0;
	in = lwip_socket(INET, RAW, ICMP);              /* of all; the connected one hears only that address */
	out = lwip_socket(INET, RAW, ICMP);
	if (in < 0 || out < 0 || lwip_connect(out, &to, sizeof to)) { why = E_SOCKET; goto end; }
	for (int ttl = 1; ttl <= max && !quit; ttl++) {
		int64_t sent[3] = { 0 };
		uint32_t from[3] = { 0 }, us[3] = { 0 };
		int left = 3, n = 0, last = W_NONE;
		if (lwip_setsockopt(out, IP_LEVEL, IP_TTL_OPT, &ttl, sizeof ttl)) { why = E_SOCKET; goto end; }
		int64_t t0 = esp_timer_get_time(), t = t0;
		while (left && !quit && t - t0 < 2100000) {
			if (n < 3 && t - t0 >= n * 50000) {
				sent[n] = esp_timer_get_time();
				if (!echo(out, id, (uint16_t)(ttl * 4 + n))) { why = E_SOCKET; goto end; }
				n++;
			}
			struct pollfd f = { in, IN, 0 };
			if (poll(&f, 1, n < 3 ? 10 : 100) > 0) {
				int k = (int)read(in, p, sizeof p), what = 0;
				uint32_t a = 0;
				int64_t now = esp_timer_get_time();
				int seq = k > 0 ? about(k, to.addr, id, &what, &a) - ttl * 4 : -1;
				if (seq >= 0 && seq < n && !from[seq]) {
					from[seq] = a;
					us[seq] = (uint32_t)(now - sent[seq]) + 1;      /* never 0 */
					if (what > last) last = what;
					left--;
				}
			}
			t = esp_timer_get_time();
		}
		b[0] = (uint8_t)ttl;
		b[1] = (uint8_t)last;
		for (i = 0; i < 3; i++) {
			const uint8_t *a = (const uint8_t *)&from[i];
			for (int j = 0; j < 4; j++) b[2 + 8 * i + j] = a[j];
			put(b + 6 + 8 * i, us[i]);
		}
		if (quit || tell(0x71, b, 26)) goto over;
		if (last >= W_THERE) { why = last == W_THERE ? E_THERE : E_REFUSED; break; }
	}
end:
	e[0] = (uint8_t)why;
	if (why == E_SOCKET) put(e + 1, (uint32_t)*smb_module_errno());
	if (!quit) tell(0x72, e, 5);
over:
	if (in >= 0) close(in);
	if (out >= 0) close(out);
	return 0;
}
const struct SmbModule *smb_module_entry(void);
const struct SmbModule *smb_module_entry(void)
{
	static const struct SmbModule m = { 0x31424d53, sizeof m, prepare, run, stop };
	return &m;
}
