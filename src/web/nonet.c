/* Malvina in the browser (О73): the modules behind NET (src/emu/net.h) are not there: the UART is silent, the SPI
 * reads FF, /dev/usb is the console. No sockets in the page's program at all. */
#include "malvina.h"
#include "net.h"
void esp_reset(void) { }
void esp_in(uint8_t b) { (void)b; }
int esp_out(uint8_t *b) { (void)b; return 0; }
void esp_poll(void) { }
long esp_baud(void) { return 115200; }
int esp_flow(void) { return 0; }
void zifi_reset(void) { }
void zifi_poll(void) { }
void zifi_cs(int low) { (void)low; }
uint8_t zifi_byte(uint8_t out) { (void)out; return 0xFF; }
int usbnet_on(void) { return 0; }
int usbnet_read(double now_us, uint8_t *b, int room) { (void)now_us; (void)b; (void)room; return 0; }
void usbnet_put(uint8_t c) { (void)c; }
