/* О70 o70share: the server's own source (third_party/samba-server-0f9e9f3: vfs_bridge.cpp, named_pipe_rpc.cpp, libsmb2) as a program
 * of the PC: the loaded module of the emulator's ZiFi32 (--zifi-module; the wire of its socket: src/emu/zifi32.c).
 *   host <socket> <port> <log>          one start after another; SMB at 127.0.0.1:<port>
 * What the firmware does for the module (vfs_request.cpp) is here: one request at a time, a deadline each, a late answer thrown away. */
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <signal.h>
#include <sys/un.h>
#include <thread>
#include "vfs_bridge.cpp"

static std::mutex mx;
static std::condition_variable cv;
static int link_fd = -1;
static bool waiting, answered;
static uint8_t rs_status;
static uint8_t rs_data[2][16384];       /* the answer last given stays while the next one comes */
static int rs_k;
static uint32_t rs_len;
static FILE *lg;

extern "C" int64_t esp_timer_get_time(void)
{
	return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
extern "C" uint32_t esp_random(void) { return (uint32_t)random(); }
extern "C" int *smb_module_errno(void)
{
#undef errno
	return __errno_location();
}
static bool get(void *b, size_t n)
{
	for (size_t i = 0; i < n;) {
		ssize_t k = recv(link_fd, (char *)b + i, n - i, 0);
		if (k <= 0) return false;
		i += (size_t)k;
	}
	return true;
}
static bool put(const void *b, size_t n)
{
	for (size_t i = 0; i < n;) {
		ssize_t k = send(link_fd, (const char *)b + i, n - i, MSG_NOSIGNAL);
		if (k <= 0) return false;
		i += (size_t)k;
	}
	return true;
}
extern "C" bool smb_host_vfs_command(uint8_t op, const uint8_t *rq, uint32_t n, uint32_t ms, uint8_t *status, const uint8_t **data, uint32_t *len)
{
	std::unique_lock<std::mutex> l(mx);
	auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
	if (n < 1 || n > 15872 || rq[0] != op) { fprintf(lg, "BAD request %02X of %u\n", op, n); return false; }
	if (!cv.wait_until(l, end, [] { return !waiting; })) { fprintf(lg, "BUSY %02X\n", op); return false; }
	waiting = true;
	answered = false;
	uint8_t h[4] = { (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)(n >> 16), 0 };
	int64_t t = esp_timer_get_time();
	if (!put(h, 4) || !put(rq, n)) return false;
	if (!cv.wait_until(l, end, [] { return answered; })) { fprintf(lg, "TIMEOUT %02X\n", op); return false; }
	*status = rs_status;
	*data = rs_data[rs_k];
	*len = rs_len;
	fprintf(lg, "%02X %u: %u %u, %u ms\n", op, n, rs_status, rs_len, (unsigned)((esp_timer_get_time() - t) / 1000));
	return true;
}
/* ABI 1.1: the module's one job, in a task of the firmware */
static std::thread job;
static std::atomic<bool> job_done{true};
extern "C" bool smb_host_job_submit(void (*f)(void *), void *c)
{
	if (!job_done) return false;
	if (job.joinable()) job.join();
	job_done = false;
	job = std::thread([f, c] { f(c); job_done = true; });
	return true;
}
extern "C" bool smb_host_job_poll(void) { return job_done; }
extern "C" void smb_host_job_drain(void) { if (job.joinable()) job.join(); }

static void reader(const SmbModule *m)          /* the machine's side: answers, the stop, its end */
{
	for (;;) {
		uint8_t h[4];
		if (!get(h, 4)) break;
		uint32_t n = h[0] | h[1] << 8 | (uint32_t)h[2] << 16 | (uint32_t)h[3] << 24;
		if (!n) { fprintf(lg, "STOP\n"); m->stop(); continue; }
		uint8_t st;
		int k = !rs_k;
		if (n > 16385 || !get(&st, 1) || !get(rs_data[k], n - 1)) break;
		std::lock_guard<std::mutex> l(mx);
		rs_k = k;
		rs_status = st;
		rs_len = n - 1;
		waiting = false;
		answered = true;
		cv.notify_all();
	}
	m->stop();
}
int main(int c, char **v)
{
	if (c != 4 || !(lg = fopen(v[3], "w"))) return 2;
	setvbuf(lg, 0, _IOLBF, 0);
	setvbuf(stdout, 0, _IOLBF, 0);
	signal(SIGPIPE, SIG_IGN);
	const SmbModule *m = smb_module_entry();
	int s = socket(AF_UNIX, SOCK_STREAM, 0);
	struct sockaddr_un a = {};
	a.sun_family = AF_UNIX;
	snprintf(a.sun_path, sizeof a.sun_path, "%s", v[1]);
	if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 1)) { perror(v[1]); return 1; }
	printf("READY\n");
	while ((link_fd = accept(s, 0, 0)) >= 0) {
		uint8_t h[4];
		char share[64] = "";
		if (!get(h, 4) || h[0] > 32 || !get(share, h[0])) { close(link_fd); continue; }
		waiting = answered = false;
		fprintf(lg, "START %s\n", share);
		m->prepare(share);
		vfs_bridge_server.port = (uint16_t)atoi(v[2]);
		vfs_bridge_server.stop_requested = 0;
		std::thread r(reader, m);
		fprintf(lg, "END %d\n", m->run());
		shutdown(link_fd, SHUT_RDWR);
		r.join();
		close(link_fd);
	}
	return 0;
}
