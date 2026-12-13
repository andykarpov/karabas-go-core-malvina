/* ifconfig (Н1.6): what the net task knows of the modules (mv_net_status), shown only (networks are chosen in
 * «Настройки» -> Сеть):
 *   esp8266  joined "NET"  inet A.B.C.D
 *            uart 921600 baud, links 2 of 5
 *   zifi32   not on this board */
#include "cmd.h"
#include "exec.h"
#include "net.h"

static void ip(uint32_t v) { outf("%u.%u.%u.%u", (unsigned)(v >> 24), (unsigned)(v >> 16 & 255), (unsigned)(v >> 8 & 255), (unsigned)(v & 255)); }

int main(int argc, char **argv)
{
	cmd_name = "ifconfig";
	(void)argv;
	if (argc != 1) cmd_usage("ifconfig");
	struct mv_net_status s = { .size = sizeof s };
	int32_t r = mv_net_status(&s);
	if (r < 0) return err("the net task", (int)-r);
	static const char *const name[2] = { "esp8266", "zifi32" };
	for (int m = 0; m < 2; m++) {
		outf("%-8s ", name[m]);
		if (!(s.modules >> m & 1)) outs("not on this board\n");
		else {
			if (s.joined >> m & 1) {        /* no name: joined before this OS started (another core) */
				if (s.ssid[m][0]) outf("joined \"%s\"  inet ", s.ssid[m]); else outs("joined  inet ");
				ip(s.ip[m]);
				outc('\n');
			}
			else outs("not joined\n");
			if (m == MV_NET_ESP8266) outf("         uart %lu baud, links %lu of 5\n", (unsigned long)s.speed, (unsigned long)s.links);
		}
	}
	out_flush();
	return 0;
}
