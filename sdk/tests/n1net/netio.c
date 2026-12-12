/* Н1.1: the NET registers (docs/HW.md) against the ESP8266 of the emulator (src/emu/esp8266.c), no OS (--load):
 * AT and its echo, ATE0, AT+GMR, the IRQ of RX_THRESH, AT+UART_CUR=921600 + DIV 27, a wrong speed = garbage,
 * Wi-Fi (CWLAP, CWJAP_CUR wrong / right password, CIFSR), CIPDOMAIN, PING, CIPMUX=1, a TCP link to the echo
 * server of run.sh (PORT), CIPSEND and its +IPD, CLOSED, the ESP32 absent (SPI reads FF). "N1NET OK" or WRONG. */
#include <stdint.h>
#include <stddef.h>

#define R16(a) (*(volatile uint16_t *)(a))
#define R32(a) (*(volatile uint32_t *)(a))
#define US R32(0xE00010)
#define IRQ_STAT R16(0xE00008)
#define NET 0xE05000
#define TX R16(NET + 0x00)
#define RX R16(NET + 0x02)
#define RX_COUNT R16(NET + 0x04)
#define TX_COUNT R16(NET + 0x06)
#define DIV R16(NET + 0x08)
#define RX_THRESH R16(NET + 0x0E)
#define SPI_DATA R16(NET + 0x10)
#define SPI_CTRL R16(NET + 0x14)

static void putc_(char c) { R16(0xE00018) = (uint8_t)c; }
static void puts_(const char *s) { while (*s) putc_(*s++); }
static int wrong;
static void check(int ok, const char *what) { if (!ok) { puts_("WRONG "); puts_(what); putc_('\n'); wrong++; } }
static size_t slen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static int has(const char *h, const char *n)
{
	size_t k = slen(n);
	for (; *h; h++) { size_t i = 0; while (i < k && h[i] == n[i]) i++; if (i == k) return 1; }
	return 0;
}

static char got[4096];
static int got_n;
static void send(const char *s) { while (*s) { while (TX_COUNT == 256) ; TX = (uint8_t)*s++; } }
/* gather what comes until `until` is in it (or ms pass); returns 1 if it came */
static int expect(const char *until, uint32_t ms)
{
	uint32_t t0 = US;
	got_n = 0; got[0] = 0;
	while (US - t0 < ms * 1000) {
		uint16_t v = RX;
		if (v & 0x8000) {
			if (got_n < (int)sizeof got - 1) { got[got_n++] = (char)v; got[got_n] = 0; }
			if (has(got, until)) return 1;
		}
	}
	return 0;
}
static int cmd(const char *c, const char *until, uint32_t ms) { send(c); send("\r\n"); return expect(until, ms); }

int main(void)
{
	check(DIV == 217 && RX_COUNT == 0 && TX_COUNT == 0, "reset values");
	check(cmd("AT", "OK\r\n", 100) && has(got, "AT\r\n"), "AT + echo");
	check(cmd("ATE0", "OK\r\n", 100), "ATE0");
	check(cmd("AT", "OK\r\n", 100) && !has(got, "AT\r\n"), "no echo after ATE0");
	check(cmd("AT+GMR", "OK\r\n", 100) && has(got, "AT version:1.7.6"), "AT+GMR");
	/* IRQ NET with RX_THRESH: the bytes wait in the FIFO */
	IRQ_STAT = 0x40;
	RX_THRESH = 4;
	send("AT\r\n");
	uint32_t t0 = US; while (RX_COUNT < 6 && US - t0 < 100000) ;
	check((IRQ_STAT & 0x40) != 0, "IRQ NET raised");
	RX_THRESH = 0;
	expect("OK\r\n", 50);
	IRQ_STAT = 0x40;
	/* 921600 */
	check(cmd("AT+UART_CUR=921600,8,1,0,2", "OK\r\n", 100), "UART_CUR");
	t0 = US; while (US - t0 < 2000) ;
	DIV = 27;
	t0 = US;
	check(cmd("AT", "OK\r\n", 100), "AT at 921600");
	/* a wrong speed: the module hears nothing, garbage back */
	DIV = 217;
	send("AT\r\n");
	check(!expect("OK", 20), "wrong speed: no OK");
	DIV = 27;
	/* Wi-Fi */
	check(cmd("AT+CWLAP", "OK\r\n", 200) && has(got, "\"simnet\""), "CWLAP");
	check(cmd("AT+CWJAP_CUR=\"simnet\",\"bad\"", "FAIL", 200), "CWJAP wrong password: FAIL");
	check(cmd("AT+CIPSTART=\"TCP\",\"127.0.0.1\",1", "ERROR", 200), "no Wi-Fi: no link");
	check(cmd("AT+CWJAP_CUR=\"simnet\",\"secret\"", "OK\r\n", 200) && has(got, "WIFI GOT IP"), "CWJAP");
	check(cmd("AT+CIFSR", "OK\r\n", 100) && has(got, "STAIP,\"192.168.1.114\""), "CIFSR");
	check(cmd("AT+CIPDOMAIN=\"localhost\"", "OK\r\n", 500) && has(got, "+CIPDOMAIN:127.0.0.1"), "CIPDOMAIN");
	check(cmd("AT+PING=\"127.0.0.1\"", "OK\r\n", 200) && has(got, "+1\r\n"), "PING");
	/* a TCP link to the echo server */
	check(cmd("AT+CIPMUX=1", "OK\r\n", 100), "CIPMUX=1");
	check(cmd("AT+CIPSTART=2,\"TCP\",\"127.0.0.1\"," PORT, "OK\r\n", 1000) && has(got, "2,CONNECT"), "CIPSTART");
	check(cmd("AT+CIPSEND=2,18", "> ", 100), "CIPSEND prompt");
	send("Привет, ESP!");
	check(expect("+IPD,2,18:Привет, ESP!", 2000) && has(got, "SEND OK"), "echo back as +IPD");
	check(cmd("AT+CIPCLOSE=2", "OK\r\n", 500) && has(got, "2,CLOSED"), "CIPCLOSE");
	/* ESP32: not in the emulator: FF */
	SPI_CTRL = 0x0001; SPI_DATA = 0x02; check((SPI_DATA & 0xFF) == 0xFF, "no ESP32: FF"); SPI_CTRL = 0;
	puts_(wrong ? "N1NET FAILED\n" : "N1NET OK\n");
	putc_(4);
	for (;;) ;
}
__asm__(".section .text.start,\"ax\"\n\t.globl _start\n_start:\n\tmove.l #0x3FFFF0,%sp\n\tjsr main\n\t.text\n");
