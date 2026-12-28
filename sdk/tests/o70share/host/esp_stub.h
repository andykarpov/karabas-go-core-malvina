/* О70 o70share: what the server's source takes from ESP-IDF, for the PC (host.cpp) */
#pragma once
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <unistd.h>
typedef int esp_err_t;
typedef void *SemaphoreHandle_t, *TaskHandle_t, *QueueHandle_t;
typedef uint32_t TickType_t, UBaseType_t;
typedef int BaseType_t, portMUX_TYPE, StaticSemaphore_t, StaticTask_t;
#define ESP_OK 0
#define IRAM_ATTR
#define DRAM_ATTR
#define EXT_RAM_BSS_ATTR
#define EXT_RAM_NOINIT_ATTR
#define ESP_LOGE(tag, ...) ((void)(tag))
#define ESP_LOGW(tag, ...) ((void)(tag))
#define ESP_LOGI(tag, ...) ((void)(tag))
#define ESP_LOGD(tag, ...) ((void)(tag))
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define MALLOC_CAP_INTERNAL 4
#ifdef __cplusplus
extern "C" {
#endif
static inline void *heap_caps_malloc(size_t n, int c) { (void)c; return malloc(n); }
static inline void *heap_caps_calloc(size_t a, size_t n, int c) { (void)c; return calloc(a, n); }
static inline void *heap_caps_realloc(void *p, size_t n, int c) { (void)c; return realloc(p, n); }
int64_t esp_timer_get_time(void);
uint32_t esp_random(void);
#ifdef __cplusplus
}
#endif
