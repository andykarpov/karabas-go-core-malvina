
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#define CONNECT_TIMEOUT_MS        (20000)   // DHCP of some routers takes 10 s
#define DEFAULT_SCAN_LIST_SIZE    64

void initialize_wifi();
// Persistent CPU-side objects and idle reconnect task only: no radio or credentials.
esp_err_t wifi_prepare_runtime();
int wf_scan(int timeout);
uint16_t wf_get_ap_num();
void wf_get_ap(int idx, uint8_t &auth, int8_t &rssi, uint8_t &chan, uint8_t *&ssid);
void get_ip(uint8_t *i, uint8_t *m, uint8_t *g);
bool wifi_connect(const char *ssid, const char *pass, int timeout_ms);
bool wifi_connect_saved(int timeout_ms);
bool wifi_connect_saved_locked(int timeout_ms);
bool wifi_is_enabled();
bool wifi_is_connected();
bool wifi_has_saved_ap();
void wifi_start_autoconnect();
void wifi_disconnect_now();

void esp_console_register_wifi_commands();

// Shared mutex serializing WiFi radio access between the SPI-slave path
// (main/helper.cpp) and the AT-command UART path (main/at_uart.cpp) - there is
// only one physical radio, so both interfaces must take this before touching
// esp_wifi_*/net.state.
extern SemaphoreHandle_t net_mtx;

bool wifi_connect_locked(const char *ssid, const char *pass, int timeout_ms);
void wifi_disconnect_now_locked();
int  wf_scan_locked(int timeout);

// SNTP config, backing AT+CIPSNTPCFG / AT+CIPSNTPTIME (main/at_uart.cpp).
// timezone is a plain hour offset (-12..14, per ESP-AT), applied on top of the
// UTC time SNTP itself provides - not a full POSIX TZ. srv2/srv3 may be NULL.
void sntp_apply_config(bool enable, int timezone, const char *srv1, const char *srv2, const char *srv3);
void sntp_get_config(bool &enable, int &timezone, char *srv1, char *srv2, char *srv3, size_t buflen);
void sntp_format_time(char *buf, size_t buflen);
