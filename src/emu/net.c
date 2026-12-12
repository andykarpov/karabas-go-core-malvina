/* NET registers (docs/HW.md, Н1.1) at byte level: a byte takes 10 x DIV / f on the line. The machine's UART and
 * the module's speed must agree within 3 % (the module's baud: esp_baud), otherwise a byte arrives as 0xF0 (garbage)
 * and the module gets nothing. With flow control on (AT+UART_CUR ...,2) the module sends while the RX FIFO holds
 * 1792 bytes or less (CTS); without it, it sends anyway (bytes past 2048 are lost: RX_LOST).
 * ESP32 (SPI, Н1.4): zifi32.c (--zifi); without it a transfer reads FF (MISO high, as the board without it). A
 * transfer ends at once (the machine waits on the board 16 clocks a byte at DIV 0: not modelled). */
#include "net.h"

static struct {
	uint8_t rx[2048], tx[256];
	int rx_head, rx_count, tx_head, tx_count;   /* tx_count: with the byte going out */
	uint16_t div, rx_lost, rx_thresh;
	double tx_done_us, rx_next_us;             /* the end of the byte going out; the earliest next byte in */
	uint16_t spi_in, spi_ctrl;
} N;

void net_reset(void)
{
	N.rx_head = N.rx_count = N.tx_head = N.tx_count = 0;
	N.div = 217;
	N.rx_lost = N.rx_thresh = 0;
	N.tx_done_us = N.rx_next_us = 0;
	N.spi_in = 0;
	N.spi_ctrl = 3 << 8;
	esp_reset();
	zifi_reset();
}

static double byte_us(void) { return 10.0 * N.div / NET_F_HZ * 1e6; }
static int speeds_agree(void)
{
	double ours = NET_F_HZ / N.div, theirs = (double)esp_baud();
	return ours > theirs * 0.97 && ours < theirs * 1.03;
}

int net_update(double now_us)
{
	int irq = 0;
	/* to the module */
	while (N.tx_count && now_us >= N.tx_done_us) {
		if (speeds_agree()) esp_in(N.tx[N.tx_head]);
		N.tx_head = (N.tx_head + 1) & 255;
		N.tx_count--;
		if (N.tx_count) N.tx_done_us += byte_us();
	}
	/* from the module: one byte per byte time of the line, while CTS lets it */
	esp_poll();
	zifi_poll();
	if (N.rx_next_us < now_us - byte_us()) N.rx_next_us = now_us - byte_us();   /* an idle line has no backlog */
	while (N.rx_next_us + byte_us() <= now_us && (N.rx_count <= 1792 || !esp_flow())) {
		uint8_t b;
		if (!esp_out(&b)) break;
		N.rx_next_us += byte_us();
		if (!speeds_agree()) b = 0xF0;
		if (N.rx_count == 2048) { N.rx_lost++; continue; }
		N.rx[(N.rx_head + N.rx_count) & 2047] = b;
		N.rx_count++;
		if (N.rx_thresh && N.rx_count >= N.rx_thresh) irq = 1;
	}
	return irq;
}

uint16_t net_read(uint32_t off)
{
	switch (off) {
	case 0x02:
		if (!N.rx_count) return 0;
		{
			uint8_t b = N.rx[N.rx_head];
			N.rx_head = (N.rx_head + 1) & 2047;
			N.rx_count--;
			return 0x8000 | b;
		}
	case 0x04: return (uint16_t)N.rx_count;
	case 0x06: return (uint16_t)N.tx_count;
	case 0x08: return N.div;
	case 0x0C: return N.rx_lost;
	case 0x0E: return N.rx_thresh;
	case 0x10: return N.spi_in & 0xFF;
	case 0x12: return N.spi_in;
	case 0x14: return N.spi_ctrl;
	}
	return 0;
}

void net_write(uint32_t off, uint16_t v)
{
	extern double machine_now_us(void);
	switch (off) {
	case 0x00:
		if (N.tx_count == 256) return;            /* full (with the byte going out): lost */
		if (!N.tx_count) N.tx_done_us = machine_now_us() + byte_us();
		N.tx[(N.tx_head + N.tx_count) & 255] = (uint8_t)v;
		N.tx_count++;
		break;
	case 0x08: N.div = v < 8 ? 8 : v; break;
	case 0x0A:
		if (v & 1) N.rx_head = N.rx_count = 0;
		if ((v & 2) && N.tx_count > 1) N.tx_count = 1;   /* the byte going out goes out */
		break;
	case 0x0E: N.rx_thresh = v; break;
	case 0x10: N.spi_in = zifi_byte((uint8_t)v); break;
	case 0x12: N.spi_in = (uint16_t)(zifi_byte((uint8_t)(v >> 8)) << 8); N.spi_in |= zifi_byte((uint8_t)v); break;
	case 0x14:
		if ((v & 1) != (N.spi_ctrl & 1)) zifi_cs(v & 1);
		N.spi_ctrl = v & 0x0F01;
		break;
	}
}
