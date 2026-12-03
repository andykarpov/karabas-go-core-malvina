// mv_hid: USB boot reports -> key events (seconds). run_hid.sh
#include <cstdio>
#include <cstdint>
#include <vector>
#include <string>
#include "Vmv_hid.h"
static Vmv_hid *t;
static std::string got;
static void tick()
{
	t->clk = 0; t->eval(); t->clk = 1; t->eval();
	if (t->ev_wr) { char b[16]; snprintf(b, sizeof b, "%s%02X ", t->ev_up ? "^" : "", t->ev_code); got += b; }
}
static void report(uint8_t mods, std::vector<uint8_t> keys)
{
	uint64_t r = mods;
	for (int i = 0; i < 6; i++) r |= (uint64_t)(i < (int)keys.size() ? keys[i] : 0) << (8 + 8 * i);
	t->kbd = r; t->kbd_wr = 1; tick(); t->kbd_wr = 0;
	for (int i = 0; i < 30; i++) tick();
}
int main()
{
	t = new Vmv_hid;
	t->rst = 1; tick(); tick(); t->rst = 0;
	int fails = 0;
	auto check = [&](const char *name, const char *want) {
		if (got != want) { printf("FAIL %s: got '%s' want '%s'\n", name, got.c_str(), want); fails++; }
		got.clear();
	};
	report(0, {0x04}); check("A down", "04 ");
	report(0x02, {0x04}); check("shift down", "E1 ");
	report(0x02, {0x04, 0x05}); check("B down", "05 ");
	report(0x02, {0x05}); check("A up", "^04 ");
	report(0x02, {1, 1, 1, 1, 1, 1}); check("rollover dropped", "");
	report(0, {}); check("all up", "^E1 ^05 ");
	report(0x81, {4, 5, 6, 7, 8, 9}); check("six + 2 mods", "E0 E7 04 05 06 07 08 09 ");
	// two reports back to back: the second waits
	t->kbd = 0; t->kbd_wr = 1; tick();
	t->kbd = 0x0A00; tick(); t->kbd_wr = 0;
	for (int i = 0; i < 60; i++) tick();
	check("back to back", "^E0 ^E7 ^04 ^05 ^06 ^07 ^08 ^09 0A ");
	// mouse
	t->ms_x = 0xFB; t->ms_y = 3; t->ms_z = 0xFF; t->ms_b = 5; t->ms_wr_i = 1; tick(); t->ms_wr_i = 0; tick();
	if (t->ms_dx != 0xFFFB || t->ms_dy != 3 || t->ms_wheel != 0xFFFF || t->ms_btn != 5) { printf("FAIL mouse\n"); fails++; }
	printf(fails ? "HID FAIL\n" : "HID OK\n");
	return fails != 0;
}
