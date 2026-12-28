
#pragma once

#include <stddef.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define AT_UART_TX_PIN        18
#define AT_UART_RX_PIN        8
#define AT_UART_BAUD          115200
#define AT_UART_RX_BUF_SIZE   2048
#define AT_UART_TX_BUF_SIZE   2048
#define AT_LINE_MAX_LEN       512

void at_uart_init();
void at_task(void *arg);
void at_send_raw(const void *data, size_t len);
void at_send_str(const char *s);

// Populated by main.cpp's xTaskCreatePinnedToCoreWithCaps() calls for
// at_task/at_cip_rx_task - used by at_uart_suspend()/at_uart_resume() below.
extern TaskHandle_t g_at_task_handle;
extern TaskHandle_t g_at_cip_rx_task_handle;

// Pause/resume the whole AT-command modem interface (both the UART command
// parser and the CIP data-mode RX relay) - used while the SMB2/3 server is
// active, since the Z80 side is single-tasking and can't be driving both
// the classic ZiFi AT interface and the smbvfs.wmf plugin at once anyway.
void at_uart_suspend();
void at_uart_resume();
