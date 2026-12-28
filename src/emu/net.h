/* NET (docs/HW.md, Н1.1): the UART to the ESP8266 and the SPI to the ESP32 of Malvina; net.c the registers,
 * esp8266.c the module (NonOS AT 1.7.6 as the bench module answered; links = sockets of this PC). */
#ifndef NET_H
#define NET_H
#include <stdint.h>
#include <stdio.h>

#define NET_F_HZ 25000000.0          /* the machine clock: DIV is in its clocks */

void net_reset(void);
uint16_t net_read(uint32_t off);     /* off inside E05000; RX pops */
void net_write(uint32_t off, uint16_t v);
int net_update(double now_us);       /* moves the bytes due by now; returns 1 when IRQ NET is to be raised */

/* the ESP8266 model (esp8266.c): bytes from the machine, bytes to it, its speed */
void esp_reset(void);
void esp_in(uint8_t b);              /* a byte the machine sent */
int esp_out(uint8_t *b);             /* a byte for the machine: 1 if there is one */
void esp_poll(void);                 /* the sockets: +IPD frames, CLOSED */
long esp_baud(void);
int esp_flow(void);                  /* 1: AT+UART_CUR asked for flow control (the module stops while CTS is high) */
void esp_set_faults(int f);          /* --esp-faults (esp8266.c) */
void esp_set_log(FILE *f);           /* --esp-log: the AT lines the machine sent */
void esp_set_net(const char *ssid);  /* --esp-net SSID: the network the module is joined to ("" none) */

/* the ZiFi32 model (zifi32.c, Н1.4): SPI bytes and CS edges; present only with --zifi */
void zifi_reset(void);
void zifi_poll(void);                /* the command due by now */
void zifi_cs(int low);
uint8_t zifi_byte(uint8_t out);      /* a byte out, the byte in */
void zifi_set(int on);
void zifi_set_faults(int f);
void zifi_set_log(FILE *f);
void zifi_set_net(const char *ssid);
void zifi_set_state(int st);
void zifi_set_module(const char *path);   /* О70: the Unix socket of the program that is the loaded module */
void zifi_set_pcm(FILE *f);         /* Н2.2: the WAV frames the module plays (16-bit stereo, 44.1 kHz) */

#endif
